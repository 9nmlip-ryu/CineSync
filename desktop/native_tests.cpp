#include "apm.h"
#include <random>
#include "desktop.h"
#include "handover.h"
#include "art_selection.h"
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
    if(argc==3&&app.arguments()[1]=="--test-still"){
        auto data=thumbnail(app.arguments().at(2));
        qInfo()<<"Poster fallback"<<QImage::fromData(data).size();
        ENSURE(!data.isEmpty());return 0;
    }
    if(argc==3&&app.arguments()[1]=="--test-upgrade"){
        ENSURE(updateTest(QUrl::fromLocalFile(QDir(app.arguments()[2]).absolutePath()+"/")));
        qInfo()<<"Signed local upgrade, tamper rejection and staged launch passed";return 0;
    }
    ENSURE(updateTest({}));
    QTemporaryDir base(QDir::currentPath()+"/native-tests-XXXXXX");ENSURE(base.isValid());
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
    auto dir=base.path();
    if(app.arguments().contains("--test-online-art")){
        const auto root=dir+"/media";
        ENSURE(QDir().mkpath(root+"/anime"));
        ENSURE(write(root+"/Inception (2010).mkv","test"));
        ENSURE(write(root+"/anime/Cowboy Bebop.S01E01.mp4","test"));
        QSettings config(dir+"/app/native.ini",QSettings::IniFormat);
        config.setValue("roots",QStringList{root});config.sync();
        Desktop index(dir+"/app","");
        index.scan();
        bool ready=QTest::qWaitFor([&]{
            auto art=index.artwork();if(art.size()!=2)return false;
            for(auto entry:art)if(!entry.toMap().contains("poster")||!entry.toMap().contains("banner"))return false;
            return true;
        },42000);
        for(auto v:index.movies()){
            auto row=v.toMap();auto key=row["groupId"].toString();
            qInfo()<<key<<row["category"].toString()<<index.artwork()[key].toMap().keys();
        }
        ENSURE(ready);return 0;
    }
    if(argc==3&&app.arguments()[1]=="--test-identity"){
        Desktop legacy(dir+"/native","");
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
        ENSURE(VoiceAudio::noiseAvailable()&&Spatializer::available());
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
        qInfo()<<"UDP voice, interrupted path fallback and recovery passed";return 0;
    }
    if(app.arguments().contains("--voice")){
        Voice probe(dir+"/test.ini",true);
        probe.enter("127.0.0.1",app.arguments().last().toInt(),"Native","incorrect");
        ENSURE(QTest::qWaitFor([&]{return !probe.info()["pending"].toString().isEmpty();},8000));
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
        probe.setMic(true);ENSURE(probe.info()["mic"].toBool()&&!probe.info()["guard"].toBool());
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
    {
        Desktop d(dir,"");
        if(app.arguments().contains("--feeds")){
            int count=0;bool done=false;
            QObject::connect(&d,&Desktop::resultsReady,[&](QVariantList v,QString msg,bool waiting){
                count=0;for(auto &r:v)if(r.toMap()["available"].toBool())++count;
                qInfo()<<msg<<count;done=!waiting;
            });
            d.request("lookup","Sintel",0);
            ENSURE(QTest::qWaitFor([&]{return done;},30000));ENSURE(count>0);return 0;
        }
        ENSURE(d.modules().size()==3);
        ENSURE(!d.modules()[0].toMap()["removable"].toBool()&&!d.modules()[1].toMap()["removable"].toBool());
        ENSURE(d.modules()[2].toMap()["removable"].toBool()&&d.modules()[2].toMap()["key"]=="library");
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
        ENSURE(QJsonDocument::fromJson(mf.readAll()).object()["version"]=="1.2.0");mf.close();
        ENSURE(mf.open(QFile::ReadOnly));
        auto legacyManifest=QJsonDocument::fromJson(mf.readAll()).object();mf.close();
        legacyManifest["version"]="2.9.1";
        ENSURE(mf.open(QFile::WriteOnly|QFile::Truncate)&&mf.write(QJsonDocument(legacyManifest).toJson())>0);mf.close();
        ENSURE(d.syncExtension()&&d.extensionInfo()["local"]=="2.9.1");
        ENSURE(d.syncExtension(true)&&d.extensionInfo()["local"]=="1.2.0");
        ENSURE(QFile::exists(extension+"/watch.js"));
        ENSURE(d.themeColors()["base"]=="#5aa7ff");
        ENSURE(!d.setThemeColor("#ffee",true)&&!d.setThemeColor("red",true));
        ENSURE(d.setThemeColor("#12AB67",true)&&d.themeColors()["base"]=="#12ab67");
        for(auto &m:d.modules())ENSURE(d.installed(m.toMap()["key"].toString()));
        d.setModuleEnabled("voice",false);
        d.toggleModule("voice");d.toggleModule("sync");d.toggleModule("search");
        ENSURE(d.modules()[0].toMap()["wanted"].toBool()&&d.modules()[1].toMap()["wanted"].toBool());
        d.setModuleEnabled("sync",false);d.preference("disabled/search",true);
        ENSURE(d.modules()[0].toMap()["pending"].toBool());
    }
    {
        Desktop d(dir,"");ENSURE(!d.installed("sync")&&!d.installed("voice")&&!d.enabled());
        ENSURE(d.themeColors()["custom"]=="#12ab67"&&d.themeColors()["base"]=="#12ab67");
        ENSURE(d.setThemeColor("#5aa7ff",false));
        ENSURE(d.modulePage("voice").isEmpty());ENSURE(!d.installed("search")&&d.installed("library"));
        ENSURE(d.modules()[0].toMap()["installed"].toBool()&&d.modules()[1].toMap()["installed"].toBool());
        d.setModuleEnabled("voice",true);d.setModuleEnabled("sync",true);d.preference("disabled/search",false);
    }
    {
        Desktop restored(dir,"");
        ENSURE(restored.installed("voice")&&restored.installed("sync")&&restored.installed("search")&&restored.enabled());
    }
    {
        auto art=dir+"/art-test/Show";auto season=art+"/Season 01";
        ENSURE(QDir().mkpath(season));
        auto fixture=[&](QString path,int w,int h){
            QImage pic(w,h,QImage::Format_RGB32);pic.fill(QColor("#693728"));return pic.save(path);
        };
        ENSURE(fixture(art+"/poster.png",600,900)&&fixture(season+"/poster.png",1280,720));
        ENSURE(fixture(art+"/fanart.png",1920,1080)&&fixture(season+"/banner.png",300,40));
        ENSURE(write(art+"/tvshow.nfo","<tvshow><title>中文片名</title></tvshow>"));
        QVariantList input{QVariantMap{{"path",season+"/Show.S01E01.mkv"},{"title","Show"},{"ep","S01E01"}}};
        selectLocalArt(input,{dir+"/art-test"});
        auto row=input.first().toMap();auto selected=row["localArt"].toMap();
        ENSURE(row["nfoName"]=="中文片名");
        ENSURE(QUrl(selected["poster"].toString()).toLocalFile()==art+"/poster.png");
        ENSURE(QUrl(selected["banner"].toString()).toLocalFile()==art+"/fanart.png");
        auto data=QJsonDocument::fromJson(R"([
            {"file_path":"/wide.jpg","width":1600,"height":900,"iso_639_1":"en"},
            {"file_path":"/english.jpg","width":810,"height":1215,"iso_639_1":"en"},
            {"file_path":"/zh.jpg","width":800,"height":1200,"iso_639_1":"zh"},
            {"file_path":"/clear.jpg","width":1600,"height":900,"iso_639_1":null}])").array();
        ENSURE(preferredImage(data,"poster")=="/zh.jpg"&&preferredImage(data,"banner")=="/clear.jpg");
        ENSURE(chineseTitle("Some Show / 某部影片")=="某部影片");
        auto results=QJsonDocument::fromJson(R"([
            {"type":"movie","id":"tt1000001","name":"Sample: One","releaseInfo":"2020","poster":"poster","background":"https://images.metahub.space/background/medium/tt1000001/img"},
            {"type":"movie","id":"tt1000002","name":"Sample One","releaseInfo":"1999","poster":"poster"}])").array();
        ENSURE(matchArtwork(results,"Sample One","",false,false).isEmpty());
        ENSURE(matchArtwork(results,"Sample One","2020",false,false).size()==2);
        ENSURE(matchArtwork(results,"Sample One","2019",false,false).isEmpty());
        ENSURE(matchArtwork(results,"Sample One","2020",false,true).isEmpty());
        QImage logo(480,270,QImage::Format_RGB32);logo.fill(Qt::black);
        for(int y=95;y<175;y++)for(int x=195;x<285;x++)logo.setPixelColor(x,y,Qt::white);
        ENSURE(stillScore(logo)<0);
        QImage scene(480,270,QImage::Format_RGB32);scene.fill(Qt::black);
        for(int y=32;y<238;y++)for(int x=0;x<480;x++)
            scene.setPixelColor(x,y,QColor((x*5)%256,(y*4)%256,(x+y)%256));
        ENSURE(stillScore(scene)>0&&scene.height()<245);
        // A landscape still must reach both edges even in the small sidebar.
        QQmlEngine engine;
        QQmlComponent artView(&engine,QUrl("qrc:/Art.qml"));
        QQuickWindow win;win.resize(38,54);
        QVariantMap work{{"hue",0},{"title","Test"},{"cover",""},{"banner",""},{"still",selected["banner"]}};
        std::unique_ptr<QObject> object(artView.createWithInitialProperties({{"work",work}}));
        auto item=qobject_cast<QQuickItem*>(object.get());ENSURE(item);
        item->setParentItem(win.contentItem());item->setSize({38,54});win.show();
        ENSURE(QTest::qWaitFor([&]{
            auto image=win.grabWindow();if(image.isNull())return false;
            return image.pixelColor(18,3)==QColor("#693728")&&image.pixelColor(18,51)==QColor("#693728");
        },2000));
    }
    {
        for(QString name:{"Sample.Movie.2025.2160p.BluRay.TrueHD7.1.Atmos.H.265",
                          "Sample.Movie.2025.2160p.WEB-DL.DDP5.1.H.265",
                          "Sample.Movie.2025.UHD.x265.TrueHD.7.1","Sample Movie (2025)"}){
            auto path=dir+"/"+name+".mkv";ENSURE(write(path,"test"));
            auto row=oneMovie(path);
            ENSURE(row["ep"].toString().isEmpty()&&row["title"]=="Sample Movie"&&row["year"]=="2025");
        }
    }
    // Exercise the actual index and metadata rules before testing the QML views.
    {
        const auto root=dir+"/番剧";
        ENSURE(QDir().mkpath(root));
        for(QString name:{"[ANi] 尼古喵喵 - 04 [1080P]","[Test] Yani Neko - 05 [1080P]",
                          "[NEST] Chainsmoker Cat - 03 [1080P]","GNOSIA.S02E06.1080p",
                          "Fool Night 第08话"}) {
            ENSURE(write(root+"/"+name+".mkv",name.toUtf8()));
        }
        ENSURE(categories==QStringList({"电影","动画","电视剧","纪录片"}));
        QSettings config(dir+"/index/native.ini",QSettings::IniFormat);
        config.setValue("roots",QStringList{root});config.sync();
        Desktop index(dir+"/index","");
        QSignalSpy scans(&index,&Desktop::scanned);
        for(int pass=0;pass<2;pass++) {
            index.scan();ENSURE(scans.wait(6000));
            QMap<QString,QSet<QString>> episodes;
            for(const auto &entry:index.movies()){
                const auto r=entry.toMap();
                ENSURE(r["category"]=="动画");
                if(r["groupId"]=="series/gnosia")ENSURE(r["displayTitle"]=="古诺希亚");
                if(r["groupId"]=="series/foolnight")ENSURE(r["displayTitle"]=="愚者之夜");
                episodes[r["groupId"].toString()].insert(r["ep"].toString());
            }
            ENSURE(episodes.size()==3);
            ENSURE(episodes["series/尼古喵喵"]==QSet<QString>({"S01E03","S01E04","S01E05"}));
            ENSURE(episodes["series/gnosia"].contains("S02E06"));
            ENSURE(episodes["series/foolnight"].contains("S01E08"));
        }
    }
    {
        Desktop web(dir+"/online","");
        web.listenBookmarks(0);ENSURE(web.bookmarkPort);
        auto call=[&](QJsonObject payload){
            QWebSocket ext("chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
            QSignalSpy reply(&ext,&QWebSocket::textMessageReceived);
            ext.open(QUrl("ws://127.0.0.1:"+QString::number(web.bookmarkPort)));
            if(!QTest::qWaitFor([&]{return ext.state()==QAbstractSocket::ConnectedState;},2000))return QJsonObject{};
            ext.sendTextMessage(QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
            if(!reply.wait(3000))return QJsonObject{};
            return QJsonDocument::fromJson(reply.first().first().toString().toUtf8()).object();
        };
        ENSURE(call({{"op","lookup"},{"title","GNOSIA"}})["suggested"]=="动画");
        ENSURE(call({{"op","lookup"},{"title","尼姑喵喵"}})["suggested"]=="动画");
        ENSURE(!call({{"op","lookup"},{"title","Untitled"}}).contains("suggested"));
        auto key=QString(64,'c');
        QJsonObject item{{"op","save"},{"title","GNOSIA"},{"category","动画"},{"episode","第 05 集"},{"url","https://example.org/watch/05?part=1#section"},{"key",key}};
        auto saved=call(item);ENSURE(saved["ok"].toBool()&&saved["id"].toInt()<0);
        auto old=call({{"op","lookup"},{"key",key}});ENSURE(old["title"]=="GNOSIA"&&!old.contains("url"));
        item["url"]="https://example.org/watch/06";item["episode"]="第 06 集";
        ENSURE(call(item)["conflict"]==old["id"]);item["id"]=old["id"].toInt();
        ENSURE(call(item)["ok"].toBool());
        QJsonObject track{{"op","track"},{"key",key},{"id",saved["id"]},{"episode","第七话"},
            {"url","https://example.org/watch/07"},{"title","Wrong"},{"category","电影"},{"pos",765}};
        auto change=track;
        change["url"]="https://other.example.org/watch/07";ENSURE(!call(change)["ok"].toBool());
        change=track;change["key"]=QString(64,'d');ENSURE(!call(change)["ok"].toBool());
        change=track;change["id"]=-123;ENSURE(!call(change)["ok"].toBool());
        change=track;change["episode"]="全集";ENSURE(!call(change)["ok"].toBool());
        QJsonObject toggle{{"op","tracking"},{"id",saved["id"]},{"key",key},{"tracking",false}};
        ENSURE(call(toggle)["ok"].toBool()&&!call(track)["ok"].toBool());
        toggle["tracking"]=true;ENSURE(call(toggle)["ok"].toBool());
        ENSURE(call(track)["updated"].toBool()&&!call(track)["updated"].toBool());
        track["episode"]="第 05 集";ENSURE(!call(track)["updated"].toBool());
        auto tracked=call({{"op","lookup"},{"key",key}});
        ENSURE(tracked["episode"]=="第七话"&&tracked["title"]=="GNOSIA"&&tracked["category"]=="动画");
        track["episode"]="第十二集";ENSURE(call(track)["updated"].toBool());
        track["episode"]="S02E01";ENSURE(call(track)["updated"].toBool());
        track["episode"]="S01E20";ENSURE(!call(track)["updated"].toBool());
        for(auto bad:{"file:///c:/test","javascript:alert(1)","https://user:pass@example.org/"}){
            item["url"]=bad;ENSURE(!call(item)["ok"].toBool());
        }
        ENSURE(web.movies().size()==1);
    }
    {
        Desktop web(dir+"/online","");web.scan();
        ENSURE(web.movies().size()==1&&web.movies().first().toMap()["quality"]=="S02E01");
    }
    {
        auto path=dir+"/old.json";
        ENSURE(write(path,R"({"servers":[{"id":"demo","host":"voice.example.org","port":64738,"nick":"Viewer","tcp":true,"pin":"1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"}],"progress":{"abababababababababababababababababababababababababababababababab":[98.5,-0.4],"bad":[3,2]},"joint_voice":true,"joint_server":"demo","joint_channel":1,"channel_cache":{"demo":{"endpoint":["voice.example.org",64738],"list":[[1,"Hall"]]}},"voice_vol":{"demo-Jane-Doe":0.46},"reduce":{"demo-Jane-Doe":1},"seat_map":{"demo-Jane-Doe":"A1"},"threshold":0.51,"name":"Legacy","mic_gain":1.27,"day":true,"ptt_vk":6,"entry_mic":"open","pot_exe":"invalid.exe","section_ratio":0.58,"window_modes":{"both":2},"hall_theme":{"seat":"#36598b","shape":"circle","curve":51},"qt_layout":{"order":[["hall","align"],["members","schedule"]],"folded":["members"]}})"));
        Desktop legacy(dir+"/new","");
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
    Desktop desk(dir,"");
    ENSURE(desk.enabled()&&desk.installed("voice")&&desk.installed("sync"));
    {
        auto folder=dir+"/Mixed";ENSURE(QDir().mkpath(folder));
        ENSURE(write(folder+"/Ocean.nfo","<movie><genre>Documentary</genre></movie>"));
        QVariantList rows;
        for(QString f:{"Ocean","[ANi] Space - 01","New Drama S01E02","The Film (2020)"})
            rows<<QVariantMap{{"path",folder+"/"+f+".mkv"}};
        classifyFiles(rows);
        ENSURE(rows[0].toMap()["typeHint"]=="纪录片"&&rows[1].toMap()["typeHint"]=="动画");
        ENSURE(rows[2].toMap()["typeHint"].toString().isEmpty()&&rows[3].toMap()["typeHint"].toString().isEmpty());
    }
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
    desk.roomMenu("disconnect");
    ENSURE(!desk.room.online());viewer.leave();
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
    QString err;
    auto m=parseFeed(R"(<rss><channel><item><title>a &amp; b</title><link>https://mikanani.me/Home/Episode/a</link><torrent><pubDate>2026-12-15</pubDate></torrent><enclosure url="https://mikanani.me/Download/01/example.torrent" length="123456"/></item></channel></rss>)",true,err);
    ENSURE(m.size()==1&&m.first().toMap()["available"].toBool());
    auto dm=parseFeed(R"(<rss><channel><item><title>test</title><link>http://share.dmhy.org/topics/view/a</link><enclosure url="magnet:?xt=urn:btih:0011223344556677889900112233445566778899&amp;dn=abc"/></item></channel></rss>)",false,err);
    ENSURE(dm.size()==1&&dm.first().toMap()["source"].toString().endsWith("8899"));
    ENSURE(parseFeed("<html>blocked</html>",false,err).isEmpty()&&!err.isEmpty());
    ENSURE(validSearchUrl("https://example.org/rss?q={q}"));
    ENSURE(!validSearchUrl("https://{q}.example.org/search")&&!validSearchUrl("file:///tmp/{q}"));
    ENSURE(!validSearchUrl("https://a:b@example.org/?q={q}")&&!validSearchUrl("https://example.org/rss"));
    auto sites=desk.searchSites();ENSURE(sites.size()>=9);
    auto nyaa=parseSearch(R"(<rss xmlns:nyaa="https://nyaa.si/xmlns/nyaa"><channel><item><title>Test</title><link>https://nyaa.si/download/7.torrent</link><guid>https://nyaa.si/view/7</guid><nyaa:infoHash>0011223344556677889900112233445566778899</nyaa:infoHash><nyaa:seeders>23</nyaa:seeders></item></channel></rss>)",sites[2].toMap(),err);
    ENSURE(nyaa.size()==1&&nyaa[0].toMap()["seeds"]==23&&nyaa[0].toMap()["source"].toString().startsWith("magnet:"));
    ENSURE(nyaa[0].toMap()["attachments"].toStringList()==QStringList{"https://nyaa.si/download/7.torrent"});
    auto mixed=parseSearch(R"(<rss><channel><item><title>Mixed</title><magnet>magnet:?xt=urn:btih:0011223344556677889900112233445566778899&amp;tr=https%3A%2F%2Fexample.org%2Fannounce</magnet><infoHash>0011223344556677889900112233445566778899</infoHash><enclosure url="https://example.org/file.torrent"/></item></channel></rss>)",{{"url","https://example.org/rss?q={q}"},{"kind","rss"}},err);
    ENSURE(mixed.size()==1&&mixed.first().toMap()["source"].toString().contains("&tr="));
    ENSURE(mixed.first().toMap()["attachments"].toStringList()==QStringList{"https://example.org/file.torrent"});
    auto trackers=parseFeed(R"(<rss><channel><item><title>tracker test</title><link>https://share.dmhy.org/topics/view/a</link><enclosure url="magnet:?xt=urn:btih:AERUKZ4JAERUKZ4JAERUKZ4JAERUKZ4J&amp;tr=udp%3A%2F%2Fexample.org%3A80"/></item></channel></rss>)",false,err);
    ENSURE(trackers.size()==1&&trackers.first().toMap()["source"].toString()=="magnet:?xt=urn:btih:0123456789012345678901234567890123456789&tr=udp%3A%2F%2Fexample.org%3A80");
    auto yts=parseSearch(R"({"status":"ok","data":{"movies":[{"title":"Sintel","year":2010,"url":"https://yts.pw/movies/sintel","torrents":[{"quality":"1080p","hash":"0011223344556677889900112233445566778899"}]}]}})",sites[4].toMap(),err);
    ENSURE(yts.size()==1&&yts[0].toMap()["category"]=="电影");
    auto bay=parseSearch(R"([{"id":"24","category":"201","info_hash":"0011223344556677889900112233445566778899","name":"Sintel"}])",sites[5].toMap(),err);
    ENSURE(bay.size()==1&&bay[0].toMap()["available"].toBool());
    auto custom=parseSearch(R"(<rss><channel><item><title>A</title><link>https://example.org/show</link><enclosure url="https://not.example.org/bad.torrent"/></item></channel></rss>)",{{"url","https://example.org/rss?q={q}"},{"kind","rss"}},err);
    ENSURE(custom.size()==1&&!custom[0].toMap()["available"].toBool());
    // Exercise the actual provider editor, including the nested Add dialog.
    QTimer::singleShot(80,&app,[&]{
        auto d=qobject_cast<QDialog*>(app.activeModalWidget());if(!d)return;
        auto tree=d->findChild<QTreeWidget*>();if(!tree){d->reject();return;}
        tree->topLevelItem(1)->setCheckState(0,Qt::Unchecked);
        for(auto b:d->findChildren<QPushButton*>())if(b->text()=="添加网站"){
            QTimer::singleShot(80,&app,[&]{
                auto e=qobject_cast<QDialog*>(app.activeModalWidget());if(!e)return;
                auto fields=e->findChildren<QLineEdit*>();
                if(fields.size()!=2){e->reject();return;}
                fields[0]->setText("自定义测试");fields[1]->setText("https://example.org/?q={q}");
                e->findChild<QComboBox*>()->setCurrentIndex(1);e->accept();
            });
            b->click();break;
        }
        d->accept();
    });
    desk.editSearchSites();
    auto saved=desk.searchSites();
    ENSURE(saved.size()==sites.size()+1&&!saved[1].toMap()["enabled"].toBool()&&saved.last().toMap()["kind"]=="rss");
    auto input=dir+"/输入",output=dir+"/自定义";
    ENSURE(QDir().mkdir(input)&&QDir().mkdir(output));
    auto old=input+"/series.S01E01";
    ENSURE(write(old+".mkv","movie")&&write(old+".SC.ass","subtitle"));
    auto row=oneMovie(old+".mkv");
    row["groupId"]="series/test";row["work"]="测试";row["category"]="动画";
    QSettings settings(dir+"/rules.ini",QSettings::IniFormat);
    extern QJsonObject transferLimits(QSettings &,QJsonObject,int,bool);
    settings.setValue("down",2000);settings.setValue("bt/policy",1);settings.setValue("bt/down",512);
    QJsonObject job{{"upCap",30},{"downCap",450}};
    ENSURE(transferLimits(settings,job,2,true)["down"]==256*1024);
    ENSURE(transferLimits(settings,job,2,false)["down"]==450*1024);
    ENSURE(transferLimits(settings,job,2,false)["up"]==30*1024);
    settings.setValue("bt/policy",2);
    ENSURE(transferLimits(settings,job,1,true)["hold"].toBool()&&!transferLimits(settings,job,1,false)["hold"].toBool());
    ENSURE(destination(settings,row).isEmpty());
    settings.setValue("sort/default","global");ENSURE(destination(settings,row)=="global");
    settings.setValue("sort/category/动画","cat");ENSURE(destination(settings,row)=="cat");
    settings.setValue("work/"+pathKey("series/test")+"/target","series");ENSURE(destination(settings,row)=="series");
    ENSURE(destination(settings,row,"task")=="task");
    auto stop=std::make_shared<std::atomic_bool>(false);
    for(QString method:{"auto","copy"}){
        auto j=planFiling(row,output,method+"/{类型}/{片名}/{季度}","{片名} - {季集}",method);
        if(!j.error.isEmpty()||j.from.size()!=2)qCritical()<<j.error<<j.from<<j.to<<row;
        ENSURE(j.error.isEmpty()&&j.from.size()==2);
        if(method=="auto"&&!app.arguments().contains("--hardlink")){ENSURE(j.mode=="link");continue;}
        auto outcome=executeFiling(j,stop);if(!outcome.isEmpty())qCritical()<<outcome<<j.mode<<j.target;
        ENSURE(outcome.isEmpty());ENSURE(QFileInfo(j.to.last()).size()==8);
        ENSURE(!executeFiling(j,stop).isEmpty()&&QFileInfo::exists(old+".mkv"));
        if(method=="auto")ENSURE(j.mode=="link");
    }
    ENSURE(!planFiling(row,output,"../bad","a","move").error.isEmpty());
    auto skip=planFiling(row,output,"x","a","copy");stop->store(true);ENSURE(!executeFiling(skip,stop).isEmpty());stop->store(false);
    ENSURE(!QFileInfo::exists(skip.target));
    QQmlApplicationEngine engine;
    QStringList warnings;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &e){for(auto &w:e)warnings<<w.toString();});
    engine.rootContext()->setContextProperty("screening",&desk.room);
    engine.rootContext()->setContextProperty("voice",&desk.voice);
    engine.rootContext()->setContextProperty("webPlayer",&desk.web);
    engine.rootContext()->setContextProperty("desk",&desk);
    engine.load(QUrl("qrc:/Main.qml"));
    ENSURE(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());ENSURE(win);win->show();QTest::qWait(160);qInfo()<<"Loaded";
    auto before=win->size();ENSURE(before==QSize(1180,810));
    QMetaObject::invokeMethod(win,"resizePanel");QTest::qWait(70);
    ENSURE(win->width()<400);win->setHeight(610);win->setPosition(0,35);QTest::qWait(60);
    QMetaObject::invokeMethod(win,"resizePanel");QTest::qWait(70);
    ENSURE(win->width()>=790&&win->height()==610&&win->y()==35);
    win->resize(before);QTest::qWait(70);
    auto item=[&](const QString &name){
        QList<QQuickItem*> stack{win->contentItem()};
        while(!stack.isEmpty()){
            auto v=stack.takeLast();if(v->objectName()==name)return v;stack+=v->childItems();
        }
        qFatal("Missing %s",qPrintable(name));
    };
    ENSURE(!desk.setKey(0,Qt::Key_A,0));
    ENSURE(desk.setKey(0,Qt::Key_Up,Qt::AltModifier));
    ENSURE(desk.setKey(0,Qt::Key_F9,Qt::ControlModifier));
    ENSURE(!desk.setKey(1,Qt::Key_F9,Qt::ControlModifier));
    ENSURE(desk.setKey(0,0,0));
    auto lib=item("library");ENSURE(lib&&warnings.isEmpty());
    auto click=[&](QQuickItem *target){QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,target->mapToScene(target->boundingRect().center()).toPoint());QTest::qWait(90);};
    click(item("libraryEntry"));QTest::qWait(60);
    click(item("searchTab"));ENSURE(lib->property("online").toBool());
    ENSURE(item("searchTerm")->mapToScene({0,0}).y()>140&&item("searchTerm")->mapToScene({0,0}).y()<win->height()-80);
    QVariantList releases;
    auto release=[&](QString title,QString type="动画"){
        releases<<QVariantMap{{"title",title},{"index",releases.size()},{"category",type},{"provider","Nyaa · 动漫花园"},{"seeds",43},{"size","631 MiB"},{"available",true},{"detail","https://example.org/item"}};
    };
    release("[星河字幕组] Cowboy Bebop [01-26] [1080p BDRip HEVC] [简日双语]");
    for(int i=1;i<=26;++i)release(QString("[星河字幕组] 星际牛仔 - %1 [1080p BDRip HEVC] [简日双语]").arg(i,2,10,QChar('0')));
    release("[风铃字幕社][星际牛仔][01][720p][繁中]");
    release("Interstellar.2014.2160p.BluRay.HEVC","电影");
    release("Interstellar (2014) 1080p WEB-DL","电影");
    release("[星河字幕组] GNOSIA S02E03 [1080p]");
    release("[星河字幕组] 古诺希亚 S01E02 [1080p]");
    item("searchTerm")->setProperty("text","星");
    emit desk.resultsReady(releases,"蜜柑计划 2   ·   动漫花园 28   ·   Nyaa 28",false);QTest::qWait(360);
    auto searchView=item("resourceSearch");
    ENSURE(searchView->property("workCount").toInt()==3&&searchView->property("groupCount").toInt()==2);
    ENSURE(searchView->property("matches").toInt()==28);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("search113.png");
    click(item("releaseEpisode3"));ENSURE(searchView->property("episode").toInt()==3);
    win->resize(795,560);QTest::qWait(220);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("search113-small.png");
    win->resize(before);QTest::qWait(70);
    click(item("openDownloads"));ENSURE(win->property("mode").toInt()==0&&lib->property("downloading").toBool()&&item("downloadPane")->isVisible());
    win->setProperty("mode",0);QTest::qWait(80);click(item("localTab"));
    QVariantList rows;int id=0;
    auto add=[&](QString title,int n,QString folder="库"){
        auto file="[Test] "+title+" - "+QString("%1").arg(n,2,10,QChar('0'))+" [1080P].mkv";
        rows<<QVariantMap{{"ident",++id},{"filename",file},{"title",title},{"folder",folder},{"quality","1080P"},{"size","385 MiB"}};
    };
    for(int i=1;i<=21;i++){add("GNOSIA",i);if(i>=3&&i<=7)add("GNOSIA",i,"副本");}
    for(int i=1;i<=12;i++)add("Fool Night",i);
    for(int i=3;i<=12;i++)add(i<5?"Chainsmoker Cat":i<8?"尼古喵喵":"Yani Neko",i);
    add("Yani Neko",5);
    lib->setProperty("rows",rows);lib->setProperty("summary","49 个文件");QTest::qWait(140);
    ENSURE(lib->property("workCount").toInt()==3);
    auto choose=[&](QString s){QMetaObject::invokeMethod(lib,"choose",Q_ARG(QVariant,QVariant(s)));QTest::qWait(60);};
    choose("series/尼古喵喵");ENSURE(lib->property("episodeCount").toInt()==10);
    choose("series/foolnight");ENSURE(lib->property("episodeCount").toInt()==12);
    choose("series/gnosia");ENSURE(lib->property("episodeCount").toInt()==21);
    lib->setProperty("fileId",7);QTest::qWait(80);ENSURE(lib->property("versionCount").toInt()==2);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("library-test.png");
    QSignalSpy localPlay(lib,SIGNAL(action(QString,int)));
    auto episode=item("episode3");
    auto point=episode->mapToScene(episode->boundingRect().center()).toPoint();
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,point);QTest::qWait(80);
    ENSURE(localPlay.isEmpty()&&lib->property("selectedId").toInt()==5);
    QTest::mouseDClick(win,Qt::LeftButton,Qt::NoModifier,point);QTest::qWait(80);
    ENSURE(localPlay.size()==1&&localPlay[0][0]=="play"&&localPlay[0][1]==5);
    auto split=item("workListDivider");
    const auto startWidth=item("workList")->width();
    ENSURE(startWidth>=295);
    auto origin=split->mapToScene(split->boundingRect().center()).toPoint();
    QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,origin);
    QTest::mouseMove(win,origin+QPoint(40,0),35);
    QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,origin+QPoint(40,0));QTest::qWait(70);
    ENSURE(item("workList")->width()>=startWidth+35);
    ENSURE(desk.preferenceText("layout/libraryList").toInt()==qRound(item("workList")->width()));
    QTest::mouseDClick(win,Qt::LeftButton,Qt::NoModifier,split->mapToScene(split->boundingRect().center()).toPoint());
    QTest::qWait(70);ENSURE(item("workList")->width()==startWidth);
    ENSURE(desk.preferenceText("layout/libraryList").toInt()==0);
    win->resize(795,560);QTest::qWait(140);
    ENSURE(lib->property("detailsWidth").toInt()>=330);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("library-small.png");
    win->resize(before);QTest::qWait(120);
    QVariantMap bookmark{{"ident",-2},{"web",true},{"title","在线番剧"},{"seriesName","在线番剧"},{"groupId","web/2"},
        {"folder","example.org"},{"quality","第 05 集"},{"customEpisode",true},{"ep",""},{"category","动画"},{"filename","第 05 集"},{"size","在线"}};
    rows<<bookmark;
    lib->setProperty("rows",rows);choose("web/2");
    ENSURE(lib->property("workCount").toInt()==4&&lib->property("selectedId").toInt()==-2);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("online-test.png");
    rows.removeLast();
    for(int i=0;i<65;++i)add("Movie "+QString::number(i)+"X",1);
    lib->setProperty("rows",rows);lib->setProperty("home",true);choose("");
    auto drag=[&](QString name){
        auto bar=item(name);if(!bar||!bar->isVisible())return false;
        auto start=bar->mapToScene({6,6}).toPoint(),end=bar->mapToScene({6,bar->height()-2}).toPoint();
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,start);
        QTest::mouseMove(win,end,30);QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,end);
        QTest::qWait(70);return bar->property("offset").toDouble()>bar->property("maxScroll").toDouble()*.7;
    };
    ENSURE(drag("navigationBar"));ENSURE(drag("libraryBar"));
    click(item("openDownloads"));auto down=item("downloadBar");ENSURE(down);
    auto download=down->parentItem();while(download&&!download->property("downloads").toBool())download=download->parentItem();
    ENSURE(download);for(auto &v:rows){auto r=v.toMap();r["sub"]="";r["detail"]="";r["badge"]="";r["fraction"]=.3;v=r;}
    download->setProperty("rows",rows);QTest::qWait(180);ENSURE(drag("downloadBar"));
    download->setProperty("rows",rows);QTest::qWait(80);ENSURE(down->property("offset").toDouble()>100);
    win->setProperty("mode",3);QTest::qWait(80);win->setProperty("mode",2);QTest::qWait(80);
    ENSURE(warnings.isEmpty());
    // Drive the same delegates used by the frameless desktop in a disposable session.
    ENSURE(win->flags().testFlag(Qt::FramelessWindowHint));
    auto wasFolded=win->property("voiceFold").toBool();
    click(item("voiceSection"));ENSURE(win->property("voiceFold").toBool()!=wasFolded);
    click(item("voiceSection"));QTest::qWait(260);ENSURE(win->property("voiceFold").toBool()==wasFolded);
    auto offer=QString("test~voice1.")+QString::fromLatin1(QByteArray(R"(["example.org",64738,4,"Lobby"])").toBase64(QByteArray::Base64UrlEncoding));
    ENSURE(desk.voice.offer(offer)["address"]=="example.org"&&desk.voice.offer("bad~voice1.!!").isEmpty());
    desk.voice.preview();desk.room.demo();
    ENSURE(QTest::qWaitFor([&]{return desk.room.messages().size()>=1&&desk.room.info()["members"].toList().size()==2;},3200));
    QTest::qWait(260);
    click(item("movieTab"));click(item("seatsTab"));
    ENSURE(item("seatD5")->isVisible());
    click(item("seatD5"));
    ENSURE(QTest::qWaitFor([&]{return desk.room.info()["seats"].toList()[22].toMap()["name"]=="我";},1500));
    ENSURE(item("playerVolume")->isEnabled()&&item("playerLibrary")->isVisible());
    auto balancedControls=[&]{
        auto center=[&](QString name){auto v=item(name);return v->mapToScene(v->boundingRect().center());};
        const auto play=center("togglePlay");
        return qAbs(center("playbackCard").x()-play.x())<=1 &&
            center("sourceChoice").x()<center("playerLibrary").x()&&center("playerLibrary").x()<play.x()&&
            center("playerVolume").x()>play.x()&&qAbs(center("playerVolume").y()-play.y())<=2;
    };
    ENSURE(balancedControls());
    click(item("playerTitle"));ENSURE(!app.activeModalWidget());
    desk.room.setLocalVolume(33);
    ENSURE(desk.room.timeline()["volume"].toInt()==33);
    click(item("playerLibrary"));ENSURE(win->property("mode")==0&&!lib->property("online").toBool()&&!lib->property("downloading").toBool());
    click(item("movieTab"));
    bool playing=desk.room.timeline()["playing"].toBool();
    click(item("togglePlay"));
    ENSURE(QTest::qWaitFor([&]{return desk.room.timeline()["playing"].toBool()!=playing;},1800));
    click(item("roomChatTab"));
    auto movieInput=item("movieMessage");click(movieInput);movieInput->setProperty("text","电影消息");
    QTest::keyClick(win,Qt::Key_Return);
    ENSURE(QTest::qWaitFor([&]{return desk.room.messages().last().toMap()["text"]=="电影消息";},1700));
    click(item("voiceTab"));ENSURE(win->property("mode")==3);
    // Right-click in the full window. A styled Menu can be open but only as wide as its padding.
    auto voiceMenu=[&](QString kind,int id,int count){
        auto row=item("voice"+kind+"Row"+QString::number(id));
        auto menu=win->findChild<QObject*>("voice"+kind+"Menu");
        if(!menu||!row->isVisible())return false;
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,row->mapToScene(row->boundingRect().center()).toPoint());
        if(!QTest::qWaitFor([&]{return menu->property("opened").toBool();},1300))return false;
        qInfo()<<"Voice menu"<<kind<<menu->property("count")<<menu->property("availableWidth");
        bool ok=menu->property("count").toInt()>=count&&menu->property("availableWidth").toReal()>=165;
        if(ok&&kind=="Member"){
            auto entry=item("voiceOpenPrivateChat");
            if(!entry->isVisible()||entry->width()<165)return false;
            click(entry);
            ok=desk.voice.info()["peer"].toInt()==id;
            desk.voice.privateChat(-1);
        }else QTest::keyClick(win,Qt::Key_Escape);
        return QTest::qWaitFor([&]{return !menu->property("visible").toBool();},1200)&&ok;
    };
    ENSURE(win->width()>780);
    ENSURE(voiceMenu("Channel",0,8));
    ENSURE(voiceMenu("Member",2,7));
    auto messageInput=item("voiceMessage");click(messageInput);messageInput->setProperty("text","draft");
    desk.voice.privateChat(2);QTest::qWait(80);ENSURE(messageInput->property("text").toString().isEmpty());
    messageInput->setProperty("text","messageInput");QTest::keyClick(win,Qt::Key_Return);QTest::qWait(100);
    ENSURE(!desk.voice.messages().isEmpty()&&desk.voice.messages().last().toMap()["body"]=="messageInput");
    desk.voice.privateChat(-1);QTest::qWait(90);ENSURE(messageInput->property("text")=="draft");
    click(item("gainInput"));ENSURE(!desk.voice.info()["mic"].toBool());
    click(item("gainOutput"));ENSURE(desk.voice.info()["deaf"].toBool());
    click(item("movieTab"));click(item("seatsTab"));
    ENSURE(item("sourceChoice")->property("count").toInt()==2);
    ENSURE(item("libraryTab")->isVisible());
    auto chosen=lib->property("chosen");
    click(item("libraryTab"));ENSURE(item("library")==lib&&lib->isVisible()&&lib->property("chosen")==chosen);
    click(item("movieTab"));ENSURE(item("libraryTab")->isVisible());
    auto chair=item("seatC3");ENSURE(chair->width()>0&&chair->height()>.5*chair->width());
    auto board=item("hallBoard");board->setProperty("editing",true);QTest::qWait(100);
    ENSURE(item("playbackCard")->y()>=board->y()+board->height());
    auto dragPoint=[&](QQuickItem *from,QPoint delta){
        auto start=from->mapToScene(from->boundingRect().center()).toPoint();
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,start);
        QTest::mouseMove(win,start+delta/2,20);QTest::mouseMove(win,start+delta,20);
        QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,start+delta);QTest::qWait(270);
    };
    dragPoint(item("moveCard2"),QPoint(-330,15));
    ENSURE(desk.preferenceText("layout/hall-order")=="21934");
    dragPoint(item("sizeCard2"),QPoint(0,24));
    ENSURE(desk.preferenceText("layout/hall-size-2").toInt()>170);
    QMetaObject::invokeMethod(board,"reset");
    ENSURE(board->property("order")=="19234");
    win->resize(795,560);QTest::qWait(320);ENSURE(board->property("single").toBool());
    ENSURE(balancedControls());
    auto lane=item("leftHallLane");auto bottom=item("playbackCard")->mapToScene({0,0});
    lane->setProperty("contentY",80);QTest::qWait(50);
    ENSURE(lane->property("contentY").toDouble()>0&&item("playbackCard")->mapToScene({0,0})==bottom);
    lane->setProperty("contentY",0);QTest::qWait(50);
    auto tabBottom=item("seatsTab")->mapToScene({0,item("seatsTab")->height()}).y();
    ENSURE(item("seatNumber5")->mapToScene({0,0}).y()>=tabBottom+8);
    win->resize(before);QTest::qWait(230);ENSURE(!board->property("single").toBool());
    click(item("settingsButton"));
    QQuickWindow *options=nullptr;
    for(auto window:app.allWindows())if(window->objectName()=="optionsWindow")options=qobject_cast<QQuickWindow*>(window);
    ENSURE(options&&options->isVisible());
    {
        auto mainWindow=win;win=options;
        QTest::qWait(180);
        click(item("preset3"));ENSURE(desk.themeColors()["base"]=="#a38aff");
        ENSURE(lib->property("accent").value<QColor>()==QColor(desk.themeColors()["accent"].toString()));
        click(item("customAccent"));ENSURE(item("accentCode")->isVisible());
        ENSURE(item("accentCode")->property("text")=="#12AB67");
        ENSURE(item("accentPlane")->width()>200&&item("accentHue")->width()>200);
        click(item("accentHue"));click(item("accentPlane"));
        ENSURE(item("accentCode")->property("text")!="#12AB67");
        click(item("accentCode"));QTest::keyClick(win,Qt::Key_A,Qt::ControlModifier);
        for(auto key:{Qt::Key_2,Qt::Key_D,Qt::Key_C,Qt::Key_4,Qt::Key_A,Qt::Key_A})QTest::keyClick(win,key);
        ENSURE(item("applyAccent")->isEnabled());
        if(app.arguments().contains("--snapshot")){QTest::qWait(160);win->grabWindow().save("custom-theme.png");}
        click(item("applyAccent"));ENSURE(desk.themeColors()["base"]=="#2dc4aa");
        const auto darkAccent=desk.themeColors()["accent"];
        desk.preference("light",true);ENSURE(desk.themeColors()["accent"]!=darkAccent);
        desk.preference("light",false);
        click(item("resetAccent"));ENSURE(desk.themeColors()["brand"]=="#5aa7ff");
        win=mainWindow;
    }
    {
        auto previous=win;win=options;
        for(int i:{0,1,2,3,5,6,7,4,12,13,11,8,9,10}){
#ifdef Q_OS_MACOS
            if(i==5)continue;
#endif
            bool subpage=i==4||i==5||i==9;
            auto tab=item((subpage?"settingsTab":"preference")+QString::number(i));
            ENSURE(tab->isVisible()&&tab->isEnabled());
            click(tab);
            ENSURE(options->property("page").toInt()==i);
            if(app.arguments().contains("--snapshot")){
                QTest::qWait(180);
                options->grabWindow().save(QString("settings-%1.png").arg(i));
            }
        }
        win=previous;
    }
    options->close();QTest::qWait(100);
    QMetaObject::invokeMethod(win,"connection");QTest::qWait(80);
    bool connectionOpen=false;
    auto invitation=desk.room.invitation();
    for(auto window:app.allWindows())if(window->objectName()=="connectionWindow"&&window->isVisible()){
        connectionOpen=true;
        auto previous=win;win=qobject_cast<QQuickWindow*>(window);
        click(item("switchRoom"));ENSURE(item("roomInvitation")->isVisible());
        item("roomInvitation")->setProperty("text",offer);click(item("joinVoice"));
        ENSURE(window->property("switching").toBool()&&desk.room.invitation()==invitation);
        if(app.arguments().contains("--snapshot"))win->grabWindow().save("joint-test.png");
        win=previous;window->close();
    }
    ENSURE(connectionOpen);
    QMetaObject::invokeMethod(win,"schedule");QTest::qWait(100);
    QQuickWindow *scheduleWindow=nullptr;
    for(auto w:app.allWindows())if(w->objectName()=="scheduleWindow"&&w->isVisible())scheduleWindow=qobject_cast<QQuickWindow*>(w);
    ENSURE(scheduleWindow);
    auto mainWindow=win;win=scheduleWindow;click(item("saveTime"));win=mainWindow;
    ENSURE(QTest::qWaitFor([&]{return desk.room.info()["utc"].toDouble()>0;},1300));
    ENSURE(item("scheduleBadge")->isVisible()&&item("scheduleBadge")->property("text").toString().contains(desk.room.info()["schedule"].toString()));
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("schedule-badge.png");
    for(auto size:{QSize(790,560),QSize(985,690),QSize(1440,940),before}){
        win->resize(size);QTest::qWait(330);
        auto close=item("windowButton2");
        ENSURE(close->mapToScene({close->width(),0}).x()<=win->width());
        ENSURE(item("scheduleBadge")->isVisible());
        if(app.arguments().contains("--snapshot"))win->grabWindow().save(QString("hall-%1.png").arg(size.width()));
    }
    desk.room.scheduleAt(0,0);
    ENSURE(QTest::qWaitFor([&]{return !item("scheduleBadge")->isVisible();},1300));
    ENSURE(desk.room.invitation()==invitation);
    click(item("openLogs"));bool logs=false;
    for(auto w:app.allWindows())if(w->objectName()=="logWindow"&&w->isVisible()){logs=true;w->close();}
    ENSURE(logs);
    bool imageChecked=false,statsChecked=false,sliderChecked=false;
    QTimer::singleShot(140,&app,[&]{
        auto d=qobject_cast<QDialog*>(app.activeModalWidget());if(!d)return;
        auto zoom=d->findChild<QPushButton*>("zoomIn");
        auto view=d->findChild<QScrollArea*>("imageViewport");
        if(zoom&&view){int before=view->widget()->width();zoom->click();imageChecked=view->widget()->width()>before;}
        d->reject();
    });
    extern bool pictureDialog(QImage,QString);
    ENSURE(!pictureDialog(QImage(":/icon64.png"),"观影房间")&&imageChecked);
    QTimer::singleShot(120,&app,[&]{
        if(auto d=qobject_cast<QDialog*>(app.activeModalWidget())){statsChecked=d->objectName()=="voiceDiagnostics";d->accept();}
    });
    desk.voice.options("stats");ENSURE(statsChecked);
    QTimer::singleShot(120,&app,[&]{
        auto d=qobject_cast<QDialog*>(app.activeModalWidget());if(!d)return;
        if(auto s=d->findChild<QSlider*>()){
            s->setValue(138);for(auto l:d->findChildren<QLabel*>())if(l->text().contains("138%"))sliderChecked=true;
        }
        d->accept();
    });
    desk.voice.memberVolume(2);ENSURE(sliderChecked);
    desk.room.leave();desk.voice.leave();QTest::qWait(280);
    emit desk.memberAlert(true,"成员一","观影房间");
    QTest::qWait(340);
    bool shown=false;
    for(auto w:app.allWindows())if(w->isVisible()&&w->width()==278&&w->height()==72)shown=true;
    ENSURE(shown);
    desk.room.demo(7);ENSURE(QTest::qWaitFor([&]{return desk.room.info()["members"].toList().size()==8;},4200));
    desk.room.leave();QTest::qWait(180);
    bool serverSaved=false;
    QTimer::singleShot(120,&app,[&]{
        auto d=qobject_cast<QDialog*>(app.activeModalWidget());
        if(!d){app.exit(23);return;}
        const auto edits=d->findChildren<QLineEdit*>(QString(),Qt::FindDirectChildrenOnly);
        if(edits.size()<4){d->reject();return;}
        for(auto edit:edits)if(edit->echoMode()==QLineEdit::Normal)edit->setText("local.example");
        if(app.arguments().contains("--snapshot"))d->grab().save("server-test.png");
        for(auto button:d->findChildren<QPushButton*>())if(button->text()=="保存"){serverSaved=true;button->click();return;}
        d->reject();
    });
    desk.shellOptions("addServer");
    ENSURE(serverSaved&&!desk.voice.profiles().isEmpty()&&!desk.voice.info()["busy"].toBool());
    QMetaObject::invokeMethod(win,"connection");QTest::qWait(100);
    bool syncFields=false;
    for(auto window:app.allWindows())if(window->objectName()=="connectionWindow"&&window->isVisible()){
        auto previous=win;win=qobject_cast<QQuickWindow*>(window);
        window->setProperty("join",false);
        ENSURE(item("roomMethod"));
        item("roomMethod")->setProperty("currentIndex",5);
        QTest::qWait(100);
        syncFields=item("syncHost")&&item("syncHost")->isVisible()&&!item("joinVoice")->isVisible();
        win=previous;window->close();
    }
    ENSURE(syncFields&&!desk.voice.online()&&!desk.room.connected());
    ENSURE(warnings.isEmpty());
    qInfo()<<"Beta 2.6 desktop interaction checks passed";
    qInfo()<<"Personal native tests passed";return 0;
}
