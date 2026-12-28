#pragma once

#include "ActivityHistory.h"

#include <QObject>
#include <QTimer>

namespace Mitaska {

class ActivityTracker final : public QObject {
    Q_OBJECT

public:
    explicit ActivityTracker(QObject *parent = nullptr);

    void setActive(bool active);
    [[nodiscard]] bool isActive() const;

    bool setChatSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ChatActivitySettings &settings,
        QString *errorMessage = nullptr);

    [[nodiscard]] ChatActivitySettings chatSettings(
        const QString &accountKey,
        const QString &chatKey) const;

    [[nodiscard]] ActivityHistory *history();
    [[nodiscard]] const ActivityHistory *history() const;

    // Адаптер вызывает этот метод для updateUserTyping и
    // sendMessageTypingAction, уже преобразовав отправителя и чат
    // в стабильные непрозрачные ключи.
    bool typingEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &observedAtUtc = QDateTime::currentDateTimeUtc());

    // sendMessageCancelAction завершает наблюдаемую сессию, но не означает,
    // что пользователь намеренно отменил сообщение.
    bool cancelEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &observedAtUtc = QDateTime::currentDateTimeUtc());

    bool messageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &receivedAtUtc = QDateTime::currentDateTimeUtc());

    void maintenance(
        const QDateTime &utcNow = QDateTime::currentDateTimeUtc());

    [[nodiscard]] QList<ActiveActivity> activeActivities(
        const QString &accountKey,
        const QString &chatKey) const;

    void clearChat(
        const QString &accountKey,
        const QString &chatKey);

    void clearAccount(const QString &accountKey);
    void clearAll();

    [[nodiscard]] QString lastError() const;

signals:
    void activityChanged(
        const QString &accountKey,
        const QString &chatKey);

    void eventRecorded(const ActivityEvent &event);

    void errorOccurred(
        const QString &accountKey,
        const QString &chatKey,
        const QString &message);

private:
    [[nodiscard]] static QString sessionKey(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        ActivityKind kind);

    bool validateContext(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &time);

    void finishSession(
        const QString &key,
        const QDateTime &endedAtUtc,
        ActivityEndReason reason,
        bool messageReceived);

    void discardChatSessions(
        const QString &accountKey,
        const QString &chatKey);

    bool fail(
        const QString &accountKey,
        const QString &chatKey,
        const QString &message);

    ActivityHistory m_history;
    QHash<QString, ActiveActivity> m_sessions;
    QTimer m_maintenanceTimer;
    bool m_active = false;
    QString m_lastError;
};

} // namespace Mitaska
