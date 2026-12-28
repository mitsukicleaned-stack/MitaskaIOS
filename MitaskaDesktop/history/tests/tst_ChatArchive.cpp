#include "../ChatArchiveModule.h"

#include <QtTest/QTest>

using namespace Mitaska;

namespace {

class MemoryVault final : public IArchiveVault {
public:
    QHash<QString, QByteArray> data;
    QHash<QString, QString> passwords;
    QSet<QString> unlockedScopes;

    [[nodiscard]] static QString key(
            const QString &scope,
            const QString &name) {
        return scope + QLatin1Char('/') + name;
    }

    bool unlock(
            const QString &scope,
            const QString &password,
            QString *errorMessage) override {
        const auto existing = passwords.constFind(scope);
        if (existing != passwords.cend() && existing.value() != password) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Неверный пароль.");
            }
            return false;
        }

        passwords.insert(scope, password);
        unlockedScopes.insert(scope);
        return true;
    }

    void lock(const QString &scope) override {
        unlockedScopes.remove(scope);
    }

    [[nodiscard]] bool isUnlocked(const QString &scope) const override {
        return unlockedScopes.contains(scope);
    }

    bool changePassword(
            const QString &scope,
            const QString &currentPassword,
            const QString &newPassword,
            QString *errorMessage) override {
        if (passwords.value(scope) != currentPassword) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Неверный текущий пароль.");
            }
            return false;
        }

        passwords.insert(scope, newPassword);
        return true;
    }

    bool read(
            const QString &scope,
            const QString &name,
            QByteArray *plaintext,
            bool *exists,
            QString *errorMessage) override {
        if (!isUnlocked(scope)) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Хранилище заблокировано.");
            }
            return false;
        }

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
            QString *errorMessage) override {
        if (!isUnlocked(scope)) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Хранилище заблокировано.");
            }
            return false;
        }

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
        const QString prefix = scope + QLatin1Char('/');
        for (auto it = data.begin(); it != data.end();) {
            if (it.key().startsWith(prefix)) {
                it = data.erase(it);
            } else {
                ++it;
            }
        }
        return true;
    }
};

class PagedHistoryHost final : public IChatArchiveHost {
public:
    QList<ArchivedMessage> source;
    int requests = 0;

    bool fetchHistory(
            const QString &,
            const QString &,
            const QString &cursor,
            int limit,
            ArchiveHistoryCallback callback,
            QString *) override {
        ++requests;

        const int offset = cursor.isEmpty() ? 0 : cursor.toInt();
        const int count = qMin(qMin(limit, 2), int(source.size()) - offset);

        ArchiveHistoryPage page;
        for (int index = offset; index < offset + count; ++index) {
            page.messages.push_back(source.at(index));
        }

        const int next = offset + count;
        page.reachedBeginning = next >= source.size();
        page.nextCursor = page.reachedBeginning
            ? QString()
            : QString::number(next);

        callback(page);
        return true;
    }
};

ArchivedMessage message(
        const QString &account,
        const QString &chat,
        const QString &id,
        const QString &text,
        int seconds) {
    ArchivedMessage result;
    result.accountKey = account;
    result.chatKey = chat;
    result.messageKey = id;
    result.senderTitle = QStringLiteral("Sender");
    result.text = text;
    result.sentAtUtc = QDateTime(
        QDate(2025, 6, 1),
        QTime(12, 0),
        Qt::UTC).addSecs(seconds);
    result.ordinaryCloudMessage = true;
    return result;
}

} // namespace

class TestChatArchive final : public QObject {
    Q_OBJECT

private slots:
    void initialArchiveAppendAndDisappearance();
    void searchAndAllExportFormats();
    void persistenceAndPasswordChange();
    void permanentDeletionAndAccountClear();
    void ineligibleMessagesAreNotAdded();
};

void TestChatArchive::initialArchiveAppendAndDisappearance() {
    MemoryVault vault;
    PagedHistoryHost host;
    host.source = {
        message("a", "chat", "m1", "Первая страница", 1),
        message("a", "chat", "m2", "Вторая страница", 2),
        message("a", "chat", "m3", "Третья страница", 3)
    };

    ChatArchiveService service(&vault, &host);
    QVERIFY(service.setSettings("a", {true, 256 * 1024 * 1024}));
    QVERIFY(service.unlock("a", QStringLiteral("password")));
    QVERIFY(service.setChatSelected(
        "a",
        "chat",
        QStringLiteral("Архивный чат"),
        true,
        true));

    QString error;
    QVERIFY(service.archiveChat("a", "chat", &error));
    QCOMPARE(service.messages("a", "chat").size(), 3);
    QVERIFY(host.requests >= 2);

    QVERIFY(service.appendMessage(
        message("a", "chat", "m4", "Новое сообщение", 4)));
    QCOMPARE(service.messages("a", "chat").size(), 4);

    // Дубликат не увеличивает архив.
    QVERIFY(service.appendMessage(
        message("a", "chat", "m4", "Новое сообщение", 4)));
    QCOMPARE(service.messages("a", "chat").size(), 4);

    QVERIFY(service.chatDisappeared("a", "chat"));
    QCOMPARE(service.chats("a").size(), 1);
    QVERIFY(!service.chats("a").first().cloudAvailable);
    QCOMPARE(service.messages("a", "chat").size(), 4);
}

