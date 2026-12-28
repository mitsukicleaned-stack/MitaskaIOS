#pragma once

#include "RecordingHistory.h"

#include <QObject>
#include <QTimer>

namespace Mitaska {

class RecordingTracker final : public QObject {
    Q_OBJECT

public:
    explicit RecordingTracker(QObject *parent = nullptr);

    void setActive(bool active);
    [[nodiscard]] bool isActive() const;

    bool setSettings(
        const QString &accountKey,
        const RecordingSettings &settings,
        QString *errorMessage = nullptr);

    [[nodiscard]] RecordingSettings settings(
        const QString &accountKey) const;

    [[nodiscard]] RecordingHistory *history();
    [[nodiscard]] const RecordingHistory *history() const;

    bool recordingEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind,
        const QDateTime &observedAtUtc = QDateTime::currentDateTimeUtc());

    bool cancelEvent(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind,
        const QDateTime &observedAtUtc = QDateTime::currentDateTimeUtc());

    bool mediaMessageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind messageKind,
        const QDateTime &receivedAtUtc = QDateTime::currentDateTimeUtc());

    void maintenance(
        const QDateTime &utcNow = QDateTime::currentDateTimeUtc());

    [[nodiscard]] QList<ActiveRecording> activeRecordings(
        const QString &accountKey,
        const QString &chatKey) const;

    void clearChat(const QString &accountKey,const QString &chatKey);
    void clearAccount(const QString &accountKey);
    void clearAll();
    [[nodiscard]] QString lastError() const;

signals:
    void changed(const QString &accountKey, const QString &chatKey);
    void eventRecorded(const RecordingEvent &event);
    void errorOccurred(const QString &message);

private:
    [[nodiscard]] static QString sessionKey(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        RecordingKind kind);

    bool finish(
        const QString &key,
        const QDateTime &endedAtUtc,
        RecordingEndReason reason,
        bool mediaReceived);

    bool fail(const QString &message);

    RecordingHistory m_history;
    QHash<QString, ActiveRecording> m_sessions;
    QHash<QString, RecordingSettings> m_settings;
    QTimer m_timer;
    bool m_active = false;
    QString m_lastError;
};

} // namespace Mitaska
