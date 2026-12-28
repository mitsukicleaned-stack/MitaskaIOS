"""Apply to the pinned, Connect-patched Telegram tree in CI."""
from pathlib import Path
import sys, shutil, os, re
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
    # Public Telegram headers are also included by isolated object libraries
    # (td_iv etc.) which do not inherit Telegram's private include directories.
    # Only implementation units need the bridge; keep public headers standalone.
    if path.suffix=='.cpp':
        code='#include "Mitaska/native/Desktop.h"\n'+code
        code=re.sub(r'#include "(Mitaska/[^"]+)"',
            lambda m:'#include "'+Path(os.path.relpath(root/m[1],path.parent)).as_posix()+'"',code)
    elif file in ('history/view/history_view_top_bar_widget.h',
                   'history/view/controls/history_view_compose_controls.h'):
        code=code.replace('#pragma once','#pragma once\n#include <functional>\n#include <utility>',1)
    path.write_text(code,encoding='utf8')

patch('core/application.cpp',
('#include "core/application.h"','#include "core/application.h"\n#include "Mitaska/native/ProxyDiscovery.h"'),
('std::unique_ptr<ProxyRotationManager> proxyRotation;','std::unique_ptr<ProxyRotationManager> proxyRotation;\n    std::unique_ptr<MitaskaDesktop::ProxyDiscovery> mitaskaDiscovery;'),
('void Application::startSettingsAndBackground() {','void Application::startSettingsAndBackground() {\n    if (!_private->mitaskaDiscovery) _private->mitaskaDiscovery=std::make_unique<MitaskaDesktop::ProxyDiscovery>(!Local::oldSettingsVersion());'),
('Application::~Application() {','Application::~Application() {\n    _private->mitaskaDiscovery.reset();\n    MitaskaDesktop::shutdown();'),
('passcodeLockChanges(\n\t) | rpl::on_next([=] {\n\t\t_shouldLockAt = 0;', '''const auto syncMitaska = [=] {
        QList<quint64> active;
        if (!passcodeLocked()) {
            for (const auto &[index,account] : _domain->accounts()) {
                if (const auto session=account->maybeSession()) active.push_back(session->uniqueId());
            }
        }
        MitaskaDesktop::syncAccounts(active);
    };
    passcodeLockChanges(
    ) | rpl::on_next([=] {
        _shouldLockAt = 0;
        syncMitaska();'''),
('if (session && !UpdaterDisabled()) {','''syncMitaska();
        if (session && !UpdaterDisabled()) {'''))
patch('core/proxy_rotation_manager.h',
('crl::time availableAt = 0;', 'crl::time availableAt = 0;\n        int mitaskaPing = -1;'))
patch('core/proxy_rotation_manager.cpp',
('#include "core/proxy_rotation_manager.h"','#include "core/proxy_rotation_manager.h"\n#include "Mitaska/native/ProxyFeed.h"'),
('if (entry.checking) {\n\t\t\tcontinue;\n\t\t}\n\t\tentry.checking = true;', '''if (entry.checking || (entry.availableAt>=_switchStartedAt && entry.mitaskaPing>=0
            && crl::now()-entry.availableAt<kProxyRotationCheckLifetime)) {
            continue;
        }
        entry.checking = true;'''),
('entry->availableAt = crl::now();','entry->availableAt = crl::now();\n    entry->mitaskaPing=ping;'),
('entry.checking = false;\n\t\tentry.startedAt = 0;\n\t}\n}\n\nvoid ProxyRotationManager::startNextCheck()', 'entry.checking = false;\n        entry.startedAt = 0;\n        entry.availableAt = 0;\n        entry.mitaskaPing = -1;\n    }\n}\n\nvoid ProxyRotationManager::startNextCheck()'),
('entry->checking = false;\n\tentry->startedAt = 0;\n}\n\nbool ProxyRotationManager::switchToAvailable()', '''entry->checking = false;
    entry->startedAt = 0;
    entry->availableAt = 0;
    entry->mitaskaPing = -1;
}

bool ProxyRotationManager::switchToAvailable()'''),
('''	const auto &settings = App().settings().proxy();
	for (const auto index : _probeOrder) {
		if (index < 0 || index >= int(settings.list().size())) {
			continue;
		}
		const auto &proxy = settings.list()[index];
		const auto entry = find(proxy);
		if (!entry || entry->checking || !entry->availableAt) {
			continue;
		}
		if (entry->availableAt < _switchStartedAt) {
			continue;
		}
		_waitingToSwitch = false;
		App().setCurrentProxy(proxy, MTP::ProxyData::Settings::Enabled);
		App().saveSettingsDelayed();
		return true;
	}
	return false;''','''    const auto &settings=App().settings().proxy();
    int bestIndex=-1,bestPing=-1;
    for(const auto index:_probeOrder) {
        if(index<0 || index>=int(settings.list().size()))continue;
        const auto entry=find(settings.list()[index]);
        if(!entry || entry->checking || !entry->availableAt || entry->availableAt<_switchStartedAt
            || crl::now()-entry->availableAt>=kProxyRotationCheckLifetime)continue;
        if(MitaskaDesktop::betterProxyPing(entry->mitaskaPing,bestPing)) {
            bestIndex=index;bestPing=entry->mitaskaPing;
        }
    }
    if(bestIndex<0)return false;
    const auto proxy=settings.list()[bestIndex];
    _waitingToSwitch=false;
    App().setCurrentProxy(proxy,MTP::ProxyData::Settings::Enabled);
    App().saveSettingsDelayed();
    return true;'''))
patch('main/main_account.cpp',
('_sessionValue = _session.get();','''_sessionValue = _session.get();
    if (!Core::App().passcodeLocked() && !Core::Quitting())
        MitaskaDesktop::activateAccount(_session->uniqueId());'''),
('_destroyingSession = true;\n\t_sessionValue = nullptr;','''_destroyingSession = true;
    MitaskaDesktop::forgetAccount(_session->uniqueId());
    _sessionValue = nullptr;'''))
