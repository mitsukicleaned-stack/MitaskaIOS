#include "../Extensions.h"
#include <QCoreApplication>
using namespace Mitaska;
struct Memory : ISettingsStorage {
 QHash<QString,QByteArray> data;
 Result<QByteArray> read(const QString& k) override {return Result<QByteArray>::success(data.value(k));}
 Result<void> write(const QString& k,const QByteArray& b) override {data[k]=b;return Result<void>::success();}
 Result<void> remove(const QString& k) override {data.remove(k);return Result<void>::success();}
};
#define CHECK(x) do { if(!(x)) { qWarning("Failed at %d",__LINE__); return __LINE__; } } while(false)
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 Memory storage; IMitaskaHost host; MitaskaCore core(&storage,&host);
 CHECK(registerMitaskaModules(core).ok());
 CHECK(registerExtensions(core).ok());
 CHECK(core.initialize().ok());
 CHECK(core.unlockAccount("one").ok());
 CHECK(core.modules().enable("mitaska.time").ok());
 CHECK(core.modules().enable("mitaska.activity").ok());
 CHECK(!core.modules().enable("mitaska.focus").ok());
 CHECK(!core.modules().enable("mitaska.command_palette").ok());
 core.lock();
 CHECK(core.modules().runningIds().isEmpty());
 CHECK(core.unlockAccount("two").ok());
 CHECK(core.modules().runningIds().size()==2);
 core.logout();
 CHECK(core.unlockAccount("one").ok());
 core.logout();
}
