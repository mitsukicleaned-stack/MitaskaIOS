#include "../FocusModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

namespace {

class FakeFocusHost final : public IFocusHost {
public:
    FocusHostState current{
        .hiddenCategories = {QStringLiteral("old")},
        .notificationsSuppressed = false,
        .whitelist = {QStringLiteral("original")}
    };

    FocusHostState applied;
    QList<FocusHostState> restored;

    bool captureState(
            const QString &,
            FocusHostState *state,
            QString *) override {
        *state = current;
        return true;
    }

    bool applyState(
            const QString &,
            const FocusHostState &state,
            QString *) override {
        current = state;
        applied = state;
        return true;
    }

    bool restoreState(
            const QString &,
            const FocusHostState &state,
            QString *) override {
        current = state;
        restored.push_back(state);
        return true;
    }
};

} // namespace

class TestFocus final : public QObject {
    Q_OBJECT

private slots:
    void focusAppliesWhitelistAndRestoresSnapshot();
    void expiredSessionIsRestored();
    void schedulesStartOnce();
    void overlappingSchedulesUseExactExpiry();
    void settingsRoundTrip();
};

void TestFocus::focusAppliesWhitelistAndRestoresSnapshot() {
    FakeFocusHost host;
    FocusService service(&host);

    FocusProfile profile;
    profile.id = QStringLiteral("work");
    profile.title = QStringLiteral("Работа");
    profile.hiddenCategories = {QStringLiteral("channels")};
    profile.importantContacts = {QStringLiteral("boss")};

    QVERIFY(service.setProfile("a", profile));
    service.start();

    QVERIFY(service.startFocus("a", "work", 30).succeeded());
    QVERIFY(host.applied.notificationsSuppressed);
    QVERIFY(host.applied.hiddenCategories.contains("channels"));
    QVERIFY(host.applied.whitelist.contains("boss"));

    QVERIFY(service.stopFocus("a").succeeded());
    QCOMPARE(host.restored.size(), 1);
    QVERIFY(host.current.hiddenCategories.contains("old"));
    QVERIFY(!host.current.notificationsSuppressed);
    QVERIFY(host.current.whitelist.contains("original"));
}

void TestFocus::expiredSessionIsRestored() {
    FakeFocusHost host;
    FocusService service(&host);
    service.start();

    FocusProfile profile;
    profile.id = QStringLiteral("work");
    profile.title = QStringLiteral("Work");
    QVERIFY(service.setProfile("a", profile));
    QVERIFY(service.startFocus("a", "work", 1).succeeded());

    service.maintenance(
        QDateTime::currentDateTimeUtc().addSecs(120));

    QVERIFY(!service.activeSession("a").has_value());
    QCOMPARE(host.restored.size(), 1);
}

void TestFocus::schedulesStartOnce() {
    FakeFocusHost host;
    FocusService service(&host);

    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime start = now.addSecs(-60);

    FocusSchedule schedule;
    schedule.id = QStringLiteral("morning");
    schedule.daysOfWeek = {start.date().dayOfWeek()};
    schedule.start = start.time();
    schedule.durationMinutes = 30;

    FocusProfile profile;
    profile.id = QStringLiteral("study");
    profile.title = QStringLiteral("Study");
    profile.schedules = {schedule};

    QVERIFY(service.setProfile("a", profile));
    service.start();
    service.maintenance(QDateTime::currentDateTimeUtc());

    QVERIFY(service.activeSession("a").has_value());
    const int restoreCount = host.restored.size();

    service.maintenance(QDateTime::currentDateTimeUtc());
    QCOMPARE(host.restored.size(), restoreCount);
}

void TestFocus::overlappingSchedulesUseExactExpiry() {
    FakeFocusHost host;
    FocusService service(&host);
    service.start();

    const QDate date(2025, 1, 20);
    const QDateTime start(date, QTime(10, 0), Qt::LocalTime);
    const auto now = start.addSecs(19 * 60 + 45).toUTC();
    const auto end = start.addSecs(20 * 60).toUTC();
    FocusSchedule schedule;
    schedule.id = QStringLiteral("overlap");
    schedule.daysOfWeek = {date.dayOfWeek()};
    schedule.start = start.time();
    schedule.durationMinutes = 20;
    FocusProfile first;
    first.id = QStringLiteral("a-first");
    first.title = QStringLiteral("First");
    first.schedules = {schedule, schedule};
    FocusProfile second = first;
    second.id = QStringLiteral("z-second");
    QVERIFY(service.setProfile("a", second));
    QVERIFY(service.setProfile("a", first));
    int errors = 0;
    connect(&service, &FocusService::errorOccurred, &service,
        [&](const QString &, const QString &) { ++errors; });
    service.maintenance(now);
    const auto active = service.activeSession("a");
    QVERIFY(active.has_value());
    QCOMPARE(active->profileId, first.id);
    QCOMPARE(active->startedAtUtc, now);
    QCOMPARE(active->endsAtUtc, end);
    QCOMPARE(errors, 0);
    service.maintenance(end);
    QVERIFY(!service.activeSession("a").has_value());
    QCOMPARE(host.restored.size(), 1);
    QCOMPARE(errors, 0);
}

void TestFocus::settingsRoundTrip() {
    FakeFocusHost host;
    FocusModule source(&host);

    FocusProfile profile;
    profile.id = QStringLiteral("rest");
    profile.title = QStringLiteral("Отдых");
    profile.hiddenCategories = {QStringLiteral("groups")};
    profile.importantContacts = {QStringLiteral("family")};

    QVERIFY(source.service()->setProfile("a", profile));

    FocusModule restored(&host);
    QString error;
    QVERIFY(restored.importSettings("a", source.exportSettings("a"), &error));

    const auto loaded = restored.service()->profile("a", "rest");
    QCOMPARE(loaded.title, QStringLiteral("Отдых"));
    QVERIFY(loaded.hiddenCategories.contains("groups"));
    QVERIFY(loaded.importantContacts.contains("family"));
}

QTEST_GUILESS_MAIN(TestFocus)
#include "tst_Focus.moc"
