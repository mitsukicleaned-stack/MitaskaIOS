#pragma once

#include "CommandPaletteController.h"

#include <QJsonObject>

namespace Mitaska {

class CommandPaletteModule final : public QObject {
    Q_OBJECT

public:
    explicit CommandPaletteModule(
        ICommandPaletteHost *host,
        QObject *parent = nullptr);
    ~CommandPaletteModule() override;

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    bool start(const QString &accountKey, QString *errorMessage = nullptr);
    void stop();

    [[nodiscard]] CommandPaletteController *controller();

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    void importSettings(
        const QString &accountKey,
        const QJsonObject &settings);

private:
    CommandPaletteController *m_controller = nullptr;
    QString m_accountKey;
};

} // namespace Mitaska
