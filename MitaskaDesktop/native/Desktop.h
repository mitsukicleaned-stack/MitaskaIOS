#pragma once
#include <QString>
#include <QList>
#include <functional>
#include <optional>
#include <memory>
#include "../history/DeletedMessageTypes.h"
namespace Mitaska { class IDownloadHost; struct DownloadRequest; }
class QObject;
namespace MitaskaDesktop {
enum class Action { Typing, Voice, Round, Video, Upload, Cancel, Incoming, VoiceReceived, RoundReceived, VideoReceived, MediaReceived };
// Account runtimes are independent; only unlocked, authenticated sessions are registered.
void activateAccount(quint64 id);
void forgetAccount(quint64 id);
void syncAccounts(const QList<quint64> &ids);
void shutdown();
void observe(quint64 id,quint64 peer,Action action);
void closePanel(quint64 id);
void open(quint64 id,quint64 peer=0,std::function<void(QString)> insert={},bool context=false);
}
namespace MitaskaDesktop {
struct ChatMeta {
    quint64 peer;
    QString title;
    int kind;
    bool archived,muted,pinned,unread,mentions,draft;
    qint64 order;
};
void updateFolders(quint64 account,const QList<ChatMeta> &rows,quint64 activePeer=0,
    std::optional<bool> activeDraft=std::nullopt);
void recordVisit(quint64 account,quint64 window,quint64 peer,qint64 message);
void closeWindow(quint64 account,quint64 window);
void navigate(quint64 account, quint64 window, quint64 peer, QString name, int kind, qint64 message,
    std::function<bool(quint64,qint64,bool)> jump);
}
namespace MitaskaDesktop {
bool inFocus(quint64 id);
void receiveText(quint64 id,quint64 peer,qint64 msg,QString title,QString text,qint64 sent,bool outgoing);
void deleted(quint64 id,quint64 peer,qint64 msg);
bool archiveSelected(quint64 id,quint64 peer);
void receiveAttachment(quint64 id,quint64 peer,qint64 msg,QString title,QString text,
    qint64 sent,bool outgoing,Mitaska::ArchivedAttachment attachment);
// Read-only view data for an enabled, unlocked personal chat. No cloud IDs
// are created or reused to display copies.
struct InlineDeletedCopy {
    qint64 originalId=0;
    qint64 sent=0;
    QString text;
    bool outgoing=false;
    Mitaska::ArchivedAttachment attachment;
};
QList<InlineDeletedCopy> inlineDeletedCopies(quint64 id,quint64 peer);
quint64 inlineDeletedRevision(quint64 id,quint64 peer);
using DraftResult=std::function<void(QString,QString)>; // translated text, diagnostic
using DraftRequest=std::function<void(QObject*,DraftResult)>;
using DraftReplace=std::function<bool(QString)>;
void tools(quint64 id,std::function<void()> translate,std::function<void()> downloads,
    std::function<bool(bool)> applyAutoTranslation={},DraftRequest requestDraft={},DraftReplace replaceDraft={},
    std::function<void()> chooseTranslationLanguage={});
struct ConnectStatus {bool enabled=false;QString detail;int managed=0,total=0;qint64 lastSuccess=0;};
void connectTools(quint64 id,std::function<ConnectStatus()> status,
    std::function<bool(bool)> enable,std::function<void()> refresh);
void setAppearanceHost(quint64 id,std::function<void()> openNativeSettings);
void attachDownloadHost(quint64 id,std::shared_ptr<Mitaska::IDownloadHost> host);
QString enqueueDownload(quint64 id,const Mitaska::DownloadRequest &request);
bool autoTranslationEnabled(quint64 id,quint64 peer);
bool setAutoTranslationEnabled(quint64 id,quint64 peer,bool enabled);
}
