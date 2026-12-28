#include "SmartFolders.h"
#include <algorithm>

namespace Mitaska {

SmartFolderService::SmartFolderService(SettingsManager *settings):settings_(settings) {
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
    chats_.clear();
    if(active_!=accountId) {active_=accountId;loadFolders();}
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

namespace {
bool validCustomFolder(const SmartFolder &folder) {
    if(!folder.id.startsWith("custom.") || folder.id.size()>80 || folder.title.trimmed().isEmpty() || folder.title.size()>80)return false;
    for(const auto kind:folder.kinds)if(int(kind)<int(ChatKind::Private)||int(kind)>int(ChatKind::Bot))return false;
    return true;
}
}
bool SmartFolderService::activeAccount()const {
    return settings_ && !active_.isEmpty() && settings_->accountId()==active_;
}
void SmartFolderService::loadFolders() {
    folders_.removeIf([](const auto &folder){return folder.id.startsWith("custom.");});
    if(!activeAccount())return;
    const auto stored=settings_->value(SettingScope::Account,"smartFolders").toArray();
    for(const auto &value:stored) {
        if(folders_.size()>=58)break;
        const auto o=value.toObject();
        SmartFolder f{o.value("id").toString(),o.value("title").toString(),{},
            o.value("unread").toBool(),o.value("mentions").toBool(),o.value("drafts").toBool(),o.value("unreadReplies").toBool(),
            o.value("includeArchived").toBool(true),o.value("includeMuted").toBool(true),o.value("includePinned").toBool(true)};
        bool invalid=false;
        for(const auto &kind:o.value("kinds").toArray()) {
            const auto code=kind.toInt(-1);if(code<0 || code>3){invalid=true;break;}f.kinds.insert(static_cast<ChatKind>(code));
        }
        if(invalid || !validCustomFolder(f) || std::any_of(folders_.begin(),folders_.end(),[&](const auto &x){return x.id==f.id;}))continue;
        folders_.append(std::move(f));
    }
}
void SmartFolderService::reload() {
    active_=settings_?settings_->accountId():QString();chats_.clear();loadFolders();
}
Result<void> SmartFolderService::saveFolders() {
    if(!activeAccount())return Result<void>::failure(error(ErrorCode::Permission,"No active account"));
    QJsonArray stored;
    for(const auto &f:folders_)if(f.id.startsWith("custom.")) {
        QJsonArray kinds;for(const auto kind:f.kinds)kinds.append(int(kind));
        stored.append(QJsonObject{{"id",f.id},{"title",f.title},{"kinds",kinds},
            {"unread",f.unread},{"mentions",f.mentions},{"drafts",f.drafts},{"unreadReplies",f.unreadReplies},
            {"includeArchived",f.includeArchived},{"includeMuted",f.includeMuted},{"includePinned",f.includePinned}});
    }
    return settings_->set(SettingScope::Account,"smartFolders",stored);
}
Result<void> SmartFolderService::addFolder(const SmartFolder &folder) {
    if(!activeAccount())return Result<void>::failure(error(ErrorCode::Permission,"No active account"));
    if(!validCustomFolder(folder) || folders_.size()>=58)
        return Result<void>::failure(error(ErrorCode::InvalidArgument,"Invalid folder"));
    for(const auto &current:folders_)if(current.id==folder.id)return Result<void>::failure(error(ErrorCode::AlreadyExists,folder.id));
    folders_.append(folder);
    auto saved=saveFolders();if(!saved.ok())folders_.removeLast();return saved;
}
Result<void> SmartFolderService::updateFolder(const SmartFolder &folder) {
    if(!activeAccount() || !validCustomFolder(folder))return Result<void>::failure(error(ErrorCode::Permission,"Invalid custom folder"));
    for(auto &current:folders_)if(current.id==folder.id) {
        const auto previous=current;current=folder;auto saved=saveFolders();if(!saved.ok())current=previous;return saved;
    }
    return Result<void>::failure(error(ErrorCode::NotFound,folder.id));
}
Result<void> SmartFolderService::removeFolder(const QString &id) {
    if(!activeAccount() || !id.startsWith("custom."))return Result<void>::failure(error(ErrorCode::Permission,"Built-in folders cannot be removed"));
    for(qsizetype i=0;i<folders_.size();++i)if(folders_[i].id==id) {
        const auto previous=folders_.takeAt(i);auto saved=saveFolders();if(!saved.ok())folders_.insert(i,previous);return saved;
    }
    return Result<void>::failure(error(ErrorCode::NotFound,id));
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
void SmartFoldersModule::stop() {if(service_)service_->reset({},{});}
void SmartFoldersModule::sessionChanged() { if(service_) service_->reload(); }

} // namespace Mitaska
