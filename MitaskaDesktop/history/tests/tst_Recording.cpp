#include "../RecordingModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

class TestRecording final : public QObject {
    Q_OBJECT

private slots:
    void repeatedRecordingExpiresAfterSixSeconds();
    void voiceMessageCorrelation();
    void delayedMessageCorrelation();
    void genericUploadCorrelation();
    void retentionAndSettings();
};

void TestRecording::repeatedRecordingExpiresAfterSixSeconds() {
    RecordingTracker tracker;
    tracker.setActive(true);
    QVERIFY(tracker.setSettings("a", {true, 24, 100}));

    const QDateTime start(QDate(2025, 4, 1), QTime(18, 42), Qt::UTC);
    tracker.recordingEvent(
        "a", "chat", "user", RecordingKind::Voice, start);
    tracker.recordingEvent(
        "a", "chat", "user", RecordingKind::Voice, start.addSecs(5));

    tracker.maintenance(start.addSecs(10));
    QVERIFY(tracker.history()->events("a", "chat").isEmpty());

    tracker.maintenance(start.addSecs(11));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().durationMilliseconds, qint64(11000));
    QVERIFY(!events.first().mediaReceived);
}

void TestRecording::voiceMessageCorrelation() {
    RecordingTracker tracker;
    tracker.setActive(true);
    tracker.setSettings("a", {true, 24, 100});

    const QDateTime start(QDate(2025, 4, 2), QTime(19, 1), Qt::UTC);
    tracker.recordingEvent(
        "a", "chat", "user", RecordingKind::Round, start);
    tracker.mediaMessageReceived(
        "a", "chat", "user", RecordingKind::Round, start.addSecs(15));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().durationMilliseconds, qint64(15000));
    QVERIFY(events.first().mediaReceived);
    QCOMPARE(
        events.first().endReason,
        RecordingEndReason::MediaReceived);
}

void TestRecording::delayedMessageCorrelation() {
    RecordingTracker tracker;
    tracker.setActive(true);
    tracker.setSettings("a", {true, 24, 100});

    const QDateTime start(QDate(2025, 4, 3), QTime(20, 0), Qt::UTC);
    tracker.recordingEvent(
        "a", "chat", "user", RecordingKind::Video, start);
    tracker.maintenance(start.addSecs(6));
    tracker.mediaMessageReceived(
        "a", "chat", "user", RecordingKind::Video, start.addSecs(60));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QVERIFY(events.first().mediaReceived);
}

void TestRecording::genericUploadCorrelation() {
    RecordingTracker tracker;
    tracker.setActive(true);
    QVERIFY(tracker.setSettings("a", {true,24,100}));
    const auto now=QDateTime::currentDateTimeUtc();
    tracker.recordingEvent("a","chat","user",RecordingKind::Upload,now);
    tracker.mediaMessageReceived("a","chat","user",RecordingKind::Upload,now.addSecs(2));
    const auto events=tracker.history()->events("a","chat");
    QCOMPARE(events.size(),1);
    QCOMPARE(events.first().kind,RecordingKind::Upload);
    QVERIFY(events.first().mediaReceived);
    QVERIFY(tracker.activeRecordings("a","chat").isEmpty());
}

void TestRecording::retentionAndSettings() {
    RecordingModule source;
    QString error;

    QVERIFY(source.importSettings("a", QJsonObject{
        {"enabled", true},
        {"retentionHours", 48},
        {"maximumEvents", 50}
    }, &error));

    RecordingModule restored;
    QVERIFY(restored.importSettings(
        "a",
        source.exportSettings("a"),
        &error));

    const auto settings = restored.tracker()->settings("a");
    QVERIFY(settings.enabled);
    QCOMPARE(settings.retentionHours, 48);
    QCOMPARE(settings.maximumEventsPerChat, 50);
}

QTEST_GUILESS_MAIN(TestRecording)
#include "tst_Recording.moc"
