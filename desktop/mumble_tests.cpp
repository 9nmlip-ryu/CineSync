// Tests for room sync over Mumble PluginDataTransmission. A small in-process hub
// stands in for murmur: it forwards plugin data like Server::msgPluginDataTransmission,
// enforcing the 1000 byte limit and the default 4/s, burst 15 leaky bucket.
#include "room.h"
#include <QTemporaryDir>
#include "mumble_wire.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QThread>
#include <QTimer>
#include <cmath>
#include <iostream>
#include <memory>

#define CHECK(expr) do { if (!(expr)) {std::cerr<<__LINE__<<" failed: "<<#expr<<"\n";return 1;} } while (false)
template<class P> static bool until(P test,int timeout=4000){
    QElapsedTimer t;t.start();
    do{
        QCoreApplication::processEvents(QEventLoop::AllEvents,20);
        if(test())return true;
        QThread::msleep(5);
    }while(t.elapsed()<timeout);
    return false;
}
static QVariantMap film(){
    return {{"title","春日"},{"ep","S01E01"},{"year","2026"},{"duration",600},{"bytes",520000},{"sample",QString(64,'a')},{"path","C:/a.mkv"}};
}

struct Hub : QObject {
    struct Client {std::unique_ptr<MumbleBus> bus;int channel=0;QString name;PluginLimiter bucket{4,15};};
    std::map<int,Client> clients;
    bool leak=false;
    int next=1,dropped=0,oversize=0,forwarded=0,latency=20;
    int skipPart=-1,skipped=0,parts=0;
    QElapsedTimer clock;
    Hub(){clock.start();}
    MumbleBus *join(const QString &name,int channel=0){
        const int session=next++;
        auto &c=clients[session];
        c.bus=std::make_unique<MumbleBus>();c.channel=channel;c.name=name;
        QObject::connect(c.bus.get(),&MumbleBus::outgoing,[this,session](QList<int> to,QByteArray data){route(session,to,data);});
        sync();
        return c.bus.get();
    }
    void route(int from,const QList<int> &to,const QByteArray &data){
        if(!clients.count(from))return;
        if(!clients[from].bucket.take(clock.elapsed())){++dropped;return;}
        if(data.size()>mumble::pluginDataMax){++oversize;return;}
        const auto payload=QJsonDocument::fromJson(data).object();
        if(payload["t"]=="align_part"){
            ++parts;
            if(payload["i"].toInt()==skipPart&&!skipped){++skipped;return;}
        }
        // Round-trip through the real wire encoding, as murmur would see it.
        auto raw=mumble::pluginData(QList<quint32>(to.begin(),to.end()),MumbleBus::dataId(),data);
        mumble::PluginMessage parsed;
        if(!mumble::parsePluginData(raw,parsed))return;
        if(data.contains("hi over mumble")&&parsed.receivers.contains(4))leak=true;
        for(auto target:parsed.receivers){
            const int t=int(target);
            ++forwarded;
            auto relay=mumble::num(1,from)+mumble::bytes(3,parsed.data)+mumble::bytes(4,parsed.id);
            QTimer::singleShot(latency,this,[this,t,from,relay]{
                if(!clients.count(t))return;
                mumble::Packet p;
                if(!p.parse(relay)||p.t.value(4)!=MumbleBus::dataId())return;
                clients[t].bus->deliver(int(p.n.value(1)),p.t.value(3));
            });
        }
    }
    void leave(MumbleBus *bus){
        for(auto it=clients.begin();it!=clients.end();++it)if(it->second.bus.get()==bus){
            it->second.bus->update(-1,-1,{},{});
            auto keep=std::move(it->second.bus);clients.erase(it);sync();
            keep.release()->deleteLater();
            return;
        }
    }
    void sync(){
        for(auto &[session,c]:clients){
            QMap<int,QString> peers;
            for(auto &[other,o]:clients)if(other!=session&&o.channel==c.channel)peers[other]=o.name;
            c.bus->update(session,c.channel,c.name,peers,"test / lobby");
        }
    }
};

