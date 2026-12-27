#include "AppearanceEngine.h"
#include <QJsonDocument>

namespace Mitaska {
namespace {

QJsonObject toJson(const AppearanceProfile &p) {
    return {{"name", p.name}, {"scheme", p.scheme}, {"density", p.density},
        {"radius", p.radius}, {"bubbleWidth", p.bubbleWidth},
        {"fontScale", p.fontScale}, {"avatarSize", p.avatarSize},
        {"spacing", p.spacing}, {"margins", p.margins}, {"colors", p.colors}};
}

AppearanceProfile fromJson(const QJsonObject &o) {
    return {o.value("name").toString("Custom"), o.value("scheme").toString("custom"),
        o.value("density").toInt(8), o.value("radius").toInt(8),
        o.value("bubbleWidth").toInt(100), o.value("fontScale").toInt(100),
        o.value("avatarSize").toInt(48), o.value("spacing").toInt(8),
        o.value("margins").toInt(8), o.value("colors").toObject()};
}

} // namespace

AppearanceService::AppearanceService(SettingsManager *settings) : settings_(settings) { reload(); }

void AppearanceService::reload() {
    current_ = fromJson(settings_->value(SettingScope::Device, "appearance").toObject());
    saved_.reset();
    pending_.reset();
}

AppearanceProfile AppearanceService::current() const { return current_; }

Result<void> AppearanceService::validate(const AppearanceProfile &p) {
    const bool valid = p.density >= 0 && p.density <= 32 &&
        p.radius >= 0 && p.radius <= 32 && p.bubbleWidth >= 40 && p.bubbleWidth <= 100 &&
        p.fontScale >= 75 && p.fontScale <= 150 && p.avatarSize >= 24 && p.avatarSize <= 72 &&
        p.spacing >= 0 && p.spacing <= 32 && p.margins >= 0 && p.margins <= 64 &&
        (p.scheme == "system" || p.scheme == "light" ||
         p.scheme == "dark" || p.scheme == "custom");
    return valid ? Result<void>::success()
        : Result<void>::failure(error(ErrorCode::Validation, "Appearance value out of range"));
}

Result<void> AppearanceService::preview(const AppearanceProfile &profile, IAppearanceHost *host) {
    if (!host) return Result<void>::failure(error(ErrorCode::InvalidArgument, "No host"));
    auto valid = validate(profile);
    if (!valid.ok()) return valid;
    auto shown = host->showPreview(profile);
    if (!shown.ok()) return shown;
    if (!saved_) saved_ = current_;
    pending_ = profile;
    return Result<void>::success();
}

Result<void> AppearanceService::commit(IAppearanceHost *host) {
    if (!host || !pending_ || !saved_)
        return Result<void>::failure(error(ErrorCode::State, "No preview"));
    auto committed = host->commitPreview(*pending_);
    if (!committed.ok()) return committed;
    auto saved = settings_->set(SettingScope::Device, "appearance", toJson(*pending_));
    if (!saved.ok()) {
        host->commitPreview(current_);
        return saved;
    }
    current_ = *pending_;
    pending_.reset();
    saved_.reset();
    return Result<void>::success();
}

void AppearanceService::cancel(IAppearanceHost *host) {
    if (host && saved_) host->cancelPreview();
    pending_.reset();
    saved_.reset();
}

Result<QByteArray> AppearanceService::exportTheme() const {
    return Result<QByteArray>::success(QJsonDocument(QJsonObject{
        {"format", "mitaska.appearance.theme"}, {"version", 1}, {"profile", toJson(current_)}
    }).toJson(QJsonDocument::Compact));
}

Result<AppearanceProfile> AppearanceService::importTheme(const QByteArray &data) const {
    if (data.size() > 256 * 1024)
        return Result<AppearanceProfile>::failure(error(ErrorCode::Capacity, "Theme is too large"));
    const auto root = QJsonDocument::fromJson(data).object();
    if (root.value("format").toString() != "mitaska.appearance.theme" ||
        root.value("version").toInt() != 1 || !root.value("profile").isObject())
        return Result<AppearanceProfile>::failure(error(ErrorCode::Validation, "Unknown theme"));
    auto profile = fromJson(root.value("profile").toObject());
    auto valid = validate(profile);
    if (!valid.ok()) return Result<AppearanceProfile>::failure(valid.error());
    return Result<AppearanceProfile>::success(profile);
}

ModuleDescriptor AppearanceModule::descriptor() const {
    return {"mitaska.appearance", QObject::tr("Appearance Engine"), 1, {}};
}
Result<void> AppearanceModule::initialize(const ModuleContext &context) {
    context_ = context;
    service_ = std::make_unique<AppearanceService>(context.settings);
    return Result<void>::success();
}
Result<void> AppearanceModule::start() { return Result<void>::success(); }
void AppearanceModule::stop() {
    if (service_) service_->cancel(dynamic_cast<IAppearanceHost *>(context_.host));
}
void AppearanceModule::sessionChanged() {
    if (service_) service_->cancel(dynamic_cast<IAppearanceHost *>(context_.host));
}

} // namespace Mitaska
