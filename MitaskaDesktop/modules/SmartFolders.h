#pragma once
#include "MitaskaCore.h"
#include <QAbstractListModel>
#include <QSet>

namespace Mitaska {

enum class ChatKind { Private, Group, Channel, Bot };

struct ChatSnapshot {
    QString accountId;
    QString peerId;
    QString title;
    ChatKind kind = ChatKind::Private;
    bool archived = false;
    bool muted = false;
    bool pinned = false;
    bool unread = false;
    bool mentions = false;
    bool draft = false;
    bool unreadReplies = false;
    qint64 order = 0;
};

struct SmartFolder {
    QString id;
    QString title;
    QSet<ChatKind> kinds;
    bool unread = false;
    bool mentions = false;
    bool drafts = false;
    bool unreadReplies = false;
    bool includeArchived = true;
    bool includeMuted = true;
    bool includePinned = true;
};

class ISmartFolderHost {
public:
    virtual ~ISmartFolderHost() = default;
    virtual QList<ChatSnapshot> chats(const QString &accountId) const = 0;
    virtual Result<void> openChat(const QString &accountId, const QString &peerId) = 0;
};

class SmartFolderService {
public:
    explicit SmartFolderService(SettingsManager *settings);
    void reset(const QString &accountId, const QList<ChatSnapshot> &chats);
    void upsert(const ChatSnapshot &chat);
    void remove(const QString &accountId, const QString &peerId);
    QList<SmartFolder> folders() const;
    QList<ChatSnapshot> visibleChats(const QString &folderId) const;
    int count(const QString &folderId) const;
    Result<void> addFolder(const SmartFolder &folder);
    Result<void> updateFolder(const SmartFolder &folder);
    Result<void> removeFolder(const QString &id);
    void reload();

private:
    bool matches(const SmartFolder &folder, const ChatSnapshot &chat) const;
    void loadFolders();
    Result<void> saveFolders();
    bool activeAccount() const;
    SettingsManager *settings_;
    QList<SmartFolder> folders_;
    QString active_;
    QHash<QString, ChatSnapshot> chats_;
};

class SmartFolderListModel final : public QAbstractListModel {
public:
    explicit SmartFolderListModel(SmartFolderService *service, QObject *parent = nullptr);
    void setFolder(const QString &folderId);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    void refresh();
private:
    SmartFolderService *service_;
    QString folderId_;
    QList<ChatSnapshot> rows_;
};

class SmartFoldersModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    std::unique_ptr<SmartFolderService> service_;
};

} // namespace Mitaska
