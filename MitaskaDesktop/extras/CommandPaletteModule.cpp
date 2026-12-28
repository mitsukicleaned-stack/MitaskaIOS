#include "CommandPaletteModule.h"

#include <QJsonArray>

namespace Mitaska {
namespace {

[[nodiscard]] QStringList stringList(const QJsonValue &value) {
    QStringList result;
    const auto array = value.toArray();

    for (const auto &item : array) {
        if (item.isString()) {
            result.push_back(item.toString());
        }
    }
    return result;
}

} // namespace

CommandPaletteModule::CommandPaletteModule(
        ICommandPaletteHost *host,
        QObject *parent)
    : QObject(parent)
    , m_controller(new CommandPaletteController(host, this)) {
}

CommandPaletteModule::~CommandPaletteModule() {
    m_controller->stop();
}

QString CommandPaletteModule::moduleId() {
    return QStringLiteral("mitaska.command_palette");
}

int CommandPaletteModule::settingsVersion() {
    return 1;
}

bool CommandPaletteModule::start(
        const QString &accountKey,
        QString *errorMessage) {
    m_accountKey = accountKey;
    return m_controller->start(accountKey, errorMessage);
}

void CommandPaletteModule::stop() {
    m_controller->stop();
}

CommandPaletteController *CommandPaletteModule::controller() {
    return m_controller;
}

QJsonObject CommandPaletteModule::exportSettings(
        const QString &accountKey) const {
    return {
        {
            QStringLiteral("favorites"),
            QJsonArray::fromStringList(
                m_controller->registry()->favorites(accountKey))
        },
        {
            QStringLiteral("recents"),
            QJsonArray::fromStringList(
                m_controller->registry()->recents(accountKey))
        }
    };
}

void CommandPaletteModule::importSettings(
        const QString &accountKey,
        const QJsonObject &settings) {
    m_controller->registry()->replaceFavorites(
        accountKey,
        stringList(settings.value(QStringLiteral("favorites"))));

    m_controller->registry()->replaceRecents(
        accountKey,
        stringList(settings.value(QStringLiteral("recents"))));
}

} // namespace Mitaska
