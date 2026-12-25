// Test the production controller with memory-only persistence.
#include "../modules/MitaskaCore.h"
#include "Storage.h"
namespace MitaskaDesktop {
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
    switchAccount(123);
    VERIFY(runtime);
    QString inserted;
    navigate(123,1,42,"contact",0,5,[](quint64,qint64,bool){return true;});
    MitaskaDesktop::open(123,42,[&](QString s){inserted=s;});
    QPointer<QDialog> dialog=runtime->panel;
    VERIFY(dialog);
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
    VERIFY(click("Добавить закладку"));
    VERIFY(runtime->navigation.marks.list().size()==1);
    VERIFY(runtime->navigation.folders.count("builtin.private")==1);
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
    for(auto edit:dialog->findChildren<QLineEdit*>())
        if(edit->placeholderText()=="Название") edit->setText("test");
    dialog->findChild<QPlainTextEdit*>()->setPlainText("你好, привет");
    VERIFY(click("Сохранить"));
    auto list=dialog->findChild<QListWidget*>("quick-reply-list");
    VERIFY(list && list->count()==1);
    list->setCurrentRow(0);
    VERIFY(click("Вставить") && inserted=="你好, привет");
    switchAccount(0);
    VERIFY(!dialog && !runtime);
    switchAccount(124);
    VERIFY(runtime && runtime->replies.search("").isEmpty());
    switchAccount(123);
    VERIFY(runtime && runtime->replies.search("").size()==1);
    VERIFY(runtime->local.archive.messages("123","42").size()==1);
    VERIFY(!inFocus(123));
    VERIFY(runtime->activity.history()->events("123","42").isEmpty());
    MitaskaDesktop::open(123);
    dialog=runtime->panel;
    switchAccount(0);
    VERIFY(!dialog);
    return 0;
}
