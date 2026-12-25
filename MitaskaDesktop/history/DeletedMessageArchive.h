#pragma once

#include "DeletedMessageTypes.h"
#include "IProtectedStorage.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <optional>

namespace Mitaska {

class DeletedMessageArchive final : public QObject {
    Q_OBJECT

public:
    explicit DeletedMessageArchive(
        IProtectedStorage *storage,
        QObject *parent = nullptr);

    bool loadAccount(const QString &accountKey, QString *errorMessage = nullptr);

    bool setSettings(
        const QString &accountKey,
        const DeletedArchiveSettings &settings,
        QString *errorMessage = nullptr);

    [[nodiscard]] DeletedArchiveSettings settings(
        const QString &accountKey) const;

    bool capture(const DeletedMessageCapture &capture);

    bool messageDeleted(
        const QString &accountKey,
        const QString &chatKey,
        const QString &messageKey,
        const QDateTime &deletionObservedAtUtc =
            QDateTime::currentDateTimeUtc());

    [[nodiscard]] QList<DeletedMessageRecord> deletedMessages(
        const QString &accountKey,
        const QString &chatKey = QString(),
        const QString &searchText = QString()) const;

    [[nodiscard]] std::optional<DeletedMessageRecord> inlineCopy(
        const QString &accountKey,
        const QString &chatKey,
        const QString &messageKey) const;

    [[nodiscard]] static QString inlineDisplayText(
        const DeletedMessageRecord &record);

    void maintenance(
        const QDateTime &utcNow = QDateTime::currentDateTimeUtc());

    bool clearAccount(
        const QString &accountKey,
        QString *errorMessage = nullptr);

    void unloadAccount(const QString &accountKey);
    [[nodiscard]] qint64 estimatedBytes(const QString &accountKey) const;
    [[nodiscard]] QString lastError() const;

signals:
    void changed(const QString &accountKey);
    void errorOccurred(const QString &accountKey, const QString &message);

private:
    [[nodiscard]] bool ensureLoaded(const QString &accountKey);
    bool saveAccount(const QString &accountKey, QString *errorMessage = nullptr);
    void trimAccount(const QString &accountKey, const QDateTime &utcNow);

    [[nodiscard]] static QString scope(const QString &accountKey);

    IProtectedStorage *m_storage = nullptr;
    QHash<QString, QList<DeletedMessageRecord>> m_records;
    QHash<QString, DeletedArchiveSettings> m_settings;
    QSet<QString> m_loaded;
    QTimer m_timer;
    QString m_lastError;
};

} // namespace Mitaska
