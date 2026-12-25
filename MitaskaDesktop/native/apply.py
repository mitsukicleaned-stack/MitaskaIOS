"""Apply to the pinned, Connect-patched Telegram tree in CI."""
from pathlib import Path
import sys, shutil
root = Path(sys.argv[1]) / 'Telegram'
base = root / 'SourceFiles'
package = Path(__file__).resolve().parents[1]
for folder in ['native','modules','history','extras']:
    shutil.copytree(package/folder, root/'Mitaska'/folder)
def patch(file,*changes):
    path=base/file
    code=path.read_text(encoding='utf8')
    for before,after in changes:
        if code.count(before)!=1: raise RuntimeError((file,before))
        code=code.replace(before,after)
    path.write_text('#include "Mitaska/native/Desktop.h"\n'+code,encoding='utf8')

patch('core/application.cpp',
('Application::~Application() {','Application::~Application() {\n    MitaskaDesktop::switchAccount(0);'),
('_shouldLockAt = 0;\n\t}, _lifetime);','''_shouldLockAt = 0;
        const auto primary = passcodeLocked() ? nullptr : maybePrimarySession();
        MitaskaDesktop::switchAccount(primary ? primary->uniqueId() : 0);
    }, _lifetime);'''),
('if (session && !UpdaterDisabled()) {','''MitaskaDesktop::switchAccount((session && !passcodeLocked()) ? session->uniqueId() : 0);
        if (session && !UpdaterDisabled()) {'''))
patch('settings/sections/settings_main.cpp',
('\t\tBuildSectionButtons(builder);','''BuildSectionButtons(builder);
        AddButtonWithIcon(container, rpl::single(QStringLiteral("Mitaska")),
            st::settingsButton, { &st::menuIconManage })->setClickedCallback([=] {
                MitaskaDesktop::open(controller->session().uniqueId());
            });'''))
patch('history/history_widget.cpp',
('#include "history/history_widget.h"', '''#include "history/history_widget.h"
#include "boxes/translate_box.h"
#include "info/info_memento.h"
#include "info/downloads/info_downloads_widget.h"'''),
('bool HistoryWidget::eventFilter(QObject *obj, QEvent *e) {','''bool HistoryWidget::eventFilter(QObject *obj, QEvent *e) {
    if (e->type()==QEvent::KeyPress && _peer && _field && _field->isVisible()) {
        const auto k=static_cast<QKeyEvent*>(e);
        if (k->key()==Qt::Key_M && k->modifiers()==(Qt::ControlModifier | Qt::AltModifier)) {
            const auto peerId=_peer->id;
            const auto cursor=_field->textCursor();
            const auto revision=cursor.document()->revision();
            const auto top=(_history && _history->scrollTopItem)
                ? _history->scrollTopItem->data().get()
                : (_history ? _history->lastMessage() : nullptr);
            const auto message=(top && top->isRegular() && top->allowsForward() && !top->ttlDestroyAt())
                ? top->id.bare : 0;
            MitaskaDesktop::navigate(session().uniqueId(),quintptr(this),peerId.value,_peer->name(),
                _peer->isUser()?(_peer->isBot()?3:0):(_peer->isBroadcast()?2:1),message,
                [weak=QPointer<HistoryWidget>(this)](quint64 raw,qint64 msg,bool go) {
                    if(!weak || !raw) return false;
                    const auto peer=PeerId(raw);
                    if(msg) {
                        const auto item=weak->session().data().message(FullMsgId(peer,MsgId(msg)));
                        if(!item || !item->isRegular() || !item->allowsForward() || item->ttlDestroyAt()) return false;
                    }
                    if(go) weak->controller()->showPeerHistory(peer,Window::SectionShow::Way::Forward,
                        msg?MsgId(msg):ShowAtUnreadMsgId);
                    return true;
                });
            MitaskaDesktop::tools(session().uniqueId(),
                [weak=QPointer<HistoryWidget>(this),peerId,revision] {
                    if(!weak || !weak->_peer || weak->_peer->id!=peerId || !weak->_field
                        || weak->_field->textCursor().document()->revision()!=revision) return;
                    const auto text=weak->_field->getTextWithTags().text;
                    if(text.trimmed().isEmpty())return;
                    weak->controller()->show(Box(Ui::TranslateBox,weak->_history->peer,
                        MsgId(),TextWithEntities{text,{}},false));
                }, [weak=QPointer<HistoryWidget>(this)] {
                    if(weak) weak->controller()->showSection(Info::Downloads::Make(weak->session().user()));
                });
            MitaskaDesktop::open(session().uniqueId(), _peer->isUser()?peerId.value:0,
                [=, weak=QPointer<HistoryWidget>(this)](QString text) {
                    if (!weak || !weak->_peer || weak->_peer->id!=peerId ||
                        !weak->_field || !weak->_field->isVisible()) return;
                    auto current=weak->_field->textCursor();
                    if(current.document()==cursor.document() && current.document()->revision()==revision
                        && current.position()==cursor.position() && current.anchor()==cursor.anchor())
                        current.insertText(text);
                });
            return true;
        }
    }'''))
