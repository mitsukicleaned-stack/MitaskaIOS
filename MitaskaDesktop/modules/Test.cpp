#include "Translator.h"
#include "SmartFolders.h"
#include <QCoreApplication>
using namespace Mitaska;
struct Memory : ISettingsStorage {
 QHash<QString,QByteArray> data;
 Result<QByteArray> read(const QString& k) override {return Result<QByteArray>::success(data.value(k));}
 Result<void> write(const QString& k,const QByteArray& b) override {data[k]=b;return Result<void>::success();}
 Result<void> remove(const QString& k) override {data.remove(k);return Result<void>::success();}
};
#define CHECK(x) do { if(!(x)) return __LINE__; } while(false)
struct Provider : ITranslationProvider {
 Callback cb;
 QString id() const override {return "mock";}
 int privacyNoticeVersion() const override {return 1;}
 bool remote() const override {return false;}
 void translate(quint64,const QString&,const QString&,const QString&,Callback f) override {cb=std::move(f);}
 void cancel(quint64) override {}
};
struct Editor : ITranslationEditor {
 int received=0;
 int drafts=0;
 bool incomingValid(const IncomingMessageKey&) const override{return true;}
 bool draftValid(const DraftTranslationTarget&) const override{return true;}
 void showIncoming(const IncomingMessageKey&,const QString&) override {++received;}
 void showOriginal(const IncomingMessageKey&) override {}
 void showDraftTranslation(const DraftTranslationTarget&,const QString&) override {++drafts;}
 Result<void> insertTranslatedDraft(const DraftTranslationTarget&,const QString&) override {return Result<void>::success();}
};
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 Memory mem; IMitaskaHost host; MitaskaCore core(&mem,&host);
 CHECK(registerMitaskaModules(core).ok());
 CHECK(!registerMitaskaModules(core).ok());
 CHECK(core.initialize().ok());
 CHECK(core.unlockAccount("A").ok());
 for(auto id: {"mitaska.quickreplies","mitaska.bookmarks","mitaska.appearance","mitaska.translator","mitaska.smartfolders","mitaska.downloads"}) CHECK(core.modules().enable(id).ok());
 CHECK(core.modules().runningIds().size()==6);
 core.lock(); CHECK(core.modules().runningIds().isEmpty());
 CHECK(core.unlockAccount("B").ok());
 SmartFolderService f(&core.settings());
 f.reset("A",{});
 for(int i=0;i<5000;++i) f.upsert({"A",QString::number(i),"sample"});
 CHECK(f.count("builtin.private")==5000);
 f.reset("B",{}); f.upsert({"A","1","old"});
 CHECK(f.count("builtin.private")==0);
 Provider p;
 Editor editor;
 DraftTranslationTarget d{"B","peer","topic",1};
 {
  TranslatorService t(&core.settings());
  { Editor temp; CHECK(t.translateDraft(d,"text","ru",&p,&temp).ok()); }
  p.cb(1,Result<QString>::success("late"));
  CHECK(!t.insertDraft(d,&editor).ok());
  CHECK(t.translateDraft(d,"text","ru",&p,&editor).ok());
  p.cb(2,Result<QString>::success("translated"));
  CHECK(t.insertDraft(d,&editor).ok());
  ++d.draftRevision;
  CHECK(!t.insertDraft(d,&editor).ok());
  CHECK(t.translateDraft(d,"new","ru",&p,&editor).ok());
 }
 p.cb(3,Result<QString>::success("after close"));
 {
  TranslatorService t(&core.settings());
  IncomingMessageKey key{"B","peer","topic",50,1};
  CHECK(t.translateIncoming(key,"sample","ru",&p,&editor).ok());
  p.cb(99,Result<QString>::success("bad callback id"));
  CHECK(editor.received==0);
  CHECK(t.translateIncoming(key,"sample","ru",&p,&editor).ok());
  CHECK(core.settings().loadAccount("A").ok());
  p.cb(2,Result<QString>::success("foreign session"));
  CHECK(editor.received==0);
 }
 core.logout();
}
