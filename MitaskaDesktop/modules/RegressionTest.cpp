#include "MitaskaCore.h"
#include "QuickReplies.h"
#include "SmartBookmarks.h"
#include "DownloadManager.h"
#include "AppearanceEngine.h"
#include "SmartFolders.h"
#include <QCoreApplication>
#include <QDebug>

using namespace Mitaska;

struct Memory final : ISettingsStorage {
    QHash<QString,QByteArray> data;
    bool failWrite=false, failRead=false;
    Result<QByteArray> read(const QString &key) override {
        if (failRead) return Result<QByteArray>::failure(error(ErrorCode::Storage,"Read failed"));
        if (!data.contains(key)) return Result<QByteArray>::failure(error(ErrorCode::NotFound,"Missing"));
        return Result<QByteArray>::success(data.value(key));
    }
    Result<void> write(const QString &key,const QByteArray &value) override {
        if (failWrite) return Result<void>::failure(error(ErrorCode::Storage,"Write failed"));
        data[key]=value;
        return Result<void>::success();
    }
    Result<void> remove(const QString &key) override {
        data.remove(key);return Result<void>::success();
    }
};
struct BookmarkHost final : ISmartBookmarkHost {
    BookmarkAvailability state=BookmarkAvailability::Available;
    int opened=0;
    BookmarkAvailability availability(const MessageReference &) override {return state;}
    Result<void> showMessage(const MessageReference &) override {++opened;return Result<void>::success();}
};
struct AppearanceHost final : IAppearanceHost {
    AppearanceProfile current;
    Result<void> showPreview(const AppearanceProfile &p) override {current=p;return Result<void>::success();}
    Result<void> commitPreview(const AppearanceProfile &p) override {current=p;return Result<void>::success();}
    void cancelPreview() override {}
};
struct DownloadHost final : IDownloadHost {
    int serial=0, capacity=4;
    bool emptyHandle=false;
    QList<NativeDownload> loaded;
    QHash<QString,QString> terminal;
    QStringList startOrder;
    NativeDownloadCapabilities capabilities() const override {return {true,true,true,false,capacity};}
    QList<NativeDownload> activeDownloads(const QString &) override {return loaded;}
    Result<QString> start(const DownloadRequest &request) override {startOrder.append(request.mediaReference);return Result<QString>::success(emptyHandle?QString():QString::number(++serial));}
    std::optional<Result<void>> completion(const QString &nativeId) override {
        if(!terminal.contains(nativeId))return std::nullopt;
        const auto failure=terminal.take(nativeId);
        return failure.isEmpty()?Result<void>::success():Result<void>::failure(error(ErrorCode::Unavailable,failure));
    }
    Result<void> pause(const QString &) override {return Result<void>::success();}
    Result<void> resume(const QString &) override {return Result<void>::success();}
    Result<void> cancel(const QString &) override {return Result<void>::success();}
    Result<void> setSpeedLimit(int) override {return Result<void>::failure(error(ErrorCode::Unavailable,"Unsupported"));}
};

struct ProbeModule final : IMitaskaModule {
    ModuleDescriptor info;
    bool failStart=false, running=false;
    int changes=0;
    explicit ProbeModule(QString id, QStringList dependencies={})
        : info{id,id,1,dependencies} {}
    ModuleDescriptor descriptor() const override { return info; }
    Result<void> initialize(const ModuleContext &) override { return Result<void>::success(); }
    Result<void> start() override {
        if (failStart) return Result<void>::failure(error(ErrorCode::State,"Injected failure"));
        running=true; return Result<void>::success();
    }
    void stop() override { running=false; }
    void sessionChanged() override { ++changes; }
};