anchor='session().data().sendActionManager().registerFor('
patch('api/api_updates.cpp',(anchor,'''if (when && peer->isUser() && peerId==fromId) {
        using MAction = MitaskaDesktop::Action;
        const auto notify = [&](MAction kind) {
            MitaskaDesktop::observe(session().uniqueId(),peerId.value,kind);
        };
        switch(action.type()) {
        case mtpc_sendMessageTypingAction: notify(MAction::Typing); break;
        case mtpc_sendMessageRecordAudioAction: notify(MAction::Voice); break;
        case mtpc_sendMessageRecordRoundAction: notify(MAction::Round); break;
        case mtpc_sendMessageRecordVideoAction: notify(MAction::Video); break;
        case mtpc_sendMessageCancelAction: notify(MAction::Cancel); break;
        default: break;
        }
    }
    '''+anchor))
patch('window/notifications_manager.cpp',
('|| (messageType && item->skipNotification())',
 '|| (messageType && (item->skipNotification() || MitaskaDesktop::inFocus(item->history()->session().uniqueId())))'))
patch('data/data_session.cpp',
('if (const auto item = nonChannelMessage(messageId.v)) {','''if (const auto item = nonChannelMessage(messageId.v)) {
            if (item->history()->peer->isUser()) MitaskaDesktop::deleted(session().uniqueId(),item->history()->peer->id.value,item->id.bare);'''),
('history->rememberDeletedMessage(messageId.v);','''history->rememberDeletedMessage(messageId.v);
            if (history->peer->isUser()) MitaskaDesktop::deleted(session().uniqueId(),history->peer->id.value,messageId.v);'''),
('_newItemAdded.fire_copy(item);','''if(item->isRegular() && item->history()->peer->isUser() && !item->isService()
        && !item->isSponsored() && !item->isScheduled() && !item->media()
        && item->allowsForward() && !item->ttlDestroyAt() && IsServerMsgId(item->id)) {
        MitaskaDesktop::receiveText(session().uniqueId(),item->history()->peer->id.value,
            item->id.bare,item->history()->peer->name(),item->originalText().text,item->date(),item->out());
    }
    if (!item->out() && item->isRegular() && item->history()->peer->isUser()) {
        using MAction = MitaskaDesktop::Action;
        auto kind=MAction::Incoming;
        if (const auto media=item->media()) {
            if (const auto doc=media->document()) {
                if(doc->isVoiceMessage()) kind=MAction::VoiceReceived;
                else if(doc->isVideoMessage()) kind=MAction::RoundReceived;
                else if(doc->isVideoFile()) kind=MAction::VideoReceived;
            }
        }
        MitaskaDesktop::observe(session().uniqueId(),item->history()->peer->id.value,kind);
    }
    _newItemAdded.fire_copy(item);'''))
with (root/'CMakeLists.txt').open('a') as f:
    f.write("""
add_subdirectory(Mitaska/modules mitaska-build)
target_include_directories(Telegram PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Telegram PRIVATE mitaska_native)
foreach(lib mitaska_native mitaska_modules mitaska_history mitaska_extensions)
  target_compile_options(${lib} PRIVATE /utf-8 /EHsc /GR)
  target_compile_definitions(${lib} PRIVATE NOMINMAX)
endforeach()
""")
with (root/'Mitaska/modules/CMakeLists.txt').open('a') as f:
    f.write("""
# Rely on Desktop's patched static Qt libraries for the final link.
foreach(lib mitaska_native mitaska_history mitaska_extensions)
  target_link_libraries(${lib} PRIVATE Qt6::Widgets)
  target_compile_features(${lib} PRIVATE cxx_std_20)
  set_property(TARGET ${lib} PROPERTY INTERFACE_LINK_LIBRARIES "")
endforeach()
set_property(TARGET mitaska_modules PROPERTY INTERFACE_LINK_LIBRARIES "")
""")
with (root/'CMakeLists.txt').open('a') as f:
    f.write("target_link_libraries(Telegram PRIVATE mitaska_history mitaska_extensions mitaska_modules crypt32)\n")
