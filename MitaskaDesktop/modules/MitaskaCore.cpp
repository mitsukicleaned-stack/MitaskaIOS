#include "MitaskaCore.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace Mitaska {
namespace {

constexpr auto kDeviceKey = "mitaska.settings.device.v1";
constexpr auto kAccountPrefix = "mitaska.settings.account.v1.";
constexpr auto kEnabledModules = "core.enabledModules";

QByteArray serialize(const QJsonObject &values, int version) {
    return QJsonDocument(QJsonObject{
        {"version", version}, {"values", values}
    }).toJson(QJsonDocument::Compact);
}

QJsonArray stringArray(const QStringList &items) {
    QJsonArray result;
    for (const auto &item : items) result.append(item);
    return result;
}

} // namespace

SettingsManager::SettingsManager(ISettingsStorage *storage) : storage_(storage) {}

Result<void> SettingsManager::registerSchema(const QString &id, Schema schema) {
    if (!storage_ || id.isEmpty() || schema.version < 1)
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Invalid settings schema"));
    if (schemas_.contains(id))
        return Result<void>::failure(error(ErrorCode::AlreadyExists, id));
    schemas_.insert(id, std::move(schema));
    return Result<void>::success();
}

Result<QJsonObject> SettingsManager::load(const QString &key, const Schema &schema) {
    const auto raw = storage_->read(key);
    if (!raw.ok()) {
        if (raw.error().code != ErrorCode::NotFound)
            return Result<QJsonObject>::failure(raw.error());
        const auto saved = storage_->write(key, serialize(schema.defaults, schema.version));
        if (!saved.ok()) return Result<QJsonObject>::failure(saved.error());
        return Result<QJsonObject>::success(schema.defaults);
    }

    QJsonParseError parseError{};
    const auto document = QJsonDocument::fromJson(raw.value(), &parseError);
    auto root = document.object();
    if (parseError.error != QJsonParseError::NoError ||
        !document.isObject() || !root.value("values").isObject() ||
        !root.value("version").isDouble()) {
        const auto quarantined = storage_->write(key + ".quarantine", raw.value());
        if (!quarantined.ok()) return Result<QJsonObject>::failure(quarantined.error());
        const auto saved = storage_->write(key, serialize(schema.defaults, schema.version));
        if (!saved.ok()) return Result<QJsonObject>::failure(saved.error());
        return Result<QJsonObject>::success(schema.defaults);
    }

    auto values = root.value("values").toObject();
    auto version = root.value("version").toInt();
    if (version < 1 || version > schema.version) {
        // A newer client may contain settings this version cannot safely read.
        return Result<QJsonObject>::failure(error(ErrorCode::Validation, "Unsupported settings version"));
    }

    while (version < schema.version) {
        if (!schema.migrate) {
            return Result<QJsonObject>::failure(
                error(ErrorCode::Validation, "Missing settings migration"));
        }
        auto migrated = schema.migrate(values, version);
        if (!migrated.ok()) return Result<QJsonObject>::failure(migrated.error());
        values = migrated.value();
        ++version;
    }

    if (schema.validate) {
        const auto valid = schema.validate(values);
        if (!valid.ok()) {
            const auto quarantined = storage_->write(key + ".quarantine", raw.value());
            if (!quarantined.ok()) return Result<QJsonObject>::failure(quarantined.error());
            const auto saved = storage_->write(key, serialize(schema.defaults, schema.version));
            if (!saved.ok()) return Result<QJsonObject>::failure(saved.error());
            return Result<QJsonObject>::success(schema.defaults);
        }
    }

    for (auto it = schema.defaults.constBegin(); it != schema.defaults.constEnd(); ++it)
        if (!values.contains(it.key())) values.insert(it.key(), it.value());

    const auto saved = storage_->write(key, serialize(values, schema.version));
    if (!saved.ok()) return Result<QJsonObject>::failure(saved.error());
    return Result<QJsonObject>::success(values);
}

