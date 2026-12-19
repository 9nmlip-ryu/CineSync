#include "desktop.h"
#include "library.h"
#include "captions.h"
#include <QNetworkReply>
#include <QTimer>
#include "organize.h"
#include <QApplication>
#include <QMessageBox>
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
    prefs.setValue("disabled/search",false);prefs.sync();
    {
        QTemporaryDir old;CHECK(old.isValid());
        QSettings local(old.path()+"/native.ini",QSettings::IniFormat);
        local.setValue("module/voice",false);local.setValue("module/sync",false);local.setValue("module/library",false);local.sync();
        Desktop upgraded(old.path());
        CHECK(!upgraded.installed("voice")&&!upgraded.installed("sync")&&!upgraded.installed("search")&&!upgraded.workspace());
        for(auto r:upgraded.modules()){
            auto m=r.toMap();
            if(m["key"]!="library")CHECK(m["installed"].toBool()&&!m["removable"].toBool()&&!m["enabled"].toBool());
        }
    }
    Desktop client(tmp.path());
    Library desk(tmp.path(),"",&client);CHECK(client.bindWorkspace(&desk));
    CHECK(client.modules().size()==2&&desk.installed("search")&&desk.enabled());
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
    {
        // A rescan can replace the entire track model while confirmation is open.
        auto key=service->status(id2)["tracks"].toList().first().toMap()["key"].toString();
        CHECK(!key.isEmpty());
        int dialogs=0,ticks=0,revision=0;
        bool returned=false,early=false,rescanned=false;
        QTimer driver;
        QObject::connect(&driver,&QTimer::timeout,service,[&]{
            auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if(!box)return;
            early|=!returned;
            if(!ticks++){
                ++dialogs;revision=service->revision();service->index();
            }
            rescanned=service->revision()>revision;
            if(rescanned||ticks>150){box->reject();ticks=0;}
        });
        driver.start(15);
        service->remove(key);service->remove(key);
        returned=true;
        CHECK(QTest::qWaitFor([&]{return dialogs&&ticks==0;},3000));
        CHECK(!early&&rescanned&&dialogs==1&&QFileInfo::exists(second+".en.srt"));
        service->remove(key);
        service->open(id1,"Show",{id1,id2,id3});
        QTest::qWait(70);
        CHECK(dialogs==1&&QFileInfo::exists(second+".en.srt"));
        service->open(id2,"Show",{id1,id2,id3});
    }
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
    engine.rootContext()->setContextProperty("screening",&client.room);
    engine.rootContext()->setContextProperty("voice",&client.voice);
    engine.rootContext()->setContextProperty("webPlayer",&client.web);
    engine.rootContext()->setContextProperty("desk",&client);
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
    CHECK(click("libraryTab"));auto lib=item("library");CHECK(lib);
    QMetaObject::invokeMethod(lib,"choose",Q_ARG(QVariant,QVariant("series/show")));QTest::qWait(150);
    {
        QFile catalog(":/SubtitleProviders.js");CHECK(catalog.open(QFile::ReadOnly));
        auto sources=publicSources(QString::fromUtf8(catalog.readAll()));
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
    CHECK(QMetaObject::invokeMethod(win,"preferencesWindow",Q_ARG(QVariant,QVariant(11))));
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
    for(QString id:{"voice","sync"}){
        auto toggle=button("toggleLocalAddon-"+id),remove=button("installLocalAddon-"+id);
        CHECK(toggle&&toggle->isVisible()&&toggle->isEnabled());
        CHECK(remove&&remove->isVisible()==(id=="library"));
    }
    CHECK(!button("toggleLocalAddon-search")&&!button("toggleLocalAddon-download"));
    if(cmd.contains("--snapshot"))settings->grabWindow().save("module-settings.png");
    client.web.listen(0);
    CHECK(QMetaObject::invokeMethod(settings,"go",Q_ARG(QVariant,QVariant(13))));
    QTest::qWait(360);
    auto manager=button("extensionManager");
    auto more=button("extensionMore");
    auto repair=button("extensionRepair");
    CHECK(manager&&manager->isVisible()&&more&&more->isVisible()&&repair&&!repair->isVisible());
    auto edge=button("extensionStateEdge"),chrome=button("extensionStateChrome");
    CHECK(edge&&chrome&&edge->isVisible()&&chrome->isVisible());
    const auto bundled=client.extensionInfo().value("bundled").toString();
    CHECK(!bundled.isEmpty()&&client.extensionInfo().value("local")==bundled);
    auto simulatedBrowser=[&](QByteArray agent,QQuickItem *row,QString browser){
        QWebSocket ext("chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
        QNetworkRequest request(QUrl("ws://127.0.0.1:"+QString::number(client.web.listenPort())));
        request.setRawHeader("User-Agent",agent);
        ext.open(request);
        if(!QTest::qWaitFor([&]{return ext.state()==QAbstractSocket::ConnectedState;},2000))return false;
        ext.sendTextMessage(QString("{\"t\":\"ext_hello\",\"version\":\"%1\"}").arg(bundled));
        if(!QTest::qWaitFor([&]{return client.web.extensionBrowser()==browser&&
            row->property("text").toString().contains("已连接")&&row->property("text").toString().contains(bundled);},1800)){
            qWarning()<<"Unexpected extension state"<<client.web.extensionBrowser()<<row->property("text");
            return false;
        }
        QTest::qWait(220);
        if(cmd.contains("--snapshot"))settings->grabWindow().save("extensions-"+browser+".png");
        ext.close();
        return QTest::qWaitFor([&]{return client.web.extensionVersion().isEmpty()&&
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
    client.web.enable(false);
    settings->close();
    CHECK(warnings.isEmpty());
    qInfo()<<"Subtitle library passed";
    return 0;
}
