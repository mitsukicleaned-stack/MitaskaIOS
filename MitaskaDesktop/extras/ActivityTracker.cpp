#include "ActivityTracker.h"

#include <QUuid>

namespace Mitaska {
namespace {

constexpr qint64 kTypingStatusMilliseconds = 6000;
constexpr qint64 kMessageCorrelationMilliseconds = 10 * 60 * 1000;

} // namespace

ActivityTracker::ActivityTracker(QObject *parent)
    : QObject(parent) {
    m_maintenanceTimer.setInterval(250);
    m_maintenanceTimer.setTimerType(Qt::CoarseTimer);

    connect(&m_maintenanceTimer, &QTimer::timeout, this, [this] {
        maintenance();
    });

    m_maintenanceTimer.start();
}

void ActivityTracker::setActive(bool active) {
    if (m_active == active) {
        return;
    }

    m_active = active;

    if (!m_active) {
        // Остановка модуля не должна создавать утверждений о том,
        // чем закончились незавершённые наблюдения.
        m_sessions.clear();
    }
}

bool ActivityTracker::isActive() const {
    return m_active;
}

bool ActivityTracker::setChatSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ChatActivitySettings &settings,
        QString *errorMessage) {
    ChatActivitySettings validated = settings;
    QString error;

    // Сначала проверяем настройки через отдельный объект истории не требуется:
    // ActivityHistory выполняет полную валидацию. До отключения функции завершаем
    // активные сессии, пока старая настройка ещё разрешает запись результата.
    if (!settings.enabled && m_history.chatSettings(accountKey, chatKey).enabled) {
        const auto keys = m_sessions.keys();
        const QDateTime now = QDateTime::currentDateTimeUtc();

        for (const auto &key : keys) {
            const auto session = m_sessions.value(key);
            if (session.accountKey == accountKey && session.chatKey == chatKey) {
                finishSession(
                    key,
                    now,
                    ActivityEndReason::StatusExpired,
                    false);
            }
        }
    }

    if (!m_history.setChatSettings(
            accountKey,
            chatKey,
            validated,
            &error)) {
        m_lastError = error;
        emit errorOccurred(accountKey, chatKey, error);
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    m_lastError.clear();
    if (errorMessage) {
        errorMessage->clear();
    }

    emit activityChanged(accountKey, chatKey);
    return true;
}

ChatActivitySettings ActivityTracker::chatSettings(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_history.chatSettings(accountKey, chatKey);
}

ActivityHistory *ActivityTracker::history() {
    return &m_history;
}

const ActivityHistory *ActivityTracker::history() const {
    return &m_history;
}

bool ActivityTracker::typingEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &observedAtUtc) {
    if (!validateContext(accountKey, chatKey, userKey, observedAtUtc)) {
        return false;
    }

    if (!m_active || !chatSettings(accountKey, chatKey).enabled) {
        return true;
    }

    const QDateTime observed = observedAtUtc.toUTC();
    const QString key = sessionKey(
        accountKey,
        chatKey,
        userKey,
        ActivityKind::Typing);

    const auto existing = m_sessions.constFind(key);
    if (existing != m_sessions.cend()) {
        const auto &session = existing.value();

        // Событие, полученное после истечения шестисекундного статуса,
        // начинает новую наблюдаемую сессию.
        if (observed >= session.expiresAtUtc()) {
            finishSession(
                key,
                session.expiresAtUtc(),
                ActivityEndReason::StatusExpired,
                false);
        } else {
            // Позднее или повторно доставленное старое событие не продлевает
            // сессию задним числом.
            if (observed < session.lastEventAtUtc) {
                return true;
            }

            auto &mutableSession = m_sessions[key];
            mutableSession.lastEventAtUtc = observed;
            m_lastError.clear();
            emit activityChanged(accountKey, chatKey);
            return true;
        }
    }

    ActiveActivity session;
    session.accountKey = accountKey;
    session.chatKey = chatKey;
    session.userKey = userKey;
    session.kind = ActivityKind::Typing;
    session.startedAtUtc = observed;
    session.lastEventAtUtc = observed;
    m_sessions.insert(key, session);

    m_lastError.clear();
    emit activityChanged(accountKey, chatKey);
    return true;
}

bool ActivityTracker::cancelEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &observedAtUtc) {
    if (!validateContext(accountKey, chatKey, userKey, observedAtUtc)) {
        return false;
    }

    if (!m_active || !chatSettings(accountKey, chatKey).enabled) {
        return true;
    }

    const QString key = sessionKey(
        accountKey,
        chatKey,
        userKey,
        ActivityKind::Typing);

    if (m_sessions.contains(key)) {
        finishSession(
            key,
            observedAtUtc.toUTC(),
            ActivityEndReason::CancelEvent,
            false);
    }

    m_lastError.clear();
    return true;
}

