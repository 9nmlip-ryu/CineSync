#include "desktop.h"
#include "captions.h"
#include "library_update.h"
#include <QNetworkReply>
#include <QTimer>
#include "organize.h"
#include <QApplication>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
using namespace CaptionIO;
#define CHECK(v) do{if(!(v)){qCritical()<<"Failed"<<__LINE__<<#v;return 1;}}while(0)
static bool put(const QString &file,const QByteArray &b){
    QFile f(file);return f.open(QIODevice::NewOnly|QIODevice::WriteOnly)&&f.write(b)==b.size();
}
// Always exercise package acceptance through the real transport callbacks.
class ModuleReply : public QNetworkReply {
    QByteArray bytes;
    qint64 pos=0;
public:
    ModuleReply(QObject *parent,QNetworkRequest req,QByteArray body):QNetworkReply(parent),bytes(body){
        setRequest(req);setUrl(req.url());setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute,bytes.isEmpty()?404:200);
        open(ReadOnly);
        QTimer::singleShot(0,this,[this]{emit readyRead();setFinished(true);emit finished();});
    }
    void abort() override {setError(OperationCanceledError,"cancel");}
    qint64 bytesAvailable()const override{return bytes.size()-pos+QNetworkReply::bytesAvailable();}
    qint64 readData(char *dst,qint64 n)override{
        auto count=qMin(n,bytes.size()-pos);if(count<=0)return -1;
        memcpy(dst,bytes.constData()+pos,count);pos+=count;return count;
    }
};
class LocalFeed:public QNetworkAccessManager {
public:
    QString folder;bool damage=false;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        QFile f(folder+"/"+request.url().fileName());
        auto bytes=f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
        if(damage&&!bytes.isEmpty())bytes[bytes.size()/2]^=1;
        return new ModuleReply(this,request,bytes);
    }
};
static int updateChecks(QString dir,QString folder,bool remote){
    LocalFeed feed;feed.folder=folder;
    auto stage=[&](LibraryUpdate &up,QString desired="1.1.2"){
        up.check();
        if(!QTest::qWaitFor([&]{return !up.busy();},32000)||up.offer()!=desired){qWarning()<<up.status();return false;}
        up.install();
        if(!QTest::qWaitFor([&]{return !up.busy();},32000)||!up.pending()){qWarning()<<up.status();return false;}
        return true;
    };
    if(!remote){
        LibraryUpdate up(dir,true,nullptr,&feed);CHECK(up.version()=="1.1.0");
        feed.damage=true;up.check();CHECK(QTest::qWaitFor([&]{return !up.busy();},1000)&&up.offer().isEmpty());
        feed.damage=false;up.check();CHECK(QTest::qWaitFor([&]{return !up.busy();},1000)&&up.offer()=="1.1.2");
        feed.damage=true;up.install();CHECK(QTest::qWaitFor([&]{return !up.busy();},1000)&&!up.pending());
        feed.damage=false;CHECK(stage(up));
        { LibraryUpdate interrupted(dir,true,nullptr,&feed);CHECK(interrupted.version()=="1.1.2"); }
        { LibraryUpdate recovery(dir,true,nullptr,&feed);CHECK(recovery.version()=="1.1.0"); }
    }
    auto args=QCoreApplication::arguments();const int oldIndex=args.indexOf("--from-library");
    if(oldIndex>0){
        LocalFeed previous;previous.folder=args.value(oldIndex+1);
        { LibraryUpdate legacy(dir,true,nullptr,&previous);CHECK(stage(legacy,"1.1.1")); }
        { LibraryUpdate installed(dir,true,nullptr,&previous);CHECK(installed.version()=="1.1.1");installed.loaded(); }
    }
    LibraryUpdate fresh(dir,true,nullptr,remote?nullptr:&feed);
    CHECK(fresh.version()==(oldIndex>0?"1.1.1":"1.1.0"));
    CHECK(stage(fresh));
    qInfo()<<"Verified signed library package"<<(remote?"GitHub":"mock HTTPS");
    return 0;
}
int main(int argc,char **argv){
    QApplication app(argc,argv);app.setProperty("offlineArtwork",true);app.setProperty("offlineCaptions",true);
    if(app.arguments().contains("--snapshot")){
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
        app.setFont(QFont("Microsoft YaHei",10));
    }
    QTemporaryDir tmp;CHECK(tmp.isValid());
    auto root=tmp.path()+"/shows";CHECK(QDir().mkpath(root+"/Subs"));
    Row media;
    inspect(media,"Duration: 00:24:01.42, start: 0\n Stream #0:0: Video: h264, 23.976 fps\n Stream #0:2(chi): Subtitle: ass (default)\n Metadata:\n title : 简体中文\n Stream #0:4(eng): Subtitle: subrip\n");
    CHECK(media["durationMs"]==1441420&&media["fps"].toDouble()>23);
    auto tracks=media["embedded"].toList();CHECK(tracks.size()==2);
    CHECK(tracks[0].toMap()["lang"]=="zh-Hans"&&tracks[1].toMap()["lang"]=="en");
    CHECK(language("CHT")=="zh-Hant"&&language("中日双语")=="zh-ja"&&language("zh-en")=="zh-en");
    CHECK(episode("[Team] Example [09] [1080p].chs").second==9&&episode("Film S02E12").first==2);
    QByteArray srt="1\n00:00:00,200 --> 00:00:01,500\n这是字幕测试\n";
    auto retimed=retime(srt,"srt",500);CHECK(retimed.contains("00:00:00,700 --> 00:00:02,000"));
    CHECK(retime(srt,"srt",-500).contains("00:00:00,000"));
    CHECK(retime("Dialogue: 0,0:00:00.30,0:00:01.55,Default,0,0,0,0,,Hi","ass",500).contains("0:00:00.80,0:00:02.05"));
    CHECK(arguments("test.mkv","sub file.srt").last()=="/sub=sub file.srt");
    CHECK(unpack("<html>bad</html>","x.srt").files.isEmpty());
    auto zipped=unpack(QByteArray::fromBase64("UEsDBBQAAAAIAHsYkl1Xiqn1LgAAADMAAAASAAAAU3ViL1MwMUUwMi5jaHMuc3J0M+QyMLACIx0jAwMFXV07BaiAoY6pgQHXi/0zn81Y/3Tt9Kc7pz7b2v1i/VQuAFBLAwQUAAAACAB7GJJdV4qp9S4AAAAzAAAAEgAAAFN1Yi9TMDFFMDMuY2hzLnNydDPkMjCwAiMdIwMDBV1dOwWogKGOqYEB14v9M5/NWP907fSnO6c+29r9Yv1ULgBQSwMEFAAAAAgAexiSXVeKqfUuAAAAMwAAAAoAAAByZWFkbWUudHh0M+QyMLACIx0jAwMFXV07BaiAoY6pgQHXi/0zn81Y/3Tt9Kc7pz7b2v1i/VQuAFBLAQIUABQAAAAIAHsYkl1Xiqn1LgAAADMAAAASAAAAAAAAAAAAAACAAQAAAABTdWIvUzAxRTAyLmNocy5zcnRQSwECFAAUAAAACAB7GJJdV4qp9S4AAAAzAAAAEgAAAAAAAAAAAAAAgAFeAAAAU3ViL1MwMUUwMy5jaHMuc3J0UEsBAhQAFAAAAAgAexiSXVeKqfUuAAAAMwAAAAoAAAAAAAAAAAAAAIABvAAAAHJlYWRtZS50eHRQSwUGAAAAAAMAAwC4AAAAEgEAAAAA"),"a.zip");
    if(!zipped.error.isEmpty())qWarning()<<zipped.error;
    CHECK(zipped.files.size()==2&&zipped.files.at(0).body==srt);
    auto seven=unpack(QByteArray::fromBase64("N3q8ryccAAS6YfLEOAAAAAAAAAB6AAAAAAAAAOXQp0PgADQAMF0AGIKCXAxq+up2/gpJwyywm8GoeYGNkohd6tBAFCxJ2fkRBfH/x0tJGpHwSH6ubnSAAAEEBgABCTgABwsBAAEhIQEADDUACAoBqNE17AAABQEZDAAAAAAAAAAAAAAAABExAFQAZQBzAHQAUwB1AGIAcwAvAFMAMAAxAC8AMAAzAC4AYwBoAHMALgBzAHIAdAAAABkCAAAUCgEAVX5g2lCO3QEVBgEAIAAAAAAA"),"sample.7z");
    CHECK(seven.files.size()==1&&episode(seven.files.first().name)==qMakePair(1,3));
    CHECK(episode("S02/03.chs.srt")==qMakePair(2,3));
    CHECK(episode("Demo 09 [23.976fps] [1080p].srt").second==9);
    CHECK(unpack(QByteArray::fromBase64("UEsDBBQAAAAIAHsYkl1Xiqn1LgAAADMAAAANAAAALi4vYXR0YWNrLnNydDPkMjCwAiMdIwMDBV1dOwWogKGOqYEB14v9M5/NWP907fSnO6c+29r9Yv1ULgBQSwECFAAUAAAACAB7GJJdV4qp9S4AAAAzAAAADQAAAAAAAAAAAAAAgAEAAAAALi4vYXR0YWNrLnNydFBLBQYAAAAAAQABADsAAABZAAAAAAA="),"bad.zip").files.isEmpty());
    QString error;
    auto a=readResponse("ASSRT",R"({"status":0,"sub":{"subs":[{"id":1,"native_name":"Test S01E02","lang":{"langlist":{"langchs":1}}}]}})",error);
    auto o=readResponse("OpenSubtitles",R"({"data":[{"attributes":{"language":"en","moviehash_match":true,"files":[{"file_id":2,"file_name":"Test S01E02.srt"}]}}]})",error);
    auto d=readResponse("SubDL",R"({"status":true,"subtitles":[{"url":"/subtitle/test.zip","language":"zh","release_name":"Test S01E02 runtime 00:24:01.420"}]})",error);
    media["ep"]="S01E02";
    CHECK(error.isEmpty()&&a.size()==1&&o.size()==1&&d.size()==1);
    CHECK(a.first().toMap()["lang"]=="zh-Hans");
    auto ordered=ranked(a+o+d+a,media,defaults(),false);
    CHECK(ordered.size()==3&&ordered.first().toMap()["match"]=="指纹匹配"&&ordered.at(1).toMap()["match"]=="时长一致");
    media["ep"]="S01E03";CHECK(ranked(a+o+d,media,defaults(),false).isEmpty());
    auto fixture=QCoreApplication::applicationDirPath()+"/subtitle-fixture.mkv";
    if(QFileInfo::exists(fixture)){
        auto v=oneMovie(fixture);
        CHECK(v["embedded"].toList().size()==1);
        auto p=materialize(v,v["embedded"].toList().first().toMap(),500,tmp.path()+"/cache",error);
        QFile text(p);CHECK(text.open(QIODevice::ReadOnly)&&text.readAll().contains("00:00:00,700"));
        qInfo()<<"Embedded fixture passed";
    }
    auto first=root+"/Show S01E01",second=root+"/Show S01E02",third=root+"/Show S01E03";
    for(auto name:{first,second,third})CHECK(put(name+".mkv",QByteArray(131072,0)));
    QFile src(first+".mkv");CHECK(src.open(QIODevice::ReadOnly)&&movieHash(src)=="0000000000020000");src.close();
    CHECK(put(root+"/Subs/Show S01E01.chs.srt",srt));CHECK(put(second+".en.srt","1\n00:00:01,001 --> 00:00:03,001\nGood morning\n"));
    CHECK(relatedFiles(first+".mkv").size()==1);
    CHECK(put(first+".mp4","test"));CHECK(relatedFiles(first+".mkv").isEmpty());CHECK(QFile::remove(first+".mp4"));
    QSettings prefs(tmp.path()+"/native.ini",QSettings::IniFormat);prefs.setValue("roots",QStringList{root});prefs.sync();
    auto cmd=app.arguments();
    const int fixtureArg=cmd.indexOf("--signed-library");
    if(fixtureArg>0||cmd.contains("--online-library"))
        CHECK(updateChecks(tmp.path(),cmd.value(fixtureArg+1),cmd.contains("--online-library"))==0);
    prefs.setValue("module/search",false);prefs.setValue("disabled/search",true);prefs.setValue("disabled/download",true);prefs.sync();
    {
        QTemporaryDir old;CHECK(old.isValid());
        QSettings local(old.path()+"/native.ini",QSettings::IniFormat);
        local.setValue("module/voice",false);local.setValue("module/sync",false);local.setValue("module/library",false);local.sync();
        Desktop upgraded(old.path(),"");
        CHECK(!upgraded.installed("voice")&&!upgraded.installed("sync")&&!upgraded.installed("search")&&!upgraded.enabled());
        for(auto r:upgraded.modules()){
            auto m=r.toMap();
            if(m["key"]!="library")CHECK(m["installed"].toBool()&&!m["removable"].toBool()&&!m["enabled"].toBool());
        }
    }
    Desktop desk(tmp.path(),"");
    CHECK(desk.modules().size()==3&&desk.installed("search")&&desk.enabled());
    CHECK(QFileInfo(desk.modulePage("download").toLocalFile()).absolutePath()==QFileInfo(desk.modulePage("library").toLocalFile()).absolutePath());
    CHECK(!permittedPublicUrl("xunlei",QUrl("https://127.0.0.1/evil.srt"),true));
    CHECK(!permittedPublicUrl("cat",QUrl("https://www.subtitlecat.com.other.test/subs/0/test.srt"),true));
    CHECK(!permittedPublicUrl("stremio",QUrl("https://user@subs5.strem.io/en/download/example"),true));
    auto service=qobject_cast<Captions*>(desk.captionService());CHECK(service);
    desk.scan();
    CHECK(QTest::qWaitFor([&]{return service->revision()>0;},10000));
    QMap<QString,Row> episodes;
    for(auto t:desk.movies()){auto v=t.toMap();episodes[v["ep"].toString()]=v;}
    CHECK(episodes.size()==3);
    int id1=episodes["S01E01"]["ident"].toInt(),id2=episodes["S01E02"]["ident"].toInt(),id3=episodes["S01E03"]["ident"].toInt();
    CHECK(id1&&id2&&id3&&service->status(id1)["chinese"].toBool()&&!service->status(id2)["chinese"].toBool());
    auto v=episodes["S01E02"];CHECK(pathFor(v,{{"key","../example.srt"}}).isEmpty());
    service->open(id2,"Show",{id1,id2,id3});
    CHECK(!service->state()["busy"].toBool()&&service->state()["missing"]==2);
    auto blank=episodes["S01E03"];service->prepare(blank);CHECK(!blank.contains("captionTrack"));
    service->preview(seven,true);
    CHECK(service->state()["plan"].toList()[2].toMap()["options"].toStringList().size()==1);
    auto wrong=seven;wrong.files[0].name="S02/03.chs.srt";
    service->preview(wrong,true);
    CHECK(service->state()["plan"].toList()[2].toMap()["options"].toStringList().isEmpty());
    service->preview(zipped,true);
    auto plan=service->state()["plan"].toList();
    CHECK(plan.size()==3&&plan[0].toMap()["options"].toStringList().isEmpty()&&!plan[1].toMap()["checked"].toBool());
    service->option(1,0,true);service->confirm();
    CHECK(QTest::qWaitFor([&]{return service->status(id2)["chinese"].toBool();},5000));
    CHECK(!QFileInfo::exists(third+".zh-Hans.srt")&&QFileInfo::exists(second+".zh-Hans.srt"));
    service->offset(500);service->prepare(v);CHECK(v["captionShift"]==500);
    auto path=materialize(v,v["captionTrack"].toMap(),500,v["captionCache"].toString(),error);
    QFile copy(path);CHECK(copy.open(QIODevice::ReadOnly)&&copy.readAll()==retimed);
    CHECK(save(v,zipped.files[0],"zh-Hans",error)=="Show S01E02.zh-Hans.2.srt");
    CHECK(put(third+".chs.srt",srt));CHECK(QTest::qWaitFor([&]{return service->status(id3)["chinese"].toBool();},5000));
    CHECK(QFile::remove(third+".chs.srt"));
    CHECK(QTest::qWaitFor([&]{return !service->status(id3)["chinese"].toBool();},5000));
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &e){for(auto &w:e)warnings<<w.toString();});
    engine.rootContext()->setContextProperty("screening",&desk.room);
    engine.rootContext()->setContextProperty("voice",&desk.voice);
    engine.rootContext()->setContextProperty("webPlayer",&desk.web);
    engine.rootContext()->setContextProperty("desk",&desk);
    engine.load(QUrl("qrc:/Main.qml"));CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);win->show();QTest::qWait(250);
    auto item=[&](const QString &name)->QQuickItem*{
        QList<QQuickItem*> stack{win->contentItem()};
        while(!stack.isEmpty()){auto i=stack.takeLast();if(i->objectName()==name)return i;stack+=i->childItems();}
        return nullptr;
    };
    auto click=[&](QString name){
        auto i=item(name);if(!i||!i->isVisible()){qWarning()<<"Missing"<<name;return false;}
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,i->mapToScene(i->boundingRect().center()).toPoint());
        QTest::qWait(250);return true;
    };
    CHECK(click("libraryEntry"));auto lib=item("library");CHECK(lib);
    QMetaObject::invokeMethod(lib,"choose",Q_ARG(QVariant,QVariant("series/show")));QTest::qWait(150);
    if(fixtureArg>0||cmd.contains("--online-library")){
        LibraryUpdate reloaded(tmp.path(),true);
        CHECK(reloaded.version()=="1.1.2"&&reloaded.assets().size()==13);
        auto sources=publicSources(QString::fromUtf8(reloaded.assets()["SubtitleProviders.js"]));
        CHECK(sources.size()==3);
        if(cmd.contains("--online-sources")){
            auto stop=std::make_shared<std::atomic_bool>(false);
            int passed=0;
            for(auto &src:sources){
                Row test{{"year",2010}};
                auto r=lookup(src,test,"Sintel",false,stop);
                auto sorted=ranked(r.rows,test,defaults(),false);
                qInfo()<<src.name<<"candidates"<<sorted.size()<<r.error;
                if(sorted.isEmpty())continue;
                auto hit=sorted.first().toMap();
                auto downloaded=download(src,hit,stop);
                qInfo()<<src.name<<"test language"<<hit["lang"]<<"files"<<downloaded.files.size()<<downloaded.error;
                if(downloaded.files.isEmpty())continue;
                auto f=downloaded.files.first();
                QString msg;
                auto saved=save(v,f,hit["lang"].toString(),msg);
                if(saved.isEmpty()||!QFileInfo::exists(root+"/"+saved))continue;
                ++passed;
            }
            CHECK(passed==3);
        }
    }
    CHECK(click("subtitleEntry"));CHECK(item("captionRows"));
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("subtitle-local.png");
    CHECK(click("seasonSubtitles"));service->preview(zipped,true);QTest::qWait(150);
    CHECK(item("confirmSubtitles")&&item("confirmSubtitles")->isVisible());
    if(app.arguments().contains("--snapshot"))win->grabWindow().save("subtitle-preview.png");
    CHECK(click("closeSubtitles"));
    CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(11))));
    auto settings=win->findChild<QQuickWindow*>("optionsWindow");
    CHECK(settings&&settings->isVisible());QTest::qWait(300);
    auto button=[&](QString name)->QQuickItem*{
        QList<QQuickItem*> pending{settings->contentItem()};
        while(!pending.isEmpty()){
            auto candidate=pending.takeLast();
            if(candidate->objectName()==name)return candidate;
            pending+=candidate->childItems();
        }
        return nullptr;
    };
    for(QString id:{"voice","sync","library"}){
        auto toggle=button("toggleLocalAddon-"+id),remove=button("installLocalAddon-"+id);
        CHECK(toggle&&toggle->isVisible()&&toggle->isEnabled());
        CHECK(remove&&remove->isVisible()==(id=="library"));
    }
    CHECK(!button("toggleLocalAddon-search")&&!button("toggleLocalAddon-download"));
    if(cmd.contains("--snapshot"))settings->grabWindow().save("module-settings.png");
    desk.web.listen(0);
    CHECK(QMetaObject::invokeMethod(settings,"go",Q_ARG(QVariant,QVariant(13))));
    QTest::qWait(360);
    auto manager=button("extensionManager");
    auto more=button("extensionMore");
    auto repair=button("extensionRepair");
    CHECK(manager&&manager->isVisible()&&more&&more->isVisible()&&repair&&!repair->isVisible());
    auto edge=button("extensionStateEdge"),chrome=button("extensionStateChrome");
    CHECK(edge&&chrome&&edge->isVisible()&&chrome->isVisible());
    const auto bundled=desk.extensionInfo().value("bundled").toString();
    CHECK(!bundled.isEmpty()&&desk.extensionInfo().value("local")==bundled);
    auto simulatedBrowser=[&](QByteArray agent,QQuickItem *row,QString browser){
        QWebSocket ext("chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
        QNetworkRequest request(QUrl("ws://127.0.0.1:"+QString::number(desk.web.listenPort())));
        request.setRawHeader("User-Agent",agent);
        ext.open(request);
        if(!QTest::qWaitFor([&]{return ext.state()==QAbstractSocket::ConnectedState;},2000))return false;
        ext.sendTextMessage(QString("{\"t\":\"ext_hello\",\"version\":\"%1\"}").arg(bundled));
        if(!QTest::qWaitFor([&]{return desk.web.extensionBrowser()==browser&&
            row->property("text").toString().contains("已连接")&&row->property("text").toString().contains(bundled);},1800)){
            qWarning()<<"Unexpected extension state"<<desk.web.extensionBrowser()<<row->property("text");
            return false;
        }
        QTest::qWait(220);
        if(cmd.contains("--snapshot"))settings->grabWindow().save("extensions-"+browser+".png");
        ext.close();
        return QTest::qWaitFor([&]{return desk.web.extensionVersion().isEmpty()&&
                !row->property("text").toString().contains("已连接");},1600);
    };
    CHECK(simulatedBrowser("Mozilla/5.0 Chrome/150.0 Safari/537.36 Edg/150.0",edge,"Edge"));
    CHECK(QMetaObject::invokeMethod(more,"clicked"));
    settings->resize(650,588);QTest::qWait(260);
    CHECK(repair->isVisible()&&QMetaObject::invokeMethod(repair,"clicked"));
    CHECK(simulatedBrowser("Mozilla/5.0 Chrome/150.0 Safari/537.36",chrome,"Chrome"));
    CHECK(QMetaObject::invokeMethod(more,"clicked"));QTest::qWait(240);
    CHECK(!repair->isVisible());
    if(cmd.contains("--snapshot"))settings->grabWindow().save("extensions-idle.png");
    desk.web.enable(false);
    settings->close();
    CHECK(warnings.isEmpty());
    qInfo()<<"Subtitle library passed";
    return 0;
}
