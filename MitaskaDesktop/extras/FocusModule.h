#pragma once

#include "FocusService.h"

#include <QJsonObject>

namespace Mitaska {

class FocusModule final : public QObject {
    Q_OBJECT

public:
    explicit FocusModule(IFocusHost *host, QObject *parent = nullptr);
    ~FocusModule() override;

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    void start();
    void stop();

    [[nodiscard]] FocusService *service();

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    FocusService *m_service = nullptr;
};

} // namespace Mitaska
