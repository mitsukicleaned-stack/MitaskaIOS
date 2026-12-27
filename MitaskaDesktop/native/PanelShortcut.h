#pragma once
#include <QKeyEvent>

namespace MitaskaDesktop {
// Do not use upstream kCommonModifiers: it deliberately omits Alt.
inline bool matchesPanelShortcut(int key, Qt::KeyboardModifiers modifiers,
        quint32 windowsVirtualKey = 0) {
    constexpr auto mask = Qt::ShiftModifier | Qt::ControlModifier
        | Qt::AltModifier | Qt::MetaModifier;
    return (key == Qt::Key_M || windowsVirtualKey == 0x4d)
        && (modifiers & mask) == (Qt::ControlModifier | Qt::AltModifier);
}
inline bool isPanelShortcut(const QKeyEvent *event) {
#ifdef Q_OS_WIN
    const auto vk = event->nativeVirtualKey();
#else
    const auto vk = quint32(0);
#endif
    return matchesPanelShortcut(event->key(), event->modifiers(), vk);
}
}
