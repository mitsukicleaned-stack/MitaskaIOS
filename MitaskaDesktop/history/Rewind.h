#pragma once
#include <QString>
#include <QList>
#include <QHash>
#include <optional>
#include <functional>
#include <algorithm>
namespace Mitaska {
struct ReadingPoint {
    QString account, chat, topic;
    qint64 message = 0;
    int offset = 0;
    bool operator==(const ReadingPoint&) const = default;
};
class Rewind {
    struct Trail { QList<ReadingPoint> past, future; };
    QHash<QString,Trail> windows;
    QString active;
    int limit = 10;
    bool valid(const ReadingPoint &p) const {
        return !active.isEmpty() && p.account==active && !p.chat.isEmpty() && p.message!=0;
    }
    void append(QList<ReadingPoint> &list,const ReadingPoint &p) {
        if(list.isEmpty() || list.last()!=p) list.append(p);
        while(list.size()>limit) list.removeFirst();
    }
public:
    void session(QString account={}) { windows.clear(); active=account; }
    void close(const QString &window) { windows.remove(window); }
    void setLimit(int value) {
        limit=std::clamp(value,1,100);
        for(auto &t:windows) for(auto *l:{&t.past,&t.future})
            while(l->size()>limit) l->removeFirst();
    }
    void leave(const QString &window,const ReadingPoint &p) {
        if(window.isEmpty() || !valid(p)) return;
        auto &t=windows[window]; append(t.past,p); t.future.clear();
    }
    enum class Direction { Back, Forward };
    std::optional<ReadingPoint> move(const QString &window,const ReadingPoint &current,
            Direction direction,const std::function<bool(const ReadingPoint&)> &available) {
        if(!valid(current)||!windows.contains(window)||!available) return {};
        auto &t=windows[window];
        auto &from=direction==Direction::Back?t.past:t.future;
        while(!from.isEmpty()) {
            auto target=from.takeLast();
            if(target==current || !valid(target) || !available(target)) continue;
            append(direction==Direction::Back?t.future:t.past,current);
            return target;
        }
        return {};
    }
};
}
