#pragma once

#include "TimeService.h"

#include <QJsonObject>

namespace Mitaska {

class TimeModule final : public QObject {
    Q_OBJECT

public:
    explicit TimeModule(QObject *parent = nullptr);

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    void start();
    void stop();

    [[nodiscard]] TimeService *service();
    [[nodiscard]] const TimeService *service() const;

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    TimeService *m_service = nullptr;
    bool m_started = false;
};

} // namespace Mitaska
