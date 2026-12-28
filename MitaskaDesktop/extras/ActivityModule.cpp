#include "ActivityModule.h"

namespace Mitaska {

ActivityModule::ActivityModule(QObject *parent)
    : QObject(parent)
    , m_tracker(new ActivityTracker(this)) {
}

QString ActivityModule::moduleId() {
    return QStringLiteral("mitaska.activity");
}

int ActivityModule::settingsVersion() {
    return 1;
}

void ActivityModule::start() {
    m_tracker->setActive(true);
}

void ActivityModule::stop() {
    m_tracker->setActive(false);
}

ActivityTracker *ActivityModule::tracker() {
    return m_tracker;
}

const ActivityTracker *ActivityModule::tracker() const {
    return m_tracker;
}

QJsonObject ActivityModule::exportSettings(
        const QString &accountKey) const {
    QJsonObject chats;
    const auto settings = m_tracker->history()->accountSettings(accountKey);

    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        chats.insert(it.key(), QJsonObject{
            {QStringLiteral("enabled"), it.value().enabled},
            {QStringLiteral("retentionHours"), it.value().retentionHours},
            {QStringLiteral("maximumEvents"), it.value().maximumEvents}
        });
    }

    return {{QStringLiteral("chats"), chats}};
}

bool ActivityModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (accountKey.isEmpty()) {
        return fail(QStringLiteral("Не указан аккаунт."));
    }

    const auto chatsValue = settings.value(QStringLiteral("chats"));
    if (!chatsValue.isObject()) {
        return fail(QStringLiteral("Некорректные настройки Mitaska Activity."));
    }

    const QJsonObject chats = chatsValue.toObject();
    QHash<QString, ChatActivitySettings> validated;

    for (auto it = chats.begin(); it != chats.end(); ++it) {
        if (it.key().isEmpty() || !it.value().isObject()) {
            return fail(QStringLiteral("Некорректная запись настроек активности."));
        }

        const auto object = it.value().toObject();
        const auto enabled = object.value(QStringLiteral("enabled"));
        const auto retention = object.value(QStringLiteral("retentionHours"));
        const auto maximum = object.value(QStringLiteral("maximumEvents"));

        if (!enabled.isBool() || !retention.isDouble() || !maximum.isDouble()) {
            return fail(QStringLiteral("Некорректные параметры активности."));
        }

        const int retentionHours = retention.toInt(-1);
        const int maximumEvents = maximum.toInt(-1);

        if (retention.toDouble() != retentionHours
                || maximum.toDouble() != maximumEvents
                || retentionHours < 1
                || retentionHours > 24 * 365
                || maximumEvents < 1
                || maximumEvents > 10000) {
            return fail(QStringLiteral("Параметры активности вне допустимого диапазона."));
        }

        validated.insert(it.key(), ChatActivitySettings{
            .enabled = enabled.toBool(),
            .retentionHours = retentionHours,
            .maximumEvents = maximumEvents
        });
    }

    // Все записи проверены до замены настроек аккаунта.
    m_tracker->clearAccount(accountKey);
    m_tracker->history()->replaceAccountSettings(accountKey, validated);

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

} // namespace Mitaska
