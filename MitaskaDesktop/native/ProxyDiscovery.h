#pragma once
// Runs on the native Telegram application thread. Public feeds only, no account
// data sent, no redirects, no commands from feed content.
#include "Mitaska/native/ProxyFeed.h"
#include "Mitaska/native/Desktop.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/core_settings_proxy.h"
#include <QDir>
#include <QDateTime>
#include <QJsonParseError>
#include <QUrl>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>
#include <QRandomGenerator>
#include <algorithm>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace MitaskaDesktop {
class ProxyDiscovery;
inline QPointer<ProxyDiscovery> discovery;
inline int proxyEditors=0;
class ProxyDiscovery final:public QObject {
public:
    explicit ProxyDiscovery(bool fresh) {
        discovery=this;
        load(fresh);
        QObject::connect(&timer_,&QTimer::timeout,this,[this]{refresh();});
        timer_.start(15*60*1000);
        QTimer::singleShot(2000,this,[this]{refresh();});
    }
    ~ProxyDiscovery() override {
        enabled_=false;timer_.stop();
        if(active_) {QObject::disconnect(active_.data(),nullptr,this,nullptr);active_->abort();active_->deleteLater();active_=nullptr;}
        discovery=nullptr;
    }
    ConnectStatus status()const {
        return {enabled_,status_,int(managed_.size()),int(Core::App().settings().proxy().list().size()),lastSuccess_};
    }
    bool setEnabled(bool value) {
        if(!persist(value,managed_,suppressed_,lastSuccess_)) {
            status_=QStringLiteral("Не удалось записать настройку");return false;
        }
        enabled_=value;
        if(value)refresh();
        else {
            status_=QStringLiteral("Фоновое обновление выключено; существующие прокси сохранены");
            if(active_)active_->abort();
        }
        return true;
    }
    void editorChanged() {
        if(proxyEditors>0) {
            if(active_)active_->abort();
        } else if(enabled_)QTimer::singleShot(1000,this,[this]{refresh();});
    }
    void refresh() {
        if(active_ || cycling_)return;
        if(!enabled_)return;
        if(!eligible()) {
            status_=QStringLiteral("Ожидает активный MTProto и включённую ротацию; настройки вручную не меняются");return;
        }
        cycling_=true;index_=0;found_.clear();keys_.clear();status_=QStringLiteral("Проверяются публичные HTTPS-источники…");
        next();
    }
private:
    static constexpr int kVersion=1;
    static QString folder(){return QDir::homePath()+QStringLiteral("/AppData/Local/Mitaska/ConnectDiscovery");}
    static QString settingsPath(){return QDir(folder()).filePath(QStringLiteral("state.json"));}
    static QJsonObject encode(const QHash<QString,qint64> &map) {
        QJsonObject object;for(auto i=map.cbegin();i!=map.cend();++i)object.insert(i.key(),i.value());return object;
    }
    static QHash<QString,qint64> decode(const QJsonObject &object,qsizetype limit) {
        QHash<QString,qint64> map;
        static const QRegularExpression hex(QStringLiteral("^[a-f0-9]{64}$"));
        const auto now=QDateTime::currentSecsSinceEpoch();
        for(auto i=object.begin();i!=object.end() && map.size()<limit;++i) {
            const auto time=i.value().toInteger();
            if(hex.match(i.key()).hasMatch() && time>0 && time<=now+86400)map.insert(i.key(),time);
        }
        return map;
    }
    bool persist(bool enabled,const QHash<QString,qint64> &managed,const QHash<QString,qint64> &suppressed,qint64 stamp)const {
        if(!QDir().mkpath(folder()))return false;
        QSaveFile file(settingsPath());
        const auto bytes=QJsonDocument(QJsonObject{{"version",kVersion},{"enabled",enabled},
            {"managed",encode(managed)},{"suppressed",encode(suppressed)},{"lastSuccess",stamp}}).toJson(QJsonDocument::Compact);
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
    }
    void load(bool fresh) {
        QFile file(settingsPath());
        if(!file.exists()) {
            enabled_=fresh && persist(true,{}, {},0);
        } else if(file.open(QIODevice::ReadOnly) && file.size()<=256*1024) {
            QJsonParseError err{};const auto json=QJsonDocument::fromJson(file.readAll(),&err);
            if(err.error==QJsonParseError::NoError && json.isObject() && json.object().value("version").toInt()==kVersion) {
                const auto data=json.object();enabled_=data.value("enabled").toBool();
                managed_=decode(data.value("managed").toObject(),kManagedProxyLimit);
                suppressed_=decode(data.value("suppressed").toObject(),1024);
                lastSuccess_=qBound(qint64(0),data.value("lastSuccess").toInteger(),QDateTime::currentSecsSinceEpoch());
            }
        }
        status_=enabled_?QStringLiteral("Фоновое обновление включено"):QStringLiteral("Фоновое обновление выключено");
    }
    bool eligible()const {
        const auto &settings=Core::App().settings().proxy();
        return enabled_ && proxyEditors==0 && !Core::Quitting() && !Core::App().passcodeLocked()
            && settings.isEnabled() && settings.proxyRotationEnabled()
            && settings.selected().type==MTP::ProxyData::Type::Mtproto;
    }
    static MTP::ProxyData makeProxy(const ProxyCandidate &row) {
        MTP::ProxyData data;data.type=MTP::ProxyData::Type::Mtproto;data.host=row.host;data.port=row.port;data.password=row.secret;return data;
    }
    static QString fingerprint(const MTP::ProxyData &proxy) {
        if(proxy.type!=MTP::ProxyData::Type::Mtproto || !publicIpv4(proxy.host) || proxy.port>65535 || !proxy.port)return {};
        return ProxyCandidate{proxy.host,quint16(proxy.port),proxy.password}.fingerprint();
    }
    const QStringList sources_={
        QStringLiteral("https://raw.githubusercontent.com/tgmtproxy/telegram-mtproto-proxy-list/main/proxies.txt"),
        QStringLiteral("https://iwizard7.github.io/MTProxy_list/stable.txt"),
        QStringLiteral("https://raw.githubusercontent.com/shablin/mtproto-proxy/main/data/valid_proxy.txt"),
        QStringLiteral("https://raw.githubusercontent.com/kort0881/telegram-proxy-collector/main/verified/proxy_links_tme_clean.txt"),
        QStringLiteral("https://t.me/s/ProxyMTProto"),QStringLiteral("https://t.me/s/MTP_roto")};
    void next() {
        if(!eligible()) {cycling_=false;found_.clear();status_=QStringLiteral("Обновление приостановлено");return;}
        if(index_>=sources_.size() || found_.size()>=256) {finishRound();return;}
        const auto url=QUrl(sources_[index_++]);
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
        request.setTransferTimeout(8000);
        request.setRawHeader("Accept","text/plain, text/html");
        auto reply=network_.get(request);active_=reply;body_.clear();oversize_=false;
        QObject::connect(reply,&QIODevice::readyRead,this,[this,reply]{
            if(oversize_)return;
            body_.append(reply->read(kProxyFeedBytes+1-body_.size()));
            if(body_.size()>kProxyFeedBytes){oversize_=true;reply->abort();}
        });
        QObject::connect(reply,&QNetworkReply::finished,this,[this,reply,url]{
            if(!oversize_)body_.append(reply->read(kProxyFeedBytes+1-body_.size()));
            if(eligible() && !oversize_ && body_.size()<=kProxyFeedBytes && reply->error()==QNetworkReply::NoError
                && reply->url()==url && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200) {
                auto candidates=parseProxyFeed(body_);
                std::shuffle(candidates.begin(),candidates.end(),*QRandomGenerator::global());
                int accepted=0;
                for(const auto &row:candidates)if(accepted<64 && found_.size()<256 && !keys_.contains(row.fingerprint()) && makeProxy(row).valid()) {
                    keys_.insert(row.fingerprint());found_.append(row);++accepted;
                }
            }
            active_=nullptr;reply->deleteLater();body_.clear();
            QTimer::singleShot(0,this,[this]{next();});
        });
    }
    void finishRound() {
        cycling_=false;
        if(!eligible())return;
        if(found_.isEmpty()) {status_=QStringLiteral("Источники недоступны или не вернули проверяемые адреса; список не изменён");return;}
        auto &settings=Core::App().settings().proxy();
        QSet<QString> existing;
        for(const auto &proxy:settings.list())if(const auto key=fingerprint(proxy);!key.isEmpty())existing.insert(key);
        const auto now=QDateTime::currentSecsSinceEpoch();
        const auto plan=planProxyRefresh(found_,existing,fingerprint(settings.selected()),qsizetype(settings.list().size()),managed_,suppressed_,now);
        if(!persist(enabled_,plan.managed,plan.suppressed,now)) {
            status_=QStringLiteral("Не удалось сохранить список управляемых прокси; настройки не изменены");return;
        }
        managed_=plan.managed;suppressed_=plan.suppressed;lastSuccess_=now;
        int added=0,removed=0;
        const auto prior=settings.list();
        for(const auto &proxy:prior)if(proxy!=settings.selected() && plan.remove.contains(fingerprint(proxy)))
            if(settings.removeFromList(proxy))++removed;
        for(const auto &row:plan.add) {
            const auto proxy=makeProxy(row);
            if(proxy.valid() && settings.indexInList(proxy)<0) {settings.addToList(proxy);++added;}
        }
        if(added || removed) {
            Core::App().saveSettingsDelayed();
            Core::App().proxyRotationSettingsChanged();
        }
        status_=QStringLiteral("Источники обновлены: добавлено %1, устаревших удалено %2. Доступность проверит штатная ротация.").arg(added).arg(removed);
    }
    bool enabled_=false,cycling_=false,oversize_=false;
    qsizetype index_=0;
    QHash<QString,qint64> managed_,suppressed_;
    QList<ProxyCandidate> found_;QSet<QString> keys_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
    QByteArray body_;
    QTimer timer_;
    qint64 lastSuccess_=0;
    QString status_;
};
inline void setProxyEditorActive(bool active) {
    proxyEditors=qMax(0,proxyEditors+(active?1:-1));
    if(discovery)discovery->editorChanged();
}
inline void attachConnectHost(quint64 id) {
    if(!discovery)return;
    connectTools(id,[]{return discovery?discovery->status():ConnectStatus{};},
        [](bool enabled){return discovery && discovery->setEnabled(enabled);},
        []{if(discovery)discovery->refresh();});
}
}
