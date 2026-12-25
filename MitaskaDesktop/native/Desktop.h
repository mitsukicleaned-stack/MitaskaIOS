#pragma once
#include <QString>
#include <functional>
namespace MitaskaDesktop {
enum class Action { Typing, Voice, Round, Video, Upload, Cancel, Incoming, VoiceReceived, RoundReceived, VideoReceived };
void switchAccount(quint64 id);
void observe(quint64 id,quint64 peer,Action action);
void open(quint64 id,quint64 peer=0,std::function<void(QString)> insert={});
}
namespace MitaskaDesktop {
void navigate(quint64 account, quint64 window, quint64 peer, QString name, int kind, qint64 message,
    std::function<bool(quint64,qint64,bool)> jump);
}
