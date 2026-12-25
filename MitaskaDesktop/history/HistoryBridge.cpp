#include "HistoryBridge.h"
#include <type_traits>
namespace Mitaska {
namespace {
template<class T> class Bridge final : public IMitaskaModule {
    std::shared_ptr<HistoryPort> port;
    T* HistoryPort::*slot;
    std::unique_ptr<T> service;
    SettingsManager *settings = nullptr;
    QString account, id;
public:
    Bridge(std::shared_ptr<HistoryPort> p,T* HistoryPort::*s,QString name)
        : port(std::move(p)),slot(s),id(std::move(name)) {}
    ~Bridge() override { stop(); }
    ModuleDescriptor descriptor() const override { return {id,id,1,{}}; }
    Result<void> initialize(const ModuleContext &c) override {
        settings=c.settings;
        return Result<void>::success();
    }
    Result<void> start() override {
        account=settings->accountId();
        if(account.isEmpty()) return Result<void>::failure(error(ErrorCode::State,"Locked"));
        QString reason;
        if constexpr(std::is_same_v<T,Rewind>) {
            service=std::make_unique<T>();
            service->session(account);
        } else {
            if constexpr(std::is_same_v<T,ChatArchiveModule>) {
                if(!port->vault || !port->host) return Result<void>::failure(error(ErrorCode::Unavailable,id));
                // Stay locked until an explicit unlock in the client UI.
                service=std::make_unique<T>(port->vault,port->host);
            } else if constexpr(std::is_same_v<T,DeletedMessagesModule>) {
                if(!port->storage) return Result<void>::failure(error(ErrorCode::Unavailable,id));
                service=std::make_unique<T>(port->storage);
            } else service=std::make_unique<T>();
            auto config=settings->value(SettingScope::Account,id).toObject();
            if(!config.isEmpty() && !service->importSettings(account,config,&reason)) {
                service.reset();
                return Result<void>::failure(error(ErrorCode::Validation,reason));
            }
            if constexpr(std::is_same_v<T,RecordingModule>) service->start();
            if constexpr(std::is_same_v<T,DeletedMessagesModule>) {
                if(!service->start(account,&reason)) {
                    service.reset();
                    return Result<void>::failure(error(ErrorCode::Storage,reason));
                }
            }
        }
        port.get()->*slot=service.get();
        return Result<void>::success();
    }
    void stop() override {
        if(!service) return;
        port.get()->*slot=nullptr;
        if constexpr(!std::is_same_v<T,Rewind>) {
            if(settings->accountId()==account &&
               !settings->set(SettingScope::Account,id,service->exportSettings(account)).ok())
                qWarning("History settings write failed");
            if constexpr(std::is_same_v<T,RecordingModule>) service->stop();
            else service->stop(account);
        }
        service.reset();
    }
    void sessionChanged() override { stop(); }
};
}
Result<void> registerHistory(MitaskaCore &core,std::shared_ptr<HistoryPort> port) {
    if(!port) return Result<void>::failure(error(ErrorCode::InvalidArgument,"Missing history port"));
    auto result=core.addModule(std::make_unique<Bridge<Rewind>>(port,&HistoryPort::rewind,"mitaska.rewind"));
    if(result.ok()) result=core.addModule(std::make_unique<Bridge<RecordingModule>>(port,&HistoryPort::recording,RecordingModule::moduleId()));
    if(result.ok()) result=core.addModule(std::make_unique<Bridge<DeletedMessagesModule>>(port,&HistoryPort::deleted,DeletedMessagesModule::moduleId()));
    if(result.ok()) result=core.addModule(std::make_unique<Bridge<ChatArchiveModule>>(port,&HistoryPort::archive,ChatArchiveModule::moduleId()));
    return result;
}
}
