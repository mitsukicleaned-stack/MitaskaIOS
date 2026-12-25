#pragma once

#include "ChatArchiveTypes.h"

#include <QByteArray>

namespace Mitaska {

class ChatArchiveExporter final {
public:
    [[nodiscard]] static QByteArray exportChat(
        const ArchiveChatSummary &chat,
        const QList<ArchivedMessage> &messages,
        ArchiveExportFormat format);
};

} // namespace Mitaska