patch('settings/sections/settings_main.cpp',
('#include "settings/sections/settings_main.h"','#include "settings/sections/settings_main.h"\n#include "Mitaska/native/DownloadBridge.h"\n#include "Mitaska/native/ProxyDiscovery.h"'),
('\t\tBuildSectionButtons(builder);','''BuildSectionButtons(builder);
        AddButtonWithIcon(container, rpl::single(QStringLiteral("Mitaska")),
            st::settingsButton, { &st::menuIconManage })->setClickedCallback([=] {
                MitaskaDesktop::ensureDownloadHost(controller->session());
                MitaskaDesktop::attachConnectHost(controller->session().uniqueId());
                MitaskaDesktop::setAppearanceHost(controller->session().uniqueId(),[weak=base::make_weak(controller)] {
                    if(const auto current=weak.get())current->showSettings(Settings::ChatId());
                });
                MitaskaDesktop::open(controller->session().uniqueId());
            });'''))
patch('history/history_widget.h',
('bool eventFilter(QObject *obj, QEvent *e) override;', '''bool mitaskaOpenPanel();
    bool eventFilter(QObject *obj, QEvent *e) override;'''))
patch('history/view/history_view_top_bar_widget.h',
('void showPeerMenu();', '''void showPeerMenu();
    void setMitaskaOpen(std::function<void()> callback) { _mitaskaOpen = std::move(callback); }'''),
('base::unique_qptr<Ui::PopupMenu> _menu;', '''base::unique_qptr<Ui::PopupMenu> _menu;
    std::function<void()> _mitaskaOpen;'''))
patch('history/view/history_view_top_bar_widget.cpp',
('Window::FillDialogsEntryMenu(_controller, _activeChat, addAction);','''Window::FillDialogsEntryMenu(_controller, _activeChat, addAction);
    if (_mitaskaOpen) _menu->addAction(QStringLiteral("Mitaska"), [weak=QPointer<TopBarWidget>(this)] {
        if (weak && weak->_mitaskaOpen) weak->_mitaskaOpen();
    });'''))
patch('history/history_widget.cpp',
('#include "history/history_widget.h"', '''#include "history/history_widget.h"
#include <QShortcut>
#include "Mitaska/native/PanelShortcut.h"
#include "Mitaska/native/FolderBridge.h"
#include "Mitaska/native/DraftGuard.h"
#include "Mitaska/native/TranslationBridge.h"
#include "Mitaska/native/DownloadBridge.h"
#include "Mitaska/native/ProxyDiscovery.h"
#include "settings/sections/settings_chat.h"
#include "boxes/translate_box.h"
#include "info/info_memento.h"
#include "info/downloads/info_downloads_widget.h"'''),
('_field->rawTextEdit()->installEventFilter(this);','''_field->rawTextEdit()->installEventFilter(this);
    // Qt shortcut matching and an explicit chat menu entry both use the same
    // context-aware entry. The menu is independent of keyboard layout/AltGr.
    const auto mitaskaShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+M")), this);
    mitaskaShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    mitaskaShortcut->setAutoRepeat(false);
    QObject::connect(mitaskaShortcut, &QShortcut::activated, this, [=] { mitaskaOpenPanel(); });
    _topBar->setMitaskaOpen([=] { mitaskaOpenPanel(); });'''),
('bool HistoryWidget::eventFilter(QObject *obj, QEvent *e) {','''bool HistoryWidget::mitaskaOpenPanel() {
    if (!_peer || !_history || !isVisible()) return false;
    const auto canInsert = _field && _field->isVisible() && _canSendTexts
        && !_editMsgId && !_draftHeldWithoutField && !shouldShowRichDraftPreview();
    // A settings-only dialog must not swallow a new chat-context request.
    MitaskaDesktop::closePanel(session().uniqueId());
    const auto peerId=_peer->id;
    const auto guard=MitaskaDesktop::DraftGuard(canInsert ? _field->textCursor() : QTextCursor());
    const auto top=(_history && _history->scrollTopItem)
        ? _history->scrollTopItem->data().get()
        : (_history ? _history->lastMessage() : nullptr);
    const auto message=(top && top->isRegular() && top->allowsForward() && !top->ttlDestroyAt())
        ? top->id.bare : 0;
    MitaskaDesktop::navigate(session().uniqueId(),quintptr(controller().get()),peerId.value,_peer->name(),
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
        [weak=QPointer<HistoryWidget>(this),peerId,guard] {
            if(!weak || !weak->isVisible() || !weak->_peer || weak->_peer->id!=peerId || !weak->_field
                || !weak->_field->isVisible() || !guard.matches(weak->_field->textCursor())) return;
            const auto text=weak->_field->getTextWithTags().text;
            if(text.trimmed().isEmpty())return;
            weak->controller()->show(Box(Ui::TranslateBox,weak->_history->peer,
                MsgId(),TextWithEntities{text,{}},false));
        }, [weak=QPointer<HistoryWidget>(this)] {
            if(weak) weak->controller()->showSection(Info::Downloads::Make(weak->session().user()));
        }, [weak=QPointer<HistoryWidget>(this),peerId](bool enabled) {
            if(!weak || !weak->isVisible() || !weak->_history || !weak->_peer || weak->_peer->id!=peerId) return false;
            return MitaskaDesktop::refreshAutoTranslation(weak->_history,enabled);
        }, [weak=QPointer<HistoryWidget>(this),peerId,guard](QObject *lifetime,MitaskaDesktop::DraftResult done) {
            if(!weak || !weak->isVisible() || !weak->_peer || weak->_peer->id!=peerId || !weak->_field
                || !weak->_field->isVisible() || !weak->_canSendTexts || weak->_editMsgId
                || weak->_draftHeldWithoutField || weak->shouldShowRichDraftPreview()
                || !guard.matches(weak->_field->textCursor())) {done({},QStringLiteral("Черновик изменился"));return;}
            MitaskaDesktop::requestDraftTranslation(weak->session(),weak->_field->getTextWithTags().text,lifetime,std::move(done));
        }, [weak=QPointer<HistoryWidget>(this),peerId,guard](QString text) {
            if(!weak || !weak->isVisible() || !weak->_peer || weak->_peer->id!=peerId || !weak->_field
                || !weak->_field->isVisible() || !weak->_canSendTexts || weak->_editMsgId
                || weak->_draftHeldWithoutField || weak->shouldShowRichDraftPreview()
                || !guard.matches(weak->_field->textCursor()) || text.trimmed().isEmpty())return false;
            weak->_field->setTextWithTags({std::move(text),{}});return true;
        }, [weak=QPointer<HistoryWidget>(this)] {
            if(weak && weak->isVisible())MitaskaDesktop::chooseTranslationTarget(*weak->controller());
        });
    std::function<void(QString)> insert;
    if (canInsert) insert=[=, weak=QPointer<HistoryWidget>(this)](QString text) {
            if (!weak || !weak->_peer || weak->_peer->id!=peerId ||
                !weak->_field || !weak->_field->isVisible() || !weak->_canSendTexts
                || weak->_editMsgId || weak->shouldShowRichDraftPreview()) return;
            if(weak->isVisible() && !weak->_draftHeldWithoutField
                && guard.matches(weak->_field->textCursor())) weak->insertTextAtCursor(text);
        };
    MitaskaDesktop::ensureDownloadHost(session());
    MitaskaDesktop::attachConnectHost(session().uniqueId());
    MitaskaDesktop::setAppearanceHost(session().uniqueId(),[weak=base::make_weak(controller())] {
        if(const auto current=weak.get())current->showSettings(Settings::ChatId());
    });
    MitaskaDesktop::refreshSmartFolders(session(),peerId.value,canInsert
        ? std::optional<bool>(!_field->getTextWithTags().text.trimmed().isEmpty()) : std::nullopt);
    MitaskaDesktop::open(session().uniqueId(), _peer->isUser()?peerId.value:0,
        std::move(insert),true);
    return true;
}

bool HistoryWidget::eventFilter(QObject *obj, QEvent *e) {
    if (_peer && _field && obj == _field->rawTextEdit() &&
        (e->type()==QEvent::KeyPress || e->type()==QEvent::ShortcutOverride)) {
        const auto k=static_cast<QKeyEvent*>(e);
        if (MitaskaDesktop::isPanelShortcut(k)) {
            if (e->type()==QEvent::ShortcutOverride) {
                e->accept();
                return true;
            }
            if (!k->isAutoRepeat()) mitaskaOpenPanel();
            return true;
        }
    }'''))
