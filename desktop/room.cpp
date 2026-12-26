#include "version.h"
#include "room.h"
#include "chatlog.h"
#include <QUuid>
#include "sync_health.h"
#include "routes.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QNetworkInterface>
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QtConcurrentRun>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

QString checkedImage(QString);
Room::Room(QObject *parent):QObject(parent),uid(roomId()),token(roomId()) {
    clock.start();
    retry.setSingleShot(true);
    connect(&retry,&QTimer::timeout,this,&Room::dial);
    connect(&tick,&QTimer::timeout,this,&Room::pulse);
    scheduledWake.setTimerType(Qt::PreciseTimer);
    scheduledWake.setSingleShot(true);
    connect(&scheduledWake,&QTimer::timeout,this,&Room::syncTick);
    connect(&poller,&QFutureWatcher<Transport>::finished,this,[this]{
        if (pollTicket==epoch->load()) ingest(poller.result(),applying);
        pollTicket=0;
        if(pending.active||pendingVolume>=0)dispatch();
    });
#ifdef Q_OS_WIN
    // Do not run a full poll at input cadence: that would change heartbeat
    // timing and the sampled trajectory. Only a changed transport or a
    // discontinuity requests a full, file-verified read. One hint at a time.
    alignWake.setSingleShot(true);
    alignWake.setTimerType(Qt::PreciseTimer);
    connect(&alignWake,&QTimer::timeout,this,[this]{
        const auto now=clock.elapsed();
        if(!online()||!ready||!correct||browser||simulated||waiting||calibrating||
           pending.active||(applying&&pollTicket)||!state.valid||!state.playing||
           !remote.active||!remote.playing||now-alignStamp>75||now-remoteTime>3000)return;
        const double projected=remote.position+adjust+remoteTransit+(now-remoteTime)/1000.;
        const double error=projected-currentPosition();
        if(qAbs(projected-alignTarget)>.15||qAbs(error)<=threshold||
           (error>0?1:-1)!=direction||!pot.allowCorrection(now,direction))return;
        deviations=0;
        enqueue(true,alignTarget+.012,false,PotIntent::Correction);
    });
    controlProbe.setTimerType(Qt::PreciseTimer);
    controlProbe.setInterval(12);
    const auto mayProbe=[this]{
        return ready&&online()&&!browser&&!simulated&&target.window&&state.valid&&
               !pending.active&&!pollTicket&&!pot.busy(clock.elapsed())&&!calibrating&&!waiting;
    };
    connect(&controlProbe,&QTimer::timeout,this,[this,mayProbe]{
        if(controlTicket||!mayProbe())return;
        controlTicket=epoch->load();
        const auto now=clock.elapsed();
        const bool position=now-lastPositionProbe>=(state.playing?29:95);
        if(position)lastPositionProbe=now;
        controlWatcher.setFuture(QtConcurrent::run(potControlHint,target.window,
                                                  static_cast<PotReading>(pot),now,position));
    });
    connect(&controlWatcher,&QFutureWatcherBase::finished,this,[this,mayProbe]{
        if(controlTicket==epoch->load()&&mayProbe()){
            const auto hint=controlWatcher.result();
            if(hint.poll)dispatch();
            else if(hint.position>=0&&clock.elapsed()-hint.at<24)pot.edge(hint.at,hint.position);
        }
        controlTicket=0;
    });
    connect(this,&Room::timeChanged,this,[this]{
        const bool active=ready&&!browser&&!simulated&&state.valid&&target.window&&online();
        const int interval=state.playing?12:(!pending.active&&!applying&&clock.elapsed()-commandAt>5000?60:24);
        if(active&&(!controlProbe.isActive()||interval!=controlProbe.interval()))controlProbe.start(interval);
        if(!active)controlProbe.stop();
    });
#endif
    tick.setTimerType(Qt::PreciseTimer);
    tick.start(150);
}
Room::~Room() {
    tick.stop();
    stop({});
    poller.waitForFinished();
}
QVariantMap Room::info() const {
    // The empty layout is immutable. Share it across reads and only replace
    // occupied positions, preserving the original last-occupant ordering.
    static const QVariantList emptySeats=[]{
        QVariantList seats;
        seats.reserve(24);
        for(auto row:QString("ABCD"))for(int col=1;col<=6;++col)
            seats.append(QVariantMap{{"uid",""},{"name",""},{"seat",QString(row)+QString::number(col)},{"requesting",false}});
        return seats;
    }();
    auto seats=emptySeats;
    for(const auto &member:members){
        const auto seat=member.toMap().value("seat").toString();
        if(seat.size()!=2)continue;
        const int row=seat.at(0).unicode()-'A',col=seat.at(1).unicode()-'1';
        if(row>=0&&row<4&&col>=0&&col<6)seats[6*row+col]=member;
    }
    auto roster=members;
    QVariantMap details;diagnostics(roster,details);
    // Only a masked suffix reaches the card. copyInvite() keeps the full link
    // and its secret out of the QML model.
    const auto marker=online()&&!viaMumble?link.section('#',1).right(4):QString{};
    return {{"inviteMark",marker},{"health",details},{"route",originUrl.isEmpty()?routeLabel:QString("网页影厅")},{"dual",routes.size()>1},{"clockSynced",clockSynced},{"clockOffset",referenceOffset()},{"jitter",qRound(1000*jitter)},{"reconnects",reconnects},
        {"offsetEnabled",adjust!=0},{"offsetValue",rememberedOffset},{"demo",!companions.isEmpty()},{"utc",schedule["utc"].toDouble()},{"at",schedule["start"].toDouble()},{"nickname",nickname},{"online",online()},{"connecting",connected()&&!online()},{"me",uid},{"leader",leader},
        {"leading",leading()},{"locked",locked},{"members",roster},{"seats",seats},{"status",notice},{"retrying",retry.isActive()},{"rejoining",rejoining()},{"attempt",qBound(1,attempts+1,attemptLimit())},{"attemptLimit",attemptLimit()},
        {"manualHold",manualHold},{"canControl",calibrating||leading()||!locked},{"comparing",comparing>0},{"rtt",qRound(rtt*1000)},{"offset",adjust},
        {"host",relay->listening()},{"cloud",!originUrl.isEmpty()},{"mumbleChannel",viaMumble?joinedChannel:-1},{"mediaPath",historySource()},{"mumble",viaMumble},{"waiting",waiting},{"calibrating",calibrating},
        {"schedule",schedule["utc"].toDouble()>0?QDateTime::fromMSecsSinceEpoch(schedule["utc"].toDouble()*1000).toString("HH:mm:ss"):QString()},
        {"chatCompatible",chatCapable},{"film",hint["title"].toString()},{"ep",hint["ep"].toString()},{"shared",!ownId.isEmpty()},
        {"local",local.value("title").toString()},{"selected",!target.path.isEmpty()},{"channelRoom",nearbyRoom()},{"correctionDelayed",correct&&pot.delayed()}};
}
QVariantMap Room::timeline() const {
    return {{"ready",ready&&state.valid},{"playing",state.playing},{"position",state.position},{"duration",state.duration},
            {"volume",ready&&state.valid?state.localVolume:-1}};
}
QString Room::interfaceAddress(bool tailscale)const{
    return hostingAddress(tailscale?1:2).section(',',0,0);
}
QString Room::hostingAddress(int mode)const{
    QStringList lan,tail;
    for(const auto &address:addresses()){
        QHostAddress ip(address);
        if(ip.isLoopback())continue;
        if(tailAddress(ip))tail<<address;else lan<<address;
    }
    if(mode==0&&lan.isEmpty()&&tail.isEmpty())return "127.0.0.1";
    return (mode==1||(mode==0&&!tail.isEmpty())?tail:lan).mid(0,2).join(',');
}
bool Room::validBinding(QString address)const{
    if(address.isEmpty())return false;
    if(!address.contains(','))return addresses().contains(address);
    return address==hostingAddress(1)||address==hostingAddress(2);
}
void Room::resync(bool publish){
    if(!online()||!ready||!state.valid||calibrating)return;
    pot.converged();emit changed();
    if(publish||leading())push(currentPosition(),state.playing,"seek");
    else follow(true);
}
QStringList Room::addresses()const{
    QStringList result;
    static const QRegularExpression virtualNet("docker|vethernet|hyper-v|virtualbox|vmware|wsl",QRegularExpression::CaseInsensitiveOption);
    for(const auto &net:QNetworkInterface::allInterfaces()){
        if(!net.flags().testFlag(QNetworkInterface::IsUp)||virtualNet.match(net.humanReadableName()).hasMatch())continue;
        for(const auto &e:net.addressEntries()){
            auto ip=e.ip();
            if(ip.isLoopback()||ip.isLinkLocal()||ip.isMulticast()||ip.isNull()||!ip.scopeId().isEmpty())continue;
            if(tailAddress(ip)?net.humanReadableName().contains("tailscale",Qt::CaseInsensitive):ip.isPrivateUse())
                result<<ip.toString();
        }
    }
    result.removeDuplicates();
    auto rank=[](const QString &s){QHostAddress ip(s);return (tailAddress(ip)?0:2)+(ip.protocol()==QAbstractSocket::IPv6Protocol);};
    std::stable_sort(result.begin(),result.end(),[&](auto &a,auto &b){return rank(a)<rank(b);});
    result<<"127.0.0.1";return result;
}
void Room::host(const QString &name,const QString &address,int requested) {
    if (connected()) return;
    if (name.simplified().isEmpty() || !validBinding(address) || requested<0 || requested>65535) {
        notice="请填写昵称并选择本机的地址"; emit changed(); return;
    }
    QString invite=relay->listen(QHostAddress(address.section(',',0,0)),quint16(requested),uid,token,QHostAddress(address.section(',',1,1)));
    if (invite.isEmpty()) { notice="无法监听该地址或端口，试试其他端口";emit changed();return; }
    join(name,invite);
}
void Room::join(const QString &name,const QString &invite) {
    if (connected()) return;
    const auto url=QUrl::fromEncoded(invite.trimmed().toUtf8(),QUrl::StrictMode);
    auto choices=invitationAddresses(url);
    if(choices.isEmpty()||name.simplified().isEmpty()){
        stop("请填写昵称和完整的 cinesync:// 直连邀请");return;
    }
    nickname=name.simplified().left(20);
    link=invite.trimmed();
    key=url.fragment();
    routes=choices;route=0;
    port=url.port(52520);
    dial();
}
void Room::disconnectClient() {
    if(racing){auto probe=racing.data();racing.clear();delete probe;}
    if(pathQuery){auto job=pathQuery.data();pathQuery.clear();job->disconnect(this);job->kill();job->deleteLater();}
    activeAddress.clear();routeLabel.clear();pathChecked=-8000;
    if(creating){auto c=creating.data();creating.clear();c->disconnect(this);c->abort();c->deleteLater();}
    if(ws){auto w=ws.data();ws.clear();w->disconnect(this);w->abort();w->deleteLater();}
    if (!socket) return;
    auto old=socket.data();
    socket=nullptr;
    old->disconnect(this);
    old->abort();
    old->deleteLater();
}
void Room::dial() {
    if (link.isEmpty()) return;
    disconnectClient();
    retry.stop();
    if(!originUrl.isEmpty()){connectCloud();return;}
    welcomed=false;lastSeq=-1;
    notice=routes.size()>1?"正在验证影厅并比较两条线路…":"正在验证影厅…";
    racing=startRace(this,routes,port,key,[this](QTcpSocket *s,QString address,bool mismatch){
        racing.clear();
        if(!s){
            if(mismatch)return stop("影厅密钥不匹配，请重新获取邀请");
            return lost();
        }
        emit event(routes.size()>1?"已通过双地址探测并选定线路":"直连验证通过");
        activeAddress=address;
        routeLabel=tailAddress(QHostAddress(address))?"Tailscale":"TCP 直连";
        attachSocket(s);
    });
    emit changed();
}
bool Room::adopt(Room &c){
    if(&c==this||!c.online()||(!c.socket&&!c.ws)||!c.companions.isEmpty())return false;
    // Keep the old host and its guests alive until the new server accepts us.
    if(c.socket&&c.socket->state()!=QTcpSocket::ConnectedState)return false;
    if(c.ws&&c.ws->state()!=QAbstractSocket::ConnectedState)return false;
    stop({});
    relay.swap(c.relay);
    chatFile=c.chatFile;chatCapable=c.chatCapable;chatService=c.chatService;
    uid=c.uid;token=c.token;nickname=c.nickname;link=c.link;key=c.key;leader=c.leader;
    members=c.members;chat=c.chat;originUrl=c.originUrl;routes=c.routes;port=c.port;
    if(chatFile.isEmpty()&&!chatRoot.isEmpty()){
        startArchive();
        for(auto &entry:chat){auto row=entry.toMap();if(!saveChat){row["sessionOnly"]=true;entry=row;}ChatLog::store(chatFile,row);}
    }
    joinedBefore=c.joinedBefore;welcomed=c.welcomed;lastSeq=c.lastSeq;locked=c.locked;notice=c.notice;
    snapshot=c.snapshot;schedule=c.schedule;scheduled=c.scheduled;deltaUtc=c.deltaUtc;clockSamples=c.clockSamples;
    page=c.page;remoteId=c.remoteId;hint=c.hint;work=c.work;probe=c.probe;remote=c.remote;
    remoteTime=clock.elapsed()-(c.clock.elapsed()-c.remoteTime);remoteTransit=c.remoteTransit;
    armSchedule();
    activeAddress=c.activeAddress;routeLabel=c.routeLabel;lastSeen=clock.elapsed();lastPing=-5000;
    if(auto s=c.socket.data()){
        c.socket.clear();s->disconnect(&c);s->setParent(this);attachSocket(s,false);
    }else{
        auto w=c.ws.data();c.ws.clear();w->disconnect(&c);w->setParent(this);ws=w;attachCloud(w);
    }
    c.link.clear();c.members.clear();c.tick.stop();
    if(!hint.isEmpty()){updateMatches(!askFirst||!askFirst());tryProbe();}
    emit changed();emit chatChanged();emit timeChanged();
    return true;
}
void Room::attachSocket(QTcpSocket *s,bool handshake){
    socket=s;lastSeen=clock.elapsed();s->setReadBufferSize(2400001);
    connect(s,&QTcpSocket::readyRead,this,[this,s]{
        while (socket==s && s->canReadLine()) {
            auto data=s->readLine();
            if (data.size()>(welcomed?2400000:4096)) return stop("收到超长影厅消息");
            auto doc=QJsonDocument::fromJson(data);
            if (!doc.isObject()) return stop("对方的影厅协议不兼容");
            lastSeen=clock.elapsed();
            process(doc.object());
        }
        if (socket==s && s->bytesAvailable()>2400000) stop("收到超长影厅消息");
    });
    connect(s,&QTcpSocket::errorOccurred,this,[this](auto){lost();});
    connect(s,&QTcpSocket::disconnected,this,&Room::lost);
    if(!handshake)return;
    write({{"t","hello"},{"proto",5},{"chatV1",true},{"version",CINESYNC_VERSION},{"uid",uid},{"token",token},
                   {"key",key},{"name",nickname},{"src","PotPlayer"},{"tz",QDateTime::currentDateTime().offsetFromUtc()/60},
                   {"caps",QJsonArray{"media","text"}}});
    emit changed();
}
void Room::lost() {
    emit event("影厅连接中断");
    ++reconnects;clockSynced=false;clockSamples.clear();peerState.clear();
    disconnectClient();
    invalidate(true);
    members.clear(); leader.clear();
    if (link.isEmpty()) return;
    if(++attempts>=attemptLimit())return stop(originUrl.isEmpty()?"邀请中的地址均不可达，请确认影厅或网络":"无法连接网页影厅，请检查同步服务器或使用直连");
    if(originUrl.isEmpty()&&!routes.isEmpty())route=(route+1)%routes.size();
    notice="连接中断，正在重试…";
    // Allow an established room to survive a temporary network switch.
    retry.start(joinedBefore?qMin(15000,2000*attempts):route?250:3000);
    emit changed();
}
void Room::stop(const QString &why) {
    retry.stop();
    leaveMumble();
    if(connected())emit event(why.isEmpty()?"已退出影厅":"影厅连接已结束");
    link.clear(); key.clear();
    disconnectClient();
    while(!companions.isEmpty()){auto bot=companions.takeLast();bot->leave();bot->deleteLater();}
    relay->stop();
    uid=roomId();token=roomId();
    invalidate();heldPlayer=0;choosing=held=false;
    chatFile.clear();chatCapable=chatService=false;chatKnocks.clear();recentEffects.clear();nextEmoji.clear();
    members.clear(); chat.clear(); leader.clear(); routes.clear();
    playOwner.clear();playClock=0;
    joinedBefore=false;
    locked=welcomed=calibrating=waiting=resume=simulated=false;
    scheduledWake.stop();scheduled=deltaUtc=0;holdReason.clear();originUrl.clear();snapshot={};schedule={};page={};attempts=route=0;
    rtt=jitter=deltaUtc=0;clockSynced=false;clockSamples.clear();reconnects=0;peerState.clear();
    viaMumble=false;authority=-1;term=0;joinedChannel=-1;knocking.clear();nudged.clear();lastRoom={};outbox.clear();
    resetFeatures();
    notice=why;
    emit changed();
    emit chatChanged();
}
void Room::leave() {stop({});}
void Room::copyInvite() {
    if (online()&&viaMumble) {notice="Mumble 同步无需邀请：请成员进入同一语音频道后选择「Mumble 频道」";emit changed();return;}
    if (online()) { QGuiApplication::clipboard()->setText(link); notice="已复制观影邀请，请只发给受邀成员";emit changed(); }
}
#include "room_chat.inc"
void Room::chooseSeat(const QString &seat) {if (online()) write({{"t","seat"},{"seat",seat}});}
void Room::deny(const QString &id){if(leading())write({{"t","leader_deny"},{"to",id}});}
void Room::give(const QString &id) {if (leading()) write({{"t","leader_give"},{"to",id}});}
void Room::requestLead(bool on) {if (online()&&!leading()) write({{"t","leader_request"},{"on",on}});}
void Room::setLocked(bool on) {if (leading()) write({{"t","control"},{"mode",on?"leader":"all"}});}
void Room::write(QJsonObject o) {
    if(viaMumble){toMumble(o);return;}
    if(ws){toCloud(o);return;}
    if (socket && socket->state()==QAbstractSocket::ConnectedState && socket->bytesToWrite()<512000)
        socket->write(QJsonDocument(o).toJson(QJsonDocument::Compact)+'\n');
}
bool Room::acceptOrder(const QJsonObject &packet,const QString &sender){
    if(viaMumble){
        const auto tick=packet["order"].toInteger();
        if(tick<=0)return true; // older peer
        if(tick>=(1LL<<52)||tick<playClock||(tick==playClock&&sender<=playOwner))return false;
        playClock=tick;playOwner=sender;
        return true;
    }
    // TCP preserves server order. Until our latest operation is echoed,
    // another sender's state must precede it. Do not undo the local gesture.
    if(sender==uid){
        if(packet["op"].toInt()==awaitingOp)awaitingOp=0;
        return false;
    }
    if(awaitingOp&&clock.elapsed()-lastOwn<echoTimeout())return false;
    awaitingOp=0;
    return true;
}
void Room::process(const QJsonObject &o) {
    const QString type=o["t"].toString(),sender=o["from"].toString();
    if (type=="error") return stop(o["text"].toString().left(140));
    if (!welcomed) {
        if (type=="welcome" && o["you"]==uid) {chatService=viaMumble||o["chatV1"].toBool();welcomed=true;return;}
        return stop("影厅验证异常");
    }
    if(type=="snapshot"&&!viaMumble&&leading()){lastBeat=-100000;return;}
    if (type=="room") {
        auto next=o["members"].toArray();
        if (next.isEmpty() || next.size()>8) return stop("影厅成员信息无效");
        QSet<QString> ids;
        QVariantList roster;
        for (auto value:next) {
            auto m=value.toObject();
            auto id=m["uid"].toString();
            if (id.isEmpty() || ids.contains(id)) return stop("成员身份无效");
            ids.insert(id);
            roster<<QVariantMap{{"uid",id},{"name",m["name"].toString().left(20)},{"seat",m["seat"].toString().left(2)},
                                {"host",id==o["host"].toString()},{"requesting",m["requesting"].toBool()}};
        }
        if (!ids.contains(uid)||!ids.contains(o["leader"].toString())) return stop("影厅主控无效");
        bool entering=!online(),newPeer=roster.size()>members.size();
        if (leader!=o["leader"].toString()) {
            peerState.clear();deviations=direction=0;
            if(viaMumble&&!entering){
                // Same film, new controller. Retain the player, tab and calibration.
                outbox.dropPlayback();resetFeatures();
                remote={};pending={};runId.clear();lastOwn=0;lastBeat=-100000;
                clearProbe();ownId.clear();remoteId.clear();hint={};work={};matches.clear();
            }else invalidate(entering&&joinedBefore);
            leader=o["leader"].toString();
            notice=leader==uid?"你是影厅主控":"已加入影厅";
        }
        peerState.removeIf([&](const std::pair<const QString&,PeerState&> &p){
            for(auto r:roster)if(r.toMap()["uid"].toString()==p.first)return false;
            return true;
        });
        joinedBefore=true;attempts=0;
        if(entering)startArchive();
        chatCapable=viaMumble||chatService;
        for(const auto &value:next){
            const auto m=value.toObject();
            if(m["uid"]!=uid&&!m["chatV1"].toBool())chatCapable=false;
        }
        members=roster;
        roomFlags(o);
        locked=o["control"]=="leader";
        if(locked&&!leading()&&awaitingOp){awaitingOp=0;recoveringState=true;}
        if (entering) { lastBeat=-1000;lastPing=-5000; }
        // Over Mumble the leader answers a newcomer with an immediate state snapshot.
        if (newPeer && leading() && viaMumble) lastBeat=-100000;
        if (newPeer && leading() && !ownId.isEmpty()) {
            write({{"t","media"},{"data",mediaData(ownId,local)}});
            publishProbe();
        }
        emit changed();
        return;
    }
    if (!online()) return;
    if (type.startsWith("align_")) {autoSync(o);return;}
    if(type=="page"&&sender==leader&&!leading()){onPage(o["page"].toObject());return;}
    if(type=="resource"&&sender!=uid&&o["data"].toString().size()<=1400000){
        for(auto m:members)if(m.toMap()["uid"]==sender){emit resource(m.toMap()["name"].toString(),o["data"].toString());break;}
        return;
    }
    if (type=="pong") {
        auto stamp=o["utc"].toDouble(o["at"].toDouble()/1000);
        // "held" is the time the reply waited in the sender's rate-limited queue (Mumble mode).
        double sample=clock.elapsed()/1000.-o["ts"].toDouble(-100)-qBound(0.,o["held"].toDouble(),15.);
        if(sample<0||sample>=15)return;
        if(stamp>0&&!clockSynced)emit event(QString("影厅校时完成 · 往返 %1 ms").arg(qRound(sample*1000)));
        if((sample>.35&&rtt<=.35)||(sample<=.35&&rtt>.35))
            emit event(QString("影厅往返延迟 %1 ms").arg(qRound(sample*1000)));
        if(stamp>0){
            clockSynced=true;
            // Use the offset of the fastest recent exchange (NTP style): its
            // midpoint is the least distorted by queueing on either leg.
            clockSamples.append({sample,stamp-QDateTime::currentMSecsSinceEpoch()/1000.+sample*.5});
            while(clockSamples.size()>8)clockSamples.removeFirst();
            const auto best=std::min_element(clockSamples.cbegin(),clockSamples.cend(),[](const auto &a,const auto &b){return a.first<b.first;});
            deltaUtc=qBound(-300.,best->second,300.);
        }
        if(stamp>0&&!schedule.isEmpty())armSchedule();
        if (sample>=0 && sample<15) {if(rtt)jitter=.75*jitter+.25*qAbs(sample-rtt);rtt=rtt?rtt*.7+sample*.3:sample;emit changed();}
    } else if (type=="chat") {
        chatReceived(o);
    } else if (type=="media" && sender==leader && !leading()) {
        auto raw=o["data"].toString();
        if (raw.size()>2048) return;
        const auto info=QJsonDocument::fromJson(raw.toUtf8()).object();
        QString id=info["id"].toString();
        static const QRegularExpression idPattern("^[a-f0-9]{32}$");
        if (!idPattern.match(id).hasMatch() || id==remoteId) return;
        if (!info["movie"].isNull() && !validMovie(info["movie"].toObject())) return;
        invalidate();
        if(id!=remoteId){peerState.clear();deviations=direction=0;}
        remoteId=id;
        hint=info["movie"].toObject();
        const auto extra=info["work"].toObject();
        work=validWork(extra)?extra:QJsonObject{};
        if (hint.isEmpty()) notice="主控已取消分享";
        else updateMatches(!askFirst||!askFirst());
        emit changed();
    } else if (type=="hb" || type=="state") {
        if(calibrating||waiting)return;
        if (!o["playing"].isBool() || !o["pos"].isDouble() || qAbs(o["pos"].toDouble())>1e7) return;
        if (type=="state") {
            auto seq=o["seq"].toInteger(-1);
            if (seq<=lastSeq) return;
            lastSeq=seq;
        }
        if(type=="state"&&!viaMumble&&!acceptOrder(o,sender))return;
        if(type=="hb"&&sender!=uid){
            if(o.contains("clip")&&o["clip"].toString()!=(leading()?ownId:remoteId))return;
            for(auto m:members)if(m.toMap()["uid"].toString()==sender){
                auto &p=peerState[sender];
                const double lag=qBound(0.,o["rtt"].toDouble(),30.);
                const double noise=p.stamp&&clock.elapsed()-p.stamp<8000?.75*p.noise+.25*qAbs(p.lag-lag):0;
                p={clock.elapsed(),o["pos"].toDouble(),lag,o["playing"].toBool(),qBound(0.,o["dur"].toDouble(),1e7),
                   noise,SyncHealth::validated(o["check"].toObject())};
                break;
            }
        }
        if (sender==uid || sender.isEmpty() || (sender!=leader && (type=="hb"||locked))) return;
        if (o.contains("clip") && o["clip"].toString()!=(leading()?ownId:remoteId)) return;
        if(viaMumble){
            if(type=="state"&&!acceptOrder(o,sender))return;
            if(type=="hb"){
                const auto tick=o["order"].toInteger();
                // A peer-to-peer operation may be lost. Do not veto the
                // leader's recovery heartbeats forever on a gap in delivery.
                if(tick>0&&tick<playClock&&clock.elapsed()-qMax(lastOwn,remoteTime)<3000)return;
                if(tick>playClock&&tick<(1LL<<52)){playClock=tick;playOwner.clear();}
            }
        }
        // lastOwn==0 means we never pushed; do not drop the first heartbeat of a fresh Room.
        const bool recover=type=="hb"&&recoveringState&&sender==leader;
        if (type=="hb" && !recover && ((!correct&&state.valid&&state.playing==o["playing"].toBool())||(lastOwn>0&&clock.elapsed()-lastOwn<900))) return;
        recoveringState=false;
        remoteTime=clock.elapsed();
        // Direct and cloud messages cross sender->server and server->receiver.
        // Mumble pings already include the authority's leg, so don't add it twice.
        double peer=qBound(0.,o["rtt"].toDouble(),15.);
        auto prior=peerState.constFind(sender);
        if(!peer&&prior!=peerState.cend()&&remoteTime-prior->stamp<10000)peer=prior->lag;
        remoteTransit=SyncHealth::transit(peer,rtt,viaMumble);
        remote={true,o["playing"].toBool(),o["pos"].toDouble()};
        const auto rate=o["rate"].toDouble();
        if(browser&&rate>=.1&&rate<=16)remote.rate=rate;
        const auto reason=o["reason"].toString(o["action"].toString());
        follow(type=="state"||recover,reason=="play"||reason=="pause"||
               (reason=="schedule"&&!state.playing&&qAbs(state.position-remote.position-adjust)<.60)||
               (reason.isEmpty()&&state.valid&&state.playing!=remote.playing));
        emit receivedState();
    }
}
