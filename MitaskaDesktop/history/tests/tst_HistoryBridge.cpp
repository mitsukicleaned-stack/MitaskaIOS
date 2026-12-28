#include "../HistoryBridge.h"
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
 auto port=std::make_shared<HistoryPort>();
 CHECK(registerHistory(core,port).ok());
 CHECK(core.initialize().ok());
 CHECK(core.unlockAccount("a").ok());
 CHECK(core.modules().enable("mitaska.rewind").ok());
 CHECK(core.modules().enable("mitaska.recording_history").ok());
 CHECK(port->rewind && port->recording);
 CHECK(!core.modules().enable("mitaska.deleted_messages").ok());
 CHECK(!core.modules().enable("mitaska.chat_archive").ok());
 CHECK(!port->deleted && !port->archive);
 core.lock();
 CHECK(!port->recording && !port->rewind);
 CHECK(core.unlockAccount("b").ok());
 CHECK(port->recording && port->rewind);
 core.logout();
}
