// Voice network thread: UDP voice reaches the audio side and leaves the encoder
// while the UI thread is blocked. Loopback socket, synthetic keys and frames only.
#include "voice_link.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QTest>
#include <QThread>
#include <QUdpSocket>

#define ENSURE(x) do{if(!(x)){qCritical()<<"Failed:"<<#x<<"line"<<__LINE__;return 1;}}while(0)

namespace {
QByteArray incoming(int context,quint64 from,quint64 seq,const QByteArray &payload){
    return QByteArray(1,char(128|context))+mumble::voiceInt(from)+mumble::voiceInt(seq)+mumble::voiceInt(payload.size())+payload;
}
struct Heard {quint32 from;quint64 seq;QByteArray payload;quint64 serial;qint64 at;};
// TOC byte 0: one 10 ms SILK frame, so each payload advances the sequence by one.
QByteArray opus(const QByteArray &text){return QByteArray(1,char(0))+text;}
QByteArray outgoing(quint64 seq,const QByteArray &payload,bool end=false){
    return QByteArray(1,char(128))+mumble::voiceInt(seq)+mumble::voiceInt(payload.size()|(end?8192:0))+payload;
}
}

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    QElapsedTimer clock;clock.start();
    // Stand-in Mumble server: answers UDP pings, records voice it receives.
    QUdpSocket server;ENSURE(server.bind(QHostAddress::LocalHost,0));
    MumbleCipher crypt;crypt.key=QByteArray(16,5);crypt.tx=QByteArray(16,1);crypt.rx=QByteArray(16,2);
    QHostAddress client;quint16 clientPort=0;
    QList<QByteArray> uplink;
    QObject::connect(&server,&QUdpSocket::readyRead,[&]{
        while(server.hasPendingDatagrams()){
            QByteArray b(8192,0);QHostAddress host;quint16 port=0;
            const auto n=server.readDatagram(b.data(),b.size(),&host,&port);
            const auto plain=crypt.open(b.left(n));
            if(plain.isEmpty())continue;
            client=host;clientPort=port;
            if(uchar(plain[0])==32)server.writeDatagram(crypt.seal(plain),host,port);
            else uplink<<plain;
        }
    });
    QThread net,audio;
    VoiceLink link;link.moveToThread(&net);net.start();link.begin();
    // The audio side lives on its own thread, as VoiceAudio does.
    QObject sink;sink.moveToThread(&audio);audio.start();
    // Also stops both threads when a check fails.
    struct Stop {QThread &thread;~Stop(){thread.quit();thread.wait();}} stopNet{net},stopAudio{audio};
    QMutex guard;QList<Heard> heard;
    QObject::connect(&link,&VoiceLink::packet,&sink,[&](quint32 from,quint64 seq,const QByteArray &payload,bool,quint64 serial){
        QMutexLocker hold(&guard);heard<<Heard{from,seq,payload,serial,clock.elapsed()};
    });
    QList<QByteArray> tunnelled;int whispers=0;quint64 lastTicket=0;
    QObject::connect(&link,&VoiceLink::tunnel,&app,[&](const QByteArray &frame,quint64 stamp){lastTicket=stamp;tunnelled<<frame;});
    QObject::connect(&link,&VoiceLink::whispered,&app,[&](int id){if(id==2)++whispers;});
    QList<int> silent;
    QObject::connect(&link,&VoiceLink::silentFrame,&app,[&](int id,quint64 serial){
        silent.append(serial==11?id:-1);
    });
    auto count=[&]{QMutexLocker hold(&guard);return heard.size();};

    // Before UDP is up, frames come back for the TLS tunnel, numbered from 0.
    link.setGate(7);
    link.post(opus("early"),false,0);
    ENSURE(QTest::qWaitFor([&]{return tunnelled.size()==1;},1000));
    ENSURE(tunnelled[0]==outgoing(0,opus("early"))&&lastTicket==7);
    link.setGate(VoiceLink::closed);
    QMetaObject::invokeMethod(&link,[&]{link.encoded(opus("late"),7);},Qt::BlockingQueuedConnection);
    QCoreApplication::processEvents();
    ENSURE(tunnelled.size()==1);

    link.setup(QHostAddress::LocalHost,server.localPort(),crypt.key,crypt.rx,crypt.tx);
    ENSURE(QTest::qWaitFor([&]{return link.stats().active&&clientPort;},3000));
    auto route=std::make_shared<VoiceRoute>();
    route->me={true,1,0,0};
    route->users.insert(1,{0,1,true});
    route->users.insert(2,{0,7,true});
    route->users.insert(3,{4,9,true});
    route->users.insert(5,{0,11,false});
    route->quiet.insert(4);
    link.setRoute(route);

    // Voice arrives while the UI thread is busy.
    auto deliver=[&](const QByteArray &frame){server.writeDatagram(crypt.seal(frame),client,clientPort);};
    for(int i=0;i<5;++i)deliver(incoming(0,2,quint64(i),"voice"+QByteArray::number(i)));
    const auto blockedAt=clock.elapsed();
    QThread::msleep(400);
    ENSURE(count()==5);
    {
        QMutexLocker hold(&guard);
        for(int i=0;i<5;++i)ENSURE(heard[i].from==2&&heard[i].seq==quint64(i)&&heard[i].serial==7&&heard[i].payload=="voice"+QByteArray::number(i)&&heard[i].at<blockedAt+400);
    }
    // Muted users, channels we stopped listening to and our own echo stay silent;
    // a whisper from a quiet channel still gets through.
    deliver(incoming(0,5,0,"muted"));
    deliver(incoming(0,3,0,"quiet"));
    deliver(incoming(0,1,0,"self"));
    deliver(incoming(1,3,1,"whisper"));
    deliver(incoming(1,2,9,"direct"));
    ENSURE(QTest::qWaitFor([&]{return count()==7&&whispers==1;},1500));
    ENSURE(silent==QList<int>{5});
    QTest::qWait(150);
    {
        QMutexLocker hold(&guard);
        ENSURE(heard.size()==7&&heard[5].from==3&&heard[5].payload=="whisper"&&heard[6].from==2);
    }
    auto loopback=std::make_shared<VoiceRoute>(*route);loopback->me.target=31;link.setRoute(loopback);
    deliver(incoming(0,1,1,"loop"));
    ENSURE(QTest::qWaitFor([&]{return count()==8;},1500));

    // Encoder output goes out over UDP while the UI thread is busy. Frames from
    // a closed microphone session are dropped.
    link.setTarget(0);link.setGate(4);
    for(int i=0;i<3;++i)QMetaObject::invokeMethod(&link,[&link,i]{link.encoded(opus("frame"+QByteArray::number(i)),4);});
    QMetaObject::invokeMethod(&link,[&link]{link.encoded(opus("stale"),3);});
    // Long enough for the 250 ms statistics tick.
    QThread::msleep(600);
    ENSURE(link.stats().sentUdp==3);
    ENSURE(QTest::qWaitFor([&]{return uplink.size()==3;},1500));
    for(int i=0;i<3;++i)ENSURE(uplink[i]==outgoing(quint64(i+1),opus("frame"+QByteArray::number(i))));
    link.setGate(VoiceLink::closed);
    link.post({},true,0);
    ENSURE(QTest::qWaitFor([&]{return uplink.size()==4;},1500));
    ENSURE(uplink[3]==outgoing(4,{},true));

    // Turning voice off and on in one session keeps the nonces moving forward.
    link.reset(true);
    ENSURE(QTest::qWaitFor([&]{return !link.stats().active;},1500));
    link.resume(QHostAddress::LocalHost,server.localPort());
    ENSURE(QTest::qWaitFor([&]{return link.stats().active;},3000));
    link.post(opus("again"),false,0);
    ENSURE(QTest::qWaitFor([&]{return uplink.size()==5;},1500));
    ENSURE(uplink[4]==outgoing(5,opus("again")));

    QMetaObject::invokeMethod(&link,[&link,&app]{link.finish();link.moveToThread(app.thread());},Qt::BlockingQueuedConnection);
    qInfo()<<"Voice link thread: UDP in and out with a blocked UI thread, routing and nonce continuity passed";
    return 0;
}
