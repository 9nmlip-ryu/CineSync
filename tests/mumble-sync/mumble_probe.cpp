// Headless end-to-end check of room sync over a real murmur server.
// Each simulated member is a separate Mumble TLS session (minimal control-channel
// client, no audio) driving a Room in simulated-player mode through MumbleBus.
//
//   MUMBLE_TEST_PASSWORD=... CineSyncMumbleProbe <host> <port> [channel-name]
#include "room.h"
#include "mumble_wire.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSslSocket>
#include <QThread>
#include <QTimer>
#include <cmath>
#include <cstdio>
#include <memory>

static QElapsedTimer runClock;
static void say(const QString &line){
    std::printf("[%7.3f] %s\n",runClock.elapsed()/1000.,qUtf8Printable(line));
    std::fflush(stdout);
}

class MiniMumble final: public QObject {
public:
    MumbleBus bus;
    QString nick;
    int session=-1,sent=0,received=0,bytesOut=0,maxPerSecond=0;
    QMap<int,QPair<QString,int>> users;
    QMap<int,QString> channels;
    QList<qint64> sendTimes;
    MiniMumble(QString name):nick(std::move(name)){
        socket.setPeerVerifyMode(QSslSocket::VerifyNone);
        connect(&socket,&QSslSocket::encrypted,this,[this]{
            say(nick+" TLS ok, server cert sha256 "+QString::fromLatin1(socket.peerCertificate().digest(QCryptographicHash::Sha256).toHex().left(16))+"…");
            write(0,mumble::num(1,0x010400)+mumble::str(2,"CineSync probe")+mumble::str(3,"headless"));
            write(2,mumble::str(1,nick)+mumble::str(2,password)+mumble::num(5,1));
        });
        connect(&socket,&QSslSocket::readyRead,this,[this]{read();});
        connect(&socket,&QSslSocket::disconnected,this,[this]{session=-1;publish();});
        connect(&ping,&QTimer::timeout,this,[this]{write(3,mumble::num(1,quint64(QDateTime::currentMSecsSinceEpoch())));});
        connect(&bus,&MumbleBus::outgoing,this,[this](QList<int> to,QByteArray data){
            QList<quint32> receivers;
            for(int s:to)if(users.contains(s)&&users[s].second==channel())receivers<<quint32(s);
            if(receivers.isEmpty())return;
            write(mumble::pluginDataType,mumble::pluginData(receivers,MumbleBus::dataId(),data));
            ++sent;bytesOut+=int(data.size());
            const auto now=runClock.elapsed();
            sendTimes<<now;
            int window=0;for(auto t:sendTimes)if(now-t<1000)++window;
            maxPerSecond=qMax(maxPerSecond,window);
        });
    }
    void open(const QString &host,int port,const QString &secret){
        password=secret;socket.connectToHostEncrypted(host,quint16(port));ping.start(5000);
    }
    void crash(){ping.stop();socket.abort();session=-1;publish();}
    int channel()const{return users.value(session).second;}
    void join(int id){write(9,mumble::num(1,session)+mumble::num(5,id));}
    // Bypass Room and the client limiter (used to confirm the server-side limits).
    void raw(int to,const QByteArray &data,const QByteArray &id=MumbleBus::dataId()){
        write(mumble::pluginDataType,mumble::pluginData({quint32(to)},id,data));
    }
    bool ready()const{return session>=0;}
private:
    QSslSocket socket;
    QTimer ping;
    QByteArray buffer;
    QString password;
    void write(int type,const QByteArray &payload){
        if(socket.isEncrypted())socket.write(mumble::frame(type,payload));
    }
    void publish(){
        if(session<0){bus.update(-1,-1,{},{});return;}
        QMap<int,QString> peers;
        for(auto it=users.cbegin();it!=users.cend();++it)if(it.key()!=session&&it->second==channel())peers[it.key()]=it->first;
        bus.update(session,channel(),users.value(session).first,peers,"murmur-test / "+channels.value(channel()));
    }
    void read(){
        buffer+=socket.readAll();
        while(buffer.size()>=6){
            const int type=qFromBigEndian<quint16>(buffer.constData());
            const auto size=qFromBigEndian<quint32>(buffer.constData()+2);
            if(buffer.size()<6+qint64(size))return;
            const auto data=buffer.mid(6,size);buffer.remove(0,6+size);
            mumble::Packet p;
            if(type==1||!p.parse(data))continue;
            const int id=int(p.n.value(1));
            switch(type){
                case 4:say(nick+" rejected: "+p.text(2));break;
                case 5:session=id;say(nick+QString(" authenticated as session %1").arg(id));publish();break;
                case 7:if(p.t.contains(3))channels[id]=p.text(3);break;
                case 8:users.remove(id);if(session>=0)publish();break;
                case 9:{
                    auto &u=users[id];
                    if(p.t.contains(3))u.first=p.text(3);
                    if(p.n.contains(5))u.second=int(p.n[5]);
                    if(session>=0)publish();
                    break;
                }
                case mumble::pluginDataType:{
                    const int from=p.n.contains(1)?int(p.n[1]):-1;
                    if(p.t.value(4)!=MumbleBus::dataId()||!users.contains(from)||users[from].second!=channel())break;
                    ++received;bus.deliver(from,p.t.value(3));
                    break;
                }
            }
        }
    }
};

