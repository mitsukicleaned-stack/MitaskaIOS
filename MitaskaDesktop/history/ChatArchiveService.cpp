#include "ChatArchiveService.h"
#include <QPointer>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <algorithm>

namespace Mitaska {
namespace {

constexpr qint64 kMinimumBytes = 1024 * 1024;
constexpr qint64 kMaximumBytes = 8LL * 1024 * 1024 * 1024;

QJsonObject messageToJson(const ArchivedMessage &message) {
    return {
        {"chat", message.chatKey},
        {"id", message.messageKey},
        {"sender", message.senderTitle},
        {"text", message.text},
        {"description", message.contentDescription},
        {"sent", message.sentAtUtc.toMSecsSinceEpoch()},
        {"outgoing", message.outgoing}
    };
}

ArchivedMessage messageFromJson(
        const QString &account,
        const QJsonObject &object) {
    ArchivedMessage message;
    message.accountKey = account;
    message.chatKey = object.value("chat").toString();
    message.messageKey = object.value("id").toString();
    message.senderTitle = object.value("sender").toString();
    message.text = object.value("text").toString();
    message.contentDescription = object.value("description").toString();
    message.sentAtUtc = QDateTime::fromMSecsSinceEpoch(
        object.value("sent").toInteger(), Qt::UTC);
    message.outgoing = object.value("outgoing").toBool();
    message.ordinaryCloudMessage = true;
    return message;
}

} // namespace

ChatArchiveService::ChatArchiveService(
        IArchiveVault *vault,
        IChatArchiveHost *host,
        QObject *parent)
    : QObject(parent)
    , m_vault(vault)
    , m_host(host) {
}

QString ChatArchiveService::scope(const QString &accountKey) {
    return QStringLiteral("mitaska.chat_archive.v1.") + accountKey;
}

bool ChatArchiveService::setSettings(
        const QString &accountKey,
        const ArchiveSettings &settings,
        QString *errorMessage) {
    if (accountKey.isEmpty()
            || settings.maximumBytes < kMinimumBytes
            || settings.maximumBytes > kMaximumBytes) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Некорректный размер архива.");
        }
        return false;
    }

    m_settings.insert(accountKey, settings);
    return true;
}

ArchiveSettings ChatArchiveService::settings(
        const QString &accountKey) const {
    return m_settings.value(accountKey);
}

bool ChatArchiveService::unlock(
        const QString &accountKey,
        const QString &password,
        QString *errorMessage) {
    if (!m_vault) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Защищённое хранилище недоступно.");
        }
        return false;
    }

    QString error;
    if (!m_vault->unlock(scope(accountKey), password, &error)) {
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    return loadAccount(accountKey, errorMessage);
}

void ChatArchiveService::lock(const QString &accountKey) {
    m_chats.remove(accountKey);
    if (m_vault) {
        m_vault->lock(scope(accountKey));
    }
}

bool ChatArchiveService::changePassword(
        const QString &accountKey,
        const QString &currentPassword,
        const QString &newPassword,
        QString *errorMessage) {
    return m_vault && m_vault->changePassword(
        scope(accountKey),
        currentPassword,
        newPassword,
        errorMessage);
}

bool ChatArchiveService::isUnlocked(const QString &accountKey) const {
    return m_vault && m_vault->isUnlocked(scope(accountKey));
}

