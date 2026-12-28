#include "DeletedMessageArchive.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace Mitaska {
namespace {

constexpr qint64 kMinimumBytes = 1024 * 1024;
constexpr qint64 kMaximumBytes = 1024LL * 1024 * 1024;

QJsonObject toJson(const DeletedMessageRecord &record) {
    QJsonObject result{
        {"chat", record.chatKey},
        {"message", record.messageKey},
        {"sender", record.senderKey},
        {"title", record.chatTitle},
        {"text", record.text},
        {"description", record.contentDescription},
        {"sent", record.sentAtUtc.toMSecsSinceEpoch()},
        {"seen", record.firstSeenAtUtc.toMSecsSinceEpoch()},
        {"deleted", record.deletedAtUtc.isValid()
            ? QJsonValue(record.deletedAtUtc.toMSecsSinceEpoch())
            : QJsonValue(QJsonValue::Null)}
    };
    const auto &a=record.attachment;
    if(a.validMetadata()) {
        QJsonObject media{{"kind",int(a.kind)},{"durationMs",a.durationMs},
            {"width",a.width},{"height",a.height}};
        if(a.playable())media.insert("bytes",QString::fromLatin1(a.bytes.toBase64()));
        result.insert("attachment",media);
    }
    return result;
}

DeletedMessageRecord fromJson(
        const QString &account,
        const QJsonObject &object) {
    DeletedMessageRecord record;
    record.accountKey = account;
    record.chatKey = object.value("chat").toString();
    record.messageKey = object.value("message").toString();
    record.senderKey = object.value("sender").toString();
    record.chatTitle = object.value("title").toString();
    record.text = object.value("text").toString();
    record.contentDescription = object.value("description").toString();
    record.sentAtUtc = QDateTime::fromMSecsSinceEpoch(
        object.value("sent").toInteger(), Qt::UTC);
    record.firstSeenAtUtc = QDateTime::fromMSecsSinceEpoch(
        object.value("seen").toInteger(), Qt::UTC);

    const auto media=object.value("attachment").toObject();
    ArchivedAttachment a;
    a.kind=ArchivedAttachment::Kind(media.value("kind").toInt());
    a.durationMs=media.value("durationMs").toInteger();
    a.width=media.value("width").toInt();
    a.height=media.value("height").toInt();
    if(a.validMetadata()) {
        const auto encoded=media.value("bytes").toString();
        if(encoded.size()<=(ArchivedAttachment::MaxBytes+2)/3*4) {
            a.bytes=QByteArray::fromBase64(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
            if(!a.playable())a.bytes.clear();
        }
        record.attachment=std::move(a);
    }

    if (!object.value("deleted").isNull()) {
        record.deletedAtUtc = QDateTime::fromMSecsSinceEpoch(
            object.value("deleted").toInteger(), Qt::UTC);
    }
    return record;
}

} // namespace

DeletedMessageArchive::DeletedMessageArchive(
        IProtectedStorage *storage,
        QObject *parent)
    : QObject(parent)
    , m_storage(storage) {
    m_timer.setInterval(60 * 60 * 1000);
    m_timer.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] { maintenance(); });
    m_timer.start();
}

QString DeletedMessageArchive::scope(const QString &accountKey) {
    return QStringLiteral("mitaska.deleted.v1.") + accountKey;
}

bool DeletedMessageArchive::ensureLoaded(const QString &accountKey) {
    if (m_loaded.contains(accountKey)) {
        return true;
    }
    return loadAccount(accountKey);
}

bool DeletedMessageArchive::loadAccount(
        const QString &accountKey,
        QString *errorMessage) {
    if (accountKey.isEmpty() || !m_storage) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Защищённое хранилище недоступно.");
        }
        return false;
    }

    QByteArray data;
    bool exists = false;
    QString error;

    if (!m_storage->read(
            scope(accountKey),
            QStringLiteral("archive"),
            &data,
            &exists,
            &error)) {
        m_lastError = error;
        emit errorOccurred(accountKey, error);
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    QList<DeletedMessageRecord> loaded;
    if (exists && !data.isEmpty()) {
        const auto document = QJsonDocument::fromJson(data);
        if (!document.isArray()) {
            const QString message = QStringLiteral("Локальный архив повреждён.");
            m_lastError = message;
            if (errorMessage) {
                *errorMessage = message;
            }
            return false;
        }

        for (const auto &value : document.array()) {
            if (!value.isObject()) {
                continue;
            }

            auto record = fromJson(accountKey, value.toObject());
            if (!record.chatKey.isEmpty()
                    && !record.messageKey.isEmpty()
                    && record.firstSeenAtUtc.isValid()) {
                loaded.push_back(record);
            }
        }
    }

    m_records.insert(accountKey, loaded);
    m_loaded.insert(accountKey);
    m_lastError.clear();
    return true;
}

