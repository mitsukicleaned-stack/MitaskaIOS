#include "DownloadManager.h"
#include <QDateTime>
#include <QJsonArray>
#include <QUuid>
#include <algorithm>

namespace Mitaska {

DownloadManagerService::DownloadManagerService(SettingsManager *settings) : settings_(settings) {}

void DownloadManagerService::reload(IDownloadHost *host) {
    items_.clear();
    history_.clear();
    accountId_ = settings_->accountId();
    parallel_ = std::clamp(settings_->value(SettingScope::Account, "downloadParallel").toInt(2), 1, 8);
    for (const auto &value : settings_->value(SettingScope::Account, "downloadHistory").toArray()) {
        const auto o = value.toObject();
        history_.append({o.value("id").toString(),
            {accountId_, o.value("peer").toString(), {}, o.value("name").toString(),
             o.value("type").toString(), 0},
            static_cast<DownloadStatus>(o.value("status").toInt()), {},
            o.value("error").toString(), o.value("created").toInteger()});
    }
    if (!host || accountId_.isEmpty()) return;
    for (const auto &native : host->activeDownloads(accountId_)) {
        if (native.accountId != accountId_ || native.nativeId.isEmpty()) continue;
        items_.append({QUuid::createUuid().toString(QUuid::WithoutBraces),
            {native.accountId, native.peerId, native.mediaReference, native.displayName,
             native.mediaType, 0},
            native.paused ? DownloadStatus::Paused : DownloadStatus::Active,
            native.nativeId, {}, QDateTime::currentSecsSinceEpoch(),native.ready,native.total});
    }
}

QList<DownloadItem> DownloadManagerService::items() const { return items_; }
QList<DownloadItem> DownloadManagerService::history() const { return history_; }
int DownloadManagerService::parallel() const { return parallel_; }

Result<void> DownloadManagerService::setParallel(int value,IDownloadHost *host) {
    if (value < 1 || value > 8)
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Parallel range is 1–8"));
    const auto saved = settings_->set(SettingScope::Account, "downloadParallel", value);
    if (saved.ok()) {parallel_ = value;pump(host);}
    return saved;
}
Result<void> DownloadManagerService::setPriority(const QString &id,int priority,IDownloadHost *host) {
    if(priority < -100 || priority > 100)return Result<void>::failure(error(ErrorCode::InvalidArgument,"Invalid priority"));
    for(auto &item:items_) if(item.id==id) {
        if(item.status!=DownloadStatus::Pending && !(item.status==DownloadStatus::Paused && item.nativeId.isEmpty()))
            return Result<void>::failure(error(ErrorCode::State,"Only waiting items can be reprioritized"));
        item.request.priority=priority;pump(host);return Result<void>::success();
    }
    return Result<void>::failure(error(ErrorCode::NotFound,id));
}
void DownloadManagerService::reconcile(IDownloadHost *host) {
    if(!host || accountId_.isEmpty())return;
    const auto active=host->activeDownloads(accountId_);
    QHash<QString,NativeDownload> current;
    for(const auto &row:active) if(row.accountId==accountId_ && !row.nativeId.isEmpty())current.insert(row.nativeId,row);
    for(auto &item:items_) if(item.status==DownloadStatus::Active || (item.status==DownloadStatus::Paused && !item.nativeId.isEmpty())) {
        if(current.contains(item.nativeId)) {
            const auto row=current.take(item.nativeId);
            item.ready=qMax(qint64(0),row.ready);item.total=qMax(qint64(0),row.total);
        }
    }
    // Newly started transfers from the standard client also occupy capacity.
    for(const auto &row:current) {
        if(items_.size()>=2000) {
            const auto terminal=std::find_if(items_.begin(),items_.end(),[](const auto &item){
                return item.status==DownloadStatus::Completed || item.status==DownloadStatus::Failed || item.status==DownloadStatus::Cancelled;
            });
            if(terminal==items_.end())continue;
            items_.erase(terminal);
        }
        items_.append({QUuid::createUuid().toString(QUuid::WithoutBraces),
            {row.accountId,row.peerId,row.mediaReference,row.displayName,row.mediaType,0},
            row.paused?DownloadStatus::Paused:DownloadStatus::Active,row.nativeId,{},
            QDateTime::currentSecsSinceEpoch(),row.ready,row.total});
    }
    QList<QPair<QString,QString>> finishedRows;
    for(const auto &item:items_) if((item.status==DownloadStatus::Active || item.status==DownloadStatus::Paused) && !item.nativeId.isEmpty()) {
        if(const auto state=host->completion(item.nativeId)) {
            finishedRows.append({item.nativeId,state->ok()?QString():state->error().message});
        }
    }
    for(const auto &row:finishedRows)finished(row.first,row.second,host);
    pump(host);
}

Result<QString> DownloadManagerService::enqueue(
        const DownloadRequest &request, IDownloadHost *host) {
    if (!host || request.accountId != accountId_ || request.accountId.isEmpty() ||
        request.peerId.isEmpty() || request.mediaReference.isEmpty() ||
        request.priority < -100 || request.priority > 100)
        return Result<QString>::failure(error(ErrorCode::InvalidArgument, "Invalid download"));
    for(const auto &item:items_) if(item.request.mediaReference==request.mediaReference
        && (item.status==DownloadStatus::Pending || item.status==DownloadStatus::Active || item.status==DownloadStatus::Paused))
        return Result<QString>::failure(error(ErrorCode::AlreadyExists,"Download already in queue"));
    // Bound the visible queue, not the lifetime number of downloads.
    // Never evict pending, active or paused requests.
    if (items_.size() >= 2000) {
        const auto oldestTerminal = std::find_if(items_.begin(), items_.end(), [](const auto &item) {
            return item.status == DownloadStatus::Completed
                || item.status == DownloadStatus::Failed || item.status == DownloadStatus::Cancelled;
        });
        if (oldestTerminal == items_.end())
            return Result<QString>::failure(error(ErrorCode::Unavailable, "Download queue is full"));
        items_.erase(oldestTerminal);
    }
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    items_.append({id, request, DownloadStatus::Pending, {}, {},
                   QDateTime::currentSecsSinceEpoch()});
    pump(host);
    return Result<QString>::success(id);
}

void DownloadManagerService::pump(IDownloadHost *host) {
    if (!host) return;
    const auto capabilities = host->capabilities();
    const auto limit = std::max(0, std::min(parallel_, capabilities.maxParallel));
    auto active = std::count_if(items_.cbegin(), items_.cend(), [](const auto &item) {
        return item.status == DownloadStatus::Active;
    });

    QList<qsizetype> pending;
    for (qsizetype i = 0; i < items_.size(); ++i)
        if (items_[i].status == DownloadStatus::Pending) pending.append(i);
    std::stable_sort(pending.begin(), pending.end(), [this](auto a, auto b) {
        return items_[a].request.priority > items_[b].request.priority;
    });

    for (const auto index : pending) {
        if (active >= limit) break;
        auto started = host->start(items_[index].request);
        if (!started.ok()) {
            items_[index].status = DownloadStatus::Failed;
            items_[index].error = started.error().message;
            continue;
        }
        if (started.value().isEmpty()) {
            items_[index].status = DownloadStatus::Failed;
            items_[index].error = QStringLiteral("Download host returned an empty handle");
            continue;
        }
        items_[index].status = DownloadStatus::Active;
        items_[index].nativeId = started.value();
        ++active;
    }
}

Result<void> DownloadManagerService::pause(const QString &id, IDownloadHost *host) {
    for (auto &item : items_) {
        if (item.id != id) continue;
        if(item.status==DownloadStatus::Pending) {item.status=DownloadStatus::Paused;return Result<void>::success();}
        if (item.status != DownloadStatus::Active || !host || !host->capabilities().pause)
            return Result<void>::failure(error(ErrorCode::Unavailable, "Pause unavailable"));
        auto result = host->pause(item.nativeId);
        if (result.ok()) {
            item.status = DownloadStatus::Paused;
            pump(host);
        }
        return result;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

Result<void> DownloadManagerService::resume(const QString &id, IDownloadHost *host) {
    for (auto &item : items_) {
        if (item.id != id) continue;
        if(item.status==DownloadStatus::Paused && item.nativeId.isEmpty()) {
            item.status=DownloadStatus::Pending;pump(host);return Result<void>::success();
        }
        if (item.status != DownloadStatus::Paused || !host || !host->capabilities().resume)
            return Result<void>::failure(error(ErrorCode::Unavailable, "Resume unavailable"));
        const auto active = std::count_if(items_.cbegin(), items_.cend(), [](const auto &entry) {
            return entry.status == DownloadStatus::Active;
        });
        if (active >= std::max(0, std::min(parallel_, host->capabilities().maxParallel)))
            return Result<void>::failure(error(ErrorCode::Unavailable, "Download queue is full"));
        auto result = host->resume(item.nativeId);
        if (result.ok()) item.status = DownloadStatus::Active;
        return result;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

Result<void> DownloadManagerService::cancel(const QString &id, IDownloadHost *host) {
    for (auto &item : items_) {
        if (item.id != id) continue;
        if (item.status == DownloadStatus::Pending || (item.status==DownloadStatus::Paused && item.nativeId.isEmpty())) {
            item.status = DownloadStatus::Cancelled;
            return Result<void>::success();
        }
        if ((item.status != DownloadStatus::Active && item.status != DownloadStatus::Paused)
                || !host || item.nativeId.isEmpty() || !host->capabilities().cancel)
            return Result<void>::failure(error(ErrorCode::Unavailable, "Cancel unavailable"));
        auto result = host->cancel(item.nativeId);
        if (result.ok()) {
            item.status = DownloadStatus::Cancelled;
            pump(host);
        }
        return result;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

Result<void> DownloadManagerService::retry(const QString &id, IDownloadHost *host) {
    if (!host) return Result<void>::failure(error(ErrorCode::Unavailable, "Download host unavailable"));
    for (auto &item : items_) {
        if (item.id != id) continue;
        if (item.status != DownloadStatus::Failed && item.status != DownloadStatus::Cancelled)
            return Result<void>::failure(error(ErrorCode::State, "Item cannot be retried"));
        for(const auto &other:items_) if(other.id!=item.id && other.request.mediaReference==item.request.mediaReference
            && (other.status==DownloadStatus::Pending || other.status==DownloadStatus::Active || other.status==DownloadStatus::Paused))
            return Result<void>::failure(error(ErrorCode::AlreadyExists,"Download already in queue"));
        item.status = DownloadStatus::Pending;
        item.error.clear();
        item.nativeId.clear();
        pump(host);
        return Result<void>::success();
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

void DownloadManagerService::finished(const QString &nativeId,
        const QString &failure, IDownloadHost *host) {
    if (nativeId.isEmpty()) return;
    for (auto &item : items_) {
        if (item.nativeId != nativeId || (item.status != DownloadStatus::Active
                && item.status != DownloadStatus::Paused)) continue;
        item.status = failure.isEmpty() ? DownloadStatus::Completed : DownloadStatus::Failed;
        item.error = failure;
        history_.prepend(item);
        while (history_.size() > 500) history_.removeLast();
        saveHistory();
        break;
    }
    pump(host);
}

Result<void> DownloadManagerService::saveHistory() {
    QJsonArray values;
    for (const auto &item : history_)
        values.append(QJsonObject{
            {"id", item.id}, {"peer", item.request.peerId}, {"name", item.request.displayName},
            {"type", item.request.mediaType}, {"status", static_cast<int>(item.status)},
            {"error", item.error}, {"created", item.createdAt}
        });
    return settings_->set(SettingScope::Account, "downloadHistory", values);
}

void DownloadManagerService::clearHistory() {
    const auto previous = history_;
    history_.clear();
    if (!saveHistory().ok()) history_ = previous;
}

ModuleDescriptor DownloadManagerModule::descriptor() const {
    return {"mitaska.downloads", QObject::tr("Download Manager"), 1, {}};
}
Result<void> DownloadManagerModule::initialize(const ModuleContext &context) {
    context_ = context;
    service_ = std::make_unique<DownloadManagerService>(context.settings);
    service_->reload(dynamic_cast<IDownloadHost *>(context.host));
    return Result<void>::success();
}
Result<void> DownloadManagerModule::start() { return Result<void>::success(); }
void DownloadManagerModule::stop() {}
void DownloadManagerModule::sessionChanged() {
    if (service_) service_->reload(dynamic_cast<IDownloadHost *>(context_.host));
}

} // namespace Mitaska
