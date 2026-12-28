#pragma once

#include "ChatArchiveTypes.h"

#include <QString>

#include <functional>

namespace Mitaska {

struct ArchiveHistoryPage final {
    QList<ArchivedMessage> messages;
    QString nextCursor;
    bool reachedBeginning = false;
    QString errorMessage;
};

using ArchiveHistoryCallback = std::function<void(const ArchiveHistoryPage &)>;

class IChatArchiveHost {
public:
    virtual ~IChatArchiveHost() = default;

    // Реализация использует штатное чтение истории обычных облачных чатов.
    // cursor == QString() означает начало предварительного архивирования.
    // Callback может быть вызван синхронно или асинхронно.
    virtual bool fetchHistory(
        const QString &accountKey,
        const QString &chatKey,
        const QString &cursor,
        int limit,
        ArchiveHistoryCallback callback,
        QString *errorMessage) = 0;
};

} // namespace Mitaska
