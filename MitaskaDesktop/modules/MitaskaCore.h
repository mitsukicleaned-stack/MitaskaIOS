#pragma once
#include <QObject>
#include <QJsonArray>
#include <QSet>
#include <QDateTime>

#include <QJsonObject>
#include <QJsonValue>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <functional>
#include <memory>
#include <variant>
#include <vector>

namespace Mitaska {

enum class ErrorCode {
    InvalidArgument, NotFound, AlreadyExists, Storage, Dependency,
    State, Capacity, Permission, Unavailable, Validation
};

struct Error {
    ErrorCode code = ErrorCode::State;
    QString message;
};

template<typename T>
class Result {
public:
    static Result success(T value) { return Result(std::move(value)); }
    static Result failure(Error error) { return Result(std::move(error)); }
    bool ok() const { return std::holds_alternative<T>(data_); }
    const T &value() const { return std::get<T>(data_); }
    T &value() { return std::get<T>(data_); }
    const Error &error() const { return std::get<Error>(data_); }
private:
    explicit Result(T value) : data_(std::move(value)) {}
    explicit Result(Error error) : data_(std::move(error)) {}
    std::variant<T, Error> data_;
};

template<>
class Result<void> {
public:
    static Result success() { return Result(); }
    static Result failure(Error error) { Result r; r.error_=std::move(error); r.ok_=false; return r; }
    bool ok() const { return ok_; }
    const Error &error() const { return error_; }
private:
    Result() = default;
    Error error_;
    bool ok_ = true;
};

inline Error error(ErrorCode code, const QString &message) {
    return {code, message};
}

enum class SettingScope { Device, Account };
enum class ModuleState { Registered, Initialized, Running, Stopped, Failed };

class ISettingsStorage {
public:
    virtual ~ISettingsStorage() = default;
    virtual Result<QByteArray> read(const QString &key) = 0;
    virtual Result<void> write(const QString &key, const QByteArray &value) = 0;
    virtual Result<void> remove(const QString &key) = 0;
};

class IMitaskaHost {
public:
    virtual ~IMitaskaHost() = default;
};

class SettingsManager {
public:
    using Migration = std::function<Result<QJsonObject>(const QJsonObject &, int)>;
    using Validator = std::function<Result<void>(const QJsonObject &)>;

    struct Schema {
        int version = 1;
        QJsonObject defaults;
        Migration migrate;
        Validator validate;
    };

    explicit SettingsManager(ISettingsStorage *storage);
    Result<void> registerSchema(const QString &id, Schema schema);
    Result<void> loadDevice();
    Result<void> loadAccount(const QString &accountId);
    void unloadAccount();
    QString accountId() const;
    QJsonValue value(SettingScope scope, const QString &key) const;
    Result<void> set(SettingScope scope, const QString &key, const QJsonValue &value);
    Result<void> reset(SettingScope scope);

private:
    Result<QJsonObject> load(const QString &key, const Schema &schema);
    Result<void> save(SettingScope scope);
    QString accountKey() const;

    ISettingsStorage *storage_;
    QHash<QString, Schema> schemas_;
    QJsonObject device_;
    QJsonObject account_;
    QString accountId_;
};

struct ModuleDescriptor {
    QString id;
    QString name;
    int version = 1;
    QStringList dependencies;
};

struct ModuleContext {
    SettingsManager *settings = nullptr;
    IMitaskaHost *host = nullptr;
    QString accountId;
    bool locked = true;
};

class IMitaskaModule {
public:
    virtual ~IMitaskaModule() = default;
    virtual ModuleDescriptor descriptor() const = 0;
    virtual Result<void> initialize(const ModuleContext &context) = 0;
    virtual Result<void> start() = 0;
    virtual void stop() = 0;
    virtual void sessionChanged() = 0;
};

class ModuleManager {
public:
    struct Entry {
        std::shared_ptr<IMitaskaModule> module;
        ModuleDescriptor descriptor;
        ModuleContext context;
        ModuleState state = ModuleState::Registered;
    };

    Result<void> add(std::unique_ptr<IMitaskaModule> module,
                     SettingsManager *settings, IMitaskaHost *host);
    Result<void> initialize();
    Result<void> enable(const QString &id);
    Result<void> disable(const QString &id);
    Result<void> changeSession(const QString &accountId, bool locked);
    void stopAll();
    bool isRunning(const QString &id) const;
    QStringList runningIds() const;

private:
    Result<void> activate(const QString &id, QStringList &visiting,
                          std::vector<IMitaskaModule *> &activated);
    Result<void> activateEnabled();
    void stopEntry(Entry &entry);
    Result<void> setEnabled(const QString &id, bool enabled);
    QStringList enabledIds() const;

    QHash<QString, Entry> entries_;
    QStringList activationOrder_;
    SettingsManager *settings_ = nullptr;
    IMitaskaHost *host_ = nullptr;
    bool initialized_ = false;
};

class MitaskaCore {
public:
    MitaskaCore(ISettingsStorage *storage, IMitaskaHost *host);
    Result<void> addModule(std::unique_ptr<IMitaskaModule> module);
    Result<void> initialize();
    Result<void> unlockAccount(const QString &accountId);
    void lock();
    void logout();
    SettingsManager &settings();
    ModuleManager &modules();

private:
    IMitaskaHost *host_;
    SettingsManager settings_;
    ModuleManager modules_;
};

} // namespace Mitaska
Mitaska::Result<void> registerMitaskaModules(Mitaska::MitaskaCore &core);
