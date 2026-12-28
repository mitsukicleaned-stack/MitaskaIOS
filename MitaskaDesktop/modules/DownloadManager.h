#pragma once
#include "MitaskaCore.h"
#include <QList>
#include <optional>

namespace Mitaska {

enum class DownloadStatus { Pending, Active, Paused, Completed, Failed, Cancelled };

struct DownloadRequest {
    QString accountId;
    QString peerId;
    QString mediaReference;
    QString displayName;
    QString mediaType;
    int priority = 0;
    QString destinationPath; // in-memory only, picked explicitly by the user
};

struct DownloadItem {
    QString id;
    DownloadRequest request;
    DownloadStatus status = DownloadStatus::Pending;
    QString nativeId;
    QString error;
    qint64 createdAt = 0;
    qint64 ready = 0;
    qint64 total = 0;
};

struct NativeDownload {
    QString nativeId;
    QString accountId;
    QString peerId;
    QString mediaReference;
    QString displayName;
    QString mediaType;
    bool paused = false;
    qint64 ready = 0;
    qint64 total = 0;
};

struct NativeDownloadCapabilities {
    bool pause = false;
    bool resume = false;
    bool cancel = false;
    bool speedLimit = false;
    int maxParallel = 1;
};

class IDownloadHost {
public:
    virtual ~IDownloadHost() = default;
    virtual NativeDownloadCapabilities capabilities() const = 0;
    virtual QList<NativeDownload> activeDownloads(const QString &accountId) = 0;
    virtual Result<QString> start(const DownloadRequest &request) = 0;
    virtual Result<void> pause(const QString &nativeId) = 0;
    virtual Result<void> resume(const QString &nativeId) = 0;
    virtual Result<void> cancel(const QString &nativeId) = 0;
    virtual Result<void> setSpeedLimit(int kibPerSecond) = 0;
    // nullopt: still running or no terminal evidence available.
    virtual std::optional<Result<void>> completion(const QString &nativeId) { Q_UNUSED(nativeId); return std::nullopt; }
};

class DownloadManagerService {
public:
    explicit DownloadManagerService(SettingsManager *settings);
    void reload(IDownloadHost *host);
    Result<QString> enqueue(const DownloadRequest &request, IDownloadHost *host);
    Result<void> pause(const QString &id, IDownloadHost *host);
    Result<void> resume(const QString &id, IDownloadHost *host);
    Result<void> cancel(const QString &id, IDownloadHost *host);
    Result<void> retry(const QString &id, IDownloadHost *host);
    void finished(const QString &nativeId, const QString &failure, IDownloadHost *host);
    void clearHistory();
    QList<DownloadItem> items() const;
    QList<DownloadItem> history() const;
    Result<void> setParallel(int value, IDownloadHost *host=nullptr);
    Result<void> setPriority(const QString &id,int priority,IDownloadHost *host);
    void reconcile(IDownloadHost *host);
    int parallel() const;

private:
    void pump(IDownloadHost *host);
    Result<void> saveHistory();
    SettingsManager *settings_;
    QList<DownloadItem> items_;
    QList<DownloadItem> history_;
    QString accountId_;
    int parallel_ = 2;
};

class DownloadManagerModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    ModuleContext context_;
    std::unique_ptr<DownloadManagerService> service_;
};

} // namespace Mitaska