Result<void> SettingsManager::loadDevice() {
    auto loaded = load(kDeviceKey, schemas_.value(kDeviceKey));
    if (!loaded.ok()) return Result<void>::failure(loaded.error());
    device_ = loaded.value();
    return Result<void>::success();
}

QString SettingsManager::accountKey() const {
    return QString::fromLatin1(kAccountPrefix) +
        QString::fromLatin1(QCryptographicHash::hash(
            accountId_.toUtf8(), QCryptographicHash::Sha256).toHex());
}

Result<void> SettingsManager::loadAccount(const QString &accountId) {
    if (accountId.isEmpty())
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Empty account"));
    account_ = {};
    accountId_ = accountId;
    auto loaded = load(accountKey(), schemas_.value(
        "mitaska.settings.account.v1"));
    if (!loaded.ok()) {
        accountId_.clear();
        return Result<void>::failure(loaded.error());
    }
    account_ = loaded.value();
    return Result<void>::success();
}

void SettingsManager::unloadAccount() {
    account_ = {};
    accountId_.clear();
}

QString SettingsManager::accountId() const { return accountId_; }

QJsonValue SettingsManager::value(SettingScope scope, const QString &key) const {
    return scope == SettingScope::Device ? device_.value(key) : account_.value(key);
}

Result<void> SettingsManager::save(SettingScope scope) {
    if (scope == SettingScope::Device)
        return storage_->write(kDeviceKey, serialize(device_, schemas_.value(kDeviceKey).version));
    if (accountId_.isEmpty())
        return Result<void>::failure(error(ErrorCode::State, "No unlocked account"));
    return storage_->write(accountKey(), serialize(account_, schemas_.value("mitaska.settings.account.v1").version));
}

Result<void> SettingsManager::set(
        SettingScope scope, const QString &key, const QJsonValue &newValue) {
    if (key.isEmpty())
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Empty setting"));
    if (scope == SettingScope::Account && accountId_.isEmpty())
        return Result<void>::failure(error(ErrorCode::State, "No unlocked account"));
    // Account runtimes share device preferences. Refresh the encrypted blob
    // before editing one key so a second open panel cannot lose unrelated keys.
    if(scope==SettingScope::Device) {
        const auto loaded=loadDevice();if(!loaded.ok())return loaded;
    }
    auto &target = scope == SettingScope::Device ? device_ : account_;
    const auto previous = target.value(key);
    target.insert(key, newValue);
    auto saved = save(scope);
    if (!saved.ok()) target.insert(key, previous);
    return saved;
}

Result<void> SettingsManager::reset(SettingScope scope) {
    if (scope == SettingScope::Account && accountId_.isEmpty())
        return Result<void>::failure(error(ErrorCode::State, "No unlocked account"));
    auto &target = scope == SettingScope::Device ? device_ : account_;
    const auto previous = target;
    target = schemas_.value(scope == SettingScope::Device
        ? kDeviceKey : "mitaska.settings.account.v1").defaults;
    const auto saved = save(scope);
    if (!saved.ok()) target = previous;
    return saved;
}

Result<void> ModuleManager::add(std::unique_ptr<IMitaskaModule> module,
        SettingsManager *settings, IMitaskaHost *host) {
    if (!module || initialized_)
        return Result<void>::failure(error(ErrorCode::State, "Invalid registration time"));
    const auto descriptor = module->descriptor();
    if (descriptor.id.isEmpty() || descriptor.version < 1)
        return Result<void>::failure(error(ErrorCode::InvalidArgument, "Invalid module"));
    if (entries_.contains(descriptor.id))
        return Result<void>::failure(error(ErrorCode::AlreadyExists, descriptor.id));
    entries_.insert(descriptor.id, Entry{
        std::move(module), descriptor,
        ModuleContext{settings, host, {}, true}, ModuleState::Registered
    });
    return Result<void>::success();
}

