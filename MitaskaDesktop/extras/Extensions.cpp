#include "Extensions.h"
#include "TimeModule.h"
#include "ActivityModule.h"
#include "FocusModule.h"
#include "CommandPaletteModule.h"
#include <type_traits>

namespace Mitaska {
template<class T, class Host = void>
class Extension final : public IMitaskaModule {
    ModuleContext context;
    std::unique_ptr<T> instance;
    QString account;
    QString title;
public:
    explicit Extension(QString name) : title(std::move(name)) {}
    ModuleDescriptor descriptor() const override {
        return {T::moduleId(), title, T::settingsVersion(), {}};
    }
    Result<void> initialize(const ModuleContext &c) override {
        context = c;
        return Result<void>::success();
    }
    Result<void> start() override {
        account = context.settings->accountId();
        if (account.isEmpty()) return Result<void>::failure(error(ErrorCode::State,"Locked"));
        std::unique_ptr<T> next;
        if constexpr (std::is_void_v<Host>) next = std::make_unique<T>();
        else {
            auto host = dynamic_cast<Host*>(context.host);
            if (!host) return Result<void>::failure(error(ErrorCode::Unavailable,T::moduleId()));
            next = std::make_unique<T>(host);
        }
        auto data = context.settings->value(SettingScope::Account,T::moduleId()).toObject();
        QString reason;
        if constexpr (std::is_same_v<T,CommandPaletteModule>) {
            if (!data.isEmpty()) next->importSettings(account,data);
            if (!next->start(account,&reason)) return Result<void>::failure(error(ErrorCode::State,reason));
        } else {
            next->start();
            if (!data.isEmpty() && !next->importSettings(account,data,&reason))
                return Result<void>::failure(error(ErrorCode::Validation,reason));
        }
        instance = std::move(next);
        return Result<void>::success();
    }
    void stop() override {
        if (!instance) return;
        if (account == context.settings->accountId()) {
            const auto saved = context.settings->set(SettingScope::Account,T::moduleId(),instance->exportSettings(account));
            if (!saved.ok()) qWarning("Unable to save extension settings");
        }
        instance->stop();
        instance.reset();
        account.clear();
    }
    void sessionChanged() override { stop(); }
};
Result<void> registerExtensions(MitaskaCore &core) {
    auto r = core.addModule(std::make_unique<Extension<TimeModule>>("Time"));
    if (r.ok()) r = core.addModule(std::make_unique<Extension<CommandPaletteModule,ICommandPaletteHost>>("Command palette"));
    if (r.ok()) r = core.addModule(std::make_unique<Extension<FocusModule,IFocusHost>>("Focus"));
    if (r.ok()) r = core.addModule(std::make_unique<Extension<ActivityModule>>("Activity"));
    return r;
}
}
