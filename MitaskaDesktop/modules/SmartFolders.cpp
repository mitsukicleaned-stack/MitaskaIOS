#include "SmartFolders.h"
#include <algorithm>

namespace Mitaska {

SmartFolderService::SmartFolderService(SettingsManager *settings) {
    Q_UNUSED(settings)
    folders_ = {
        {"builtin.unread", "Unread", {}, true, false, false, false, true, true, true},
        {"builtin.private", "Private", {ChatKind::Private}, false, false, false, false, true, true, true},
        {"builtin.groups", "Groups", {ChatKind::Group}, false, false, false, false, true, true, true},
        {"builtin.channels", "Channels", {ChatKind::Channel}, false, false, false, false, true, true, true},
        {"builtin.bots", "Bots", {ChatKind::Bot}, false, false, false, false, true, true, true},
        {"builtin.mentions", "Mentions", {}, false, true, false, false, true, true, true},
        {"builtin.drafts", "Drafts", {}, false, false, true, false, true, true, true},
        {"builtin.unread-replies", "Unread replies", {}, false, false, false, true, true, true, true}
    };
}

void SmartFolderService::reset(const QString &accountId, const QList<ChatSnapshot> &chats) {
    chats_.clear(); active_ = accountId;
    for (const auto &chat : chats) upsert(chat);
}

void SmartFolderService::upsert(const ChatSnapshot &chat) {
    if (active_ == chat.accountId && !chat.accountId.isEmpty() && !chat.peerId.isEmpty())
        chats_.insert(chat.accountId + QLatin1Char(':') + chat.peerId, chat);
}

void SmartFolderService::remove(const QString &accountId, const QString &peerId) {
    chats_.remove(accountId + QLatin1Char(':') + peerId);
}

QList<SmartFolder> SmartFolderService::folders() const { return folders_; }

bool SmartFolderService::matches(const SmartFolder &folder, const ChatSnapshot &chat) const {
    if (!folder.kinds.isEmpty() && !folder.kinds.contains(chat.kind)) return false;
    if (folder.unread && !chat.unread) return false;
    if (folder.mentions && !chat.mentions) return false;
    if (folder.drafts && !chat.draft) return false;
    if (folder.unreadReplies && !chat.unreadReplies) return false;
    if (chat.archived && !folder.includeArchived) return false;
    if (chat.muted && !folder.includeMuted) return false;
    if (chat.pinned && !folder.includePinned) return false;
    return true;
}

QList<ChatSnapshot> SmartFolderService::visibleChats(const QString &folderId) const {
    QList<ChatSnapshot> result;
    for (const auto &folder : folders_) {
        if (folder.id != folderId) continue;
        for (const auto &chat : chats_)
            if (matches(folder, chat)) result.append(chat);
        std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
            if (a.pinned != b.pinned) return a.pinned;
            return a.order > b.order;
        });
        return result;
    }
    return {};
}

int SmartFolderService::count(const QString &folderId) const {
    return visibleChats(folderId).size();
}

Result<void> SmartFolderService::addFolder(const SmartFolder &folder) {
    if (folder.id.isEmpty() || folder.title.trimmed().isEmpty() || folders_.size() >= 58)
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Invalid folder"));
    for (const auto &current : folders_)
        if (current.id == folder.id)
            return Result<void>::failure(error(ErrorCode::AlreadyExists, folder.id));
    folders_.append(folder);
    return Result<void>::success();
}

SmartFolderListModel::SmartFolderListModel(SmartFolderService *service, QObject *parent)
    : QAbstractListModel(parent), service_(service) {}

void SmartFolderListModel::setFolder(const QString &folderId) {
    folderId_ = folderId;
    refresh();
}

void SmartFolderListModel::refresh() {
    beginResetModel();
    rows_ = service_->visibleChats(folderId_);
    endResetModel();
}

int SmartFolderListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QVariant SmartFolderListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    const auto &chat = rows_[index.row()];
    if (role == Qt::DisplayRole) return chat.title;
    if (role == Qt::UserRole) return chat.peerId;
    return {};
}

ModuleDescriptor SmartFoldersModule::descriptor() const {
    return {"mitaska.smartfolders", QObject::tr("Smart Folders"), 1, {}};
}
Result<void> SmartFoldersModule::initialize(const ModuleContext &context) {
    Q_UNUSED(context)
    service_ = std::make_unique<SmartFolderService>(context.settings);
    return Result<void>::success();
}
Result<void> SmartFoldersModule::start() { return Result<void>::success(); }
void SmartFoldersModule::stop() {}
void SmartFoldersModule::sessionChanged() { if(service_) service_->reset({}, {}); }

} // namespace Mitaska
