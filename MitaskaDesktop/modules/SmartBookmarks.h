#pragma once
#include "MitaskaCore.h"
#include <QList>

namespace Mitaska {

struct MessageReference {
    QString accountId;
    QString peerId;
    QString topicId;
    qint64 messageId = 0;
    bool operator==(const MessageReference &) const = default;
};

enum class BookmarkAvailability { Available, TemporarilyUnavailable, Deleted, Inaccessible };

class ISmartBookmarkHost {
public:
    virtual ~ISmartBookmarkHost() = default;
    virtual BookmarkAvailability availability(const MessageReference &reference) = 0;
    virtual Result<void> showMessage(const MessageReference &reference) = 0;
};

struct SmartBookmark {
    QString id;
    MessageReference reference;
    QString collectionId;
    QStringList tags;
    qint64 createdAt = 0;
};

class SmartBookmarkService {
public:
    explicit SmartBookmarkService(SettingsManager *settings);
    void reload();
    Result<QString> add(const MessageReference &reference, const QString &collectionId,
                        const QStringList &tags, ISmartBookmarkHost *host);
    Result<void> remove(const QString &id);
    Result<void> pruneUnavailable(ISmartBookmarkHost *host);
    Result<void> open(const QString &id, ISmartBookmarkHost *host);
    QList<SmartBookmark> list(const QString &query = {}) const;

private:
    Result<void> save();
    SettingsManager *settings_;
    QList<SmartBookmark> bookmarks_;
};

class SmartBookmarksModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    std::unique_ptr<SmartBookmarkService> service_;
};

} // namespace Mitaska
