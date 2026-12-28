#pragma once
#include <QSaveFile>
#include <QFileDialog>
#include <QColorDialog>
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
        const auto prefs=settings->value(SettingScope::Account,"palettePreferences").toObject();
        auto favorites=prefs.value("favorites").toVariant().toStringList();
        auto recents=prefs.value("recents").toVariant().toStringList();
        favorites.removeIf([](const QString &id){return !id.startsWith("mitaska.tab.");});
        recents.removeIf([](const QString &id){return !id.startsWith("mitaska.tab.");});
        commands.restoreSavedPreferences(settings->accountId(),favorites,recents);
    }
    void visit(const QString &key,const ReadingPoint &next,bool makeCurrent=true) {
        const auto previous=lastPoints.value(key);
        if(previous.chat!=next.chat) {
            // A native chat transition can notify twice (source anchor then target).
            // Suppress a deliberate rewind's leave only for its source chat.
            if(!previous.chat.isEmpty() && previous.chat!=skipLeave.value(key).chat)
                rewind.leave(key,previous);
            skipLeave.remove(key);
        }
        lastPoints.insert(key,next);
        if(makeCurrent){window=key;point=next;}
    }
    void closeWindow(const QString &key) {
        rewind.close(key);lastPoints.remove(key);skipLeave.remove(key);
        if(window==key) {window.clear();point={};jump={};current={};}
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
        auto palette=QApplication::palette();
        if (p.scheme=="light" || p.scheme=="dark" || p.scheme=="custom") {
            const bool dark=p.scheme=="dark";
            const auto shade=[&](const char *key,const QColor &fallback) {
                if (p.scheme!="custom") return fallback;
                const QColor candidate(p.colors.value(QLatin1String(key)).toString());
                return candidate.isValid()?candidate:fallback;
            };
            const auto background=shade("background",dark?QColor("#20252c"):QColor("#f7f8fa"));
            const auto foreground=shade("text",dark?QColor("#f4f5f7"):QColor("#171b22"));
            const auto accent=shade("accent",QColor("#2878b5"));
            palette.setColor(QPalette::Window,background);
            palette.setColor(QPalette::WindowText,foreground);
            palette.setColor(QPalette::Base,background);
            palette.setColor(QPalette::AlternateBase,background);
            palette.setColor(QPalette::Text,foreground);
            palette.setColor(QPalette::Button,background);
            palette.setColor(QPalette::ButtonText,foreground);
            palette.setColor(QPalette::Highlight,accent);
            palette.setColor(QPalette::HighlightedText,Qt::white);
        }
        auto css=QString("QPushButton,QLineEdit,QComboBox {padding:%1px; border:1px solid #8297ad; border-radius:%2px;} QListWidget::item {padding:%1px;}").arg(p.density).arg(p.radius);
        if(p.scheme!="system") {
            // Telegram's global stylesheet can override inherited palette roles
            // on real widgets. Scope explicit colors to this dialog only.
            const auto bg=palette.color(QPalette::Window).name();
            const auto fg=palette.color(QPalette::WindowText).name();
            const auto hl=palette.color(QPalette::Highlight).name();
            css+=QString(
                "QDialog {background-color:%1;color:%2;}"
                "QLabel,QCheckBox,QGroupBox {color:%2;}"
                "QPushButton,QLineEdit,QComboBox,QSpinBox,QTextEdit,QPlainTextEdit,QListWidget,QAbstractItemView {color:%2;background-color:%1;selection-background-color:%3;selection-color:white;}"
                "QTabBar::tab {background-color:%1;color:%2;border:1px solid #8297ad;}"
                "QTabBar::tab:selected {border-bottom:2px solid %3;}"
            ).arg(bg,fg,hl);
        }
        panel->setStyleSheet(css);
        panel->ensurePolished();
        panel->setPalette(palette);
        panel->setAutoFillBackground(true);
        auto font=QApplication::font();
        if (font.pointSizeF()>0) font.setPointSizeF(font.pointSizeF()*p.fontScale/100.0);
        else if (font.pixelSize()>0) font.setPixelSize(qMax(1,font.pixelSize()*p.fontScale/100));
        panel->setFont(font);
        if (auto l=panel->layout()) {
            l->setSpacing(p.spacing);
            l->setContentsMargins(p.margins,p.margins,p.margins,p.margins);
        }
        return Result<void>::success();
    }
    Result<void> commitPreview(const AppearanceProfile &p) override { return showPreview(p); }
    void cancelPreview() override { if(panel) showPreview(look.current()); }
    void attach(QDialog *d,QTabWidget *tabs,QVBoxLayout *,std::function<void()> openNativeAppearance={}) {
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
                    const auto priorTrail=rewind;
                    auto dest=rewind.move(window,point,dir,[this](const ReadingPoint &p){
                        return jump(p.chat.toULongLong(),p.message,false);
                    });
                    if(!dest) {status->setText("Нет доступных переходов");return;}
                    const auto priorSkip=skipLeave;
                    const auto guarded=QPointer<QDialog>(d);
                    rememberJump();
                    if(jump(dest->chat.toULongLong(),dest->message,true)) {
                        if(guarded) guarded->close();
                    } else {
                        rewind=priorTrail;skipLeave=priorSkip;
                        if(guarded) status->setText("Не удалось перейти; история сохранена");
                    }
                });
            }
            auto tag=new QLineEdit;tag->setPlaceholderText("Теги закладки через запятую");v->addWidget(tag);
            tag->setObjectName("bookmark-tags");tag->setMaxLength(500);
            auto add=new QPushButton("Добавить закладку");v->addWidget(add);
            auto search=new QLineEdit;search->setObjectName("bookmark-search");
            search->setPlaceholderText("Поиск по тегам");v->addWidget(search);
            auto list=new QListWidget;list->setObjectName("bookmark-list");v->addWidget(list);
            auto fill=[this,list,search]{
                list->clear();
                for(auto &m:marks.list(search->text().trimmed())){
                    auto item=new QListWidgetItem(m.tags.join(" · ")+"  #"+QString::number(m.reference.messageId),list);
                    item->setData(Qt::UserRole,m.id);
                }
            };
            fill();
            QObject::connect(search,&QLineEdit::textChanged,d,fill);
            QObject::connect(add,&QPushButton::clicked,d,[=,this]{
                QStringList tags;
                for(const auto &raw:tag->text().split(QLatin1Char(','),Qt::SkipEmptyParts)) {
                    const auto value=raw.trimmed();
                    if(!value.isEmpty() && !tags.contains(value,Qt::CaseInsensitive)) tags.append(value);
                }
                auto ok=marks.add({point.account,point.chat,{},point.message},"default",tags,this);
                if(ok.ok()) {
                    tag->clear();search->clear();status->setText("Закладка сохранена");
                } else status->setText(ok.error().message);
                fill();
            });
            auto openMark=[=,this](QListWidgetItem *i){
                if(!i) return;
                const auto guarded=QPointer<QDialog>(d);
                if(marks.open(i->data(Qt::UserRole).toString(),this).ok()) {
                    if(guarded) guarded->close();
                } else if(guarded) {
                    status->setText("Сообщение недоступно в локальной истории");
                    fill();
                }
            };
            QObject::connect(list,&QListWidget::itemActivated,d,openMark);
            auto openButton=new QPushButton("Открыть закладку");v->addWidget(openButton);
            QObject::connect(openButton,&QPushButton::clicked,d,[=]{openMark(list->currentItem());});
            auto remove=new QPushButton("Удалить закладку");v->addWidget(remove);
            QObject::connect(remove,&QPushButton::clicked,d,[=,this]{
                if(auto i=list->currentItem()){
                    const auto removed=marks.remove(i->data(Qt::UserRole).toString());
                    status->setText(removed.ok()?"Закладка удалена":"Не удалось удалить закладку");
                    fill();
                }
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
        if(openNativeAppearance) {
            auto native=new QPushButton("Темы и оформление всего Telegram");
            form->addRow(native);
            QObject::connect(native,&QPushButton::clicked,d,[d,fn=std::move(openNativeAppearance)]{d->close();fn();});
        }
        auto scheme=new QComboBox;
        for (auto pair:{qMakePair(QString("Системная"),QString("system")),
                qMakePair(QString("Светлая"),QString("light")),
                qMakePair(QString("Тёмная"),QString("dark")),
                qMakePair(QString("Пользовательская"),QString("custom"))})
            scheme->addItem(pair.first,pair.second);
        scheme->setObjectName("panel-scheme");
        auto density=new QSpinBox;density->setObjectName("panel-density");density->setRange(0,32);
        auto radius=new QSpinBox;radius->setRange(0,32);
        auto fontScale=new QSpinBox;fontScale->setRange(75,150);fontScale->setSuffix("%");
        auto spacing=new QSpinBox;spacing->setRange(0,32);
        auto margins=new QSpinBox;margins->setRange(0,64);
        auto draft=std::make_shared<AppearanceProfile>(look.current());
        auto sync=[=](const AppearanceProfile &p){
            *draft=p;
            scheme->setCurrentIndex(qMax(0,scheme->findData(p.scheme)));
            density->setValue(p.density);radius->setValue(p.radius);
            fontScale->setValue(p.fontScale);spacing->setValue(p.spacing);margins->setValue(p.margins);
        };
        sync(look.current());
        form->addRow("Тема",scheme);
        form->addRow("Отступы",density);form->addRow("Скругление кнопок",radius);
        form->addRow("Масштаб шрифта",fontScale);form->addRow("Интервал",spacing);form->addRow("Поля панели",margins);
        for (const auto &entry:{qMakePair(QString("Фон"),QString("background")),
                qMakePair(QString("Текст"),QString("text")),
                qMakePair(QString("Акцент"),QString("accent"))}) {
            auto choice=new QPushButton(entry.first);
            form->addRow("Цвет",choice);
            QObject::connect(choice,&QPushButton::clicked,d,[=]{
                const QColor prior(draft->colors.value(entry.second).toString());
                const auto chosen=QColorDialog::getColor(prior.isValid()?prior:QColor("#2878b5"),d,entry.first);
                if (!chosen.isValid()) return;
                draft->colors.insert(entry.second,chosen.name());
                scheme->setCurrentIndex(scheme->findData("custom"));
            });
        }
        auto profile=[=] {
            auto p=*draft;
            p.scheme=scheme->currentData().toString();p.density=density->value();p.radius=radius->value();
            p.fontScale=fontScale->value();p.spacing=spacing->value();p.margins=margins->value();
            return p;
        };
        auto status=new QLabel;status->setWordWrap(true);form->addRow(status);
        auto preview=new QPushButton("Предпросмотр");form->addRow(preview);
        auto apply=new QPushButton("Применить к панели");form->addRow(apply);
        auto cancel=new QPushButton("Отменить предпросмотр");form->addRow(cancel);
        QObject::connect(preview,&QPushButton::clicked,d,[=,this]{
            status->setText(look.preview(profile(),this).ok()?"Предпросмотр":"Ошибка предпросмотра");
        });
        QObject::connect(apply,&QPushButton::clicked,d,[=,this]{
            if(look.preview(profile(),this).ok() && look.commit(this).ok()) {
                sync(look.current());status->setText("Сохранено");
            } else status->setText("Ошибка сохранения");
        });
        QObject::connect(cancel,&QPushButton::clicked,d,[=,this]{
            look.cancel(this);sync(look.current());status->setText("Восстановлено сохранённое оформление");
        });
        auto importTheme=new QPushButton("Импорт темы…");form->addRow(importTheme);
        QObject::connect(importTheme,&QPushButton::clicked,d,[=,this]{
            const auto path=QFileDialog::getOpenFileName(d,"Импорт темы",{}, "Mitaska theme (*.json)");
            if(path.isEmpty())return;
            QFile file(path);
            if(!file.open(QIODevice::ReadOnly) || file.size()>256*1024) {
                status->setText("Файл недоступен или слишком большой");return;
            }
            const auto imported=look.importTheme(file.readAll());
            if(!imported.ok() || !look.preview(imported.value(),this).ok()){
                status->setText("Неверный формат темы");return;
            }
            sync(imported.value());status->setText("Тема открыта в предпросмотре. Примените, чтобы сохранить.");
        });
        auto exportTheme=new QPushButton("Экспорт темы…");form->addRow(exportTheme);
        QObject::connect(exportTheme,&QPushButton::clicked,d,[=,this]{
            const auto path=QFileDialog::getSaveFileName(d,"Экспорт сохранённой темы","mitaska-theme.json","Mitaska theme (*.json)");
            if(path.isEmpty())return;
            const auto data=look.exportTheme();
            QSaveFile file(path);
            if(!data.ok() || !file.open(QIODevice::WriteOnly) ||
                file.write(data.value())!=data.value().size() || !file.commit()) {
                status->setText("Не удалось экспортировать тему");return;
            }
            status->setText("Тема экспортирована");
        });
        QObject::connect(d,&QObject::destroyed,[this]{look.cancel(nullptr);});
    }
    void attachPalette(QDialog *d,QTabWidget *tabs,QVBoxLayout *layout) {
        commands.clearRegisteredCommands();
        for(int i=0;i<tabs->count();++i) {
            const auto guarded=QPointer<QTabWidget>(tabs);
            commands.registerCommand({QStringLiteral("mitaska.tab.")+tabs->tabText(i),tabs->tabText(i),"Mitaska",{}, {},
                [guarded,i]{if(guarded)guarded->setCurrentIndex(i);},[guarded]{return !guarded.isNull();}});
        }
        auto palette=new CommandPaletteWidget(&commands,d);
        QObject::connect(palette,&CommandPaletteWidget::preferencesChanged,d,[this,palette]{
            const auto account=settings->accountId();
            const auto saved=settings->set(SettingScope::Account,"palettePreferences",QJsonObject{
                {"favorites",QJsonArray::fromStringList(commands.savedFavorites(account))},
                {"recents",QJsonArray::fromStringList(commands.recents(account))}
            });
            if(!saved.ok()) emit palette->commandError(QStringLiteral("Не удалось сохранить избранное"));
        });
        auto search=new QPushButton("Найти раздел   Ctrl+Shift+P");
        search->setShortcut(QKeySequence("Ctrl+Shift+P"));layout->addWidget(search);
        QObject::connect(search,&QPushButton::clicked,d,[=,this]{palette->openForAccount(settings->accountId());});
    }
};
}