static int codec(){
    auto raw=mumble::pluginData({7,300,9},MumbleBus::dataId(),QByteArray("{\"t\":\"hb\"}"));
    mumble::PluginMessage m;
    CHECK(mumble::parsePluginData(raw,m));
    CHECK((m.receivers==QList<quint32>{7,300,9})&&m.id=="cinesync/1"&&m.data=="{\"t\":\"hb\"}"&&m.sender==-1);
    // Unpacked repeated receivers (also valid protobuf) are accepted as well.
    auto loose=mumble::num(2,5)+mumble::num(2,6)+mumble::bytes(3,"x")+mumble::bytes(4,"cinesync/1");
    CHECK(mumble::parsePluginData(loose,m)&&(m.receivers==QList<quint32>{5,6}));
    // What murmur forwards: senderSession set, receivers cleared.
    auto relayed=mumble::num(1,42)+mumble::bytes(3,"abc")+mumble::bytes(4,"cinesync/1");
    CHECK(mumble::parsePluginData(relayed,m)&&m.sender==42&&m.receivers.isEmpty()&&m.data=="abc");
    CHECK(!mumble::parsePluginData(mumble::bytes(3,"abc"),m));
    auto f=mumble::frame(26,raw);
    CHECK(f.size()==raw.size()+6&&f[1]==char(26)&&quint8(f[5])==raw.size());
    CHECK(MumbleBus::dataId().size()<=mumble::pluginIdMax);

    PluginOutbox box;
    CHECK(box.push("hb",5,{2,3},{{"t","hb"},{"pos",1}},0));
    CHECK(box.push("hb",5,{2,3},{{"t","hb"},{"pos",2}},10));
    CHECK(box.push("welcome:3",0,{3},{{"t","welcome"},{"you","s3"}},10));
    CHECK(box.size()==2);
    CHECK(!box.push("chat#1",2,{2},{{"t","chat"},{"text",QString(400,QChar(0x4e2d))}},10));
    auto batch=box.take(20,{2,3});
    CHECK(box.isEmpty()&&batch.items==2&&(batch.to==QList<int>{2,3})&&batch.data.size()<=mumble::pluginDataMax);
    auto for2=PluginOutbox::decode(batch.data,2),for3=PluginOutbox::decode(batch.data,3);
    CHECK(for2.size()==1&&for2[0]["pos"].toInt()==2);
    CHECK(for3.size()==2&&for3[0]["t"]=="welcome"&&for3[1]["t"]=="hb");
    // Absent receivers are dropped before sending.
    box.push("hb",5,{9},{{"t","hb"}},0);
    CHECK(box.take(30,{2,3}).to.isEmpty()&&box.isEmpty());
    // Many queued items are split over several messages, each within the limit.
    for(int i=0;i<30;++i)box.push("chat#"+QString::number(i),2,{2,3},{{"t","chat"},{"text",QString(60,'x')}},0);
    int messages=0;
    while(!box.isEmpty()){auto b=box.take(40,{2,3});CHECK(b.data.size()<=mumble::pluginDataMax);++messages;}
    CHECK(messages>=3&&messages<=4);
    std::cout<<"plugin data codec and outbox OK\n";
    return 0;
}

// Feed the server's bucket with whatever the client limiter allows, with arrival
// jitter; the server must never drop a message.
static int limiter(){
    auto *rng=QRandomGenerator::global();
    for(int round=0;round<20;++round){
        PluginLimiter client(3,9),server(4,15);
        qint64 last=0;int sent=0;
        for(qint64 now=0;now<120000;now+=180){
            if(!client.ready(now))continue;
            CHECK(client.take(now));++sent;
            qint64 arrival=qMax(last,now+rng->bounded(0,250));
            last=arrival;
            if(!server.take(arrival)){std::cerr<<"server would drop at "<<now<<"\n";return 1;}
        }
        CHECK(sent>300&&sent<=3*120+9);
    }
    PluginLimiter server(4,15);
    int ok=0;
    for(int i=0;i<20;++i)ok+=server.take(0);
    CHECK(ok==15);
    std::cout<<"limiter stays below murmur pluginmessagelimit/burst OK\n";
    return 0;
}

