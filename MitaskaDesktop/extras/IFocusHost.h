#pragma once

#include "FocusTypes.h"

namespace Mitaska {

class IFocusHost {
public:
    virtual ~IFocusHost() = default;

    // Возвращает исходные настройки, а не состояние другого профиля Mitaska.
    virtual bool captureState(
        const QString &accountKey,
        FocusHostState *state,
        QString *errorMessage) = 0;

    // Скрытие категорий и подавление уведомлений выполняются локально.
    virtual bool applyState(
        const QString &accountKey,
        const FocusHostState &state,
        QString *errorMessage) = 0;

    virtual bool restoreState(
        const QString &accountKey,
        const FocusHostState &state,
        QString *errorMessage) = 0;
};

} // namespace Mitaska
