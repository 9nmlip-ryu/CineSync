// Offline black-box acceptance. Links only the production host/manager, never the library.
#include "desktop.h"
#include "addon_manager.h"
#include <QApplication>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQmlContext>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QTest>

#define CHECK(x) do{if(!(x)){qCritical()<<"FAIL"<<__LINE__<<#x;return 2;}}while(0)
static bool save(QString file,QByteArray data){
    QFile f(file);
    return QDir().mkpath(QFileInfo(file).absolutePath())&&f.open(QFile::WriteOnly|QFile::NewOnly)&&f.write(data)==data.size();
}
static QByteArray read(QString path){QFile file(path);return file.open(QFile::ReadOnly)?file.readAll():QByteArray();}
static bool fixture(QString home){
    if(QFileInfo::exists(home)||!QDir().mkpath(home))return false;
    QSettings cfg(home+"/native.ini",QSettings::IniFormat);
    cfg.setValue("roots",QStringList{home+"/shows"});cfg.setValue("sort/default",home+"/shows");
    cfg.setValue("items/1/position",42.5);cfg.setValue("items/1/favorite",true);
    cfg.setValue("subtitles/language","zh-Hans");cfg.setValue("search/disabled",QStringList{"fixture"});
    cfg.setValue("work/test/category","动画");cfg.setValue("sort/auto",false);
    cfg.setValue("layout/libraryList",305);cfg.setValue("bt/resume",QStringList{"19","20"});
    cfg.setValue("bt/down",321);cfg.setValue("nickname","not-for-addon");
    cfg.sync();
    if(!save(home+"/BrowserExtension/manifest.json",R"({"version":"1.2.0"})")||
       !save(home+"/shows/QA.S01E01.mkv",QByteArray(1024,'X'))||
       !save(home+"/art/sample/cache.jpg","poster-proof")||!save(home+"/subtitle-cache/sub.srt","sample"))return false;
    for(int id:{19,20}){
        auto file=QString::number(id);
        QString dest=home+"/temp/"+file,config=home+"/tasks/"+file;
        const auto a=QByteArray(16384,'a'),b=QByteArray(16384,'b');
        auto hash=[](QByteArray bytes){return QCryptographicHash::hash(bytes,QCryptographicHash::Sha1);};
        auto meta="d4:infod6:lengthi32768e4:name8:test.bin12:piece lengthi16384e6:pieces40:"+hash(a)+hash(b)+"ee";
        const QJsonObject job{{"id",id},{"offline",true},{"name","test.bin"},{"path",dest},{"seed",id==20},
            {"selected",QJsonArray{0}},{"size",32768},{"received",0}};
        if(!save(config+"/job.json",QJsonDocument(job).toJson())||!save(config+"/meta.torrent",meta)||
           !save(dest+"/test.bin",a+(id==19?QByteArray(16384,'0'):b)))return false;
    }
    return true;
}
int main(int argc,char **argv){
    QApplication app(argc,argv);app.setProperty("offlineArtwork",true);app.setProperty("offlineCaptions",true);
    const auto args=app.arguments();CHECK(args.size()>=5&&app.platformName()=="offscreen");
    const auto root=QDir(args[1]).absolutePath(),home=root+"/fixture",data=home+"/external/library";
    CHECK(read(root+"/.test")=="CineSync-isolated-v2");
    const auto action=args[3],expect=args[4];
    if(action=="init")CHECK(fixture(home));
    CHECK(QFileInfo(home+"/native.ini").isFile());
    auto release=qScopeGuard([]{AddonManager::releaseTestImage();});
    Desktop shell(home);
    std::unique_ptr<AddonManager> owner;
    QQmlApplicationEngine qml;
    owner=std::make_unique<AddonManager>(home,qml,true);
    auto &manager=*owner;
    auto ctx=qml.rootContext();ctx->setContextProperty("desk",&shell);
    ctx->setContextProperty("addonManager",&manager);ctx->setContextProperty("screening",&shell.room);
    ctx->setContextProperty("voice",&shell.voice);ctx->setContextProperty("webPlayer",&shell.web);
    manager.bootstrap(&shell,QDir(args[2]).absolutePath()+"/app/addons");
    qml.load(QUrl("qrc:/Main.qml"));CHECK(!qml.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(qml.rootObjects().first());CHECK(win);
    win->resize(1540,900);win->show();manager.attach(win,nullptr);QTest::qWait(120);
    CHECK(shell.installed("voice")&&shell.installed("sync")&&!shell.voice.online());
    auto plugin=shell.workspace();
    QSettings state(home+"/addon-host.ini",QSettings::IniFormat);
    const auto key=QString("packages/library/");
    if(expect=="absent"){
        CHECK(!plugin&&!win->property("hasLibrary").toBool());
        shell.room.host("QA","127.0.0.1",0);
        CHECK(QTest::qWaitFor([&]{return shell.room.online();},3000));
        shell.room.leave();
        shell.voice.preview();CHECK(!shell.voice.info().isEmpty());shell.voice.leave();
    }else{
        if(!plugin)qWarning()<<manager.status();
        CHECK(plugin&&plugin->property("version").toString()==expect);
        win->setProperty("mode",0);
        CHECK(QTest::qWaitFor([&]{
            auto title=win->findChild<QQuickItem*>("workspaceTitle");
            return title&&title->isVisible();
        },4000));
        const bool changed=expect=="1.0.1";
        auto title=win->findChild<QQuickItem*>("workspaceTitle");
        CHECK(title&&title->isVisible()&&title->property("text").toString()==(changed?"影视库 · QA":"影视库"));
        CHECK(plugin->property("diagnostics").toString()==(changed?"下载组件可用 · QA":"下载组件可用"));
        QProcess policy;
        const auto exe=home+"/addon-host/"+state.value(key+"current").toString()+"/addon/worker/CineSyncTransfer.exe";
        policy.start(exe,{"--inspect-policy"});CHECK(policy.waitForFinished(5000)&&!policy.exitCode());
        auto limit=policy.readAllStandardOutput().trimmed();
        CHECK(limit==(changed?"65":"64"));
        QSettings cfg(data+"/native.ini",QSettings::IniFormat);
        CHECK(!cfg.contains("nickname")&&cfg.value("items/1/favorite").toBool()&&cfg.value("items/1/position")==42.5);
        CHECK(cfg.value("subtitles/language")=="zh-Hans"&&cfg.value("bt/down").toInt()==321);
        CHECK(cfg.value("sort/default")==home+"/shows"&&cfg.value("work/test/category")=="动画");
        CHECK(read(data+"/subtitle-cache/sub.srt")=="sample"&&read(data+"/art/sample/cache.jpg")=="poster-proof");
        CHECK(read(home+"/tasks/19/job.json").contains("received"));
        CHECK(QDir(home+"/external").entryList({"backup-1.2.0-*"},QDir::Dirs).size()==1);
        CHECK(QTest::qWaitFor([&]{return !plugin->property("movies").toList().isEmpty();},5000));
        auto ready=[&]{
            bool partial=false,seed=false;
            for(auto r:plugin->property("jobs").toList()){
                auto row=r.toMap();
                if(row["ident"]==19)partial=row["fraction"].toDouble()==0.5;
                if(row["ident"]==20)seed=row["completed"].toBool();
            }
            return partial&&seed&&plugin->findChildren<QProcess*>().size()>=2;
        };
        CHECK(QTest::qWaitFor(ready,9000));
        QTest::qWait(680);
        CHECK(ready());
        // Older signed providers do not expose railActivity. Check the actual
        // provider and the host's module rail together when upgrading.
        if(plugin->metaObject()->indexOfProperty("railActivity")>=0){
            auto strip=win->findChild<QQuickItem*>("tabViewport");
            CHECK(strip);
            CHECK(QTest::qWaitFor([&]{
                const auto status=plugin->property("railActivity").toMap();
                if(status.value("state")!="running"||!status.value("detail").toString().contains("做种"))return false;
                for(auto icon:strip->property("contentItem").value<QQuickItem*>()->childItems())
                    if(icon->objectName()=="libraryTab"&&icon->isVisible())
                        return icon->property("tip").toString().contains("做种");
                return false;
            },5000));
            qInfo()<<"PASS navigation activity and seeding tooltip";
        }
        for(auto child:plugin->findChildren<QProcess*>())CHECK(child->state()==QProcess::Running);
        qInfo()<<"Loaded"<<expect<<title->property("text").toString()<<"native OK, connection limit"<<limit<<"partial 16384/32768 + seed";
    }
    if(action=="update"){
        const auto before=state.value(key+"current");
        CHECK(manager.stage(args.at(5)));
        CHECK(state.value(key+"current")==before&&state.contains(key+"staged"));
        CHECK(plugin&&plugin->findChildren<QProcess*>().size()>=2);
        for(auto child:plugin->findChildren<QProcess*>())CHECK(child->state()==QProcess::Running);
        CHECK(plugin->property("railActivity").toMap()["state"]=="running");
        qInfo()<<"PASS update staged without interrupting either worker";
    }
    if(action=="reject")CHECK(!manager.stage(args.at(5)));
    if(action=="remove"||action=="install"||action=="toggle"||action=="rollback")CHECK(manager.manage("library",action));
    if(plugin){
        bool ok=false;CHECK(QMetaObject::invokeMethod(plugin,"quiesce",Q_RETURN_ARG(bool,ok))&&ok);
        CHECK(plugin->property("railActivity").toMap().isEmpty());
        CHECK(read(data+"/tasks/19/resume.bin").size()>100&&read(data+"/tasks/20/resume.bin").size()>100);
        CHECK(QJsonDocument::fromJson(read(data+"/tasks/19/job.json")).object()["received"].toInt()==16384);
        for(auto proc:plugin->findChildren<QProcess*>())CHECK(proc->state()==QProcess::NotRunning);
    }
    qInfo()<<"PASS"<<action<<manager.status();
    return 0;
}
