#include "../CommandRegistry.h"

#include <QtTest/QTest>

using namespace Mitaska;

class TestCommandPalette final : public QObject {
    Q_OBJECT

private slots:
    void fuzzySearchFindsCommand();
    void duplicateAndInvalidCommands();
    void favoritesAndRecentsAreAccountSpecific();
    void unavailableCommandDoesNotExecute();
};

void TestCommandPalette::fuzzySearchFindsCommand() {
    CommandRegistry registry;
    int calls = 0;

    QVERIFY(registry.registerCommand(Command{
        .id = QStringLiteral("settings.open"),
        .title = QStringLiteral("Open Settings"),
        .category = QStringLiteral("Preferences"),
        .keywords = {QStringLiteral("configuration")},
        .action = [&calls] { ++calls; }
    }));

    QVERIFY(!registry.search("a", QStringLiteral("opst")).isEmpty());
    QVERIFY(!registry.search("a", QStringLiteral("cfg")).isEmpty());
    QVERIFY(registry.search("a", QStringLiteral("zzzz")).isEmpty());

    QVERIFY(registry.execute("a", QStringLiteral("settings.open")));
    QCOMPARE(calls, 1);
}

void TestCommandPalette::duplicateAndInvalidCommands() {
    CommandRegistry registry;

    QVERIFY(registry.registerCommand(Command{
        .id = QStringLiteral("one"),
        .title = QStringLiteral("One"),
        .action = [] {}
    }));

    QVERIFY(!registry.registerCommand(Command{
        .id = QStringLiteral("one"),
        .title = QStringLiteral("Duplicate"),
        .action = [] {}
    }));

    QVERIFY(!registry.registerCommand(Command{
        .id = QStringLiteral("invalid"),
        .title = QStringLiteral("No action")
    }));
}

void TestCommandPalette::favoritesAndRecentsAreAccountSpecific() {
    CommandRegistry registry;

    QVERIFY(registry.registerCommand(Command{
        .id = QStringLiteral("one"),
        .title = QStringLiteral("One"),
        .action = [] {}
    }));

    QVERIFY(registry.registerCommand(Command{
        .id = QStringLiteral("two"),
        .title = QStringLiteral("Two"),
        .action = [] {}
    }));

    registry.setFavorite("a", "one", true);
    QVERIFY(registry.isFavorite("a", "one"));
    QVERIFY(!registry.isFavorite("b", "one"));

    QVERIFY(registry.execute("a", "one"));
    QVERIFY(registry.execute("a", "two"));

    QCOMPARE(registry.recents("a").first(), QStringLiteral("two"));
    QVERIFY(registry.recents("b").isEmpty());

    registry.replaceRecents("a", {"one", "one", "missing"});
    QCOMPARE(registry.recents("a"), QStringList{"one"});
}

void TestCommandPalette::unavailableCommandDoesNotExecute() {
    CommandRegistry registry;
    int calls = 0;

    QVERIFY(registry.registerCommand(Command{
        .id = QStringLiteral("guarded"),
        .title = QStringLiteral("Guarded"),
        .action = [&calls] { ++calls; },
        .availability = [] { return false; }
    }));

    QVERIFY(!registry.execute("a", "guarded"));
    QCOMPARE(calls, 0);
    QVERIFY(registry.recents("a").isEmpty());
}

QTEST_GUILESS_MAIN(TestCommandPalette)
#include "tst_CommandPalette.moc"
