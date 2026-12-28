#pragma once
#include <QCryptographicHash>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QList>
#include <QByteArray>

namespace MitaskaDesktop {
constexpr qsizetype kProxyFeedBytes=512*1024;
constexpr qsizetype kManagedProxyLimit=64;
constexpr qsizetype kProxyListLimit=128;
constexpr qint64 kProxyStaleSeconds=7*24*60*60;
inline bool betterProxyPing(int candidate,int current) {return candidate>=0 && (current<0 || candidate<current);}
struct ProxyCandidate {
    QString host;
    quint16 port;
    QString secret;
    QString fingerprint()const {
        return QString::fromLatin1(QCryptographicHash::hash((host+QLatin1Char(':')+QString::number(port)+QLatin1Char(':')+secret.toLower()).toUtf8(),QCryptographicHash::Sha256).toHex());
    }
};
inline bool publicIpv4(const QString &host) {
    const auto parts=host.split(QLatin1Char('.'));
    if(parts.size()!=4)return false;
    quint32 value=0;
    for(const auto &part:parts) {
        bool ok=false;const auto octet=part.toUInt(&ok);
        if(!ok || octet>255 || part!=QString::number(octet))return false;
        value=(value<<8)|octet;
    }
    const auto a=value>>24,b=(value>>16)&255,c=(value>>8)&255;
    if(a==0 || a==10 || a==127 || a>=224)return false;
    if(a==100 && b>=64 && b<=127)return false;
    if(a==169 && b==254)return false;
    if(a==172 && b>=16 && b<=31)return false;
    if(a==192 && (b==168 || (b==0 && (c==0 || c==2)) || (b==88 && c==99)))return false;
    if(a==198 && (b==18 || b==19 || (b==51 && c==100)))return false;
    if(a==203 && b==0 && c==113)return false;
    return true;
}
inline QList<ProxyCandidate> parseProxyFeed(const QByteArray &body) {
    QList<ProxyCandidate> result;
    if(body.isEmpty() || body.size()>kProxyFeedBytes)return result;
    auto text=QString::fromUtf8(body);
    text.replace(QStringLiteral("&amp;"),QStringLiteral("&"));
    text.replace(QStringLiteral("&#38;"),QStringLiteral("&"));
    static const QRegularExpression link(QStringLiteral(R"((?:https://t\.me/|tg://)proxy\?server=([0-9.]{7,15})&port=(443|80|8443|8880|2053|2083|2087|2096)&secret=([a-fA-F0-9]{32}|dd[a-fA-F0-9]{32}|ee[a-fA-F0-9]{32}(?:[a-fA-F0-9]{2}){1,128})(?=[\s"<>#&']|$))"));
    auto matches=link.globalMatch(text);
    QSet<QString> keys;
    while(matches.hasNext() && result.size()<1024) {
        const auto m=matches.next();
        ProxyCandidate candidate{m.captured(1),quint16(m.captured(2).toUInt()),m.captured(3).toLower()};
        if(!publicIpv4(candidate.host))continue;
        const auto key=candidate.fingerprint();
        if(keys.contains(key))continue;
        keys.insert(key);result.append(std::move(candidate));
    }
    return result;
}
struct ProxyPlan {
    QList<ProxyCandidate> add;
    QSet<QString> remove;
    QHash<QString,qint64> managed;
    QHash<QString,qint64> suppressed;
};
inline ProxyPlan planProxyRefresh(const QList<ProxyCandidate> &incoming,const QSet<QString> &existing,
        const QString &selected,qsizetype totalCount,QHash<QString,qint64> managed,
        QHash<QString,qint64> suppressed,qint64 now) {
    ProxyPlan plan{{},{},std::move(managed),std::move(suppressed)};
    // Distinguish user removal from pruning: never silently re-add an endpoint
    // removed by the user. Seeds/manual entries are not marked as managed.
    const auto previous=plan.managed;
    for(auto i=previous.cbegin();i!=previous.cend();++i) if(!existing.contains(i.key())) {
        plan.suppressed.insert(i.key(),now);plan.managed.remove(i.key());
    }
    for(const auto &candidate:incoming) {
        const auto key=candidate.fingerprint();
        if(plan.managed.contains(key))plan.managed[key]=now;
    }
    if(incoming.isEmpty())return plan; // no pruning on failed/empty feeds
    const auto refreshed=plan.managed;
    for(auto i=refreshed.cbegin();i!=refreshed.cend();++i) {
        if(i.key()!=selected && existing.contains(i.key()) && totalCount-plan.remove.size()>2
            && now-i.value()>=kProxyStaleSeconds) {
            plan.remove.insert(i.key());plan.managed.remove(i.key());
        }
    }
    QSet<QString> added;
    for(const auto &candidate:incoming) {
        if(plan.managed.size()>=kManagedProxyLimit || totalCount-plan.remove.size()+plan.add.size()>=kProxyListLimit)break;
        const auto key=candidate.fingerprint();
        if(existing.contains(key)||added.contains(key)||plan.suppressed.contains(key))continue;
        plan.add.append(candidate);added.insert(key);plan.managed.insert(key,now);
    }
    // Keep tombstones bounded; retire only the oldest entries when over limit.
    while(plan.suppressed.size()>1024) {
        auto oldest=plan.suppressed.begin();
        for(auto i=plan.suppressed.begin();i!=plan.suppressed.end();++i)if(i.value()<oldest.value())oldest=i;
        plan.suppressed.erase(oldest);
    }
    return plan;
}
}
