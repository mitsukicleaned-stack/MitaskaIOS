#include "DeletedMessagesModule.h"

namespace Mitaska {

DeletedMessagesModule::DeletedMessagesModule(
        IProtectedStorage *storage,
        QObject *parent)
    : QObject(parent)
    , m_archive(new DeletedMessageArchive(storage, this)) {
}

QString DeletedMessagesModule::moduleId() {
    return QStringLiteral("mitaska.deleted_messages");
}

int DeletedMessagesModule::settingsVersion() {
    return 1;
}

bool DeletedMessagesModule::start(
        const QString &accountKey,
        QString *errorMessage) {
    return m_archive->loadAccount(accountKey, errorMessage);
}

void DeletedMessagesModule::stop(const QString &accountKey) {
    m_archive->unloadAccount(accountKey);
}

DeletedMessageArchive *DeletedMessagesModule::archive() {
    return m_archive;
}

QJsonObject DeletedMessagesModule::exportSettings(
        const QString &accountKey) const {
    const auto value = m_archive->settings(accountKey);
    return {
        {"enabled", value.enabled},
        {"retentionDays", value.retentionDays},
        {"maximumBytes", QString::number(value.maximumBytes)}
    };
}

bool DeletedMessagesModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    bool sizeValid = false;
    const qint64 maximum = settings.value("maximumBytes")
        .toString().toLongLong(&sizeValid);

    if (!settings.value("enabled").isBool()
            || !settings.value("retentionDays").isDouble()
            || !sizeValid) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Некорректные настройки архива.");
        }
        return false;
    }

    return m_archive->setSettings(accountKey, DeletedArchiveSettings{
        .enabled = settings.value("enabled").toBool(),
        .retentionDays = settings.value("retentionDays").toInt(),
        .maximumBytes = maximum
    }, errorMessage);
}

} // namespace Mitaska
