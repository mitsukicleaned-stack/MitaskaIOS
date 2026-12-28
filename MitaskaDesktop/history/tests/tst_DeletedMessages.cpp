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
    result.sentAtUtc = QDateTime::currentDateTimeUtc().addSecs(-2580);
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
    void attachmentsPersistAndRemainBounded();
};

void TestDeletedMessages::captureDeletionAndInlineText() {
    MemoryStorage storage;
    DeletedMessageArchive archive(&storage);
    QVERIFY(archive.loadAccount("a"));
    QVERIFY(archive.setSettings("a", {true, 30, 64 * 1024 * 1024}));

    QVERIFY(archive.capture(capture("a", "m1")));
    QVERIFY(archive.inlineCopy("a", "chat", "m1") == std::nullopt);

    const auto deleted = QDateTime::currentDateTimeUtc();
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
    protectedMedia.attachment={ArchivedAttachment::Kind::Voice,1000,0,0,QByteArray("OggS-test")};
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

void TestDeletedMessages::attachmentsPersistAndRemainBounded() {
    MemoryStorage storage;
    const auto voiceBytes=QByteArray("OggS-synthetic-test-data");
    const auto roundBytes=QByteArray::fromHex("00000014667479706d70343200000000");
    {
        DeletedMessageArchive archive(&storage);
        QVERIFY(archive.setSettings("a",{true,30,20*1024*1024}));
        auto voice=capture("a","voice");
        voice.text.clear();
        voice.contentDescription="Voice";
        voice.attachment={ArchivedAttachment::Kind::Voice,1500,0,0,voiceBytes};
        QVERIFY(voice.attachment.playable());
        QVERIFY(archive.capture(voice));
        // A metadata-only observation never erases previously preserved bytes.
        voice.attachment.bytes.clear();
        QVERIFY(archive.capture(voice));
        QVERIFY(archive.messageDeleted("a","chat","voice"));
        auto round=capture("a","round");
        round.attachment={ArchivedAttachment::Kind::Round,2000,240,240,roundBytes};
        QVERIFY(round.attachment.playable());
        QVERIFY(archive.capture(round));
        QVERIFY(archive.messageDeleted("a","chat","round"));
        auto incomplete=capture("a","missing");
        incomplete.attachment={ArchivedAttachment::Kind::Voice,1000,0,0,QByteArray("invalid")};
        QVERIFY(archive.capture(incomplete));
        QVERIFY(archive.messageDeleted("a","chat","missing"));
        auto oversize=capture("a","large");
        oversize.attachment={ArchivedAttachment::Kind::Voice,1000,0,0,
            QByteArray(ArchivedAttachment::MaxBytes+1,'x')};
        oversize.attachment.bytes.replace(0,4,"OggS");
        QVERIFY(archive.capture(oversize));
        QVERIFY(archive.messageDeleted("a","chat","large"));
    }
    DeletedMessageArchive restored(&storage);
    QVERIFY(restored.loadAccount("a"));
    const auto voice=restored.inlineCopy("a","chat","voice");
    const auto round=restored.inlineCopy("a","chat","round");
    QVERIFY(voice && voice->attachment.playable());
    QCOMPARE(voice->attachment.bytes,voiceBytes);
    QCOMPARE(voice->attachment.durationMs,qint64(1500));
    QVERIFY(round && round->attachment.playable());
    QCOMPARE(round->attachment.bytes,roundBytes);
    QCOMPARE(round->attachment.width,240);
    const auto missing=restored.inlineCopy("a","chat","missing");
    const auto large=restored.inlineCopy("a","chat","large");
    QVERIFY(missing && missing->attachment.validMetadata() && missing->attachment.bytes.isEmpty());
    QVERIFY(large && large->attachment.validMetadata() && large->attachment.bytes.isEmpty());
    QVERIFY(restored.loadAccount("b"));
    QVERIFY(restored.deletedMessages("b").isEmpty());
    QVERIFY(restored.clearAccount("a"));
    QVERIFY(restored.deletedMessages("a").isEmpty());
}

QTEST_GUILESS_MAIN(TestDeletedMessages)
#include "tst_DeletedMessages.moc"