void TestChatArchive::searchAndAllExportFormats() {
    MemoryVault vault;
    PagedHistoryHost host;
    ChatArchiveService service(&vault, &host);

    service.setSettings("a", {true, 256 * 1024 * 1024});
    service.unlock("a", QStringLiteral("password"));
    service.setChatSelected(
        "a",
        "chat",
        QStringLiteral("Проект"),
        true);

    host.source = {
        message("a", "chat", "m1", "План на завтра", 1),
        message("a", "chat", "m2", "Другой текст", 2)
    };

    QVERIFY(service.archiveChat("a", "chat"));
    QCOMPARE(service.search("a", QStringLiteral("план")).size(), 1);
    QCOMPARE(service.search("a", QStringLiteral("проект")).size(), 2);

    QString error;
    const auto html = service.exportChat(
        "a",
        "chat",
        ArchiveExportFormat::Html,
        &error);
    const auto json = service.exportChat(
        "a",
        "chat",
        ArchiveExportFormat::Json,
        &error);
    const auto text = service.exportChat(
        "a",
        "chat",
        ArchiveExportFormat::Text,
        &error);

    QVERIFY(html.contains("<!doctype html>"));
    QVERIFY(html.contains(QByteArray("MITASKA")) == false);
    QVERIFY(json.contains("\"formatVersion\": 1"));
    QVERIFY(text.contains("Mitaska Chat Archive"));
}

void TestChatArchive::persistenceAndPasswordChange() {
    MemoryVault vault;
    PagedHistoryHost host;

    {
        ChatArchiveService service(&vault, &host);
        service.setSettings("a", {true, 256 * 1024 * 1024});
        QVERIFY(service.unlock("a", QStringLiteral("old")));
        QVERIFY(service.setChatSelected(
            "a",
            "chat",
            QStringLiteral("Сохранённый чат"),
            true));
        QVERIFY(service.appendMessage(
            message("a", "chat", "m1", "Сохранённый текст", 1)));

        QString error;
        QVERIFY(service.changePassword("a", "old", "new", &error));
        service.lock("a");
    }

    ChatArchiveService restored(&vault, &host);
    restored.setSettings("a", {true, 256 * 1024 * 1024});

    QString error;
    QVERIFY(!restored.unlock("a", QStringLiteral("old"), &error));
    QVERIFY(restored.unlock("a", QStringLiteral("new"), &error));
    QCOMPARE(restored.messages("a", "chat").size(), 1);
    QCOMPARE(
        restored.messages("a", "chat").first().text,
        QStringLiteral("Сохранённый текст"));
}

void TestChatArchive::permanentDeletionAndAccountClear() {
    MemoryVault vault;
    PagedHistoryHost host;
    ChatArchiveService service(&vault, &host);

    service.setSettings("a", {true, 256 * 1024 * 1024});
    service.unlock("a", QStringLiteral("password"));
    service.setChatSelected("a", "one", QStringLiteral("One"), true);
    service.setChatSelected("a", "two", QStringLiteral("Two"), true);

    QVERIFY(service.appendMessage(message("a", "one", "m1", "One", 1)));
    QVERIFY(service.appendMessage(message("a", "two", "m2", "Two", 2)));

    QVERIFY(service.deleteChat("a", "one"));
    QVERIFY(service.messages("a", "one").isEmpty());
    QCOMPARE(service.messages("a", "two").size(), 1);

    QVERIFY(service.clearAccount("a"));
    QVERIFY(service.chats("a").isEmpty());
    QVERIFY(vault.data.isEmpty());
}

void TestChatArchive::ineligibleMessagesAreNotAdded() {
    MemoryVault vault;
    PagedHistoryHost host;
    ChatArchiveService service(&vault, &host);

    service.setSettings("a", {true, 256 * 1024 * 1024});
    service.unlock("a", QStringLiteral("password"));
    service.setChatSelected("a", "chat", QStringLiteral("Chat"), true);

    auto secret = message("a", "chat", "secret", "Secret", 1);
    secret.secretChat = true;
    QVERIFY(!service.appendMessage(secret));

    auto selfDestruct = message("a", "chat", "ttl", "TTL", 2);
    selfDestruct.selfDestructing = true;
    QVERIFY(!service.appendMessage(selfDestruct));

    auto oneTime = message("a", "chat", "once", "Once", 3);
    oneTime.oneTimeMedia = true;
    QVERIFY(!service.appendMessage(oneTime));

    auto protectedContent = message(
        "a",
        "chat",
        "protected",
        "Protected",
        4);
    protectedContent.protectedContent = true;
    QVERIFY(!service.appendMessage(protectedContent));

    QVERIFY(service.messages("a", "chat").isEmpty());
}

QTEST_GUILESS_MAIN(TestChatArchive)
#include "tst_ChatArchive.moc"
