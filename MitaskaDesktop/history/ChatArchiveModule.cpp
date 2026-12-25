#include "ChatArchiveModule.h"

namespace Mitaska {

ChatArchiveModule::ChatArchiveModule(
        IArchiveVault *vault,
        IChatArchiveHost *host,
        QObject *parent)
    : QObject(parent)
    , m_service(new ChatArchiveService(vault, host, this)) {
}

QString ChatArchiveModule::moduleId() {
    return QStringLiteral("mitaska.chat_archive");
}

int ChatArchiveModule::settingsVersion() {
    return 1;
}

bool ChatArchiveModule::start(
        const QString &accountKey,
        const QString &password,
        QString *errorMessage) {
    return m_service->unlock(accountKey, password, errorMessage);
}

void ChatArchiveModule::stop(const QString &accountKey) {
    m_service->lock(accountKey);
}

ChatArchiveService *ChatArchiveModule::service() {
    return m_service;
}

const ChatArchiveService *ChatArchiveModule::service() const {
    return m_service;
}

QJsonObject ChatArchiveModule::exportSettings(
        const QString &accountKey) const {
    const auto value = m_service->settings(accountKey);
    return {
        {QStringLiteral("enabled"), value.enabled},
        {
            QStringLiteral("maximumBytes"),
            QString::number(value.maximumBytes)
        }
    };
}

bool ChatArchiveModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    const auto enabled = settings.value(QStringLiteral("enabled"));
    const auto maximumValue = settings.value(QStringLiteral("maximumBytes"));

    bool maximumValid = false;
    const qint64 maximum = maximumValue.toString().toLongLong(&maximumValid);

    if (accountKey.isEmpty()
            || !enabled.isBool()
            || !maximumValue.isString()
            || !maximumValid) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                "Некорректные настройки локального архива.");
        }
        return false;
    }

    return m_service->setSettings(
        accountKey,
        ArchiveSettings{
            .enabled = enabled.toBool(),
            .maximumBytes = maximum
        },
        errorMessage);
}

} // namespace Mitaska
