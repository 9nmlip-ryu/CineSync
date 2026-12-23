#include "apm.h"
#include <random>
#include "desktop.h"
#include "chatlog.h"
#include "handover.h"

#include <QJsonArray>
#include <QScrollArea>
#include <QLabel>
#include <QSlider>
#include <QTreeWidget>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QApplication>
#include <QMessageBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QPushButton>
#include <QLineEdit>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QTest>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QSignalSpy>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <QSqlDatabase>
#include <QSqlQuery>

bool validSearchUrl(QString);
QVariantList parseSearch(const QByteArray&,const QVariantMap&,QString&);
QVariantList parseFeed(const QByteArray &,bool,QString &);
#define ENSURE(expr) do{if(!(expr)){qCritical()<<"Failed"<<__LINE__<<#expr;return 1;}}while(0)
static bool write(const QString &s,const QByteArray &data){
    QFile f(s);return f.open(QFile::WriteOnly|QFile::NewOnly)&&f.write(data)==data.size();
}
struct ChatChecks {
    static int run(const QString &dir){
        ENSURE(ChatLog::clean("看 https://example.org/film 八点开始")=="看 https://example.org/film 八点开始");
        for(auto s:QStringList{"https://example.org/?private=1","mumble://private","D:/Private Data/a.mkv","\\\\server\\demo\\a.mp4"})
            ENSURE(ChatLog::clean(s+" 后文")=="[链接或路径已隐藏] 后文");
        ENSURE(ChatLog::clean(R"(看 D:\v1.5 final\secret film.mkv 后文)")=="看 [链接或路径已隐藏] 后文");
        ENSURE(ChatLog::clean(R"(D:\电影，合集\私密.mkv)")=="[链接或路径已隐藏]");
        ENSURE(ChatLog::clean(R"(D:\电影\片.mkv，今晚看)")=="[链接或路径已隐藏]，今晚看");
        ENSURE(ChatLog::clean(R"(D:\电影，合集\片.mkv，今晚看)")=="[链接或路径已隐藏]，今晚看");
        ENSURE(ChatLog::clean(R"(D:\电影\你好，李焕英.mkv)")=="[链接或路径已隐藏]");
        ENSURE(ChatLog::clean(R"(D:\电影，合集，私密\片.mkv)")=="[链接或路径已隐藏]");
        ENSURE(ChatLog::clean(R"(D:\电影\片.mkv，8/10 晚上看)")=="[链接或路径已隐藏]，8/10 晚上看");
        ENSURE(ChatLog::clean(R"(D:\电影\片.mkv，明天 AC/DC 演唱会)")=="[链接或路径已隐藏]，明天 AC/DC 演唱会");
        ENSURE(ChatLog::clean(R"(\\server\电影，合集，私密\你好，李焕英.mkv。8/10)")=="[链接或路径已隐藏]。8/10");
        ENSURE(ChatLog::clean(R"(D:/电影，合集/片名.mkv；见 https://example.org/ok)")=="[链接或路径已隐藏]；见 https://example.org/ok");
        ENSURE(ChatLog::clean(R"(“D:\片，名\我的电影.mkv”，没问题。)")=="“[链接或路径已隐藏]”，没问题。");
        ENSURE(ChatLog::clean("D:/a b.mp4 见 https://example.org/ok")=="[链接或路径已隐藏] 见 https://example.org/ok");
        ENSURE(ChatLog::clean("文件 movie.1.mkv 下一集")=="文件 movie.1.mkv 下一集");
        const auto path=ChatLog::file(dir,{"voice","channel"});
        auto append=[&](QString body){
            const auto id=ChatLog::token();
            ChatLog::store(path,{{"body",body},{"lineId",id}});return id;
        };
        auto old=append("first");
        QFile log(path);ENSURE(log.open(QIODevice::Append));log.write("{partial");log.close();
        auto last=append("next");
        ENSURE(ChatLog::read(path).size()==2&&ChatLog::read(path,"next").size()==1);
        Desktop desk(dir);
        auto &r=desk.room;
        r.members={QVariantMap{{"uid","sender"},{"name","Demo"}}};
        r.chatFile=path;
        auto ticket=desk.pendingDelete(true,old);
        r.chatFile=ChatLog::file(dir,{"other"});
        ChatLog::store(r.chatFile,{{"body","keep"},{"lineId",old}});
        ENSURE(desk.finishDelete(ticket,false)&&ChatLog::read(r.chatFile).size()==1);
        ENSURE(ChatLog::read(path).size()==1&&log.open(QIODevice::ReadOnly)&&log.readAll().contains("{partial\n"));log.close();
        r.chatFile=path;
        ENSURE(desk.finishDelete(desk.pendingDelete(true,last),true)&&ChatLog::read(path).size()==1);
        r.uid="self";r.leader="sender";r.state.position=30;r.state.duration=120;
        r.state.valid=r.state.playing=r.ready=r.chatCapable=r.clockSynced=true;
        r.target.path="X:/sample.mp4";r.local["sample"]="same-sample";
        int shown=0;
        QObject::connect(&r,&Room::videoEffect,[&](QString,QString,bool){++shown;});
        auto packet=[&](){
            auto p=r.chatPacket("test",{},true);
            p["from"]="sender";return p;
        };
        auto first=packet();r.target.path="X:/renamed.mp4";
        auto meta=first["cine"].toObject();
        meta["sent"]=QDateTime::currentMSecsSinceEpoch()-80000;
        first["cine"]=meta;
        r.chatReceived(first);r.chatReceived(first);ENSURE(shown==1);
        auto other=packet();r.local["sample"]="another";
        r.chatReceived(other);ENSURE(shown==1);
        auto stale=packet();r.deltaUtc=10;r.chatReceived(stale);ENSURE(shown==1);
        auto current=packet();r.state.playing=false;r.chatReceived(current);ENSURE(shown==2);
        auto pausedText=packet();r.chatReceived(pausedText);ENSURE(shown==3&&r.chat.last().toMap()["overlay"].toBool());
        auto chatOnly=r.chatPacket("quiet",{},false);chatOnly["from"]="sender";
        r.chatReceived(chatOnly);ENSURE(shown==3&&!r.chat.last().toMap()["overlay"].toBool());
        auto mark=[&](){
            auto p=r.chatPacket({},{{"op","emoji"},{"emoji","🍿"}},true);
            p["from"]="sender";return p;
        };
        const auto rows=r.chat.size();
        auto paused=mark();r.chatReceived(paused);r.chatReceived(paused);
        ENSURE(shown==4&&r.chat.size()==rows);
        auto wrong=mark();r.state.position+=8;r.chatReceived(wrong);r.state.position-=8;
        auto late=mark();r.deltaUtc+=10;r.chatReceived(late);r.deltaUtc-=10;
        auto mismatch=mark();r.local["sample"]="different";r.chatReceived(mismatch);r.local["sample"]="another";
        ENSURE(shown==4);
        r.state.playing=true;
        r.chatReceived(pausedText);r.chatReceived(paused);ENSURE(shown==4);
        auto legacy=packet();meta=legacy["cine"].toObject();meta.remove("content");meta.remove("roomSent");legacy["cine"]=meta;
        r.chatReceived(legacy);ENSURE(shown==5);
        r.viaMumble=true;
        ENSURE(r.messageBudget(QString(400,QChar(0x7532)),{},{},true)<0);
        ENSURE(r.messageBudget("a",{},{},true)>0);
        r.viaMumble=false;
        desk.chatPolicy("save",0);
        auto privateLine=packet();const auto count=ChatLog::read(path).size();
        r.chatReceived(privateLine);desk.chatPolicy("save",1);
        ENSURE(r.chat.last().toMap()["sessionOnly"].toBool());
        ENSURE(ChatLog::react(r.chat,path,privateLine["cine"].toObject()["id"].toString(),"🍿","self","Self",true,true));
        ENSURE(ChatLog::read(path).size()==count);
        const auto archive=ChatLog::digest({"old"});
        const auto earlier=QFileInfo(path).absoluteDir().filePath(archive+".jsonl");
        ChatLog::store(earlier,{{"body","old"},{"lineId",last}});
        ChatLog::store(earlier,{{"body","reactions"},{"lineId",last}});
        ENSURE(!desk.pendingDelete(true,last,"../old"));
        ENSURE(desk.finishDelete(desk.pendingDelete(true,last,archive),false));
        ENSURE(ChatLog::read(earlier).isEmpty()&&ChatLog::read(path).size()==count);
        auto aged=ChatLog::token();
        ChatLog::store(path,{{"body","obsolete"},{"lineId",aged},{"sentAt",QDateTime::currentMSecsSinceEpoch()-qint64(45)*86400000}});
        ENSURE(ChatLog::read(path,"obsolete").size()==1);
        QTimer::singleShot(0,[]{for(auto widget:QApplication::topLevelWidgets())if(auto dialog=qobject_cast<QMessageBox*>(widget))if(auto accept=dialog->button(QMessageBox::Yes))accept->click();});
        desk.chatPolicy("retention",30);
        ENSURE(desk.preferenceText("chat/retention")=="30");
        ENSURE(ChatLog::read(path,"obsolete").isEmpty()&&ChatLog::read(path).size()==count);
        r.members.clear();r.chatFile.clear();
        return 0;
    }
};
int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setProperty("offlineArtwork",!app.arguments().contains("--test-online-art"));
#ifdef Q_OS_WIN
    ENSURE(QSslSocket::activeBackend()=="openssl"&&QSslSocket::supportsSsl());
