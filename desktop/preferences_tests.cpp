#include "desktop.h"
#include <QApplication>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#define CHECK(c) do{if(!(c)){qCritical()<<"Failed"<<__LINE__<<#c;return false;}}while(false)

// Use the visual children, including controls created by Repeaters.
static QQuickItem *findVisible(QQuickItem *parent,const QString &name){
    if(!parent->isVisible())return nullptr;
    if(parent->objectName()==name||parent->property("text").toString()==name)return parent;
    for(auto item:parent->childItems())if(auto found=findVisible(item,name))return found;
    return nullptr;
}

static bool checkSettings(QString path,bool voice,bool sync,bool installed,bool library,bool snapshot){
    qInfo()<<"Settings profile"<<voice<<sync<<installed<<library;
    QSettings config(path+"/native.ini",QSettings::IniFormat);
    config.setValue("disabled/voice",!voice);
    config.setValue("disabled/sync",!sync);
    config.setValue("module/library",installed);
    config.setValue("disabled/library",!library);
    config.setValue("light",!voice);
    config.sync();
    CHECK(config.status()==QSettings::NoError);
    Desktop desk(path,"");
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
        for(const auto &e:errors)warnings<<e.toString();
    });
    auto context=engine.rootContext();
    context->setContextProperty("desk",&desk);
    context->setContextProperty("voice",&desk.voice);
    context->setContextProperty("screening",&desk.room);
    context->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));
    CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    CHECK(win);
    win->show();
    CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(12))));
    auto prefs=win->findChild<QQuickWindow*>("optionsWindow");
    CHECK(prefs&&prefs->isVisible()&&prefs->property("page").toInt()==(library?12:0));
    auto get=[&](QString name){return findVisible(prefs->contentItem(),name);};
    auto has=[&](QString name){return get(name)!=nullptr;};
    auto go=[&](int id,bool allowed=true){
        return QMetaObject::invokeMethod(prefs,"go",Q_ARG(QVariant,QVariant(id)))&&
               prefs->property("page").toInt()==(allowed?id:0);
    };
    const bool sessions=voice||sync;
    CHECK(has("通用")&&has("语音与观影")==sessions&&has("功能与扩展")&&has("系统"));
    CHECK(has("preference1")==sessions&&has("preference2")==sessions);
    CHECK(has("preference3")==voice&&has("preference6")==sync&&has("preference7")==sync);
    CHECK(has("preference12")==library&&has("preference13")==(sync||library));
    CHECK(has("preference8")&&has("preference10")&&has("preference11"));
    CHECK(has("扫描与迁移")==library&&has("管理网站")==library);
    prefs->resize(650,588);
    QTest::qWait(70);
    auto last=get("preference10"),finish=get("finishOptions");
    CHECK(last&&finish&&last->mapToScene({0,last->height()}).y()<finish->y());
    CHECK(go(1,sessions)&&has("shortcut0")==sync&&has("shortcut4")==voice&&has("设置说话按键")==voice);
    CHECK(go(2,sessions)&&has("语音频道")==voice&&has("影厅聊天气泡")==sync);
    CHECK(go(3,voice));
#ifdef Q_OS_MACOS
    CHECK(go(5,false));
#else
    CHECK(go(5,voice)&&has("保存为观影预设")==(voice&&sync));
#endif
    CHECK(go(6,sync)&&has("唯一指纹匹配时自动打开本机影片")==(sync&&library));
    CHECK(go(7,sync)&&has("settingsTab4")==(voice&&sync));
    CHECK(go(4,voice&&sync));
    CHECK(go(8)&&has("同步服务器")==sync&&has("语音连接")==voice&&!has("extensionManager"));
    CHECK(go(9)&&has("开始自检")&&!has("启动演示"));
    CHECK(go(13,sync||library)&&has("extensionManager")==(sync||library)&&has("网页播放")==sync);
    if(snapshot&&sync&&library&&!voice){
        QTest::qWait(240);CHECK(prefs->grabWindow().save("settings-no-voice.png"));
    }
    CHECK(go(999,false));
    CHECK(go(11)&&!has("扫描与迁移")&&has("toggleLocalAddon-library")==installed);
    auto install=get("installLocalAddon-library");
    CHECK(install&&install->property("text").toString()==(installed?"卸载":"安装"));
    if(snapshot&&sync&&!installed&&voice){
        QTest::qWait(240);CHECK(prefs->grabWindow().save("settings-no-library.png"));
    }
    // Changes affecting bundled pages only take effect in the next process.
    desk.setModuleEnabled("sync",!sync);
    if(installed)desk.setModuleEnabled("library",!library);
    else desk.toggleModule("library");
    CHECK(has("preference6")==sync&&has("preference12")==library);
    CHECK(desk.modules().last().toMap()["pending"].toBool());
    prefs->close();
    CHECK(warnings.isEmpty());
    return true;
}

int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setProperty("offlineArtwork",true);
    app.setProperty("offlineCaptions",true);
#ifdef Q_OS_WIN
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
    app.setFont(QFont("Microsoft YaHei",10));
#endif
    for(bool voice:{true,false})for(bool sync:{true,false})for(int state:{0,1,2}){
        QTemporaryDir profile;
        if(!profile.isValid()||!checkSettings(profile.path(),voice,sync,state!=0,state==2,
            app.arguments().contains("--snapshot")))return 1;
        Desktop restarted(profile.path(),"");
        if(restarted.installed("voice")!=voice||restarted.installed("sync")==sync||
           restarted.installed("library")!=(state!=2))return 1;
    }
    return 0;
}
