#pragma once

#include "ActivityTypes.h"

#include <QHash>
#include <QList>

namespace Mitaska {

class ActivityHistory final {
public:
    bool setChatSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ChatActivitySettings &settings,
        QString *errorMessage = nullptr);

    [[nodiscard]] ChatActivitySettings chatSettings(
        const QString &accountKey,
        const QString &chatKey) const;

    [[nodiscard]] QHash<QString, ChatActivitySettings> accountSettings(
        const QString &accountKey) const;

    void replaceAccountSettings(
        const QString &accountKey,
        const QHash<QString, ChatActivitySettings> &settings);

    bool append(const ActivityEvent &event);

    // Отмечает соответствие только для последней подходящей сессии.
    // Не создаёт записей о содержимом сообщения.
    bool markMessageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &receivedAtUtc,
        qint64 correlationWindowMilliseconds);

    [[nodiscard]] QList<ActivityEvent> events(
        const QString &accountKey,
        const QString &chatKey) const;

    void purgeExpired(const QDateTime &utcNow);

    void clearChat(
        const QString &accountKey,
        const QString &chatKey);

    void clearAccount(const QString &accountKey);
    void clearAll();

private:
    using EventMap = QHash<QString, QList<ActivityEvent>>;
    using SettingsMap = QHash<QString, ChatActivitySettings>;

    [[nodiscard]] static QString contextKey(
        const QString &accountKey,
        const QString &chatKey);

    void trim(const QString &key);

    QHash<QString, SettingsMap> m_settings;
    QHash<QString, EventMap> m_events;
};

} // namespace Mitaska
