#pragma once
// Native Telegram file transfers; no alternate network downloader or copied credentials.
#include "Mitaska/native/Desktop.h"
#include "Mitaska/modules/DownloadManager.h"
#include "base/weak_ptr.h"
#include "core/application.h"
#include "data/data_download_manager.h"
#include "data/data_document.h"
#include "data/data_file_origin.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>

namespace MitaskaDesktop {
using namespace Mitaska;
inline QString nativeDownloadId(FullMsgId id) {
    return QString::number(id.peer.value)+QStringLiteral(":")+QString::number(id.msg.bare);
}
inline std::optional<FullMsgId> parseDownloadId(const QString &value) {
    const auto parts=value.split(QLatin1Char(':'));
    if(parts.size()!=2)return std::nullopt;
    bool first=false,second=false;
    const auto peer=parts[0].toULongLong(&first);
    const auto msg=parts[1].toLongLong(&second);
    if(!first || !second || !peer || !msg)return std::nullopt;
    return FullMsgId(PeerId(peer),MsgId(msg));
}
inline DocumentData *downloadableDocument(HistoryItem *item) {
    if(!item || !item->isRegular() || !item->allowsForward() || item->ttlDestroyAt()
        || item->isScheduled() || !IsServerMsgId(item->id) || !item->media())return nullptr;
    const auto doc=item->media()->document();
    return doc && !doc->forbidsFileSave()?doc:nullptr;
}
class NativeDownloadHost final:public IDownloadHost {
public:
    explicit NativeDownloadHost(Main::Session &session):session_(base::make_weak(&session)),account_(QString::number(session.uniqueId())){}
    NativeDownloadCapabilities capabilities() const override {return {false,false,true,false,4};}
    QList<NativeDownload> activeDownloads(const QString &accountId) override {
        QList<NativeDownload> result;
        const auto session=session_.get();
        if(!session || Core::App().passcodeLocked() || accountId!=account_)return result;
        auto &manager=Core::App().downloadManager();
        for(const auto entry:manager.loadingList()) {
            const auto item=entry->object.item;
            if(&item->history()->session()!=session || entry->done)continue;
            const auto id=nativeDownloadId(item->fullId());
            if(!entry->path.isEmpty())paths_.insert(id,entry->path);
            if(entry->total>=0)sizes_.insert(id,entry->total);
            auto name=entry->object.document?entry->object.document->filename():QStringLiteral("Медиа");
            if(name.isEmpty())name=QFileInfo(entry->path).fileName();
            result.append({id,account_,QString::number(item->history()->peer->id.value),id,name,
                QStringLiteral("file"),false,entry->ready,entry->total});
        }
        return result;
    }
    Result<QString> start(const DownloadRequest &request) override {
        const auto session=session_.get();
        const auto id=parseDownloadId(request.mediaReference);
        if(!session || Core::App().passcodeLocked() || request.accountId!=account_ || !id
            || QString::number(id->peer.value)!=request.peerId || request.destinationPath.isEmpty())
            return fail<QString>(QStringLiteral("Запрос загрузки устарел"));
        const auto item=session->data().message(*id);
        const auto doc=downloadableDocument(item);
        if(!doc || doc->loading())return fail<QString>(QStringLiteral("Файл недоступен или уже загружается"));
        const QFileInfo target(request.destinationPath);
        if(target.exists() || !target.absoluteDir().exists())return fail<QString>(QStringLiteral("Папка недоступна или файл уже существует"));
        const auto key=nativeDownloadId(*id);
        paths_.insert(key,target.absoluteFilePath());
        sizes_.insert(key,doc->size);
        // Destination is explicitly selected by the user before queueing.
        doc->save(*id,target.absoluteFilePath());
        if(doc->loading() && !doc->loadingFilePath().isEmpty()) {
            Core::App().downloadManager().addLoading({.item=item,.document=doc});
        } else if(!fileComplete(key,doc->size)) {
            paths_.remove(key);sizes_.remove(key);
            return fail<QString>(QStringLiteral("Telegram не начал загрузку"));
        }
        return Result<QString>::success(key);
    }
    Result<void> pause(const QString &) override {return unsupported();}
    Result<void> resume(const QString &) override {return unsupported();}
    Result<void> setSpeedLimit(int) override {return unsupported();}
    Result<void> cancel(const QString &nativeId) override {
        const auto session=session_.get();
        if(!session || Core::App().passcodeLocked())return unsupported();
        auto &manager=Core::App().downloadManager();
        // Do not retain native list iterators across the cancellation callback.
        HistoryItem *target=nullptr;DocumentData *document=nullptr;PhotoData *photo=nullptr;bool external=false;
        for(const auto entry:manager.loadingList()) {
            const auto item=entry->object.item;
            if(&item->history()->session()==session && !entry->done && nativeDownloadId(item->fullId())==nativeId) {
                target=item;document=entry->object.document;photo=entry->object.photo;
                external=bool(entry->externalCancel);break;
            }
        }
        if(!target)return fail<void>(QStringLiteral("Загрузка уже завершилась или исчезла"));
        if(external)manager.cancelLoadingExternal(target);
        else if(document)document->cancel();
        else if(photo)photo->cancel();
        else return unsupported();
        paths_.remove(nativeId);sizes_.remove(nativeId);
        return Result<void>::success();
    }
    std::optional<Result<void>> completion(const QString &nativeId) override {
        const auto session=session_.get();
        if(!session || Core::App().passcodeLocked())return std::nullopt;
        auto &manager=Core::App().downloadManager();
        for(const auto entry:manager.loadingList()) {
            if(&entry->object.item->history()->session()==session && nativeDownloadId(entry->object.item->fullId())==nativeId) {
                if(!entry->done)return std::nullopt;
                if(!entry->path.isEmpty())paths_.insert(nativeId,entry->path);
                sizes_.insert(nativeId,entry->total);
                break;
            }
        }
        const auto id=parseDownloadId(nativeId);
        const auto item=id?session->data().message(*id):nullptr;
        const auto doc=item && item->media()?item->media()->document():nullptr;
        if(doc && doc->loading())return std::nullopt;
        const auto size=doc?doc->size:sizes_.value(nativeId,-1);
        const auto good=fileComplete(nativeId,size);
        paths_.remove(nativeId);sizes_.remove(nativeId);
        return good?Result<void>::success():fail<void>(QStringLiteral("Загрузка прервана либо результат не подтверждён"));
    }
private:
    template<typename T> static Result<T> fail(const QString &message){return Result<T>::failure(error(ErrorCode::Unavailable,message));}
    static Result<void> unsupported(){return fail<void>(QStringLiteral("Операция недоступна в Telegram"));}
    bool fileComplete(const QString &key,qint64 size)const {
        if(size<0 || !paths_.contains(key))return false;
        const QFileInfo info(paths_.value(key));
        return info.exists() && info.isFile() && info.size()==size;
    }
    base::weak_ptr<Main::Session> session_;
    QString account_;
    QHash<QString,QString> paths_;
    QHash<QString,qint64> sizes_;
};
inline void ensureDownloadHost(Main::Session &session) {
    if(!Core::App().passcodeLocked())attachDownloadHost(session.uniqueId(),std::make_shared<NativeDownloadHost>(session));
}
inline void queueDocumentDownload(Main::Session &session,FullMsgId id) {
    if(Core::App().passcodeLocked())return;
    const auto item=session.data().message(id);
    const auto doc=downloadableDocument(item);
    if(!doc)return;
    const auto weak=base::make_weak(&session);
    const auto name=QFileInfo(doc->filename()).fileName();
    const auto caption=name.isEmpty()?QStringLiteral("download"):name;
    const auto directory=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const auto path=QFileDialog::getSaveFileName(nullptr,QStringLiteral("Сохранить через Mitaska"),directory+QStringLiteral("/")+caption);
    const auto current=weak.get();
    if(path.isEmpty() || !current || Core::App().passcodeLocked())return;
    if(QFileInfo::exists(path)) {
        QMessageBox::information(nullptr,QStringLiteral("Mitaska"),QStringLiteral("Выберите новое имя; существующие файлы не перезаписываются."));return;
    }
    if(!downloadableDocument(current->data().message(id)))return;
    ensureDownloadHost(*current);
    const auto diagnostic=enqueueDownload(current->uniqueId(),{QString::number(current->uniqueId()),
        QString::number(id.peer.value),nativeDownloadId(id),caption,QStringLiteral("file"),0,path});
    QMessageBox::information(nullptr,QStringLiteral("Mitaska"),diagnostic.isEmpty()
        ?QStringLiteral("Файл добавлен в очередь загрузок Mitaska."):diagnostic);
}
}
