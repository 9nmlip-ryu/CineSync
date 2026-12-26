#include "desktop.h"
#ifdef Q_OS_WIN
#include "handover.h"
#include <tlhelp32.h>
#include <QCryptographicHash>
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
#include <QLocalServer>
#include <QLocalSocket>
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

#include "dialog_labels.h"
#include "opening.h"
#ifdef Q_OS_WIN
// Capture only the launching process while the old handover is still alive.
// A path from the command line is never sufficient for in-place adoption.
static QString legacyParent(){
    auto args=QCoreApplication::arguments();
    if(args.value(1)!="--upgrade-start"||args.value(2).size()!=32)return {};
    auto event=OpenEventW(SYNCHRONIZE,FALSE,upgrade::eventName(args[2]).toStdWString().c_str());
    if(!event)return {};
    CloseHandle(event);
    auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return {};
    DWORD parent=0;PROCESSENTRY32W row{};row.dwSize=sizeof(row);
    if(Process32FirstW(snapshot,&row))do{
        if(row.th32ProcessID==GetCurrentProcessId()){parent=row.th32ParentProcessID;break;}
    }while(Process32NextW(snapshot,&row));
    CloseHandle(snapshot);
    if(!parent)return {};
    auto handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,parent);
    if(!handle)return {};
    wchar_t name[32768];DWORD size=32768;
    bool valid=QueryFullProcessImageNameW(handle,0,name,&size);
    CloseHandle(handle);
    if(!valid)return {};
    auto path=QDir::fromNativeSeparators(QString::fromWCharArray(name,size));
    auto root=QDir::cleanPath(QFileInfo(path).absolutePath()+"/..");
    auto stage=QDir::cleanPath(QCoreApplication::applicationDirPath()+"/..");
    if(!path.endsWith("/app/CineSync.exe",Qt::CaseInsensitive)||root==stage||
       QFileInfo(root).absolutePath()!=QFileInfo(stage).absolutePath()||!QFileInfo(stage).fileName().startsWith("CineSync-"))return {};
    QFile old(path);
    if(!old.open(QFile::ReadOnly)||old.size()>100*1024*1024||
       QCryptographicHash::hash(old.readAll(),QCryptographicHash::Sha256).toHex()!="f564413a593aa8ce2fca3d8a3b779a583d1ded6d6cf14e1f5ed84d88d0816f1d")return {};
    return root;
}
static bool prepareLegacy(QApplication &app,const QString &root){
    auto stage=QDir::cleanPath(app.applicationDirPath()+"/..");
    QFile manifest(stage+"/docs/install-tree.txt");
    if(!manifest.open(QFile::ReadOnly)||manifest.size()>1024*1024)return false;
    auto bytes=manifest.readAll();
    auto hash=[](const QByteArray &b){return QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex();};
    QFile helper(stage+"/app/MnC.Update.exe");
    if(!helper.open(QFile::ReadOnly))return false;
    const auto helperHash=hash(helper.readAll());
    if(!bytes.startsWith("CineSync/1")||!bytes.contains(helperHash+"\tapp/MnC.Update.exe"))return false;
    bytes+=hash(bytes)+"\tdocs/install-tree.txt\n";
    QFile marker(stage+"/.cinesync-install");
    if(!marker.open(QFile::WriteOnly|QFile::NewOnly)||marker.write(bytes)!=bytes.size()||!marker.flush())return false;
    app.setProperty("upgradeIndex",hash(bytes));
    app.setProperty("upgradeHelper",helperHash);
    app.setProperty("legacyRoot",root);
    app.setProperty("stagedUpgrade",app.applicationFilePath());
    return true;
}
#endif
static int runClient(QApplication &app);
// The scale of the whole interface has to be known before Qt starts, so this
// reads the same profile runClient opens. Test runs keep 100 %.
static int interfaceScale(int argc,char **argv){
    if(qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))return 100;
    for(int i=1;i<argc;++i)if(QByteArray(argv[i]).startsWith("--smoke")||QByteArray(argv[i])=="--demo")return 100;
    QCoreApplication::setOrganizationName("CineSync");
