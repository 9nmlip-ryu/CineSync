#include "version.h"
// Room transport over Mumble PluginDataTransmission.
//
// The Mumble server only forwards plugin data, so the room authority (the same
// RoomHost logic used for direct rooms) runs inside the current leader's client:
//  * control messages (hello, ping, seat, offset, leader_*, schedule, ...) go to
//    the authority session; its replies (welcome, room, pong, media, page) come
//    back from that session only;
//  * playback frames (hb, state) and short chat go peer to peer to every room
//    member in the channel. murmur already orders them, so each client numbers
//    "state" frames locally instead of relying on a host sequence;
//  * when the authority leaves the channel or goes silent, the remaining member
//    with the smallest session takes over from the last room snapshot with a
//    higher term. A room with a higher term (or same term, smaller session) wins.
#include "room.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <cmath>
#include <limits>
#include <algorithm>

namespace {
int sessionOf(const QString &uid){
    bool ok=false;
    const int value=uid.startsWith('s')?uid.mid(1).toInt(&ok):-1;
    return ok&&value>=0&&RoomHost::sessionId(value)==uid?value:-1;
}
const QSet<QString> &upstream(){
    static const QSet<QString> set{"hello","ping","seat","offset","leader_request","leader_deny","leader_give","control",
        "schedule","calib_start","calib_cancel","calib_ready","hold","media","page"};
    return set;
}
int priorityOf(const QString &t){
    if(t=="welcome"||t=="error"||t=="rejoin"||t=="state"||t=="bye")return 0;
    if(t=="room")return 1;
    if(t=="media"||t=="page"||t=="pong"||t=="chat")return 2;
    if(t=="hb")return 5;
    if(t=="ping")return 6;
    return 3;
}
// Names, time zones and defaults are dropped on the wire; receivers restore
// names from the Mumble user list so a full room stays well below 1000 bytes.
QJsonObject compactRoom(QJsonObject o){
    QJsonArray members;
    for(auto value:o["members"].toArray()){
        auto m=value.toObject();
        QJsonObject slim{{"uid",m["uid"]},{"seat",m["seat"]}};
        if(m["chatV1"].toBool())slim["v"]=1;
        if(m["offset_on"].toBool())slim["offset_on"]=true;
        if(m["offset"].toDouble()!=0)slim["offset"]=m["offset"];
        if(m["requesting"].toBool())slim["requesting"]=true;
        members.append(slim);
    }
    o["members"]=members;
    for(auto key:{"schedule","calib"})if(o[key].isNull())o.remove(key);
    if(o["hold"].toObject().isEmpty())o.remove("hold");
    return o;
}
}
QJsonObject expandRoom(QJsonObject o,const MumbleBus *bus){
    QJsonArray members;
    for(auto value:o["members"].toArray()){
        auto m=value.toObject();
        const int session=sessionOf(m["uid"].toString());
        if(!m["name"].isString()||m["name"].toString().isEmpty()){
            auto name=bus&&session>=0?bus->name(session).simplified().left(20):QString();
            m["name"]=name.isEmpty()?QString("朋友"):name;
        }
        if(m["v"]==1)m["chatV1"]=true;
        if(!m.contains("offset"))m["offset"]=0;
        if(!m.contains("offset_on"))m["offset_on"]=false;
        if(!m.contains("requesting"))m["requesting"]=false;
        members.append(m);
    }
    o["members"]=members;
    for(auto key:{"schedule","calib"})if(!o.contains(key))o[key]=QJsonValue::Null;
    if(!o["hold"].isObject())o["hold"]=QJsonObject{};
    return o;
}

