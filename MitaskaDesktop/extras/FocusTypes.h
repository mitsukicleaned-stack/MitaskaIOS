#pragma once

#include <QDateTime>
#include <QSet>
#include <QString>
#include <QTime>

namespace Mitaska {

struct FocusHostState final {
    QSet<QString> hiddenCategories;
    bool notificationsSuppressed = false;
    QSet<QString> whitelist;

    friend bool operator==(
        const FocusHostState &left,
        const FocusHostState &right) = default;
};

struct FocusSchedule final {
    QString id;
    bool enabled = true;
    QSet<int> daysOfWeek; // 1 — понедельник, 7 — воскресенье.
    QTime start;
    int durationMinutes = 60;

    [[nodiscard]] bool isValid() const {
        if (id.isEmpty() || !start.isValid()
                || durationMinutes < 1 || durationMinutes > 24 * 60) {
            return false;
        }

        for (int day : daysOfWeek) {
            if (day < 1 || day > 7) {
                return false;
            }
        }
        return !daysOfWeek.isEmpty();
    }
};

struct FocusProfile final {
    QString id;
    QString title;
    QSet<QString> hiddenCategories;
    QSet<QString> importantContacts;
    QList<FocusSchedule> schedules;
};

struct FocusSessionInfo final {
    QString accountKey;
    QString profileId;
    QDateTime startedAtUtc;
    QDateTime endsAtUtc; // Невалидное значение — бессрочный режим.
};

enum class FocusError {
    None,
    InvalidProfile,
    InvalidSchedule,
    AlreadyActive,
    NotActive,
    HostUnavailable,
    HostFailed
};

struct FocusResult final {
    FocusError error = FocusError::None;
    QString message;

    [[nodiscard]] bool succeeded() const {
        return error == FocusError::None;
    }
};

} // namespace Mitaska
