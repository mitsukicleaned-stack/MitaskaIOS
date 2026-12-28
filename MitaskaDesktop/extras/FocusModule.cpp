#include "FocusModule.h"

#include <QJsonArray>

namespace Mitaska {
namespace {

[[nodiscard]] QJsonArray setToJson(const QSet<QString> &values) {
    auto list = values.values();
    std::sort(list.begin(), list.end());
    return QJsonArray::fromStringList(list);
}

[[nodiscard]] QSet<QString> jsonToSet(const QJsonValue &value) {
    QSet<QString> result;
    for (const auto &item : value.toArray()) {
        if (item.isString() && !item.toString().isEmpty()) {
            result.insert(item.toString());
        }
    }
    return result;
}

[[nodiscard]] QJsonObject scheduleToJson(const FocusSchedule &schedule) {
    QJsonArray days;
    auto sortedDays = schedule.daysOfWeek.values();
    std::sort(sortedDays.begin(), sortedDays.end());
    for (int day : sortedDays) {
        days.push_back(day);
    }

    return {
        {QStringLiteral("id"), schedule.id},
        {QStringLiteral("enabled"), schedule.enabled},
        {QStringLiteral("days"), days},
        {QStringLiteral("start"), schedule.start.toString(QStringLiteral("HH:mm"))},
        {QStringLiteral("duration"), schedule.durationMinutes}
    };
}

} // namespace

FocusModule::FocusModule(IFocusHost *host, QObject *parent)
    : QObject(parent)
    , m_service(new FocusService(host, this)) {
}

FocusModule::~FocusModule() {
    m_service->stop();
}

QString FocusModule::moduleId() {
    return QStringLiteral("mitaska.focus");
}

int FocusModule::settingsVersion() {
    return 1;
}

void FocusModule::start() {
    m_service->start();
}

void FocusModule::stop() {
    m_service->stop();
}

FocusService *FocusModule::service() {
    return m_service;
}

QJsonObject FocusModule::exportSettings(
        const QString &accountKey) const {
    QJsonArray result;

    auto profiles = m_service->profiles(accountKey);
    std::sort(profiles.begin(), profiles.end(),
        [](const FocusProfile &left, const FocusProfile &right) {
            return left.id < right.id;
        });

    for (const auto &profile : profiles) {
        QJsonArray schedules;
        for (const auto &schedule : profile.schedules) {
            schedules.push_back(scheduleToJson(schedule));
        }

        result.push_back(QJsonObject{
            {QStringLiteral("id"), profile.id},
            {QStringLiteral("title"), profile.title},
            {QStringLiteral("hidden"), setToJson(profile.hiddenCategories)},
            {QStringLiteral("whitelist"), setToJson(profile.importantContacts)},
            {QStringLiteral("schedules"), schedules}
        });
    }

    return {{QStringLiteral("profiles"), result}};
}

bool FocusModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    QList<FocusProfile> profiles;

    for (const auto &item : settings.value(QStringLiteral("profiles")).toArray()) {
        if (!item.isObject()) {
            return fail(QStringLiteral("Некорректный профиль Focus."));
        }

        const auto object = item.toObject();
        FocusProfile profile;
        profile.id = object.value(QStringLiteral("id")).toString();
        profile.title = object.value(QStringLiteral("title")).toString();
        profile.hiddenCategories = jsonToSet(object.value(QStringLiteral("hidden")));
        profile.importantContacts = jsonToSet(object.value(QStringLiteral("whitelist")));

        for (const auto &scheduleValue :
                object.value(QStringLiteral("schedules")).toArray()) {
            const auto value = scheduleValue.toObject();
            FocusSchedule schedule;
            schedule.id = value.value(QStringLiteral("id")).toString();
            schedule.enabled = value.value(QStringLiteral("enabled")).toBool(true);
            schedule.start = QTime::fromString(
                value.value(QStringLiteral("start")).toString(),
                QStringLiteral("HH:mm"));
            schedule.durationMinutes = value.value(
                QStringLiteral("duration")).toInt(60);

            for (const auto &day : value.value(QStringLiteral("days")).toArray()) {
                schedule.daysOfWeek.insert(day.toInt());
            }

            if (!schedule.isValid()) {
                return fail(QStringLiteral("Некорректное расписание Focus."));
            }
            profile.schedules.push_back(schedule);
        }

        if (profile.id.isEmpty() || profile.title.isEmpty()) {
            return fail(QStringLiteral("Некорректный профиль Focus."));
        }
        profiles.push_back(profile);
    }

    m_service->replaceProfiles(accountKey, profiles);

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

} // namespace Mitaska
