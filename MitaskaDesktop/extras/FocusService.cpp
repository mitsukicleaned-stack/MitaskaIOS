#include "FocusService.h"

#include <algorithm>

namespace Mitaska {
namespace {

[[nodiscard]] FocusResult failure(FocusError error, const QString &message) {
    return {error, message};
}

} // namespace

FocusService::FocusService(IFocusHost *host, QObject *parent)
    : QObject(parent)
    , m_host(host) {
    m_timer.setInterval(1000);
    m_timer.setTimerType(Qt::CoarseTimer);

    connect(&m_timer, &QTimer::timeout, this, [this] {
        maintenance();
    });
}

FocusService::~FocusService() {
    stop();
}

void FocusService::start() {
    if (m_started) {
        return;
    }
    m_started = true;
    m_timer.start();
    maintenance();
}

void FocusService::stop() {
    m_timer.stop();

    const auto accounts = m_active.keys();
    for (const auto &account : accounts) {
        restoreSession(account);
    }

    m_started = false;
}

bool FocusService::setProfile(
        const QString &accountKey,
        const FocusProfile &profile,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (accountKey.isEmpty()
            || profile.id.trimmed().isEmpty()
            || profile.title.trimmed().isEmpty()) {
        return fail(QStringLiteral("Профиль должен содержать аккаунт, ID и название."));
    }

    for (const auto &schedule : profile.schedules) {
        if (!schedule.isValid()) {
            return fail(QStringLiteral("Профиль содержит некорректное расписание."));
        }
    }

    m_profiles[accountKey].insert(profile.id, profile);
    emit profilesChanged(accountKey);

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

void FocusService::removeProfile(
        const QString &accountKey,
        const QString &profileId) {
    if (m_active.contains(accountKey)
            && m_active[accountKey].info.profileId == profileId) {
        return;
    }

    if (m_profiles[accountKey].remove(profileId) != 0) {
        emit profilesChanged(accountKey);
    }
}

FocusProfile FocusService::profile(
        const QString &accountKey,
        const QString &profileId) const {
    return m_profiles.value(accountKey).value(profileId);
}

QList<FocusProfile> FocusService::profiles(
        const QString &accountKey) const {
    return m_profiles.value(accountKey).values();
}

void FocusService::replaceProfiles(
        const QString &accountKey,
        const QList<FocusProfile> &profiles) {
    QHash<QString, FocusProfile> replacement;
    for (const auto &profile : profiles) {
        replacement.insert(profile.id, profile);
    }

    m_profiles.insert(accountKey, replacement);
    emit profilesChanged(accountKey);
}

FocusResult FocusService::startFocus(
        const QString &accountKey,
        const QString &profileId,
        int durationMinutes) {
    if (durationMinutes < 0 || durationMinutes > 7 * 24 * 60) {
        return failure(
            FocusError::InvalidSchedule,
            QStringLiteral("Длительность должна быть от 0 до 10080 минут."));
    }
    const auto now = QDateTime::currentDateTimeUtc();
    return startFocusAt(accountKey, profileId, now,
        durationMinutes == 0 ? QDateTime() : now.addSecs(qint64(durationMinutes) * 60));
}

FocusResult FocusService::startFocusAt(
        const QString &accountKey,
        const QString &profileId,
        const QDateTime &now,
        const QDateTime &end) {
    if (accountKey.isEmpty()
            || !m_profiles.value(accountKey).contains(profileId)) {
        return failure(
            FocusError::InvalidProfile,
            QStringLiteral("Профиль концентрации не найден."));
    }

    if (m_active.contains(accountKey)) {
        return failure(
            FocusError::AlreadyActive,
            QStringLiteral("Для аккаунта уже активен другой профиль."));
    }

    if (!m_host) {
        return failure(
            FocusError::HostUnavailable,
            QStringLiteral("Интерфейс Focus не подключён."));
    }

    const auto selectedProfile = m_profiles[accountKey][profileId];
    FocusHostState previous;
    QString error;

    if (!m_host->captureState(accountKey, &previous, &error)) {
        return failure(
            FocusError::HostFailed,
            error.isEmpty()
                ? QStringLiteral("Не удалось сохранить исходное состояние клиента.")
                : error);
    }

    const FocusHostState desired{
        .hiddenCategories = selectedProfile.hiddenCategories,
        .notificationsSuppressed = true,
        .whitelist = selectedProfile.importantContacts
    };

    if (!m_host->applyState(accountKey, desired, &error)) {
        return failure(
            FocusError::HostFailed,
            error.isEmpty()
                ? QStringLiteral("Клиент не смог применить профиль.")
                : error);
    }

    ActiveSession session;
    session.previousState = previous;
    session.info = {
        .accountKey = accountKey,
        .profileId = profileId,
        .startedAtUtc = now,
        .endsAtUtc = end
    };

    m_active.insert(accountKey, session);
    emit sessionStarted(session.info);
    return {};
}

FocusResult FocusService::stopFocus(const QString &accountKey) {
    if (!m_active.contains(accountKey)) {
        return failure(
            FocusError::NotActive,
            QStringLiteral("Режим концентрации не активен."));
    }

    return restoreSession(accountKey);
}

std::optional<FocusSessionInfo> FocusService::activeSession(
        const QString &accountKey) const {
    const auto it = m_active.constFind(accountKey);
    if (it == m_active.cend()) {
        return std::nullopt;
    }
    return it.value().info;
}

void FocusService::maintenance(const QDateTime &utcNow) {
    if (!m_started || !utcNow.isValid()) {
        return;
    }

    const auto activeAccounts = m_active.keys();
    for (const auto &account : activeAccounts) {
        const auto session = m_active.value(account);
        if (session.info.endsAtUtc.isValid()
                && session.info.endsAtUtc <= utcNow) {
            restoreSession(account);
        }
    }

    const auto accounts = m_profiles.keys();
    for (const auto &account : accounts) {
        if (m_active.contains(account)) {
            continue;
        }

        const QDateTime localNow = utcNow.toLocalTime();
        auto profileIds = m_profiles.value(account).keys();
        std::sort(profileIds.begin(), profileIds.end());

        for (const auto &profileId : profileIds) {
            if (m_active.contains(account)) break;
            const auto selected = m_profiles.value(account).value(profileId);

            for (const auto &schedule : selected.schedules) {
                if (m_active.contains(account)) break;
                if (!schedule.enabled || !schedule.isValid()) {
                    continue;
                }

                // Проверяются сегодняшний и вчерашний запуск, чтобы поддержать
                // расписания, пересекающие полночь.
                for (int offset = 0; offset >= -1; --offset) {
                    const QDate date = localNow.date().addDays(offset);
                    if (!schedule.daysOfWeek.contains(date.dayOfWeek())) {
                        continue;
                    }

                    const QDateTime start(date, schedule.start, Qt::LocalTime);
                    const QDateTime end = start.addSecs(
                        qint64(schedule.durationMinutes) * 60);

                    if (localNow < start || localNow >= end) {
                        continue;
                    }

                    const QString runId = account + QChar(0x1f)
                        + profileId + QChar(0x1f)
                        + schedule.id + QChar(0x1f)
                        + start.toString(Qt::ISODate);

                    if (m_completedScheduleRuns.contains(runId)) {
                        continue;
                    }

                    const auto result = startFocusAt(
                        account, profileId, utcNow.toUTC(), end.toUTC());

                    if (result.succeeded()) {
                        m_completedScheduleRuns.insert(runId);
                    } else {
                        emit errorOccurred(account, result.message);
                    }

                    if (m_completedScheduleRuns.size() > 1000) {
                        m_completedScheduleRuns.clear();
                        m_completedScheduleRuns.insert(runId);
                    }
                    break;
                }
            }
        }
    }
}

FocusResult FocusService::restoreSession(const QString &accountKey) {
    const auto it = m_active.find(accountKey);
    if (it == m_active.end()) {
        return failure(
            FocusError::NotActive,
            QStringLiteral("Сессия концентрации не найдена."));
    }

    const auto session = it.value();
    QString error;

    const bool restored = m_host && m_host->restoreState(
        accountKey,
        session.previousState,
        &error);

    if (!restored) {
        const QString message = error.isEmpty()
            ? QStringLiteral("Не удалось восстановить состояние клиента.")
            : error;
        emit errorOccurred(accountKey, message);

        // Сессия сохраняется, чтобы можно было повторить восстановление.
        return failure(FocusError::HostFailed, message);
    }

    m_active.erase(it);
    emit sessionStopped(accountKey, session.info.profileId);
    return {};
}

void FocusService::ensureDefaultProfiles(const QString &accountKey) {
    if (!m_profiles.contains(accountKey)) {
        m_profiles.insert(accountKey, {});
    }

    const QList<QPair<QString, QString>> defaults{
        {QStringLiteral("work"), QStringLiteral("Работа")},
        {QStringLiteral("study"), QStringLiteral("Учёба")},
        {QStringLiteral("rest"), QStringLiteral("Отдых")}
    };

    for (const auto &item : defaults) {
        if (!m_profiles[accountKey].contains(item.first)) {
            m_profiles[accountKey].insert(item.first, FocusProfile{
                .id = item.first,
                .title = item.second
            });
        }
    }
}

} // namespace Mitaska
