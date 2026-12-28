#include "TimeModule.h"

#include <QJsonArray>

namespace Mitaska {

TimeModule::TimeModule(QObject *parent)
    : QObject(parent)
    , m_service(new TimeService(this)) {
}

QString TimeModule::moduleId() {
    return QStringLiteral("mitaska.time");
}

int TimeModule::settingsVersion() {
    return 1;
}

void TimeModule::start() {
    m_started = true;
}

void TimeModule::stop() {
    m_started = false;
}

TimeService *TimeModule::service() {
    return m_service;
}

const TimeService *TimeModule::service() const {
    return m_service;
}

QJsonObject TimeModule::exportSettings(
        const QString &accountKey) const {
    QJsonObject chats;
    const auto settings = m_service->accountSettings(accountKey);

    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        chats.insert(it.key(), QJsonObject{
            {QStringLiteral("zone"), it.value().timeZoneId},
            {QStringLiteral("show"), it.value().showLocalTime},
            {QStringLiteral("night"), it.value().nightIndicator},
            {QStringLiteral("nightStart"), it.value().nightStartHour},
            {QStringLiteral("nightEnd"), it.value().nightEndHour}
        });
    }

    return {{QStringLiteral("chats"), chats}};
}

bool TimeModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (!m_started || accountKey.isEmpty()) {
        return fail(QStringLiteral("Модуль не запущен или аккаунт не указан."));
    }

    const auto chatsValue = settings.value(QStringLiteral("chats"));
    if (!chatsValue.isObject()) {
        return fail(QStringLiteral("Некорректные настройки Mitaska Time."));
    }

    m_service->clearAccount(accountKey);

    const QJsonObject chats = chatsValue.toObject();
    for (auto it = chats.begin(); it != chats.end(); ++it) {
        if (!it.value().isObject()) {
            return fail(QStringLiteral("Некорректная запись часового пояса."));
        }

        const QJsonObject value = it.value().toObject();
        ContactTimeSettings contact;
        contact.timeZoneId = value.value(QStringLiteral("zone")).toString();
        contact.showLocalTime = value.value(QStringLiteral("show")).toBool(true);
        contact.nightIndicator = value.value(QStringLiteral("night")).toBool(true);
        contact.nightStartHour = value.value(QStringLiteral("nightStart")).toInt(22);
        contact.nightEndHour = value.value(QStringLiteral("nightEnd")).toInt(7);

        QString error;
        if (!m_service->setContactSettings(
                accountKey,
                it.key(),
                contact,
                &error)) {
            return fail(error);
        }
    }

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

} // namespace Mitaska
