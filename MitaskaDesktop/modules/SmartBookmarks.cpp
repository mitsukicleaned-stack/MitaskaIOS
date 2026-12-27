#include "SmartBookmarks.h"
#include <QDateTime>
#include <QJsonArray>
#include <QUuid>

namespace Mitaska {

SmartBookmarkService::SmartBookmarkService(SettingsManager *settings) : settings_(settings) {}

void SmartBookmarkService::reload() {
    bookmarks_.clear();
    for (const auto &value : settings_->value(SettingScope::Account, "bookmarks").toArray()) {
        const auto o = value.toObject();
        bookmarks_.append({o.value("id").toString(),
            {o.value("account").toString(), o.value("peer").toString(),
             o.value("topic").toString(), o.value("message").toInteger()},
            o.value("collection").toString("default"),
            o.value("tags").toVariant().toStringList(),
            o.value("created").toInteger()});
    }
}

Result<void> SmartBookmarkService::save() {
    QJsonArray values;
    for (const auto &b : bookmarks_)
        values.append(QJsonObject{
            {"id", b.id}, {"account", b.reference.accountId},
            {"peer", b.reference.peerId}, {"topic", b.reference.topicId},
            {"message", b.reference.messageId}, {"collection", b.collectionId},
            {"tags", QJsonArray::fromStringList(b.tags)}, {"created", b.createdAt}
        });
    return settings_->set(SettingScope::Account, "bookmarks", values);
}

Result<QString> SmartBookmarkService::add(const MessageReference &reference,
        const QString &collectionId, const QStringList &tags, ISmartBookmarkHost *host) {
    if (!host || reference.accountId != settings_->accountId() ||
        reference.peerId.isEmpty() || reference.messageId <= 0 || bookmarks_.size() >= 5000 ||
        tags.size() > 12)
        return Result<QString>::failure(error(ErrorCode::InvalidArgument, "Invalid bookmark"));
    for (const auto &tag : tags)
        if (tag.size() > 40)
            return Result<QString>::failure(error(ErrorCode::InvalidArgument, "Tag is too long"));
    if (host->availability(reference) != BookmarkAvailability::Available)
        return Result<QString>::failure(error(ErrorCode::Unavailable, "Message is unavailable"));
    for (const auto &b : bookmarks_)
        if (b.reference == reference)
            return Result<QString>::failure(error(ErrorCode::AlreadyExists, "Bookmark exists"));
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bookmarks_.append({id, reference, collectionId.isEmpty() ? "default" : collectionId,
                       tags, QDateTime::currentSecsSinceEpoch()});
    auto saved = save();
    if (!saved.ok()) { bookmarks_.removeLast(); return Result<QString>::failure(saved.error()); }
    return Result<QString>::success(id);
}

Result<void> SmartBookmarkService::remove(const QString &id) {
    for (qsizetype i = 0; i < bookmarks_.size(); ++i) {
        if (bookmarks_[i].id != id) continue;
        const auto previous = bookmarks_.takeAt(i);
        const auto saved = save();
        if (!saved.ok()) bookmarks_.insert(i, previous);
        return saved;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

Result<void> SmartBookmarkService::pruneUnavailable(ISmartBookmarkHost *host) {
    if (!host) return Result<void>::failure(error(ErrorCode::InvalidArgument, "No host"));
    const auto previous = bookmarks_;
    for (qsizetype i = bookmarks_.size() - 1; i >= 0; --i) {
        const auto state = host->availability(bookmarks_[i].reference);
        if (state == BookmarkAvailability::Deleted || state == BookmarkAvailability::Inaccessible)
            bookmarks_.removeAt(i);
    }
    const auto saved = save();
    if (!saved.ok()) bookmarks_ = previous;
    return saved;
}

Result<void> SmartBookmarkService::open(const QString &id, ISmartBookmarkHost *host) {
    if (!host) return Result<void>::failure(error(ErrorCode::InvalidArgument, "No host"));
    for (qsizetype i = 0; i < bookmarks_.size(); ++i) {
        if (bookmarks_[i].id != id) continue;
        const auto state = host->availability(bookmarks_[i].reference);
        if (state == BookmarkAvailability::Deleted || state == BookmarkAvailability::Inaccessible) {
            const auto previous = bookmarks_.takeAt(i);
            const auto saved = save();
            if (!saved.ok()) { bookmarks_.insert(i, previous); return saved; }
            return Result<void>::failure(error(ErrorCode::NotFound, "Message was removed"));
        }
        if (state != BookmarkAvailability::Available)
            return Result<void>::failure(error(ErrorCode::Unavailable, "Try again later"));
        return host->showMessage(bookmarks_[i].reference);
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

QList<SmartBookmark> SmartBookmarkService::list(const QString &query) const {
    QList<SmartBookmark> result;
    for (const auto &b : bookmarks_) {
        if (!query.isEmpty() && !b.tags.join(QLatin1Char(' ')).contains(query, Qt::CaseInsensitive))
            continue;
        result.append(b);
    }
    return result;
}

ModuleDescriptor SmartBookmarksModule::descriptor() const {
    return {"mitaska.bookmarks", QObject::tr("Smart Bookmarks"), 1, {}};
}

Result<void> SmartBookmarksModule::initialize(const ModuleContext &context) {
    service_ = std::make_unique<SmartBookmarkService>(context.settings);
    service_->reload();
    return Result<void>::success();
}
Result<void> SmartBookmarksModule::start() { return Result<void>::success(); }
void SmartBookmarksModule::stop() {}
void SmartBookmarksModule::sessionChanged() { if (service_) service_->reload(); }

} // namespace Mitaska