Result<void> ModuleManager::initialize() {
    if (entries_.isEmpty()) return Result<void>::failure(error(ErrorCode::State, "Empty registry"));
    if (initialized_) return Result<void>::success();
    settings_ = entries_.isEmpty() ? settings_ : entries_.begin()->context.settings;
    host_ = entries_.isEmpty() ? host_ : entries_.begin()->context.host;
    for (auto &entry : entries_) {
        for (const auto &dependency : entry.descriptor.dependencies)
            if (!entries_.contains(dependency))
                return Result<void>::failure(error(ErrorCode::Dependency, dependency));
        auto initialized = entry.module->initialize(entry.context);
        if (!initialized.ok()) return initialized;
        entry.state = ModuleState::Initialized;
    }
    initialized_ = true;
    return activateEnabled();
}

Result<void> ModuleManager::activate(const QString &id, QStringList &visiting,
        std::vector<IMitaskaModule *> &activated) {
    auto &entry = entries_[id];
    if (entry.state == ModuleState::Running) return Result<void>::success();
    if (visiting.contains(id))
        return Result<void>::failure(error(ErrorCode::Dependency, "Dependency cycle"));
    visiting.append(id);
    for (const auto &dependency : entry.descriptor.dependencies) {
        auto result = activate(dependency, visiting, activated);
        if (!result.ok()) return result;
    }
    visiting.removeOne(id);
    auto started = entry.module->start();
    if (!started.ok()) {
        entry.state = ModuleState::Failed;
        return started;
    }
    entry.state = ModuleState::Running;
    activationOrder_.append(id);
    activated.push_back(entry.module.get());
    return Result<void>::success();
}

void ModuleManager::stopEntry(Entry &entry) {
    if (entry.state == ModuleState::Running) entry.module->stop();
    entry.state = ModuleState::Stopped;
    activationOrder_.removeAll(entry.descriptor.id);
}

void ModuleManager::stopAll() {
    const auto order = activationOrder_;
    for (auto it = order.crbegin(); it != order.crend(); ++it)
        if (entries_.contains(*it)) stopEntry(entries_[*it]);
    activationOrder_.clear();
}

QStringList ModuleManager::enabledIds() const {
    QStringList result;
    const auto values = settings_->value(SettingScope::Device, kEnabledModules).toArray();
    for (const auto &value : values) result.append(value.toString());
    return result;
}

Result<void> ModuleManager::setEnabled(const QString &id, bool enabled) {
    auto ids = enabledIds();
    ids.removeAll(id);
    if (enabled) ids.append(id);
    return settings_->set(SettingScope::Device, kEnabledModules, stringArray(ids));
}

Result<void> ModuleManager::activateEnabled() {
    if (settings_->accountId().isEmpty()) return Result<void>::success();
    std::vector<IMitaskaModule *> activated;
    for (const auto &id : enabledIds()) {
        if (!entries_.contains(id)) continue;
        QStringList visiting;
        auto result = activate(id, visiting, activated);
        if (!result.ok()) {
            for (auto it = activated.rbegin(); it != activated.rend(); ++it) stopEntry(entries_[(*it)->descriptor().id]);
            return result;
        }
    }
    return Result<void>::success();
}

Result<void> ModuleManager::enable(const QString &id) {
    if (!initialized_ || settings_->accountId().isEmpty()) return Result<void>::failure(error(ErrorCode::State, "Locked"));
    if (!entries_.contains(id))
        return Result<void>::failure(error(ErrorCode::NotFound, id));
    QStringList visiting;
    std::vector<IMitaskaModule *> activated;
    auto result = activate(id, visiting, activated);
    if (!result.ok()) {
        for (auto it = activated.rbegin(); it != activated.rend(); ++it) stopEntry(entries_[(*it)->descriptor().id]);
        return result;
    }
    const auto saved = setEnabled(id, true);
    if (!saved.ok()) {
        for (auto it = activated.rbegin(); it != activated.rend(); ++it)
            stopEntry(entries_[(*it)->descriptor().id]);
        return saved;
    }
    return Result<void>::success();
}