template<class P> static bool until(P test,int timeout){
    QElapsedTimer t;t.start();
    do{
        QCoreApplication::processEvents(QEventLoop::AllEvents,20);
        if(test())return true;
        QThread::msleep(5);
    }while(t.elapsed()<timeout);
    return false;
}
struct Member {
    QString name;
    std::unique_ptr<MiniMumble> link;
    std::unique_ptr<Room> room;
};
static QVariantMap film(){
    return {{"title","Mumble 同步测试"},{"ep","S01E01"},{"year","2026"},{"duration",3600},{"bytes",1000000},{"sample",QString(64,'c')},{"path","/tmp/demo.mkv"}};
}
static QString describe(Member &m){
    auto t=m.room->timeline(),i=m.room->info();
    return QString("%1 %2 pos=%3 %4 leader=%5 authority=s%6 rtt=%7ms")
        .arg(m.name,-6).arg(m.room->leading()?"[主控]":"      ")
        .arg(t["position"].toDouble(),8,'f',2).arg(t["playing"].toBool()?"播放":"暂停")
        .arg(i["leader"].toString()).arg(m.room->authoritySession()).arg(i["rtt"].toInt());
}

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    runClock.start();
    auto args=app.arguments();
    const bool limits=args.removeAll("--limits")>0;
    const QString host=args.value(1,"127.0.0.1");
    const int port=args.value(2,"64741").toInt();
    const QString channelName=args.value(3);
    const auto password=qEnvironmentVariable("MUMBLE_TEST_PASSWORD");
    int failures=0;
    auto check=[&](bool ok,const QString &what){say((ok?"PASS ":"FAIL ")+what);if(!ok)++failures;return ok;};

    std::vector<std::unique_ptr<Member>> members;
    auto spawn=[&](const QString &name)->Member&{
        auto m=std::make_unique<Member>();
        m->name=name;m->link=std::make_unique<MiniMumble>(name);m->room=std::make_unique<Room>();
        m->room->useMumble(&m->link->bus);
        QObject::connect(m->room.get(),&Room::event,[name](QString e){say(name+" · "+e);});
        m->link->open(host,port,password);
        members.push_back(std::move(m));
        return *members.back();
    };
    auto settle=[&](Member &m){
        if(!until([&]{return m.link->ready();},8000))return false;
        if(!channelName.isEmpty()){
            for(auto it=m.link->channels.cbegin();it!=m.link->channels.cend();++it)
                if(it.value()==channelName)m.link->join(it.key());
            until([&]{return m.link->bus.channel()>=0&&m.link->channels.value(m.link->bus.channel())==channelName;},3000);
        }
        return true;
    };
    auto near=[](Member &m,double pos,double tolerance=.6){
        return m.room->timeline()["ready"].toBool()&&std::abs(m.room->timeline()["position"].toDouble()-pos)<tolerance;
    };
    auto timed=[&](const QString &what,auto test,int timeout=6000){
        QElapsedTimer t;t.start();
        bool ok=until(test,timeout);
        check(ok,what+QString("（%1 ms）").arg(t.elapsed()));
        return ok;
    };
    auto snapshot=[&]{for(auto &m:members)if(m->room->connected())say("    "+describe(*m));};

    say(QString("connecting to %1:%2").arg(host).arg(port));
    if(limits){
        // Negative control: exceed murmur's limits on purpose and count what arrives.
        auto &x=spawn("cs-flood");
        if(!check(settle(x),"flood client connected"))return 1;
        auto &y=spawn("cs-sink");
        if(!check(settle(y),"sink client connected"))return 1;
        x.room.reset();y.room.reset();
        int got=0;QByteArray last;
        QObject::connect(&y.link->bus,&MumbleBus::received,[&](int,QByteArray d){++got;last=d;});
        until([&]{return x.link->bus.peers().contains(y.link->session);},3000);
        for(int i=0;i<30;++i)x.link->raw(y.link->session,"burst "+QByteArray::number(i));
        until([]{return false;},1500);
        check(got==15,QString("burst of 30 back-to-back: %1 delivered (pluginmessageburst=15)").arg(got));
        until([]{return false;},5000);
        got=0;
        x.link->raw(y.link->session,QByteArray(1000,'a'));
        until([]{return false;},800);
        check(got==1,"1000-byte payload delivered");
        got=0;
        x.link->raw(y.link->session,QByteArray(1001,'a'));
        x.link->raw(y.link->session,"after-oversize");
        until([]{return false;},800);
        check(got==1&&last=="after-oversize","1001-byte payload dropped by server, next one delivered");
        got=0;
        x.link->raw(y.link->session,"long-id",QByteArray(101,'i'));
        x.link->raw(y.link->session,"ok-id",QByteArray(100,'i'));
        until([]{return false;},800);
        check(got==0,"dataID of 101 bytes dropped (100 bytes passes the server but is not ours)");
        say(failures?"LIMIT CHECKS FAILED":"LIMIT CHECKS PASSED");
        return failures?1:0;
    }
    auto &a=spawn("cs-alpha");
    if(!check(settle(a),"alpha connected to murmur"))return 1;
    auto &b=spawn("cs-beta");
    if(!check(settle(b),"beta connected to murmur"))return 1;

    say("== 1. alpha and beta join over Mumble plugin data");
    a.room->mumble("alpha");
    timed("alpha becomes authority and leader",[&]{return a.room->leading();});
    b.room->mumble("beta");
    timed("beta welcomed, room has 2 members",[&]{return b.room->online()&&a.room->info()["members"].toList().size()==2;});
    a.room->useSimulator({true,false,30,3600});b.room->useSimulator({true,false,0,3600});
    a.room->opened(a.room->beginOpen(),film(),1,false);
    b.room->opened(b.room->beginOpen(),film(),1,false);
    timed("beta follows leader position 30 s",[&]{return near(b,30);});
    snapshot();

    say("== 2. leader seek / play / pause");
    a.room->seek(120);
    timed("seek 120 reaches beta",[&]{return near(b,120);});
    a.room->toggle();
    timed("play reaches beta",[&]{return b.room->timeline()["playing"].toBool();});
    until([]{return false;},2500);
    a.room->toggle();
    timed("pause reaches beta at the same position",[&]{
        return !b.room->timeline()["playing"].toBool()&&std::abs(a.room->timeline()["position"].toDouble()-b.room->timeline()["position"].toDouble())<.3;});
    snapshot();
    a.room->toggle();
    until([]{return false;},1500);

    say("== 3. gamma joins later and requests a snapshot");
    auto &c=spawn("cs-gamma");
    if(!check(settle(c),"gamma connected to murmur"))return 1;
    c.room->useSimulator({true,false,0,3600});
    c.room->mumble("gamma");
    timed("gamma welcomed with 3 members",[&]{return c.room->online()&&a.room->info()["members"].toList().size()==3;});
    c.room->opened(c.room->beginOpen(),film(),1,false);
    timed("gamma lands on the playing leader position (snapshot, < 1 s)",[&]{
        return c.room->timeline()["playing"].toBool()&&near(c,a.room->timeline()["position"].toDouble(),.6);},1000);
    snapshot();
    c.room->chooseSeat("D6");
    timed("gamma seat stored by authority",[&]{
        for(auto v:a.room->info()["members"].toList())if(v.toMap()["seat"]=="D6")return true;return false;});
    b.room->sendChat("经 Mumble 插件数据发送的聊天");
    timed("chat delivered to alpha and gamma",[&]{return !a.room->messages().isEmpty()&&!c.room->messages().isEmpty();});

    say("== 4. alpha (leader + authority) drops off Mumble");
    a.link->crash();
    timed("beta (smallest remaining session) takes over",[&]{
        return b.room->leading()&&c.room->info()["leader"].toString()==b.room->myId();},8000);
    check(c.room->authoritySession()==b.link->session,"gamma routes control to beta");
    bool seat=false;
    for(auto v:b.room->info()["members"].toList())if(v.toMap()["seat"]=="D6")seat=true;
    check(seat,"gamma seat survived failover");
    b.room->useSimulator({true,false,500,3600});c.room->useSimulator({true,false,0,3600});
    b.room->opened(b.room->beginOpen(),film(),1,false);c.room->opened(c.room->beginOpen(),film(),1,false);
    timed("gamma follows new leader at 500 s",[&]{return near(c,500);});
    b.room->seek(777);
    timed("seek 777 from new leader reaches gamma",[&]{return near(c,777);});
    b.room->toggle();
    timed("play from new leader reaches gamma",[&]{return c.room->timeline()["playing"].toBool();});
    until([]{return false;},3000);
    snapshot();

    say("== 5. beta hands control to gamma (authority moves with the leader)");
    c.room->requestLead(true);
    timed("beta sees gamma's request",[&]{
        for(auto v:b.room->info()["members"].toList())if(v.toMap()["uid"]==c.room->myId())return v.toMap()["requesting"].toBool();return false;});
    b.room->give(c.room->myId());
    timed("gamma is leader and authority, beta routes to gamma",[&]{
        return c.room->leading()&&c.room->authoritySession()==c.link->session&&b.room->authoritySession()==c.link->session;});
    b.room->chooseSeat("A1");
    timed("beta seat change handled by new authority",[&]{
        for(auto v:c.room->info()["members"].toList())if(v.toMap()["uid"]==b.room->myId())return v.toMap()["seat"]=="A1";return false;});
    c.room->useSimulator({true,true,900,3600});b.room->useSimulator({true,false,0,3600});
    c.room->opened(c.room->beginOpen(),film(),1,false);b.room->opened(b.room->beginOpen(),film(),1,false);
    timed("beta follows gamma playing from 900 s",[&]{return b.room->timeline()["playing"].toBool()&&near(b,c.room->timeline()["position"].toDouble());});
    snapshot();

    say("== 6. sustained load: 40 seeks in 10 s from the leader (queue coalescing)");
    for(int i=0;i<40;++i){c.room->seek(1000+i);until([]{return false;},250);}
    timed("beta ends at the last seek",[&]{return near(b,c.room->timeline()["position"].toDouble(),.6);},6000);
    snapshot();

    say("== stats");
    for(auto &m:members)
        say(QString("%1 sent %2 plugin messages (%3 bytes), received %4, max %5 msg in any 1 s window")
            .arg(m->name).arg(m->link->sent).arg(m->link->bytesOut).arg(m->link->received).arg(m->link->maxPerSecond));
    // Replay each client's send times through murmur's default bucket (4/s, burst 15).
    int wouldDrop=0;
    for(auto &m:members){
        PluginLimiter server(4,15);
        for(auto t:m->link->sendTimes)if(!server.take(t))++wouldDrop;
    }
    check(wouldDrop==0,"send pattern fits murmur pluginmessagelimit=4 / pluginmessageburst=15");
    for(auto &m:members)m->room->leave();
    until([]{return false;},500);
    say(failures?QString("%1 check(s) FAILED").arg(failures):QString("ALL CHECKS PASSED"));
    return failures?1:0;
}