# Modern ChatWidget (including Saved Messages) is not HistoryWidget.
# A saved-at-bottom ListMemento intentionally lacks a scroll anchor. Use
# the list's actual visible items so bookmarks never target a hidden/service
# message or a different chat.
patch('history/view/history_view_list_widget.h',
('\tvoid saveState(not_null<ListMemento*> memento);', '''\tvoid saveState(not_null<ListMemento*> memento);
    [[nodiscard]] FullMsgId mitaskaFirstVisibleBookmark(PeerId peer);'''))
patch('history/view/history_view_list_widget.cpp',
('\tif (_thanosController) {\n\t\t_thanosController->captureOnRemoval(item);\n\t}','\tif (_thanosController && !(item->isFakeHistoryItem() && item->isLocal())) {\n\t\t_thanosController->captureOnRemoval(item);\n\t}'),
('\tconst auto notSponsored = ranges::find_if(list, [](\n\t\t\tnot_null<Element*> view) {\n\t\treturn !view->data()->isSponsored();','\tconst auto notSponsored = ranges::find_if(list, [](\n\t\t\tnot_null<Element*> view) {\n        const auto item=view->data();\n\t\treturn !item->isSponsored() && !(item->isFakeHistoryItem() && item->isLocal());'),
('\tconst auto after = ranges::find_if(\n\t\t_items,\n\t\t[&](not_null<Element*> view) {\n\t\t\tconst auto itemPosition = view->data()->position();\n\t\t\treturn _inverted','    const auto exact = ranges::find_if(_items,[&](not_null<Element*> view) {\n        return view->data()->position()==position;\n    });\n    if(exact!=end(_items))return int(exact-begin(_items));\n\tconst auto after = ranges::find_if(\n\t\t_items,\n\t\t[&](not_null<Element*> view) {\n            if(view->data()->isFakeHistoryItem() && view->data()->isLocal())return false;\n\t\t\tconst auto itemPosition = view->data()->position();\n\t\t\treturn _inverted'),
('void ListWidget::saveState(not_null<ListMemento*> memento) {', '''FullMsgId ListWidget::mitaskaFirstVisibleBookmark(PeerId peer) {
    FullMsgId found;
    enumerateItems<EnumItemsDirection::TopToBottom>([&](not_null<Element*> view, int, int) {
        const auto item = view->data();
        const auto id = item->fullId();
        if (!view->isHidden() && id.peer == peer && IsServerMsgId(id.msg)
            && item->isRegular() && item->allowsForward() && !item->ttlDestroyAt()) {
            found = id;
            return false;
        }
        return true;
    });
    return found;
}
void ListWidget::saveState(not_null<ListMemento*> memento) {'''))
patch('history/view/controls/history_view_compose_controls.h',
('	[[nodiscard]] Ui::InputField *fieldForMention() const;', '''	[[nodiscard]] Ui::InputField *fieldForMention() const;
    [[nodiscard]] Ui::InputField *mitaskaWritableField() const;
    void mitaskaSetOpen(std::function<void()> callback);'''))