bool ActivityTracker::messageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &receivedAtUtc) {
    if (!validateContext(accountKey, chatKey, userKey, receivedAtUtc)) {
        return false;
    }

    if (!m_active || !chatSettings(accountKey, chatKey).enabled) {
        return true;
    }

    const QDateTime received = receivedAtUtc.toUTC();
    const QString key = sessionKey(
        accountKey,
        chatKey,
        userKey,
        ActivityKind::Typing);

    if (m_sessions.contains(key)) {
        finishSession(
            key,
            received,
            ActivityEndReason::MessageReceived,
            true);
    } else {
        m_history.markMessageReceived(
            accountKey,
            chatKey,
            userKey,
            received,
            kMessageCorrelationMilliseconds);
    }

    m_lastError.clear();
    emit activityChanged(accountKey, chatKey);
    return true;
}

void ActivityTracker::maintenance(const QDateTime &utcNow) {
    if (!utcNow.isValid()) {
        return;
    }

    const QDateTime now = utcNow.toUTC();

    if (m_active) {
        const auto keys = m_sessions.keys();

        for (const auto &key : keys) {
            const auto it = m_sessions.constFind(key);
            if (it == m_sessions.cend()) {
                continue;
            }

            const QDateTime expires = it.value().expiresAtUtc();
            if (now >= expires) {
                finishSession(
                    key,
                    expires,
                    ActivityEndReason::StatusExpired,
                    false);
            }
        }
    }

    m_history.purgeExpired(now);
}

QList<ActiveActivity> ActivityTracker::activeActivities(
        const QString &accountKey,
        const QString &chatKey) const {
    QList<ActiveActivity> result;

    for (const auto &session : std::as_const(m_sessions)) {
        if (session.accountKey == accountKey && session.chatKey == chatKey) {
            result.push_back(session);
        }
    }

    return result;
}

void ActivityTracker::clearChat(
        const QString &accountKey,
        const QString &chatKey) {
    discardChatSessions(accountKey, chatKey);
    m_history.clearChat(accountKey, chatKey);
    emit activityChanged(accountKey, chatKey);
}

void ActivityTracker::clearAccount(const QString &accountKey) {
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it.value().accountKey == accountKey) {
            it = m_sessions.erase(it);
        } else {
            ++it;
        }
    }

    m_history.clearAccount(accountKey);
}

void ActivityTracker::clearAll() {
    m_sessions.clear();
    m_history.clearAll();
}

QString ActivityTracker::lastError() const {
    return m_lastError;
}

QString ActivityTracker::sessionKey(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        ActivityKind kind) {
    return accountKey + QChar(0x1f)
        + chatKey + QChar(0x1f)
        + userKey + QChar(0x1f)
        + QString::number(static_cast<int>(kind));
}

bool ActivityTracker::validateContext(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &time) {
    if (accountKey.isEmpty() || chatKey.isEmpty() || userKey.isEmpty()) {
        return fail(
            accountKey,
            chatKey,
            QStringLiteral("Событие активности содержит пустой идентификатор."));
    }

    if (!time.isValid()) {
        return fail(
            accountKey,
            chatKey,
            QStringLiteral("Событие активности содержит некорректное время."));
    }

    return true;
}

void ActivityTracker::finishSession(
        const QString &key,
        const QDateTime &endedAtUtc,
        ActivityEndReason reason,
        bool receivedMessage) {
    const auto it = m_sessions.find(key);
    if (it == m_sessions.end()) {
        return;
    }

    const ActiveActivity session = it.value();
    m_sessions.erase(it);

    QDateTime ended = endedAtUtc.toUTC();
    if (!ended.isValid() || ended < session.startedAtUtc) {
        ended = session.startedAtUtc;
    }

    ActivityEvent event;
    event.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    event.accountKey = session.accountKey;
    event.chatKey = session.chatKey;
    event.userKey = session.userKey;
    event.kind = session.kind;
    event.startedAtUtc = session.startedAtUtc;
    event.endedAtUtc = ended;
    event.durationMilliseconds = qMax<qint64>(
        0,
        session.startedAtUtc.msecsTo(ended));
    event.endReason = reason;
    event.messageReceived = receivedMessage;

    if (receivedMessage) {
        // Полученное сообщение является корреляцией с активностью, а не
        // доказательством того, что именно этот набор привёл к сообщению.
        event.endReason = ActivityEndReason::MessageReceived;
    }

    if (m_history.append(event)) {
        emit eventRecorded(event);
    }

    emit activityChanged(session.accountKey, session.chatKey);
}

void ActivityTracker::discardChatSessions(
        const QString &accountKey,
        const QString &chatKey) {
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it.value().accountKey == accountKey
                && it.value().chatKey == chatKey) {
            it = m_sessions.erase(it);
        } else {
            ++it;
        }
    }
}

bool ActivityTracker::fail(
        const QString &accountKey,
        const QString &chatKey,
        const QString &message) {
    m_lastError = message;
    emit errorOccurred(accountKey, chatKey, message);
    return false;
}

} // namespace Mitaska
