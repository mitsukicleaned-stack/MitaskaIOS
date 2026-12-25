#pragma once

#include "RecordingTypes.h"

#include <QHash>
#include <QList>

namespace Mitaska {

class RecordingHistory final {
public:
    bool append(const RecordingEvent &event);

    bool markMediaReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind messageKind,
        const QDateTime &receivedAtUtc,
        qint64 correlationWindowMilliseconds);

    [[nodiscard]] QList<RecordingEvent> events(
        const QString &accountKey,
        const QString &chatKey) const;

    void trim(
        const QString &accountKey,
        const QString &chatKey,
        int maximumEvents);

    void purgeExpired(
        const QDateTime &utcNow,
        int retentionHours);

    void clearChat(const QString &accountKey, const QString &chatKey);
    void clearAccount(const QString &accountKey);
    void clearAll();

private:
    [[nodiscard]] static QString contextKey(
        const QString &accountKey,
        const QString &chatKey);

    [[nodiscard]] static bool compatible(
        RecordingKind activity,
        RecordingKind message);

    QHash<QString, QList<RecordingEvent>> m_events;
};

} // namespace Mitaska
