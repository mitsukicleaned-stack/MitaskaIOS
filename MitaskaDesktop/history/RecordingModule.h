#pragma once

#include "RecordingTracker.h"

#include <QJsonObject>

namespace Mitaska {

class RecordingModule final : public QObject {
    Q_OBJECT

public:
    explicit RecordingModule(QObject *parent = nullptr);

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    void start();
    void stop();

    [[nodiscard]] RecordingTracker *tracker();

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    RecordingTracker *m_tracker = nullptr;
};

} // namespace Mitaska
