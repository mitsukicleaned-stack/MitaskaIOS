#pragma once

#include "IFocusHost.h"

#include <QHash>
#include <QObject>
#include <QTimer>

#include <optional>

namespace Mitaska {

class FocusService final : public QObject {
    Q_OBJECT

public:
    explicit FocusService(IFocusHost *host, QObject *parent = nullptr);
    ~FocusService() override;

    void start();
    void stop();

    bool setProfile(
        const QString &accountKey,
        const FocusProfile &profile,
        QString *errorMessage = nullptr);

    void removeProfile(
        const QString &accountKey,
        const QString &profileId);

    [[nodiscard]] FocusProfile profile(
        const QString &accountKey,
        const QString &profileId) const;

    [[nodiscard]] QList<FocusProfile> profiles(
        const QString &accountKey) const;

    void replaceProfiles(
        const QString &accountKey,
        const QList<FocusProfile> &profiles);

    FocusResult startFocus(
        const QString &accountKey,
        const QString &profileId,
        int durationMinutes);

    FocusResult stopFocus(const QString &accountKey);

    [[nodiscard]] std::optional<FocusSessionInfo> activeSession(
        const QString &accountKey) const;

    // Вызывается таймером. Также используется тестами с явно заданным временем.
    void maintenance(const QDateTime &utcNow = QDateTime::currentDateTimeUtc());

signals:
    void sessionStarted(const FocusSessionInfo &session);
    void sessionStopped(const QString &accountKey, const QString &profileId);
    void profilesChanged(const QString &accountKey);
    void errorOccurred(const QString &accountKey, const QString &message);

private:
    struct ActiveSession final {
        FocusSessionInfo info;
        FocusHostState previousState;
    };

    FocusResult startFocusAt(const QString &accountKey, const QString &profileId,
        const QDateTime &now, const QDateTime &end);
    FocusResult restoreSession(const QString &accountKey);
    void ensureDefaultProfiles(const QString &accountKey);

    IFocusHost *m_host = nullptr;
    QHash<QString, QHash<QString, FocusProfile>> m_profiles;
    QHash<QString, ActiveSession> m_active;
    QSet<QString> m_completedScheduleRuns;
    QTimer m_timer;
    bool m_started = false;
};

} // namespace Mitaska
