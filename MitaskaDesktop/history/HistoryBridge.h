#pragma once
#include "../modules/MitaskaCore.h"
#include "Rewind.h"
#include "ChatArchiveModule.h"
#include "DeletedMessagesModule.h"
#include "RecordingModule.h"
namespace Mitaska {
// Controller keeps only non-owning pointers. Disconnect events on nullptr.
struct HistoryPort {
    Rewind *rewind = nullptr;
    RecordingModule *recording = nullptr;
    DeletedMessagesModule *deleted = nullptr;
    ChatArchiveModule *archive = nullptr;
    IProtectedStorage *storage = nullptr;
    IArchiveVault *vault = nullptr;
    IChatArchiveHost *host = nullptr;
};
Result<void> registerHistory(MitaskaCore &core, std::shared_ptr<HistoryPort> port);
}