patch('history/view/controls/history_view_compose_controls.cpp',
('#include "history/view/controls/history_view_compose_controls.h"', '''#include "history/view/controls/history_view_compose_controls.h"
#include "Mitaska/native/PanelShortcut.h"'''),
('Ui::InputField *ComposeControls::fieldForMention() const {', '''Ui::InputField *ComposeControls::mitaskaWritableField() const {
    if (!canSendTexts() || isEditingMessage() || _draftHeldWithoutField
        || _draftHeldByRecording || shouldShowRichDraftPreview()) return nullptr;
    return fieldForMention();
}
void ComposeControls::mitaskaSetOpen(std::function<void()> callback) {
    // Installed on the real edit widget, even if the composer is hidden initially.
    base::install_event_filter(_wrap.get(), _field->rawTextEdit(),
        [callback=std::move(callback)](not_null<QEvent*> e) {
            using Result = base::EventFilterResult;
            if (e->type()!=QEvent::ShortcutOverride && e->type()!=QEvent::KeyPress)
                return Result::Continue;
            const auto k=static_cast<QKeyEvent*>(e.get());
            if (!MitaskaDesktop::isPanelShortcut(k)) return Result::Continue;
            e->accept();
            if (e->type()==QEvent::KeyPress && !k->isAutoRepeat()) callback();
            return Result::Cancel;
        });
}
Ui::InputField *ComposeControls::fieldForMention() const {'''))
patch('history/view/history_view_chat_section.h',
('#pragma once','#pragma once\n#include <QHash>\n#include <memory>'),
('class RepliesList;','class RepliesList;\nclass DocumentMedia;'),
('	void resizeEvent(QResizeEvent *e) override;', '''	bool mitaskaOpenPanel();
    Data::MessagesSlice mitaskaMixDeleted(Data::MessagesSlice slice);
    void mitaskaClearDeleted();
    QHash<qint64,FullMsgId> _mitaskaDeletedViews;
    QHash<qint64,std::shared_ptr<Data::DocumentMedia>> _mitaskaDeletedMedia;
    quint64 _mitaskaDeletedRevision=0;
    void resizeEvent(QResizeEvent *e) override;'''))