bool DeletedMessageArchive::saveAccount(
        const QString &accountKey,
        QString *errorMessage) {
    QJsonArray array;
    for (const auto &record : m_records.value(accountKey)) {
        array.push_back(toJson(record));
    }

    QString error;
    const bool saved = m_storage && m_storage->write(
        scope(accountKey),
        QStringLiteral("archive"),
        QJsonDocument(array).toJson(QJsonDocument::Compact),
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

bool DeletedMessageArchive::setSettings(
        const QString &accountKey,
        const DeletedArchiveSettings &settings,
        QString *errorMessage) {
    if (accountKey.isEmpty()
            || settings.retentionDays < 1
            || settings.retentionDays > 3650
            || settings.maximumBytes < kMinimumBytes
            || settings.maximumBytes > kMaximumBytes) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Некорректные настройки архива.");
        }
        return false;
    }

    if (!ensureLoaded(accountKey)) {
        return false;
    }

    m_settings.insert(accountKey, settings);
    const auto previous = m_records.value(accountKey);
    trimAccount(accountKey, QDateTime::currentDateTimeUtc());

    if (!saveAccount(accountKey, errorMessage)) {
        m_records.insert(accountKey, previous);
        return false;
    }

    emit changed(accountKey);
    return true;
}

DeletedArchiveSettings DeletedMessageArchive::settings(
        const QString &accountKey) const {
    return m_settings.value(accountKey);
}

bool DeletedMessageArchive::capture(const DeletedMessageCapture &capture) {
    if (!capture.eligible()
            || capture.accountKey.isEmpty()
            || capture.chatKey.isEmpty()
            || capture.messageKey.isEmpty()
            || !capture.firstSeenAtUtc.isValid()
            || !settings(capture.accountKey).enabled
            || !ensureLoaded(capture.accountKey)) {
        return false;
    }

    auto &records = m_records[capture.accountKey];
    const auto previous = records;

    DeletedMessageRecord record;
    record.accountKey = capture.accountKey;
    record.chatKey = capture.chatKey;
    record.messageKey = capture.messageKey;
    record.senderKey = capture.senderKey;
    record.chatTitle = capture.chatTitle;
    record.text = capture.text;
    record.contentDescription = capture.contentDescription;
    record.sentAtUtc = capture.sentAtUtc.toUTC();
    record.firstSeenAtUtc = capture.firstSeenAtUtc.toUTC();
    if(capture.attachment.validMetadata()) {
        record.attachment=capture.attachment;
        if(!record.attachment.playable())record.attachment.bytes.clear();
    }

    bool replaced = false;
    for (auto &existing : records) {
        if (existing.chatKey == record.chatKey
                && existing.messageKey == record.messageKey) {
            // Уже отмеченное удаление не превращается обратно в обычную запись.
            record.deletedAtUtc = existing.deletedAtUtc;
            record.firstSeenAtUtc = existing.firstSeenAtUtc;
            if(existing.attachment.playable() && record.attachment.kind==existing.attachment.kind
                    && !record.attachment.playable())record.attachment=existing.attachment;
            existing = record;
            replaced = true;
            break;
        }
    }

    if (!replaced) {
        records.push_back(record);
    }

    trimAccount(capture.accountKey, QDateTime::currentDateTimeUtc());

    if (!saveAccount(capture.accountKey)) {
        records = previous;
        return false;
    }

    emit changed(capture.accountKey);
    return true;
}

bool DeletedMessageArchive::messageDeleted(
        const QString &accountKey,
        const QString &chatKey,
        const QString &messageKey,
        const QDateTime &deletionObservedAtUtc) {
    if (!ensureLoaded(accountKey) || !deletionObservedAtUtc.isValid()) {
        return false;
    }

    auto &records = m_records[accountKey];
    const auto previous = records;

    for (auto &record : records) {
        if (record.chatKey == chatKey && record.messageKey == messageKey) {
            if (!record.deletedAtUtc.isValid()) {
                record.deletedAtUtc = deletionObservedAtUtc.toUTC();
            }

            if (!saveAccount(accountKey)) {
                records = previous;
                return false;
            }

            emit changed(accountKey);
            return true;
        }
    }

    // Серверное удаление не отменяется и не обрабатывается повторно.
    return false;
}