#define VERIFY(x) do { if (!(x)) {qWarning()<<"Regression failure at"<<__LINE__<<#x;return 1;} }while(false)
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    Memory mem;
    SettingsManager settings(&mem);
    VERIFY(settings.registerSchema("mitaska.settings.device.v1",{1,{},{},{}}).ok());
    VERIFY(settings.registerSchema("mitaska.settings.account.v1",{1,{},{},{}}).ok());
    VERIFY(settings.loadDevice().ok());
    VERIFY(settings.loadAccount("A").ok());
    VERIFY(settings.set(SettingScope::Account,"sentinel","private-A").ok());
    mem.failWrite=true;
    VERIFY(!settings.reset(SettingScope::Account).ok());
    VERIFY(settings.value(SettingScope::Account,"sentinel").toString()=="private-A");
    mem.failWrite=false;
    mem.failRead=true;
    VERIFY(!settings.loadAccount("B").ok());
    VERIFY(settings.accountId().isEmpty());
    VERIFY(settings.value(SettingScope::Account,"sentinel").isUndefined());
    VERIFY(!settings.set(SettingScope::Account,"sentinel","no session").ok());
    mem.failRead=false;
    VERIFY(settings.loadAccount("A").ok());
    VERIFY(settings.value(SettingScope::Account,"sentinel").toString()=="private-A");

    QuickReplyService replies(&settings);
    replies.reload();
    const auto a=replies.add("one","/one","general","text");
    VERIFY(a.ok());
    mem.failWrite=true;
    VERIFY(!replies.addCategory("failed").ok());
    VERIFY(!replies.remove(a.value()).ok());
    VERIFY(replies.search("").size()==1);
    VERIFY(!replies.restoreLastRemoved().ok());
    mem.failWrite=false;
    VERIFY(replies.remove(a.value()).ok());
    VERIFY(replies.search("").isEmpty());
    mem.failWrite=true;
    VERIFY(!replies.restoreLastRemoved().ok());
    VERIFY(replies.search("").isEmpty());
    mem.failWrite=false;
    VERIFY(replies.restoreLastRemoved().ok());
    VERIFY(replies.search("/one").size()==1);
    VERIFY(replies.preview(a.value())=="text");

    BookmarkHost bookmarkHost;
    SmartBookmarkService marks(&settings);
    marks.reload();
    const MessageReference ref{"A","peer",{},1};
    mem.failWrite=true;
    VERIFY(!marks.add(ref,"default",{"synthetic"},&bookmarkHost).ok());
    VERIFY(marks.list().isEmpty());
    mem.failWrite=false;
    const auto mark=marks.add(ref,"default",{"synthetic"},&bookmarkHost);
    VERIFY(mark.ok() && marks.list("synth").size()==1);
    VERIFY(marks.open(mark.value(),&bookmarkHost).ok() && bookmarkHost.opened==1);
    mem.failWrite=true;
    VERIFY(!marks.remove(mark.value()).ok() && marks.list().size()==1);
    bookmarkHost.state=BookmarkAvailability::Deleted;
    VERIFY(!marks.pruneUnavailable(&bookmarkHost).ok() && marks.list().size()==1);
    VERIFY(!marks.open(mark.value(),&bookmarkHost).ok() && marks.list().size()==1);
    mem.failWrite=false;
    VERIFY(marks.pruneUnavailable(&bookmarkHost).ok() && marks.list().isEmpty());

    AppearanceService appearance(&settings);
    AppearanceHost appearanceHost;
    const auto initial=appearance.current();
    auto next=initial;next.density=14;
    VERIFY(appearance.preview(next,&appearanceHost).ok());
    mem.failWrite=true;
    VERIFY(!appearance.commit(&appearanceHost).ok());
    VERIFY(appearance.current().density==initial.density && appearanceHost.current.density==initial.density);
    mem.failWrite=false;
    VERIFY(appearance.commit(&appearanceHost).ok());
    VERIFY(appearance.current().density==14);
    VERIFY(appearance.importTheme(appearance.exportTheme().value()).ok());

    SmartFolderService folders(&settings);
    folders.reset("A",{{.accountId="A",.peerId="1",.title="first",.unread=true,.order=1},
        {.accountId="A",.peerId="2",.title="second",.kind=ChatKind::Group,.pinned=true,.mentions=true,.draft=true,.order=2},
        {.accountId="B",.peerId="3",.title="foreign",.unread=true,.order=3}});
    VERIFY(folders.count("builtin.unread")==1);
    VERIFY(folders.count("builtin.mentions")==1 && folders.count("builtin.drafts")==1);
    VERIFY(folders.count("builtin.groups")==1 && folders.count("builtin.private")==1);
    SmartFolder custom{"custom.qa","Private unread",{ChatKind::Private},true};
    VERIFY(folders.addFolder(custom).ok() && folders.count(custom.id)==1);
    mem.failWrite=true;
    auto edited=custom;edited.title="not saved";
    VERIFY(!folders.updateFolder(edited).ok());
    VERIFY(!folders.removeFolder(custom.id).ok());
    mem.failWrite=false;
    SmartFolderService restoredFolders(&settings);restoredFolders.reset("A",{});
    const auto restoredList=restoredFolders.folders();
    VERIFY(std::any_of(restoredList.cbegin(),restoredList.cend(),[](const auto &f){return f.id=="custom.qa" && f.title=="Private unread";}));
    VERIFY(settings.loadAccount("B").ok());restoredFolders.reset("B",{});
    VERIFY(restoredFolders.folders().size()==8);
    VERIFY(settings.loadAccount("A").ok());restoredFolders.reset("A",{});
    VERIFY(restoredFolders.folders().size()==9 && restoredFolders.removeFolder(custom.id).ok());
    VERIFY(!restoredFolders.removeFolder("builtin.private").ok());

    DownloadHost downloads;
    DownloadManagerService dm(&settings);
    dm.reload(&downloads);
    VERIFY(dm.setParallel(1).ok());
    const auto d1=dm.enqueue({"A","peer","media1","one","file",0},&downloads);
    const auto d2=dm.enqueue({"A","peer","media2","two","file",1},&downloads);
    VERIFY(d1.ok() && d2.ok() && dm.items()[0].status==DownloadStatus::Active);
    VERIFY(dm.items()[1].status==DownloadStatus::Pending);
    VERIFY(dm.pause(d1.value(),&downloads).ok());
    VERIFY(dm.items()[0].status==DownloadStatus::Paused && dm.items()[1].status==DownloadStatus::Active);
    VERIFY(!dm.resume(d1.value(),&downloads).ok());
    VERIFY(dm.cancel(d2.value(),&downloads).ok());
    VERIFY(dm.resume(d1.value(),&downloads).ok());
    dm.finished(dm.items()[0].nativeId,{},&downloads);
    VERIFY(dm.history().size()==1 && dm.items()[0].status==DownloadStatus::Completed);
    VERIFY(!dm.cancel(d1.value(),&downloads).ok());
    VERIFY(!dm.retry(d2.value(),nullptr).ok());
    VERIFY(dm.retry(d2.value(),&downloads).ok());
    VERIFY(dm.items()[1].status==DownloadStatus::Active);
    mem.failWrite=true;
    VERIFY(!dm.setParallel(4).ok() && dm.parallel()==1);
    dm.clearHistory(); VERIFY(dm.history().size()==1);
    mem.failWrite=false;
    downloads.loaded={{"foreign","B","peer","m","other","file",false}};
    dm.reload(&downloads);
    VERIFY(dm.parallel()==1 && dm.items().isEmpty() && dm.history().size()==1);

    downloads.loaded.clear();
    downloads.capacity=1;
    dm.reload(&downloads);
    const auto active=dm.enqueue({"A","peer","active-new","active","file",0},&downloads);
    const auto waiting=dm.enqueue({"A","peer","waiting-new","waiting","file",0},&downloads);
    const auto priority=dm.enqueue({"A","peer","priority-new","priority","file",0},&downloads);
    VERIFY(active.ok() && waiting.ok() && priority.ok());
    VERIFY(!dm.enqueue({"A","peer","waiting-new","duplicate","file",0},&downloads).ok());
    VERIFY(dm.pause(waiting.value(),&downloads).ok());
    VERIFY(dm.setPriority(priority.value(),100,&downloads).ok());
    downloads.loaded={{dm.items()[0].nativeId,"A","peer","active-new","active","file",false,40,100},
        {"foreign","B","peer","foreign","foreign","file",false,80,100}};
    dm.reconcile(&downloads);
    VERIFY(dm.items().size()==3 && dm.items()[0].ready==40 && dm.items()[0].total==100);
    downloads.loaded.clear();downloads.terminal.insert(dm.items()[0].nativeId,QString());
    dm.reconcile(&downloads);
    VERIFY(dm.items()[0].status==DownloadStatus::Completed && dm.items()[2].status==DownloadStatus::Active);
    VERIFY(dm.items()[1].status==DownloadStatus::Paused && downloads.startOrder.constLast()=="priority-new");
    VERIFY(dm.resume(waiting.value(),&downloads).ok() && dm.items()[1].status==DownloadStatus::Pending);
    downloads.terminal.insert(dm.items()[2].nativeId,"test failure");
    dm.reconcile(&downloads);
    VERIFY(dm.items()[2].status==DownloadStatus::Failed && dm.items()[1].status==DownloadStatus::Active);
    downloads.capacity=0;
    dm.reload(&downloads);
    const auto deferred=dm.enqueue({"A","peer","deferred","pending","file",0},&downloads);
    VERIFY(deferred.ok() && dm.items().constFirst().status==DownloadStatus::Pending);
    downloads.capacity=4;
    downloads.emptyHandle=true;
    const auto invalidHandle=dm.enqueue({"A","peer","invalid","invalid","file",0},&downloads);
    VERIFY(invalidHandle.ok() && dm.items().constLast().status==DownloadStatus::Failed);
    downloads.emptyHandle=false;
    dm.reload(&downloads);
    const auto keep=dm.enqueue({"A","peer","keep","active","file",0},&downloads);
    VERIFY(keep.ok());
    for(int i=0;i<2005;++i) {
        const auto transient=dm.enqueue({"A","peer",QString::number(i),"cancelled","file",0},&downloads);
        VERIFY(transient.ok() && dm.cancel(transient.value(),&downloads).ok());
    }
    VERIFY(dm.items().size()==2000);
    VERIFY(dm.items().constFirst().id==keep.value() && dm.items().constFirst().status==DownloadStatus::Active);

    // Independently initialized account runtimes must merge device preference keys.
    Memory sharedDevice;
    IMitaskaHost hostOne,hostTwo;
    MitaskaCore firstCore(&sharedDevice,&hostOne),secondCore(&sharedDevice,&hostTwo);
    VERIFY(firstCore.settings().loadDevice().ok() && secondCore.settings().loadDevice().ok());
    VERIFY(firstCore.settings().set(SettingScope::Device,"first-key",1).ok());
    VERIFY(secondCore.settings().set(SettingScope::Device,"second-key",2).ok());
    VERIFY(firstCore.settings().loadDevice().ok());
    VERIFY(firstCore.settings().value(SettingScope::Device,"first-key").toInt()==1);
    VERIFY(firstCore.settings().value(SettingScope::Device,"second-key").toInt()==2);

    const auto knownGood=mem.data["mitaska.settings.device.v1"];
    mem.data["mitaska.settings.device.v1"]=R"({"version":999,"values":{"unknown":"new-client"}})";
    const auto future=mem.data["mitaska.settings.device.v1"];
    VERIFY(!settings.loadDevice().ok() && mem.data["mitaska.settings.device.v1"]==future);
    mem.data["mitaska.settings.device.v1"]="bad-json";
    mem.failWrite=true;
    VERIFY(!settings.loadDevice().ok() && mem.data["mitaska.settings.device.v1"]=="bad-json");
    mem.failWrite=false;
    mem.data["mitaska.settings.device.v1"]=knownGood;
    VERIFY(settings.loadDevice().ok());
    Memory lifecycleStorage;
    IMitaskaHost lifecycleHost;
    MitaskaCore lifecycle(&lifecycleStorage,&lifecycleHost);
    auto parent=std::make_unique<ProbeModule>("parent");
    auto dependent=std::make_unique<ProbeModule>("dependent",QStringList{"parent"});
    auto other=std::make_unique<ProbeModule>("other");
    auto *parentProbe=parent.get(), *dependentProbe=dependent.get(), *otherProbe=other.get();
    VERIFY(lifecycle.addModule(std::move(parent)).ok());
    VERIFY(lifecycle.addModule(std::move(dependent)).ok());
    VERIFY(lifecycle.addModule(std::move(other)).ok());
    VERIFY(lifecycle.initialize().ok() && lifecycle.unlockAccount("A").ok());
    lifecycleStorage.failWrite=true;
    VERIFY(!lifecycle.modules().enable("dependent").ok());
    VERIFY(!parentProbe->running && !dependentProbe->running);
    lifecycleStorage.failWrite=false;
    VERIFY(lifecycle.modules().enable("dependent").ok());
    VERIFY(parentProbe->running && dependentProbe->running);
    lifecycleStorage.failWrite=true;
    VERIFY(!lifecycle.modules().disable("parent").ok());
    VERIFY(parentProbe->running && dependentProbe->running);
    lifecycleStorage.failWrite=false;
    VERIFY(lifecycle.modules().disable("parent").ok());
    lifecycle.lock();
    VERIFY(lifecycle.unlockAccount("A").ok());
    VERIFY(!parentProbe->running && !dependentProbe->running);
    VERIFY(lifecycle.modules().enable("dependent").ok());
    VERIFY(lifecycle.modules().enable("other").ok());
    lifecycle.lock();
    otherProbe->failStart=true;
    VERIFY(!lifecycle.unlockAccount("B").ok());
    VERIFY(lifecycle.settings().accountId().isEmpty());
    VERIFY(!parentProbe->running && !dependentProbe->running && !otherProbe->running);
    otherProbe->failStart=false;
    VERIFY(lifecycle.unlockAccount("A").ok());
    const auto changes=parentProbe->changes;
    lifecycleStorage.failRead=true;
    VERIFY(!lifecycle.unlockAccount("B").ok());
    VERIFY(parentProbe->changes>changes && lifecycle.settings().accountId().isEmpty());
    VERIFY(lifecycle.modules().runningIds().isEmpty());
    lifecycle.logout();
    qInfo()<<"Storage rollback, account isolation, module lifecycle, quick replies, bookmarks, appearance, folders, and download queue verified.";
    return 0;
}
