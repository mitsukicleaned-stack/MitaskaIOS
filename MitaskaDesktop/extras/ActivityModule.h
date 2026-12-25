#pragma once

#include "ActivityTracker.h"

#include <QJsonObject>

namespace Mitaska {

class ActivityModule final : public QObject {
    Q_OBJECT

public:
    explicit ActivityModule(QObject *parent = nullptr);

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    void start();
    void stop();

    [[nodiscard]] ActivityTracker *tracker();
    [[nodiscard]] const ActivityTracker *tracker() const;

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    ActivityTracker *m_tracker = nullptr;
};

} // namespace Mitaska
