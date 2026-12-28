#pragma once

#include <QDateTime>
#include <QByteArray>
#include <QString>

namespace Mitaska {

struct DeletedArchiveSettings final {
    bool enabled = false;
    int retentionDays = 30;
    qint64 maximumBytes = 64 * 1024 * 1024;
};

// Only ordinary, complete, already-local voice/round bytes. Never stores file
// references, access hashes, paths or instructions to download from Telegram.
struct ArchivedAttachment final {
    enum class Kind : int { None=0, Voice=1, Round=2 };
    static constexpr qint64 MaxBytes=8*1024*1024;
    Kind kind=Kind::None;
    qint64 durationMs=0;
    int width=0, height=0;
    QByteArray bytes;

    [[nodiscard]] bool validMetadata() const {
        return durationMs>=0 && durationMs<=60*60*1000
            && ((kind==Kind::Voice && !width && !height)
                || (kind==Kind::Round && width>0 && height>0
                    && width<=2048 && height<=2048));
    }
    [[nodiscard]] bool playable() const {
        if(!validMetadata() || bytes.isEmpty() || bytes.size()>MaxBytes)return false;
        return kind==Kind::Voice ? bytes.startsWith("OggS")
            : bytes.size()>=12 && bytes.mid(4,4)=="ftyp";
    }
    [[nodiscard]] qint64 estimatedBytes() const {
        return (qint64(bytes.size())+2)/3*4 + 128;
    }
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
    ArchivedAttachment attachment;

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
    ArchivedAttachment attachment;

    [[nodiscard]] bool isDeleted() const {
        return deletedAtUtc.isValid();
    }

    [[nodiscard]] qint64 estimatedBytes() const {
        return qint64(text.size() + contentDescription.size()
            + chatTitle.size() + senderKey.size()) * 2 + 512 + attachment.estimatedBytes();
    }
};

} // namespace Mitaska
