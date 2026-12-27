#include "../TimeModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

class TestTime final : public QObject {
    Q_OBJECT

private slots:
    void localTimeAndDst();
    void nightRangeCrossingMidnight();
    void scheduleShowsBothTimes();
    void invalidAndAmbiguousLocalTimes();
    void settingsRoundTrip();
    void scheduleFractionalOffsetAndMilliseconds();
};

void TestTime::localTimeAndDst() {
    TimeService service;

    ContactTimeSettings settings;
    settings.timeZoneId = QStringLiteral("America/New_York");

    QString error;
    QVERIFY(service.setContactSettings("a", "chat", settings, &error));

    const auto winter = service.localTime(
        "a",
        "chat",
        QDateTime(QDate(2025, 1, 15), QTime(18, 0), Qt::UTC));

    const auto summer = service.localTime(
        "a",
        "chat",
        QDateTime(QDate(2025, 7, 15), QTime(18, 0), Qt::UTC));

    QVERIFY(winter.available);
    QVERIFY(summer.available);
    QCOMPARE(winter.contactOffsetSeconds, -5 * 3600);
    QCOMPARE(summer.contactOffsetSeconds, -4 * 3600);
    QVERIFY(!winter.daylightSavingTime);
    QVERIFY(summer.daylightSavingTime);
}

void TestTime::nightRangeCrossingMidnight() {
    QVERIFY(TimeService::isNight(QTime(23, 0), 22, 7));
    QVERIFY(TimeService::isNight(QTime(3, 0), 22, 7));
    QVERIFY(!TimeService::isNight(QTime(12, 0), 22, 7));
    QVERIFY(!TimeService::isNight(QTime(12, 0), 8, 8));
}

void TestTime::scheduleShowsBothTimes() {
    TimeService service;

    ContactTimeSettings settings;
    settings.timeZoneId = QStringLiteral("Europe/Berlin");
    QVERIFY(service.setContactSettings("a", "chat", settings));

    const auto preview = service.previewSchedule(
        "a",
        "chat",
        QStringLiteral("UTC"),
        QDate(2025, 1, 20),
        QTime(12, 0));

    QVERIFY(preview.available);
    QCOMPARE(preview.senderDateTime.time(), QTime(12, 0));
    QCOMPARE(preview.contactDateTime.time(), QTime(13, 0));
}

void TestTime::invalidAndAmbiguousLocalTimes() {
    TimeService service;

    ContactTimeSettings settings;
    settings.timeZoneId = QStringLiteral("UTC");
    QVERIFY(service.setContactSettings("a", "chat", settings));

    const auto nonexistent = service.previewSchedule(
        "a",
        "chat",
        QStringLiteral("America/New_York"),
        QDate(2025, 3, 9),
        QTime(2, 30));

    QVERIFY(!nonexistent.available);
    QVERIFY(nonexistent.nonexistentLocalTime);

    const auto ambiguous = service.previewSchedule(
        "a",
        "chat",
        QStringLiteral("America/New_York"),
        QDate(2025, 11, 2),
        QTime(1, 30));

    QVERIFY(ambiguous.available);
    QVERIFY(ambiguous.ambiguousLocalTime);
    QVERIFY(!ambiguous.warning.isEmpty());
}

void TestTime::scheduleFractionalOffsetAndMilliseconds() {
    TimeService service;
    QVERIFY(service.setContactSettings("a", "chat", {QStringLiteral("UTC")}));
    const auto p = service.previewSchedule("a", "chat", "Asia/Kolkata",
        QDate(2025, 1, 20), QTime(12, 0, 15, 123));
    QVERIFY(p.available);
    QVERIFY(!p.ambiguousLocalTime);
    QCOMPARE(p.senderDateTime.time(), QTime(12, 0, 15, 123));
    QCOMPARE(p.contactDateTime.time(), QTime(6, 30, 15, 123));
    const auto overlap = service.previewSchedule("a", "chat", "America/New_York",
        QDate(2025, 11, 2), QTime(1, 30, 15, 123));
    QVERIFY(overlap.available);
    QVERIFY(overlap.ambiguousLocalTime);
    QCOMPARE(overlap.contactDateTime.time(), QTime(5, 30, 15, 123));
    const auto gap = service.previewSchedule("a", "chat", "America/New_York",
        QDate(2025, 3, 9), QTime(2, 30, 15, 123));
    QVERIFY(!gap.available && gap.nonexistentLocalTime);
}

void TestTime::settingsRoundTrip() {
    TimeModule source;
    source.start();

    ContactTimeSettings settings;
    settings.timeZoneId = QStringLiteral("Asia/Tokyo");
    settings.nightStartHour = 23;
    settings.nightEndHour = 6;

    QString error;
    QVERIFY(source.service()->setContactSettings(
        "a",
        "chat",
        settings,
        &error));

    const auto json = source.exportSettings("a");

    TimeModule restored;
    restored.start();
    QVERIFY(restored.importSettings("a", json, &error));

    const auto loaded = restored.service()->contactSettings("a", "chat");
    QCOMPARE(loaded.timeZoneId, settings.timeZoneId);
    QCOMPARE(loaded.nightStartHour, 23);
    QCOMPARE(loaded.nightEndHour, 6);
}

QTEST_GUILESS_MAIN(TestTime)
#include "tst_Time.moc"
