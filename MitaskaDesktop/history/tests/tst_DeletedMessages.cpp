#include "../DeletedMessagesModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

namespace {

class MemoryStorage final : public IProtectedStorage {
public:
    QHash<QString, QByteArray> data;

    static QString key(const QString &scope, const QString &name) {
        return scope + QLatin1Char('/') + name;
    }

    bool read(
            const QString &scope,
            const QString &name,
            QByteArray *plaintext,
            bool *exists,
            QString *) override {
        const auto it = data.constFind(key(scope, name));
        *exists = it != data.cend();
        if (*exists) {
            *plaintext = it.value();
        }
        return true;
    }

    bool write(
            const QString &scope,
            const QString &name,
            const QByteArray &plaintext,
            QString *) override {
        data.insert(key(scope, name), plaintext);
        return true;
    }

    bool remove(
            const QString &scope,
            const QString &name,
            QString *) override {
        data.remove(key(scope, name));
        return true;
    }

    bool clearScope(const QString &scope, QString *) override {
        for (auto it = data.begin(); it != data.end();) {
            if (it.key().startsWith(scope + QLatin1Char('/'))) {
                it = data.erase(it);
            } else {
                ++it;
            }
        }
        return true;
    }
};

DeletedMessageCapture capture(const QString &account, const QString &message) {
    DeletedMessageCapture result;
    result.accountKey = account;
    result.chatKey = QStringLiteral("chat");
    result.messageKey = message;
    result.senderKey = QStringLiteral("sender");
    result.chatTitle = QStringLiteral("Chat");
    result.text = QStringLiteral("Привет, ты сегодня свободен?");
    result.sentAtUtc = QDateTime(QDate(2025, 5, 1), QTime(17, 0), Qt::UTC);
    result.firstSeenAtUtc = result.sentAtUtc.addSecs(60);
    result.ordinaryCloudMessage = true;
    return result;
}

} // namespace

class TestDeletedMessages final : public QObject {
    Q_OBJECT

private slots:
    void captureDeletionAndInlineText();
    void excludedMessageTypesAreNotCaptured();
    void accountsAndStorageRoundTrip();
    void clearAccount();
};

void TestDeletedMessages::captureDeletionAndInlineText() {
    MemoryStorage storage;
    DeletedMessageArchive archive(&storage);
    QVERIFY(archive.loadAccount("a"));
    QVERIFY(archive.setSettings("a", {true, 30, 64 * 1024 * 1024}));

    QVERIFY(archive.capture(capture("a", "m1")));
    QVERIFY(archive.inlineCopy("a", "chat", "m1") == std::nullopt);

    const QDateTime deleted(QDate(2025, 5, 1), QTime(17, 43), Qt::UTC);
    QVERIFY(archive.messageDeleted("a", "chat", "m1", deleted));

    const auto copy = archive.inlineCopy("a", "chat", "m1");
    QVERIFY(copy.has_value());
    QVERIFY(copy->deletedAtUtc == deleted);
    QVERIFY(DeletedMessageArchive::inlineDisplayText(*copy)
        .contains(QStringLiteral("Локальная копия")));
    QCOMPARE(archive.deletedMessages("a").size(), 1);
}

void TestDeletedMessages::excludedMessageTypesAreNotCaptured() {
    MemoryStorage storage;
    DeletedMessageArchive archive(&storage);
    archive.loadAccount("a");
    archive.setSettings("a", {true, 30, 64 * 1024 * 1024});

    auto secret = capture("a", "secret");
    secret.secretChat = true;
    QVERIFY(!archive.capture(secret));

    auto selfDestruct = capture("a", "ttl");
    selfDestruct.selfDestructing = true;
    QVERIFY(!archive.capture(selfDestruct));

    auto oneTime = capture("a", "once");
    oneTime.oneTimeMedia = true;
    QVERIFY(!archive.capture(oneTime));

    auto protectedMedia = capture("a", "protected");
    protectedMedia.protectedContent = true;
    QVERIFY(!archive.capture(protectedMedia));

    QVERIFY(archive.deletedMessages("a").isEmpty());
}

void TestDeletedMessages::accountsAndStorageRoundTrip() {
    MemoryStorage storage;

    {
        DeletedMessageArchive archive(&storage);
        archive.loadAccount("a");
        archive.setSettings("a", {true, 30, 64 * 1024 * 1024});
        archive.capture(capture("a", "m1"));
        archive.messageDeleted("a", "chat", "m1");
    }

    DeletedMessageArchive restored(&storage);
    QVERIFY(restored.loadAccount("a"));
    QCOMPARE(restored.deletedMessages("a").size(), 1);
    QVERIFY(restored.loadAccount("b"));
    QVERIFY(restored.deletedMessages("b").isEmpty());
}

void TestDeletedMessages::clearAccount() {
    MemoryStorage storage;
    DeletedMessageArchive archive(&storage);
    archive.loadAccount("a");
    archive.setSettings("a", {true, 30, 64 * 1024 * 1024});
    archive.capture(capture("a", "m1"));

    QVERIFY(archive.clearAccount("a"));
    QVERIFY(archive.deletedMessages("a").isEmpty());
    QVERIFY(storage.data.isEmpty());
}

QTEST_GUILESS_MAIN(TestDeletedMessages)
#include "tst_DeletedMessages.moc"
