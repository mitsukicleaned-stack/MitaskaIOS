#include "Desktop.h"
#include "../modules/QuickReplies.h"
#include "../extras/Extensions.h"
#include "../extras/ActivityWidget.h"
#include "../extras/TimeService.h"
#include "../history/HistoryBridge.h"
#include "../history/RecordingWidget.h"
#include <QtWidgets>
#include <unordered_map>
#include <QSet>
#include "Navigation.h"
#include "Local.h"
#include "Storage.h"
#include "DownloadQueuePanel.h"
namespace MitaskaDesktop {
namespace {
using namespace Mitaska;
quint64 inlineEpoch=0;
struct Runtime : IMitaskaHost {
#ifdef MITASKA_PANEL_TEST
    Memory storage;
#else
    Storage storage;
#endif
    std::shared_ptr<HistoryPort> port=std::make_shared<HistoryPort>();
    MitaskaCore core{&storage,this};
    QuickReplyService replies{&core.settings()};
    Navigation navigation{&core.settings()};
    Local local{&storage,&core.settings()};
    DownloadManagerService queue{&core.settings()};
    std::shared_ptr<IDownloadHost> downloadHost;
    QTimer downloadTimer;
    std::function<void()> translate,downloads,openNativeAppearance;
    std::function<ConnectStatus()> connectStatus;
    std::function<bool(bool)> connectEnable;
    std::function<void()> connectRefresh;
    std::function<bool(bool)> applyAutoTranslation;
    DraftRequest requestDraft;
    DraftReplace replaceDraft;
    std::function<void()> chooseTranslationLanguage;
    ActivityTracker activity;
    RecordingTracker recording;
    TimeService clock;
    QString account;
    QPointer<QDialog> panel;
    QJsonObject prefs;
    quint64 inlineRevision=0;
    bool init(quint64 id) {
        account=QString::number(id);
        if(!registerMitaskaModules(core).ok()||!registerExtensions(core).ok()||
           !registerHistory(core,port).ok()||!core.initialize().ok()||!core.unlockAccount(account).ok()) return false;
        replies.reload();
        navigation.load();
        inlineRevision=++inlineEpoch;
        local.onInlineChange=[this]{inlineRevision=++inlineEpoch;};
        QObject::connect(&local.removed,&DeletedMessageArchive::changed,
            &local.removed,[this](const QString &){inlineRevision=++inlineEpoch;});
        local.init(account);
        queue.reload(nullptr);
        QObject::connect(&downloadTimer,&QTimer::timeout,&downloadTimer,[this]{if(downloadHost)queue.reconcile(downloadHost.get());});
        downloadTimer.start(1000);
        prefs=core.settings().value(SettingScope::Account,"nativeChats").toObject();
        activity.setActive(true);
        recording.setActive(true);
        recording.setSettings(account,{true,24,100});
        for(auto i=prefs.begin();i!=prefs.end();++i) apply(i.key());
        return true;
    }
    void apply(const QString &chat) {
        auto data=prefs.value(chat).toObject();
        const auto typingEnabled=data.value("typing").toBool();
        activity.setChatSettings(account,chat,{typingEnabled,24,100});
        if (!typingEnabled) activity.clearChat(account,chat);
        if (!data.value("recording").toBool()) recording.clearChat(account,chat);
        auto zone=data.value("zone").toString();
        if(!zone.isEmpty()) clock.setContactSettings(account,chat,{zone});
        else clock.clearContact(account,chat);
    }
    ~Runtime(){ delete panel.data(); core.logout(); }
};
std::unordered_map<quint64,std::unique_ptr<Runtime>> runtimes;
bool shuttingDown=false;
Runtime *runtimeFor(quint64 id) {
    const auto it=runtimes.find(id);
    return it==runtimes.end()?nullptr:it->second.get();
}
}
void activateAccount(quint64 id) {
    if(!id || shuttingDown || runtimeFor(id)) return;
    auto next=std::make_unique<Runtime>();
    if(next->init(id)) runtimes.emplace(id,std::move(next));
}
void forgetAccount(quint64 id) {
    const auto it=runtimes.find(id);
    if(it==runtimes.end())return;
    // Remove the registry entry before destroying Qt objects; callbacks during
    // teardown cannot find a runtime whose panel or services are being freed.
    auto removed=std::move(it->second);
    runtimes.erase(it);
}
void syncAccounts(const QList<quint64> &ids) {
    if(shuttingDown)return;
    QSet<quint64> active(ids.begin(),ids.end());
    QList<quint64> retired;
    for(const auto &[id,ptr]:runtimes) if(!active.contains(id)) retired.push_back(id);
    for(const auto id:retired) forgetAccount(id);
    for(const auto id:ids) activateAccount(id);
}
void shutdown() {
    shuttingDown=true;
    auto retired=std::move(runtimes);
    runtimes.clear();
}
void observe(quint64 id,quint64 peer,Action action) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !peer) return;
    auto &r=*runtime;
    const auto a=r.account,c=QString::number(peer);
    if(!r.prefs.contains(c)) return;
    if(action==Action::Typing) r.activity.typingEvent(a,c,c);
    if(action==Action::Cancel) r.activity.cancelEvent(a,c,c);
    if(action>=Action::Incoming) r.activity.messageReceived(a,c,c);
    if(!r.prefs.value(c).toObject().value("recording").toBool()) return;
    using K=RecordingKind;
    if(action==Action::Cancel) {
        for(auto k:{K::Voice,K::Round,K::Video,K::Upload}) r.recording.cancelEvent(a,c,c,k);
    } else if(action>=Action::Voice && action<=Action::Upload) {
        r.recording.recordingEvent(a,c,c,action==Action::Voice?K::Voice:action==Action::Round?K::Round:action==Action::Video?K::Video:K::Upload);
    } else if(action>=Action::VoiceReceived) {
        r.recording.mediaMessageReceived(a,c,c,action==Action::VoiceReceived?K::Voice:action==Action::RoundReceived?K::Round:action==Action::VideoReceived?K::Video:K::Upload);
    }
}
void closePanel(quint64 id) {
    if(const auto runtime=runtimeFor(id);runtime && runtime->panel)
        delete runtime->panel.data();
}
void open(quint64 id,quint64 peer,std::function<void(QString)> insert,bool context) {
    const auto runtime=runtimeFor(id);
    if(!runtime) return;
    auto &r=*runtime;
    if(r.panel) {r.panel->raise();r.panel->activateWindow();return;}
    if (r.core.settings().loadDevice().ok()) r.navigation.look.reload();
    auto d=new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    r.panel=d;
    d->setWindowTitle("Mitaska Desktop");
    d->resize(560,710);
    auto layout=new QVBoxLayout(d);
    auto title=new QLabel("Mitaska",d);
    title->setStyleSheet("font-size:22px;font-weight:600;padding:8px");
    layout->addWidget(title);
    auto tabs=new QTabWidget(d);
    layout->addWidget(tabs);
    auto page=new QWidget;
    auto v=new QVBoxLayout(page);
    tabs->addTab(page,"Быстрые ответы");
    auto search=new QLineEdit;
    search->setPlaceholderText("Поиск шаблонов");
    v->addWidget(search);
    auto filter=new QComboBox;
    filter->setObjectName("quick-reply-filter");
    v->addWidget(filter);
    auto list=new QListWidget;
    list->setObjectName("quick-reply-list");
    v->addWidget(list);
    auto name=new QLineEdit;
    name->setObjectName("quick-reply-name");
    name->setPlaceholderText("Название");
    v->addWidget(name);
    auto alias=new QLineEdit;
    alias->setObjectName("quick-reply-alias");
    alias->setPlaceholderText("Короткое имя для поиска (необязательно)");
    v->addWidget(alias);
    auto categoryRow=new QHBoxLayout;
    auto category=new QComboBox;
    category->setObjectName("quick-reply-category");
    categoryRow->addWidget(category,1);
    auto newCategory=new QPushButton("Новая категория");
    categoryRow->addWidget(newCategory);
    v->addLayout(categoryRow);
    auto body=new QPlainTextEdit;
    body->setObjectName("quick-reply-body");
    body->setPlaceholderText("Текст ответа");
    body->setMaximumHeight(88);
    v->addWidget(body);
    auto buttons=new QHBoxLayout;
    v->addLayout(buttons);
    auto fresh=new QPushButton("Новый");
    auto add=new QPushButton("Сохранить");
    auto remove=new QPushButton("Удалить");
    auto restore=new QPushButton("Восстановить");
    auto use=new QPushButton("Вставить");
    for(auto b:{fresh,add,use}) buttons->addWidget(b);
    auto moreButtons=new QHBoxLayout;
    v->addLayout(moreButtons);
    for(auto b:{remove,restore}) moreButtons->addWidget(b);
    auto status=new QLabel(insert
        ? "Выберите шаблон или создайте новый. Вставка не отправляет сообщение."
        : "В чате откройте меню ⋮ → Mitaska или нажмите Ctrl+Alt+M.");
    status->setWordWrap(true);
    v->addWidget(status);
    auto selected=[&r,list]() -> std::optional<QuickReply> {
        const auto row=list->currentItem();
        if(!row) return std::nullopt;
        const auto id=row->data(Qt::UserRole).toString();
        for(const auto &q:r.replies.search({})) if(q.id==id) return q;
        return std::nullopt;
    };
    auto fillCategories=[&r,filter,category]{
        const auto priorFilter=filter->currentData().toString();
        const auto priorCategory=category->currentData().toString();
        const QSignalBlocker blockFilter(filter),blockCategory(category);
        filter->clear();filter->addItem("Все категории",QString());
        category->clear();
        const auto categories=r.replies.categories();
        auto ids=categories.keys();
        std::sort(ids.begin(),ids.end(),[&](const QString&a,const QString&b){
            if (a=="general" || b=="general") return a=="general" && b!="general";
            return QString::localeAwareCompare(categories.value(a),categories.value(b))<0;
        });
        for (const auto &id:ids) {
            const auto label=id=="general" ? QStringLiteral("Общие") : categories.value(id);
            filter->addItem(label,id);category->addItem(label,id);
        }
        filter->setCurrentIndex(qMax(0,filter->findData(priorFilter)));
        category->setCurrentIndex(qMax(0,category->findData(priorCategory)));
    };
    fillCategories();
    auto loadSelection=[=]{
        const auto q=selected();
        name->setText(q ? q->name : QString());
        alias->setText(q ? q->shortcut : QString());
        category->setCurrentIndex(qMax(0,category->findData(q?q->categoryId:QStringLiteral("general"))));
        body->setPlainText(q ? q->text : QString());
        remove->setEnabled(bool(q));
        use->setEnabled(bool(q) && bool(insert));
    };
    auto refill=[&r,list,search,filter,loadSelection]{
        {
            const QSignalBlocker blocker(list);
            list->clear();
            for(const auto &q:r.replies.search(search->text(),filter->currentData().toString())) {
                auto item=new QListWidgetItem(q.name,list);
                item->setData(Qt::UserRole,q.id);
                item->setToolTip(r.replies.preview(q.id).toHtmlEscaped());
            }
            list->setCurrentRow(-1);
        }
        loadSelection();
    };
    QObject::connect(list,&QListWidget::currentItemChanged,d,[=]{loadSelection();});
    QObject::connect(search,&QLineEdit::textChanged,d,[=]{refill();});
    QObject::connect(filter,&QComboBox::currentIndexChanged,d,[=]{refill();});
    QObject::connect(newCategory,&QPushButton::clicked,d,[=,&r]{
        bool ok=false;
        const auto label=QInputDialog::getText(d,"Mitaska","Название категории",QLineEdit::Normal,{},&ok);
        if (!ok) return;
        const auto added=r.replies.addCategory(label);
        if (!added.ok()) {status->setText("Не удалось создать категорию");return;}
        fillCategories();
        category->setCurrentIndex(category->findData(added.value()));
        status->setText("Категория создана");
    });
    QObject::connect(fresh,&QPushButton::clicked,d,[=]{
        list->setCurrentRow(-1);
        list->clearSelection();
        loadSelection();
        name->setFocus();
    });
    refill();
    QObject::connect(add,&QPushButton::clicked,d,[=,&r]{
        auto q=selected();
        bool saved;
        if(q) {
            q->name=name->text().trimmed();
            q->shortcut=alias->text().trimmed();
            q->categoryId=category->currentData().toString();
            q->text=body->toPlainText();
            saved=r.replies.update(*q).ok();
        } else {
            saved=r.replies.add(name->text(),alias->text().trimmed(),category->currentData().toString(),body->toPlainText()).ok();
        }
        if(!saved){
            status->setText("Не удалось сохранить. Проверьте название и текст.");return;
        }
        search->clear();filter->setCurrentIndex(0);refill();status->setText(q ? "Изменения сохранены" : "Сохранено");
    });
    QObject::connect(remove,&QPushButton::clicked,d,[=,&r]{
        if(const auto q=selected()) {
            if(r.replies.remove(q->id).ok()) {
                refill();status->setText("Удалено. Можно восстановить последний шаблон.");
            } else status->setText("Не удалось удалить шаблон");
        }
    });
    QObject::connect(restore,&QPushButton::clicked,d,[=,&r]{
        if(r.replies.restoreLastRemoved().ok()){
            search->clear();filter->setCurrentIndex(0);refill();status->setText("Шаблон восстановлен");
        }else status->setText("Нет удалённого шаблона для восстановления");
    });
    QObject::connect(use,&QPushButton::clicked,d,[=,&r]{
        if(const auto q=selected();q && insert) {
            auto text=r.replies.preview(q->id);
            if(text.isEmpty()){status->setText("Шаблон пуст");return;}
            d->close();insert(text);
        }
    });
    if(peer) {
        auto c=QString::number(peer);
        auto options=new QWidget;
        auto form=new QVBoxLayout(options);
        tabs->addTab(options,"Этот чат");
        auto saved=r.prefs.value(c).toObject();
        auto typing=new QCheckBox("Показывать историю набора");
        auto recording=new QCheckBox("Показывать историю записи");
        typing->setChecked(saved.value("typing").toBool());
        recording->setChecked(saved.value("recording").toBool());
        form->addWidget(typing);form->addWidget(recording);
        auto info=new QLabel("Только в памяти, до 24 часов. Длительность приблизительна. Отключение очищает историю выбранной функции.");
        info->setWordWrap(true);form->addWidget(info);
        auto zone=new QComboBox;
        zone->addItem("Без часового пояса",QString());
        for(const auto &z:QTimeZone::availableTimeZoneIds()) zone->addItem(QString::fromUtf8(z),QString::fromUtf8(z));
        zone->setCurrentIndex(qMax(0,zone->findData(saved.value("zone").toString())));
        form->addWidget(zone);
        auto local=new QLabel;
        form->addWidget(local);
        auto refresh=[=,&r]{
            auto value=r.clock.localTime(r.account,c);
            local->setText(value.available?value.timeText+"  "+value.differenceText:QString());
        };
        auto timer=new QTimer(d);
        QObject::connect(timer,&QTimer::timeout,d,refresh);timer->start(15000);refresh();
        auto save=new QPushButton("Применить");
        form->addWidget(save);
        auto scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        auto inner=new QWidget;
        auto timeline=new QVBoxLayout(inner);
        auto activity=new ActivityWidget(&r.activity);
        auto records=new RecordingWidget(&r.recording);
        activity->setContext(r.account,c);records->setContext(r.account,c);
        timeline->addWidget(activity);timeline->addWidget(records);
        scroll->setWidget(inner);form->addWidget(scroll);
        auto display=[=,&r]{
            auto current=r.prefs.value(c).toObject();
            activity->setVisible(current.value("typing").toBool());
            records->setVisible(current.value("recording").toBool());
        };
        display();
        QObject::connect(save,&QPushButton::clicked,d,[=,&r]{
            auto updated=r.prefs;
            updated.insert(c,QJsonObject{{"typing",typing->isChecked()},{"recording",recording->isChecked()},{"zone",zone->currentData().toString()}});
            if(!r.core.settings().set(SettingScope::Account,"nativeChats",updated).ok()) {info->setText("Ошибка сохранения");return;}
            r.prefs=updated;r.apply(c);refresh();display();
            info->setText("Сохранено. История очищается при блокировке.");
        });
    }
    if (!context && !insert) r.navigation.jump={};
    r.navigation.attach(d,tabs,layout,r.openNativeAppearance);
    r.local.attach(tabs,peer?QString::number(peer):QString(),r.navigation.current.title);
    if(context && r.applyAutoTranslation && !r.navigation.current.peerId.isEmpty()) {
        const auto chat=r.navigation.current.peerId.toULongLong();
        auto pane=new QWidget;
        auto column=new QVBoxLayout(pane);
        tabs->addTab(pane,"Перевод");
        auto enabled=new QCheckBox("Автоперевод входящих сообщений");
        enabled->setObjectName("auto-translation");
        enabled->setChecked(autoTranslationEnabled(id,chat));
        column->addWidget(enabled);
        auto note=new QLabel("Язык назначения — из настроек перевода Telegram. Перевод выполняет штатный сервис Telegram для поддерживаемых им языков; ограничения аккаунта и чата сохраняются. Отключите здесь, чтобы вернуться к оригиналам.");
        note->setWordWrap(true);column->addWidget(note);
        if(r.chooseTranslationLanguage) {
            auto language=new QPushButton("Выбрать язык назначения Telegram");column->addWidget(language);
            QObject::connect(language,&QPushButton::clicked,pane,[d,fn=r.chooseTranslationLanguage]{d->close();fn();});
        }
        auto state=new QLabel;state->setWordWrap(true);column->addWidget(state);
        const auto apply=r.applyAutoTranslation;
        QObject::connect(enabled,&QCheckBox::clicked,pane,[=](bool value){
            if(!setAutoTranslationEnabled(id,chat,value)) {
                enabled->setChecked(autoTranslationEnabled(id,chat));
                state->setText("Не удалось сохранить настройку");return;
            }
            const auto running=apply(value);
            state->setText(!value?"Автоперевод выключен":running?"Автоперевод включён":"Настройка сохранена; перевод недоступен сейчас. Проверьте настройки, права аккаунта и чата.");
        });
        if (insert && r.requestDraft && r.replaceDraft) {
            auto request=new QPushButton("Получить перевод черновика (Telegram)");
            request->setObjectName("draft-translate-request");
            auto preview=new QPlainTextEdit;
            preview->setObjectName("draft-translate-preview");preview->setReadOnly(true);
            preview->setPlaceholderText("Здесь появится перевод");
            auto replace=new QPushButton("Заменить черновик переводом (без отправки)");
            replace->setObjectName("draft-translate-replace");replace->setEnabled(false);
            auto draftNote=new QLabel("Перевод использует заданный в Telegram язык. По нажатию текст черновика отправляется в сервис перевода Telegram. Заменяется только исходный неизменённый черновик без форматирования.");draftNote->setWordWrap(true);
            column->addWidget(draftNote);column->addWidget(request);column->addWidget(preview);column->addWidget(replace);
            const auto draftRequest=r.requestDraft;
            const auto draftReplace=r.replaceDraft;
            QObject::connect(request,&QPushButton::clicked,pane,[=]{
                request->setEnabled(false);replace->setEnabled(false);preview->clear();
                state->setText("Перевод…");
                draftRequest(pane,[=,guard=QPointer<QWidget>(pane)](QString text,QString diagnostic){
                    if(!guard)return;
                    request->setEnabled(true);
                    if(!diagnostic.isEmpty() || text.trimmed().isEmpty()) {
                        state->setText(diagnostic.isEmpty()?"Перевод недоступен":diagnostic);return;
                    }
                    preview->setPlainText(text);replace->setEnabled(true);
                    state->setText("Проверьте перевод перед заменой черновика");
                });
            });
            QObject::connect(replace,&QPushButton::clicked,pane,[=]{
                if(draftReplace(preview->toPlainText())) {
                    state->setText("Черновик заменён; сообщение не отправлено");
                    replace->setEnabled(false);request->setEnabled(false);
                } else {state->setText("Черновик или чат изменился; откройте Mitaska заново");replace->setEnabled(false);}
            });
        }
        column->addStretch();
    }
    if(context && (r.downloads || (insert && r.translate))){
        auto buttons=new QHBoxLayout;layout->addLayout(buttons);
        if(insert && r.translate) {
            auto translate=new QPushButton("Перевести черновик через Telegram");
            buttons->addWidget(translate);
            QObject::connect(translate,&QPushButton::clicked,d,[d,fn=r.translate]{d->close();fn();});
        }
        if(r.downloads) {
            auto downloads=new QPushButton("Загрузки Telegram");
            buttons->addWidget(downloads);
            QObject::connect(downloads,&QPushButton::clicked,d,[d,fn=r.downloads]{d->close();fn();});
        }
    }
    if(r.connectStatus && r.connectEnable && r.connectRefresh) {
        auto pane=new QWidget;tabs->addTab(pane,"Mitaska Connect");auto column=new QVBoxLayout(pane);
        auto explanation=new QLabel("Фоновое обновление добавляет публичные MTProto-прокси из HTTPS-источников. Оператор прокси видит ваш IP. Ротация Telegram проверяет доступность; ручные прокси и текущий сервер не удаляются. Отключение обновления не выключает ротацию и не удаляет уже сохранённые прокси.");explanation->setWordWrap(true);column->addWidget(explanation);
        auto enabled=new QCheckBox("Автоматически обновлять список прокси");enabled->setObjectName("connect-discovery");column->addWidget(enabled);
        auto refresh=new QPushButton("Обновить список сейчас");column->addWidget(refresh);
        auto state=new QLabel;state->setWordWrap(true);column->addWidget(state);column->addStretch();
        const auto status=r.connectStatus;
        const auto set=r.connectEnable;
        const auto run=r.connectRefresh;
        auto render=[=]{
            const auto v=status();const QSignalBlocker blocker(enabled);enabled->setChecked(v.enabled);refresh->setEnabled(v.enabled);
            const auto stamp=v.lastSuccess>0?QDateTime::fromSecsSinceEpoch(v.lastSuccess).toLocalTime().toString(Qt::ISODate):QStringLiteral("ещё не обновлялся");
            state->setText(QStringLiteral("Прокси в списке: %1; управляемых: %2\nПоследнее обновление: %3\n%4").arg(v.total).arg(v.managed).arg(stamp,v.detail));
        };
        QObject::connect(enabled,&QCheckBox::clicked,pane,[=](bool value){set(value);render();});
        QObject::connect(refresh,&QPushButton::clicked,pane,[=]{run();render();});
        auto timer=new QTimer(pane);QObject::connect(timer,&QTimer::timeout,pane,render);timer->start(1000);render();
    }
    if(r.downloadHost)attachDownloadQueue(tabs,&r.queue,r.downloadHost.get());
    r.navigation.attachPalette(d,tabs,layout);
    d->show();
}
}
void MitaskaDesktop::recordVisit(quint64 id,quint64 window,quint64 peer,qint64 message) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !window || !peer || message<0)return;
    runtime->navigation.visit(QString::number(window),{runtime->account,QString::number(peer),{},message,0},false);
}
void MitaskaDesktop::closeWindow(quint64 id,quint64 window) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !window)return;
    const auto key=QString::number(window);
    if(runtime->navigation.window==key && runtime->panel)delete runtime->panel.data();
    runtime->navigation.closeWindow(key);
}
void MitaskaDesktop::navigate(quint64 id,quint64 window,quint64 peer,QString name,int kind,qint64 message,
        std::function<bool(quint64,qint64,bool)> jump){
    const auto runtime=runtimeFor(id);
    if(!runtime||runtime->panel)return;
    auto &n=runtime->navigation;
    auto key=QString::number(window);
    auto chat=QString::number(peer);
    n.visit(key,{runtime->account,chat,{},message,0});
    n.jump=std::move(jump);
    ChatSnapshot item{runtime->account,chat,name,static_cast<ChatKind>(kind)};
    item.order=QDateTime::currentMSecsSinceEpoch();
    n.current=item;n.folders.upsert(item);
}
void MitaskaDesktop::updateFolders(quint64 id,const QList<ChatMeta> &rows,quint64 activePeer,std::optional<bool> activeDraft) {
    const auto runtime=runtimeFor(id);
    if (!runtime || runtime->panel) return;
    auto &n=runtime->navigation;
    QList<ChatSnapshot> snapshots;
    bool hasCurrent=false;
    for (const auto &row:rows) {
        if (!row.peer || row.kind<0 || row.kind>3) continue;
        const auto peer=QString::number(row.peer);
        if (peer==n.current.peerId) hasCurrent=true;
        const auto draft=(activeDraft && row.peer==activePeer)?*activeDraft:row.draft;
        snapshots.push_back({runtime->account,peer,row.title,static_cast<ChatKind>(row.kind),
            row.archived,row.muted,row.pinned,row.unread,row.mentions,draft,false,row.order});
    }
    if (!hasCurrent && !n.current.peerId.isEmpty()) {
        auto current=n.current;
        if(activeDraft && current.peerId==QString::number(activePeer))current.draft=*activeDraft;
        snapshots.push_back(current);
    }
    n.folders.reset(runtime->account,snapshots);
}
namespace MitaskaDesktop {
void tools(quint64 id,std::function<void()> translate,std::function<void()> downloads,
        std::function<bool(bool)> applyAutoTranslation,DraftRequest requestDraft,DraftReplace replaceDraft,
        std::function<void()> chooseTranslationLanguage) {
    const auto runtime=runtimeFor(id);
    if(!runtime || runtime->panel)return;
    runtime->translate=std::move(translate);
    runtime->downloads=std::move(downloads);
    runtime->applyAutoTranslation=std::move(applyAutoTranslation);
    runtime->requestDraft=std::move(requestDraft);
    runtime->replaceDraft=std::move(replaceDraft);
    runtime->chooseTranslationLanguage=std::move(chooseTranslationLanguage);
}
void connectTools(quint64 id,std::function<ConnectStatus()> status,
        std::function<bool(bool)> enable,std::function<void()> refresh) {
    if(const auto runtime=runtimeFor(id);runtime && !runtime->panel) {
        runtime->connectStatus=std::move(status);runtime->connectEnable=std::move(enable);runtime->connectRefresh=std::move(refresh);
    }
}
void setAppearanceHost(quint64 id,std::function<void()> openNativeSettings) {
    if(const auto runtime=runtimeFor(id);runtime && !runtime->panel)runtime->openNativeAppearance=std::move(openNativeSettings);
}
void attachDownloadHost(quint64 id,std::shared_ptr<IDownloadHost> host) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !host || runtime->downloadHost)return;
    runtime->downloadHost=std::move(host);
    runtime->queue.reload(runtime->downloadHost.get());
}
QString enqueueDownload(quint64 id,const DownloadRequest &request) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !runtime->downloadHost)return QStringLiteral("Очередь недоступна");
    runtime->queue.reconcile(runtime->downloadHost.get());
    const auto queued=runtime->queue.enqueue(request,runtime->downloadHost.get());
    if(!queued.ok())return queued.error().message;
    for(const auto &item:runtime->queue.items())if(item.id==queued.value() && item.status==DownloadStatus::Failed)return item.error;
    return {};
}
bool autoTranslationEnabled(quint64 id,quint64 peer) {
    const auto runtime=runtimeFor(id);
    return runtime && peer && runtime->core.settings().value(SettingScope::Account,"autoTranslateChats")
        .toObject().value(QString::number(peer)).toBool();
}
bool setAutoTranslationEnabled(quint64 id,quint64 peer,bool enabled) {
    const auto runtime=runtimeFor(id);
    if(!runtime || !peer)return false;
    auto &settings=runtime->core.settings();
    auto chats=settings.value(SettingScope::Account,"autoTranslateChats").toObject();
    if(enabled)chats.insert(QString::number(peer),true);else chats.remove(QString::number(peer));
    return settings.set(SettingScope::Account,"autoTranslateChats",chats).ok();
}
bool inFocus(quint64 id) {
    const auto runtime=runtimeFor(id);
    return runtime && runtime->local.quiet;
}
void receiveText(quint64 id,quint64 peer,qint64 msg,QString title,QString text,qint64 sent,bool outgoing) {
    const auto runtime=runtimeFor(id);
    if(!runtime||!peer||msg<=0||text.isEmpty())return;
    auto &l=runtime->local;
    auto c=QString::number(peer),m=QString::number(msg);
    if(!l.ready||!l.selected(c))return;
    const auto stamp=QDateTime::fromSecsSinceEpoch(sent,Qt::UTC);
    const auto who=outgoing?QStringLiteral("Я"):title;
    l.archive.appendMessage({l.account,c,m,who,text,{},stamp,outgoing,true});
    l.removed.capture({l.account,c,m,outgoing?l.account:c,title,text,{},stamp,QDateTime::currentDateTimeUtc(),true});
}
bool archiveSelected(quint64 id,quint64 peer) {
    const auto runtime=runtimeFor(id);
    return runtime && peer && runtime->local.ready
        && runtime->local.selected(QString::number(peer));
}
void receiveAttachment(quint64 id,quint64 peer,qint64 msg,QString title,QString text,
        qint64 sent,bool outgoing,Mitaska::ArchivedAttachment attachment) {
    const auto runtime=runtimeFor(id);
    if(!runtime||!archiveSelected(id,peer)||msg<=0||!attachment.validMetadata())return;
    auto &l=runtime->local;
    const auto c=QString::number(peer),m=QString::number(msg);
    const auto stamp=QDateTime::fromSecsSinceEpoch(sent,Qt::UTC);
    const auto description=attachment.kind==ArchivedAttachment::Kind::Voice
        ? QStringLiteral("Голосовое сообщение") : QStringLiteral("Видеосообщение");
    auto capture=DeletedMessageCapture{l.account,c,m,outgoing?l.account:c,title,text,description,
        stamp,QDateTime::currentDateTimeUtc(),true};
    capture.attachment=std::move(attachment);
    l.removed.capture(capture);
}
quint64 inlineDeletedRevision(quint64 id,quint64 peer) {
    const auto runtime=runtimeFor(id);
    return runtime && runtime->local.selected(QString::number(peer))?runtime->inlineRevision:0;
}
QList<InlineDeletedCopy> inlineDeletedCopies(quint64 id,quint64 peer) {
    QList<InlineDeletedCopy> result;
    const auto runtime=runtimeFor(id);
    if(!runtime||!peer)return result;
    auto &local=runtime->local;
    const auto chat=QString::number(peer);
    if(!local.selected(chat)||!local.prepare())return result;
    for(const auto &record:local.removed.deletedMessages(local.account,chat)) {
        bool ok=false;
        const auto originalId=record.messageKey.toLongLong(&ok);
        if(!ok||originalId<=0||!record.sentAtUtc.isValid()||(!record.attachment.validMetadata()&&record.text.isEmpty()))continue;
        const auto sent=record.sentAtUtc.toSecsSinceEpoch();
        if(sent<=0)continue;
        auto text=record.text;
        if(record.attachment.validMetadata()&&!record.attachment.playable()) {
            if(!text.isEmpty())text+=QStringLiteral("\n");
            text+=record.contentDescription+QStringLiteral(" · файл не сохранён");
        }
        result.push_back({originalId,sent,text,record.senderKey==local.account,record.attachment});
    }
    return result;
}
void deleted(quint64 id,quint64 peer,qint64 msg) {
    const auto runtime=runtimeFor(id);
    if(!runtime)return;
    auto &l=runtime->local;
    if(l.ready && l.selected(QString::number(peer)))
        l.removed.messageDeleted(l.account,QString::number(peer),QString::number(msg));
}
}
