#pragma once

#include <QDateTime>
#include <QString>

namespace Mitaska {

struct DeletedArchiveSettings final {
    bool enabled = false;
    int retentionDays = 30;
    qint64 maximumBytes = 64 * 1024 * 1024;
};

struct DeletedMessageCapture final {
    QString accountKey;
    QString chatKey;
    QString messageKey;
    QString senderKey;
    QString chatTitle;
    QString text;
    QString contentDescription;
    QDateTime sentAtUtc;
    QDateTime firstSeenAtUtc;

    bool ordinaryCloudMessage = false;
    bool secretChat = false;
    bool selfDestructing = false;
    bool oneTimeMedia = false;
    bool protectedContent = false;

    [[nodiscard]] bool eligible() const {
        return ordinaryCloudMessage
            && !secretChat
            && !selfDestructing
            && !oneTimeMedia
            && !protectedContent;
    }
};

struct DeletedMessageRecord final {
    QString accountKey;
    QString chatKey;
    QString messageKey;
    QString senderKey;
    QString chatTitle;
    QString text;
    QString contentDescription;
    QDateTime sentAtUtc;
    QDateTime firstSeenAtUtc;
    QDateTime deletedAtUtc;

    [[nodiscard]] bool isDeleted() const {
        return deletedAtUtc.isValid();
    }

    [[nodiscard]] qint64 estimatedBytes() const {
        return qint64(text.size() + contentDescription.size()
            + chatTitle.size() + senderKey.size()) * 2 + 512;
    }
};

} // namespace Mitaska
