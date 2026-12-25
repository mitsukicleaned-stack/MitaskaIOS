#pragma once

#include "CommandPaletteWidget.h"
#include "ICommandPaletteHost.h"

namespace Mitaska {

class CommandPaletteController final : public QObject {
    Q_OBJECT

public:
    explicit CommandPaletteController(
        ICommandPaletteHost *host,
        QObject *parent = nullptr);
    ~CommandPaletteController() override;

    bool start(const QString &accountKey, QString *errorMessage = nullptr);
    void stop();

    void open();
    void refreshBuiltinCommands();

    [[nodiscard]] CommandRegistry *registry();
    [[nodiscard]] const CommandRegistry *registry() const;

signals:
    void errorOccurred(const QString &message);

private:
    ICommandPaletteHost *m_host = nullptr;
    CommandRegistry m_registry;
    CommandPaletteWidget *m_widget = nullptr;
    QString m_accountKey;
    bool m_shortcutAcquired = false;
};

} // namespace Mitaska