#endif
    if(app.arguments().contains("--probe-child")){
        if(qEnvironmentVariableIsSet("CINESYNC_TEST_REJECT"))return 12;
        upgrade::acknowledge(10);QTimer::singleShot(200,&app,&QCoreApplication::quit);return app.exec();
    }
    if(argc==1){
        ENSURE(upgrade::launch(app.applicationFilePath(),7000,true));
        qputenv("CINESYNC_TEST_REJECT","1");
        ENSURE(!upgrade::launch(app.applicationFilePath(),7000,true));
        qunsetenv("CINESYNC_TEST_REJECT");
    }
    extern bool playerTest();ENSURE(playerTest());
    extern bool scheduleTest();ENSURE(scheduleTest());
    extern bool updateTest(const QUrl &);
    if(argc==4&&app.arguments()[1]=="--test-release"){
        extern bool releaseTest(QUrl,QString);
        ENSURE(releaseTest(QUrl::fromUserInput(app.arguments()[2]),app.arguments()[3]));
        qInfo()<<"Published signature, component hashes and staged self-test OK";return 0;
    }
    if(argc==3&&app.arguments()[1]=="--test-upgrade"){
        ENSURE(updateTest(QUrl::fromLocalFile(QDir(app.arguments()[2]).absolutePath()+"/")));
        qInfo()<<"Signed local upgrade, tamper rejection and staged launch passed";return 0;
    }
    ENSURE(updateTest({}));
    QTemporaryDir base(QDir::currentPath()+"/native-tests-XXXXXX");ENSURE(base.isValid());
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
    auto dir=base.path();
    if(app.arguments().contains("--chat-regression"))return ChatChecks::run(dir);
