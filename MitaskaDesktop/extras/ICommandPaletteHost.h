#pragma once

#include <QKeySequence>
#include <QObject>
#include <QString>

#include <functional>

namespace Mitaska {

struct ModuleCommandState final {
    QString id;
    QString title;
    bool enabled = false;
};

class ICommandPaletteHost {
public:
    virtual ~ICommandPaletteHost() = default;

    // Адаптер должен проверить конфликт и установить обработчик в контексте
    // клиента. Это не обязана быть общесистемная горячая клавиша.
    virtual bool acquireShortcut(
        const QKeySequence &sequence,
        QObject *context,
        std::function<void()> callback,
        QString *errorMessage) = 0;

    virtual void releaseShortcut(
        const QKeySequence &sequence,
        QObject *context) = 0;

    virtual void openSettings(
        const QString &accountKey,
        const QString &page) = 0;

    virtual QList<ModuleCommandState> moduleStates() = 0;

    virtual bool setModuleEnabled(
        const QString &moduleId,
        bool enabled,
        QString *errorMessage) = 0;
};

} // namespace Mitaska
