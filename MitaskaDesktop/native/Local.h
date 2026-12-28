#pragma once
#include "../history/DeletedMessageWidget.h"
#include "../history/ChatArchiveWidget.h"
#include "../extras/FocusService.h"
namespace MitaskaDesktop {
using namespace Mitaska;
// One encrypted blob per scope. Only the Windows user protection mode is supported.
struct Local final : IArchiveVault, IFocusHost {
    ISettingsStorage *disk;
    SettingsManager *prefs;
    QString account,unlocked;
    bool ready=false, quiet=false;
    std::function<void()> onInlineChange;
    FocusService focus{this};
    DeletedMessageArchive removed{this};
    ChatArchiveService archive{this,nullptr};
    QTimer cleanup;
    Local(ISettingsStorage *disk,SettingsManager *prefs):disk(disk),prefs(prefs){}
    bool allowed(const QString &s) const {
        return s=="mitaska.deleted.v1."+account || (s==unlocked&&!s.isEmpty());
    }
    bool read(const QString&s,const QString&k,QByteArray *out,bool *exists,QString*) override {
        if(k!="archive"||!allowed(s)) return false;
        auto result=disk->read(s);
        *exists=result.ok();
        if(result.ok()) *out=result.value();
        return result.ok()||result.error().code==ErrorCode::NotFound;
    }
    bool write(const QString&s,const QString&k,const QByteArray&bytes,QString*) override {
        return k=="archive"&&allowed(s)&&disk->write(s,bytes).ok();
    }
    bool remove(const QString&s,const QString&k,QString*) override {
        return k=="archive"&&allowed(s)&&disk->remove(s).ok();
    }
    bool clearScope(const QString&s,QString *err) override {return remove(s,"archive",err);}
    bool unlock(const QString&s,const QString&pw,QString*) override {
        if(!pw.isEmpty()||s!="mitaska.chat_archive.v1."+account)return false;
        unlocked=s;return true;
    }
    void lock(const QString &s) override {if(s==unlocked)unlocked.clear();}
    bool isUnlocked(const QString&s)const override {return !s.isEmpty()&&unlocked==s;}
    bool changePassword(const QString&,const QString&,const QString&,QString*) override {return false;}
    bool captureState(const QString&a,FocusHostState *state,QString*) override {
        state->notificationsSuppressed=quiet;return a==account;
    }
    bool applyState(const QString&a,const FocusHostState &state,QString*) override {
        if(a!=account)return false;
        quiet=state.notificationsSuppressed;return true;
    }
    bool restoreState(const QString&a,const FocusHostState &state,QString *err) override {
        return applyState(a,state,err);
    }
    void init(QString a) {
        account=a;
        focus.start();
        focus.setProfile(a,{"quiet","Тишина",{},{},{}});
        QObject::connect(&cleanup,&QTimer::timeout,&cleanup,[this]{if(ready)removed.maintenance();});
        cleanup.start(60000);
        if(!selection().isEmpty()) prepare();
    }
    QJsonObject selection()const{return prefs->value(SettingScope::Account,"archiveOptIn").toObject();}
    bool prepare(){
        if(ready)return true;
        ready=archive.setSettings(account,{true,6*1024*1024}) && archive.unlock(account,{})
            && removed.loadAccount(account) && removed.setSettings(account,{true,30,20*1024*1024});
        if(ready)removed.maintenance();
        return ready;
    }
    bool selected(const QString &c)const{return selection().value(c).toBool();}
    bool selectChat(QString c,QString name,bool active) {
        if(c.isEmpty()||!prepare())return false;
        auto set=selection();
        const auto previous=set.value(c).toBool();
        if(active)set.insert(c,true);else set.remove(c);
        if(!archive.setChatSelected(account,c,name,active,active))return false;
        if(prefs->set(SettingScope::Account,"archiveOptIn",set).ok()) {
            if(onInlineChange)onInlineChange();
            return true;
        }
        // Restore archive-side selection if settings could not be stored.
        archive.setChatSelected(account,c,name,previous,previous);
        return false;
    }
    void attach(QTabWidget *tabs,QString chat,QString title) {
        auto pane=new QWidget;
        auto v=new QVBoxLayout(pane);
        tabs->addTab(pane,"Фокус");
        auto toggle=new QPushButton;
        auto render=[this,toggle]{
            toggle->setText(quiet?"Вернуть уведомления":"Отключить уведомления на 25 минут");
        };
        render();v->addWidget(toggle);v->addStretch();
        QObject::connect(toggle,&QPushButton::clicked,pane,[this,render]{
            if(quiet)focus.stopFocus(account);else focus.startFocus(account,"quiet",25);
            render();
        });
        QObject::connect(&focus,&FocusService::sessionStopped,pane,[render]{render();});
        auto page=new QWidget;
        auto layout=new QVBoxLayout(page);
        tabs->addTab(page,"Архив");
        auto notice=new QLabel("Локальный архив выбранного чата: обычные тексты, голосовые и кружки, если полный файл уже получен на ПК (до 8 МБ). Копии видны в переписке с отметкой удаления, не восстанавливаются в Telegram. Защита учётной записью Windows. При экспорте создаётся открытый файл.");
        notice->setWordWrap(true);layout->addWidget(notice);
        auto keep=new QCheckBox("Сохранять обычные сообщения этого личного чата");
        keep->setChecked(selected(chat));keep->setEnabled(!chat.isEmpty());
        layout->addWidget(keep);
        auto view=new QPushButton("Показать локальные копии");
        layout->addWidget(view);
        auto clear=new QPushButton("Очистить все локальные копии аккаунта");
        layout->addWidget(clear);
        QObject::connect(keep,&QCheckBox::clicked,page,[=,this](bool enabled){
            if(!selectChat(chat,title,enabled)){keep->setChecked(selected(chat));notice->setText("Не удалось изменить настройки");}
        });
        QObject::connect(view,&QPushButton::clicked,page,[=,this]{
            if(!prepare()){notice->setText("Хранилище недоступно");return;}
            view->hide();
            auto copies=new QTabWidget;
            auto all=new ChatArchiveWidget(&archive);
            all->setAccount(account);
            copies->addTab(all,"Чаты");
            auto deleted=new DeletedMessageWidget(&removed);
            deleted->setAccount(account);
            copies->addTab(deleted,"Удалённые");
            layout->addWidget(copies);
        });
        QObject::connect(clear,&QPushButton::clicked,page,[=,this]{
            auto confirm=new QMessageBox(QMessageBox::Question,"Mitaska","Удалить копии всех чатов этого аккаунта с ПК и прекратить сохранение?",QMessageBox::Yes|QMessageBox::No,page);
            confirm->setDefaultButton(QMessageBox::No);confirm->setAttribute(Qt::WA_DeleteOnClose);
            QObject::connect(confirm,&QMessageBox::finished,page,[=,this](int result){
                if(result!=QMessageBox::Yes)return;
                if(!prepare()||!prefs->set(SettingScope::Account,"archiveOptIn",QJsonObject{}).ok()) {
                    notice->setText("Не удалось отключить сохранение; копии не удалены");return;
                }
                // Attempt both independent cleanup operations and report partial failure.
                const auto removedOk=removed.clearAccount(account);
                const auto archivedOk=archive.clearAccount(account);
                ready=false;
                if(!removedOk || !archivedOk) {
                    keep->setChecked(false);
                    notice->setText("Сохранение отключено, но не все копии удалось удалить");return;
                }
                page->window()->close();
            });
            confirm->open();
        });
    }
};
}
