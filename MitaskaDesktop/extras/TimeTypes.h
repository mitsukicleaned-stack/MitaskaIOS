#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>

namespace Mitaska {

struct ContactTimeSettings final {
    QString timeZoneId;
    bool showLocalTime = true;
    bool nightIndicator = true;
    int nightStartHour = 22;
    int nightEndHour = 7;

    [[nodiscard]] bool hasValidNightRange() const {
        return nightStartHour >= 0 && nightStartHour <= 23
            && nightEndHour >= 0 && nightEndHour <= 23;
    }
};

struct LocalTimeInfo final {
    bool available = false;
    QString timeZoneId;
    QDateTime localDateTime;
    QString timeText;
    QString differenceText;
    int contactOffsetSeconds = 0;
    int differenceSeconds = 0;
    bool daylightSavingTime = false;
    bool night = false;
    QString error;
};

struct ScheduleTimePreview final {
    bool available = false;
    bool ambiguousLocalTime = false;
    bool nonexistentLocalTime = false;
    QDateTime senderDateTime;
    QDateTime contactDateTime;
    QString senderText;
    QString contactText;
    QString warning;
    QString error;
};

class TimeService;

} // namespace Mitaska
