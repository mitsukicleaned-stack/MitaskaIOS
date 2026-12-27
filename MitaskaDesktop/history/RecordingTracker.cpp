#include "RecordingTracker.h"

#include <QUuid>

namespace Mitaska {
namespace {

constexpr qint64 kCorrelationWindow = 15 * 60 * 1000;

bool validContext(
        const QString &account,
        const QString &chat,
        const QString &user,
        const QDateTime &time) {
    return !account.isEmpty()
        && !chat.isEmpty()
        && !user.isEmpty()
        && time.isValid();
}

} // namespace

RecordingTracker::RecordingTracker(QObject *parent)
    : QObject(parent) {
    m_timer.setInterval(250);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        maintenance();
    });
    m_timer.start();
}

void RecordingTracker::setActive(bool active) {
    if (m_active == active) {
        return;
    }

    m_active = active;
    if (!active) {
        m_sessions.clear();
    }
}

bool RecordingTracker::isActive() const {
    return m_active;
}

bool RecordingTracker::setSettings(
        const QString &accountKey,
        const RecordingSettings &settings,
        QString *errorMessage) {
    if (accountKey.isEmpty()
            || settings.retentionHours < 1
            || settings.retentionHours > 24 * 365
            || settings.maximumEventsPerChat < 1
            || settings.maximumEventsPerChat > 10000) {
        return fail(QStringLiteral("Некорректные настройки Recording History."));
    }

    m_settings.insert(accountKey, settings);
    m_history.trim(
        accountKey,
        QString(),
        settings.maximumEventsPerChat);

    // Ограничение применяется ко всем чатам аккаунта при очистке.
    m_history.purgeExpired(
        QDateTime::currentDateTimeUtc(),
        settings.retentionHours);

    if (errorMessage) {
        errorMessage->clear();
    }
    m_lastError.clear();
    return true;
}

RecordingSettings RecordingTracker::settings(
        const QString &accountKey) const {
    return m_settings.value(accountKey);
}

RecordingHistory *RecordingTracker::history() {
    return &m_history;
}

const RecordingHistory *RecordingTracker::history() const {
    return &m_history;
}

QString RecordingTracker::sessionKey(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind) {
    return accountKey + QChar(0x1f)
        + chatKey + QChar(0x1f)
        + userKey + QChar(0x1f)
        + QString::number(static_cast<int>(kind));
}

bool RecordingTracker::recordingEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind,
        const QDateTime &observedAtUtc) {
    if (!validContext(accountKey, chatKey, userKey, observedAtUtc)) {
        return fail(QStringLiteral("Некорректное событие записи."));
    }

    if (!m_active || !settings(accountKey).enabled) {
        return true;
    }

    const QDateTime observed = observedAtUtc.toUTC();
    const QString key = sessionKey(accountKey, chatKey, userKey, kind);
    const auto existing = m_sessions.constFind(key);

    if (existing != m_sessions.cend()) {
        if (observed < existing->lastEventAtUtc) {
            return true;
        }

        if (observed >= existing->expiresAtUtc()) {
            finish(
                key,
                existing->expiresAtUtc(),
                RecordingEndReason::StatusExpired,
                false);
        } else {
            m_sessions[key].lastEventAtUtc = observed;
            emit changed(accountKey, chatKey);
            return true;
        }
    }

    m_sessions.insert(key, ActiveRecording{
        .accountKey = accountKey,
        .chatKey = chatKey,
        .userKey = userKey,
        .kind = kind,
        .startedAtUtc = observed,
        .lastEventAtUtc = observed
    });

    emit changed(accountKey, chatKey);
    return true;
}

bool RecordingTracker::cancelEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind,
        const QDateTime &observedAtUtc) {
    if (!validContext(accountKey, chatKey, userKey, observedAtUtc)) {
        return fail(QStringLiteral("Некорректное cancel-событие записи."));
    }

    if (!m_active || !settings(accountKey).enabled) {
        return true;
    }

    finish(
        sessionKey(accountKey, chatKey, userKey, kind),
        observedAtUtc.toUTC(),
        RecordingEndReason::CancelEvent,
        false);
    return true;
}