Result<void> ModuleManager::disable(const QString &id) {
    if (!initialized_)
        return Result<void>::failure(error(ErrorCode::State, "Not initialized"));
    if (!entries_.contains(id))
        return Result<void>::failure(error(ErrorCode::NotFound, id));

    bool changed = true;
    QStringList stopping{id};
    while (changed) {
        changed = false;
        for (const auto &entry : entries_) {
            if (stopping.contains(entry.descriptor.id))
                continue;
            for (const auto &dependency : entry.descriptor.dependencies) {
                if (stopping.contains(dependency)) {
                    stopping.append(entry.descriptor.id);
                    changed = true;
                    break;
                }
            }
        }
    }
    auto ids = enabledIds();
    for (const auto &stopped : stopping) ids.removeAll(stopped);
    const auto saved = settings_->set(SettingScope::Device, kEnabledModules, stringArray(ids));
    if (!saved.ok()) return saved;
    const auto order = activationOrder_;
    for (auto it = order.crbegin(); it != order.crend(); ++it)
        if (stopping.contains(*it)) stopEntry(entries_[*it]);
    return Result<void>::success();
}

Result<void> ModuleManager::changeSession(const QString &accountId, bool locked) {
    if (!initialized_) return Result<void>::failure(error(ErrorCode::State, "Not initialized"));
    stopAll();
    settings_->unloadAccount();
    const auto notifySession = [&](bool isLocked) {
        for (auto &entry : entries_) {
            entry.context.accountId = isLocked ? QString() : accountId;
            entry.context.locked = isLocked;
            entry.module->sessionChanged();
            entry.state = ModuleState::Initialized;
        }
    };
    if (!locked) {
        const auto loaded = settings_->loadAccount(accountId);
        if (!loaded.ok()) {
            notifySession(true);
            return loaded;
        }
    }
    notifySession(locked);
    const auto activated = activateEnabled();
    if (!activated.ok()) {
        stopAll();
        settings_->unloadAccount();
        notifySession(true);
    }
    return activated;
}

bool ModuleManager::isRunning(const QString &id) const {
    return entries_.contains(id) && entries_[id].state == ModuleState::Running;
}

QStringList ModuleManager::runningIds() const { return activationOrder_; }

MitaskaCore::MitaskaCore(ISettingsStorage *storage, IMitaskaHost *host)
    : host_(host), settings_(storage) {
    settings_.registerSchema(kDeviceKey, SettingsManager::Schema{
        1, QJsonObject{{kEnabledModules, QJsonArray{}}}, nullptr,
        [](const QJsonObject &values) -> Result<void> {
            if (!values.value(kEnabledModules).isArray())
                return Result<void>::failure(error(ErrorCode::Validation, "Invalid modules"));
            return Result<void>::success();
        }
    });
    settings_.registerSchema("mitaska.settings.account.v1", SettingsManager::Schema{
        1, {}, nullptr,
        [](const QJsonObject &) { return Result<void>::success(); }
    });
    Q_UNUSED(host)
}

Result<void> MitaskaCore::addModule(std::unique_ptr<IMitaskaModule> module) {
    return modules_.add(std::move(module), &settings_, host_);
}

Result<void> MitaskaCore::initialize() {
    auto loaded = settings_.loadDevice();
    if (!loaded.ok()) return loaded;
    return modules_.initialize();
}

Result<void> MitaskaCore::unlockAccount(const QString &accountId) {
    return modules_.changeSession(accountId, false);
}

void MitaskaCore::lock() { modules_.changeSession({}, true); }
void MitaskaCore::logout() { modules_.changeSession({}, true); }
SettingsManager &MitaskaCore::settings() { return settings_; }
ModuleManager &MitaskaCore::modules() { return modules_; }

} // namespace Mitaska
