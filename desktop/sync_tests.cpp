#include "room.h"
#include "sync_health.h"
#include "pot_keyframes.h"
#include <future>
#include "routes.h"
#include <QCoreApplication>
#include <QThread>
#include <QJsonDocument>
#include <QJsonArray>
#include <QUrl>
#include <cmath>
#include <QTemporaryDir>
#include <QDataStream>
#include <QFile>
#include <QDateTime>
QJsonObject audioSignature(QString,int,double);
QJsonObject matchSignature(QString,int,double,QJsonObject);
#include <iostream>

#define CHECK(expr) do { if (!(expr)) {std::cerr<<__LINE__<<" failed: "<<#expr<<"\n";return 1;} } while (false)
template<class P> bool until(P test,int timeout=3500);
#include "probe_fixture.h"
static int testAlignment(){
    QTemporaryDir dir;
    QStringList files;
    for(int delay:{0,8000}){
        auto path=dir.filePath(QString::number(delay)+".wav");
        QFile f(path);CHECK(f.open(QIODevice::WriteOnly));QDataStream out(&f);out.setByteOrder(QDataStream::LittleEndian);
        const int size=8000*10*2;
        f.write("RIFF");out<<quint32(size+36);f.write("WAVEfmt ");out<<quint32(16)<<quint16(1)<<quint16(1)<<quint32(8000)<<quint32(16000)<<quint16(2)<<quint16(16);
        f.write("data");out<<quint32(size);
        quint32 x=90;
        for(int i=0;i<size/2;i++){
            if(i>=delay)x=x*1664525+1013904223;
            out<<qint16(i<delay?0:(x>>17)-16384);
        }
        files<<path;
    }
    const auto tracks=parseTracks(" Stream #0:1(jpn): Audio: aac, 48000 Hz, stereo, fltp (default)\n  title : 主音轨\n Stream #0:2(chi): Audio: ac3, 48000 Hz, 5.1\n Stream #0:3: Subtitle: ass\n title : 字幕");
    CHECK(tracks.size()==2&&tracks[0].primary&&tracks[0].description.contains("日语")&&tracks[0].description.contains("主音轨"));
    CHECK(tracks[1].description.contains("中文")&&!tracks[1].description.contains("字幕"));
    CHECK(probeTracks(files.first()).size()==1);
    auto s=audioSignature(files.first(),0,4);
    auto m=matchSignature(files.last(),-1,4,s);
    CHECK(m["conf"].toDouble()>.35&&std::abs(m["value"].toDouble()-1.)<.025);
    CHECK(matchSignature(files.last(),0,4,{}).isEmpty());
    std::cout<<"audio alignment +1s OK\n";return 0;
}
static QVariantMap film(int,int,const QString &);
static int cloudTest(QString origin){
    CHECK(origin.startsWith("http://127.0.0.1:"));
    Room a,b;
    a.cloud("Alpha",origin);
    if(!until([&]{return a.leading();},7000)){std::cerr<<a.info()["status"].toString().toStdString();return 1;}
    Room intermediate;
    intermediate.cloud("Beta",origin,a.invitation());
    CHECK(until([&]{return intermediate.online();},6500));
    CHECK(b.adopt(intermediate)&&b.info()["cloud"].toBool());
    CHECK(until([&]{return b.online()&&a.info()["members"].toList().size()==2;}));
    b.sendChat("web");CHECK(until([&]{return !a.messages().isEmpty();}));
    a.useSimulator({true,false,45,400});b.useSimulator({true,false,0,400});
    a.opened(a.beginOpen(),film(1,1,"test"),1,false);b.opened(b.beginOpen(),film(1,1,"test"),1,false);
    CHECK(until([&]{return b.timeline()["position"].toDouble()==45;},6500));
    a.seek(98);
    CHECK(until([&]{return b.timeline()["position"].toDouble()==98;}));
    a.useWeb(true);
    a.webPage("yt:abcdefghijk","https://www.youtube.com/watch?v=abcdefghijk");
    a.webState({true,false,24,400});
    CHECK(until([&]{return b.timeline()["position"].toDouble()==24;}));
    a.webPage("local","");
    a.webState({true,false,61,400});
    CHECK(until([&]{return b.manualWebPage()&&b.timeline()["position"].toDouble()==61;}));
    CHECK(a.historySource().isEmpty());
    b.requestLead(true);a.give(b.myId());CHECK(until([&]{return b.leading();}));
    std::cout<<"web room OK"<<std::endl;return 0;
}
template<class P> bool until(P test,int timeout) {
    QElapsedTimer t;t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents,20);
        if (test()) return true;
        QThread::msleep(8);
    } while(t.elapsed()<timeout);
    return false;
}
static QVariantMap film(int index,int ep,const QString &path) {
    return {{"ident",index},{"title","春日"},{"ep",QString("S01E0%1").arg(ep)},{"year","2026"},
            {"duration",500},{"bytes",520000},{"sample",QString(64,ep==1?'a':'b')},{"path",path}};
}
// Exercise the wire validator independently from the sender's serializer.
static int protocolCases(){
    RoomHost room;QTcpSocket a,b;
    auto id=roomId(),secret=roomId();
    QUrl url(room.listen(QHostAddress::LocalHost,0,id,secret));
    auto send=[](QTcpSocket &s,QJsonObject o){s.write(QJsonDocument(o).toJson(QJsonDocument::Compact)+'\n');};
    for(auto *s:{&a,&b}){
        s->connectToHost(QHostAddress::LocalHost,url.port());CHECK(s->waitForConnected(1500));
        send(*s,{{"t","hello"},{"proto",5},{"key",url.fragment()},{"uid",s==&a?id:roomId()},{"token",s==&a?secret:roomId()}});
        CHECK(until([&]{return s->canReadLine();}));
    }
    auto first=QJsonDocument::fromJson(mediaData(roomId(),film(1,1,"sample")).toUtf8()).object();
    first["work"]=QJsonObject{{"names",QJsonArray{"unsafe/path"}},{"ids",QJsonArray{}}};
    send(a,{{"t","media"},{"data",QString::fromUtf8(QJsonDocument(first).toJson(QJsonDocument::Compact))}});
    send(b,{{"t","align_probe"},{"run","observer"}});
    send(a,{{"t","align_probe"},{"run","oversize"},{"points",QJsonArray{QString(14000,'x'),"y"}}});
    send(a,{{"t","align_probe"},{"run","ok"},{"points",QJsonArray{"x","y"}}});
    send(b,{{"t","resource"},{"data","barrier"}});
    QStringList seen;bool movie=false,barrier=false;
    CHECK(until([&]{
        for(auto *s:{&a,&b})while(s->canReadLine()){
            auto m=QJsonDocument::fromJson(s->readLine()).object();
            if(m["t"]=="align_probe")seen<<m["run"].toString();
            if(s==&a&&m["t"]=="resource")barrier=true;
            if(s==&b&&m["t"]=="media"){
                auto data=QJsonDocument::fromJson(m["data"].toString().toUtf8()).object();
                movie=data["movie"]==first["movie"]&&!data.contains("work");
            }
        }
        return movie&&barrier&&seen.contains("ok");
    }));
    CHECK(seen==QStringList{"ok"});return 0;
}
static int manualSelection(){
    Room a,b;
    a.host("A","127.0.0.1",0);CHECK(until([&]{return a.leading();}));
    b.join("B",a.invitation());CHECK(until([&]{return b.online()&&a.info()["members"].toList().size()==2;}));
    a.useSimulator({true,false,45,400});b.useSimulator({true,false,0,400});
    auto first=film(1,1,"test");first["_manualPause"]=true;first["_landing"]=45.;first["_length"]=400.;
    a.opened(a.beginOpen(),first,1,true);
    CHECK(until([&]{return !b.info()["film"].toString().isEmpty();}));
    b.opened(b.beginOpen(),film(1,1,"test"),1,false);
    CHECK(until([&]{return b.timeline()["position"].toDouble()==45;}));
    a.setLocked(true);
    CHECK(until([&]{return b.info()["locked"].toBool();}));
    auto pick=film(1,1,"test");
    pick["_manualPause"]=true;pick["_landing"]=12.;pick["_length"]=400.;
    b.useSimulator({true,false,12,400});
    b.opened(b.beginOpen(),pick,1,false);
    CHECK(b.info()["manualHold"].toBool());
    a.seek(109);
    until([]{return false;},600);
    CHECK(b.info()["manualHold"].toBool()&&qAbs(b.timeline()["position"].toDouble()-12)<0.1);
    CHECK(qAbs(a.timeline()["position"].toDouble()-109)<0.1);
    b.toggle();
    CHECK(until([&]{return !b.info()["manualHold"].toBool()&&qAbs(b.timeline()["position"].toDouble()-109)<0.1;}));
    a.setLocked(false);
    CHECK(until([&]{return !b.info()["locked"].toBool();}));
    return 0;
}
static int lateProbe(){
    QTemporaryDir dir;Room a,b;
    auto source=probeFilm(dir,0),delay=probeFilm(dir,1);
    a.host("A","127.0.0.1",0);CHECK(until([&]{return a.leading();}));
    b.join("B",a.invitation());CHECK(until([&]{return b.online()&&a.info()["members"].toList().size()==2;}));
    a.useSimulator({true,false,40,400});b.useSimulator({true,false,40,402});
    int count=0;QObject::connect(&b,&Room::openLocal,&a,[&]{++count;});
    b.catalogue({delay},true);a.opened(a.beginOpen(),source,1,true);
    auto busy=[&]{return b.findChild<QFutureWatcherBase*>()!=nullptr;};
    CHECK(until(busy,6000));
    auto next=film(99,2,"new.mkv");next["title"]="换片";
    a.opened(a.beginOpen(),next,1,true);
    CHECK(until([&]{return !busy()&&b.info()["film"].toString().contains("换片");},7000));
    CHECK(count==0&&b.candidates().isEmpty()&&b.info()["offset"].toDouble()==0);
    return 0;
}
// A browser follower catches up on small drift by playback speed and seeks only
// for large errors, so streaming sites are not made to rebuffer.
static int browserDrift(){
    Room lead,web;
    lead.host("主控","127.0.0.1",0);
    CHECK(until([&]{return lead.leading();}));
    web.join("网页",lead.invitation());
    CHECK(until([&]{return web.online();}));
    lead.setLocked(true);
    CHECK(until([&]{return web.info()["locked"].toBool();}));
    lead.useSimulator({true,true,100,600});
    lead.opened(lead.beginOpen(),film(1,1,"E:/A/第一集.mkv"),1,true);
    CHECK(until([&]{return !web.info()["film"].toString().isEmpty();}));
    double offset=-2; // Follower video relative to the room. Only a hard command moves it.
    QList<bool> soft;
    QObject::connect(&web,&Room::webCommand,[&](double,bool,bool gentle){soft<<gentle;if(!gentle)offset=0;});
    web.useWeb(true);
    QTimer report;
    QObject::connect(&report,&QTimer::timeout,[&]{web.webState({true,true,lead.timeline()["position"].toDouble()+offset,600});});
    report.start(300);
    CHECK(until([&]{return !soft.isEmpty()&&offset==0;},5000));
    soft.clear();offset=-.5;
    CHECK(until([&]{return !soft.isEmpty();},5000));
    CHECK(soft.first()&&offset==-.5);
    soft.clear();offset=-2;
    CHECK(until([&]{return !soft.isEmpty()&&offset==0;},5000));
    CHECK(!soft.first());
    std::cout<<"browser drift by speed, large errors by seek OK"<<std::endl;
    return 0;
}
static int integration(bool serving) {
    Room client;
    if (serving) {
        client.host("native","127.0.0.1",0);
        CHECK(until([&]{return client.online();}));
        std::cout<<client.invitation().toStdString()<<std::endl;
    } else {
        std::string url;
        std::getline(std::cin,url);
        if (!url.starts_with("cinesync://127.0.0.1:")) return 2;
        client.join("native",QString::fromStdString(url));
    }
    CHECK(until([&]{return client.info()["members"].toList().size()==2;},8000));
    client.useSimulator({true,false,0,500});
    client.opened(client.beginOpen(),film(1,1,"C:/test.mkv"),1,false);
    CHECK(until([&]{return client.timeline()["ready"].toBool();}));
    client.sendChat("hello-from-native");
    CHECK(until([&]{
        for (auto v:client.messages()) if (v.toMap()["text"]=="hello-from-beta") return true;
        return false;
    },7000));
    CHECK(until([&]{return std::abs(client.timeline()["position"].toDouble()-71.)<.4;},5000));
    client.seek(90);
    CHECK(until([&]{
        for (auto v:client.messages()) if (v.toMap()["text"]=="done") return true;
        return false;
    },7000));
    return 0;
}
// Recorded Win32 samples (ms from play). No wall-clock sleeps, sockets or players.
static int testPotClock(){
    using Event=PotSync::Event;
    for (auto first : {561,578}) {
        // q07/q03: the first confirmation can arrive after the old 550 ms guard.
        PotSync s;
        s.observe(0,8.008,false);
        s.start(1,8.008,true,false,0);
        for(int t:{110,260,410})CHECK(s.observe(t,8.008,false).event==Event::Hold);
        CHECK(s.observe(first,8.387,true).event==Event::Sample);
        CHECK(s.observe(first+150,8.387,true).event==Event::Cached);
        CHECK(s.observe(first+300,8.62,false).event==Event::Toggle);
    }
    // r05/r06/q10: a heartbeat meets a stale paused sample while starting.
    for(int t:{398,417,418}){
        PotSync s;
        s.observe(0,8.008,false);s.start(32,8.039,true,false,0);
        CHECK(s.observe(160,8.008,false).event==Event::Hold);
        CHECK(s.observe(310,8.008,false).event==Event::Hold);
        CHECK(s.busy(t));
        CHECK(!s.issueSeek(PotIntent::Correction,true,true,8.303,8.376,.30,t));
        CHECK(s.observe(460,8.303,true).event==Event::Sample);
        CHECK(!s.busy(461));
        CHECK(s.observe(610,8.303,true).event==Event::Cached);
    }
    PotSync s;
    s.observe(310,8.303,true);
    s.start(418,8.376,true,true,1);
    CHECK(s.observe(460,8.303,true).event==Event::Hold);
    CHECK(s.observe(761,8.303,true).event==Event::Hold);
    CHECK(s.observe(921,8.404,true).event==Event::Sample);
    CHECK(s.observe(1211,8.404,true).event==Event::Cached);
    CHECK(s.busy(1211));
    CHECK(s.observe(1420,8.903,true).event==Event::Sample);
    CHECK(!s.busy(1510));
    // A heartbeat 2.85s after the b01/b02 seek used to reposition just
    // before the external pause could be observed, losing a keyframe.
    CHECK(s.settling(3268,.4)&&!s.settling(3268,4.0)&&!s.settling(3419,.4));
    CHECK(s.observe(1560,80.5,true).event==Event::Seek);
    // A late old-timeline sample must not go back out as a seek or heartbeat.
    s.start(1600,30.14,true,true,0);
    CHECK(s.observe(1900,80.85,true).event==Event::Hold);
    CHECK(s.observe(2110,30.48,true).event==Event::Sample);
    CHECK(s.observe(2610,30.98,true).event==Event::Sample);
    CHECK(s.observe(2850,31.2,false).event==Event::Toggle);
    // Repeated identical positions can never manufacture a drag.
    for(int t=3000;t<5000;t+=150)CHECK(s.observe(t,31.2,false).event==Event::Cached);
    CHECK(s.observe(5100,89.,false).event==Event::Seek);
    CHECK(s.issueSeek(PotIntent::Position,true,true,8.303,8.376,.3,5200));
    CHECK(!s.issueSeek(PotIntent::Toggle,false,true,8.008,8.085,.3,5210));
    CHECK(s.issueSeek(PotIntent::Correction,true,true,8.,12.,.3,5220));
    for(auto source:{PotIntent::PeerToggle,PotIntent::Correction}){
        CHECK(!s.issueSeek(source,false,true,99.174,99.779,.3,5220));
        CHECK(s.issueSeek(source,false,true,99.174,100.12,.3,5220));
    }
    CHECK(s.issueSeek(PotIntent::Position,false,true,99.174,99.779,.3,5220));
    PotReading fast;
    CHECK(!fast.needsPoll(true,0.,10));
    fast.changed=100;fast.raw=10.;fast.moving=true;
    CHECK(!fast.needsPoll(true,10.,740)&&!fast.needsPoll(true,10.5,610));
    CHECK(fast.needsPoll(false,10.,150)&&fast.needsPoll(true,45.,600));
    CHECK(fast.needsPoll(true,7.,600));
    fast.moving=false;
    CHECK(!fast.needsPoll(false,10.,1400)&&fast.needsPoll(true,10.,1500));
    CHECK(fast.needsPoll(false,9.,1800));
    // b06: a pause at 171.041 was re-seeked to 171.343 after 1067 ms,
    // landing at 170.170. Only autonomous, paused long-GOP corrections wait.
    PotSync stopped;
    CHECK(stopped.keepPausedFrame(.302)&&stopped.keepPausedFrame(-.750));
    CHECK(!stopped.keepPausedFrame(.751));
    CHECK(!stopped.issueSeek(PotIntent::Correction,false,false,171.041,171.343,.30,1067));
    CHECK(stopped.issueSeek(PotIntent::Position,false,false,171.041,171.343,.30,1067));
    CHECK(stopped.issueSeek(PotIntent::Correction,false,false,170.170,171.343,.30,1067));
    CHECK(stopped.issueSeek(PotIntent::Correction,true,true,171.041,171.343,.30,1067));
    stopped.frameSeekable=true;
    CHECK(!stopped.keepPausedFrame(.302));
    CHECK(stopped.issueSeek(PotIntent::Correction,false,false,171.041,171.343,.30,1067));
    PotReading exactStop;
    exactStop.frameSeekable=true;
    CHECK(exactStop.issueSeek(PotIntent::PeerToggle,true,false,33.239,33.165,.30,5220));
    CHECK(!exactStop.issueSeek(PotIntent::PeerToggle,false,false,33.165,33.165,.30,5220));
    CHECK(!exactStop.issueSeek(PotIntent::Toggle,true,false,33.239,33.165,.30,5220));
    PotSync limits;
    limits.start(10,40.,true,true,1);
    CHECK(limits.observe(480,38.2,true).event==Event::Sample);
    CHECK(limits.observe(980,38.7,true).event==Event::Sample);
    CHECK(limits.allowCorrection(1200,1));
    limits.start(1210,41.,true,true,1);
    CHECK(limits.observe(1600,39.5,true).event==Event::Sample);
    CHECK(limits.observe(2110,40.,true).event==Event::Sample);
    CHECK(!limits.allowCorrection(2300,1));
    CHECK(limits.firstLimitNotice()&&!limits.firstLimitNotice());
    CHECK(limits.allowCorrection(2310,-1));
    CHECK(!limits.allowCorrection(31209,1)&&limits.allowCorrection(31210,1)&&limits.delayed());
    limits.start(31210,71.,true,true,1);
    limits.observe(31600,69.5,true);limits.observe(32110,70.,true);
    CHECK(!limits.allowCorrection(91209,1)&&limits.allowCorrection(91210,1));
    limits.start(91210,131.,true,true,1);
    limits.observe(91600,129.5,true);limits.observe(92110,130.,true);
    CHECK(limits.confirmedLanding(92110)&&!limits.confirmedLanding(95000));
    CHECK(!limits.allowCorrection(211209,1)&&limits.allowCorrection(211210,1));
    limits.converged();
    CHECK(limits.allowCorrection(212500,1));
    PotSync edge;
    edge.observe(0,8,true);
    edge.observe(450,8,true);
    edge.edge(480,8);edge.edge(516,8.5);
    CHECK(edge.observe(600,8.5,true).event==Event::Sample&&edge.changed==498);
    CHECK(!edge.issueSeek(PotIntent::Toggle,false,true,8.,8.06,.3,700));
    CHECK(edge.issueSeek(PotIntent::Position,false,true,8.,8.06,.3,700));
    PotSync delayed;
    delayed.observe(0,8,true);delayed.start(10,8,false,false,0);
    CHECK(delayed.observe(700,8.7,true).event==Event::Hold);
    CHECK(delayed.observe(940,8.9,true).event==Event::Timeout);
    CHECK(delayed.observe(1100,8.95,false).event==Event::Sample);
    CHECK(delayed.observe(1200,8.95,true).event==Event::Toggle);
    PotSync coarse;
    coarse.observe(0,30,true);coarse.start(10,48,true,true,1);
    CHECK(coarse.observe(410,40.4,true).event==Event::Sample);
    CHECK(coarse.settling(2200,8)&&!coarse.keepPausedFrame(8));
    std::cout<<"PotPlayer startup, cached progress, landing and correction limits OK\n";
    return 0;
}
// Drive two explicit seeks before the event loop delivers either echo.
// Even with drift correction disabled, server order must settle all peers.
static int concurrentSeeks(){
    Room a,b,c;
    a.host("A","127.0.0.1",0);
    CHECK(until([&]{return a.leading();}));
    b.join("B",a.invitation());c.join("C",a.invitation());
    CHECK(until([&]{return b.online()&&c.online()&&a.info()["members"].toList().size()==3;}));
    a.setLocked(false);
    for(Room *r:{&a,&b,&c}){
        r->correct=false;
        r->useSimulator({true,false,8,400});
        r->opened(r->beginOpen(),{},1,false);
    }
    CHECK(until([&]{
        for(Room *r:{&a,&b,&c})if(!r->timeline()["ready"].toBool()||r->info()["locked"].toBool())return false;
        return true;
    }));
    auto pos=[](Room &r){return r.timeline()["position"].toDouble();};
    for(int i=0;i<100;++i){
        QThread::msleep(24); // stay below the 60 packets/s per-peer limit
        if(i%2){b.seek(220+i);a.seek(48+i);}
        else{a.seek(48+i);b.seek(220+i);}
        CHECK(until([&]{
            return (pos(c)==48+i||pos(c)==220+i)&&pos(a)==pos(c)&&pos(b)==pos(c);
        },1000));
    }
    return 0;
}
#ifdef Q_OS_WIN
// The sender's thread has no event loop after the timeout. A delayed
// synchronous path reply must fail immediately, not wait for pool reuse.
static int testLateReply(){
    std::promise<HWND> ready;
    auto handle=ready.get_future();
    auto mock=std::async(std::launch::async,[&]{
        WNDCLASSW wc{};
        wc.lpfnWndProc=[](HWND h,UINT m,WPARAM w,LPARAM l)->LRESULT{
            if(m==WM_USER&&w==0x6020){
                Sleep(1000);
                DWORD_PTR ignored=0;
                COPYDATASTRUCT reply{0x6020,0,nullptr};
                const auto start=GetTickCount64();
                SendMessageTimeoutW(HWND(l),WM_COPYDATA,0,LPARAM(&reply),SMTO_BLOCK,850,&ignored);
                PostQuitMessage(int(GetTickCount64()-start));return 0;
            }
            return DefWindowProcW(h,m,w,l);
        };
        wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"CineSyncDelayedReplyTest";
        RegisterClassW(&wc);
        auto h=CreateWindowExW(0,wc.lpszClassName,nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,nullptr);
        ready.set_value(h);
        if(!h)return -1;
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);
        DestroyWindow(h);return int(msg.wParam);
    });
    auto h=handle.get();CHECK(h);
    auto read=exchangePlayer({quintptr(h),"test.mp4"},{},std::make_shared<std::atomic_uint64_t>(1),1);
    auto delay=mock.get();
    CHECK(!read.valid&&delay>=0&&delay<500);
    std::cout<<"Delayed COPYDATA sender waited "<<delay<<" ms\n";
    return 0;
}
#endif
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc==3&&app.arguments()[1]=="--index"){
        const auto clip=app.arguments()[2];
        auto index=PotSeek::profile(clip,QFileInfo(clip).size());
        std::cout.precision(13);
        for(auto v:index.points)std::cout<<v<<"\n";
        return index.points.isEmpty()?1:0;
    }
