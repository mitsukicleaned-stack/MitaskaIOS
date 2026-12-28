#pragma once
// Included only by the Telegram integration; no message content is collected.
#include "Mitaska/native/Desktop.h"
#include "data/data_folder.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "dialogs/dialogs_common.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "main/main_session.h"

namespace MitaskaDesktop {
inline void refreshSmartFolders(Main::Session &session,quint64 activePeer=0,
        std::optional<bool> activeDraft=std::nullopt) {
    QList<ChatMeta> rows;
    const auto collect = [&](not_null<Dialogs::MainList*> list,bool archived) {
        for (const auto &row : list->indexed()->all()) {
            const auto history=row->history();
            if (!history) continue;
            const auto peer=history->peer;
            const auto unread=history->chatListUnreadState();
            rows.push_back({
                peer->id.value, peer->name(),
                peer->isUser() ? (peer->isBot()?3:0) : (peer->isBroadcast()?2:1),
                archived, history->muted(), history->isPinnedDialog(0),
                unread.messages>0 || unread.chats>0 || unread.marks>0,
                unread.mentions>0,
                history->localDraft(MsgId(),PeerId())!=nullptr
                    || history->cloudDraft(MsgId(),PeerId())!=nullptr,
                history->chatListTimeId()
            });
        }
    };
    collect(session.data().chatsList(),false);
    if (const auto archive=session.data().folderLoaded(Data::Folder::kId))
        collect(archive->chatsList(),true);
    updateFolders(session.uniqueId(),rows,activePeer,activeDraft);
}
}
