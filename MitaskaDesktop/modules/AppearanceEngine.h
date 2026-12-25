#pragma once
#include "MitaskaCore.h"

namespace Mitaska {

struct AppearanceProfile {
    QString name = "Default";
    QString scheme = "system";
    int density = 8;
    int radius = 8;
    int bubbleWidth = 100;
    int fontScale = 100;
    int avatarSize = 48;
    int spacing = 8;
    int margins = 8;
    QJsonObject colors;
};

class IAppearanceHost {
public:
    virtual ~IAppearanceHost() = default;
    virtual Result<void> showPreview(const AppearanceProfile &profile) = 0;
    virtual Result<void> commitPreview(const AppearanceProfile &profile) = 0;
    virtual void cancelPreview() = 0;
};

class AppearanceService {
public:
    explicit AppearanceService(SettingsManager *settings);
    void reload();
    AppearanceProfile current() const;
    Result<void> preview(const AppearanceProfile &profile, IAppearanceHost *host);
    Result<void> commit(IAppearanceHost *host);
    void cancel(IAppearanceHost *host);
    Result<QByteArray> exportTheme() const;
    Result<AppearanceProfile> importTheme(const QByteArray &data) const;
    static Result<void> validate(const AppearanceProfile &profile);

private:
    SettingsManager *settings_;
    AppearanceProfile current_;
    std::optional<AppearanceProfile> saved_;
    std::optional<AppearanceProfile> pending_;
};

class AppearanceModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    ModuleContext context_;
    std::unique_ptr<AppearanceService> service_;
};

} // namespace Mitaska
