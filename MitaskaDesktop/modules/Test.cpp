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
 core.logout();
}
