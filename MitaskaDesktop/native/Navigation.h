#pragma once
#include "../modules/SmartBookmarks.h"
#include "../modules/SmartFolders.h"
#include "../modules/AppearanceEngine.h"
#include "../extras/CommandPaletteWidget.h"
#include "../history/Rewind.h"
namespace MitaskaDesktop {
using namespace Mitaska;
struct Navigation final : ISmartBookmarkHost, IAppearanceHost {
    SettingsManager *settings;
    Rewind rewind;
    SmartBookmarkService marks;
    SmartFolderService folders;
    AppearanceService look;
    CommandRegistry commands;
    ChatSnapshot current;
    ReadingPoint point;
    QHash<QString,ReadingPoint> lastPoints, skipLeave;
    QString window;
    std::function<bool(quint64,qint64,bool)> jump;
    QPointer<QDialog> panel;
    explicit Navigation(SettingsManager *s):settings(s),marks(s),folders(s),look(s) {}
    void load() {
        marks.reload();look.reload();folders.reset(settings->accountId(),{});
        rewind.session(settings->accountId());
        lastPoints.clear();skipLeave.clear();
    }
    void visit(const QString &key,const ReadingPoint &next) {
        const auto previous=lastPoints.value(key);
        if(previous.chat!=next.chat && previous.message>0 && previous!=skipLeave.value(key))
            rewind.leave(key,previous);
        skipLeave.remove(key);
        lastPoints.insert(key,next);
        window=key;
        point=next;
    }
    void rememberJump() { skipLeave.insert(window,point); }
    BookmarkAvailability availability(const MessageReference &m) override {
        if(m.accountId!=settings->accountId() || !jump || !jump(m.peerId.toULongLong(),m.messageId,false))
            return BookmarkAvailability::TemporarilyUnavailable;
        return BookmarkAvailability::Available;
    }
    Result<void> showMessage(const MessageReference &m) override {
        if(jump && jump(m.peerId.toULongLong(),m.messageId,true)) return Result<void>::success();
        return Result<void>::failure(error(ErrorCode::Unavailable,"Missing"));
    }
    Result<void> showPreview(const AppearanceProfile &p) override {
        if(!panel) return Result<void>::failure(error(ErrorCode::State,"Closed"));
        panel->setStyleSheet(QString("QPushButton,QLineEdit,QComboBox {padding:%1px; border:1px solid #8297ad; border-radius:%2px;} QListWidget::item {padding:%1px;}").arg(p.density).arg(p.radius));
        return Result<void>::success();
    }
    Result<void> commitPreview(const AppearanceProfile &p) override { return showPreview(p); }
    void cancelPreview() override { if(panel) showPreview(look.current()); }
    void attach(QDialog *d,QTabWidget *tabs,QVBoxLayout *) {
        panel=d;
        if(AppearanceService::validate(look.current()).ok()) showPreview(look.current());
        if(jump) {
            auto page=new QWidget;
            auto v=new QVBoxLayout(page);
            tabs->addTab(page,"Навигация");
            auto status=new QLabel("Для закладки используется верхнее видимое сообщение.");
            status->setWordWrap(true);v->addWidget(status);
            auto row=new QHBoxLayout;
            v->addLayout(row);
            for(auto dir:{Rewind::Direction::Back,Rewind::Direction::Forward}) {
                auto b=new QPushButton(dir==Rewind::Direction::Back?"Назад":"Вперёд");
                row->addWidget(b);
                QObject::connect(b,&QPushButton::clicked,d,[=,this]{
                    auto dest=rewind.move(window,point,dir,[this](const ReadingPoint &p){
                        return jump(p.chat.toULongLong(),p.message,false);
                    });
                    if(!dest) {status->setText("Нет доступных переходов");return;}
                    if(jump(dest->chat.toULongLong(),dest->message,true)) { rememberJump(); d->close(); }
                });
            }
            auto tag=new QLineEdit;tag->setPlaceholderText("Тег закладки");v->addWidget(tag);
            auto add=new QPushButton("Добавить закладку");v->addWidget(add);
            auto list=new QListWidget;v->addWidget(list);
            auto fill=[this,list]{
                list->clear();
                for(auto &m:marks.list()){
                    auto item=new QListWidgetItem(m.tags.join(" · ")+"  #"+QString::number(m.reference.messageId),list);
                    item->setData(Qt::UserRole,m.id);
                }
            };
            fill();
            QObject::connect(add,&QPushButton::clicked,d,[=,this]{
                auto ok=marks.add({point.account,point.chat,{},point.message},"default",{tag->text().left(40)},this);
                status->setText(ok.ok()?"Закладка сохранена":"Сообщение недоступно или уже сохранено");
                fill();
            });
            QObject::connect(list,&QListWidget::itemActivated,d,[=,this](QListWidgetItem *i){
                if(marks.open(i->data(Qt::UserRole).toString(),this).ok()) d->close();
                else status->setText("Сообщение недоступно в локальной истории");
            });
            auto remove=new QPushButton("Удалить закладку");v->addWidget(remove);
            QObject::connect(remove,&QPushButton::clicked,d,[=,this]{
                if(auto i=list->currentItem()){marks.remove(i->data(Qt::UserRole).toString());fill();}
            });
            auto folder=new QComboBox;v->addWidget(folder);
            folder->addItem("Личные","builtin.private");
            folder->addItem("Непрочитанные","builtin.unread");
            folder->addItem("Упоминания","builtin.mentions");
            folder->addItem("Черновики","builtin.drafts");
            folder->addItem("Группы","builtin.groups");
            folder->addItem("Каналы","builtin.channels");
            folder->addItem("Боты","builtin.bots");
            auto chats=new QListWidget;v->addWidget(chats);
            auto update=[this,folder,chats]{
                chats->clear();
                for(auto &chat:folders.visibleChats(folder->currentData().toString())){
                    auto item=new QListWidgetItem(chat.title,chats);
                    item->setData(Qt::UserRole,chat.peerId);
                }
            };
            QObject::connect(folder,&QComboBox::currentIndexChanged,d,update);update();
            QObject::connect(chats,&QListWidget::itemActivated,d,[=,this](QListWidgetItem *i){
                if(jump(i->data(Qt::UserRole).toULongLong(),0,true)) d->close();
            });
        }
        auto style=new QWidget;
        auto form=new QFormLayout(style);
        tabs->addTab(style,"Вид панели");
        auto density=new QSpinBox;density->setRange(0,16);density->setValue(look.current().density);
        auto radius=new QSpinBox;radius->setRange(0,32);radius->setValue(look.current().radius);
        form->addRow("Отступы",density);form->addRow("Скругление кнопок",radius);
        auto apply=new QPushButton("Применить к панели");form->addRow(apply);
        QObject::connect(apply,&QPushButton::clicked,d,[=,this]{
            auto p=look.current();p.density=density->value();p.radius=radius->value();
            if(look.preview(p,this).ok() && look.commit(this).ok()) apply->setText("Сохранено");
            else apply->setText("Ошибка сохранения");
        });
    }
    void attachPalette(QDialog *d,QTabWidget *tabs,QVBoxLayout *layout) {
        commands.clearRegisteredCommands();
        for(int i=0;i<tabs->count();++i) {
            commands.registerCommand({QStringLiteral("mitaska.tab.")+tabs->tabText(i),tabs->tabText(i),"Mitaska",{}, {},
                [tabs,i]{tabs->setCurrentIndex(i);},{}});
        }
        auto palette=new CommandPaletteWidget(&commands,d);
        auto search=new QPushButton("Найти раздел   Ctrl+Shift+P");
        search->setShortcut(QKeySequence("Ctrl+Shift+P"));layout->addWidget(search);
        QObject::connect(search,&QPushButton::clicked,d,[=,this]{palette->openForAccount(settings->accountId());});
    }
};
}