static double position(Room &r){return r.timeline()["position"].toDouble();}
static bool near(Room &r,double pos,double tolerance=.5){
    return r.timeline()["ready"].toBool()&&std::abs(position(r)-pos)<tolerance;
}

static int election(){
    Hub hub;
    // Two clients entering at the same moment agree on one authority.
    auto *busA=hub.join("Alpha"),*busB=hub.join("Beta");
    Room a,b;
    QTemporaryDir histories;
    CHECK(histories.isValid());
    busA->historyScope=QString(64,'a');
    a.setChatRoot(histories.path());
    a.useMumble(busA);b.useMumble(busB);
    busA->unconfirmedMove=true;a.mumble("ignored");CHECK(!a.online()&&!a.info()["connecting"].toBool());
    busA->unconfirmedMove=false;
    a.mumble("ignored");b.mumble("ignored");
    CHECK(until([&]{return a.online()&&b.online();},6000));
    CHECK(a.leading()&&!b.leading()&&a.authoritySession()==1&&b.authoritySession()==1);
    CHECK(a.info()["members"].toList().size()==2);
    bool named=false;
    for(auto m:b.info()["members"].toList())if(m.toMap()["uid"]=="s1"&&m.toMap()["name"]=="Alpha")named=true;
    CHECK(named);

    a.useSimulator({true,false,40,600});b.useSimulator({true,false,0,600});
    auto movie=film();movie["matchIds"]=QStringList{"tmdb:5678"};
    auto translated=movie;translated["title"]="Spring";translated["sample"]=QString(64,'e');translated["ident"]=9;
    b.catalogue({translated},false);
    a.opened(a.beginOpen(),movie,1,true);
    CHECK(until([&]{return b.candidates().size()==1;}));
    CHECK(b.candidates().first().toMap()["note"]=="编号一致");
    b.opened(b.beginOpen(),film(),1,false);
    CHECK(until([&]{return near(b,40);}));
    a.seek(150);
    CHECK(until([&]{return near(b,150);}));
    a.toggle();
    CHECK(until([&]{return b.timeline()["playing"].toBool();}));
    a.toggle();
    CHECK(until([&]{return !b.timeline()["playing"].toBool()&&std::abs(position(a)-position(b))<.5;}));

    // A newcomer asks for a snapshot (hello) and lands on the leader's state.
    auto *busC=hub.join("Gamma");
    Room c;c.useMumble(busC);c.useSimulator({true,false,0,600});
    // Before joining, the newcomer only learns from the silent beacon that a room exists.
    CHECK(until([&]{return c.info()["channelRoom"].toMap()["count"]==2;},9500));
    CHECK(c.info()["channelRoom"].toMap()["host"]=="Alpha"&&!c.online()&&a.info()["members"].toList().size()==2);
    c.mumble("ignored");
    CHECK(until([&]{return c.online()&&a.info()["members"].toList().size()==3;}));
    CHECK(c.info()["channelRoom"].toMap().isEmpty());
    c.opened(c.beginOpen(),film(),1,false);
    // Faster than the 1.5 s leader heartbeat: the newcomer got an immediate snapshot.
    CHECK(until([&]{return near(c,position(a));},1000));
    a.toggle();
    CHECK(until([&]{return c.timeline()["playing"].toBool()&&b.timeline()["playing"].toBool();}));

    // Chat text goes peer to peer; pictures are refused over plugin data.
    auto *voiceOnly=hub.join("Voice only");
    int rendered=0,popcorn=0;
    QObject::connect(&a,&Room::videoEffect,[&](QString text,QString,bool emoji){
        if((text=="hi over mumble"||text=="while paused")&&!emoji)++rendered;
        if(text=="🍿"&&emoji)++popcorn;
    });
    b.sendChat("hi over mumble");
    CHECK(until([&]{return !a.messages().isEmpty()&&!c.messages().isEmpty()&&!b.messages().isEmpty();}));
    CHECK(a.messages().last().toMap()["name"]=="Beta");
    const auto id=a.messages().last().toMap()["lineId"].toString();
    CHECK(!hub.leak&&rendered==1&&b.messages().last().toMap()["lineId"]==id&&c.messages().last().toMap()["lineId"]==id);
    CHECK(b.interact("🍿"));
    CHECK(until([&]{return popcorn==1;}));
    CHECK(a.messages().size()==1&&b.messages().size()==1);
    CHECK(c.react(id,"👍",true));
    CHECK(until([&]{return !a.messages().first().toMap()["reactions"].toMap().isEmpty();}));
    CHECK(c.react(id,"👍",false));
    CHECK(until([&]{return a.messages().first().toMap()["reactions"].toMap().isEmpty();}));
    CHECK(a.sendLine("quoted",id,"Beta · hi"));
    CHECK(until([&]{return b.messages().size()==2&&b.messages().last().toMap()["reference"]==id;}));
    CHECK(rendered==1&&popcorn==1);
    a.toggle();
    CHECK(until([&]{return !a.timeline()["playing"].toBool()&&!b.timeline()["playing"].toBool();}));
    CHECK(b.interact("🍿")&&b.interact("🍿")&&b.interact("🍿"));
    CHECK(until([&]{return popcorn==4;}));
    CHECK(a.messages().size()==2&&b.messages().size()==2&&!a.timeline()["playing"].toBool());
    CHECK(b.sendLine("while paused"));
    CHECK(until([&]{return rendered==2&&a.messages().size()==3&&c.messages().size()==3;}));
    CHECK(!a.timeline()["playing"].toBool()&&a.messages().last().toMap()["overlay"].toBool());
    a.toggle();
    CHECK(until([&]{return a.timeline()["playing"].toBool()&&b.timeline()["playing"].toBool();}));
    CHECK(rendered==2&&popcorn==4);
    CHECK(a.searchMessages("hi").size()>=1);
    CHECK(a.chatArchives().isEmpty());
    CHECK(a.searchArchive("../outside","hi").isEmpty());
    hub.leave(voiceOnly);
    b.sendPicture("abcd");
    CHECK(b.info()["status"].toString().contains("不支持"));

    // Seats and offsets are kept by the authority and survive a failover.
    c.chooseSeat("D6");
    CHECK(until([&]{for(auto m:b.info()["members"].toList())if(m.toMap()["uid"]=="s3")return m.toMap()["seat"]=="D6";return false;}));

    // The leader disappears from Mumble: the smallest remaining session (b) takes over.
    hub.leave(busA);
    CHECK(until([&]{return b.leading()&&c.info()["leader"]==b.myId();},5000));
    CHECK(b.authoritySession()==2&&c.authoritySession()==2&&c.info()["members"].toList().size()==2);
    bool seat=false;
    for(auto m:b.info()["members"].toList())if(m.toMap()["uid"]=="s3")seat=m.toMap()["seat"]=="D6";
    CHECK(seat);
    CHECK(b.timeline()["ready"].toBool()&&c.timeline()["ready"].toBool());
    if(b.timeline()["playing"].toBool())b.toggle();
    CHECK(until([&]{return !c.timeline()["playing"].toBool();}));
    b.seek(321);
    CHECK(until([&]{return near(c,321);}));

    // Handing over control moves the authority to the new leader.
    c.requestLead(true);
    CHECK(until([&]{for(auto m:b.info()["members"].toList())if(m.toMap()["uid"]=="s3")return m.toMap()["requesting"].toBool();return false;}));
    b.give(c.myId());
    CHECK(until([&]{return c.leading()&&b.authoritySession()==3&&c.authoritySession()==3;},5000));
    CHECK(b.timeline()["ready"].toBool()&&c.timeline()["ready"].toBool());
    c.seek(123);
    CHECK(until([&]{return near(b,123);}));
    b.chooseSeat("A1");
    CHECK(until([&]{for(auto m:c.info()["members"].toList())if(m.toMap()["uid"]=="s2")return m.toMap()["seat"]=="A1";return false;}));

    // A member leaving its room (Mumble still connected) says goodbye.
    for(int i=0;i<12;++i){b.sendChat(QString(400,'x'));QCoreApplication::processEvents();}
    b.leave();
    CHECK(until([&]{return c.info()["members"].toList().size()==1;},3000));
    CHECK(c.info()["rtt"].toInt()>=0);
    std::cout<<"plugin messages forwarded "<<hub.forwarded<<", dropped "<<hub.dropped<<", oversize "<<hub.oversize<<"\n";
    CHECK(hub.dropped==0&&hub.oversize==0);
    std::cout<<"mumble election, snapshot, failover and handover OK\n";
    return 0;
}

