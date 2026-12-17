#include "desktop.h"
#ifdef Q_OS_WIN
#include "handover.h"
#endif
#include <QApplication>
#include <QTranslator>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtConcurrentRun>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QFontDatabase>
#include <QDesktopServices>
#include <QTemporaryDir>
#include <QLockFile>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>
#include <QScopeGuard>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>
#ifdef CINESYNC_LOCAL_ADDON
#include "local_addon.h"
#elif defined(CINESYNC_ADDON_MANAGER)
#include "addon_manager.h"
#endif

// The portable build omits the full Qt language packs. Keep native dialog
// actions consistent with the QML buttons even on non-Chinese Windows.
class DialogLabels final:public QTranslator {
public:
    bool isEmpty()const override{return false;}
    QString translate(const char *context,const char *source,const char *,int)const override{
        if(!context||!source)return {};
        QByteArray ctx(context);
        if(ctx!="QPlatformTheme"&&ctx!="QMessageBox"&&ctx!="QDialogButtonBox")return {};
        static const QHash<QString,QString> labels{
            {"OK","确定"},{"Cancel","取消"},{"Yes","是"},{"No","否"},{"Save","保存"},
            {"Open","打开"},{"Close","关闭"},{"Reset","重置"},{"Apply","应用"},
            {"Retry","重试"},{"Discard","放弃"},{"Remove","移除"},{"Abort","中止"}};
        return labels.value(QString::fromUtf8(source).remove('&'));
    }
};
static int runClient(QApplication &app);
int main(int argc,char **argv) {
#ifdef Q_OS_WIN
    extern int duckWorker();
    if(argc==2&&QByteArray(argv[1])=="--duck-worker")return duckWorker();
#endif
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    extern void setupDialogs(QApplication &);
    setupDialogs(app);
#ifdef Q_OS_MACOS
    if(app.arguments().contains("--smoke-media")){extern int macChecks();return macChecks();}
#endif
#ifdef CINESYNC_BETA
    app.setProperty("betaBuild",true);
#else
    if(app.arguments().contains("--demo"))return 2;
#endif
    // Load the same client-certificate provider in development and deployed builds.
#ifdef Q_OS_WIN
    QSslSocket::setActiveBackend("openssl");
#endif
    DialogLabels labels;app.installTranslator(&labels);
    const int result=runClient(app);
#ifdef Q_OS_WIN
    const auto verified=app.property("stagedUpgrade").toString();
    if(!verified.isEmpty()&&!upgrade::launch(verified)){
        QMessageBox::warning(nullptr,"更新已回退","新版未能完成启动，将重新打开当前版本。");
        if(!QProcess::startDetached(app.applicationFilePath(),{}))return 10;
    }
#endif
    return result;
}
static int runClient(QApplication &app){
    QQuickStyle::setStyle("Basic");
    app.setApplicationName("CineSync Native"); // Keep the existing AppLocalDataLocation.
    app.setApplicationDisplayName("CineSync");
    app.setOrganizationName("CineSync");
    app.setWindowIcon(QIcon(":/icon.ico"));
#ifdef Q_OS_WIN
    if (app.platformName()=="offscreen")
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
    app.setFont(QFont("Microsoft YaHei UI",10));
#endif
    bool transfer=app.arguments().contains("--smoke-bt");
    bool smoke=app.arguments().contains("--smoke") || app.arguments().contains("--smoke-addon") || transfer;
    std::unique_ptr<QTemporaryDir> temp;
    bool demo=!smoke&&app.arguments().contains("--demo");
    app.setProperty("offlineArtwork",smoke||demo);
    if(smoke||demo)temp=std::make_unique<QTemporaryDir>();
    if(temp&&!temp->isValid())return 2;
    QString base=temp?temp->path():QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(base.isEmpty()||!QDir().mkpath(base))return 2;
    QLockFile lock(base+"/desktop.lock");
    lock.setStaleLockTime(0);
    if(!lock.tryLock(2500)){
        if(!temp)QMessageBox::information(nullptr,"CineSync","此账户的原生版已在运行或配置目录无法写入。请查看系统托盘。");
        return 2;
    }
#ifdef CINESYNC_ADDON_MANAGER
    // After test QML objects are destroyed, unlock the temporary DLL before
    // QTemporaryDir removes the profile. Resident providers stay loaded in production.
    auto releaseTestImage=qScopeGuard([]{AddonManager::releaseTestImage();});
#endif
    Desktop desktop(base,app.applicationDirPath()+"/worker");
    QQmlApplicationEngine qml;
#ifdef CINESYNC_LOCAL_ADDON
    app.setProperty("privateEdition",true);
    LocalAddon addon(base,qml,smoke||demo);
    qml.rootContext()->setContextProperty("localAddon",&addon);
#elif defined(CINESYNC_ADDON_MANAGER)
    AddonManager manager(base,qml,smoke||demo);
    qml.rootContext()->setContextProperty("addonManager",&manager);
#endif
    qml.rootContext()->setContextProperty("desk",&desktop);
    qml.rootContext()->setContextProperty("screening",&desktop.room);
    qml.rootContext()->setContextProperty("voice",&desktop.voice);
    qml.rootContext()->setContextProperty("webPlayer",&desktop.web);
    qml.load(QUrl("qrc:/Main.qml"));
    if (qml.rootObjects().isEmpty()) return 3;
    auto mainWindow=qobject_cast<QWindow*>(qml.rootObjects().first());
    if(!mainWindow)return 3;
    desktop.shell(mainWindow);mainWindow->show();
#ifdef CINESYNC_LOCAL_ADDON
    if(!temp || (smoke && app.arguments().contains("--smoke-addon"))){
        addon.attach(mainWindow,desktop.findChild<QSystemTrayIcon*>());
        if(smoke)return addon.check(app);
    }
#elif defined(CINESYNC_ADDON_MANAGER)
    manager.attach(mainWindow,desktop.findChild<QSystemTrayIcon*>());
    if(smoke&&app.arguments().contains("--smoke-addon")){
        const int index=app.arguments().indexOf("--test-package");
        return index>0?manager.check(app,app.arguments().value(index+1)):92;
    }
#endif
    if (smoke) {
        QTimer::singleShot(18000,&app,[&]{app.exit(8);});
        if (transfer) {
            QObject::connect(&desktop,&Desktop::scanned,&app,[&]{
                const auto rows=desktop.movies();
                app.exit(rows.size()==1 && rows[0].toMap()["title"]=="test" &&
                         QFileInfo::exists(base+"/tasks/7/resume.bin") ? 0 : 7);
            });
            if (!desktop.smokeTransfer()) return 6;
            return app.exec();
        }
        QObject::connect(&desktop,&Desktop::scanned,&app,[&]{
            desktop.search("春日 s01e03 1080",false);
            bool ok=desktop.movies().size()==1 && desktop.jobs().isEmpty();
            desktop.search("not-ready",false);
            ok=ok && desktop.movies().isEmpty();
            desktop.search("",false);
            ok=ok && desktop.movies().size()==6;
            auto root=qml.rootObjects().first();
            auto lib=root->findChild<QObject*>("library");
            ok=ok && lib && lib->setProperty("downloading",true);
            QTimer::singleShot(260,&app,[&,ok]{
                auto window=qobject_cast<QQuickWindow*>(qml.rootObjects().first());
                if (!window) return app.exit(9);
                window->setProperty("mode",app.arguments().contains("--show-voice")?3:0);
                if(auto library=window->findChild<QObject*>("library"))library->setProperty("downloading",app.arguments().contains("--show-downloads"));
                if (app.arguments().contains("--show-search") && window->findChild<QObject*>("library")) window->findChild<QObject*>("library")->setProperty("online",true);
                if (app.arguments().contains("--show-room")) {
                    window->setProperty("roomOpen",true);
                    window->setProperty("mode",2);
                    if (desktop.betaBuild()&&app.arguments().contains("--preview")) {desktop.voice.preview();desktop.room.demo();}
                    else if (app.arguments().contains("--test-host")) desktop.room.host("本机","127.0.0.1",0);
                }
                if(app.arguments().contains("--show-day"))desktop.preference("light",true);
                if(app.arguments().contains("--show-idle"))window->setProperty("mode",4);
                if(app.arguments().contains("--small"))window->resize(795,560);
                if(app.arguments().contains("--show-settings"))QMetaObject::invokeMethod(window,"preferences",Q_ARG(QVariant,QVariant(app.arguments().value(app.arguments().indexOf("--show-settings")+1).toInt())));
                QTimer::singleShot(580,&app,[&,ok,window]{
                    if(app.arguments().contains("--show-compact")&&!window->property("compact").toBool())QMetaObject::invokeMethod(window,"resizePanel");
                    if(app.arguments().contains("--show-connect"))QMetaObject::invokeMethod(window,"connection");
                    if(app.arguments().contains("--show-solo"))window->setProperty("theater",true);
                    if(app.arguments().contains("--show-voice"))window->setProperty("mode",3);
                    if(app.arguments().contains("--show-chat"))window->setProperty("previewChat",true);
                });
                if(app.arguments().contains("--show-server")||app.arguments().contains("--show-sites")||app.arguments().contains("--show-check")||app.arguments().contains("--show-msg")||app.arguments().contains("--show-update")||app.arguments().contains("--show-diag")||app.arguments().contains("--show-picture")||app.arguments().contains("--show-volume")){
                    QTimer::singleShot(600,&app,[&,ok]{
                        QTimer::singleShot(260,&app,[&,ok]{
                            auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                            if(!dlg)return app.exit(10);
                            bool good=dlg->windowFlags().testFlag(Qt::FramelessWindowHint)&&dlg->grab().save("native-preview.png");
                            dlg->reject();app.exit(ok&&good?0:4);
                        });
                        if(app.arguments().contains("--show-server"))desktop.voice.options("add");
                        else if(app.arguments().contains("--show-sites"))desktop.editSearchSites();
                        else if(app.arguments().contains("--show-check"))desktop.shellOptions("check");
                        else if(app.arguments().contains("--show-msg"))QMessageBox::question(nullptr,"添加下载","确认添加到下载管理？");
                        else if(app.arguments().contains("--show-update"))desktop.shellOptions("update");
                        else if(app.arguments().contains("--show-diag"))desktop.voice.options("stats");
                        else if(app.arguments().contains("--show-volume"))desktop.voice.memberVolume(2);
                        else{extern bool pictureDialog(QImage,QString);pictureDialog(QImage(":/icon64.png"),"观影房间");}
                    });
                    return;
                }
                QTimer::singleShot(850,&app,[&,ok,window]()mutable{
                    if(app.arguments().contains("--show-settings")||app.arguments().contains("--show-connect")){
                        for(auto w:QGuiApplication::allWindows())if((w->objectName()=="optionsWindow"||w->objectName()=="connectionWindow")&&w->isVisible())window=qobject_cast<QQuickWindow*>(w);
                    }
                    auto image=window->grabWindow();
                    if (app.arguments().contains("--snapshot")) image.save("native-preview.png");
                    app.exit(ok && !image.isNull()?0:4);
                });
            });
        });
        if (!desktop.smoke(base+"/测试")) return 5;
    }else if(demo){
        desktop.voice.preview();emit desktop.showRoom();desktop.room.demo(app.arguments().value(app.arguments().indexOf("--demo")+1).toInt());
    }else{
#ifdef Q_OS_WIN
        upgrade::acknowledge();
#endif
        desktop.listenBookmarks();
        if(desktop.installed("sync")&&desktop.setting("webBridge"))desktop.web.enable(true);
        desktop.scan();
    }
    return app.exec();
}
