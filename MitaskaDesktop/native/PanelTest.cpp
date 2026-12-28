// Test the production controller with memory-only persistence.
#include "../modules/MitaskaCore.h"
#include "Storage.h"
#include "PanelShortcut.h"
#include "DraftGuard.h"
#include "../modules/DownloadManager.h"
namespace MitaskaDesktop {
struct QueueTestHost final:IDownloadHost {
    NativeDownloadCapabilities capabilities() const override{return {false,false,true,false,1};}
    QList<NativeDownload> activeDownloads(const QString &)override{return {};}
    Result<QString> start(const DownloadRequest &request)override{return Result<QString>::success(request.mediaReference);}
    Result<void> pause(const QString &)override{return Result<void>::failure(error(ErrorCode::Unavailable,"unsupported"));}
    Result<void> resume(const QString &)override{return Result<void>::failure(error(ErrorCode::Unavailable,"unsupported"));}
    Result<void> cancel(const QString &)override{return Result<void>::success();}
    Result<void> setSpeedLimit(int)override{return Result<void>::failure(error(ErrorCode::Unavailable,"unsupported"));}
};
struct Memory final : ISettingsStorage {
    inline static QHash<QString,QByteArray> data;
    Result<QByteArray> read(const QString &k) override {
        if(!data.contains(k)) return Result<QByteArray>::failure(error(ErrorCode::NotFound,"Missing"));
        return Result<QByteArray>::success(data.value(k));
    }
    Result<void> write(const QString &k,const QByteArray &b) override { data[k]=b;return Result<void>::success(); }
    Result<void> remove(const QString &k) override { data.remove(k);return Result<void>::success(); }
};
}
#define MITASKA_PANEL_TEST
#include "Desktop.cpp"
using namespace MitaskaDesktop;
#define VERIFY(x) do{if(!(x)){qWarning("Failed at %d",__LINE__);return 1;}}while(false)
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    struct Cleanup { ~Cleanup(){ syncAccounts({}); } } cleanup;
    const auto panelMods=Qt::ControlModifier | Qt::AltModifier;
    VERIFY(matchesPanelShortcut(Qt::Key_M,panelMods));
    VERIFY(matchesPanelShortcut(0x042C,panelMods,0x4d)); // RU keyboard on Windows.
    VERIFY(matchesPanelShortcut(0x042C,panelMods)); // No native VK metadata.
    VERIFY(!matchesPanelShortcut(0x042C,Qt::NoModifier));
    VERIFY(!matchesPanelShortcut(0x042C,panelMods,0x4e));
    const QKeyEvent russianShortcut(QEvent::KeyPress,0x042C,panelMods);
    VERIFY(isPanelShortcut(&russianShortcut));
    VERIFY(!matchesPanelShortcut(Qt::Key_M,Qt::ControlModifier));
    VERIFY(!matchesPanelShortcut(Qt::Key_M,Qt::AltModifier));
    VERIFY(!matchesPanelShortcut(Qt::Key_M,panelMods | Qt::ShiftModifier));
    VERIFY(!matchesPanelShortcut(Qt::Key_N,panelMods));
    const QKeyEvent shortcut(QEvent::KeyPress,Qt::Key_M,panelMods);
    VERIFY(isPanelShortcut(&shortcut));
    QPlainTextEdit composer;
    composer.setPlainText("abc XYZ");
    auto cursor=composer.textCursor();cursor.setPosition(3);composer.setTextCursor(cursor);
    const DraftGuard draft(composer.textCursor());
    VERIFY(draft.matches(composer.textCursor()));
    QPlainTextEdit another;
    another.setPlainText("abc XYZ");
    auto different=another.textCursor();different.setPosition(3);another.setTextCursor(different);
    VERIFY(!draft.matches(another.textCursor()));
    cursor.setPosition(2);composer.setTextCursor(cursor);
    VERIFY(!draft.matches(composer.textCursor()));
    cursor.setPosition(3);composer.setTextCursor(cursor);
    VERIFY(draft.matches(composer.textCursor()));
    auto temporary=std::make_unique<QTextDocument>();
    const DraftGuard destroyed{QTextCursor(temporary.get())};
    temporary.reset();
    VERIFY(!destroyed.matches(composer.textCursor()));
    syncAccounts({123});
    auto runtime=runtimeFor(123);
    VERIFY(runtime);
    const auto categoryId=runtime->replies.addCategory("QA category");
    VERIFY(categoryId.ok());
    QString inserted;
    navigate(123,1,42,"contact",0,5,[](quint64,qint64,bool){return true;});
    updateFolders(123,{{42,"contact",0,false,false,true,true,true,false,10},
        {43,"group",1,true,true,false,false,false,true,5},
        {44,"bot",3,false,false,false,true,false,false,9}});
    VERIFY(runtime->navigation.folders.count("builtin.private")==1);
    VERIFY(runtime->navigation.folders.count("builtin.unread")==2);
    VERIFY(runtime->navigation.folders.count("builtin.mentions")==1);
    VERIFY(runtime->navigation.folders.count("builtin.drafts")==1);
    updateFolders(123,{{42,"contact",0,false,false,true,true,true,false,10}},42,true);
    VERIFY(runtime->navigation.folders.count("builtin.drafts")==1);
    updateFolders(123,{{42,"contact",0,false,false,true,true,true,true,10}},42,false);
    VERIFY(runtime->navigation.folders.count("builtin.drafts")==0);
    // Restore the original snapshot for subsequent assertions.
    updateFolders(123,{{42,"contact",0,false,false,true,true,true,false,10},
        {43,"group",1,true,true,false,false,false,true,5},
        {44,"bot",3,false,false,false,true,false,false,9}});
    updateFolders(124,{{999,"foreign",0,false,false,false,true,false,false,1}});
    VERIFY(runtime->navigation.folders.count("builtin.private")==1);
    MitaskaDesktop::open(123,42,[&](QString s){
        if (!draft.matches(composer.textCursor())) return;
        inserted=s;
        auto where=composer.textCursor();where.insertText(s);
        composer.setTextCursor(where);
    });
    QPointer<QDialog> dialog=runtime->panel;
    VERIFY(dialog);
    auto tabs=dialog->findChild<QTabWidget*>();
    VERIFY(tabs && tabs->count()==6);
    VERIFY(runtime->navigation.commands.search("123","").size()==tabs->count());
    VERIFY(!runtime->navigation.commands.search("123","Фокус").isEmpty());
    VERIFY(!runtime->navigation.commands.search("123","Архив").isEmpty());
    auto click=[&](QString title){
        for(auto button:dialog->findChildren<QPushButton*>())
            if(button->text()==title){button->click();return true;}
        return false;
    };

    VERIFY(click("Отключить уведомления на 25 минут"));
    VERIFY(inFocus(123) && !inFocus(124));
    const auto stamp=QDateTime::currentSecsSinceEpoch();
    receiveText(123,42,1,"sample","not enabled",stamp,false);
    VERIFY(!runtime->local.ready);
    VERIFY(runtime->local.selectChat("42","sample",true));
    receiveText(123,42,2,"sample","saved",stamp,false);
    receiveText(123,43,3,"other","ignored",stamp,false);
    deleted(123,42,2);
    VERIFY(runtime->local.archive.messages("123","42").size()==1);
    VERIFY(runtime->local.removed.deletedMessages("123").size()==1);
    const auto inlineRows=inlineDeletedCopies(123,42);
    VERIFY(inlineRows.size()==1 && inlineRows.first().originalId==2 && inlineRows.first().sent==stamp);
    VERIFY(inlineRows.first().text=="saved" && !inlineRows.first().outgoing);
    VERIFY(inlineDeletedCopies(123,43).isEmpty() && inlineDeletedCopies(124,42).isEmpty());
    const auto beforeInline=inlineDeletedRevision(123,42);
    VERIFY(runtime->local.selectChat("42","sample",false));
    VERIFY(inlineDeletedCopies(123,42).isEmpty() && inlineDeletedRevision(123,42)!=beforeInline);
    VERIFY(runtime->local.selectChat("42","sample",true));
    VERIFY(inlineDeletedCopies(123,42).size()==1);
    ArchivedAttachment voice{ArchivedAttachment::Kind::Voice,1500,0,0,QByteArray("OggS-test")};
    receiveAttachment(124,42,4,"sample",{},stamp,true,voice);
    receiveAttachment(123,43,4,"other",{},stamp,true,voice);
    receiveAttachment(123,42,4,"sample",{},stamp,true,voice);
    deleted(123,42,4);
    voice.bytes.clear();
    receiveAttachment(123,42,5,"sample",{},stamp,false,voice);
    deleted(123,42,5);
    const auto mediaRows=inlineDeletedCopies(123,42);
    VERIFY(mediaRows.size()==3);
    bool playable=false,missing=false;
    for(const auto &row:mediaRows) {
        if(row.originalId==4)playable=row.outgoing && row.text.isEmpty() && row.attachment.playable();
        if(row.originalId==5)missing=!row.outgoing && row.text.contains("файл не сохранён") && !row.attachment.playable();
    }
    VERIFY(playable && missing);
    VERIFY(inlineDeletedCopies(123,43).isEmpty() && inlineDeletedCopies(124,42).isEmpty());

    auto bookmarkTags=dialog->findChild<QLineEdit*>("bookmark-tags");
    auto bookmarkSearch=dialog->findChild<QLineEdit*>("bookmark-search");
    auto bookmarkList=dialog->findChild<QListWidget*>("bookmark-list");
    VERIFY(bookmarkTags && bookmarkSearch && bookmarkList);
    bookmarkTags->setText("first, SECOND, first");
    VERIFY(click("Добавить закладку"));
    VERIFY(runtime->navigation.marks.list().size()==1);
    VERIFY(runtime->navigation.marks.list().constFirst().tags.size()==2);
    bookmarkSearch->setText("second");VERIFY(bookmarkList->count()==1);
    bookmarkSearch->setText("absent");VERIFY(bookmarkList->count()==0);
    bookmarkSearch->clear();VERIFY(bookmarkList->count()==1);
    auto scheme=dialog->findChild<QComboBox*>("panel-scheme");
    auto density=dialog->findChild<QSpinBox*>("panel-density");
    VERIFY(scheme && density);
    const auto initialLook=runtime->navigation.look.current();
    scheme->setCurrentIndex(scheme->findData("dark"));
    density->setValue(12);
    VERIFY(click("Предпросмотр"));
    qInfo()<<"Preview window color"<<dialog->palette().color(QPalette::Window).name();
    VERIFY(dialog->palette().color(QPalette::Window).name()==QStringLiteral("#20252c"));
    VERIFY(dialog->styleSheet().contains("QLabel,QCheckBox,QGroupBox {color:#f4f5f7;}"));
    VERIFY(dialog->styleSheet().contains("color:#f4f5f7;background-color:#20252c"));
    VERIFY(dialog->styleSheet().contains("QTabBar::tab {background-color:#20252c;color:#f4f5f7;"));
    VERIFY(click("Отменить предпросмотр"));
    VERIFY(runtime->navigation.look.current().scheme==initialLook.scheme);
    scheme->setCurrentIndex(scheme->findData("dark"));
    density->setValue(12);
    VERIFY(click("Применить к панели"));
    VERIFY(runtime->navigation.look.current().scheme=="dark" && runtime->navigation.look.current().density==12);
    VERIFY(runtime->navigation.folders.count("builtin.private")==1);
    VERIFY(click("Новая папка"));
    auto customName=dialog->findChild<QLineEdit*>("smart-folder-name");
    VERIFY(customName);customName->setText("QA folder");
    auto folderButtons=dialog->findChild<QDialogButtonBox*>();
    VERIFY(folderButtons && folderButtons->button(QDialogButtonBox::Save));
    folderButtons->button(QDialogButtonBox::Save)->click();
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    auto folderSelector=dialog->findChild<QComboBox*>("smart-folder-selector");
    VERIFY(folderSelector && folderSelector->currentText().startsWith("QA folder"));
    const auto customFolderId=folderSelector->currentData().toString();
    VERIFY(customFolderId.startsWith("custom.") && runtime->navigation.folders.count(customFolderId)==3);
    auto boxes=dialog->findChildren<QCheckBox*>();
    VERIFY(boxes.size()==3);
    for(auto box:boxes) VERIFY(!box->isChecked());
    for(auto box:boxes) if(box->text().startsWith("Показывать")) box->setChecked(true);
    VERIFY(click("Применить"));
    observe(123,42,Action::Typing);observe(123,42,Action::Cancel);
    observe(123,42,Action::Voice);observe(123,42,Action::VoiceReceived);
    VERIFY(runtime->activity.history()->events("123","42").size()==1);
    VERIFY(runtime->recording.history()->events("123","42").size()==1);
    observe(124,42,Action::Typing);observe(124,42,Action::Cancel);
    VERIFY(runtime->activity.history()->events("123","42").size()==1);
    for(auto box:boxes) if(box->text().startsWith("Показывать")) box->setChecked(false);
    VERIFY(click("Применить"));
    VERIFY(runtime->activity.history()->events("123","42").isEmpty());
    VERIFY(runtime->recording.history()->events("123","42").isEmpty());
    observe(123,42,Action::Voice);observe(123,42,Action::Cancel);
    VERIFY(runtime->recording.history()->events("123","42").isEmpty());
    for(auto edit:dialog->findChildren<QLineEdit*>())
        if(edit->placeholderText()=="Название") edit->setText("test");
    auto alias=dialog->findChild<QLineEdit*>("quick-reply-alias");
    auto category=dialog->findChild<QComboBox*>("quick-reply-category");
    auto filter=dialog->findChild<QComboBox*>("quick-reply-filter");
    VERIFY(alias && category && filter);
    alias->setText("/qa");
    category->setCurrentIndex(category->findData(categoryId.value()));
    dialog->findChild<QPlainTextEdit*>()->setPlainText("你好, привет");
    VERIFY(click("Сохранить"));
    auto list=dialog->findChild<QListWidget*>("quick-reply-list");
    VERIFY(list && list->count()==1);
    list->setCurrentRow(0);
    auto name=dialog->findChild<QLineEdit*>("quick-reply-name");
    auto body=dialog->findChild<QPlainTextEdit*>("quick-reply-body");
    VERIFY(name && body && name->text()=="test" && body->toPlainText()=="你好, привет");
    VERIFY(alias->text()=="/qa" && category->currentData().toString()==categoryId.value());
    VERIFY(runtime->replies.search("/qa",categoryId.value()).size()==1);
    filter->setCurrentIndex(filter->findData("general"));
    VERIFY(list->count()==0);
    filter->setCurrentIndex(filter->findData(categoryId.value()));
    VERIFY(list->count()==1);
    list->setCurrentRow(0);
    name->setText("edited");
    body->setPlainText("Изменено {date}");
    VERIFY(click("Сохранить") && list->count()==1);
    list->setCurrentRow(0);
    VERIFY(name->text()=="edited" && body->toPlainText()=="Изменено {date}");
    VERIFY(click("Удалить") && list->count()==0);
    VERIFY(click("Восстановить") && list->count()==1);
    list->setCurrentRow(0);
    VERIFY(click("Новый") && name->text().isEmpty() && body->toPlainText().isEmpty());
    list->setCurrentRow(0);
    VERIFY(body->toPlainText()=="Изменено {date}");
    VERIFY(click("Вставить") && inserted.startsWith("Изменено ") && !inserted.contains("{date}"));
    VERIFY(composer.toPlainText()=="abc"+inserted+" XYZ");
    VERIFY(!draft.matches(composer.textCursor()));
    syncAccounts({});
    VERIFY(!dialog && !runtimeFor(123));
    syncAccounts({124});
    VERIFY(runtimeFor(124) && runtimeFor(124)->replies.search("").isEmpty());
    syncAccounts({123});
    runtime=runtimeFor(123);
    VERIFY(runtime && runtime->replies.search("").size()==1);
    VERIFY(runtime->navigation.folders.folders().size()==9);
    VERIFY(runtime->navigation.folders.removeFolder(customFolderId).ok());
    VERIFY(runtime->navigation.look.current().scheme=="dark" && runtime->navigation.look.current().density==12);
    VERIFY(runtime->local.archive.messages("123","42").size()==1);
    VERIFY(!inFocus(123));
    VERIFY(runtime->activity.history()->events("123","42").isEmpty());
    MitaskaDesktop::open(123);
    dialog=runtime->panel;
    VERIFY(dialog);
    tabs=dialog->findChild<QTabWidget*>();
    VERIFY(tabs && tabs->count()==4);
    VERIFY(runtime->navigation.commands.search("123","").size()==4);
    auto palette=dialog->findChild<CommandPaletteWidget*>();
    VERIFY(palette);
    palette->openForAccount("123");
    auto resultList=palette->findChild<QListWidget*>();
    VERIFY(resultList);
    for (int i=0;i<resultList->count();++i) {
        if (resultList->item(i)->data(Qt::UserRole).toString()=="mitaska.tab.Фокус")
            resultList->setCurrentRow(i);
    }
    QKeyEvent favoriteKey(QEvent::KeyPress,Qt::Key_F2,Qt::NoModifier);
    QCoreApplication::sendEvent(resultList,&favoriteKey);
    VERIFY(runtime->navigation.commands.isFavorite("123","mitaska.tab.Фокус"));
    palette->close();
    MitaskaDesktop::closePanel(123);
    VERIFY(!dialog && !runtime->panel);
    navigate(123,1,42,"contact",0,5,[](quint64,qint64,bool){return true;});
    MitaskaDesktop::open(123,42,{},true);
    dialog=runtime->panel;
    VERIFY(dialog && dialog->findChild<QTabWidget*>()->count()==6);
    VERIFY(runtime->navigation.commands.isFavorite("123","mitaska.tab.Фокус"));
    MitaskaDesktop::closePanel(123);
    VERIFY(!dialog);
    auto &nav=runtime->navigation;
    const ReadingPoint one{"123","10",{},100,0},two{"123","20",{},200,0},other{"123","30",{},300,0};
    nav.visit("window-A",one);
    nav.visit("window-B",other);
    nav.visit("window-A",two);
    const auto available=[](const ReadingPoint&){return true;};
    using D=Rewind::Direction;
    VERIFY(nav.rewind.move("window-A",two,D::Back,available)==one);
    nav.rememberJump();nav.visit("window-A",one);
    VERIFY(nav.rewind.move("window-A",one,D::Forward,available)==two);
    VERIFY(!nav.rewind.move("window-B",other,D::Back,available));
    // Native navigation (without opening the Mitaska panel) keeps independent trails.
    recordVisit(123,900,20,0);recordVisit(123,901,99,1);recordVisit(123,900,21,5);
    const auto before=nav.point;
    recordVisit(123,901,98,2);VERIFY(nav.point==before);
    const ReadingPoint nativeCurrent{"123","21",{},5,0},nativeOld{"123","20",{},0,0};
    VERIFY(nav.rewind.move("900",nativeCurrent,D::Back,available)==nativeOld);
    closeWindow(123,900);VERIFY(!nav.rewind.move("900",nativeOld,D::Forward,available));
    syncAccounts({});
    VERIFY(!runtimeFor(123));
    syncAccounts({123});
    runtime=runtimeFor(123);
    VERIFY(runtime && runtime->navigation.commands.savedFavorites("123").contains("mitaska.tab.Фокус"));
    bool jumpSucceeds=false;
    int attempts=0;
    auto fakeJump=[&](quint64 raw,qint64 msg,bool go) {
        if(!go) return raw!=0;
        ++attempts;
        return jumpSucceeds && raw==10 && msg==100;
    };
    navigate(123,2,10,"first",0,100,fakeJump);
    navigate(123,2,20,"second",0,200,fakeJump);
    MitaskaDesktop::open(123,20,{},true);
    dialog=runtime->panel;VERIFY(dialog);
    VERIFY(click("Назад") && attempts==1 && dialog);
    jumpSucceeds=true;
    VERIFY(click("Назад") && attempts==2);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    VERIFY(!dialog);
    bool bookmarkJumped=false;
    navigate(123,1,42,"contact",0,5,[&](quint64 raw,qint64 msg,bool go){
        if(go) bookmarkJumped=raw==42 && msg==5;
        return raw==42 && msg==5;
    });
    MitaskaDesktop::open(123,42,{},true);
    dialog=runtime->panel;VERIFY(dialog);
    bookmarkList=dialog->findChild<QListWidget*>("bookmark-list");
    VERIFY(bookmarkList && bookmarkList->count()==1);
    bookmarkList->setCurrentRow(0);
    VERIFY(click("Открыть закладку") && bookmarkJumped);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    VERIFY(!dialog);
    // Two simultaneously signed-in accounts, including same peer identifiers:
    // switching the active/main window must not destroy the other runtime.
    syncAccounts({123,124});
    auto second=runtimeFor(124);
    VERIFY(runtime==runtimeFor(123) && second && second!=runtime);
    VERIFY(second->navigation.commands.savedFavorites("124").isEmpty());
    VERIFY(second->replies.search("").isEmpty());
    navigate(123,1,42,"first account",0,5,[](quint64,qint64,bool){return true;});
    navigate(124,2,42,"second account",0,6,[](quint64,qint64,bool){return true;});
    bool firstApplied=false,secondApplied=false;
    bool draftReplaced=false;
    tools(123,{},[]{},[&](bool enabled){firstApplied=enabled;return true;},
        [](QObject*,DraftResult done){done("synthetic translation",{});},
        [&](QString text){draftReplaced=(text=="synthetic translation");return draftReplaced;});
    tools(124,{},[]{},[&](bool enabled){secondApplied=enabled;return true;});
    MitaskaDesktop::open(123,42,[](QString){},true);
    MitaskaDesktop::open(124,42,{},true);
    auto firstPanel=runtime->panel;
    auto secondPanel=second->panel;
    VERIFY(firstPanel && secondPanel && firstPanel!=secondPanel);
    auto firstTranslate=firstPanel->findChild<QCheckBox*>("auto-translation");
    auto secondTranslate=secondPanel->findChild<QCheckBox*>("auto-translation");
    VERIFY(firstTranslate && secondTranslate && !firstTranslate->isChecked() && !secondTranslate->isChecked());
    firstTranslate->click();
    VERIFY(firstApplied && !secondApplied && autoTranslationEnabled(123,42) && !autoTranslationEnabled(124,42));
    auto draftRequest=firstPanel->findChild<QPushButton*>("draft-translate-request");
    auto draftPreview=firstPanel->findChild<QPlainTextEdit*>("draft-translate-preview");
    auto draftReplace=firstPanel->findChild<QPushButton*>("draft-translate-replace");
    VERIFY(draftRequest && draftPreview && draftReplace && !draftReplace->isEnabled());
    draftRequest->click();
    VERIFY(draftPreview->toPlainText()=="synthetic translation" && draftReplace->isEnabled() && !draftReplaced);
    draftReplace->click();VERIFY(draftReplaced && !draftReplace->isEnabled());
    // Opt in per account and verify observed events never cross accounts.
    runtime->prefs.insert("42",QJsonObject{{"typing",true},{"recording",true}});
    runtime->apply("42");
    second->prefs.insert("42",QJsonObject{{"typing",true},{"recording",true}});
    second->apply("42");
    observe(124,42,Action::Typing);observe(124,42,Action::Cancel);
    VERIFY(second->activity.history()->events("124","42").size()==1);
    VERIFY(runtime->activity.history()->events("123","42").isEmpty());
    VERIFY(second->local.selectChat("42","second",true));
    receiveText(124,42,22,"second","second synthetic",stamp,false);
    deleted(124,42,22);
    VERIFY(second->local.archive.messages("124","42").size()==1);
    VERIFY(second->local.removed.deletedMessages("124").size()==1);
    VERIFY(runtime->local.archive.messages("123","42").size()==1);
    syncAccounts({124,123});
    VERIFY(runtimeFor(123)==runtime && runtimeFor(124)==second && firstPanel && secondPanel);
    forgetAccount(124);
    VERIFY(!runtimeFor(124) && !secondPanel && firstPanel);
    syncAccounts({});
    VERIFY(!firstPanel && !runtimeFor(123) && !autoTranslationEnabled(123,42));
    syncAccounts({123,124});
    VERIFY(autoTranslationEnabled(123,42) && !autoTranslationEnabled(124,42));
    VERIFY(runtimeFor(124)->activity.history()->events("124","42").isEmpty());
    VERIFY(setAutoTranslationEnabled(123,42,false));
    VERIFY(!autoTranslationEnabled(123,42));
    attachDownloadHost(123,std::make_shared<QueueTestHost>());
    VERIFY(enqueueDownload(123,{"123","42","qa-file","synthetic file","file",0,"example.txt"}).isEmpty());
    VERIFY(!enqueueDownload(124,{"123","42","qa-file","synthetic file","file",0,"example.txt"}).isEmpty());
    bool discoveryEnabled=false;
    int refreshes=0;
    connectTools(123,[&]{return ConnectStatus{discoveryEnabled,QStringLiteral("test"),0,2,0};},
        [&](bool enabled){discoveryEnabled=enabled;return true;},[&]{++refreshes;});
    MitaskaDesktop::open(123);
    auto queuePanel=runtimeFor(123)->panel;
    VERIFY(queuePanel);
    const auto queueList=queuePanel->findChild<QListWidget*>("download-queue");
    VERIFY(queueList && queueList->count()==1);
    const auto proxyToggle=queuePanel->findChild<QCheckBox*>("connect-discovery");
    VERIFY(proxyToggle && !proxyToggle->isChecked());proxyToggle->click();VERIFY(discoveryEnabled);
    for(auto button:queuePanel->findChildren<QPushButton*>())if(button->text()=="Обновить список сейчас")button->click();
    VERIFY(refreshes==1);proxyToggle->click();VERIFY(!discoveryEnabled);
    VERIFY(!runtimeFor(124)->downloadHost);
    syncAccounts({});
    return 0;
}
