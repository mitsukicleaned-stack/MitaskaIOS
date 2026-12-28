#pragma once

#include <QDateTime>
#include <QString>

namespace Mitaska {

enum class RecordingKind {
    Voice,
    Round,
    Video,
    Upload
};

enum class RecordingEndReason {
    StatusExpired,
    CancelEvent,
    MediaReceived
};

struct RecordingSettings final {
    bool enabled = false;
    int retentionHours = 24;
    int maximumEventsPerChat = 500;
};

struct ActiveRecording final {
    QString accountKey;
    QString chatKey;
    QString userKey;
    RecordingKind kind = RecordingKind::Voice;
    QDateTime startedAtUtc;
    QDateTime lastEventAtUtc;

    [[nodiscard]] QDateTime expiresAtUtc() const {
        return lastEventAtUtc.addSecs(6);
    }
};

struct RecordingEvent final {
    QString id;
    QString accountKey;
    QString chatKey;
    QString userKey;
    RecordingKind kind = RecordingKind::Voice;
    QDateTime startedAtUtc;
    QDateTime endedAtUtc;
    qint64 durationMilliseconds = 0;
    RecordingEndReason endReason = RecordingEndReason::StatusExpired;
    bool mediaReceived = false;
};

} // namespace Mitaska
