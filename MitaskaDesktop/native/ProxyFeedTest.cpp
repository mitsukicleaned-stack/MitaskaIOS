#include "ProxyFeed.h"
#include <QCoreApplication>
#include <QDebug>
using namespace MitaskaDesktop;
#define VERIFY(x) do{if(!(x)){qWarning("proxy feed test failed at %d",__LINE__);return 1;}}while(false)
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    const QByteArray secret="1234567890abcdef1234567890abcdef";
    auto url=[&](QByteArray ip,QByteArray port="443"){return QByteArray("https://t.me/proxy?server=")+ip+"&amp;port="+port+"&amp;secret="+secret+"\n";};
    const auto rows=parseProxyFeed(url("8.8.8.8")+url("8.8.8.8")+url("1.1.1.1")+
        url("127.0.0.1")+url("10.0.0.1")+url("100.64.1.1")+url("172.16.0.1")+
        url("192.168.1.1")+url("203.0.113.1")+url("224.0.0.1")+url("198.18.1.1")+url("999.8.8.8")+url("8.8.4.4","22"));
    VERIFY(rows.size()==2);
    VERIFY(betterProxyPing(40,-1) && betterProxyPing(40,100) && !betterProxyPing(100,40));
    VERIFY(!betterProxyPing(-1,40) && !betterProxyPing(40,40));
    VERIFY(parseProxyFeed(QByteArray(kProxyFeedBytes+1,'x')).isEmpty());
    const auto first=rows[0].fingerprint(),second=rows[1].fingerprint();
    const auto now=qint64(10000000);
    auto plan=planProxyRefresh(rows,{},QString(),0,{}, {},now);
    VERIFY(plan.add.size()==2 && plan.managed.size()==2 && plan.remove.isEmpty());
    // User manually added one endpoint; only discovery-introduced entries are managed.
    plan=planProxyRefresh(rows,{first},first,1,{}, {},now);
    VERIFY(plan.add.size()==1 && plan.add[0].fingerprint()==second && !plan.managed.contains(first));
    // User removed second: even though the same feed still contains it, suppress re-addition.
    auto removed=planProxyRefresh(rows,{first},first,1,plan.managed,{},now+1);
    VERIFY(removed.add.isEmpty() && removed.suppressed.contains(second));
    const auto stale=now-kProxyStaleSeconds-1;
    auto pruned=planProxyRefresh({rows[0]}, {first,second,QStringLiteral("manual")}, first,3,{{second,stale}}, {},now);
    VERIFY(pruned.remove.contains(second) && !pruned.remove.contains(first) && !pruned.remove.contains("manual"));
    auto noFeed=planProxyRefresh({}, {first,second,QStringLiteral("manual")}, first,3,{{second,stale}}, {},now);
    VERIFY(noFeed.remove.isEmpty());
    auto selected=planProxyRefresh({rows[0]}, {first,second,QStringLiteral("manual")}, second,3,{{second,stale}}, {},now);
    VERIFY(selected.remove.isEmpty());
    auto full=planProxyRefresh(rows,{},QString(),kProxyListLimit,{}, {},now);
    VERIFY(full.add.isEmpty());
    return 0;
}
