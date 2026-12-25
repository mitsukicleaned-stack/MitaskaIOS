#pragma once

#include <QDateTime>
#include <QString>

#include <functional>

namespace Mitaska {

enum class ActivityKind {
    Typing
};

enum class ActivityEndReason {
    StatusExpired,
    CancelEvent,
    MessageReceived
};

struct ActivityEvent final {
    QString id;
    QString accountKey;
    QString chatKey;
    QString userKey;
    ActivityKind kind = ActivityKind::Typing;
    QDateTime startedAtUtc;
    QDateTime endedAtUtc;
    qint64 durationMilliseconds = 0;
    ActivityEndReason endReason = ActivityEndReason::StatusExpired;
    bool messageReceived = false;
};

struct ChatActivitySettings final {
    bool enabled = false;
    int retentionHours = 24;
    int maximumEvents = 500;
};

struct ActiveActivity final {
    QString accountKey;
    QString chatKey;
    QString userKey;
    ActivityKind kind = ActivityKind::Typing;
    QDateTime startedAtUtc;
    QDateTime lastEventAtUtc;
    [[nodiscard]] QDateTime expiresAtUtc() const {
        return lastEventAtUtc.addSecs(6);
    }
};
} // namespace Mitaska
