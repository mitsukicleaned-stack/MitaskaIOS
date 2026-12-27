#include "TimeService.h"

#include <QTimeZone>

#include <algorithm>

namespace Mitaska {
namespace {

[[nodiscard]] QString formatDateTime(const QDateTime &value) {
    return value.toString(QStringLiteral("dd.MM.yyyy HH:mm"));
}

// Разрешение локального времени выполняется перебором возможных UTC-моментов.
// Это позволяет отличить обычное время от повторяющегося времени при переводе
// часов назад и от несуществующего времени при переводе часов вперёд.
[[nodiscard]] QList<qint64> localTimeCandidates(
        const QDate &date,
        const QTime &time,
        const QTimeZone &zone) {
    QList<qint64> result;

    const QDateTime approximateUtc(date, time, Qt::UTC);
    const auto approximate = approximateUtc.toMSecsSinceEpoch();
    const auto from = approximateUtc.addDays(-2);
    const auto to = approximateUtc.addDays(2);

    // Enumerate the actual offsets around the target date rather than assuming
    // offsets are multiples of five minutes. Preserve sub-second precision.
    QList<int> offsets{zone.offsetFromUtc(from), zone.offsetFromUtc(to)};
    for (const auto &transition : zone.transitions(from, to))
        offsets.append(transition.offsetFromUtc);

    for (const auto offset : offsets) {
        const auto candidate = approximate - qint64(offset) * 1000;
        const auto local = QDateTime::fromMSecsSinceEpoch(candidate, Qt::UTC)
            .toTimeZone(zone);
        if (local.date() == date && local.time() == time)
            result.push_back(candidate);
    }

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace

TimeService::TimeService(QObject *parent)
    : QObject(parent) {
    m_refreshTimer.setInterval(30'000);
    m_refreshTimer.setTimerType(Qt::VeryCoarseTimer);

    connect(
        &m_refreshTimer,
        &QTimer::timeout,
        this,
        &TimeService::displaysRefreshRequested);

    m_refreshTimer.start();
}

bool TimeService::setContactSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ContactTimeSettings &settings,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (accountKey.isEmpty() || chatKey.isEmpty()) {
        return fail(QStringLiteral("Не указан аккаунт или чат."));
    }

    if (!QTimeZone::isTimeZoneIdAvailable(settings.timeZoneId.toUtf8())) {
        return fail(QStringLiteral("Неизвестный идентификатор часового пояса."));
    }

    if (!settings.hasValidNightRange()) {
        return fail(QStringLiteral("Некорректные границы ночного времени."));
    }

    m_settings.insert(contextKey(accountKey, chatKey), settings);

    if (errorMessage) {
        errorMessage->clear();
    }

    emit contactChanged(accountKey, chatKey);
    return true;
}

void TimeService::clearContact(
        const QString &accountKey,
        const QString &chatKey) {
    if (m_settings.remove(contextKey(accountKey, chatKey)) != 0) {
        emit contactChanged(accountKey, chatKey);
    }
}

void TimeService::clearAccount(const QString &accountKey) {
    const QString prefix = accountKey + QChar(0x1f);

    for (auto it = m_settings.begin(); it != m_settings.end();) {
        if (it.key().startsWith(prefix)) {
            it = m_settings.erase(it);
        } else {
            ++it;
        }
    }
}

ContactTimeSettings TimeService::contactSettings(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_settings.value(contextKey(accountKey, chatKey));
}

QHash<QString, ContactTimeSettings> TimeService::accountSettings(
        const QString &accountKey) const {
    QHash<QString, ContactTimeSettings> result;
    const QString prefix = accountKey + QChar(0x1f);

    for (auto it = m_settings.cbegin(); it != m_settings.cend(); ++it) {
        if (it.key().startsWith(prefix)) {
            result.insert(it.key().mid(prefix.size()), it.value());
        }
    }

    return result;
}

LocalTimeInfo TimeService::localTime(
        const QString &accountKey,
        const QString &chatKey,
        const QDateTime &utcNow) const {
    LocalTimeInfo result;

    const auto settings = contactSettings(accountKey, chatKey);
    if (settings.timeZoneId.isEmpty()) {
        result.error = QStringLiteral("Часовой пояс собеседника не задан.");
        return result;
    }

    if (!settings.showLocalTime) {
        result.error = QStringLiteral("Отображение местного времени отключено.");
        return result;
    }

    const QTimeZone contactZone(settings.timeZoneId.toUtf8());
    if (!contactZone.isValid() || !utcNow.isValid()) {
        result.error = QStringLiteral("Некорректный часовой пояс или время.");
        return result;
    }

    const QDateTime nowUtc = utcNow.toUTC();
    const QDateTime contactNow = nowUtc.toTimeZone(contactZone);
    const QDateTime ownNow = nowUtc.toLocalTime();

    const int ownOffset = ownNow.offsetFromUtc();
    const int contactOffset = contactNow.offsetFromUtc();
    const int difference = contactOffset - ownOffset;

    result.available = true;
    result.timeZoneId = settings.timeZoneId;
    result.localDateTime = contactNow;
    result.timeText = contactNow.toString(QStringLiteral("HH:mm"));
    result.contactOffsetSeconds = contactOffset;
    result.differenceSeconds = difference;
    result.differenceText = formatDifference(difference);
    result.daylightSavingTime = contactZone.isDaylightTime(contactNow);
    result.night = settings.nightIndicator
        && isNight(
            contactNow.time(),
            settings.nightStartHour,
            settings.nightEndHour);

    return result;
}

ScheduleTimePreview TimeService::previewSchedule(
        const QString &accountKey,
        const QString &chatKey,
        const QString &senderTimeZoneId,
        const QDate &localDate,
        const QTime &localTime) const {
    ScheduleTimePreview result;

    const auto settings = contactSettings(accountKey, chatKey);
    const QTimeZone senderZone(senderTimeZoneId.toUtf8());

    if (!senderZone.isValid()) {
        result.error = QStringLiteral("Некорректный часовой пояс отправителя.");
        return result;
    }

    if (!QTimeZone::isTimeZoneIdAvailable(settings.timeZoneId.toUtf8())) {
        result.error = QStringLiteral("Часовой пояс собеседника не задан.");
        return result;
    }

    if (!localDate.isValid() || !localTime.isValid()) {
        result.error = QStringLiteral("Некорректные дата или время.");
        return result;
    }

    const QTimeZone contactZone(settings.timeZoneId.toUtf8());
    const auto candidates = localTimeCandidates(
        localDate,
        localTime,
        senderZone);

    if (candidates.isEmpty()) {
        result.nonexistentLocalTime = true;
        result.error = QStringLiteral(
            "Такое локальное время не существует из-за перевода часов.");
        return result;
    }

    result.ambiguousLocalTime = candidates.size() > 1;
    result.senderDateTime = QDateTime::fromMSecsSinceEpoch(
        candidates.constFirst(),
        senderZone);
    result.contactDateTime = result.senderDateTime.toTimeZone(contactZone);
    result.available = true;
    result.senderText = formatDateTime(result.senderDateTime);
    result.contactText = formatDateTime(result.contactDateTime);

    if (result.ambiguousLocalTime) {
        result.warning = QStringLiteral(
            "Локальное время повторяется из-за перевода часов. "
            "Выбран первый возможный момент; подтвердите его перед планированием.");
    }

    return result;
}

bool TimeService::isNight(
        const QTime &localTime,
        int nightStartHour,
        int nightEndHour) {
    if (!localTime.isValid()
            || nightStartHour < 0 || nightStartHour > 23
            || nightEndHour < 0 || nightEndHour > 23
            || nightStartHour == nightEndHour) {
        return false;
    }

    const int hour = localTime.hour();

    if (nightStartHour < nightEndHour) {
        return hour >= nightStartHour && hour < nightEndHour;
    }

    // Диапазон пересекает полночь, например 22:00–07:00.
    return hour >= nightStartHour || hour < nightEndHour;
}

QString TimeService::formatDifference(int differenceSeconds) {
    if (differenceSeconds == 0) {
        return QStringLiteral("Время совпадает");
    }

    const QString sign = differenceSeconds > 0
        ? QStringLiteral("+")
        : QStringLiteral("−");

    int absolute = std::abs(differenceSeconds);
    const int hours = absolute / 3600;
    absolute %= 3600;
    const int minutes = absolute / 60;

    if (minutes == 0) {
        return QStringLiteral("%1%2 ч").arg(sign).arg(hours);
    }

    return QStringLiteral("%1%2 ч %3 мин")
        .arg(sign)
        .arg(hours)
        .arg(minutes);
}

QString TimeService::contextKey(
        const QString &accountKey,
        const QString &chatKey) {
    return accountKey + QChar(0x1f) + chatKey;
}

} // namespace Mitaska