bool RecordingTracker::mediaMessageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind messageKind,
        const QDateTime &receivedAtUtc) {
    if (!validContext(accountKey, chatKey, userKey, receivedAtUtc)) {
        return fail(QStringLiteral("Некорректное событие входящего медиа."));
    }

    if (!m_active || !settings(accountKey).enabled) {
        return true;
    }

    const QDateTime received = receivedAtUtc.toUTC();

    // Сначала завершается активная сессия точного типа, затем upload.
    const QList<RecordingKind> candidates{
        messageKind,
        RecordingKind::Upload
    };

    for (const auto kind : candidates) {
        if (kind == RecordingKind::Upload
                && messageKind == RecordingKind::Upload) {
            continue;
        }

        const QString key = sessionKey(accountKey, chatKey, userKey, kind);
        if (m_sessions.contains(key)) {
            finish(
                key,
                received,
                RecordingEndReason::MediaReceived,
                true);
            emit changed(accountKey, chatKey);
            return true;
        }
    }

    m_history.markMediaReceived(
        accountKey,
        chatKey,
        userKey,
        messageKind,
        received,
        kCorrelationWindow);

    emit changed(accountKey, chatKey);
    return true;
}

bool RecordingTracker::finish(
        const QString &key,
        const QDateTime &endedAtUtc,
        RecordingEndReason reason,
        bool mediaReceived) {
    const auto it = m_sessions.find(key);
    if (it == m_sessions.end()) {
        return false;
    }

    const auto session = it.value();
    m_sessions.erase(it);

    const QDateTime end = endedAtUtc < session.startedAtUtc
        ? session.startedAtUtc
        : endedAtUtc;

    RecordingEvent event;
    event.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    event.accountKey = session.accountKey;
    event.chatKey = session.chatKey;
    event.userKey = session.userKey;
    event.kind = session.kind;
    event.startedAtUtc = session.startedAtUtc;
    event.endedAtUtc = end;
    event.durationMilliseconds = session.startedAtUtc.msecsTo(end);
    event.endReason = reason;
    event.mediaReceived = mediaReceived;

    if (m_history.append(event)) {
        m_history.trim(
            event.accountKey,
            event.chatKey,
            settings(event.accountKey).maximumEventsPerChat);
        emit eventRecorded(event);
    }

    emit changed(event.accountKey, event.chatKey);
    return true;
}

void RecordingTracker::maintenance(const QDateTime &utcNow) {
    if (!utcNow.isValid()) {
        return;
    }

    const QDateTime now = utcNow.toUTC();
    const auto keys = m_sessions.keys();

    for (const auto &key : keys) {
        const auto session = m_sessions.value(key);
        if (now >= session.expiresAtUtc()) {
            finish(
                key,
                session.expiresAtUtc(),
                RecordingEndReason::StatusExpired,
                false);
        }
    }

    const auto accounts = m_settings.keys();
    for (const auto &account : accounts) {
        m_history.purgeExpired(now, m_settings[account].retentionHours);
    }
}

QList<ActiveRecording> RecordingTracker::activeRecordings(
        const QString &accountKey,
        const QString &chatKey) const {
    QList<ActiveRecording> result;

    for (const auto &session : std::as_const(m_sessions)) {
        if (session.accountKey == accountKey
                && session.chatKey == chatKey) {
            result.push_back(session);
        }
    }
    return result;
}

void RecordingTracker::clearChat(const QString &accountKey,const QString &chatKey) {
    for (auto it=m_sessions.begin();it!=m_sessions.end();) {
        if (it.value().accountKey==accountKey && it.value().chatKey==chatKey)
            it=m_sessions.erase(it);
        else ++it;
    }
    m_history.clearChat(accountKey,chatKey);
    emit changed(accountKey,chatKey);
}

void RecordingTracker::clearAccount(const QString &accountKey) {
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it.value().accountKey == accountKey) {
            it = m_sessions.erase(it);
        } else {
            ++it;
        }
    }

    m_history.clearAccount(accountKey);
    m_settings.remove(accountKey);
}

void RecordingTracker::clearAll() {
    m_sessions.clear();
    m_history.clearAll();
}

QString RecordingTracker::lastError() const {
    return m_lastError;
}

bool RecordingTracker::fail(const QString &message) {
    m_lastError = message;
    emit errorOccurred(message);
    return false;
}

} // namespace Mitaska