bool ChatArchiveService::loadAccount(
        const QString &accountKey,
        QString *errorMessage) {
    QByteArray data;
    bool exists = false;
    QString error;

    if (!m_vault || !m_vault->read(
            scope(accountKey),
            QStringLiteral("archive"),
            &data,
            &exists,
            &error)) {
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    QHash<QString, ChatData> loaded;

    if (exists && !data.isEmpty()) {
        const auto document = QJsonDocument::fromJson(data);
        if (!document.isObject()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Локальный архив повреждён.");
            }
            return false;
        }

        const auto root = document.object();
        if (root.value("version").toInt() != 1) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Неподдерживаемая версия архива.");
            }
            return false;
        }

        for (const auto &value : root.value("chats").toArray()) {
            const auto object = value.toObject();
            const QString chatKey = object.value("chat").toString();
            if (chatKey.isEmpty()) {
                continue;
            }

            ChatData chat;
            chat.title = object.value("title").toString();
            chat.cloudAvailable = object.value("cloudAvailable").toBool();
            chat.automaticAppend = object.value("automaticAppend").toBool();

            for (const auto &messageValue : object.value("messages").toArray()) {
                auto message = messageFromJson(
                    accountKey,
                    messageValue.toObject());
                if (!message.messageKey.isEmpty()
                        && message.sentAtUtc.isValid()) {
                    chat.messages.push_back(message);
                }
            }
            loaded.insert(chatKey, chat);
        }
    }

    m_chats.insert(accountKey, loaded);
    return true;
}

bool ChatArchiveService::saveAccount(
        const QString &accountKey,
        QString *errorMessage) {
    QJsonArray chatArray;

    const auto accountChats = m_chats.value(accountKey);
    for (auto chat = accountChats.cbegin();
            chat != accountChats.cend(); ++chat) {
        QJsonArray messageArray;
        for (const auto &message : chat.value().messages) {
            messageArray.push_back(messageToJson(message));
        }

        chatArray.push_back(QJsonObject{
            {"chat", chat.key()},
            {"title", chat.value().title},
            {"cloudAvailable", chat.value().cloudAvailable},
            {"automaticAppend", chat.value().automaticAppend},
            {"messages", messageArray}
        });
    }

    const QJsonObject root{
        {"version", 1},
        {"chats", chatArray}
    };

    QString error;
    const bool saved = m_vault && m_vault->write(
        scope(accountKey),
        QStringLiteral("archive"),
        QJsonDocument(root).toJson(QJsonDocument::Compact),
        &error);

    if (!saved) {
        m_lastError = error.isEmpty()
            ? QStringLiteral("Не удалось сохранить локальный архив.")
            : error;
        emit errorOccurred(accountKey, m_lastError);
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    m_lastError.clear();
    return true;
}

bool ChatArchiveService::setChatSelected(
        const QString &accountKey,
        const QString &chatKey,
        const QString &title,
        bool selected,
        bool automaticAppend) {
    if (!settings(accountKey).enabled || !isUnlocked(accountKey)
            || chatKey.isEmpty()) {
        return false;
    }

    const auto previous = m_chats.value(accountKey);

    if (selected) {
        auto &chat = m_chats[accountKey][chatKey];
        if (chat.title.isEmpty()) {
            chat.title = title;
        }
        chat.automaticAppend = automaticAppend;
    } else {
        // Снятие выбора не удаляет уже созданную локальную копию.
        if (m_chats[accountKey].contains(chatKey)) {
            m_chats[accountKey][chatKey].automaticAppend = false;
        } else {
            return true;
        }
    }

    if (!saveAccount(accountKey)) {
        m_chats.insert(accountKey, previous);
        return false;
    }

    emit changed(accountKey);
    return true;
}

bool ChatArchiveService::appendToMemory(
        const ArchivedMessage &message,
        QString *errorMessage) {
    if (!message.eligible()
            || message.accountKey.isEmpty()
            || message.chatKey.isEmpty()
            || message.messageKey.isEmpty()
            || !message.sentAtUtc.isValid()
            || !settings(message.accountKey).enabled) {
        return false;
    }

    const auto accountIt = m_chats.find(message.accountKey);
    if (accountIt == m_chats.end()) {
        return false;
    }

    const auto chatIt = accountIt.value().find(message.chatKey);
    if (chatIt == accountIt.value().end()) {
        return false;
    }

    auto &messages = chatIt.value().messages;
    for (const auto &existing : messages) {
        if (existing.messageKey == message.messageKey) {
            return true;
        }
    }

    if (estimatedBytes(message.accountKey) + message.estimatedBytes()
            > settings(message.accountKey).maximumBytes) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                "Достигнут максимальный размер локального архива.");
        }
        return false;
    }

    messages.push_back(message);
    std::sort(messages.begin(), messages.end(),
        [](const ArchivedMessage &left, const ArchivedMessage &right) {
            if (left.sentAtUtc != right.sentAtUtc) {
                return left.sentAtUtc < right.sentAtUtc;
            }
            return left.messageKey < right.messageKey;
        });
    return true;
}