patch('history/view/history_view_chat_section.cpp',
('#include "history/view/history_view_chat_section.h"', '''#include "history/view/history_view_chat_section.h"
#include <QShortcut>
#include <QTextCursor>
#include <QPointer>
#include <QTimer>
#include <limits>
#include "base/random.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "Mitaska/native/InlineDeleted.h"
#include "Mitaska/native/FolderBridge.h"
#include "Mitaska/native/DraftGuard.h"
#include "Mitaska/native/TranslationBridge.h"
#include "Mitaska/native/DownloadBridge.h"
#include "Mitaska/native/ProxyDiscovery.h"
#include "settings/sections/settings_chat.h"
#include "boxes/translate_box.h"
#include "info/info_memento.h"
#include "info/downloads/info_downloads_widget.h"'''),
('	_topBar->show();\n\n\t_topBar->deleteSelectionRequest(', '''	_topBar->show();
    _topBar->setMitaskaOpen([=] { mitaskaOpenPanel(); });
    const auto mitaskaShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+M")), this);
    mitaskaShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    mitaskaShortcut->setAutoRepeat(false);
    QObject::connect(mitaskaShortcut, &QShortcut::activated, this, [=] { mitaskaOpenPanel(); });
    _composeControls->mitaskaSetOpen([=] { mitaskaOpenPanel(); });

	_topBar->deleteSelectionRequest('''),
('_bottom->setChannelBarVisit(_inner.data());', '''_bottom->setChannelBarVisit(_inner.data());
    if (_peer->isUser() && !_replies && !_sublist) {
        _mitaskaDeletedRevision=MitaskaDesktop::inlineDeletedRevision(session().uniqueId(),_peer->id.value);
        const auto timer=new QTimer(this);
        QObject::connect(timer,&QTimer::timeout,this,[=] {
            const auto revision=MitaskaDesktop::inlineDeletedRevision(session().uniqueId(),_peer->id.value);
            if(revision==_mitaskaDeletedRevision)return;
            _mitaskaDeletedRevision=revision;
            if(!revision || Core::App().passcodeLocked())mitaskaClearDeleted();
            if(_inner)_inner->refreshViewer();
        });
        timer->start(1000);
    }'''),
('''\t\tsaveHistoryScrollState(state);
\t}
\tif (const auto reserved = base::take(_creatingBotTopic).get()) {''','''\t\tsaveHistoryScrollState(state);
        mitaskaClearDeleted();
\t}
\tif (const auto reserved = base::take(_creatingBotTopic).get()) {'''),
('''\t) | rpl::before_next([=](const Data::MessagesSlice &slice) {
\t\tmarkLoaded();
\t\tmaybeUpdateLastKeyboardFromSlice(slice);
\t});
}

bool ChatWidget::listAllowsMultiSelect()''', '''\t) | rpl::before_next([=](const Data::MessagesSlice &slice) {
\t\tmarkLoaded();
\t\tmaybeUpdateLastKeyboardFromSlice(slice);
\t}) | rpl::map([=](Data::MessagesSlice slice) {
        return mitaskaMixDeleted(std::move(slice));
    });
}

void ChatWidget::mitaskaClearDeleted() {
    // Local, non-history entries never have real server message IDs.
    const auto previous=std::exchange(_mitaskaDeletedViews,{});
    const auto previousMedia=std::exchange(_mitaskaDeletedMedia,{});
    if(!previousMedia.isEmpty() && !Core::Quitting()) {
        const auto player=::Media::Player::instance();
        const auto current=player->current(AudioMsgId::Type::Voice).contextId();
        for(const auto &id:previous) {
            if(id==current) {player->stop(AudioMsgId::Type::Voice);break;}
        }
    }
    for (const auto &id:previous) {
        if(const auto item=session().data().message(id))item->destroy();
    }
}

Data::MessagesSlice ChatWidget::mitaskaMixDeleted(Data::MessagesSlice slice) {
    using namespace MitaskaDesktop;
    if (!_peer->isUser() || _replies || _sublist || Core::App().passcodeLocked()
            || !_peer->allowsForwarding()) {
        mitaskaClearDeleted();
        return slice;
    }
    const auto copies=inlineDeletedCopies(session().uniqueId(),_peer->id.value);
    _mitaskaDeletedRevision=inlineDeletedRevision(session().uniqueId(),_peer->id.value);
    if(copies.isEmpty()) {mitaskaClearDeleted(); return slice;}
    std::vector<InlineLivePosition> live;
    live.reserve(slice.ids.size());
    for(const auto &id:slice.ids) {
        const auto item=session().data().message(id);
        if(!item) {mitaskaClearDeleted(); return slice;}
        live.push_back({IsServerMsgId(id.msg)?id.msg.bare:0,item->date()});
    }
    std::vector<InlineDeletedPosition> positions;
    positions.reserve(copies.size());
    for(const auto &copy:copies)positions.push_back({copy.originalId,copy.sent});
    const auto placements=placeDeletedCopies(live,positions,slice.skippedBefore==0,slice.skippedAfter==0);
    std::vector<FullMsgId> mixed;
    mixed.reserve(slice.ids.size()+placements.size());
    QHash<qint64,FullMsgId> next;
    QHash<qint64,std::shared_ptr<Data::DocumentMedia>> nextMedia;
    std::size_t row=0;
    for(std::size_t i=0;i<=slice.ids.size();++i) {
        while(row<placements.size() && placements[row].before==i) {
            const auto &copy=copies.at(qsizetype(placements[row++].copy));
            if(copy.sent>std::numeric_limits<TimeId>::max()
                    || !IsServerMsgId(MsgId(copy.originalId)))continue;
            auto localId=_mitaskaDeletedViews.take(copy.originalId);
            auto view=_mitaskaDeletedMedia.take(copy.originalId);
            if(!localId || !session().data().message(localId)) {
                auto flags=MessageFlag::FakeHistoryItem | MessageFlag::Local
                    | MessageFlag::NoForwards | MessageFlag::HasFromId;
                if(copy.outgoing)flags|=MessageFlag::Outgoing;
                auto fields=HistoryItemCommonFields{
                    .id=_history->nextNonHistoryEntryId(),
                    .flags=flags,
                    .from=copy.outgoing?session().userPeerId():_peer->id,
                    .date=TimeId(copy.sent),
                };
                const auto &attachment=copy.attachment;
                if(attachment.playable()) {
                    // New local-only document, no remote location, access hash
                    // or original file reference; playback uses local bytes.
                    QVector<MTPDocumentAttribute> attributes;
                    const auto voice=attachment.kind==Mitaska::ArchivedAttachment::Kind::Voice;
                    if(voice) {
                        attributes.push_back(MTP_documentAttributeAudio(
                            MTP_flags(MTPDdocumentAttributeAudio::Flags(MTPDdocumentAttributeAudio::Flag::f_voice)),
                            MTP_int(int(attachment.durationMs/1000)),MTPstring(),
                            MTPstring(),MTPbytes()));
                    } else {
                        attributes.push_back(MTP_documentAttributeVideo(
                            MTP_flags(MTPDdocumentAttributeVideo::Flags(MTPDdocumentAttributeVideo::Flag::f_round_message)),
                            MTP_double(attachment.durationMs/1000.),
                            MTP_int(attachment.width),MTP_int(attachment.height),
                            MTPint(),MTPdouble(),MTPstring()));
                    }
                    const auto doc=session().data().document(
                        base::RandomValue<DocumentId>(),0,QByteArray(),TimeId(copy.sent),
                        attributes,voice?QStringLiteral("audio/ogg"):QStringLiteral("video/mp4"),
                        InlineImageLocation(),ImageWithLocation(),ImageWithLocation(),
                        false,0,attachment.bytes.size());
                    doc->setMitaskaLocalAttachment();
                    view=doc->createMediaView();
                    view->setBytes(attachment.bytes);
                    localId=_history->makeMessage(std::move(fields),doc,
                        TextWithEntities{copy.text,{}})->fullId();
                } else {
                    view.reset();
                    localId=_history->makeMessage(std::move(fields),
                        TextWithEntities{copy.text,{}},MTP_messageMediaEmpty())->fullId();
                }
            }
            if(view)nextMedia.insert(copy.originalId,std::move(view));
            next.insert(copy.originalId,localId);
            mixed.push_back(localId);
        }
        if(i<slice.ids.size())mixed.push_back(slice.ids[i]);
    }
    // Entries outside the current bounded slice, disabled chat or pruned archive
    // are not retained in the native view cache.
    mitaskaClearDeleted();
    _mitaskaDeletedViews=std::move(next);
    _mitaskaDeletedMedia=std::move(nextMedia);
    slice.ids=std::move(mixed);
    return slice;
}

bool ChatWidget::listAllowsMultiSelect()'''),
('void ChatWidget::listMarkReadTill(not_null<HistoryItem*> item) {','''void ChatWidget::listMarkReadTill(not_null<HistoryItem*> item) {
    if(item->isFakeHistoryItem() && item->isLocal())return;'''),
('''bool ChatWidget::listElementShownUnread(not_null<const Element*> view) {
\tconst auto item = view->data();''', '''bool ChatWidget::listElementShownUnread(not_null<const Element*> view) {
\tconst auto item = view->data();
    if(item->isFakeHistoryItem() && item->isLocal())return false;'''),
('\tconst auto scrollTopState = state.scrollTopState();','\tauto scrollTopState = state.scrollTopState();\n    if(scrollTopState.item) {\n        const auto item=session().data().message(scrollTopState.item.fullId);\n        if(item && item->isFakeHistoryItem() && item->isLocal()) {\n            const auto stable=_inner->mitaskaFirstVisibleBookmark(_peer->id);\n            if(const auto real=stable?session().data().message(stable):nullptr) {\n                scrollTopState.item=real->position();scrollTopState.shift=0;\n            } else scrollTopState.item={};\n        }\n    }'),
('bool ChatWidget::insertTextAtCursor(const QString &text) {', '''bool ChatWidget::mitaskaOpenPanel() {
    if (!isVisible()) return false;
    const auto view = _id;
    const auto peerId = _peer->id;
    const auto field = _composeControls->mitaskaWritableField();
    const auto guard = MitaskaDesktop::DraftGuard(field ? field->textCursor() : QTextCursor());
    const auto topId = _inner ? _inner->mitaskaFirstVisibleBookmark(peerId) : FullMsgId();
    const auto message = topId.peer == peerId ? topId.msg.bare : 0;
    MitaskaDesktop::closePanel(session().uniqueId());
    MitaskaDesktop::navigate(session().uniqueId(),quintptr(controller().get()),peerId.value,_peer->name(),
        _peer->isUser()?(_peer->isBot()?3:0):(_peer->isBroadcast()?2:1),message,
        [weak=QPointer<ChatWidget>(this)](quint64 raw, qint64 msg, bool go) {
            if (!weak || !raw) return false;
            const auto peer=PeerId(raw);
            if (msg) {
                const auto item=weak->session().data().message(FullMsgId(peer,MsgId(msg)));
                if (!item || !item->isRegular() || !item->allowsForward() || item->ttlDestroyAt()) return false;
            }
            if (go) weak->controller()->showPeerHistory(peer,Window::SectionShow::Way::Forward,
                msg?MsgId(msg):ShowAtUnreadMsgId);
            return true;
        });
    const auto currentField = [weak=QPointer<ChatWidget>(this), view, guard]()
        -> Ui::InputField* {
            if (!weak || !weak->isVisible() || weak->_id != view) return nullptr;
            const auto current = weak->_composeControls->mitaskaWritableField();
            if (!current) return nullptr;
            return guard.matches(current->textCursor()) ? current : nullptr;
        };
    MitaskaDesktop::tools(session().uniqueId(),
        [weak=QPointer<ChatWidget>(this),currentField] {
            const auto current=currentField();
            if (!weak || !current) return;
            const auto text=current->getTextWithTags().text;
            if (!text.trimmed().isEmpty())
                weak->controller()->show(Box(Ui::TranslateBox,weak->_peer,
                    MsgId(),TextWithEntities{text,{}},false));
        }, [weak=QPointer<ChatWidget>(this)] {
            if (weak) weak->controller()->showSection(Info::Downloads::Make(weak->session().user()));
        }, [weak=QPointer<ChatWidget>(this),view,peerId](bool enabled) {
            if(!weak || !weak->isVisible() || weak->_id!=view || weak->_peer->id!=peerId) return false;
            return MitaskaDesktop::refreshAutoTranslation(weak->session().data().history(weak->_peer),enabled);
        }, [weak=QPointer<ChatWidget>(this),currentField](QObject *lifetime,MitaskaDesktop::DraftResult done) {
            const auto field=currentField();
            if(!weak || !field) {done({},QStringLiteral("Черновик изменился"));return;}
            MitaskaDesktop::requestDraftTranslation(weak->session(),field->getTextWithTags().text,lifetime,std::move(done));
        }, [currentField](QString text) {
            const auto field=currentField();
            if(!field || text.trimmed().isEmpty())return false;
            field->setTextWithTags({std::move(text),{}});return true;
        }, [weak=QPointer<ChatWidget>(this)] {
            if(weak && weak->isVisible())MitaskaDesktop::chooseTranslationTarget(*weak->controller());
        });
    std::function<void(QString)> insert;
    if (field) insert=[weak=QPointer<ChatWidget>(this),currentField](QString text) {
        if (weak && currentField()) weak->insertTextAtCursor(text);
    };
    MitaskaDesktop::ensureDownloadHost(session());
    MitaskaDesktop::attachConnectHost(session().uniqueId());
    MitaskaDesktop::setAppearanceHost(session().uniqueId(),[weak=base::make_weak(controller())] {
        if(const auto current=weak.get())current->showSettings(Settings::ChatId());
    });
    MitaskaDesktop::refreshSmartFolders(session(),peerId.value,field
        ? std::optional<bool>(!field->getTextWithTags().text.trimmed().isEmpty()) : std::nullopt);
    MitaskaDesktop::open(session().uniqueId(),_peer->isUser()?peerId.value:0,
        std::move(insert),true);
    return true;
}

bool ChatWidget::insertTextAtCursor(const QString &text) {'''))
patch('lang/translate_provider.h',
('[[nodiscard]] std::unique_ptr<TranslateProvider> CreateTranslateProvider(', '''[[nodiscard]] bool MitaskaUsesMtprotoTranslation();
[[nodiscard]] std::unique_ptr<TranslateProvider> CreateTranslateProvider('''))
patch('lang/translate_provider.cpp',
('std::unique_ptr<TranslateProvider> CreateTranslateProvider(', '''bool MitaskaUsesMtprotoTranslation() {
    const auto urlTemplate=OptionTranslateUrlTemplate.value();
    if (!urlTemplate.isEmpty() && urlTemplate.contains(u"%q"_q))return false;
    return !(Core::App().settings().usePlatformTranslation() && Platform::IsTranslateProviderAvailable());
}
std::unique_ptr<TranslateProvider> CreateTranslateProvider('''))
patch('history/history.h',
('void translateTo(LanguageId id);','''void translateTo(LanguageId id);
    void mitaskaAutoTranslateTo(LanguageId id);'''),
('std::unique_ptr<HistoryTranslation> _translation;','''std::unique_ptr<HistoryTranslation> _translation;
    bool _mitaskaOwnsTranslation=false;'''))