void Room::useMumble(MumbleBus *source){
    if(bus)bus->disconnect(this);
    bus=source;
    if(!bus)return;
    connect(bus,&MumbleBus::received,this,&Room::fromMumble);
    connect(bus,&MumbleBus::rosterChanged,this,&Room::mumbleRoster);
}
QString Room::unsupportedOverMumble(const QJsonObject &o)const{
    const auto t=o["t"].toString();
    if(t=="resource")return "Mumble 同步不支持发送资源，请改用直连或网页影厅";
    if(t=="chat"&&!o["img"].toString().isEmpty())return "Mumble 同步不支持聊天图片，可用 Mumble 文字聊天发送";
    return {};
}
void Room::mumble(const QString &name){
    if(connected())return;
    if(bus&&bus->unconfirmedMove){notice="请先确认当前频道，确认后再开始同步";emit changed();return;}
    if(!bus||!bus->online()){notice="请先连接 Mumble 语音并进入频道";emit changed();return;}
    viaMumble=true;
    uid=token=RoomHost::sessionId(bus->self());
    const auto own=bus->name(bus->self()).simplified();
    nickname=(own.isEmpty()?name.simplified():own).left(20);
    if(nickname.isEmpty())nickname="朋友";
    link="mumble://"+(bus->label().isEmpty()?QString::number(bus->channel()):bus->label());
    routeLabel="Mumble 插件数据";
    joinedChannel=bus->channel();
    welcomed=false;authority=-1;term=0;localSeq=0;lastSeq=-1;electedAt=-1;
    knocking.clear();chatKnocks.clear();lastRoom={};outbox.clear();limiter.reset();
    joinedAt=clock.elapsed();
    notice="正在 Mumble 频道中寻找影厅…";
    sayHello();
    emit event("已通过 Mumble 频道发起同步");
    emit changed();
}
QList<int> Room::roomSessions()const{
    QList<int> out;
    for(const auto &m:members){
        const int s=sessionOf(m.toMap()["uid"].toString());
        if(s>=0)out<<s;
    }
    return out;
}
QSet<int> Room::presentSessions()const{
    QSet<int> out;
    if(!bus)return out;
    for(auto it=bus->peers().cbegin();it!=bus->peers().cend();++it)out<<it.key();
    return out;
}
void Room::sayHello(){
    if(!bus||!bus->online())return;
    helloAt=clock.elapsed();
    QList<int> to;
    if(authority>=0&&authority!=bus->self())to<<authority;
    else to=bus->peers().keys();
    queueMumble(to,{{"t","hello"},{"proto",5},{"chatV1",true},{"version",CINESYNC_VERSION},{"name",nickname},{"src","PotPlayer"},
                     {"tz",QDateTime::currentDateTime().offsetFromUtc()/60}});
}
void Room::queueMumble(const QList<int> &to,const QJsonObject &o){
    if(!bus||to.isEmpty())return;
    const auto t=o["t"].toString();
    QString key=t;
    if(t=="welcome"||t=="error"||t=="rejoin"||t=="pong"){
        QStringList ids;for(int s:to)ids<<QString::number(s);
        key+=":"+ids.join(',');
    }else if(t=="chat")key+="#"+QString::number(++localSeq);
    else if(t=="leader_deny")key+=":"+o["to"].toString();
    else if(t.startsWith("align_"))key+=":"+QString::number(to.first())+":"+o["run"].toString();
    else if(t=="calib_start"||t=="calib_cancel")key="calib";
    if(!outbox.push(key,o["cine"].toObject()["op"]=="emoji"?3:priorityOf(t),to,o,clock.elapsed())){
        if(QJsonDocument(o).toJson(QJsonDocument::Compact).size()<=1000){
            if(t!="hb"&&t!="ping"&&t!="pong")dialogMessage("同步队列已满，请稍后重试");
            return;
        }
        emit event("Mumble 同步消息超过 1000 字节，已丢弃");
        if(t=="chat")dialogMessage("消息过长，Mumble 同步单条上限约 1000 字节");
        else if(t=="media")dialogMessage("影片信息过长，无法经 Mumble 分享");
        return;
    }
    if(!flushQueued){
        flushQueued=true;
        QTimer::singleShot(0,this,[this]{flushQueued=false;flushMumble();});
    }
}
void Room::flushMumble(){
    if(!viaMumble||!bus||!bus->online()||outbox.isEmpty())return;
    const auto now=clock.elapsed();
    // Keep one send available for an immediate goodbye even at sustained load.
    if(!limiter.ready(now,1))return;
    outbox.filterChat(roomSessions(),now);
    auto batch=outbox.take(now,presentSessions(),[](QJsonObject &body,const PluginItem &item,qint64 at){
        if((body["t"]=="state"||body["t"]=="hb")&&body["playing"].toBool()){
            body["pos"]=body["pos"].toDouble()+body["rate"].toDouble(1)*(at-item.queued)/1000.;
        }
        if(body["t"]=="pong"){
            body["held"]=(at-item.queued)/1000.;
            body["utc"]=QDateTime::currentMSecsSinceEpoch()/1000.;
        }
    });
    if(batch.to.isEmpty())return;
    limiter.take(now);
    bus->transmit(batch.to,batch.data);
}
void Room::toMumble(QJsonObject o){
    if(!bus||!bus->online())return;
    const auto why=unsupportedOverMumble(o);
    if(!why.isEmpty()){dialogMessage(why);return;}
    const auto t=o["t"].toString();
    const int me=bus->self();
    auto others=roomSessions();
    others.removeAll(me);
    if(t=="align_probe"){
        if(leading()&&!ownId.isEmpty()&&o["run"]==ownId&&runId.isEmpty())sendFeature(o,others);
        return;
    }
    if(t=="align_feat"||t=="align_back"){
        if((t=="align_feat")==leading())sendFeature(o,leading()?others:QList<int>{sessionOf(leader)});
        return;
    }
    if(t=="align_result"||t=="align_report"){
        const int target=t=="align_result"?sessionOf(o["to"].toString()):sessionOf(leader);
        if(others.contains(target)&&(t=="align_result")==leading())queueMumble({target},o);
        return;
    }
    if(t=="hb"||t=="state"){queueMumble(others,o);return;}
    if(t=="chat"){
        QJsonObject line{{"t","chat"},{"text",o["text"].toString()}};
        if(o.contains("cine"))line["cine"]=o["cine"];
        const auto before=outbox.size();
        queueMumble(others,line);
        if(!others.isEmpty()&&outbox.size()==before)return;
        deliverLocal(line);
        return;
    }
    if(!upstream().contains(t))return;
    if(relay->authority()&&authority==me){
        QMetaObject::invokeMethod(this,[this,o,me]{if(viaMumble&&relay->authority())authorityInput(me,o);},Qt::QueuedConnection);
        return;
    }
    if(authority>=0&&authority!=me)queueMumble({authority},o);
}
void Room::authorityInput(int session,QJsonObject o){
    if(o["t"]=="hello"&&bus)o["name"]=bus->name(session).simplified().left(20);
    relay->receive(session,o);
    if(!relay->authority()||relay->leaderId()==uid)return;
    // leader_give: the new leader becomes the authority when it sees this room.
    const int next=sessionOf(relay->leaderId());
    relay->stop();
    authority=next;heardAuthority=electedAt=clock.elapsed();
}
void Room::relayed(QList<int> sessions,QJsonObject o){
    if(!viaMumble||!bus)return;
    const int me=bus->self();
    if(sessions.removeAll(me))deliverLocal(o);
    if(sessions.isEmpty())return;
    if(o["t"]=="room")o=compactRoom(o);
    if(o["t"]=="welcome")o.remove("version");
    queueMumble(sessions,o);
}
void Room::deliverLocal(const QJsonObject &o){
    QMetaObject::invokeMethod(this,[this,o]{if(viaMumble&&bus)mumbleItem(bus->self(),o,true);},Qt::QueuedConnection);
}
void Room::becomeAuthority(const QJsonObject &snapshot,qint64 nextTerm,int departed){
    if(!bus||!bus->online())return;
    const int me=bus->self();
    relay->disconnect(this);
    connect(relay.get(),&RoomHost::deliver,this,&Room::relayed);
    relay->lead(uid,nextTerm);
    authority=me;term=nextTerm;heardAuthority=clock.elapsed();electedAt=-1;
    if(snapshot.isEmpty()){
        authorityInput(me,{{"t","hello"},{"proto",5},{"chatV1",true},{"name",nickname}});
        const auto present=presentSessions();
        for(auto it=knocking.cbegin();it!=knocking.cend();++it)
            if(present.contains(it.key()))authorityInput(it.key(),{{"t","hello"},{"proto",5},{"chatV1",chatKnocks.contains(it.key())}});
        knocking.clear();
    }else{
        auto present=presentSessions();
        present<<me;present.remove(departed);
        relay->restore(snapshot,present);
        relay->announce();
        if(browser&&!page.isEmpty())authorityInput(me,{{"t","page"},{"page",page}});
    }
    emit event(QString("本机成为 Mumble 同步影厅的主控（第 %1 轮）").arg(nextTerm));
}
void Room::elect(int departed){
    if(!bus||!bus->online())return;
    const int me=bus->self();
    const auto now=clock.elapsed();
    if(!welcomed){
        authority=-1;joinedAt=now;electedAt=-1;sayHello();return;
    }
    auto present=presentSessions();
    present<<me;
    QList<int> candidates;
    for(int s:roomSessions())if(s!=departed&&present.contains(s))candidates<<s;
    if(!candidates.contains(me))candidates<<me;
    const int next=*std::min_element(candidates.begin(),candidates.end());
    emit event(QString("Mumble 同步主控已离开，由会话 %1 接管").arg(next));
    if(next==me){becomeAuthority(lastRoom,term+1,departed);return;}
    authority=next;heardAuthority=electedAt=now;
}
void Room::fromMumble(int sender,const QByteArray &data){
    if(!bus)return;
    if(!viaMumble){
        // Not in a room: the only thing we take is a beacon, and only to show it.
        for(const auto &o:PluginOutbox::decode(data,bus->self()))if(o["t"]=="beacon")hearBeacon(sender,o);
        return;
    }
    for(const auto &o:PluginOutbox::decode(data,bus->self())){
        mumbleItem(sender,o,false);
        if(!viaMumble)return;
    }
}
void Room::mumbleItem(int sender,QJsonObject o,bool local){
    const auto t=o["t"].toString();
    const int me=bus->self();
    const auto now=clock.elapsed();
    if(!local&&sender==authority)heardAuthority=now;
    if(!local&&relay->authority()&&upstream().contains(t)){authorityInput(sender,o);return;}
    if(t=="hello"){
        if(!welcomed&&!local){
            knocking[sender]=now;
            if(o["chatV1"].toBool())chatKnocks.insert(sender);else chatKnocks.remove(sender);
        }
        return;
    }
    if(t=="beacon")return;
    if(t=="bye"){
        if(local)return;
        knocking.remove(sender);
        if(relay->authority())relay->forget(sender);
        else if(sender==authority)elect(sender);
        return;
    }
    const bool trusted=local||sender==authority;
    if(t=="welcome"){
        if(welcomed||o["you"]!=uid||(!trusted&&authority>=0&&electedAt<0))return;
        if(!local){authority=sender;heardAuthority=now;}
        electedAt=-1;
        process(o);
        return;
    }
    if(t=="error"){
        if(trusted||(!welcomed&&authority<0))stop(o["text"].toString().left(140));
        return;
    }
    if(t=="rejoin"){
        if(trusted&&welcomed){welcomed=false;sayHello();}
        return;
    }
    if(t=="room"){
        const qint64 next=o["term"].toInteger(0);
        if(!local){
            // Don't accept a successor just because it belongs to the voice channel.
            if(next<=0||next>=std::numeric_limits<qint64>::max()-1)return;
            if(o["host"]!=RoomHost::sessionId(sender))return;
            const auto roster=o["members"].toArray();
            if(roster.isEmpty()||roster.size()>8)return;
            QSet<QString> ids;
            for(auto row:roster){
                auto id=row.toObject()["uid"].toString();
                if(sessionOf(id)<0||ids.contains(id))return;
                ids.insert(id);
            }
            if(!ids.contains(o["host"].toString())||!ids.contains(o["leader"].toString()))return;
            // Simultaneous first elections can still have asymmetric rosters when
            // a hello was delayed. Only resolve that tie during initial discovery.
            const bool initialTie=term==1&&next==1&&now-joinedAt<6000&&sender<authority&&
                                  ids.contains(uid)&&o["leader"]==o["host"];
            if(online()&&sender!=authority&&!roomSessions().contains(sender)&&!initialTie)return;
            if(sender!=authority&&!(authority<0||next>term||(next==term&&sender<authority))){
                if(relay->authority())relay->announce();
                return;
            }
            if(sender==authority&&next<term)return;
            if(relay->authority())relay->stop();
            authority=sender;term=next;heardAuthority=now;electedAt=-1;
        }
        auto room=expandRoom(o,bus);
        bool inside=false;
        for(auto value:room["members"].toArray())if(value.toObject()["uid"]==uid)inside=true;
        if(!inside){
            if(welcomed){welcomed=false;invalidate();members.clear();leader.clear();emit changed();}
            sayHello();
            return;
        }
        if(!welcomed)return;
        lastRoom=room;
        process(room);
        if(!local&&room["leader"]==uid&&sender!=me&&!relay->authority())becomeAuthority(room,term+1);
        return;
    }
    if(!welcomed)return;
    if(t.startsWith("align_")&&!local){
        if(online()&&roomSessions().contains(sender))featurePacket(sender,o);
        return;
    }
    if(t=="pong"||t=="media"||t=="page"){if(trusted)process(o);return;}
    if(t=="hb"||t=="state"||t=="chat"){
        const auto from=RoomHost::sessionId(sender);
        QString name;bool member=false;
        for(const auto &m:members)if(m.toMap()["uid"]==from){member=true;name=m.toMap()["name"].toString();}
        if(!member){
            // Someone in the channel still plays along without being listed, e.g. a former
            // authority that went quiet. Show it our room; a higher term makes it step down.
            if(relay->authority()&&now-nudged.value(sender,-10000)>3000){nudged[sender]=now;relay->announce(sender);}
            return;
        }
        o["from"]=from;
        if(t=="state"){localSeq=qMax(localSeq,lastSeq)+1;o["seq"]=localSeq;}
        if(t=="chat"){o["name"]=name;o.remove("img");}
        process(o);
    }
}
void Room::mumbleRoster(){
    if(!viaMumble){
        if(nearby.session>=0&&(!bus||!bus->online()||bus->channel()!=nearby.channel||!bus->peers().contains(nearby.session))){
            nearby={};emit changed();
        }
        return;
    }
    if(!bus||!bus->online()){stop("Mumble 已断开，同步已结束");return;}
    if(RoomHost::sessionId(bus->self())!=uid||bus->channel()!=joinedChannel){
        if(bus->unconfirmedMove||RoomHost::sessionId(bus->self())!=uid){
            stop("频道已变化，同步已停止。请确认新频道后重新进入同步观影");
            return;
        }
        const auto name=nickname;
        stop("Mumble 频道已变化，正在重新寻找影厅");
        mumble(name);
        return;
    }
    const auto present=presentSessions();
    knocking.removeIf([&](auto it){return !present.contains(it.key());});
    // Earlier joiners may have broadcast before newer members were visible.
    // Rebuild the destination list before the first election.
    if(!welcomed&&authority<0){sayHello();return;}
    if(relay->authority()){
        for(int s:roomSessions())if(s!=bus->self()&&!present.contains(s))relay->forget(s);
    }else if(authority>=0&&authority!=bus->self()&&!present.contains(authority))elect(authority);
}
void Room::mumbleTick(){
    if(!viaMumble)return;
    if(!bus||!bus->online()){stop("Mumble 已断开，同步已结束");return;}
    const auto now=clock.elapsed();
    const int me=bus->self();
    knocking.removeIf([&](auto it){return now-it.value()>8000;});
    chatKnocks.removeIf([&](int id){return !knocking.contains(id);});
    if(!welcomed){
        if(authority<0&&now-joinedAt>=1800){
            int best=me;
            const auto present=presentSessions();
            for(auto it=knocking.cbegin();it!=knocking.cend();++it)if(present.contains(it.key()))best=qMin(best,it.key());
            if(best==me)becomeAuthority({},term+1);
            else{authority=best;electedAt=now;}
        }else if(authority>=0&&electedAt>=0&&now-electedAt>4500){
            authority=-1;joinedAt=now;electedAt=-1;sayHello();
        }else if(now-helloAt>=2000)sayHello();
    }else if(authority!=me){
        if(electedAt>=0&&now-electedAt>5000){
            // The expected successor never published a room: ask the channel again.
            welcomed=false;authority=-1;joinedAt=now;electedAt=-1;sayHello();
        }else if(now-heardAuthority>12000)elect(authority);
    }
    if(online()&&welcomed&&relay->authority())sendBeacon(now);
    flushMumble();
    if(online()&&welcomed)featureTick(now);
}
// The authority tells channel members outside the room that it exists: member count and
// film only. Receivers show it on their 在当前频道同步 button; nothing pops up and nobody joins.
void Room::sendBeacon(qint64 now){
    if(!bus||!bus->online())return;
    const auto inside=roomSessions();
    QList<int> to,fresh;
    for(int s:presentSessions())if(s!=bus->self()&&!inside.contains(s)){to<<s;if(!beaconed.contains(s))fresh<<s;}
    beaconed=QSet<int>(to.cbegin(),to.cend());
    if(to.isEmpty()||(fresh.isEmpty()&&now-beaconAt<8000))return;
    beaconAt=now;
    queueMumble(to,{{"t","beacon"},{"n",int(members.size())},{"film",hint["title"].toString().left(60)}});
}
void Room::hearBeacon(int sender,const QJsonObject &o){
    if(!bus||!bus->online()||!bus->peers().contains(sender))return;
    const int count=o["n"].toInt();
    if(count<1||count>8)return;
    const bool news=nearby.session!=sender||nearby.count!=count||nearby.film!=o["film"].toString().left(60);
    nearby={sender,bus->channel(),count,o["film"].toString().left(60),clock.elapsed()};
    if(news)emit changed();
    // Beacons repeat every 8 s; forget the room when they stop.
    QTimer::singleShot(25000,this,[this,sender]{
        if(nearby.session==sender&&clock.elapsed()-nearby.at>=24000){nearby={};emit changed();}
    });
}
QVariantMap Room::nearbyRoom()const{
    if(viaMumble||nearby.session<0||!bus||!bus->online()||bus->channel()!=nearby.channel)return {};
    return {{"count",nearby.count},{"film",nearby.film},{"host",bus->name(nearby.session)}};
}
void Room::leaveMumble(){
    if(!viaMumble||!bus||!bus->online()||!welcomed)return;
    auto others=roomSessions();
    others.removeAll(bus->self());
    if(others.isEmpty())return;
    // Send immediately; the queue is dropped right after.
    outbox.clear();
    if(outbox.push("bye",0,others,{{"t","bye"}},clock.elapsed())){
        auto batch=outbox.take(clock.elapsed(),presentSessions());
        if(!batch.to.isEmpty()&&limiter.take(clock.elapsed()))bus->transmit(batch.to,batch.data);
    }
}