bool ChatArchiveService::appendMessage(const ArchivedMessage &message) {
    if (!isUnlocked(message.accountKey)
            || !m_chats.value(message.accountKey)
                .value(message.chatKey).automaticAppend) {
        return false;
    }

    const auto previous = m_chats.value(message.accountKey);
    QString error;

    if (!appendToMemory(message, &error)) {
        if (!error.isEmpty()) {
            emit errorOccurred(message.accountKey, error);
        }
        return false;
    }

    if (!saveAccount(message.accountKey)) {
        m_chats.insert(message.accountKey, previous);
        return false;
    }

    emit changed(message.accountKey);
    return true;
}

bool ChatArchiveService::archiveChat(
        const QString &accountKey,
        const QString &chatKey,
        QString *errorMessage) {
   
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (!m_host || !settings(accountKey).enabled || !isUnlocked(accountKey)) {
        return fail(QStringLiteral(
            "Архивирование недоступно: проверьте настройки и пароль архива."));
    }

    if (accountKey.isEmpty()
            || chatKey.isEmpty()
            || !m_chats.value(accountKey).contains(chatKey)) {
        return fail(QStringLiteral("Диалог не выбран для архивирования."));
    }

    for (const auto &job : std::as_const(m_jobs)) {
        if (job.accountKey == accountKey && job.chatKey == chatKey) {
            return fail(QStringLiteral("Архивирование этого диалога уже выполняется."));
        }
    }

    Job job;
    job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    job.accountKey = accountKey;
    job.chatKey = chatKey;
    m_jobs.insert(job.id, job);

    setProperty(
        QStringLiteral("archive.cursor.%1").arg(job.id).toUtf8().constData(),
        QString());

    if (errorMessage) {
        errorMessage->clear();
    }

    requestPage(job.id);
    return true;
}

void ChatArchiveService::requestPage(const QString &jobId) {
    const auto jobIt = m_jobs.constFind(jobId);
    if (jobIt == m_jobs.cend()) {
        return;
    }

    const Job job = jobIt.value();
    const QByteArray cursorProperty =
        QStringLiteral("archive.cursor.%1").arg(jobId).toUtf8();
    const QString cursor = property(cursorProperty.constData()).toString();

    QString error;
    const bool started = m_host->fetchHistory(
        job.accountKey,
        job.chatKey,
        cursor,
        100,
        [this, guard = QPointer<ChatArchiveService>(this), jobId, cursor, cursorProperty](const ArchiveHistoryPage &page) {
            if (!guard) return;
            const auto currentJob = m_jobs.constFind(jobId);
            if (currentJob == m_jobs.cend()) {
                return;
            }

            const QString accountKey = currentJob->accountKey;
            const QString chatKey = currentJob->chatKey;

            if (!page.errorMessage.isEmpty()) {
                finishJob(jobId, false, page.errorMessage);
                return;
            }

            const auto previousMessages =
                m_chats.value(accountKey).value(chatKey).messages;

            for (const auto &message : page.messages) {
                if (message.accountKey != accountKey
                        || message.chatKey != chatKey) {
                    m_chats[accountKey][chatKey].messages = previousMessages;
                    finishJob(
                        jobId,
                        false,
                        QStringLiteral("Адаптер вернул сообщение другого диалога."));
                    return;
                }

                QString appendError;
                if (!appendToMemory(message, &appendError)
                        && !appendError.isEmpty()) {
                    m_chats[accountKey][chatKey].messages = previousMessages;
                    finishJob(jobId, false, appendError);
                    return;
                }
            }

            if (!saveAccount(accountKey)) {
                m_chats[accountKey][chatKey].messages = previousMessages;
                finishJob(
                    jobId,
                    false,
                    m_lastError.isEmpty()
                        ? QStringLiteral("Не удалось сохранить страницу архива.")
                        : m_lastError);
                return;
            }

            emit changed(accountKey);

            if (page.reachedBeginning) {
                finishJob(
                    jobId,
                    true,
                    QStringLiteral("Предварительное архивирование завершено."));
                return;
            }

            if (page.nextCursor.isEmpty() || page.nextCursor == cursor) {
                finishJob(
                    jobId,
                    false,
                    QStringLiteral(
                        "Загрузка истории остановлена: адаптер не вернул новый cursor."));
                return;
            }

            setProperty(cursorProperty.constData(), page.nextCursor);
            requestPage(jobId);
        },
        &error);

    if (!started) {
        finishJob(
            jobId,
            false,
            error.isEmpty()
                ? QStringLiteral("Клиент не смог начать загрузку истории.")
                : error);
    }
}