patch('history/history.cpp',
('void History::translateTo(LanguageId id) {','''void History::mitaskaAutoTranslateTo(LanguageId id) {
    if (!id) {
        if (_mitaskaOwnsTranslation) {
            _mitaskaOwnsTranslation=false;
            translateTo({});
        }
        return;
    }
    if (translatedTo()==id) return;
    if (!_translation) _translation=std::make_unique<HistoryTranslation>(this,LanguageId());
    _mitaskaOwnsTranslation=true;
    translateTo(id);
}
void History::translateTo(LanguageId id) {'''))
patch('history/view/history_view_translate_tracker.cpp',
('#include "history/view/history_view_translate_tracker.h"','''#include "history/view/history_view_translate_tracker.h"
#include "Mitaska/native/TranslationBridge.h"'''),
('void TranslateTracker::startBunch() {','''void TranslateTracker::startBunch() {
    // Explicit, per-account opt-in: ask the existing provider to translate visible
    // messages, including short/mixed-language chats, without waiting for detection.
    // The bridge keeps all native session/peer eligibility checks.
    MitaskaDesktop::refreshAutoTranslation(_history,MitaskaDesktop::autoTranslationEnabled(
        _history->session().uniqueId(),_history->peer->id.value) && _provider->supportsMessageId());'''))