static int simultaneousEight(){
    Hub hub;
    std::vector<std::unique_ptr<Room>> peers;
    for(int i=1;i<=8;++i){
        const auto name=QString("Viewer %1").arg(i);
        auto r=std::make_unique<Room>();
        r->useMumble(hub.join(name));r->mumble(name);
        peers.push_back(std::move(r));
    }
    CHECK(until([&]{
        for(auto &r:peers)
            if(!r->online()||r->authoritySession()!=1||r->info()["members"].toList().size()!=8)return false;
        return true;
    },6500));
    for(auto &r:peers){
        r->useSimulator({true,false,r->leading()?40.:0.,600});
        r->opened(r->beginOpen(),film(),1,false);
    }
    auto allAt=[&](double seconds){for(auto &r:peers)if(!near(*r,seconds))return false;return true;};
    CHECK(until([&]{return allAt(40);}));
    for(int pos=50;pos<=120;++pos)peers.front()->seek(pos);
    CHECK(until([&]{return allAt(120);}));
    // No common server sequence on the plugin bus. Check a tie without
    // allowing an authoritative heartbeat to conceal the losing operation.
    for(auto &r:peers)r->correct=false;
    peers.front()->setLocked(false);
    CHECK(until([&]{for(auto &r:peers)if(r->info()["locked"].toBool())return false;return true;}));
    peers[1]->seek(190);peers[2]->seek(245);
    CHECK(until([&]{return allAt(245)||allAt(190);}));
    peers[3]->seek(310);
    CHECK(until([&]{return allAt(310);}));
    CHECK(hub.dropped==0&&hub.oversize==0);
    std::cout<<"eight simultaneous joins and coalesced seeks OK\n";
    return 0;
}
QJsonObject audioSignature(QString,int,double);
QJsonObject matchSignature(QString,int,double,QJsonObject);
#include "probe_fixture.h"
static int probeWithLoss(){
    Hub hub;hub.skipPart=2;
    auto *ba=hub.join("A"),*bb=hub.join("B");
    Room a,b;
    a.useMumble(ba);b.useMumble(bb);
    a.mumble("A");b.mumble("B");
    CHECK(until([&]{return a.leading()&&b.online()&&a.info()["members"].toList().size()==2;},5000));
    CHECK(exerciseProbe(a,b,true)==0);
    CHECK(hub.skipped==1&&hub.oversize==0);
    return 0;
}
static int alignWithLoss(){
    Hub hub;hub.skipPart=2;
    auto *ba=hub.join("A"),*bb=hub.join("B");
    Room a,b;
    a.useMumble(ba);b.useMumble(bb);
    a.mumble("A");b.mumble("B");
    CHECK(until([&]{return a.leading()&&b.online();},5000));
    QByteArray pcm;
    quint32 x=90;
    for(int i=0;i<8000*6;++i){
        x=x*1664525+1013904223;
        pcm.append(char(x>>16));pcm.append(char(x>>24));
    }
    for(auto *r:{&a,&b}){
        r->useSimulator({true,false,40,600});
        r->configureAudio(true,false);
        r->opened(r->beginOpen(),film(),1,false);
        r->setProperty("pcm",pcm);
        r->setProperty("pcmStart",r==&a?34.:35.);
    }
    auto fresh=[&]{for(auto *r:{&a,&b})r->setProperty("pcmTime",QDateTime::currentMSecsSinceEpoch());};
    QTimer refresh;QObject::connect(&refresh,&QTimer::timeout,fresh);refresh.start(500);
    CHECK(until([&]{return near(a,40)&&near(b,40);}));
    fresh();a.align();
    CHECK(until([&]{return qAbs(b.info()["offset"].toDouble()-1.)<.03;},15000));
    CHECK(hub.parts>=9&&hub.skipped==1&&hub.oversize==0&&hub.dropped==0);
    std::cout<<"Mumble alignment after missing feature chunk: +1s OK\n";
    return 0;
}
static int quiet(){
    // The authority goes silent without leaving the channel: followers time out and re-elect.
    Hub hub;
    auto *busA=hub.join("A"),*busB=hub.join("B"),*busC=hub.join("C");
    Room a,b,c;
    a.useMumble(busA);b.useMumble(busB);c.useMumble(busC);
    a.mumble("a");
    CHECK(until([&]{return a.leading();},4000));
    b.mumble("b");c.mumble("c");
    CHECK(until([&]{return b.online()&&c.online()&&a.info()["members"].toList().size()==3;},5000));
    a.useSimulator({true,true,50,600});
    a.opened(a.beginOpen(),film(),1,false);
    QObject::disconnect(busA,nullptr,nullptr,nullptr);   // a stops talking, still listed in the channel
    CHECK(until([&]{return b.leading()&&c.info()["leader"]==b.myId();},20000));
    CHECK(a.leading()&&a.authoritySession()==1);         // a still believes it runs the room
    std::cout<<"silent authority replaced after timeout OK\n";
    // a comes back: its heartbeats reach b, which shows it the newer room; a steps down and rejoins.
    QObject::connect(busA,&MumbleBus::outgoing,[&hub](QList<int> to,QByteArray data){hub.route(1,to,data);});
    a.useMumble(busA);
    CHECK(until([&]{return a.online()&&!a.leading()&&a.authoritySession()==2&&b.info()["members"].toList().size()==3;},8000));
    CHECK(c.info()["members"].toList().size()==3&&c.authoritySession()==2);
    std::cout<<"stale authority steps down and rejoins OK\n";
    return 0;
}

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    if(app.arguments().contains("--alignment"))return alignWithLoss();
    CHECK(codec()==0);
    for(int n=968;n<=978;++n){
        PluginOutbox box;
        QJsonObject msg{{"t","chat"},{"text",QString(n,'x')}};
        CHECK(box.push("chat",2,{2},msg,0));
        auto batch=box.take(0,{2});
        CHECK(batch.data.size()<=1000&&PluginOutbox::decode(batch.data,2)==QList<QJsonObject>{msg});
    }
    CHECK(limiter()==0);
    CHECK(election()==0);
    CHECK(simultaneousEight()==0);
    CHECK(alignWithLoss()==0);
    CHECK(probeWithLoss()==0);
    if(!app.arguments().contains("--fast"))CHECK(quiet()==0);
    std::cout<<"mumble sync tests OK\n";
    return 0;
}
