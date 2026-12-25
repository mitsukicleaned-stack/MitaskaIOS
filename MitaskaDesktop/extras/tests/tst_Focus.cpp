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