patch('history/view/media/history_view_save_document_action.cpp',
('#include "history/view/media/history_view_save_document_action.h"','''#include "history/view/media/history_view_save_document_action.h"
#include "Mitaska/native/DownloadBridge.h"'''),
('const auto contextId = item->fullId();','''const auto contextId = item->fullId();
    if(MitaskaDesktop::downloadableDocument(item.get())) {
        addAction(QStringLiteral("Загрузить через Mitaska"),[weak=base::make_weak(controller),contextId] {
            if(const auto current=weak.get())MitaskaDesktop::queueDocumentDownload(current->session(),contextId);
        },&st::menuIconDownload);
    }'''))
patch('boxes/connection_box.cpp',
('#include "boxes/connection_box.h"','#include "boxes/connection_box.h"\n#include "Mitaska/native/ProxyDiscovery.h"'),
(', _saveTimer([] { Local::writeSettings(); }) {\n\t_list = ranges::views::all(', ', _saveTimer([] { Local::writeSettings(); }) {\n    MitaskaDesktop::setProxyEditorActive(true);\n    _list = ranges::views::all('),
('ProxiesBoxController::~ProxiesBoxController() {','ProxiesBoxController::~ProxiesBoxController() {\n    MitaskaDesktop::setProxyEditorActive(false);'))
patch('window/window_session_controller.cpp',
('const auto wasHistory = was.key.history();\n\tconst auto nowHistory = row.key.history();','''const auto wasHistory = was.key.history();
    const auto nowHistory = row.key.history();
    const auto record=[&](History *history,FullMsgId hint) {
        if(!history)return;
        const auto peer=history->peer;
        const auto item=(hint.peer==peer->id && IsServerMsgId(hint.msg))
            ? session().data().message(hint)
            : (history->scrollTopItem?history->scrollTopItem->data().get():history->lastMessage());
        const auto message=(item && item->history()==history && item->isRegular()
            && IsServerMsgId(item->id) && item->allowsForward() && !item->ttlDestroyAt())?item->id.bare:0;
        MitaskaDesktop::recordVisit(session().uniqueId(),quintptr(this),peer->id.value,message);
    };
    if(wasHistory && wasHistory!=nowHistory)record(wasHistory,was.fullId);
    if(nowHistory)record(nowHistory,row.fullId);'''),
('SessionController::~SessionController() {','SessionController::~SessionController() {\n    MitaskaDesktop::closeWindow(session().uniqueId(),quintptr(this));'))
patch('window/main_window.cpp',
('const auto title = user.isEmpty() ? u"Telegram"_q : user;',
 'const auto title = user.isEmpty() ? u"Mitaska"_q : user;'),
('setTitle(text);','setTitle(text.startsWith(u"Mitaska"_q) ? text : u"Mitaska · "_q + text);'))
# Observe only actual incoming personal-chat status events, even if the native
# history is not currently loaded. Do not recover or capture unsent content.
patch('api/api_updates.cpp',
('const auto history = session().data().historyLoaded(peerId);\n\tif (!history) {\n\t\treturn;\n\t}\n\tconst auto peer = history->peer;\n\tconst auto from = (fromId == session().userPeerId())', '''if (!requestingDifference() && peerId==fromId && peerIsUser(peerId)
        && fromId!=session().userPeerId()) {
        using MAction=MitaskaDesktop::Action;
        const auto notify=[&](MAction kind){MitaskaDesktop::observe(session().uniqueId(),peerId.value,kind);};
        switch(action.type()) {
        case mtpc_sendMessageTypingAction: notify(MAction::Typing);break;
        case mtpc_sendMessageRecordAudioAction: notify(MAction::Voice);break;
        case mtpc_sendMessageRecordRoundAction: notify(MAction::Round);break;
        case mtpc_sendMessageRecordVideoAction: notify(MAction::Video);break;
        case mtpc_sendMessageUploadAudioAction:
        case mtpc_sendMessageUploadRoundAction:
        case mtpc_sendMessageUploadVideoAction:
        case mtpc_sendMessageUploadPhotoAction:
        case mtpc_sendMessageUploadDocumentAction: notify(MAction::Upload);break;
        case mtpc_sendMessageCancelAction: notify(MAction::Cancel);break;
        default:break;
        }
    }
    const auto history = session().data().historyLoaded(peerId);
    if (!history) {
        return;
    }
    const auto peer = history->peer;
    const auto from = (fromId == session().userPeerId())'''))
patch('window/notifications_manager.cpp',
('|| (messageType && item->skipNotification())',
 '|| (messageType && (item->skipNotification() || MitaskaDesktop::inFocus(item->history()->session().uniqueId())))'))
# Use existing Telegram message renderer; the explicit local-only identity
# distinguishes archived rows from cloud messages and prevents faux checkmarks.
patch('history/history_item.h',
('[[nodiscard]] bool isFakeHistoryItem() const {', '''[[nodiscard]] bool isMitaskaDeletedCopy() const {
        return isLocal() && isFakeHistoryItem() && forbidsForward();
    }
    [[nodiscard]] bool isFakeHistoryItem() const {'''))