QList<DeletedMessageRecord> DeletedMessageArchive::deletedMessages(
        const QString &accountKey,
        const QString &chatKey,
        const QString &searchText) const {
    QList<DeletedMessageRecord> result;
    const QString query = searchText.trimmed().toCaseFolded();

    for (const auto &record : m_records.value(accountKey)) {
        if (!record.isDeleted()
                || (!chatKey.isEmpty() && record.chatKey != chatKey)) {
            continue;
        }

        if (!query.isEmpty()
                && !record.text.toCaseFolded().contains(query)
                && !record.chatTitle.toCaseFolded().contains(query)) {
            continue;
        }

        result.push_back(record);
    }

    std::sort(result.begin(), result.end(),
        [](const DeletedMessageRecord &left, const DeletedMessageRecord &right) {
            return left.deletedAtUtc > right.deletedAtUtc;
        });
    return result;
}

std::optional<DeletedMessageRecord> DeletedMessageArchive::inlineCopy(
        const QString &accountKey,
        const QString &chatKey,
        const QString &messageKey) const {
    for (const auto &record : m_records.value(accountKey)) {
        if (record.chatKey == chatKey
                && record.messageKey == messageKey
                && record.isDeleted()) {
            return record;
        }
    }
    return std::nullopt;
}

QString DeletedMessageArchive::inlineDisplayText(
        const DeletedMessageRecord &record) {
    const QString body = !record.text.isEmpty()
        ? record.text
        : record.contentDescription;

    return body + QStringLiteral("\nЛокальная копия · Удалено в Telegram в %1")
        .arg(record.deletedAtUtc.toLocalTime().toString(
            QStringLiteral("dd.MM.yyyy HH:mm")));
}

qint64 DeletedMessageArchive::estimatedBytes(
        const QString &accountKey) const {
    qint64 result = 0;
    for (const auto &record : m_records.value(accountKey)) {
        result += record.estimatedBytes();
    }
    return result;
}

void DeletedMessageArchive::trimAccount(
        const QString &accountKey,
        const QDateTime &utcNow) {
    const auto current = settings(accountKey);
    auto &records = m_records[accountKey];
    const qint64 retention = qint64(current.retentionDays)
        * 24 * 60 * 60 * 1000;

    for (auto it = records.begin(); it != records.end();) {
        const QDateTime basis = it->isDeleted()
            ? it->deletedAtUtc
            : it->firstSeenAtUtc;

        if (basis.msecsTo(utcNow) >= retention) {
            it = records.erase(it);
        } else {
            ++it;
        }
    }

    std::sort(records.begin(), records.end(),
        [](const DeletedMessageRecord &left, const DeletedMessageRecord &right) {
            const QDateTime leftTime = left.isDeleted()
                ? left.deletedAtUtc
                : left.firstSeenAtUtc;
            const QDateTime rightTime = right.isDeleted()
                ? right.deletedAtUtc
                : right.firstSeenAtUtc;
            return leftTime < rightTime;
        });

    while (!records.isEmpty()
            && estimatedBytes(accountKey) > current.maximumBytes) {
        records.removeFirst();
    }
}

void DeletedMessageArchive::maintenance(const QDateTime &utcNow) {
    const auto accounts = m_records.keys();
    for (const auto &account : accounts) {
        const auto previous = m_records.value(account);
        trimAccount(account, utcNow);
        if (previous.size() != m_records.value(account).size()) {
            if (saveAccount(account)) {
                emit changed(account);
            } else {
                m_records.insert(account, previous);
            }
        }
    }
}

bool DeletedMessageArchive::clearAccount(
        const QString &accountKey,
        QString *errorMessage) {
    QString error;
    if (!m_storage || !m_storage->clearScope(scope(accountKey), &error)) {
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    m_records.remove(accountKey);
    m_loaded.remove(accountKey);
    emit changed(accountKey);
    return true;
}

void DeletedMessageArchive::unloadAccount(const QString &accountKey) {
    m_records.remove(accountKey);
    m_loaded.remove(accountKey);
}

QString DeletedMessageArchive::lastError() const {
    return m_lastError;
}

} // namespace Mitaska
