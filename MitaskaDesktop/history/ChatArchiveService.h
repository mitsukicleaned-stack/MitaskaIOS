#pragma once

#include "ChatArchiveExporter.h"
#include "IChatArchiveHost.h"
#include "IProtectedStorage.h"

#include <QHash>
#include <QObject>
#include <QSet>

namespace Mitaska {

class ChatArchiveService final : public QObject {
    Q_OBJECT

public:
    explicit ChatArchiveService(
        IArchiveVault *vault,
        IChatArchiveHost *host,
        QObject *parent = nullptr);

    bool setSettings(
        const QString &accountKey,
        const ArchiveSettings &settings,
        QString *errorMessage = nullptr);

    [[nodiscard]] ArchiveSettings settings(const QString &accountKey) const;

    bool unlock(
        const QString &accountKey,
        const QString &password,
        QString *errorMessage = nullptr);

    void lock(const QString &accountKey);

    bool changePassword(
        const QString &accountKey,
        const QString &currentPassword,
        const QString &newPassword,
        QString *errorMessage = nullptr);

    [[nodiscard]] bool isUnlocked(const QString &accountKey) const;

    bool setChatSelected(
        const QString &accountKey,
        const QString &chatKey,
        const QString &title,
        bool selected,
        bool automaticAppend = true);

    bool archiveChat(
        const QString &accountKey,
        const QString &chatKey,
        QString *errorMessage = nullptr);

    bool appendMessage(const ArchivedMessage &message);

    bool chatDisappeared(
        const QString &accountKey,
        const QString &chatKey);

    [[nodiscard]] QList<ArchiveChatSummary> chats(
        const QString &accountKey) const;

    [[nodiscard]] QList<ArchivedMessage> messages(
        const QString &accountKey,
        const QString &chatKey) const;

    [[nodiscard]] QList<ArchiveSearchResult> search(
        const QString &accountKey,
        const QString &query) const;

    [[nodiscard]] QByteArray exportChat(
        const QString &accountKey,
        const QString &chatKey,
        ArchiveExportFormat format,
        QString *errorMessage = nullptr) const;

    bool deleteChat(
        const QString &accountKey,
        const QString &chatKey,
        QString *errorMessage = nullptr);

    bool clearAccount(
        const QString &accountKey,
        QString *errorMessage = nullptr);

    [[nodiscard]] qint64 estimatedBytes(const QString &accountKey) const;
    [[nodiscard]] QString lastError() const;

signals:
    void changed(const QString &accountKey);
    void jobFinished(
        const QString &accountKey,
        const QString &chatKey,
        bool success,
        const QString &message);
    void errorOccurred(const QString &accountKey, const QString &message);

private:
    struct ChatData final {
        QString title;
        bool cloudAvailable = true;
        bool automaticAppend = true;
        QList<ArchivedMessage> messages;
    };

    struct Job final {
        QString id;
        QString accountKey;
        QString chatKey;
    };

    [[nodiscard]] static QString scope(const QString &accountKey);
    bool loadAccount(const QString &accountKey, QString *errorMessage);
    bool saveAccount(const QString &accountKey, QString *errorMessage = nullptr);
    void requestPage(const QString &jobId);
    void finishJob(
        const QString &jobId,
        bool success,
        const QString &message);
    bool appendToMemory(const ArchivedMessage &message, QString *errorMessage);

    IArchiveVault *m_vault = nullptr;
    IChatArchiveHost *m_host = nullptr;
    QHash<QString, ArchiveSettings> m_settings;
    QHash<QString, QHash<QString, ChatData>> m_chats;
    QHash<QString, Job> m_jobs;
    QString m_lastError;
};

} // namespace Mitaska
