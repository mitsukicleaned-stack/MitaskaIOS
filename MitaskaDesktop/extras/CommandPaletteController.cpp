#include "CommandPaletteController.h"

namespace Mitaska {
namespace {

const QKeySequence kActivationShortcut(QStringLiteral("Ctrl+K"));

} // namespace

CommandPaletteController::CommandPaletteController(
        ICommandPaletteHost *host,
        QObject *parent)
    : QObject(parent)
    , m_host(host)
    , m_widget(new CommandPaletteWidget(&m_registry)) {
    connect(
        m_widget,
        &CommandPaletteWidget::commandError,
        this,
        &CommandPaletteController::errorOccurred);
}

CommandPaletteController::~CommandPaletteController() {
    stop();
    delete m_widget;
}

bool CommandPaletteController::start(
        const QString &accountKey,
        QString *errorMessage) {
    m_accountKey = accountKey;
    refreshBuiltinCommands();

    if (!m_host || m_shortcutAcquired) {
        return m_shortcutAcquired;
    }

    QString error;
    m_shortcutAcquired = m_host->acquireShortcut(
        kActivationShortcut,
        this,
        [this] {
            open();
        },
        &error);

    if (!m_shortcutAcquired) {
        if (error.isEmpty()) {
            error = QStringLiteral(
                "Ctrl+K уже используется клиентом; палитра не будет перехватывать его.");
        }
        emit errorOccurred(error);
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

void CommandPaletteController::stop() {
    if (m_host && m_shortcutAcquired) {
        m_host->releaseShortcut(kActivationShortcut, this);
    }
    m_shortcutAcquired = false;

    if (m_widget) {
        m_widget->hide();
    }
}

void CommandPaletteController::open() {
    refreshBuiltinCommands();
    m_widget->openForAccount(m_accountKey);
}

void CommandPaletteController::refreshBuiltinCommands() {
    const QString prefix = QStringLiteral("builtin.") + m_accountKey;

    const auto existing = m_registry.search(m_accountKey, QString(), 0);
    for (const auto &command : existing) {
        if (command.id.startsWith(prefix)) {
            m_registry.unregisterCommand(command.id);
        }
    }

    m_registry.registerCommand(Command{
        .id = prefix + QStringLiteral(".settings"),
        .title = QStringLiteral("Открыть настройки Mitaska"),
        .category = QStringLiteral("Настройки"),
        .description = QStringLiteral("Перейти к параметрам дополнительных модулей"),
        .keywords = {QStringLiteral("preferences"), QStringLiteral("config")},
        .action = [this] {
            if (m_host) {
                m_host->openSettings(m_accountKey, QStringLiteral("mitaska"));
            }
        }
    });

    if (!m_host) {
        return;
    }

    const auto modules = m_host->moduleStates();
    for (const auto &module : modules) {
        const QString id = prefix + QStringLiteral(".module.") + module.id;
        const QString title = module.enabled
            ? QStringLiteral("Отключить модуль: %1").arg(module.title)
            : QStringLiteral("Включить модуль: %1").arg(module.title);

        m_registry.registerCommand(Command{
            .id = id,
            .title = title,
            .category = QStringLiteral("Модули"),
            .description = module.id,
            .keywords = {module.id, QStringLiteral("module")},
            .action = [this, module] {
                if (!m_host) {
                    return;
                }
                QString error;
                if (!m_host->setModuleEnabled(
                        module.id,
                        !module.enabled,
                        &error)) {
                    emit errorOccurred(error);
                }
            }
        });
    }
}

CommandRegistry *CommandPaletteController::registry() {
    return &m_registry;
}

const CommandRegistry *CommandPaletteController::registry() const {
    return &m_registry;
}

} // namespace Mitaska
