#include "version.h"
#include "room.h"
#include "sync_health.h"
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QDateTime>

QString roomId() {
    QByteArray bytes(16,Qt::Uninitialized);
    for (int i=0;i<16;i+=4) {
        auto n=QRandomGenerator::system()->generate();
        memcpy(bytes.data()+i,&n,4);
    }
    return QString::fromLatin1(bytes.toHex());
}
QByteArray roomProof(const QString &key,const QString &nonce) {
    return QMessageAuthenticationCode::hash("lite-route:"+nonce.toLatin1(),key.toLatin1(),QCryptographicHash::Sha256).toHex();
}
static bool opaque(const QString &text) {
    static QRegularExpression re("^[a-f0-9]{32}$");
    return re.match(text).hasMatch();
}
static bool validSeat(const QString &text) {
    return text.size()==2 && QString("ABCD").contains(text.at(0)) && QString("123456").contains(text.at(1));
}
static void sendPacket(QTcpSocket *s,const QJsonObject &o) {
    if (s->state()!=QAbstractSocket::ConnectedState) return;
    if (s->bytesToWrite()>2500000) { s->disconnectFromHost(); return; }
    s->write(QJsonDocument(o).toJson(QJsonDocument::Compact)+'\n');
}
RoomHost::RoomHost() {
    clock.start();
    connect(&server,&QTcpServer::newConnection,this,[this]{accept(server);});
    connect(&alternate,&QTcpServer::newConnection,this,[this]{accept(alternate);});
    connect(&reap,&QTimer::timeout,this,[this]{
        for (auto s:peers.keys()) {
            auto v=peers.value(s);
            if (peers.contains(s) && clock.elapsed()-v.seen>(v.ready?16000:6000)) close(s,true);
        }
    });
}
RoomHost::~RoomHost() { stop(); }
QString RoomHost::listen(const QHostAddress &address,quint16 port,const QString &uid,const QString &token,const QHostAddress &backup) {
    stop();
    if (!server.listen(address,port)) return {};
    host=leader=uid;
    secret=token;
    key=roomId();
    mode="all";
    seq=0;
    reap.start(2000);
    QString addr=address.toString();
    if (addr.contains(':')) addr="["+addr+"]";
    QString via;
    if(!backup.isNull()&&backup!=address&&alternate.listen(backup,server.serverPort()))
        via="?via="+backup.toString();
    return QString("cinesync://%1:%2%3#%4").arg(addr).arg(server.serverPort()).arg(via,key);
}
QString RoomHost::remoteAddress()const{
    if(virtualMode)return {};
    for(auto s:peers.keys())if(peers[s].ready&&peers[s].uid!=host)return static_cast<QTcpSocket*>(s)->peerAddress().toString();
    return {};
}
void RoomHost::stop() {
    reap.stop();
    server.close();alternate.close();
    for (auto s:peers.keys()) {
        s->disconnect(this);
        if(!virtualMode)static_cast<QTcpSocket*>(s)->abort();
        s->deleteLater();
    }
    peers.clear();endpoints.clear();schedule={};holds={};calibration={};page={};calibrating=false;
    media.clear();
    key.clear();
    virtualMode=false;term=0;
}
void RoomHost::send(QObject *link,const QJsonObject &o) {
    if(!virtualMode){sendPacket(static_cast<QTcpSocket*>(link),o);return;}
    if(peers.contains(link))emit deliver({link->property("session").toInt()},o);
}
void RoomHost::close(QObject *link,bool now) {
    if(!virtualMode){
        auto s=static_cast<QTcpSocket*>(link);
        if(now)s->abort();else s->disconnectFromHost();
        return;
    }
    QMetaObject::invokeMethod(this,[this,link=QPointer<QObject>(link)]{if(link&&peers.contains(link))drop(link);},Qt::QueuedConnection);
}
void RoomHost::sendAll(const QJsonObject &o,QObject *except) {
    if(virtualMode){
        QList<int> sessions;
        for (auto s:peers.keys()) if (s!=except && peers.value(s).ready) sessions<<s->property("session").toInt();
        if(!sessions.isEmpty())emit deliver(sessions,o);
        return;
    }
    for (auto s:peers.keys()) if (s!=except && peers.value(s).ready) sendPacket(static_cast<QTcpSocket*>(s),o);
}
void RoomHost::announce(int extra) {
    publish();
    if(!virtualMode||extra<0)return;
    for(auto &p:peers)if(p.ready&&p.uid==sessionId(extra))return;
    publish(extra);
}
void RoomHost::publish(int only) {
    QJsonArray members;
    for (auto &p:peers) if (p.ready) members.append(p.profile);
    QJsonObject room{{"t","room"},{"host",host},{"leader",leader},{"control",mode},{"members",members},
             {"schedule",schedule.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(schedule)},
             {"calib",calibrating?QJsonValue(QJsonObject{{"ready",QJsonArray::fromStringList(calibration.keys())}}):QJsonValue(QJsonValue::Null)},{"hold",holds}};
    if(virtualMode)room["term"]=term;
    if(only>=0){emit deliver({only},room);return;}
    sendAll(room);
}
QString RoomHost::sessionId(int session){return "s"+QString::number(session);}
void RoomHost::lead(const QString &uid,qint64 epoch) {
    stop();
    virtualMode=true;term=epoch;
    host=leader=secret=uid;
    mode="all";
    seq=0;
    reap.start(2000);
}
QObject *RoomHost::endpoint(int session) {
    if(auto link=endpoints.value(session))return link;
    auto link=new QObject(this);
    link->setProperty("session",session);
    endpoints[session]=link;
    peers[link].seen=clock.elapsed();
    return link;
}
void RoomHost::restore(const QJsonObject &room,const QSet<int> &present) {
    if(!virtualMode)return;
    mode=room["control"]=="leader"?"leader":"all";
    schedule=room["schedule"].toObject();
    for(auto value:room["members"].toArray()){
        auto profile=value.toObject();
        auto uid=profile["uid"].toString();
        bool ok=false;int session=uid.mid(1).toInt(&ok);
        if(!uid.startsWith('s')||!ok||!present.contains(session)||sessionId(session)!=uid)continue;
        auto &p=peers[endpoint(session)];
        profile["requesting"]=false;
        p.uid=p.token=uid;p.profile=profile;p.ready=true;p.seen=clock.elapsed();
        if(room["hold"].toObject().contains(uid))holds[uid]=room["hold"].toObject()[uid];
    }
}
void RoomHost::receive(int session,QJsonObject o) {
    if(!virtualMode||session<0)return;
    auto link=endpoint(session);
    if(o["t"]=="hello"&&peers[link].ready){
        // A member that restarted its Room asks again: treat it as a fresh join.
        if(!o["seat"].isString())o["seat"]=peers[link].profile["seat"];
        peers[link].ready=false;
    }
    packet(link,o);
}
void RoomHost::forget(int session) {
    if(auto link=endpoints.value(session);link&&peers.contains(link))drop(link);
}
void RoomHost::drop(QObject *s) {
    if(!peers.contains(s))return;
    auto p=peers.take(s);
    if(virtualMode)endpoints.remove(s->property("session").toInt());
    s->deleteLater();
    if (!p.ready) return;
    holds.remove(p.uid);calibration.remove(p.uid);
    if (leader==p.uid) { calibrating=false;page={};leader=host; media.clear(); }
    publish();
}
void RoomHost::accept(QTcpServer &listener) {
    while (auto s=listener.nextPendingConnection()) {
        if (peers.size()>=24) { s->abort(); s->deleteLater(); continue; }
        peers[s].seen=clock.elapsed();
        s->setSocketOption(QAbstractSocket::LowDelayOption,1);
        s->setReadBufferSize(2400001);
        connect(s,&QTcpSocket::disconnected,this,[this,s]{drop(s);});
        connect(s,&QTcpSocket::readyRead,this,[this,s]{
            while (peers.contains(s) && s->canReadLine()) {
                const auto line=s->readLine();
                if (line.size()>(peers[s].ready?2400000:4096)) {s->abort(); return;}
                const auto doc=QJsonDocument::fromJson(line);
                if (!doc.isObject()) {s->abort(); return;}
                packet(s,doc.object());
                if (s->state()!=QAbstractSocket::ConnectedState) return;
            }
            if (s->bytesAvailable()>=2400000) s->abort();
        });
    }
}
void RoomHost::packet(QObject *s,QJsonObject o) {
    auto &p=peers[s];
    const QString t=o["t"].toString();
    const auto now=clock.elapsed();
    if (now-p.window>=1000) {p.window=now;p.count=0;}
    if (++p.count>60) {close(s,true);return;}
    p.seen=now;
    auto reject=[this,s](const QString &msg){
        send(s,{{"t","error"},{"text",msg}});
        close(s);
    };
    auto available=[&](const QString &seat){
        if (!validSeat(seat)) return false;
        for (const auto &m:peers) if (&m!=&p && m.ready && m.profile["seat"]==seat) return false;
        return true;
    };
    if (!p.ready) {
        if (!virtualMode && t=="path" && ++p.probes<=3 && opaque(o["nonce"].toString())) {
            send(s,{{"t","path"},{"mac",QString::fromLatin1(roomProof(key,o["nonce"].toString()))}});
            return;
        }
        auto uid=o["uid"].toString(),token=o["token"].toString();
        // Over Mumble a session we do not list (e.g. after a failover) is asked to say hello again.
        if (virtualMode && t!="hello") {send(s,{{"t","rejoin"}});close(s);return;}
        if (t!="hello" || o["proto"]!=5) return reject("直连协议版本不兼容");
        // Over Mumble the identity is the server-assigned session, not a claim in the packet.
        if (virtualMode) uid=token=sessionId(s->property("session").toInt());
        else if (!opaque(uid) || !opaque(token) || key!=o["key"].toString() || (uid==host && token!=secret))
            return reject("邀请无效，请重新复制链接");
        int count=0;
        for (auto old:peers.keys()) {
            auto &v=peers[old];
            if (!v.ready) continue;
            if (v.uid!=uid) { ++count; continue; }
            if (token!=v.token) return reject("该身份已经在线");
            o["seat"]=v.profile["seat"];
            v.ready=false;
            close(old);
        }
        if (count>=8) return reject("房间已满，最多 8 人");
        QString seat=o["seat"].toString();
        for (QString preferred:{"C3","C4","B3","B4","C2","C5","B2","B5"})
            if (!available(seat)) seat=preferred;
        auto name=o["name"].toString().simplified().left(20);
        p.uid=uid; p.token=token; p.ready=true;
        p.profile={{"uid",uid},{"chatV1",o["chatV1"].toBool()},{"seat",seat},{"name",name.isEmpty()?"朋友":name},
                   {"tz",qBound(-720,o["tz"].toInt(),840)},{"src",o["src"].toString().left(20)},
                   {"offset",0},{"offset_on",false},{"requesting",false}};
        send(s,{{"t","welcome"},{"chatV1",true},{"you",uid},{"host",host},{"version",CINESYNC_VERSION}});
        publish();
        if(!page.isEmpty()&&uid!=leader)send(s,{{"t","page"},{"from",leader},{"page",page}});
        if (!media.isEmpty() && uid!=leader) send(s,{{"t","media"},{"from",leader},{"data",media}});
        return;
    }
    const bool lead=p.uid==leader;
    if(t=="snapshot"&&!virtualMode&&!lead){
        for(auto it=peers.cbegin();it!=peers.cend();++it)if(it->uid==leader){send(it.key(),{{"t","snapshot"}});break;}
        return;
    }
    if (t=="ping") {
        if (o["ts"].isDouble()) send(s,{{"t","pong"},{"ts",o["ts"]},{"utc",QDateTime::currentMSecsSinceEpoch()/1000.}});
        return;
    }
    // Over Mumble, playback frames, chat and large payloads travel peer to peer or not at all.
    if (virtualMode && (t=="hb" || t=="state" || t=="chat" || t=="resource" || t.startsWith("align_"))) return;
    if (t=="hb" || t=="state") {
        if (!o["playing"].isBool() || !o["pos"].isDouble() || qAbs(o["pos"].toDouble())>1e7) return;
        if (t=="state" && mode=="leader" && !lead) return;
        QJsonObject frame{{"t",t},{"from",p.uid},{"pos",o["pos"]},{"playing",o["playing"]},
                          {"dur",o["dur"].toDouble()},{"rtt",o["rtt"].toDouble()}};
        if(auto rate=o["rate"].toDouble();rate>=.1&&rate<=16)frame["rate"]=rate;
        if(t=="hb"&&o.contains("check"))frame["check"]=SyncHealth::validated(o["check"].toObject());
        if (opaque(o["clip"].toString())) frame["clip"]=o["clip"];
        if (t=="state") {
            frame["seq"]=++seq;
            frame["op"]=o["op"].toInt();
            frame["reason"]=o["reason"].toString().left(12);
        }
        sendAll(frame,t=="hb"?s:nullptr);
        return;
    }
    if (t=="media" && lead) {
        auto data=o["data"].toString();
        if (data.size()>2048) return;
        auto v=QJsonDocument::fromJson(data.toUtf8()).object();
        auto movie=v["movie"];
        if (!opaque(v["id"].toString()) || (!movie.isNull() && !validMovie(movie.toObject()))) return;
        QJsonObject payload{{"id",v["id"]},{"movie",movie}};
        if(!movie.isNull()&&validWork(v["work"].toObject()))payload["work"]=v["work"];
        const auto next=QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
        if(next.size()>2048)return;
        media=next;
        sendAll({{"t","media"},{"from",p.uid},{"data",media}},s);
        return;
    }
    if(t=="resource"){
        auto data=o["data"].toString();
        if(data.size()<=1400000)sendAll({{"t","resource"},{"data",data},{"from",p.uid}},s);
        return;
    }
    if(t=="page"&&lead){
        auto next=o["page"].toObject();
        if(next["url"].toString().size()>2048||next["id"].toString().size()>256)return;
        page={{"id",next["id"]},{"url",next["url"]}};
        sendAll({{"t","page"},{"from",p.uid},{"page",page}},s);return;
    }
    if(t=="hold"){
        auto reason=o["reason"].toString();
        if(reason=="ad"||reason=="buffering")holds[p.uid]=reason;else holds.remove(p.uid);
        publish();return;
    }
    if(t=="schedule"&&(lead||mode=="all")){
        if(o["utc"].isNull())schedule={};
        else if(o["utc"].toDouble()>0&&o["utc"].toDouble()<17179869184.&&o["start"].toDouble(-1)>=0&&o["start"].toDouble()<1e7)
            schedule={{"utc",o["utc"]},{"start",o["start"]},{"by",p.uid}};
        publish();return;
    }
    if((t=="calib_start"||t=="calib_cancel")&&lead){
        calibrating=t=="calib_start";calibration={};publish();return;
    }
    if(t=="calib_ready"&&calibrating&&o["pos"].toDouble(-1)>=0&&o["pos"].toDouble()<1e7){
        calibration[p.uid]=o["pos"].toDouble();
        if(calibration.contains(leader)){
            double base=0;
            for(auto &member:peers)if(member.uid==leader&&member.profile["offset_on"].toBool())base=member.profile["offset"].toDouble();
            bool complete=true;
            for(auto &member:peers)if(member.ready){
                if(!calibration.contains(member.uid)){complete=false;continue;}
                if(member.uid==leader)continue;
                member.profile["offset"]=calibration[member.uid].toDouble()-calibration[leader].toDouble()+base;
                member.profile["offset_on"]=true;
            }
            calibrating=!complete;
        }
        publish();return;
    }
    if(t.startsWith("align_")){
        if(QJsonDocument(o).toJson(QJsonDocument::Compact).size()>14000)return;
        o["from"]=p.uid;
        if((lead&&(t=="align_feat"||t=="align_probe"))||t=="align_report")sendAll(o,s);
        if((lead&&t=="align_result")||(!lead&&t=="align_back")){
            auto to=lead?o["to"].toString():leader;
            for(auto peer:peers.keys())if(peers[peer].ready&&peers[peer].uid==to)send(peer,o);
        }
        return;
    }
    if (t=="chat") {
        auto text=o["text"].toString().trimmed().left(500);
        auto image=o["img"].toString();
        if(image.size()>2100000)return;
        auto meta=o["cine"].toObject();
        if(QJsonDocument(meta).toJson(QJsonDocument::Compact).size()>1600)return;
        if (!text.isEmpty()||!image.isEmpty()||meta["op"]=="emoji"||meta["op"]=="reaction")
            sendAll({{"t","chat"},{"cine",meta},{"img",image},{"kind","chat"},{"from",p.uid},{"seat",p.profile["seat"]},
                     {"name",p.profile["name"]},{"text",text},{"ts",QDateTime::currentMSecsSinceEpoch()/1000.}});
        return;
    }
    if (t=="seat" && available(o["seat"].toString())) p.profile["seat"]=o["seat"];
    else if (t=="offset" && o["value"].isDouble() && qAbs(o["value"].toDouble())<=86400) {
        p.profile["offset"]=o["value"]; p.profile["offset_on"]=o["on"].toBool();
    } else if (t=="control" && lead && (o["mode"]=="all" || o["mode"]=="leader")) mode=o["mode"].toString();
    else if (t=="leader_request" && !lead) p.profile["requesting"]=o["on"].toBool();
    else if(t=="leader_deny"&&lead){
        for(auto &other:peers)if(other.ready&&other.uid==o["to"].toString())other.profile["requesting"]=false;
    }
    else if (t=="leader_give" && lead) {
        for (auto &other:peers) if (other.ready && other.uid==o["to"].toString() && other.uid!=leader) {
            leader=other.uid;calibrating=false;page={};
            other.profile["requesting"]=false;
            media.clear();
            break;
        }
    } else return;
    publish();
}