#ifdef Q_OS_WIN
    if(testLateReply())return 1;
#endif
    if(testPotClock()||concurrentSeeks())return 1;
    {
        Room old,guest,failed,target;
        old.host("Old","127.0.0.1",0);
        CHECK(until([&]{return old.leading();}));
        guest.join("Guest",old.invitation());CHECK(until([&]{return guest.online();}));
        failed.join("Fail",old.invitation().section('#',0,0)+"#"+roomId());
        CHECK(until([&]{return !failed.connected();}));
        CHECK(!old.adopt(failed)&&old.leading()&&guest.online());
        target.host("New","127.0.0.1",0);CHECK(until([&]{return target.online();}));
        CHECK(old.adopt(target)&&old.leading());
        guest.leave();guest.join("Guest",old.invitation());
        CHECK(until([&]{return guest.online();}));
        old.sendChat("handover");CHECK(until([&]{return !guest.messages().isEmpty();}));
    }
    auto invite=QString("cinesync://100.64.0.1?via="),key=roomId();
    CHECK(invitationAddresses(QUrl(invite+"fd7a:115c:a1e0::1#"+key)).size()==2);
    CHECK(invitationAddresses(QUrl(invite+"192.168.1.2#"+key)).isEmpty());
    QJsonObject peer{{"Active",true},{"Relay","tok"},{"TailscaleIPs",QJsonArray{"100.64.0.1"}}};
    auto label=[&]{return peerPath({{"Peer",QJsonObject{{"a",peer}}}},"100.64.0.1");};
    CHECK(label().contains("DERP"));peer["CurAddr"]="1.2.3.4:1234";CHECK(label().endsWith("直连"));
    {
        RoomHost local;
        QUrl url(local.listen(QHostAddress::LocalHost,0,roomId(),roomId()));
        bool won=false;
        startRace(&app,{"127.0.0.1","127.0.0.1"},url.port(),url.fragment(),[&](QTcpSocket *s,QString,bool){
            if(s){won=true;s->abort();s->deleteLater();}
        });
        CHECK(until([&]{return won;}));
    }
    CHECK(manualSelection()==0);
    if(app.arguments().contains("--cloud"))return cloudTest(app.arguments().last());
    if (argc>1) return integration(app.arguments().contains("--host"));
    CHECK(testAlignment()==0);
    CHECK(protocolCases()==0);
    CHECK(lateProbe()==0);
    {
        Room a,b;a.host("A","127.0.0.1",0);
        CHECK(until([&]{return a.leading();}));
        b.join("B",a.invitation());
        CHECK(until([&]{return b.online()&&a.info()["members"].toList().size()==2;}));
        CHECK(exerciseProbe(a,b,false)==0);
    }
    CHECK(browserDrift()==0);
    CHECK(Room::origin("http://example.org").isEmpty());
    Room a,b,wrong;
    a.host("甲","127.0.0.1",0);
    CHECK(until([&]{return a.leading();}));
    auto tampered=a.invitation();
    tampered.back()=tampered.back()=='0'?'1':'0';
    wrong.join("无效邀请",tampered);
    CHECK(until([&]{return !wrong.connected();}));
    CHECK(a.info()["members"].toList().size()==1);
    b.join("乙",a.invitation());
    CHECK(until([&]{return a.info()["members"].toList().size()==2 && b.online();}));
    CHECK(!b.leading());
    CHECK(a.info()["seats"].toList().size()==24);
    b.chooseSeat("D6");
    CHECK(until([&]{return a.info()["seats"].toList().last().toMap()["uid"]==b.myId();}));
    b.sendChat("本地测试");
    CHECK(until([&]{return a.messages().size()==1 && b.messages().size()==1;}));
    auto first=film(1,1,"E:/A/第一集.mkv"), second=film(2,2,"E:/A/第二集.mkv");
    auto local=film(12,1,"D:/B/我的副本.mkv"), other=film(13,2,"D:/B/第2集.mkv");
    CHECK(!movieHint(first).contains("path"));
    auto check=SyncHealth::source(first,"session",false);
    CHECK(!check.contains("path")&&!check.contains("title")&&!check.contains("sample")&&check.contains("tag"));
    CHECK(SyncHealth::compare(check,SyncHealth::source(other,"session",false),500,514).contains("集数不同"));
    CHECK(SyncHealth::compare(check,check,500,502).isEmpty());
    CHECK(SyncHealth::tolerance(.3,.05,0,0)==.3&&SyncHealth::tolerance(.3,2,2,2)<.651);
    CHECK(SyncHealth::tolerance(.3,.1,.04,0)>.3);
    auto forged=movieHint(first);
    forged["title"]="C:/bad";
    CHECK(!validMovie(forged));
    forged=movieHint(first);forged["path"]="bad";CHECK(!validMovie(forged));
    a.useSimulator({true,false,11,500});
    b.useSimulator({true,false,22,500});
    int autoId=0;
    QObject::connect(&b,&Room::openLocal,[&](int id,bool automatic){if (automatic) autoId=id;});
    auto foreign=first;
    foreign["title"]="Inception";foreign["matchIds"]=QStringList{"imdb:tt1375666"};
    foreign["matchNames"]=QStringList{"inception","盗梦空间","无间道"};
    auto alt=local;alt["title"]="盗梦空间";alt["sample"]=QString(64,'d');
    auto idOnly=alt;idOnly["ident"]=15;idOnly["title"]="开端";idOnly["matchIds"]=foreign["matchIds"];
    auto conflict=idOnly;conflict["matchIds"]=QStringList{"imdb:tt1234567"};conflict["title"]="Inception";
    auto traditional=alt;traditional["ident"]=16;traditional["title"]="無間道";
    traditional["matchNames"]=QStringList{"无间道"};traditional["year"]="2025";
    b.catalogue({alt,idOnly,traditional,conflict,other},true);
    a.opened(a.beginOpen(),foreign,1,true);
    CHECK(until([&]{return b.candidates().size()==3;}));
    CHECK(!autoId&&b.candidates().first().toMap()["ident"]==15);
    CHECK(b.candidates().last().toMap()["score"]==90);
    auto huge=foreign;huge["title"]=QString(160,QChar(0x4e00));
    QStringList words;for(int i=0;i<16;++i)words<<QString::number(i);
    huge["matchNames"]=words;
    auto data=mediaData(QString(32,'d'),huge);
    QJsonObject frame{{"t","media"},{"from",QString(40,'a')},{"data",data}};
    CHECK(QJsonDocument(frame).toJson(QJsonDocument::Compact).size()<=1000);
    CHECK(!data.contains("matchNames")&&!validWork(QJsonObject{{"ids",QJsonArray{"bad"}},{"names",QJsonArray{}}}));
    CHECK(!QJsonDocument::fromJson(mediaData(QString(32,'e'),first).toUtf8()).object().contains("work"));
    alt["title"]=first["title"];alt["ident"]=23;
    b.catalogue({local,other,alt},true);
    a.opened(a.beginOpen(),first,1,true);
    CHECK(until([&]{return autoId==12;}));
    b.opened(b.beginOpen(),local,1,false);
    auto at=[&](Room &r,double pos){return r.timeline()["ready"].toBool() && std::abs(r.timeline()["position"].toDouble()-pos)<.4;};
    CHECK(until([&]{return at(b,11);}));
    auto health=[&]{
        for(const auto &v:a.info()["members"].toList())if(v.toMap()["uid"]==b.myId())return v.toMap();
        return QVariantMap{};
    };
    CHECK(until([&]{return health().contains("skewMs")&&qAbs(health()["skewMs"].toInt())<400&&health()["sourceInfo"]=="文件指纹一致";}));
    b.opened(b.beginOpen(),other,1,false);
    CHECK(until([&]{return health()["sourceWarning"].toString().contains("集数不同");}));
    b.opened(b.beginOpen(),local,1,false);
    CHECK(until([&]{return health()["sourceInfo"]=="文件指纹一致";}));
    a.seek(133);
    CHECK(until([&]{return at(b,133);}));
    a.toggle();
    CHECK(until([&]{return b.timeline()["playing"].toBool();}));
    b.toggle();
    CHECK(until([&]{return !a.timeline()["playing"].toBool()&&!b.timeline()["playing"].toBool();}));
    a.setLocked(true);
    CHECK(until([&]{return b.info()["locked"].toBool();}));
    b.seek(170);
    CHECK(!until([&]{return at(a,170);},500));
    a.seek(150);
    CHECK(until([&]{return at(b,150);}));
    b.offset(3);
    CHECK(until([&]{return at(b,153);}));
    b.enableOffset(false);
    CHECK(!b.info()["offsetEnabled"].toBool()&&b.info()["offsetValue"].toDouble()==3);
    CHECK(until([&]{return at(b,150);}));
    b.enableOffset(true);b.nudge(.1);b.nudge(-.1);
    CHECK(until([&]{return at(b,153);}));
    auto requesting=[&]{
        for(auto v:a.info()["members"].toList())if(v.toMap()["uid"]==b.myId())return v.toMap()["requesting"].toBool();
        return false;
    };
    b.requestLead(true);CHECK(until(requesting));a.deny(b.myId());
    CHECK(until([&]{return !requesting();}));CHECK(a.leading());
    a.calibrate("start");
    CHECK(until([&]{return b.info()["calibrating"].toBool();}));
    a.calibrate("ready");b.calibrate("ready");
    CHECK(until([&]{return !a.info()["calibrating"].toBool();}));
    a.scheduleAt(QDateTime::currentMSecsSinceEpoch()/1000.+120,10);
    CHECK(until([&]{return !b.info()["schedule"].toString().isEmpty();}));
    a.scheduleAt(0,0);CHECK(until([&]{return b.info()["schedule"].toString().isEmpty();}));
    auto late=b.beginOpen();
    autoId=0;
    auto duplicate=other; duplicate["ident"]=14;
    b.catalogue({local,other,duplicate},true);
    a.opened(a.beginOpen(),second,1,true);
    CHECK(until([&]{return b.candidates().size()==2;}));
    CHECK(autoId==0 && b.info()["offset"].toDouble()==0);
    b.opened(late,local,1,false);
    CHECK(!b.info()["selected"].toBool());
    b.opened(b.beginOpen(),other,1,false);
    a.give(b.myId());
    CHECK(until([&]{return b.leading() && !a.leading();}));
    CHECK(!b.timeline()["ready"].toBool() && b.candidates().isEmpty());
    b.leave();
    CHECK(until([&]{return a.leading() && a.info()["members"].toList().size()==1;}));
    CHECK(b.messages().isEmpty());
    a.leave();
    std::cout<<"loopback, permissions, media, offset and stale selection OK\n";
}