#ifdef Q_OS_WIN
    {
        auto path=base.filePath("manual.mp4");
        ENSURE(write(path,"demo")&&write(base.filePath(".cinesync-incomplete"),"pending"));
        auto row=manualMedia(path);
        ENSURE(row["modified"].toLongLong()==QFileInfo(path).lastModified().toMSecsSinceEpoch());
        ENSURE(launchAndVerify("",row,{}).message.contains("等待文件"));
        auto changed=row;changed["modified"]=0;
        ENSURE(launchAndVerify("",changed,{}).message.contains("文件已改变"));
        changed=row;changed["sample"]="stale";
        ENSURE(launchAndVerify("",changed,{}).message.contains("指纹"));
        ENSURE(QFile::remove(base.filePath(".cinesync-incomplete")));
    }
#endif
    if(argc==3&&app.arguments()[1]=="--test-identity"){
        Desktop legacy(dir+"/native");
        auto config=app.arguments().at(2);
        ENSURE(legacy.migrateBeta(config,false).contains("0 份身份"));
        ENSURE(legacy.migrateBeta(config,true).contains("1 份身份"));
        QSettings s(dir+"/native/voice.ini",QSettings::IniFormat);s.beginGroup("identity");
        ENSURE(s.childKeys().size()==1);
        auto encrypted=s.value(s.childKeys().first()).toByteArray();
        auto old=QFileInfo(config).dir().entryList({"identity-*.bin"},QDir::Files);
        ENSURE(old.size()==1);QFile source(QFileInfo(config).dir().filePath(old.first()));
        ENSURE(source.open(QIODevice::ReadOnly)&&!encrypted.isEmpty()&&source.readAll()==encrypted);
        ENSURE(legacy.migrateBeta(config,true).contains("0 份身份"));
        qInfo()<<"Beta encrypted identity verified, duplicate skipped";return 0;
    }
    {
        MumbleCipher client,server;
        client.key=server.key=QByteArray(16,42);client.tx=server.rx=QByteArray(16,0);
        auto p1=client.seal("one"),p2=client.seal("two");
        ENSURE(server.open(p2)=="two"&&server.open(p1)=="one");
        ENSURE(server.open(p1).isEmpty()&&server.late==1);
        auto p3=client.seal("three");p3[3]^=1;ENSURE(server.open(p3).isEmpty());
        ENSURE(VoiceAudio::noiseAvailable());ENSURE(Spatializer::available());
        AudioProcessor echo;
        ENSURE(echo.open(true,false,false));
        std::mt19937 rnd(33673);
        std::array<short,1920> farEnd{};
        std::array<short,960> delayed[3]{};
        double before=0,after=0;
        for(int n=0;n<220;n++){
            auto mic=delayed[n%3];
            for(int i=0;i<960;i++){
                short x=short(int(rnd()%12000)-6000);
                farEnd[2*i]=farEnd[2*i+1]=x;
                delayed[n%3][i]=short(x/3);
                if(n>150)before+=double(mic[i])*mic[i];
            }
            ENSURE(echo.render(farEnd)&&echo.capture(mic));
            if(n>150)for(auto x:mic)after+=double(x)*x;
        }
        qInfo()<<"AEC residual energy fraction (synthetic 60 ms echo)"<<after/before;
        ENSURE(before>0&&after<before*.3);
        ENSURE(echo.open(false,true,true));
        ENSURE(echo.capture(delayed[0]));
        echo.clear();ENSURE(!echo.active());
    }
    if(app.arguments().contains("--udp")){
        QUdpSocket endpoint;
        ENSURE(endpoint.bind(QHostAddress::LocalHost,0));
        Datagram link;MumbleCipher echo;
        link.recordPing(false,50);ENSURE(link.jitterMs()==-1);
        link.recordPing(false,70);ENSURE(link.jitterMs()==20);
        link.recordPing(false,70);ENSURE(link.jitterMs()==15);
        link.reset();ENSURE(link.jitterMs()==-1);
        echo.key=QByteArray(16,3);echo.tx=QByteArray(16,1);echo.rx=QByteArray(16,2);
        bool blocked=false;
        QObject::connect(&endpoint,&QUdpSocket::readyRead,[&]{
            while(endpoint.hasPendingDatagrams()){
                QHostAddress host;quint16 port;
                QByteArray b(8192,0);
                auto n=endpoint.readDatagram(b.data(),b.size(),&host,&port);
                auto plain=echo.open(b.left(n));
                if(!blocked&&!plain.isEmpty())endpoint.writeDatagram(echo.seal(plain),host,port);
            }
        });
        link.setup(QHostAddress::LocalHost,endpoint.localPort(),echo.key,echo.rx,echo.tx);
        ENSURE(QTest::qWaitFor([&]{link.tick(true);return link.active;},2500));
        QSignalSpy packets(&link,&Datagram::voice);
        ENSURE(link.deliver(QByteArray(1,char(128))+"test")&&packets.wait(1500));
        blocked=true;ENSURE(QTest::qWaitFor([&]{link.tick(true);return !link.active;},2500));
        ENSURE(!link.deliver("fallback"));
        blocked=false;ENSURE(QTest::qWaitFor([&]{link.tick(true);return link.active;},7000));
        // A long burst of loss leaves the receive nonce behind for good. The link
        // asks for a resync; the server's reply carries only its current nonce.
        QSignalSpy resyncs(&link,&Datagram::resync);
        for(int i=0;i<300;++i)echo.seal("lost");
        ENSURE(QTest::qWaitFor([&]{link.tick(true);return resyncs.size()==1;},8000));
        const auto good=link.cipher.good;
        link.setup({},0,{},{},echo.tx);
        ENSURE(QTest::qWaitFor([&]{link.tick(true);return link.cipher.good>good;},3000)&&resyncs.size()==1);
        qInfo()<<"UDP voice, interrupted path fallback, recovery and nonce resync passed";return 0;
    }
    if(app.arguments().contains("--voice")){
        Voice probe(dir+"/test.ini",true);
        probe.enter("127.0.0.1",app.arguments().last().toInt(),"Native","incorrect");
        ENSURE(QTest::qWaitFor([&]{return !probe.info()["pending"].toString().isEmpty();},8000));
        probe.trust("obsolete");ENSURE(!probe.info()["pending"].toString().isEmpty()&&!probe.online());
        probe.trust(probe.info()["pending"].toString());
        ENSURE(QTest::qWaitFor([&]{return probe.info()["passwordNeeded"].toBool();},4000));
        ENSURE(!probe.info()["busy"].toBool()&&!probe.info()["identityRejected"].toBool());
        probe.retryPassword("bad-user");
        ENSURE(QTest::qWaitFor([&]{return probe.info()["identityRejected"].toBool();},4000));
        ENSURE(probe.info()["passwordNeeded"].toBool()&&probe.info()["notice"].toString().contains("证书"));
        // Reproduce a registered nickname after a fresh v1 identity was created.
        const int testPort=app.arguments().last().toInt();
        Voice prior(dir+"/prior.ini",true);
        prior.enter("127.0.0.1",testPort,"Native",{});
        prior.leave();
        QSettings first(dir+"/prior.ini",QSettings::IniFormat),current(dir+"/test.ini",QSettings::IniFormat);
        auto sha=[](QByteArray data){return QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex());};
        const auto endpoint=sha("127.0.0.1:"+QByteArray::number(testPort));
        const auto key="identity/"+endpoint;
        const auto original=current.value(key).toByteArray(),legacy=first.value(key).toByteArray();
        const auto pin=current.value("pin/"+endpoint).toString();
        ENSURE(!pin.isEmpty()&&!original.isEmpty()&&!legacy.isEmpty()&&original!=legacy);
        auto root=dir+"/CineSync 3";
        ENSURE(QDir().mkpath(root));
        ENSURE(write(root+"/identity-"+sha("migration").left(24)+".bin",legacy));
        QJsonObject record{{"id","migration"},{"host","127.0.0.1"},{"port",testPort},{"nick","Native"},{"pin",QString(pin).remove(':').toLower()}};
        ENSURE(write(root+"/config.json",QJsonDocument(QJsonObject{{"servers",QJsonArray{record}}}).toJson()));
        auto environment=qgetenv("APPDATA");
        qputenv("APPDATA",QDir::toNativeSeparators(dir).toLocal8Bit());
        auto respond=[&](QMessageBox::StandardButton choice){
            QTimer::singleShot(75,&app,[choice]{
                if(auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                    if(auto b=box->button(choice))b->click();else box->reject();
                }
            });
            probe.recoverIdentity();
            current.sync();
        };
        respond(QMessageBox::No);
        ENSURE(current.value(key).toByteArray()==original&&!current.contains("identityBackup/"+endpoint));
        respond(QMessageBox::Yes);
        qputenv("APPDATA",environment);
        ENSURE(current.value(key).toByteArray()==legacy&&current.value("identityBackup/"+endpoint).toByteArray()==original);
        ENSURE(current.value("pin/"+endpoint)==pin);
        probe.retryPassword("test");
        ENSURE(QTest::qWaitFor([&]{return probe.online();},5000));
        ENSURE(!probe.info()["mic"].toBool());
        ENSURE(probe.summary().contains("60 秒")&&!probe.summary().contains("127.0.0.1")&&!probe.summary().contains("Native"));
        probe.action("listen",3);
        ENSURE(QTest::qWaitFor([&]{return probe.info()["listenCount"]==1;},1500));
        ENSURE(probe.info()["channel"]==0&&!probe.info()["mic"].toBool());
        probe.action("factor",3,"50");
        ENSURE(QTest::qWaitFor([&]{
            for(const auto &room:probe.info()["channels"].toList())if(room.toMap()["id"]==3)return room.toMap()["factor"]==50;
            return false;
        },1500));
        probe.action("listen",3);
        ENSURE(QTest::qWaitFor([&]{return probe.info()["listenCount"]==0;},1500));
        probe.changeChannel(3);
        ENSURE(QTest::qWaitFor([&]{return probe.info()["notice"].toString().contains("已满");},1500));
        probe.action("confirm");
        ENSURE(!probe.info()["mic"].toBool()&&!probe.info()["guard"].toBool());
        probe.action("loop");probe.setMic(true);probe.sendTestAudio();
        ENSURE(QTest::qWaitFor([&]{return probe.decoded()==1;},1500));
        probe.action("normal");
        probe.setMic(true);probe.sendTestAudio();probe.say("test message");
        ENSURE(QTest::qWaitFor([&]{return probe.decoded()>1&&probe.messages().size()>=2;},4000));
        ENSURE(probe.info()["unread"].toInt()>0);
        probe.reading(true);ENSURE(probe.info()["channelBadge"]==0);
        probe.privateChat(2);probe.say("private");
        ENSURE(QTest::qWaitFor([&]{return probe.messages().size()>=2;},3000));
        ENSURE(QTest::qWaitFor([&]{return probe.info()["guard"].toBool();},2000));
        ENSURE(!probe.info()["mic"].toBool());
        probe.privateChat(-1);ENSURE(!probe.submit("wrong channel"));
        probe.setMic(true);ENSURE(!probe.info()["mic"].toBool()&&probe.info()["guard"].toBool());
        ENSURE(probe.syncBus().unconfirmedMove);
        probe.action("confirm",-1,probe.channelTarget());
        ENSURE(!probe.info()["guard"].toBool()&&!probe.info()["mic"].toBool()&&!probe.syncBus().unconfirmedMove);
        probe.setMic(true);ENSURE(probe.info()["mic"].toBool());
        probe.setDeaf(true);ENSURE(!probe.info()["mic"].toBool());
        probe.leave();ENSURE(!probe.online());
        probe.option("startup",1);
        probe.enterSync("127.0.0.1",testPort,"Native",{});
        ENSURE(QTest::qWaitFor([&]{return probe.online()&&probe.syncBus().online();},4000));
        auto session=probe.info()["session"];
        QTest::qWait(350);
        probe.setDeaf(false);probe.setMic(true);
        ENSURE(probe.syncOnly()&&!probe.info()["mic"].toBool()&&probe.info()["deaf"].toBool());
        ENSURE(!probe.submit("unavailable")&&!probe.info()["online"].toBool());
        QSignalSpy delivered(&probe.syncBus(),&MumbleBus::received);
        probe.syncBus().transmit({2},"ping");
        ENSURE(delivered.wait(1500)&&delivered.size()==1&&delivered.first()[1].toByteArray()=="pong");
        probe.setAudioEnabled(true);
        ENSURE(probe.info()["online"].toBool()&&!probe.info()["mic"].toBool());
        probe.setMic(true);probe.sendTestAudio();
        ENSURE(QTest::qWaitFor([&]{return probe.decoded()>0;},2000));
        probe.setAudioEnabled(false);
        ENSURE(probe.online()&&probe.syncOnly()&&probe.info()["session"]==session&&!probe.info()["mic"].toBool());
        probe.syncBus().transmit({2},"ping");
        ENSURE(delivered.wait(1500)&&delivered.size()==2);
        probe.leave();ENSURE(!probe.online()&&!probe.syncBus().online());
        qInfo()<<"TLS voice + Opus + sync-only + plugin roundtrip OK";return 0;
    }
    if(app.arguments().contains("--voice-udp")){
        // UDP voice through the link thread, against tests/voice-udp-peer.cjs.
        Voice probe(dir+"/udp.ini",true);
        probe.enter("127.0.0.1",app.arguments().last().toInt(),"Native",{});
        ENSURE(QTest::qWaitFor([&]{return !probe.info()["pending"].toString().isEmpty();},8000));
        probe.trust(probe.info()["pending"].toString());
        ENSURE(QTest::qWaitFor([&]{return probe.online()&&probe.info()["udp"].toBool();},6000));
        probe.setMic(true);ENSURE(probe.info()["mic"].toBool());
        // The echo is played while the UI thread is blocked.
        probe.sendTestAudio();QThread::msleep(800);
        ENSURE(probe.decoded()==1);
        // Link statistics are published every 250 ms.
        ENSURE(QTest::qWaitFor([&]{return probe.summary().contains("接收 UDP 1 / TCP 0");},1000));
        // Voice off and on within one session: the send nonce keeps moving forward.
        probe.setAudioEnabled(false);ENSURE(probe.syncOnly()&&!probe.info()["mic"].toBool());
        probe.setAudioEnabled(true);
        ENSURE(QTest::qWaitFor([&]{return probe.info()["udp"].toBool();},6000));
        probe.setMic(true);probe.sendTestAudio();
        ENSURE(QTest::qWaitFor([&]{return probe.decoded()==1;},3000));
        probe.leave();ENSURE(!probe.online());
        qInfo()<<"UDP voice on the link thread, voice toggle and nonce continuity OK";return 0;
    }
    {
        Desktop d(dir);
        ENSURE(d.modules().size()==2);
        ENSURE(!d.modules()[0].toMap()["removable"].toBool()&&!d.modules()[1].toMap()["removable"].toBool());
        const auto extension=d.extensionPath();
        ENSURE(extension.startsWith(dir)&&d.syncExtension());
        QCoreApplication::instance()->setProperty("extensionSetupTest",true);
        ENSURE(!d.prepareBrowserExtension("unknown"));
        ENSURE(d.prepareBrowserExtension("Chrome")&&d.extensionStatus().contains("chrome://extensions/"));
        ENSURE(d.prepareBrowserExtension("Edge")&&d.extensionStatus().contains("edge://extensions/"));
        QCoreApplication::instance()->setProperty("extensionSetupTest",false);
        const auto script=extension+"/local-update.js";
        QFile delivered(script);ENSURE(delivered.open(QFile::ReadOnly));
        const auto original=delivered.readAll();delivered.close();ENSURE(!original.isEmpty());
        d.preference("extensionAuto",false);
        ENSURE(QFile::remove(script)&&!d.syncExtension()&&!QFileInfo::exists(script));
        ENSURE(d.syncExtension(true)&&delivered.open(QFile::ReadOnly)&&delivered.readAll()==original);
        delivered.close();d.preference("extensionAuto",true);
        QFile mf(extension+"/manifest.json");
        ENSURE(mf.open(QFile::WriteOnly|QFile::Truncate)&&mf.write(R"({"version":"99.0.0"})")>0);
        mf.close();ENSURE(d.syncExtension()&&d.extensionStatus().contains("99.0.0"));
        ENSURE(QFile::remove(mf.fileName())&&d.syncExtension()&&mf.open(QFile::ReadOnly));
        ENSURE(QJsonDocument::fromJson(mf.readAll()).object()["version"]=="1.3.1");mf.close();
        ENSURE(mf.open(QFile::ReadOnly));
        auto legacyManifest=QJsonDocument::fromJson(mf.readAll()).object();mf.close();
        legacyManifest["version"]="2.9.1";
        ENSURE(mf.open(QFile::WriteOnly|QFile::Truncate)&&mf.write(QJsonDocument(legacyManifest).toJson())>0);mf.close();
        ENSURE(d.syncExtension()&&d.extensionInfo()["local"]=="2.9.1");
        ENSURE(d.syncExtension(true)&&d.extensionInfo()["local"]=="1.3.1");
        ENSURE(QFile::exists(extension+"/watch.js"));
        ENSURE(d.themeColors()["base"]=="#5aa7ff");
        ENSURE(!d.setThemeColor("#ffee",true)&&!d.setThemeColor("red",true));
        ENSURE(d.setThemeColor("#12AB67",true)&&d.themeColors()["base"]=="#12ab67");
        ENSURE(!d.setInterface(-1,"#000000","#ffffff")&&!d.setInterface(2,"x","#ffffff"));
        ENSURE(!d.setInterface(2,"#112233","bad")&&d.themeColors()["scheme"]==0);
        ENSURE(d.previewColors(2,"#000000","#ffffff")["bg"]=="#000000"&&d.themeColors()["base"]=="#12ab67");
        ENSURE(d.setInterface(2,"#efeaf8","#12ab67")&&d.light());
        for(auto &m:d.modules())ENSURE(d.installed(m.toMap()["key"].toString()));
        d.setModuleEnabled("voice",false);
        d.toggleModule("voice");d.toggleModule("sync");d.toggleModule("search");
        ENSURE(d.modules()[0].toMap()["wanted"].toBool()&&d.modules()[1].toMap()["wanted"].toBool());
        d.setModuleEnabled("sync",false);d.preference("disabled/search",true);
        ENSURE(d.modules()[0].toMap()["pending"].toBool());
    }
    {
        Desktop d(dir);ENSURE(!d.installed("sync")&&!d.installed("voice")&&!d.workspace());
        ENSURE(d.themeColors()["custom"]=="#12ab67"&&d.themeColors()["base"]=="#12ab67");
        ENSURE(d.themeColors()["scheme"]==2&&d.themeColors()["bg"]=="#efeaf8"&&d.light());
        d.resetColors();
        ENSURE(!d.light()&&d.themeColors()["base"]=="#5aa7ff"&&d.themeColors()["scheme"]==0);
        ENSURE(d.setThemeColor("#5aa7ff",false));
        ENSURE(d.modulePage("voice").isEmpty());ENSURE(!d.installed("search")&&!d.workspace());
        ENSURE(d.modules()[0].toMap()["installed"].toBool()&&d.modules()[1].toMap()["installed"].toBool());
        d.setModuleEnabled("voice",true);d.setModuleEnabled("sync",true);d.preference("disabled/search",false);
    }
    {
        Desktop restored(dir);
        ENSURE(restored.installed("voice")&&restored.installed("sync")&&!restored.workspace());
    }
    {
        auto path=dir+"/old.json";
        ENSURE(write(path,R"({"servers":[{"id":"demo","host":"voice.example.org","port":64738,"nick":"Viewer","tcp":true,"pin":"1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"}],"progress":{"abababababababababababababababababababababababababababababababab":[98.5,-0.4],"bad":[3,2]},"joint_voice":true,"joint_server":"demo","joint_channel":1,"channel_cache":{"demo":{"endpoint":["voice.example.org",64738],"list":[[1,"Hall"]]}},"voice_vol":{"demo-Jane-Doe":0.46},"reduce":{"demo-Jane-Doe":1},"seat_map":{"demo-Jane-Doe":"A1"},"threshold":0.51,"name":"Legacy","mic_gain":1.27,"day":true,"ptt_vk":6,"entry_mic":"open","pot_exe":"invalid.exe","section_ratio":0.58,"window_modes":{"both":2},"hall_theme":{"seat":"#36598b","shape":"circle","curve":51},"qt_layout":{"order":[["hall","align"],["members","schedule"]],"folded":["members"]}})"));
        Desktop legacy(dir+"/new");
        legacy.saveName("New");
        ENSURE(legacy.migrateBeta(path,true).contains("1 个语音入口"));
        ENSURE(legacy.migrateBeta(path,true).contains("0 个语音入口"));
        ENSURE(legacy.light()&&legacy.preferenceText("nickname")=="New"&&legacy.preferenceText("player").isEmpty());
        ENSURE(legacy.preferenceText("layout/view-11")=="2"&&legacy.preferenceText("layout/split")=="58");
        ENSURE(legacy.preferenceText("hall/seat").toInt()==0x36598b&&legacy.preferenceText("hall/shape")=="2");
        ENSURE(legacy.preferenceText("layout/hall-order")=="14923"&&legacy.setting("hallMembersFold")&&legacy.setting("hallAlign"));
        QSettings audio(dir+"/new/voice.ini",QSettings::IniFormat);
        QSettings restored(dir+"/new/native.ini",QSettings::IniFormat);
        ENSURE(restored.value("legacyPlayback/abababababababababababababababababababababababababababababababab").toList().value(0).toDouble()==98.5);
        ENSURE(!restored.contains("legacyPlayback/bad")&&legacy.voice.jointPreference()["title"]=="Hall");
        for(QString group:{"people","reduce","seatMap","pin"}){
            audio.beginGroup(group);const auto keys=audio.allKeys();audio.endGroup();
            ENSURE(keys.size()==(group=="pin"?0:1));
        }
        legacy.migrateBeta(path,false,true);audio.sync();
        audio.beginGroup("pin");ENSURE(audio.allKeys().size()==1);audio.endGroup();
        ENSURE(audio.value("audio/gain").toInt()==127&&audio.value("audio/pttKey").toInt()==6&&!audio.contains("audio/startup"));
        ENSURE(legacy.voice.info()["host"]=="voice.example.org"&&!legacy.voice.online());
    }
    Desktop desk(dir);
    ENSURE(desk.installed("voice")&&desk.installed("sync"));
    desk.room.host("Test","127.0.0.1",0);
    ENSURE(QTest::qWaitFor([&]{return desk.room.online();},3000));
    desk.web.listen(0);
    ENSURE(desk.setting("webBridge")&&desk.web.enabled()&&!desk.web.selected());
    QWebSocket ext("chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
    QNetworkRequest webRequest(QUrl("ws://127.0.0.1:"+QString::number(desk.web.listenPort())));
    webRequest.setRawHeader("User-Agent","Mozilla/5.0 Chrome/130.0.0.0 Safari/537.36 Edg/130.0.0.0");
    ext.open(webRequest);
    ENSURE(QTest::qWaitFor([&]{return ext.state()==QAbstractSocket::ConnectedState;},3000));
    ext.sendTextMessage(R"({"t":"ext_hello","version":"1.2.0"})");
    ENSURE(QTest::qWaitFor([&]{return desk.web.extensionBrowser()=="Edge"&&desk.web.extensionVersion()=="1.2.0";},1500));
    ext.sendTextMessage(R"({"t":"bind","tab":"24","rid":1})");
    ext.sendTextMessage(R"({"t":"state","tab":"24:0","localVolume":62,"pos":123,"dur":450,"playing":false})");
    ENSURE(QTest::qWaitFor([&]{return desk.room.timeline()["position"].toDouble()==123;},2500));
    ENSURE(desk.web.selected()&&desk.web.status()=="已绑定网页");
    ext.sendTextMessage(R"({"t":"page","tab":"24:0","pageId":"local","url":"","title":"测试影片 第2集_哔哩哔哩_bilibili"})");
    ENSURE(QTest::qWaitFor([&]{return desk.web.status()=="测试影片 第2集";},1500));
    ext.sendTextMessage(R"({"t":"page","tab":"24:5","title":"内嵌广告"})");
    ext.sendTextMessage(R"({"t":"page","tab":"23:0","title":"其他标签页"})");
    QSignalSpy commands(&ext,&QWebSocket::textMessageReceived);
    ENSURE(desk.room.timeline()["volume"].toInt()==62);
    desk.room.setLocalVolume(31);
    ENSURE(QTest::qWaitFor([&]{
        for(const auto &row:commands){
            auto msg=QJsonDocument::fromJson(row.first().toString().toUtf8()).object();
            if(msg["op"]=="localVolume"&&msg["tab"]=="24:0"&&msg["value"]==31)return true;
        }
        return false;
    },1200));
    ENSURE(!desk.room.timeline()["playing"].toBool()&&desk.room.timeline()["position"]==123);
    desk.room.seek(231);
    auto seekDelivered=QTest::qWaitFor([&]{
        for(auto &row:commands){
            auto msg=QJsonDocument::fromJson(row.first().toString().toUtf8()).object();
            if(msg["op"]=="sync"&&msg["tab"]=="24:0"&&msg["value"].toObject()["pos"].toDouble()==231)return true;
        }
        return false;
    },3000);
    if(!seekDelivered)for(auto &row:commands)qWarning()<<row.first().toString();
    ENSURE(seekDelivered);
    ENSURE(desk.web.status()=="测试影片 第2集");
    const auto localTicket=desk.room.beginOpen();
    ENSURE(desk.room.online()&&!desk.room.webActive()&&!desk.web.selected()&&desk.web.enabled());
    ENSURE(QTest::qWaitFor([&]{
        for(const auto &row:commands){
            auto msg=QJsonDocument::fromJson(row.first().toString().toUtf8()).object();
            if(msg["op"]=="pause"&&msg["tab"]=="24:0")return true;
        }
        return false;
    },1500));
    desk.room.failed(localTicket,"test");
    ext.sendTextMessage(R"({"t":"bind","tab":"25","rid":3})");
    ENSURE(QTest::qWaitFor([&]{return desk.web.selected()&&desk.room.webActive();},1500));
    desk.web.selectBrowser(false);
    ENSURE(!desk.web.selected()&&desk.web.enabled()&&desk.room.online());
    desk.web.selectBrowser(true);ENSURE(desk.web.selected());
    desk.web.selectBrowser(false);ENSURE(!desk.web.selected());
    Room viewer;viewer.join("Guest",desk.room.invitation());
    ENSURE(QTest::qWaitFor([&]{return viewer.online()&&desk.room.info()["members"].toList().size()>1;},3000));
    int warnings=0;
    auto confirmHost=[&](QMessageBox::StandardButton answer){
        QTimer::singleShot(40,qApp,[&,answer]{
            if(auto box=qobject_cast<QMessageBox*>(qApp->activeModalWidget())){
                if(box->windowTitle()=="结束影厅"&&box->text().contains("另外 1 人")&&
                   box->defaultButton()==box->button(QMessageBox::No))++warnings;
                box->button(answer)->click();
            }
        });
    };
    confirmHost(QMessageBox::No);
    desk.roomMenu("leave");
    ENSURE(warnings==1&&desk.room.online()&&viewer.online());
    confirmHost(QMessageBox::Yes);
    desk.roomMenu("disconnect");
    ENSURE(warnings==2&&!desk.room.online());viewer.leave();
    Room host;
    host.host("Host","127.0.0.1",0);ENSURE(QTest::qWaitFor([&]{return host.online();},3000));
    auto join=QJsonDocument(QJsonObject{{"t","bind"},{"rid",2},{"name","Viewer"},{"tab","125"},{"link",host.invitation()}}).toJson(QJsonDocument::Compact);
    ext.sendTextMessage(QString::fromUtf8(join));
    ENSURE(QTest::qWaitFor([&]{return desk.room.online()&&desk.room.webActive();},3000));
    ext.sendTextMessage(R"({"t":"state","tab":"125:0","pos":43,"dur":200,"playing":false})");
    ENSURE(QTest::qWaitFor([&]{return desk.room.timeline()["position"].toDouble()==43;},3000));
    ext.close();desk.web.enable(false);
    ENSURE(QTest::qWaitFor([&]{return desk.web.extensionBrowser().isEmpty()&&desk.web.extensionVersion().isEmpty();},1500));
    desk.roomMenu("leaveBoth");ENSURE(!desk.room.online());host.leave();
    VoiceAudio audio(true);audio.start();audio.receive(2,audio.testTone());ENSURE(audio.decoded()==1);audio.close();

    desk.room.leave();return 0;
}
