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
    if(t=="resource")return "Mumble 同步不支持发送资源，请改用直连或网页房间";
    if(t.startsWith("align_"))return "Mumble 同步不支持自动音频对齐，请手动校准";
    if(t=="chat"&&!o["img"].toString().isEmpty())return "Mumble 同步不支持聊天图片，可用 Mumble 文字聊天发送";
    return {};
}
void Room::mumble(const QString &name){
    if(connected())return;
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
    knocking.clear();lastRoom={};outbox.clear();limiter.reset();
    joinedAt=clock.elapsed();
    notice="正在 Mumble 频道中寻找房间…";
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
    queueMumble(to,{{"t","hello"},{"proto",5},{"version","3.0.0-beta.2.7"},{"name",nickname},{"src","PotPlayer"},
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
    else if(t=="calib_start"||t=="calib_cancel")key="calib";
    if(!outbox.push(key,priorityOf(t),to,o,clock.elapsed())){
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
    if(!limiter.ready(now))return;
    auto batch=outbox.take(now,presentSessions(),[](QJsonObject &body,const PluginItem &item,qint64 at){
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
    if(t=="hb"||t=="state"){queueMumble(others,o);return;}
    if(t=="chat"){
        QJsonObject line{{"t","chat"},{"text",o["text"].toString()}};
        const auto before=outbox.size();
        queueMumble(others,line);
        if(!others.isEmpty()&&outbox.size()==before)return;
        deliverLocal({{"t","chat"},{"text",line["text"]}});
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
        authorityInput(me,{{"t","hello"},{"proto",5},{"name",nickname}});
        const auto present=presentSessions();
        for(auto it=knocking.cbegin();it!=knocking.cend();++it)
            if(present.contains(it.key()))authorityInput(it.key(),{{"t","hello"},{"proto",5}});
        knocking.clear();
    }else{
        auto present=presentSessions();
        present<<me;present.remove(departed);
        relay->restore(snapshot,present);
        relay->announce();
    }
    emit event(QString("本机成为 Mumble 同步房间的主控（第 %1 轮）").arg(nextTerm));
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
    if(!viaMumble||!bus)return;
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
    if(t=="hello"){if(!welcomed&&!local)knocking[sender]=now;return;}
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
    if(!viaMumble)return;
    if(!bus||!bus->online()){stop("Mumble 已断开，同步已结束");return;}
    if(RoomHost::sessionId(bus->self())!=uid||bus->channel()!=joinedChannel){
        const auto name=nickname;
        stop("Mumble 频道已变化，正在重新寻找房间");
        mumble(name);
        return;
    }
    const auto present=presentSessions();
    knocking.removeIf([&](auto it){return !present.contains(it.key());});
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
    flushMumble();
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
