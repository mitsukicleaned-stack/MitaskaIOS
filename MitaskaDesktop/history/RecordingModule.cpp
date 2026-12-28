#include "RecordingModule.h"

namespace Mitaska {

RecordingModule::RecordingModule(QObject *parent)
    : QObject(parent)
    , m_tracker(new RecordingTracker(this)) {
}

QString RecordingModule::moduleId() {
    return QStringLiteral("mitaska.recording_history");
}

int RecordingModule::settingsVersion() {
    return 1;
}

void RecordingModule::start() {
    m_tracker->setActive(true);
}

void RecordingModule::stop() {
    m_tracker->setActive(false);
}

RecordingTracker *RecordingModule::tracker() {
    return m_tracker;
}

QJsonObject RecordingModule::exportSettings(
        const QString &accountKey) const {
    const auto value = m_tracker->settings(accountKey);
    return {
        {QStringLiteral("enabled"), value.enabled},
        {QStringLiteral("retentionHours"), value.retentionHours},
        {QStringLiteral("maximumEvents"), value.maximumEventsPerChat}
    };
}

bool RecordingModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    const auto enabled = settings.value(QStringLiteral("enabled"));
    const auto retention = settings.value(QStringLiteral("retentionHours"));
    const auto maximum = settings.value(QStringLiteral("maximumEvents"));

    if (!enabled.isBool() || !retention.isDouble() || !maximum.isDouble()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Некорректный формат настроек.");
        }
        return false;
    }

    const RecordingSettings value{
        .enabled = enabled.toBool(),
        .retentionHours = retention.toInt(),
        .maximumEventsPerChat = maximum.toInt()
    };

    if (value.retentionHours != retention.toDouble()
            || value.maximumEventsPerChat != maximum.toDouble()
            || !m_tracker->setSettings(accountKey, value, errorMessage)) {
        if (errorMessage && errorMessage->isEmpty()) {
            *errorMessage = QStringLiteral("Настройки вне допустимого диапазона.");
        }
        return false;
    }

    return true;
}

} // namespace Mitaska