void ChatArchiveService::finishJob(
        const QString &jobId,
        bool success,
        const QString &message) {
    const auto it = m_jobs.find(jobId);
    if (it == m_jobs.end()) {
        return;
    }

    const Job job = it.value();
    m_jobs.erase(it);

    setProperty(
        QStringLiteral("archive.cursor.%1").arg(jobId).toUtf8().constData(),
        QVariant());

    if (!success) {
        m_lastError = message;
        emit errorOccurred(job.accountKey, message);
    }

    emit jobFinished(
        job.accountKey,
        job.chatKey,
        success,
        message);
}

bool ChatArchiveService::chatDisappeared(
        const QString &accountKey,
        const QString &chatKey) {
    const auto accountIt = m_chats.find(accountKey);
    if (accountIt == m_chats.end()) {
        return false;
    }

    const auto chatIt = accountIt.value().find(chatKey);
    if (chatIt == accountIt.value().end()) {
        return false;
    }

    const bool previous = chatIt.value().cloudAvailable;
    chatIt.value().cloudAvailable = false;

    if (!saveAccount(accountKey)) {
        chatIt.value().cloudAvailable = previous;
        return false;
    }

    emit changed(accountKey);
    return true;
}

QList<ArchiveChatSummary> ChatArchiveService::chats(
        const QString &accountKey) const {
    QList<ArchiveChatSummary> result;
    const auto accountChats = m_chats.value(accountKey);

    for (auto it = accountChats.cbegin(); it != accountChats.cend(); ++it) {
        ArchiveChatSummary summary;
        summary.accountKey = accountKey;
        summary.chatKey = it.key();
        summary.title = it.value().title;
        summary.cloudAvailable = it.value().cloudAvailable;
        summary.automaticAppend = it.value().automaticAppend;
        summary.messageCount = static_cast<int>(it.value().messages.size());

        for (const auto &message : it.value().messages) {
            summary.estimatedBytes += message.estimatedBytes();
            summary.updatedAtUtc = qMax(summary.updatedAtUtc, message.sentAtUtc);
        }

        result.push_back(summary);
    }

    std::sort(result.begin(), result.end(),
        [](const ArchiveChatSummary &left, const ArchiveChatSummary &right) {
            const int titleComparison =
                QString::localeAwareCompare(left.title, right.title);
            if (titleComparison != 0) {
                return titleComparison < 0;
            }
            return left.chatKey < right.chatKey;
        });

    return result;
}

QList<ArchivedMessage> ChatArchiveService::messages(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_chats.value(accountKey).value(chatKey).messages;
}

