#pragma once

#include "TimeTypes.h"

#include <QDate>
#include <QObject>
#include <QTime>
#include <QTimer>

namespace Mitaska {

class TimeService final : public QObject {
    Q_OBJECT

public:
    explicit TimeService(QObject *parent = nullptr);

    bool setContactSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ContactTimeSettings &settings,
        QString *errorMessage = nullptr);

    void clearContact(
        const QString &accountKey,
        const QString &chatKey);

    void clearAccount(const QString &accountKey);

    [[nodiscard]] ContactTimeSettings contactSettings(
        const QString &accountKey,
        const QString &chatKey) const;

    [[nodiscard]] QHash<QString, ContactTimeSettings> accountSettings(
        const QString &accountKey) const;

    [[nodiscard]] LocalTimeInfo localTime(
        const QString &accountKey,
        const QString &chatKey,
        const QDateTime &utcNow = QDateTime::currentDateTimeUtc()) const;

    [[nodiscard]] ScheduleTimePreview previewSchedule(
        const QString &accountKey,
        const QString &chatKey,
        const QString &senderTimeZoneId,
        const QDate &localDate,
        const QTime &localTime) const;

    [[nodiscard]] static bool isNight(
        const QTime &localTime,
        int nightStartHour,
        int nightEndHour);

    [[nodiscard]] static QString formatDifference(int differenceSeconds);

signals:
    void contactChanged(
        const QString &accountKey,
        const QString &chatKey);

    // Подписчики обновляют видимые часы без создания собственных таймеров.
    void displaysRefreshRequested();

private:
    [[nodiscard]] static QString contextKey(
        const QString &accountKey,
        const QString &chatKey);

    QHash<QString, ContactTimeSettings> m_settings;
    QTimer m_refreshTimer;
};

} // namespace Mitaska
