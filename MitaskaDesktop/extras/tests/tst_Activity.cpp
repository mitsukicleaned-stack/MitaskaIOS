#include "../ActivityModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

class TestActivity final : public QObject {
    Q_OBJECT

private slots:
    void typingExpiresAfterSixSeconds();
    void repeatedEventsExtendSingleSession();
    void cancelDoesNotImplyIntentionalCancellation();
    void receivedMessageIsCorrelated();
    void retentionAndPerChatSettings();
    void settingsRoundTrip();
};

void TestActivity::typingExpiresAfterSixSeconds() {
    ActivityTracker tracker;
    tracker.setActive(true);

    QVERIFY(tracker.setChatSettings(
        "a",
        "chat",
        ChatActivitySettings{
            .enabled = true,
            .retentionHours = 24,
            .maximumEvents = 100
        }));

    const QDateTime start(QDate(2025, 1, 1), QTime(15, 32), Qt::UTC);
    QVERIFY(tracker.typingEvent("a", "chat", "user", start));

    tracker.maintenance(start.addMSecs(5999));
    QCOMPARE(tracker.history()->events("a", "chat").size(), 0);
    QCOMPARE(tracker.activeActivities("a", "chat").size(), 1);

    tracker.maintenance(start.addMSecs(6000));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().durationMilliseconds, qint64(6000));
    QCOMPARE(events.first().endReason, ActivityEndReason::StatusExpired);
    QVERIFY(!events.first().messageReceived);
}

void TestActivity::repeatedEventsExtendSingleSession() {
    ActivityTracker tracker;
    tracker.setActive(true);
    tracker.setChatSettings(
        "a",
        "chat",
        ChatActivitySettings{true, 24, 100});

    const QDateTime start(QDate(2025, 2, 1), QTime(12, 0), Qt::UTC);

    tracker.typingEvent("a", "chat", "user", start);
    tracker.typingEvent("a", "chat", "user", start.addSecs(5));

    tracker.maintenance(start.addSecs(10));
    QVERIFY(tracker.history()->events("a", "chat").isEmpty());

    tracker.maintenance(start.addSecs(11));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().startedAtUtc, start);
    QCOMPARE(events.first().endedAtUtc, start.addSecs(11));
    QCOMPARE(events.first().durationMilliseconds, qint64(11000));
}

void TestActivity::cancelDoesNotImplyIntentionalCancellation() {
    ActivityTracker tracker;
    tracker.setActive(true);
    tracker.setChatSettings(
        "a",
        "chat",
        ChatActivitySettings{true, 24, 100});

    const QDateTime start(QDate(2025, 2, 2), QTime(18, 0), Qt::UTC);
    tracker.typingEvent("a", "chat", "user", start);
    tracker.cancelEvent("a", "chat", "user", start.addSecs(3));

    const auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().endReason, ActivityEndReason::CancelEvent);
    QVERIFY(!events.first().messageReceived);
    QCOMPARE(events.first().durationMilliseconds, qint64(3000));
}

void TestActivity::receivedMessageIsCorrelated() {
    ActivityTracker tracker;
    tracker.setActive(true);
    tracker.setChatSettings(
        "a",
        "chat",
        ChatActivitySettings{true, 24, 100});

    const QDateTime start(QDate(2025, 2, 3), QTime(18, 0), Qt::UTC);
    tracker.typingEvent("a", "chat", "user", start);
    tracker.messageReceived("a", "chat", "user", start.addSecs(4));

    auto events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 1);
    QVERIFY(events.first().messageReceived);
    QCOMPARE(
        events.first().endReason,
        ActivityEndReason::MessageReceived);

    // Сообщение после истечения статуса связывается с последней сессией
    // только в пределах заданного окна корреляции.
    const QDateTime second = start.addSecs(60);
    tracker.typingEvent("a", "chat", "user", second);
    tracker.maintenance(second.addSecs(6));
    tracker.messageReceived("a", "chat", "user", second.addSecs(30));

    events = tracker.history()->events("a", "chat");
    QCOMPARE(events.size(), 2);
    QVERIFY(events.last().messageReceived);
}

void TestActivity::retentionAndPerChatSettings() {
    ActivityTracker tracker;
    tracker.setActive(true);

    tracker.setChatSettings(
        "a",
        "one",
        ChatActivitySettings{true, 1, 2});
    tracker.setChatSettings(
        "a",
        "two",
        ChatActivitySettings{false, 24, 100});

    const QDateTime start(QDate(2025, 3, 1), QTime(10, 0), Qt::UTC);

    tracker.typingEvent("a", "one", "user", start);
    tracker.maintenance(start.addSecs(6));

    tracker.typingEvent("a", "two", "user", start);
    QVERIFY(tracker.activeActivities("a", "two").isEmpty());
    QVERIFY(tracker.history()->events("a", "two").isEmpty());

    tracker.maintenance(start.addSecs(3600));
    QVERIFY(tracker.history()->events("a", "one").isEmpty());
}

void TestActivity::settingsRoundTrip() {
    ActivityModule source;

    QString error;
    QVERIFY(source.tracker()->setChatSettings(
        "a",
        "chat",
        ChatActivitySettings{
            .enabled = true,
            .retentionHours = 48,
            .maximumEvents = 75
        },
        &error));

    ActivityModule restored;
    QVERIFY(restored.importSettings(
        "a",
        source.exportSettings("a"),
        &error));

    const auto settings = restored.tracker()->chatSettings("a", "chat");
    QVERIFY(settings.enabled);
    QCOMPARE(settings.retentionHours, 48);
    QCOMPARE(settings.maximumEvents, 75);
}

QTEST_GUILESS_MAIN(TestActivity)
#include "tst_Activity.moc"
