#include <QStyleHints>
#include "library.h"
#include "diary.h"
#include "organize.h"
#include "apm.h"
#include <random>
#include <source_location>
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
        Library index(dir+"/app","");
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
    {
        Library d(dir,"");
        if(app.arguments().contains("--feeds")){
            int count=0;bool done=false;
            QObject::connect(&d,&Library::resultsReady,[&](QVariantList v,QString msg,bool waiting){
                count=0;for(auto &r:v)if(r.toMap()["available"].toBool())++count;
                qInfo()<<msg<<count;done=!waiting;
            });
            d.request("lookup","Sintel",0);
            ENSURE(QTest::qWaitFor([&]{return done;},30000));ENSURE(count>0);return 0;
        }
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
        Library index(dir+"/index","");
        QSignalSpy scans(&index,&Library::scanned);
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
        Library web(dir+"/online","");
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
        auto journal=qobject_cast<Diary*>(web.diary());
        ENSURE(journal);
        const int webId=saved["id"].toInt();
        const auto today=QDate::currentDate();
        const auto date=today.toString(Qt::ISODate);
        web.markWeb(webId,2,1);web.markWeb(webId,2,2);
        ENSURE(journal->setWatchDone(date,webId,"S02E01",false));
        ENSURE(!journal->webDone(webId,20001)&&journal->webDone(webId,20002));
        web.markWeb(webId,2,1);
        const auto yesterday=today.addDays(-1);
        QSettings logs(dir+"/online/native.ini",QSettings::IniFormat);
        const auto path="diary/log/"+yesterday.toString("yyyy-MM");
        auto rows=logs.value(path).toList();
        rows<<QVariantMap{{"id",webId},{"day",yesterday.day()},{"web",true},{"ep","S02E01"},{"done",true}};
        logs.setValue(path,rows);
        ENSURE(journal->setWatchDone(date,webId,"S02E01",false));
        ENSURE(journal->webDone(webId,20001)&&journal->webDone(webId,20002));
        auto bk=QString(64,'b'),base=QString("https://www.bilibili.com/video/BVexample/");
        int bid=call({{"op","save"},{"title","赛博朋克：边缘行者"},{"category","动画"},{"url",base},{"key",bk}})["id"].toInt();
        ENSURE(bid<0&&bid!=webId);
        auto part=[&](int n){
            return QJsonObject{{"part",n},{"episode","S2E"+QString::number(n)},{"url",base+"?p="+QString::number(n)}};
        };
        QJsonObject batch{{"op","parts"},{"v",1},{"id",bid},{"key",bk},{"batch","00000000-0000-4000-8000-000000000001"},
            {"source","BVexample"},{"season",2},{"claimed",10},{"total",2},{"i",1},{"items",QJsonArray{part(2)}}};
        ENSURE(call(batch)["pending"].toBool()&&call(batch)["pending"].toBool());
        batch["i"]=0;batch["items"]=QJsonArray{part(1)};
        ENSURE(call(batch)["count"]==2);
        batch["total"]=1;batch["season"]=1;ENSURE(!call(batch)["ok"].toBool());
        batch["season"]=2;ENSURE(call(batch)["count"]==2);
        auto extraOne=part(1),extraTwo=part(2);
        extraOne["extra"]=true;extraTwo["extra"]=true;
        batch["items"]=QJsonArray{extraOne,extraTwo};ENSURE(call(batch)["count"]==2);
        QStringList pieces;
        for(const auto &v:web.property("homeRows").toList())if(v.toMap()["ident"].toInt()==bid)
            for(const auto &p:v.toMap()["parts"].toList())pieces<<p.toMap()["sourceId"].toString();
        const auto back=yesterday.toString(Qt::ISODate);
        ENSURE(pieces.size()==2&&!pieces[0].isEmpty()&&pieces[0]!=pieces[1]);
        ENSURE(journal->backdate(back,bid,"",pieces[0]).isEmpty()&&journal->backdate(back,bid,"",pieces[1]).isEmpty());
        ENSURE(!journal->backdate(back,bid,"",pieces[1]).isEmpty()&&!journal->backdate(back,bid,"","missing").isEmpty());
        ENSURE(journal->webDone(bid,0,pieces[0])&&journal->webDone(bid,0,pieces[1]));
        ENSURE(journal->setWatchDone(back,bid,"",false,pieces[1]));
        ENSURE(journal->webDone(bid,0,pieces[0])&&!journal->webDone(bid,0,pieces[1]));
        ENSURE(journal->removeWatch(back,bid,"",pieces[0])&&journal->removeWatch(back,bid,"",pieces[1]));
        batch["items"]=QJsonArray{part(1),part(2)};ENSURE(call(batch)["count"]==2);
        QJsonObject played{{"op","viewed"},{"key",bk},{"id",bid},{"url",base+"?p=2"},{"episode","S2E1"}};
        ENSURE(!call(played)["ok"].toBool());played["episode"]="S2E2";
        ENSURE(call(played)["ok"].toBool()&&journal->webDone(bid,20002));
        web.webPart(bid,base+"?p=2","undo");
        ENSURE(!journal->webDone(bid,20002)&&call(played)["ok"].toBool()&&!journal->webDone(bid,20002));
    }
    {
        Library web(dir+"/online","");web.scan();
        ENSURE(web.movies().size()==2);
        bool oldOk=false,partsOk=false;
        for(auto value:web.movies()){
            auto row=value.toMap();
            oldOk|=row["quality"]=="S02E01";
            partsOk|=row["parts"].toList().size()==2&&!row["parts"].toList().last().toMap()["watched"].toBool();
        }
        ENSURE(oldOk&&partsOk);
    }
    Desktop desk(dir);
    ENSURE(desk.setThemeColor("#12AB67",true)&&desk.setThemeColor("#5aa7ff",false));
    Library media(dir,"",&desk);ENSURE(desk.bindWorkspace(&media));media.activate(true);
    ENSURE(media.enabled()&&desk.installed("voice")&&desk.installed("sync"));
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
    QString err;
    auto m=parseFeed(R"(<rss><channel><item><title>a &amp; b</title><link>https://mikanani.me/Home/Episode/a</link><torrent><pubDate>2026-12-15</pubDate></torrent><enclosure url="https://mikanani.me/Download/01/example.torrent" length="123456"/></item></channel></rss>)",true,err);
    ENSURE(m.size()==1&&m.first().toMap()["available"].toBool());
    auto dm=parseFeed(R"(<rss><channel><item><title>test</title><link>http://share.dmhy.org/topics/view/a</link><enclosure url="magnet:?xt=urn:btih:0011223344556677889900112233445566778899&amp;dn=abc"/></item></channel></rss>)",false,err);
    ENSURE(dm.size()==1&&dm.first().toMap()["source"].toString().endsWith("8899"));
    ENSURE(parseFeed("<html>blocked</html>",false,err).isEmpty()&&!err.isEmpty());
    ENSURE(validSearchUrl("https://example.org/rss?q={q}"));
    ENSURE(!validSearchUrl("https://{q}.example.org/search")&&!validSearchUrl("file:///tmp/{q}"));
    ENSURE(!validSearchUrl("https://a:b@example.org/?q={q}")&&!validSearchUrl("https://example.org/rss"));
    auto sites=media.searchSites();ENSURE(sites.size()>=9);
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
    media.editSearchSites();
    auto saved=media.searchSites();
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
    ENSURE(win->size()==QSize(1240,810)&&!win->property("channelsFolded").toBool());
    const QSize before(1180,810);
    win->resize(before);
    ENSURE(QTest::qWaitFor([&]{return win->property("channelsFolded").toBool();},1000));
    auto content=win->findChild<QQuickItem*>("pageContent");
    auto sidebar=win->findChild<QQuickItem*>("channelSidebar");
    ENSURE(content&&sidebar&&win->property("channelsFolded").toBool());
    win->resize(1100,700);win->requestActivate();QTest::qWait(120);
    const auto area=content->width();
    QTest::keyClick(win,Qt::Key_B,Qt::ControlModifier);
    ENSURE(!sidebar->isVisible()&&content->width()==area);
    ENSURE(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
    QTest::qWait(260);
    QTest::keyClick(win,Qt::Key_B,Qt::ControlModifier);
    // In a narrow window the side bar lies over the page: it starts where the page starts and does not push it.
    auto over=[&]{return sidebar->isVisible()&&sidebar->width()>=200&&sidebar->mapToScene({0,0}).x()==content->mapToScene({0,0}).x()
        &&content->width()==area&&content->mapToScene({content->width(),0}).x()==win->width();};
    ENSURE(QTest::qWaitFor([&]{return !win->property("channelsFolded").toBool()&&over();},1500));
    if(qEnvironmentVariableIsSet("CINESYNC_DIARY_IMAGE"))win->grabWindow().save("rail-open.png");
    QTest::keyClick(win,Qt::Key_Escape);
    ENSURE(QTest::qWaitFor([&]{return win->property("channelsFolded").toBool()&&!sidebar->isVisible()&&content->width()==area;},1500));
    // A press beside it puts it away, too.
    QTest::keyClick(win,Qt::Key_B,Qt::ControlModifier);
    ENSURE(QTest::qWaitFor(over,1500));
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,QPoint(980,350));
    ENSURE(QTest::qWaitFor([&]{return win->property("channelsFolded").toBool()&&!sidebar->isVisible()&&content->width()==area;},1500));
    win->resize(1400,810);
    ENSURE(QTest::qWaitFor([&]{return content->x()>360;},1400));
    ENSURE(!win->property("narrowWindow").toBool());
    win->resize(1280,672);QTest::qWait(170);
    ENSURE(!win->findChild<QQuickItem*>("railModulesCaption")->isVisible());
    auto outputButton=win->findChild<QQuickItem*>("gainOutput");
    ENSURE(outputButton&&outputButton->mapToScene({0,outputButton->height()}).y()<=672);
    win->resize(before);QTest::qWait(60);ENSURE(win->property("channelsFolded").toBool());
    // The rest of this test drives the channel column at 1180 and 795 px.
    win->setProperty("autoFoldChannels",false);QTest::qWait(60);ENSURE(!win->property("channelsFolded").toBool());
    // Wait for the actual compact/full transition, including its final bounds.
    QMetaObject::invokeMethod(win,"resizePanel");
    ENSURE(QTest::qWaitFor([&]{return !win->property("viewChanging").toBool()&&win->width()<400;},900));
    ENSURE(win->width()<400);win->setHeight(610);win->setPosition(0,35);QTest::qWait(60);
    QMetaObject::invokeMethod(win,"resizePanel");
    ENSURE(QTest::qWaitFor([&]{return !win->property("viewChanging").toBool()&&win->width()>=790;},900));
    ENSURE(win->width()>=790&&win->height()==610&&win->y()==35);
    win->resize(before);QTest::qWait(70);
    auto click=[&](QQuickItem *target){QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,target->mapToScene(target->boundingRect().center()).toPoint());QTest::qWait(90);};
    auto item=[&](const QString &name,std::source_location at=std::source_location::current()){
        QList<QQuickItem*> stack{win->contentItem()};
        while(!stack.isEmpty()){
            auto v=stack.takeLast();if(v->objectName()==name)return v;stack+=v->childItems();
        }
        qFatal("Missing %s, line %u",qPrintable(name),at.line());
    };
    auto find=[&](const QString &name)->QQuickItem*{
        QList<QQuickItem*> stack{win->contentItem()};
        while(!stack.isEmpty()){
            auto v=stack.takeLast();if(v->objectName()==name)return v;stack+=v->childItems();
        }
        return nullptr;
    };
    // The 影厅 strip entry toggles its panel, so only click it when the seats are not showing.
    auto openHall=[&]{
        auto seat=find("seatD5");
        if(!seat||!seat->isVisible()){click(item("seatsTab"));QTest::qWait(120);}
    };
    ENSURE(!desk.setKey(0,Qt::Key_A,0));
    ENSURE(desk.setKey(0,Qt::Key_Up,Qt::AltModifier));
    ENSURE(desk.setKey(0,Qt::Key_F9,Qt::ControlModifier));
    ENSURE(!desk.setKey(1,Qt::Key_F9,Qt::ControlModifier));
    ENSURE(desk.setKey(0,0,0));
    ENSURE(!win->property("libraryOpen").toBool()&&!win->findChild<QQuickItem*>("library"));
    // The workspace card is loaded from its DLL resources, independently of
    // the full library page. Removing it must not clear the active workspace.
    ENSURE(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
    ENSURE(QTest::qWaitFor([&]{return find("libraryModuleCard")&&find("libraryModuleCard")->isVisible();},1500));
    auto setCard=[&](bool show){
        return QMetaObject::invokeMethod(win,"setHomeCard",Q_ARG(QVariant,QVariant("addon:library")),Q_ARG(QVariant,QVariant(show)));
    };
    QPointer<QQuickItem> previousCard=find("libraryModuleCard");
    ENSURE(previousCard->property("provider").value<QObject*>()==&media);
    ENSURE(setCard(false));
    ENSURE(QTest::qWaitFor([&]{return !previousCard&&!find("homeCell-addon:library");},1200));
    ENSURE(desk.workspace()==&media&&item("libraryTab")->isVisible()&&!find("homeButton-addon:library"));
    ENSURE(setCard(true));
    ENSURE(QTest::qWaitFor([&]{return find("libraryModuleCard")&&find("libraryModuleCard")->width()>0;},1200));
    ENSURE(!win->property("libraryOpen").toBool()&&!find("library"));
    qInfo()<<"PASS workspace home card unmount and restore";
    // Reading the sidebar must not create a workspace view. A fresh scan
    // appears as an active task and the icon goes away once scanning ends.
    auto railLight=item("activity-@0");
    ENSURE(QTest::qWaitFor([&]{return !railLight->isVisible();},5000));
    ENSURE(item("railModulesCaption")->isVisible()&&!find("moduleDivider"));
    QSettings testSources(dir+"/native.ini",QSettings::IniFormat);
    const auto priorRoots=testSources.value("roots");
    testSources.setValue("roots",QStringList{dir+"/Mixed"});
    testSources.sync();
    media.scan();
    if(priorRoots.isValid())testSources.setValue("roots",priorRoots);
    else testSources.remove("roots");
    testSources.sync();
    auto shortcut=item("libraryTab");
    ENSURE(shortcut->isVisible()&&shortcut->property("tip").toString().contains("扫描"));
    ENSURE(!win->property("libraryOpen").toBool());
    click(shortcut);
    ENSURE(win->property("mode").toInt()==0);QTest::qWait(360);
    auto lib=item("library");ENSURE(lib&&warnings.isEmpty());
    // Exercise the watch actions and schedule editor through the actual lazy-loaded page and popup.
    {
        const auto now=QDateTime::currentDateTime();
        const auto path="diary/log/"+now.toString("yyyy-MM");
        testSources.setValue(path,QVariantList{QVariantMap{{"id",93421},{"day",now.date().day()},
            {"work","Fixture"},{"group","diary-ui"},{"ep","S01E03"},{"pos",600},{"dur",1250},{"at",now.toSecsSinceEpoch()}}});
        testSources.sync();
        click(item("calendarTab"));QTest::qWait(180);
        ENSURE(item("calendarPage")->isVisible());
        const auto today=now.toString("yyyy-MM-dd");
        auto first=[&]{return testSources.value(path).toList().first().toMap();};
        ENSURE(item("calendarDay"+QString::number(now.date().day()))->isVisible()&&!find("watchRow"));
        click(item("calendarDay"+QString::number(now.date().day())));QTest::qWait(380);
        ENSURE(item("calendarPage")->property("picked")==today);
        auto entry=[&]{return item("watchRow")->property("entry").toMap();};
        ENSURE(entry()["title"]=="Fixture"&&entry()["mark"]=="half"&&entry()["label"]=="第 3 集");
        // The three dots and the right button open the same menu.
        auto choose=[&](const QString &what,bool right=false){
            if(right)QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,item("watchRow")->mapToScene({16,40}).toPoint());
            else click(item("watchMore"));
            QTest::qWait(260);click(item(what));QTest::qWait(260);
        };
        if(qEnvironmentVariableIsSet("CINESYNC_DIARY_IMAGE"))win->grabWindow().save("diary-partial.png");
        choose("watchDone");
        ENSURE(entry()["mark"]=="done"&&first()["pos"].toInt()==600);
        choose("watchOpen",true);
        ENSURE(entry()["mark"]=="half");
        choose("deleteWatch",true);
        ENSURE(!find("watchRow")&&item("undoWatch")->isVisible());
        click(item("undoWatch"));QTest::qWait(60);
        ENSURE(item("watchRow")->isVisible()&&first()["pos"].toInt()==600);
        // Escape puts the day away, the other spans hold the same record.
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(60);
        ENSURE(item("calendarPage")->property("picked").toString().isEmpty()&&!find("watchRow"));
        for(const auto &[span,view]:{std::pair{"year","yearView"},{"season","seasonView"},{"week","weekView"}}){
            QMetaObject::invokeMethod(item("calendarPage"),"show",Q_ARG(QVariant,QString(span)),Q_ARG(QVariant,now));QTest::qWait(120);
            ENSURE(item(view)->isVisible());
        }
        ENSURE(entry()["title"]=="Fixture");
        // A diary click selects the exact episode without initiating playback.
        lib->setProperty("rows",QVariantList{QVariantMap{{"ident",93421},{"title","Fixture"},
            {"groupId","diary-ui"},{"filename","Fixture - 03 [1080P].mkv"},{"customEpisode",true},{"ep","S01E03"}}});
        QTest::qWait(60);
        item("watchRow")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(160);
        ENSURE(lib->property("chosen")=="diary-ui"&&lib->property("selectedId").toInt()==93421);
        // Leaving the work comes back to the calendar.
        QMetaObject::invokeMethod(lib,"leaveWork");QTest::qWait(120);
        ENSURE(item("calendarPage")->isVisible());
        choose("deleteWatch");
        ENSURE(item("undoWatch")->isVisible());
        ENSURE(QTest::qWaitFor([&]{return testSources.value(path).toList().isEmpty();},7200));
        testSources.remove(path);
    }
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
    emit media.resultsReady(releases,"蜜柑计划 2   ·   动漫花园 28   ·   Nyaa 28",false);QTest::qWait(360);
    auto searchView=item("resourceSearch");
    ENSURE(searchView->property("workCount").toInt()==3&&!searchView->property("opened").toBool()&&item("found2")->isVisible());
    // The first work of the wall opens its own page with everything found of it.
    click(item("found0"));QTest::qWait(400);
    ENSURE(searchView->property("opened").toBool()&&searchView->property("matches").toInt()==28);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("search113.png");
    auto releasesShown=[&]{return item("releaseCount")->property("text").toString().toInt();};
    const auto allReleases=releasesShown();
    click(item("releaseEpisode26"));ENSURE(item("releaseEpisode26")->property("checked").toBool()&&releasesShown()>0&&releasesShown()<allReleases);
    win->resize(795,560);QTest::qWait(220);
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("search113-small.png");
    win->resize(before);QTest::qWait(70);
    // Escape comes back to the wall of what was found, then the four pages can be picked again.
    QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(420);
    ENSURE(!searchView->property("opened").toBool()&&item("found0")->isVisible());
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
    // One click plays the episode.
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,point);QTest::qWait(80);
    ENSURE(lib->property("selectedId").toInt()==5);
    ENSURE(localPlay.size()==1&&localPlay[0][0]=="play"&&localPlay[0][1]==5);
    // The page of a work fits a small window, its play key and episodes stay inside.
    win->resize(795,560);QTest::qWait(300);
    for(const auto name:{"workDetail","playSelection","episodeLine"}){
        auto part=item(name);const auto left=part->mapToScene({0,0}).x();
        ENSURE(part->isVisible()&&part->width()>0&&left>=0&&left+part->width()<=win->width()+.5);
    }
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
    lib->setProperty("rows",rows);lib->setProperty("home",true);choose("");QTest::qWait(250);
    // Pulls the thin bar at the right edge of a list from its top to its end.
    auto drag=[&](const QString &name){
        auto list=item(name);QQuickItem *bar=nullptr;
        for(auto child:list->childItems())if(child->inherits("QQuickScrollBar")&&child->property("orientation").toInt()==Qt::Vertical)bar=child;
        if(!list->isVisible()||!bar)return false;
        const auto thumb=bar->height()*bar->property("size").toReal();
        const auto start=bar->mapToScene({bar->width()/2,thumb/2}).toPoint(),end=bar->mapToScene({bar->width()/2,bar->height()-2}).toPoint();
        if(thumb>=bar->height()||start.x()>=win->width())return false;
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,start);
        QTest::mouseMove(win,(start+end)/2,30);QTest::mouseMove(win,end,30);QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,end);
        QTest::qWait(70);return bar->property("position").toReal()+bar->property("size").toReal()>.7;
    };
    ENSURE(drag("libraryWall"));
    click(item("openDownloads"));auto download=item("downloadsPage"),downloadList=item("downloadList");
    QQmlComponent queueSource(&engine);
    queueSource.setData("import QtQml\nQtObject{property var rows:[];property var totals:({});property var curve:[];function watch(on){}signal ticked();signal undone(bool open);signal folderPicked(string path)}",QUrl("qrc:/queue.qml"));
    std::unique_ptr<QObject> queue(queueSource.create());ENSURE(queue);
    auto jobs=[&](double fraction){
        QVariantList list;
        for(int i=1;i<=60;++i)list<<QVariantMap{{"id",i},{"name","[Test] Movie "+QString::number(i)+" [1080P].mkv"},{"state","queue"},{"note",""},{"warn",""},
            {"size",1000000},{"received",int(1000000*fraction)},{"fraction",fraction},{"identity",QString::number(i)},{"site",""},{"place",i-1},{"movable",true}};
        return list;
    };
    queue->setProperty("rows",jobs(.3));
    auto realQueue=download->property("desk");
    ENSURE(download->setProperty("desk",QVariant::fromValue(queue.get())));QTest::qWait(180);ENSURE(drag("downloadList"));
    // New figures of the same tasks leave the list where it is.
    const auto held=downloadList->property("contentY").toReal();ENSURE(held>100);
    queue->setProperty("rows",jobs(.4));QTest::qWait(80);ENSURE(downloadList->property("contentY").toReal()==held);
    ENSURE(download->setProperty("desk",realQueue));QTest::qWait(80);
    win->setProperty("mode",3);QTest::qWait(80);win->setProperty("mode",2);QTest::qWait(80);
    ENSURE(warnings.isEmpty());
    // Drive the same delegates used by the frameless desktop in a disposable session.
    ENSURE(win->flags().testFlag(Qt::FramelessWindowHint));
    ENSURE(item("channelCards")->isVisible());
    click(item("channelDirectory"));QTest::qWait(120);
    ENSURE(item("voiceSection")->isVisible());
    auto wasFolded=win->property("voiceFold").toBool();
    click(item("voiceSection"));ENSURE(win->property("voiceFold").toBool()!=wasFolded);
    click(item("voiceSection"));QTest::qWait(260);ENSURE(win->property("voiceFold").toBool()==wasFolded);
    auto offer=QString("test~voice1.")+QString::fromLatin1(QByteArray(R"(["example.org",64738,4,"Lobby"])").toBase64(QByteArray::Base64UrlEncoding));
    ENSURE(desk.voice.offer(offer)["address"]=="example.org"&&desk.voice.offer("bad~voice1.!!").isEmpty());
    desk.voice.preview();desk.room.demo();
    ENSURE(QTest::qWaitFor([&]{return desk.room.messages().size()>=1&&desk.room.info()["members"].toList().size()==2;},3200));
    QTest::qWait(260);
    auto *alerts=item("alertBar");
    ENSURE(alerts);
    auto alertIcon=[&]{
        return alerts->property("issue").value<QJSValue>().property("icon").toString();
    };
    alerts->setProperty("micOk",false);
    ENSURE(alertIcon()=="mic");
    alerts->setProperty("sawPlayer",true);alerts->setProperty("players",0);
    ENSURE(alertIcon()=="play");
    alerts->setProperty("micOk",true);alerts->setProperty("sawPlayer",false);
    {
        // Disconnect the selected browser on a private ephemeral loopback port.
        desk.web.listen(0);ENSURE(desk.web.enabled());
        QWebSocket fixture("chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
        fixture.open(QUrl("ws://127.0.0.1:"+QString::number(desk.web.listenPort())));
        ENSURE(QTest::qWaitFor([&]{return desk.web.linked();},1500));
        desk.web.selectBrowser(true);ENSURE(desk.web.selected());
        fixture.close();
        ENSURE(QTest::qWaitFor([&]{return desk.web.interrupted()&&alertIcon()=="browser";},1500));
        ENSURE(!desk.web.selected()&&!desk.web.linked());
        fixture.open(QUrl("ws://127.0.0.1:"+QString::number(desk.web.listenPort())));
        ENSURE(QTest::qWaitFor([&]{return desk.web.linked()&&!desk.web.interrupted()&&alertIcon()!="browser";},1500));
        desk.web.selectBrowser(true);
        fixture.close();
        ENSURE(QTest::qWaitFor([&]{return desk.web.interrupted();},1500));
        desk.web.selectBrowser(false);ENSURE(!desk.web.interrupted()&&alertIcon()!="browser");
        desk.web.enable(false);
    }
    // A click on the entry of the page already shown folds the channel column.
    if(win->property("mode")!=2)click(item("movieTab"));
    openHall();
    ENSURE(item("seatD5")->isVisible());
    click(item("seatD5"));
    ENSURE(QTest::qWaitFor([&]{return desk.room.info()["seats"].toList()[22].toMap()["name"]=="我";},1500));
    ENSURE(item("playerVolume")->isEnabled());
    auto balancedControls=[&]{
        auto center=[&](QString name){auto v=item(name);return v->mapToScene(v->boundingRect().center());};
        const auto play=center("togglePlay");
        return qAbs(center("playbackCard").x()-play.x())<=1 &&
            center("sourceChoice").x()<play.x()&&
            center("playerVolume").x()>play.x()&&qAbs(center("playerVolume").y()-play.y())<=2;
    };
    ENSURE(balancedControls());
    click(item("playerTitle"));ENSURE(!app.activeModalWidget());
    click(item("playerLibrary"));
    desk.room.setLocalVolume(33);
    ENSURE(desk.room.timeline()["volume"].toInt()==33);ENSURE(win->property("mode")==0&&!lib->property("online").toBool()&&!lib->property("downloading").toBool());
    click(item("movieTab"));
    bool playing=desk.room.timeline()["playing"].toBool();
    click(item("togglePlay"));
    ENSURE(QTest::qWaitFor([&]{return desk.room.timeline()["playing"].toBool()!=playing;},1800));
    click(item("roomChatTab"));
    auto movieInput=item("movieMessage");click(movieInput);movieInput->setProperty("text","电影消息");
    QTest::keyClick(win,Qt::Key_Return);
    ENSURE(QTest::qWaitFor([&]{return desk.room.messages().last().toMap()["text"]=="电影消息";},1700));
    click(item("voiceTab"));ENSURE(win->property("mode")==3);
    auto wave=item("speakerWave2");
    ENSURE(wave->isVisible());
    emit desk.voice.speakerLevel(2,23);
    emit desk.voice.speakerLevel(2,78);
    auto envelope=wave->property("levels").value<QJSValue>().toVariant().toList();
    ENSURE(envelope.size()==5&&envelope[3]==23&&envelope[4]==78);
    QTest::qWait(190);
    ENSURE(wave->property("levels").value<QJSValue>().toVariant().toList().last()==0);
    // Right-click in the full window. A styled Menu can be open but only as wide as its padding.
    auto voiceMenu=[&](QString kind,int id,int count){
        auto row=item("voice"+kind+"Row"+QString::number(id));
        if(!row->isVisible())return false;
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,row->mapToScene(row->boundingRect().center()).toPoint());
        // The menu is built by its first opening.
        QObject *menu=nullptr;
        if(!QTest::qWaitFor([&]{return (menu=win->findChild<QObject*>("voice"+kind+"Menu"))!=nullptr;},1300))return false;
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
    click(item("movieTab"));openHall();
    ENSURE(item("sourceChoice")->property("count").toInt()==2);
    ENSURE(item("libraryTab")->isVisible());
    auto chosen=lib->property("chosen");
    click(item("libraryTab"));ENSURE(item("library")==lib&&lib->isVisible()&&lib->property("chosen")==chosen);
    click(item("movieTab"));ENSURE(item("libraryTab")->isVisible());
    QTest::mouseMove(win,QPoint(14,4)); // keep hover tooltips out of the shortcut context
    win->requestActivate();QTest::qWait(420);
    auto navigateKey=[&](Qt::Key key,int page){
        QTest::keyClick(win,key,Qt::ControlModifier);
        QTest::qWait(260);
        return win->property("mode").toInt()==page;
    };
    ENSURE(navigateKey(Qt::Key_1,4));
    ENSURE(navigateKey(Qt::Key_2,3));
    ENSURE(navigateKey(Qt::Key_4,0));
    ENSURE(navigateKey(Qt::Key_F,0));
    // The search of the list in the side bar is the one in sight.
    ENSURE(item("librarySideQuery")->isVisible()&&QTest::qWaitFor([&]{return item("librarySideQuery")->hasActiveFocus();},600));
    ENSURE(navigateKey(Qt::Key_3,2));
    win->setProperty("autoFoldChannels",true);
    for(auto size:{QSize(1280,672),QSize(1024,640)}){
        win->resize(size);QTest::qWait(370);
        ENSURE(win->property("channelsShown").toBool()==(size.width()>=1200));
        auto card=item("playbackCard");
        ENSURE(card&&card->isVisible()&&card->width()>280&&card->mapToScene(QPointF(0,card->height())).y()<=size.height());
        if(app.arguments().contains("--snapshot"))win->grabWindow().save(QString("room-%1.png").arg(size.width()));
    }
    win->setProperty("autoFoldChannels",false);win->resize(before);QTest::qWait(360);
    auto chair=item("seatC3");ENSURE(chair->width()>0&&chair->height()>.5*chair->width());
    auto stage=item("roomStage");
    ENSURE(item("playbackCard")->y()>=stage->y()+stage->height());
    auto dragPoint=[&](QQuickItem *from,QPoint delta){
        auto start=from->mapToScene(from->boundingRect().center()).toPoint();
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,start);
        QTest::mouseMove(win,start+delta/2,20);QTest::mouseMove(win,start+delta,20);
        QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,start+delta);QTest::qWait(270);
    };
    // Right strip: clicking the open entry closes the panel and the chat takes its room.
    auto chatCard=item("roomChatCard");
    // The spring may still be settling from the earlier window resize.
    auto settled=[&]{return qAbs(chatCard->width()-stage->property("mainWidth").toReal())<=1;};
    ENSURE(QTest::qWaitFor(settled,850));
    const auto withPanel=chatCard->width();
    click(item("seatsTab"));QTest::qWait(320);
    ENSURE(desk.setting("hallMembersFold")&&!find("roomPanel")->isVisible()&&chatCard->width()>withPanel);
    click(item("timeTab"));ENSURE(QTest::qWaitFor(settled,850));
    ENSURE(!desk.setting("hallMembersFold")&&item("roomPanel")->isVisible()&&qAbs(chatCard->width()-withPanel)<=1);
    openHall();ENSURE(item("seatD5")->isVisible());
    dragPoint(item("hallDivider"),QPoint(-30,0));
    ENSURE(!desk.preferenceText("layout/hall-v4-width").isEmpty());
    // Narrow: the open panel takes the chat's place; closing it brings the chat back.
    win->resize(795,560);QTest::qWait(320);
    ENSURE(stage->property("narrow").toBool()&&item("roomPanel")->isVisible()&&!chatCard->isVisible());
    ENSURE(balancedControls());
    click(item("seatsTab"));QTest::qWait(320);ENSURE(chatCard->isVisible()&&chatCard->width()>200);
    win->resize(before);QTest::qWait(230);ENSURE(!stage->property("narrow").toBool());
    openHall();
    click(item("settingsButton"));
    // The full window shows settings as a page over the current one.
    auto options=item("optionsPage");
    ENSURE(options->isVisible()&&win->property("settingsShown").toBool()&&item("settingsButton")->property("selected").toBool());
    {
        QTest::qWait(200);
        auto query=item("settingsSearch");
        ENSURE(query);
        query->forceActiveFocus();query->setProperty("text","海报设置");
        QTest::qWait(160);QTest::keyClick(win,Qt::Key_Return);
        ENSURE(QTest::qWaitFor([&]{
            auto area=item("settingsContent"),marker=item("settingsHighlight");
            if(!area||!marker||options->property("page").toInt()!=12||marker->height()<=0)return false;
            const auto top=marker->y()-area->property("contentY").toReal();
            return top>=0&&top+marker->height()<=area->height()+1;
        },1500));
        if(app.arguments().contains("--snapshot"))win->grabWindow().save("poster-setting.png");
        ENSURE(QMetaObject::invokeMethod(options,"go",Q_ARG(QVariant,QVariant(0))));
    }
    // Brings a control into sight like a person who scrolls, then presses it.
    // Both colours have a block of their own, only one of them shows this name.
    auto press=[&](const QString &name){
        QQuickItem *target=nullptr;auto area=item("settingsContent");
        for(QList<QQuickItem*> stack{win->contentItem()};!target&&!stack.isEmpty();){
            auto v=stack.takeLast();
            if(v->isVisible()){if(v->objectName()==name)target=v;stack+=v->childItems();}
        }
        if(!target)qFatal("Not in sight: %s",qPrintable(name));
        const auto y=target->mapToItem(area,QPointF()).y();
        if(y<0||y+target->height()>area->height())
            area->setProperty("contentY",qBound(0.,area->property("contentY").toReal()+y-area->height()/3,qMax(0.,area->property("contentHeight").toReal()-area->height())));
        click(target);
    };
    {
        QTest::qWait(180);
        win->resize(1340,1020);QTest::qWait(200);
        // Light or dark stands on the first level, the colours one level deeper.
        auto shade=[&](int n){
            QMetaObject::invokeMethod(options,"go",Q_ARG(QVariant,QVariant(0)));QTest::qWait(120);
            for(auto part:item("colorMode")->childItems())if(part->objectName()=="segment"+QString::number(n)){click(part);return true;}
            return false;
        };
        auto colours=[&]{QMetaObject::invokeMethod(options,"go",Q_ARG(QVariant,QVariant(14)));QTest::qWait(120);};
        click(item("settingsDoor14"));ENSURE(options->property("page").toInt()==14&&item("interfacePalette")->isVisible());
        // The entry of the group leads back to its first level.
        click(item("preference0"));ENSURE(options->property("page").toInt()==0&&item("colorMode")->isVisible());
        colours();
        if(app.arguments().contains("--snapshot"))win->grabWindow().save("custom-before.png");
        ENSURE(item("preset6")->isVisible());
        press("preset6");ENSURE(desk.themeColors()["base"]=="#a38aff");
        ENSURE(lib->property("accent").value<QColor>()==QColor(desk.themeColors()["accent"].toString()));
        ENSURE(item("accentCode")->isVisible());
        ENSURE(item("accentCode")->property("text")=="#A38AFF");
        press("customAccent");
        ENSURE(item("accentPlane")->width()>200&&item("accentHue")->width()>200);
        press("accentHue");press("accentPlane");
        ENSURE(item("accentCode")->property("text")!="#A38AFF");
        press("accentCode");QTest::keyClick(win,Qt::Key_A,Qt::ControlModifier);
        for(auto key:{Qt::Key_2,Qt::Key_D,Qt::Key_C,Qt::Key_4,Qt::Key_A,Qt::Key_A})QTest::keyClick(win,key);
        ENSURE(item("applyAccent")->isEnabled());
        if(app.arguments().contains("--snapshot")){QTest::qWait(160);win->grabWindow().save("custom-theme.png");}
        press("applyAccent");ENSURE(desk.themeColors()["base"]=="#2dc4aa");
        const auto darkAccent=desk.themeColors()["accent"];
        ENSURE(shade(1)&&desk.light()&&desk.themeColors()["base"]=="#2dc4aa");
        ENSURE(desk.themeColors()["accent"]!=darkAccent);
        ENSURE(shade(0)&&!desk.light()&&desk.themeColors()["base"]=="#2dc4aa");
        colours();press("ownSurface");ENSURE(desk.themeColors()["scheme"]==2);
        press("surfacePreset1");ENSURE(desk.themeColors()["bg"]=="#102923");
        // The colour in use, a colour being tried included.
        auto ground=[&]{return QColor(item("surfaceCode")->property("text").toString());};
        ENSURE(ground()==QColor("#102923"));
        ENSURE(lib->property("panel").value<QColor>()==QColor(desk.themeColors()["card"].toString()));
        const auto plane=item("surfacePlane");
        const auto pos=plane->mapToScene(plane->boundingRect().center()).toPoint();
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,pos);QTest::qWait(50);
        ENSURE(ground()!=QColor("#102923")&&desk.themeColors()["bg"]=="#102923");
        QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,pos);QTest::qWait(50);
        ENSURE(ground()==QColor(desk.themeColors()["bg"].toString())&&ground()!=QColor("#102923"));
        press("surfacePreset1");
        if(app.arguments().contains("--snapshot")){QTest::qWait(160);win->grabWindow().save("custom-surface.png");}
        press("cancelSurface");ENSURE(desk.themeColors()["bg"]=="#18283b");
        press("surfacePreset6");ENSURE(desk.light()&&ground()==QColor("#efeaf8"));
        // Switched off and on again the own colour is still there.
        press("ownSurface");ENSURE(desk.themeColors()["scheme"]!=2);
        press("ownSurface");ENSURE(desk.themeColors()["scheme"]==2&&ground()==QColor("#efeaf8"));
        win->resize(795,560);QTest::qWait(210);
        ENSURE(item("surfacePreset7")->isVisible()&&item("surfacePreset7")->mapToScene(QPointF()).x()+item("surfacePreset7")->width()<win->width());
        ENSURE(item("surfaceCode")->mapToScene(QPointF()).x()+item("surfaceCode")->width()<win->width());
        if(app.arguments().contains("--snapshot"))win->grabWindow().save("custom-narrow.png");
        click(item("resetColors"));ENSURE(desk.themeColors()["brand"]=="#5aa7ff"&&!desk.light());
        QMetaObject::invokeMethod(options,"go",Q_ARG(QVariant,QVariant(0)));
        win->resize(before);QTest::qWait(180);
    }
    {
        for(int i:{0,14,0,15,1,2,16,2,17,2,18,3,19,3,5,6,20,7,21,7,4,12,13,11,22,8,23,8,9,10}){
#ifdef Q_OS_MACOS
            if(i==5)continue;
#endif
            const bool second=QList<int>{14,15,16,17,18,19,5,20,21,4,22,23,9}.contains(i);
            if(!second&&options->property("page").toInt()!=i&&item("preference"+QString::number(i))->property("checked").toBool())click(item(i%2?"settingsBack":"preference"+QString::number(i)));
            if(options->property("page").toInt()==i)continue;
            auto tab=item((second?"settingsDoor":"preference")+QString::number(i));
            // Installing and updating modules needs their manager, which this program does not have.
            if(i==22){ENSURE(!tab->isVisible());continue;}
            ENSURE(tab->isVisible()&&tab->isEnabled());
            // A long page has its doors below its edge.
            if(second)press("settingsDoor"+QString::number(i));else click(tab);
            ENSURE(options->property("page").toInt()==i);
            if(app.arguments().contains("--snapshot")){
                QTest::qWait(180);
                win->grabWindow().save(QString("settings-%1.png").arg(i));
            }
        }
    }
    click(item("settingsButton"));
    ENSURE(QTest::qWaitFor([&]{return !options->isVisible();},900)&&!win->property("settingsShown").toBool()&&win->property("mode").toInt()==2);
    QMetaObject::invokeMethod(win,"connection",Q_ARG(QVariant,QVariant(false)));QTest::qWait(80);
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
    click(item("playOptionsButton"));click(item("openLogs"));bool logs=false;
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
    ENSURE(!pictureDialog(QImage(":/icon64.png"),"影厅")&&imageChecked);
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
    desk.voice.memberVolume(2);
    ENSURE(!sliderChecked&&QTest::qWaitFor([&]{return sliderChecked;},2000));
    desk.room.leave();desk.voice.leave();QTest::qWait(280);
    emit desk.memberAlert(true,"成员一","影厅");
    QTest::qWait(340);
    bool shown=false;
    for(auto w:app.allWindows())if(w->isVisible()&&w->width()==278&&w->height()==72)shown=true;
    ENSURE(shown);
    desk.room.demo(7);ENSURE(QTest::qWaitFor([&]{return desk.room.info()["members"].toList().size()==8;},4200));
    desk.room.leave();QTest::qWait(180);
    {
        // Give control to another real room client and then disconnect it.
        // A manual transfer is silent. Only a departure should show the alert.
        desk.room.host("Host","127.0.0.1",0);
        ENSURE(QTest::qWaitFor([&]{return desk.room.leading();},2500));
        Room guest;
        guest.join("临时主控",desk.room.invitation());
        ENSURE(QTest::qWaitFor([&]{return guest.online()&&desk.room.info()["members"].toList().size()==2;},2500));
        desk.room.give(guest.myId());
        ENSURE(QTest::qWaitFor([&]{return guest.leading()&&!desk.room.leading();},2500));
        ENSURE(alerts->property("handover").toString().isEmpty());
        guest.leave();
        ENSURE(QTest::qWaitFor([&]{return desk.room.leading()&&alertIcon()=="info"
            &&alerts->property("handover").toString().contains("临时主控");},2500));
        if(app.arguments().contains("--snapshot")){
            QTest::qWait(220);
            win->grabWindow().save("room-handover.png");
        }
        desk.room.leave();
        ENSURE(QTest::qWaitFor([&]{return alerts->property("handover").toString().isEmpty();},1000));
    }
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
    ENSURE(!serverSaved&&QTest::qWaitFor([&]{return serverSaved;},2000));
    ENSURE(!desk.voice.profiles().isEmpty()&&!desk.voice.info()["busy"].toBool());
    QMetaObject::invokeMethod(win,"connection",Q_ARG(QVariant,QVariant(false)));QTest::qWait(100);
    ENSURE(item("roomLobby")&&item("roomLobby")->isVisible());
    ENSURE(item("roomInvitation")->isVisible()&&item("roomMethod")->isVisible());
    for(auto window:app.allWindows())ENSURE(window->objectName()!="connectionWindow"||!window->isVisible());
    click(item("roomAdvanced"));
    ENSURE(item("roomMethod")->isVisible());
    item("roomMethod")->setProperty("currentIndex",4);
    QTest::qWait(100);
    auto offersSyncServers=[&]{
        auto selector=item("syncServer");
        const auto entries=selector->property("entries").toList();
        QStringList keys;
        for(const auto &entry:entries)keys<<entry.toMap().value("key").toString();
        return selector->isVisible()&&keys.size()>=3&&keys.contains("other")&&keys.contains("add")
            &&!keys.first().isEmpty()&&!item("joinVoice")->isVisible();
    };
    ENSURE(offersSyncServers());
    QMetaObject::invokeMethod(win,"resizePanel");
    ENSURE(QTest::qWaitFor([&]{return !win->property("viewChanging").toBool()&&win->width()<400;},1200));
    QMetaObject::invokeMethod(win,"connection",Q_ARG(QVariant,QVariant(false)));QTest::qWait(100);
    bool syncFields=false;
    for(auto window:app.allWindows())if(window->objectName()=="connectionWindow"&&window->isVisible()){
        auto previous=win;win=qobject_cast<QQuickWindow*>(window);
        window->setProperty("join",false);
        ENSURE(item("roomMethod"));
        item("roomMethod")->setProperty("currentIndex",4);
        QTest::qWait(100);
        syncFields=offersSyncServers();
        win=previous;window->close();
    }
    ENSURE(syncFields&&!desk.voice.online()&&!desk.room.connected());
    QMetaObject::invokeMethod(win,"resizePanel");
    ENSURE(QTest::qWaitFor([&]{return !win->property("viewChanging").toBool()&&win->width()>=790;},1200));
    // Force the idle timer's callback without sleeping for a minute.
    ENSURE(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(0))));
    item("librarySideQuery")->setProperty("text","retained search");
    QTest::qWait(100);
    ENSURE(QMetaObject::invokeMethod(win,"closeTab",Q_ARG(QVariant,QVariant(0))));
    auto view=item("workspaceView");
    ENSURE(QMetaObject::invokeMethod(view,"releaseView"));
    QTest::qWait(100);
    ENSURE(!view->property("active").toBool());
    click(item("libraryTab"));
    ENSURE(view->property("active").toBool()&&item("librarySideQuery")->property("text")=="retained search");
    // What the page shares with the side bar has outlived the page that rested.
    QVariant group;
    ENSURE(QMetaObject::invokeMethod(media.property("shelf").value<QObject*>(),"groupOf",Q_RETURN_ARG(QVariant,group),Q_ARG(QVariant,QVariantMap({{"series",true},{"category","动画"}}))));
    ENSURE(group.toString()=="番剧");
    ENSURE(warnings.isEmpty());
    qInfo()<<"Beta 2.6 desktop interaction checks passed";
    qInfo()<<"Personal native tests passed";return 0;
}