QList<ArchiveSearchResult> ChatArchiveService::search(
        const QString &accountKey,
        const QString &query) const {
    QList<ArchiveSearchResult> result;
    const QString needle = query.trimmed().toCaseFolded();

    if (needle.isEmpty()) {
        return result;
    }

    const auto accountChats = m_chats.value(accountKey);
    for (auto chat = accountChats.cbegin();
            chat != accountChats.cend(); ++chat) {
        for (const auto &message : chat.value().messages) {
            if (!message.text.toCaseFolded().contains(needle)
                    && !message.contentDescription.toCaseFolded().contains(needle)
                    && !message.senderTitle.toCaseFolded().contains(needle)
                    && !chat.value().title.toCaseFolded().contains(needle)) {
                continue;
            }

            result.push_back(ArchiveSearchResult{
                .chatKey = chat.key(),
                .chatTitle = chat.value().title,
                .message = message
            });
        }
    }

    std::sort(result.begin(), result.end(),
        [](const ArchiveSearchResult &left, const ArchiveSearchResult &right) {
            return left.message.sentAtUtc > right.message.sentAtUtc;
        });

    return result;
}

QByteArray ChatArchiveService::exportChat(
        const QString &accountKey,
        const QString &chatKey,
        ArchiveExportFormat format,
        QString *errorMessage) const {
    const auto accountChats = m_chats.value(accountKey);
    const auto chat = accountChats.constFind(chatKey);

    if (chat == accountChats.cend()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Локальный архив диалога не найден.");
        }
        return {};
    }

    ArchiveChatSummary summary;
    summary.accountKey = accountKey;
    summary.chatKey = chatKey;
    summary.title = chat.value().title;
    summary.cloudAvailable = chat.value().cloudAvailable;
    summary.automaticAppend = chat.value().automaticAppend;
    summary.messageCount = static_cast<int>(chat.value().messages.size());

    for (const auto &message : chat.value().messages) {
        summary.estimatedBytes += message.estimatedBytes();
        summary.updatedAtUtc = qMax(summary.updatedAtUtc, message.sentAtUtc);
    }

    if (errorMessage) {
        errorMessage->clear();
    }

    return ChatArchiveExporter::exportChat(
        summary,
        chat.value().messages,
        format);
}

bool ChatArchiveService::deleteChat(
        const QString &accountKey,
        const QString &chatKey,
        QString *errorMessage) {
    const auto accountIt = m_chats.find(accountKey);
    if (accountIt == m_chats.end()
            || !accountIt.value().contains(chatKey)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Локальный архив диалога не найден.");
        }
        return false;
    }

    const auto runningJobs = m_jobs.keys();
    for (const auto &jobId : runningJobs) {
        const auto job = m_jobs.value(jobId);
        if (job.accountKey == accountKey && job.chatKey == chatKey) {
            finishJob(
                jobId,
                false,
                QStringLiteral("Архивирование остановлено удалением локальной копии."));
        }
    }

    const auto previous = accountIt.value();
    accountIt.value().remove(chatKey);

    if (accountIt.value().isEmpty()) {
        m_chats.erase(accountIt);
    }

    if (!saveAccount(accountKey, errorMessage)) {
        m_chats.insert(accountKey, previous);
        return false;
    }

    emit changed(accountKey);
    return true;
}

bool ChatArchiveService::clearAccount(
        const QString &accountKey,
        QString *errorMessage) {
    const auto runningJobs = m_jobs.keys();
    for (const auto &jobId : runningJobs) {
        if (m_jobs.value(jobId).accountKey == accountKey) {
            finishJob(
                jobId,
                false,
                QStringLiteral("Архивирование остановлено очисткой аккаунта."));
        }
    }

    QString error;
    if (!m_vault || !m_vault->clearScope(scope(accountKey), &error)) {
        if (errorMessage) {
            *errorMessage = error.isEmpty()
                ? QStringLiteral("Не удалось удалить локальные архивы аккаунта.")
                : error;
        }
        return false;
    }

    m_chats.remove(accountKey);
    m_vault->lock(scope(accountKey));
    emit changed(accountKey);
    return true;
}

qint64 ChatArchiveService::estimatedBytes(const QString &accountKey) const {
    qint64 result = 0;
    const auto accountChats = m_chats.value(accountKey);

    for (auto chat = accountChats.cbegin();
            chat != accountChats.cend(); ++chat) {
        for (const auto &message : chat.value().messages) {
            result += message.estimatedBytes();
        }
    }

    return result;
}

QString ChatArchiveService::lastError() const {
    return m_lastError;
}

} // namespace Mitaska
