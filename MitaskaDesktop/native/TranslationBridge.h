#pragma once
// The native Telegram provider and its existing eligibility gates are retained.
#include "boxes/translate_box.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_peer.h"
#include "history/history.h"
#include "lang/translate_provider.h"
#include "main/main_session.h"

namespace MitaskaDesktop {
inline bool refreshAutoTranslation(History *history,bool enabled) {
    if (!history) return false;
    const auto peer=history->peer;
    const auto eligible=enabled && !Core::App().passcodeLocked()
        && Core::App().settings().translateChatEnabled()
        && (history->session().premium() || peer->autoTranslation())
        && peer->translationFlag()==PeerData::TranslationFlag::Enabled;
    if (!eligible) {
        history->mitaskaAutoTranslateTo({});
        return false;
    }
    auto target=Core::App().settings().translateTo();
    if (!target) target=Ui::DefaultTranslateTo({});
    history->mitaskaAutoTranslateTo(target);
    return bool(target);
}
}