// Feature data is already Base64. Split the string directly instead of encoding
// audio again. A cumulative acknowledgement lets retries address only gaps.
namespace {
constexpr int featureChunk=740, maxFeatureChunks=9;
QString featureDigest(const QString &run,double start,const QString &encoded){
    const auto body=QJsonDocument(QJsonArray{run,start,encoded}).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QCryptographicHash::hash(body,QCryptographicHash::Sha256).toHex());
}
}
void Room::resetFeatures(){
    featureTx={};featureRx.clear();featureSent.clear();featureAcks.clear();
}
void Room::sendFeature(const QJsonObject &o,const QList<int> &peers){
    const bool isProbe=o["t"]=="align_probe";
    const QString run=isProbe?ownId:runId;
    // Probe point objects contain only ASCII numbers and Base64 descriptors.
    const auto encoded=isProbe?QString::fromLatin1(QJsonDocument(o["points"].toArray()).toJson(QJsonDocument::Compact)):o["d"].toString();
    if(encoded.isEmpty()||encoded.size()>(isProbe?13800:6200)||peers.isEmpty()||run.isEmpty())return;
    featureTx={};featureSent.clear();featureAcks.clear();
    featureTx.probe=isProbe;featureTx.run=run;featureTx.start=o["t0"].toDouble();
    featureTx.hash=featureDigest(isProbe?run+"-probe":run,featureTx.start,encoded);
    featureTx.expires=clock.elapsed()+30000;
    for(int k=0;k<encoded.size();k+=featureChunk){
        featureTx.chunks<<encoded.mid(k,featureChunk);featureSent<<-1;
    }
    for(int peer:peers)featureAcks[peer]=0;
}
void Room::featureTick(qint64 now){
    const auto roster=roomSessions();
    for(auto it=featureRx.begin();it!=featureRx.end();){
        if(!roster.contains(it.key())||now>=it->expires)it=featureRx.erase(it);
        else ++it;
    }
    if(featureAcks.isEmpty())return;
    auto &tx=featureTx;
    if(tx.run!=(tx.probe?ownId:runId)||now>=tx.expires){
        if(!tx.probe&&tx.run==runId)dialogMessage("部分成员未收到完整声音特征，请重试或手动校准");
        featureAcks.clear();featureTx={};featureSent.clear();return;
    }
    for(auto it=featureAcks.begin();it!=featureAcks.end();){
        if(!roster.contains(it.key()))it=featureAcks.erase(it);else ++it;
    }
    if(!limiter.ready(now,1)||!outbox.isEmpty())return;
    // First pass in order, then the least recently sent unacknowledged chunk.
    int index=-1;
    QList<int> to;
    for(int i=0;i<featureSent.size();++i){
        const auto sent=featureSent[i];
        if(sent>=0&&now-sent<2200)continue;
        if(index>=0&&sent>=featureSent[index])continue;
        QList<int> needs;
        for(auto it=featureAcks.cbegin();it!=featureAcks.cend();++it)
            if(!(it.value()&(1<<i))&&bus->peers().contains(it.key()))needs<<it.key();
        if(!needs.isEmpty()){index=i;to=needs;}
    }
    if(index<0)return;
    QJsonObject msg{{"t","align_part"},{"run",tx.run},{"h",tx.hash},{"t0",tx.start},
                    {"i",index},{"n",int(tx.chunks.size())},{"d",tx.chunks[index]}};
    if(tx.probe)msg["probe"]=true;
    const auto wire=QJsonDocument(msg).toJson(QJsonDocument::Compact);
    if(wire.size()>1000||!limiter.take(now))return;
    featureSent[index]=now;
    bus->transmit(to,wire);
}
void Room::featurePacket(int sender,const QJsonObject &o){
    const auto type=o["t"].toString(),run=o["run"].toString();
    const auto from=RoomHost::sessionId(sender);
    if(run.size()!=32||sender==bus->self())return;
    const bool lead=leading();
    if(type=="align_retry"){
        if(featureAcks.contains(sender)&&run==featureTx.run&&o["h"]==featureTx.hash)
            featureAcks[sender]=0;
        return;
    }
    if(type=="align_ack"){
        const int mask=o["mask"].toInt(-1);
        if(!featureAcks.contains(sender)||run!=featureTx.run||o["h"]!=featureTx.hash||
           mask<0||mask>featureTx.full())return;
        featureAcks[sender]|=mask;
        if(featureAcks[sender]==featureTx.full())featureAcks.remove(sender);
        return;
    }
    if(!lead&&from!=leader)return;
    if(lead&&run!=runId)return;
    if(type=="align_result"||type=="align_report"){
        if(run!=runId||(lead!=(type=="align_report"))||(!lead&&o["to"]!=uid))return;
        auto msg=o;msg["from"]=from;autoSync(msg);return;
    }
    if(type!="align_part")return;
    const bool isProbe=o["probe"].toBool();
    if(isProbe&&(lead||run!=remoteId||!runId.isEmpty()))return;
    const auto hash=o["h"].toString(),part=o["d"].toString();
    const int i=o["i"].toInt(-1),n=o["n"].toInt();
    if(hash.size()!=64||!o["t0"].isDouble()||std::abs(o["t0"].toDouble())>1e7||
       n<1||n>(isProbe?19:maxFeatureChunks)||i<0||i>=n||part.isEmpty()||part.size()>featureChunk||
       (i<n-1&&part.size()!=featureChunk))return;
    auto &rx=featureRx[sender];
    if(rx.run!=run){
        rx={};rx.probe=isProbe;rx.run=run;rx.start=o["t0"].toDouble();rx.hash=hash;
        rx.chunks.resize(n);rx.expires=clock.elapsed()+35000;
    }
    if(rx.probe!=isProbe||rx.hash!=hash||rx.start!=o["t0"].toDouble()||rx.chunks.size()!=n)return;
    const bool duplicate=rx.received&(1<<i);
    if(!duplicate){rx.chunks[i]=part;rx.received|=1<<i;}
    const bool complete=rx.received==rx.full();
    QString encoded;
    if(!duplicate&&complete){
        encoded=rx.chunks.join(QString());
        if(encoded.size()>(isProbe?13800:6200)||featureDigest(isProbe?run+"-probe":run,rx.start,encoded)!=hash){
            rx.chunks.fill(QString());rx.received=0;
            queueMumble({sender},{{"t","align_retry"},{"run",run},{"h",hash}});
            return;
        }
    }
    queueMumble({sender},{{"t","align_ack"},{"run",run},{"h",hash},{"mask",rx.received}});
    if(duplicate||!complete)return;
    if(isProbe){
        auto points=QJsonDocument::fromJson(encoded.toLatin1()).array();
        autoSync({{"t","align_probe"},{"run",run},{"from",from},{"points",points}});
        return;
    }
    autoSync({{"t",lead?"align_back":"align_feat"},{"run",run},{"from",from},
              {"t0",rx.start},{"d",encoded}});
}
