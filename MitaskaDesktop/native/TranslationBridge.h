#pragma once
// The native Telegram provider and its existing eligibility gates are retained.
#include "boxes/translate_box.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_peer.h"
#include "history/history.h"
#include "lang/translate_provider.h"
#include "lang/translate_mtproto_provider.h"
#include "Desktop.h"
#include <QPointer>
#include <QObject>
#include <memory>
#include "main/main_session.h"
#include "window/window_session_controller.h"

namespace MitaskaDesktop {
inline void chooseTranslationTarget(Window::SessionController &controller) {
    if(Core::App().passcodeLocked())return;
    auto target=Core::App().settings().translateTo();
    if(!target)target=Ui::DefaultTranslateTo({});
    controller.show(Ui::ChooseTranslateToBox(target,[](LanguageId id){
        if(!id || Core::App().passcodeLocked())return;
        Core::App().settings().setTranslateTo(id);
        Core::App().saveSettingsDelayed();
    }));
}
inline bool refreshAutoTranslation(History *history,bool enabled) {
    if (!history) return false;
    const auto peer=history->peer;
    const auto eligible=enabled && !Core::App().passcodeLocked()
        && Core::App().settings().translateChatEnabled()
        && Ui::MitaskaUsesMtprotoTranslation()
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
inline void requestDraftTranslation(Main::Session &session,QString text,QObject *lifetime,DraftResult done) {
    if (!lifetime || Core::App().passcodeLocked() || text.trimmed().isEmpty() || text.size()>24000) {
        done({},QStringLiteral("Черновик пуст, заблокирован или слишком длинный"));return;
    }
    auto target=Core::App().settings().translateTo();
    if(!target) target=Ui::DefaultTranslateTo({});
    if(!target) {done({},QStringLiteral("Не задан язык перевода"));return;}
    auto provider=std::shared_ptr<Ui::TranslateProvider>(Ui::CreateMTProtoTranslateProvider(&session));
    // The panel owns the provider and therefore its in-flight request. It is
    // destroyed when the panel closes, the account logs out or the app locks.
    auto owner=new QObject(lifetime);
    QObject::connect(owner,&QObject::destroyed,[provider]{});
    auto request=Ui::TranslateProviderRequest{};
    request.text=TextWithEntities{std::move(text),{}};
    provider->request(std::move(request),target,[guard=QPointer<QObject>(owner),done=std::move(done)](Ui::TranslateProviderResult result){
        if(!guard)return;
        guard->deleteLater();
        if(result.error!=Ui::TranslateProviderError::None || !result.text || result.text->text.trimmed().isEmpty()) {
            done({},QStringLiteral("Сервис Telegram не вернул перевод"));return;
        }
        done(result.text->text,{});
    });
}
}
