#include "routes.h"
#include "room.h"
#include <QJsonDocument>
#include <QUrlQuery>
#include <QProcess>
#include <QFileInfo>
#include <QRegularExpression>
#include <cmath>

bool tailAddress(const QHostAddress &ip){
    return ip.isInSubnet(QHostAddress("100.64.0.0"),10)||ip.isInSubnet(QHostAddress("fd7a:115c:a1e0::"),48);
}
QStringList invitationAddresses(const QUrl &url){
    if(!url.isValid()||url.scheme()!="cinesync"||!url.userInfo().isEmpty()||url.host().isEmpty()||
       (!url.path().isEmpty()&&url.path()!="/")||url.port(52520)<1||
       !QRegularExpression("^[a-f0-9]{32}$").match(url.fragment()).hasMatch())return {};
    auto fields=QUrlQuery(url).queryItems(QUrl::FullyDecoded);
    if(fields.isEmpty())return {url.host()};
    if(fields.size()!=1||fields.front().first!="via")return {};
    QHostAddress a(url.host()),b(fields.first().second);
    for(const auto &ip:{a,b})
        if(ip.isNull()||ip.isLoopback()||ip.isMulticast()||ip.isLinkLocal()||!ip.scopeId().isEmpty()||
           (!ip.isPrivateUse()&&!tailAddress(ip)))return {};
    if(tailAddress(a)!=tailAddress(b))return {};
    return a==b?QStringList{a.toString()}:QStringList{a.toString(),b.toString()};
}
QString peerPath(const QJsonObject &data,const QString &address){
    const auto peers=data.value("Peer").toObject();
    for(auto v:peers){
        auto p=v.toObject();
        if(!p["Active"].toBool()||!p["TailscaleIPs"].toArray().contains(address))continue;
        if(!p["CurAddr"].toString().isEmpty())return "Tailscale 直连";
        if(!p["PeerRelay"].toVariant().toString().isEmpty()&&p["PeerRelay"]!=false)return "Tailscale 节点中继";
        if(!p["Relay"].toString().isEmpty())return "Tailscale DERP 中继";
    }
    return "Tailscale";
}
namespace {
struct Candidate {
    QTcpSocket *socket;
    QString address,nonce;
    QElapsedTimer timer;
    QList<double> samples;
    bool done=false;
    double score=-1;
};
class Race: public QObject {
    QList<Candidate> paths;
    QString key;
    RouteReady callback;
    QTimer deadline;
    bool completed=false,rejected=false;
    void probe(int i){
        auto &p=paths[i];
        p.nonce=roomId();
        p.timer.start();
        p.socket->write(QJsonDocument(QJsonObject{{"t","path"},{"nonce",p.nonce}}).toJson(QJsonDocument::Compact)+'\n');
    }
    void received(int i){
        auto &p=paths[i];auto s=p.socket;
        if(completed||p.done)return;
        if(s->bytesAvailable()>512)return finishPath(i);
        if(!s->canReadLine())return;
        auto packet=QJsonDocument::fromJson(s->readLine()).object();
        if(packet["t"]!="path"||p.nonce.isEmpty()||packet["mac"].toString().toLatin1()!=roomProof(key,p.nonce)){
            rejected=true;return finishPath(i);
        }
        p.samples<<p.timer.nsecsElapsed()/1e6;
        if(p.samples.size()<3&&paths.size()>1){probe(i);return;}
        auto &v=p.samples;std::sort(v.begin(),v.end());
        double mean=0,variance=0;
        for(auto x:v)mean+=x/v.size();
        for(auto x:v)variance+=(x-mean)*(x-mean)/v.size();
        p.score=v[v.size()/2]+std::sqrt(variance);
        deadline.start(qMin(550,qMax(0,deadline.remainingTime())));
        finishPath(i);
    }
    void finishPath(int i){
        if(completed||paths[i].done)return;
        paths[i].done=true;
        for(const auto &p:paths)if(!p.done)return;
        choose();
    }
    void choose(){
        if(completed)return;
        completed=true;deadline.stop();
        Candidate *best=nullptr;
        for(auto &p:paths){
            p.socket->disconnect(this);
            if(p.score>=0&&p.socket->state()==QTcpSocket::ConnectedState&&(!best||p.score<best->score))best=&p;
        }
        for(auto &p:paths)if(&p!=best)p.socket->abort();
        if(best)best->socket->setParent(parent());
        callback(best?best->socket:nullptr,best?best->address:QString(),rejected);
        deleteLater();
    }
public:
    Race(QObject *owner,QStringList addresses,quint16 port,QString secret,RouteReady fn):
        QObject(owner),key(std::move(secret)),callback(std::move(fn)){
        deadline.setSingleShot(true);connect(&deadline,&QTimer::timeout,this,&Race::choose);
        // Defer until the owner has installed its cancellation handle.
        QTimer::singleShot(0,this,[this,addresses,port]{
            deadline.start(5000);
            for(auto addr:addresses)paths<<Candidate{new QTcpSocket(this),addr};
            for(int i=0;i<paths.size();++i){
                auto s=paths[i].socket;s->setReadBufferSize(513);
                connect(s,&QTcpSocket::connected,this,[this,i,s]{s->setSocketOption(QAbstractSocket::LowDelayOption,1);probe(i);});
                connect(s,&QTcpSocket::readyRead,this,[this,i]{received(i);});
                connect(s,&QTcpSocket::errorOccurred,this,[this,i]{finishPath(i);});
                connect(s,&QTcpSocket::disconnected,this,[this,i]{finishPath(i);});
                s->connectToHost(paths[i].address,port);
            }
        });
    }
};
}
QObject *startRace(QObject *owner,const QStringList &addresses,quint16 port,const QString &key,RouteReady ready){
    return new Race(owner,addresses,port,key,std::move(ready));
}

void Room::refreshRoute(){
    if(!online()||!originUrl.isEmpty())return;
    QString peer=relay->listening()?relay->remoteAddress():activeAddress;
    if(peer.isEmpty())peer=activeAddress;
    if(!tailAddress(QHostAddress(peer))){
        if(routeLabel!="TCP 直连"){routeLabel="TCP 直连";emit changed();}
        return;
    }
    if(clock.elapsed()-pathChecked<8000||pathQuery)return;
    pathChecked=clock.elapsed();
    auto exe=qEnvironmentVariable("ProgramFiles")+"/Tailscale/tailscale.exe";
    if(!QFileInfo(exe).isFile())return;
    auto job=new QProcess(this);pathQuery=job;
    auto done=[this,job,peer]{
        if(pathQuery!=job)return;
        pathQuery=nullptr;job->deleteLater();
        auto current=peerPath(QJsonDocument::fromJson(job->readAllStandardOutput()).object(),peer);
        if(current!=routeLabel){routeLabel=current;emit event("当前线路 · "+current);emit changed();}
    };
    connect(job,&QProcess::finished,this,done);
    connect(job,&QProcess::errorOccurred,this,[done](auto e){if(e==QProcess::FailedToStart)done();});
    QTimer::singleShot(2000,job,[job]{if(job->state()!=QProcess::NotRunning)job->kill();});
    job->start(exe,{"status","--json"});
}
