#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

namespace Mitaska {

struct ArchiveSettings final {
    bool enabled = false;
    qint64 maximumBytes = 256 * 1024 * 1024;
};

struct ArchivedMessage final {
    QString accountKey;
    QString chatKey;
    QString messageKey;
    QString senderTitle;
    QString text;
    QString contentDescription;
    QDateTime sentAtUtc;
    bool outgoing = false;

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

    [[nodiscard]] qint64 estimatedBytes() const {
        return qint64(text.size() + contentDescription.size()
            + senderTitle.size()) * 2 + 512;
    }
};

struct ArchiveChatSummary final {
    QString accountKey;
    QString chatKey;
    QString title;
    bool cloudAvailable = true;
    bool automaticAppend = true;
    int messageCount = 0;
    qint64 estimatedBytes = 0;
    QDateTime updatedAtUtc;
};

struct ArchiveSearchResult final {
    QString chatKey;
    QString chatTitle;
    ArchivedMessage message;
};

enum class ArchiveExportFormat {
    Html,
    Json,
    Text
};

} // namespace Mitaska
