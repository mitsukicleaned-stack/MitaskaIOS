#include "RecordingHistory.h"

#include <QUuid>

namespace Mitaska {

QString RecordingHistory::contextKey(
        const QString &accountKey,
        const QString &chatKey) {
    return accountKey + QChar(0x1f) + chatKey;
}

bool RecordingHistory::compatible(
        RecordingKind activity,
        RecordingKind message) {
    return activity == message || activity == RecordingKind::Upload;
}

bool RecordingHistory::append(const RecordingEvent &event) {
    if (event.accountKey.isEmpty()
            || event.chatKey.isEmpty()
            || event.userKey.isEmpty()
            || !event.startedAtUtc.isValid()
            || !event.endedAtUtc.isValid()
            || event.endedAtUtc < event.startedAtUtc) {
        return false;
    }

    auto copy = event;
    if (copy.id.isEmpty()) {
        copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    copy.durationMilliseconds = qMax<qint64>(
        0,
        copy.startedAtUtc.msecsTo(copy.endedAtUtc));

    m_events[contextKey(copy.accountKey, copy.chatKey)].push_back(copy);
    return true;
}

bool RecordingHistory::markMediaReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind messageKind,
        const QDateTime &receivedAtUtc,
        qint64 correlationWindowMilliseconds) {
    if (!receivedAtUtc.isValid() || correlationWindowMilliseconds < 0) {
        return false;
    }

    const auto it = m_events.find(contextKey(accountKey, chatKey));
    if (it == m_events.end()) {
        return false;
    }

    // Сначала ищется точное соответствие типа, затем общий upload.
    for (int pass = 0; pass < 2; ++pass) {
        for (auto event = it.value().rbegin();
                event != it.value().rend(); ++event) {
            if (event->userKey != userKey || event->mediaReceived) {
                continue;
            }

            const bool typeMatches = pass == 0
                ? event->kind == messageKind
                : event->kind == RecordingKind::Upload;

            if (!typeMatches || !compatible(event->kind, messageKind)) {
                continue;
            }

            const qint64 delay = event->endedAtUtc.msecsTo(receivedAtUtc);
            if (delay < 0 || delay > correlationWindowMilliseconds) {
                return false;
            }

            event->mediaReceived = true;
            event->endReason = RecordingEndReason::MediaReceived;
            return true;
        }
    }

    return false;
}

QList<RecordingEvent> RecordingHistory::events(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_events.value(contextKey(accountKey, chatKey));
}

void RecordingHistory::trim(
        const QString &accountKey,
        const QString &chatKey,
        int maximumEvents) {
    const auto key = contextKey(accountKey, chatKey);
    const auto it = m_events.find(key);
    if (it == m_events.end()) {
        return;
    }

    while (it.value().size() > qMax(1, maximumEvents)) {
        it.value().removeFirst();
    }

    if (it.value().isEmpty()) {
        m_events.erase(it);
    }
}

void RecordingHistory::purgeExpired(
        const QDateTime &utcNow,
        int retentionHours) {
    if (!utcNow.isValid()) {
        return;
    }

    const qint64 retention = qint64(qMax(1, retentionHours))
        * 60 * 60 * 1000;

    for (auto chat = m_events.begin(); chat != m_events.end();) {
        for (auto event = chat.value().begin();
                event != chat.value().end();) {
            if (event->endedAtUtc.msecsTo(utcNow) >= retention) {
                event = chat.value().erase(event);
            } else {
                ++event;
            }
        }

        if (chat.value().isEmpty()) {
            chat = m_events.erase(chat);
        } else {
            ++chat;
        }
    }
}

void RecordingHistory::clearChat(
        const QString &accountKey,
        const QString &chatKey) {
    m_events.remove(contextKey(accountKey, chatKey));
}

void RecordingHistory::clearAccount(const QString &accountKey) {
    const QString prefix = accountKey + QChar(0x1f);

    for (auto it = m_events.begin(); it != m_events.end();) {
        if (it.key().startsWith(prefix)) {
            it = m_events.erase(it);
        } else {
            ++it;
        }
    }
}

void RecordingHistory::clearAll() {
    m_events.clear();
}

} // namespace Mitaska