#ifdef CINESYNC_ISOLATED
    QCoreApplication::setApplicationName(QStringLiteral("CineSync Lab ")+QStringLiteral(CINESYNC_ISOLATED).left(10));
#else
    QCoreApplication::setApplicationName("CineSync Native");
#endif
    const QSettings saved(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/native.ini",QSettings::IniFormat);
    // runClient names the application itself, after the update steps.
    QCoreApplication::setOrganizationName({});
    QCoreApplication::setApplicationName({});
    const int scale=saved.value("ui/scale",100).toInt();
    return scale==110||scale==125?scale:100;
}
int main(int argc,char **argv) {
#ifdef Q_OS_WIN
    extern int duckWorker();
    if(argc==2&&QByteArray(argv[1])=="--duck-worker")return duckWorker();
#endif
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const int scale=interfaceScale(argc,argv);
    if(scale!=100)qputenv("QT_SCALE_FACTOR",QByteArray::number(scale/100.));
    QApplication app(argc,argv);
    // Qt has read it. A restarted copy must choose its own scale again.
    if(scale!=100)qunsetenv("QT_SCALE_FACTOR");
    app.setProperty("uiScale",scale);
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
    // Qt 6.8.3/MinGW can corrupt the heap on shutdown when reselecting
    // the default backend. Let Qt resolve it first, then switch only if needed.
    if(QSslSocket::activeBackend()!="openssl")QSslSocket::setActiveBackend("openssl");
#endif
    DialogLabels labels;app.installTranslator(&labels);
    const int result=runClient(app);
#ifdef Q_OS_WIN
    const auto verified=app.property("stagedUpgrade").toString();
    if(!verified.isEmpty()){
        auto stage=QFileInfo(verified).dir().absoluteFilePath("..");
        stage=QDir::cleanPath(stage);
        const auto legacy=app.property("legacyRoot").toString();
        auto root=legacy.isEmpty()?QDir::cleanPath(app.applicationDirPath()+"/.."):legacy;
        QStringList args{root,stage,app.property("upgradeIndex").toString(),QString::number(app.applicationPid())};
        if(!legacy.isEmpty())args<<"legacy132";
        QFile helper(stage+"/app/MnC.Update.exe");
        const auto file=QDir::tempPath()+"/CineSync-"+QUuid::createUuid().toString(QUuid::Id128)+".exe";
        if(helper.copy(file)){
            QFile check(file);
            if(check.open(QFile::ReadOnly)&&QCryptographicHash::hash(check.readAll(),QCryptographicHash::Sha256).toHex()==app.property("upgradeHelper").toByteArray()&&
               QProcess::startDetached(file,args,QDir::tempPath()))return result;
        }
        QMessageBox::warning(nullptr,"更新已回退","新版未能完成启动，将重新打开当前版本。");
        if(!QProcess::startDetached(app.applicationFilePath(),{}))return 10;
    }
#endif
    return result;
}
static int runClient(QApplication &app){
    QQuickStyle::setStyle("Basic");
#ifdef CINESYNC_ISOLATED
    app.setApplicationName(QStringLiteral("CineSync Lab ")+QStringLiteral(CINESYNC_ISOLATED).left(10));
    app.setProperty("privateEdition",true);
    app.setProperty("localLab",true);
#else
    app.setApplicationName("CineSync Native");
#endif // Keep the existing AppLocalDataLocation.
    app.setApplicationDisplayName("M&C");
    app.setOrganizationName("CineSync");
    app.setWindowIcon(QIcon(":/icon.ico"));
#ifdef Q_OS_WIN
    if (app.platformName()=="offscreen")
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
    app.setFont(QFont("Microsoft YaHei UI",10));
#endif

    bool smoke=app.arguments().contains("--smoke") || app.arguments().contains("--smoke-addon");
    if(smoke&&app.arguments().contains("--verify-revision")&&
        app.arguments().value(app.arguments().indexOf("--verify-revision")+1)!=QString::number(CINESYNC_DESKTOP_REVISION))return 12;
    std::unique_ptr<QTemporaryDir> temp;
    bool demo=!smoke&&app.arguments().contains("--demo");
    app.setProperty("offlineArtwork",smoke||demo);
    if(smoke||demo)temp=std::make_unique<QTemporaryDir>();
    if(temp&&!temp->isValid())return 2;
    QString base=temp?temp->path():QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(base.isEmpty()||!QDir().mkpath(base))return 2;
    const auto instanceName=QStringLiteral("CineSync-")+QString::fromLatin1(QCryptographicHash::hash(
        QDir(base).canonicalPath().toUtf8(),QCryptographicHash::Sha256).toHex());
    QLocalServer activator;
    activator.setSocketOptions(QLocalServer::UserAccessOption);
    QLockFile lock(base+"/desktop.lock");
    lock.setStaleLockTime(0);
    auto activatePeer=[&]{
        if(temp||lock.error()!=QLockFile::LockFailedError)return false;
        QLocalSocket wake;
        wake.connectToServer(instanceName);
        if(wake.state()!=QLocalSocket::ConnectedState&&!wake.waitForConnected(350))return false;
        return (wake.bytesAvailable()||wake.waitForReadyRead(1000))&&wake.readAll()=="shown";
    };
    // A slow first launch may own the lock before its window starts listening.
    if(!lock.tryLock(0)){
        if(activatePeer())return 0;
        for(int i=0;i<10&&lock.error()==QLockFile::LockFailedError;++i){
            if(lock.tryLock(200))break;
            if(activatePeer())return 0;
        }
    }
    if(!lock.isLocked()){
        if(!temp)QMessageBox::information(nullptr,"M&C","此账户的原生版已在运行或配置目录无法写入。请查看系统托盘。");
        return 2;
    }
#ifdef CINESYNC_ADDON_MANAGER
    // After test QML objects are destroyed, unlock the temporary DLL before
    // QTemporaryDir removes the profile. Resident providers stay loaded in production.
    auto releaseTestImage=qScopeGuard([]{AddonManager::releaseTestImage();});
#endif
#ifdef CINESYNC_ISOLATED
    // Separate beta profile: never attach to a running player or contend with the
    // installed browser bridge on first launch. Explicit later preferences win.
    if(!temp){
        QSettings testPrefs(base+"/native.ini",QSettings::IniFormat);
        for(auto key:{"sync/discover","webBridge"})if(!testPrefs.contains(key))testPrefs.setValue(key,false);
    }
#endif
    Desktop desktop(base);
#ifdef CINESYNC_ISOLATED
    if(smoke&&app.arguments().contains("--lab-home"))desktop.preference("homeSetupHidden",true);
#endif
#ifdef CINESYNC_ADDON_MANAGER
    std::unique_ptr<AddonManager> owner;
#endif
    // Shown before the modules and the main window are loaded, and gone after them.
    std::unique_ptr<Opening> opening;
    if(!smoke&&!demo&&app.platformName()!="offscreen"&&desktop.preferenceText("ui/opening")!="0"){
        opening=std::make_unique<Opening>(desktop.startPlace().rect,desktop.openingLook());
        QObject::connect(opening.get(),&Opening::finished,&app,[&opening]{opening.reset();},Qt::QueuedConnection);
        desktop.preference("ui/opened",true);
    }
    QQmlApplicationEngine qml;
#ifdef CINESYNC_LOCAL_ADDON
    app.setProperty("privateEdition",true);
    LocalAddon addon(base,qml,smoke||demo);
    qml.rootContext()->setContextProperty("localAddon",&addon);
#elif defined(CINESYNC_ADDON_MANAGER)
    owner=std::make_unique<AddonManager>(base,qml,smoke||demo);
    auto &manager=*owner;
    qml.rootContext()->setContextProperty("addonManager",&manager);
#endif
    qml.rootContext()->setContextProperty("desk",&desktop);
    qml.rootContext()->setContextProperty("screening",&desktop.room);
    qml.rootContext()->setContextProperty("voice",&desktop.voice);
    qml.rootContext()->setContextProperty("webPlayer",&desktop.web);
#ifdef CINESYNC_ADDON_MANAGER
    manager.bootstrap(&desktop,app.applicationDirPath()+"/addons");
#endif
    qml.load(QUrl("qrc:/Main.qml"));
    if (qml.rootObjects().isEmpty()) return 3;
    auto mainWindow=qobject_cast<QWindow*>(qml.rootObjects().first());
    if(!mainWindow)return 3;
    desktop.shell(mainWindow);
    // A room looks up what everybody has, so the library comes along with it.
    QObject::connect(&desktop.room,&Room::changed,mainWindow,[&desktop]{
        const auto library=desktop.workspace();
        if(library&&desktop.room.online()&&library->property("resting").toBool())QMetaObject::invokeMethod(library,"wake",Qt::QueuedConnection);
    });
    if(!temp){
        QObject::connect(&activator,&QLocalServer::newConnection,mainWindow,[&]{
            while(auto peer=activator.nextPendingConnection()){
                if(mainWindow->windowState()==Qt::WindowMinimized)
                    mainWindow->setWindowStates(mainWindow->windowStates()&~Qt::WindowMinimized);
                mainWindow->show();mainWindow->raise();mainWindow->requestActivate();
                peer->write("shown");peer->disconnectFromServer();peer->deleteLater();
            }
        });
        activator.listen(instanceName);
    }
    if(opening)opening->adopt(qobject_cast<QQuickWindow*>(mainWindow));
    if(mainWindow->property("startMaximized").toBool())mainWindow->showMaximized();else mainWindow->show();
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
        {
            const bool ok=!app.arguments().contains("--require-workspace")||desktop.workspace();
            QTimer::singleShot(260,&app,[&,ok]{
                auto window=qobject_cast<QQuickWindow*>(qml.rootObjects().first());
                if (!window) return app.exit(9);
                window->setProperty("mode",app.arguments().contains("--show-voice")?3:desktop.workspace()?0:4);
                if (app.arguments().contains("--show-room")) {
                    window->setProperty("roomOpen",true);
                    window->setProperty("mode",2);
                    if (desktop.betaBuild()&&app.arguments().contains("--preview")) {desktop.voice.preview();desktop.room.demo();}
                    else if (app.arguments().contains("--test-host")) desktop.room.host("本机","127.0.0.1",0);
                }
#ifdef CINESYNC_ISOLATED
                if(app.arguments().contains("--lab-home")){
                    desktop.preference("homeSetupHidden",true);
                    desktop.voice.preview();desktop.room.demo();
                    QTimer::singleShot(300,&app,[window]{window->setProperty("mode",4);});
                }
                if(app.arguments().contains("--lab-wide"))window->resize(1410,970);
                if(app.arguments().contains("--lab-search"))QTimer::singleShot(360,&app,[window]{
                    for(auto obj:window->findChildren<QObject*>("settingsSearch"))obj->setProperty("text","首页样式");
                });
                if(app.arguments().contains("--lab-simple")){desktop.leanOffered=true;desktop.preference("simpleHome",true);}
                if(app.arguments().contains("--lab-cards"))QTimer::singleShot(50,&app,[window]{
                    QMetaObject::invokeMethod(window,"manageHomeCards");
                });
#endif
                if(app.arguments().contains("--show-day"))desktop.preference("light",true);
                if(app.arguments().contains("--show-volume"))desktop.voice.preview();
                if(app.arguments().contains("--show-idle"))window->setProperty("mode",4);
                if(app.arguments().contains("--small"))window->resize(795,560);
                if(app.arguments().contains("--show-settings"))QMetaObject::invokeMethod(window,"preferences",Q_ARG(QVariant,QVariant(app.arguments().value(app.arguments().indexOf("--show-settings")+1).toInt())));
                QTimer::singleShot(580,&app,[&,ok,window]{
                    if(app.arguments().contains("--show-compact")&&!window->property("compact").toBool())QMetaObject::invokeMethod(window,"resizePanel");
                    if(app.arguments().contains("--show-connect"))QMetaObject::invokeMethod(window,"connection",Q_ARG(QVariant,QVariant(false)));
                    if(app.arguments().contains("--show-solo"))window->setProperty("theater",true);
                    if(app.arguments().contains("--show-voice"))window->setProperty("mode",3);
                    if(app.arguments().contains("--show-chat"))window->setProperty("previewChat",true);
                });
                if(app.arguments().contains("--show-server")||app.arguments().contains("--show-check")||app.arguments().contains("--show-msg")||app.arguments().contains("--show-update")||app.arguments().contains("--show-diag")||app.arguments().contains("--show-picture")||app.arguments().contains("--show-volume")){
                    QTimer::singleShot(600,&app,[&,ok]{
                        QTimer::singleShot(260,&app,[&,ok]{
                            auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                            if(!dlg)return app.exit(10);
                            bool good=dlg->windowFlags().testFlag(Qt::FramelessWindowHint)&&dlg->grab().save("native-preview.png");
                            dlg->reject();app.exit(ok&&good?0:4);
                        });
                        if(app.arguments().contains("--show-server"))desktop.voice.options("add");
                        else if(app.arguments().contains("--show-check"))desktop.shellOptions("check");
                        else if(app.arguments().contains("--show-msg"))QMessageBox::question(nullptr,"添加下载","确认添加到下载管理？");
                        else if(app.arguments().contains("--show-update"))desktop.shellOptions("update");
                        else if(app.arguments().contains("--show-diag"))desktop.voice.options("stats");
                        else if(app.arguments().contains("--show-volume"))desktop.voice.memberVolume(2);
                        else{extern bool pictureDialog(QImage,QString);pictureDialog(QImage(":/icon64.png"),"影厅");}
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
        }
    }else if(demo){
        desktop.voice.preview();emit desktop.showRoom();desktop.room.demo(app.arguments().value(app.arguments().indexOf("--demo")+1).toInt());
    }else{
#ifdef Q_OS_WIN
        const auto parent=legacyParent();
        upgrade::acknowledge();
        if(app.arguments().value(1)=="--upgrade-start"&&!QFileInfo::exists(app.applicationDirPath()+"/../.cinesync-install"))
            QTimer::singleShot(3500,&app,[parent,&app]{
                if(!parent.isEmpty()){
                    if(QMessageBox::question(nullptr,"首次升级","检测到 1.3.2 的启动位置。核验全部旧文件后继续使用此固定目录？\n"+QDir::toNativeSeparators(parent),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
                    if(prepareLegacy(app,parent)){app.quit();return;}
                }
                QMessageBox::information(nullptr,"首次升级","未能确认安装归属，已保留旧目录。请使用安装器选择固定目录。");
            });
#endif

        if(desktop.installed("sync")&&desktop.setting("webBridge"))desktop.web.enable(true);

    }
    // Only the program itself counts: its modules, the library and its pictures. Nobody
    // waits for the network or for a voice connection.
    if(opening)opening->loaded([&desktop,mainWindow]{
        const auto library=desktop.workspace();
        return (library&&library->property("working").toBool())||picturesLoading(qobject_cast<QQuickWindow*>(mainWindow));
    });
    return app.exec();
}