patch('history/view/history_view_bottom_info.cpp',
('result.date = message->dateTime();', '''result.date = message->dateTime();
    if(item->isMitaskaDeletedCopy()) {
        result.author=QStringLiteral("⌫ Удалено");
        return result; // No outgoing ticks, send state or server counters.
    }'''))
patch('history/view/history_view_message.cpp',
('if (!richPageGaps.empty()) {', '''const auto mitaskaOpacity=p.opacity();
        if(item->isMitaskaDeletedCopy())p.setOpacity(mitaskaOpacity*0.72);
        if (!richPageGaps.empty()) {'''),
('''		auto inner = g;
		paintCommentsButton(p, inner, context);''','''		p.setOpacity(mitaskaOpacity);
        auto inner = g;
		paintCommentsButton(p, inner, context);'''))
patch('data/data_document.h',
('[[nodiscard]] bool isNull() const;', '''[[nodiscard]] bool isNull() const;
    void setMitaskaLocalAttachment() {
        _mitaskaLocalAttachment=true;
        setForbidsFileSave();
    }'''),
('private:\n','private:\n    bool _mitaskaLocalAttachment=false;\n'))
patch('data/data_document.cpp',
('bool DocumentData::isNull() const {', '''bool DocumentData::isNull() const {
    // A locally archived document has no remote location. Its complete
    // in-memory payload is the only permitted source for playback.
    if(_mitaskaLocalAttachment) {
        const auto view=activeMediaView();
        return !view || view->bytes().isEmpty();
    }'''))
patch('data/data_session.cpp',
('#include "data/data_session.h"','#include "data/data_session.h"\n#include "data/data_document.h"\n#include "data/data_document_media.h"\n#include <QFile>'),
('void Session::notifyNewItemAdded(not_null<HistoryItem*> item) {', '''namespace {
void MitaskaCaptureLocalAttachment(not_null<HistoryItem*> item) {
    const auto history=item->history();
    const auto peer=history->peer;
    const auto account=history->session().uniqueId();
    if(!peer->isUser() || !item->isRegular() || !IsServerMsgId(item->id)
        || item->isSponsored() || item->isScheduled() || item->isEphemeral()
        || !item->allowsForward() || item->forbidsSaving() || item->ttlDestroyAt()
        || !MitaskaDesktop::archiveSelected(account,peer->id.value))return;
    const auto media=item->media();
    const auto doc=media?media->document():nullptr;
    if(!doc || media->ttlSeconds() || doc->forbidsFileSave()
            || (!doc->isVoiceMessage() && !doc->isVideoMessage()))return;
    Mitaska::ArchivedAttachment a;
    a.kind=doc->isVoiceMessage()?Mitaska::ArchivedAttachment::Kind::Voice
        : Mitaska::ArchivedAttachment::Kind::Round;
    a.durationMs=doc->duration();
    if(doc->isVideoMessage()) {
        a.width=doc->dimensions.width();a.height=doc->dimensions.height();
    }
    if(!a.validMetadata())return;
    // Never initiate a network download, nor open arbitrary filesystem paths.
    // Only the original document's verified local download or complete memory
    // payload is considered, while the actual original message still exists.
    if(doc->size>0 && doc->size<=Mitaska::ArchivedAttachment::MaxBytes) {
        if(const auto view=doc->activeMediaView())a.bytes=view->bytes();
        if(a.bytes.size()!=doc->size || !a.playable()) {
            a.bytes.clear();
            const auto path=doc->filepath(true);
            if(!path.isEmpty()) {
                QFile file(path);
                if(file.open(QIODevice::ReadOnly) && file.size()==doc->size) {
                    const auto bytes=file.read(doc->size);
                    if(bytes.size()==doc->size)a.bytes=bytes;
                }
            }
        }
        if(a.bytes.size()!=doc->size || !a.playable())a.bytes.clear();
    }
    MitaskaDesktop::receiveAttachment(account,peer->id.value,item->id.bare,
        peer->name(),item->originalText().text,item->date(),item->out(),std::move(a));
}
} // namespace
void Session::notifyNewItemAdded(not_null<HistoryItem*> item) {
    MitaskaCaptureLocalAttachment(item);'''),
('if (const auto item = nonChannelMessage(messageId.v)) {','''if (const auto item = nonChannelMessage(messageId.v)) {
            if (item->history()->peer->isUser()) {
                MitaskaCaptureLocalAttachment(item);
                MitaskaDesktop::deleted(session().uniqueId(),item->history()->peer->id.value,item->id.bare);
            }'''),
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
            if (media->document() || media->photo())kind=MAction::MediaReceived;
            if (const auto doc=media->document()) {
                if(doc->isVoiceMessage()) kind=MAction::VoiceReceived;
                else if(doc->isVideoMessage()) kind=MAction::RoundReceived;
                else if(doc->isVideoFile()) kind=MAction::VideoReceived;
            }
        }
        MitaskaDesktop::observe(session().uniqueId(),item->history()->peer->id.value,kind);
    }
    _newItemAdded.fire_copy(item);'''))
resource = root / 'Resources/winrc/Telegram.rc'
resource_text = resource.read_text(encoding='utf-8-sig')
for before, after in [
    ('VALUE "FileDescription", "Telegram Desktop"', 'VALUE "FileDescription", "Mitaska Desktop (unofficial Telegram client)"'),
    ('VALUE "ProductName", "Telegram Desktop"', 'VALUE "ProductName", "Mitaska Desktop"'),
    ('VALUE "CompanyName", "Telegram FZ-LLC"', 'VALUE "CompanyName", "Mitaska project"'),
]:
    if resource_text.count(before) != 1:
        raise RuntimeError((str(resource),before))
    resource_text = resource_text.replace(before,after)
resource.write_text(resource_text,encoding='utf-8-sig')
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
    # Qt's static network library now pulls in QDnsLookup for proxy feeds;
    # Telegram's patched Qt targets do not propagate the Windows DNS import lib.
    f.write("target_link_libraries(Telegram PRIVATE mitaska_history mitaska_extensions mitaska_modules crypt32 dnsapi)\n")
