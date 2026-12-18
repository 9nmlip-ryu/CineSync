#include "addon_manager.h"
#include "desktop.h"
#include <QFile>
#include <QFontDatabase>
#include <QInputDialog>
#include <QMessageBox>
#include <QNetworkReply>
#include <QQuickWindow>
#include <QQuickItem>
#include <QAbstractButton>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QtEndian>
#include <openssl/evp.h>

QByteArray moduleVerificationKey;
#define CHECK(c) do{if(!(c)){qCritical()<<"Failed"<<__LINE__<<#c;return 1;}}while(false)

// Model HTTPS responses in memory. No DNS, real server or production signing
// material is used by this test, even if a fixture has a malformed address.
class Reply final : public QNetworkReply {
    QByteArray body;
    qint64 offset=0;
public:
    Reply(QObject *owner,const QNetworkRequest &request,QByteArray data):QNetworkReply(owner),body(data){
        setRequest(request);setUrl(request.url());setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute,body.isEmpty()?404:200);
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0,this,[this]{emit readyRead();setFinished(true);emit finished();});
    }
    bool isSequential()const override{return true;}
    void abort()override{setError(OperationCanceledError,"cancel");}
    qint64 bytesAvailable()const override{return body.size()-offset+QNetworkReply::bytesAvailable();}
    qint64 readData(char *dest,qint64 length)override{
        qint64 n=qMin<qint64>(length,body.size()-offset);
        if(!n)return -1;
        memcpy(dest,body.constData()+offset,n);offset+=n;
        return n;
    }
};
class Catalog final : public QNetworkAccessManager {
public:
    QMap<QString,QByteArray> files;
    QByteArray newerIndex,newerArchive;
    QStringList requested;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        requested<<request.url().fileName();
        return new Reply(this,request,files.value(requested.last()));
    }
    void package(EVP_PKEY *key,const QByteArray &lib,QString name,int revision=1){
        QJsonObject file{{"name","provider.dll"},{"bytes",lib.size()},
             {"sha256",QString::fromLatin1(QCryptographicHash::hash(lib,QCryptographicHash::Sha256).toHex())}};
        QJsonObject manifest{{"format","cine-addon/1"},{"id",name},{"label",name},{"platform","win-x64"},
            {"serial",revision},{"qt",qVersion()},{"abi","qt-mingw64-v1"},{"files",QJsonArray{file}}};
        if(name.startsWith("lazy"))manifest["startup"]="demand";
        QByteArray body=QJsonDocument(manifest).toJson(QJsonDocument::Compact),sig(64,0);
        size_t n=sig.size();
        auto ctx=EVP_MD_CTX_new();
        if(!ctx||EVP_DigestSignInit(ctx,nullptr,nullptr,nullptr,key)!=1||
           EVP_DigestSign(ctx,reinterpret_cast<unsigned char*>(sig.data()),&n,
                reinterpret_cast<const unsigned char*>(body.constData()),body.size())!=1)qFatal("sign");
        EVP_MD_CTX_free(ctx);
        auto header=QJsonDocument(QJsonObject{{"body",QString::fromLatin1(body.toBase64())},
            {"sig",QString::fromLatin1(sig.toBase64())}}).toJson(QJsonDocument::Compact);
        QByteArray pack="CSA1";pack.resize(8);
        qToBigEndian<quint32>(header.size(),pack.data()+4);
        files[name+".json"]=header;
        files[name+".csaddon"]=pack+header+lib;
    }
};
static QQuickItem *panel(QObject *p){return p->property("panel").value<QQuickItem*>();}
static int run(QApplication &app,QString dir,Catalog &net,int stage){
    Desktop desk(dir);
    QQmlApplicationEngine qml;
    AddonManager manager(dir,qml,false,&net);
    auto c=qml.rootContext();
    c->setContextProperty("desk",&desk);
    c->setContextProperty("screening",&desk.room);
    c->setContextProperty("webPlayer",&desk.web);
    c->setContextProperty("voice",&desk.voice);
    c->setContextProperty("addonManager",&manager);
    qml.load(QUrl("qrc:/Main.qml"));
    CHECK(!qml.rootObjects().isEmpty());
    auto w=qobject_cast<QQuickWindow*>(qml.rootObjects().first());
    CHECK(w);
    desk.shell(w);w->show();
    manager.attach(w,nullptr);
    QString address;
    QTimer respond;
    QObject::connect(&respond,&QTimer::timeout,&app,[&]{
        if(auto in=qobject_cast<QInputDialog*>(app.activeModalWidget())){
            in->setTextValue(address);in->accept();
        }else if(auto msg=qobject_cast<QMessageBox*>(app.activeModalWidget())){
            if(auto yes=msg->button(QMessageBox::Yes))yes->click();
        }
    });
    respond.start(15);
    auto settle=[&]{return QTest::qWaitFor([&]{return !manager.busy();},6000);};
    if(!stage){
        CHECK(manager.providers().isEmpty());
        for(auto id:{"alpha","bravo"}){
            address=QString("https://fixtures.invalid/%1.json").arg(id);
            manager.subscribe();CHECK(settle());
        }
    }
    auto loaded=manager.providers();
    CHECK(loaded.size()==2);
    auto a=loaded[0].toMap()["plugin"].value<QObject*>(),b=loaded[1].toMap()["plugin"].value<QObject*>();
    CHECK(a&&b&&a!=b&&a->property("label")=="alpha"&&b->property("label")=="bravo");
    CHECK(panel(b)&&panel(b)->parentItem()->objectName()=="addonContainer-bravo");
    auto second=panel(b);
    if(stage){
        CHECK(manager.status().contains("alpha")&&manager.status().contains("已恢复"));
        QSettings prefs(dir+"/addon-host.ini",QSettings::IniFormat);
        CHECK(prefs.value("packages/alpha/current")==prefs.value("packages/alpha/previous"));
        CHECK(!panel(a)&&a->property("installed").toBool());
        CHECK(manager.subscriptions()==QStringList{"bravo"});
        address="https://fixtures.invalid/alpha.json";
        manager.subscribe();CHECK(settle());
        CHECK(manager.pending()==QStringList{"alpha"}&&!panel(a)&&panel(b)==second);
        CHECK(QMetaObject::invokeMethod(a,"setEnabled",Q_ARG(bool,true))&&panel(a));
        CHECK(panel(b)==second);
        CHECK(QMetaObject::invokeMethod(b,"openRequested")&&w->property("mode")==6);
        CHECK(QMetaObject::invokeMethod(b,"setInstalled",Q_ARG(bool,false)));
        CHECK(!panel(b)&&panel(a)&&w->property("mode")!=6);
        CHECK(QMetaObject::invokeMethod(b,"setInstalled",Q_ARG(bool,true))&&panel(b)&&panel(a));
        // A dormant signed package must not execute its factory, even to
        // create a sidebar entry. First use retains the original page ID.
        for(int n=0;n<8;++n){
            auto id="lazy"+QString::number(n);
            address="https://fixtures.invalid/"+id+".json";
            manager.subscribe();CHECK(settle());
            auto stub=manager.providers().last().toMap();
            CHECK(stub["id"]==id&&stub["dormant"].toBool()&&!stub["plugin"].value<QObject*>());
            CHECK(!QFileInfo::exists(dir+"/external/"+id+"/sidebar.qml"));
            manager.panelAction(id,false,false);CHECK(!manager.wake(id));
            manager.panelAction(id,false,true);
            CHECK(QMetaObject::invokeMethod(w,"openPage",Q_ARG(QVariant,stub["page"])));
            CHECK(w->property("mode")==stub["page"]&&QFileInfo::exists(dir+"/external/"+id+"/sidebar.qml"));
        }
        w->resize(795,560);QTest::qWait(170);
        auto viewport=w->findChild<QQuickItem*>("tabViewport");
        if(!qEnvironmentVariableIsEmpty("CINESYNC_TAB_TEST_IMAGE"))w->grabWindow().save(qEnvironmentVariable("CINESYNC_TAB_TEST_IMAGE"));
        CHECK(viewport&&viewport->width()>0&&viewport->property("contentX").toReal()>0);
        auto drag=[&](QPoint from,QPoint to){
            QTest::mousePress(w,Qt::LeftButton,Qt::NoModifier,from);
            QTest::mouseMove(w,to,40);
            QTest::mouseRelease(w,Qt::LeftButton,Qt::NoModifier,to);
            QTest::qWait(80);
        };
        auto last=viewport->mapToScene({viewport->width()-46,32}).toPoint();
        drag(last,last-QPoint(99,0));
        CHECK(w->property("openTabs").value<QJSValue>().toVariant().toList().at(6)==14);
        QTest::mouseClick(w,Qt::MiddleButton,Qt::NoModifier,last);
        CHECK(w->property("openTabs").value<QJSValue>().toVariant().toList().size()==7);
        auto invoke=[&](const char *op,int n){
            return QMetaObject::invokeMethod(w,op,Q_ARG(QVariant,QVariant(n)));
        };
        CHECK(invoke("togglePin",7)&&invoke("closeOthers",14));QTest::qWait(100);
        CHECK(w->property("mode")==14&&w->property("openTabs").value<QJSValue>().toVariant().toList().size()==2);
        auto active=manager.providers().last().toMap()["plugin"].value<QObject*>();
        auto stillLoaded=panel(active);
        w->requestActivate();CHECK(QTest::qWaitFor([&]{return w->isActive();},800));
        QTest::keyClick(w,Qt::Key_W,Qt::ControlModifier);QTest::qWait(100);
        CHECK(!active->property("foreground").toBool());
        CHECK(w->property("mode")==7&&panel(active)==stillLoaded&&!stillLoaded->isVisible());
        CHECK(invoke("openPage",14)&&stillLoaded->isVisible());
        CHECK(QTest::qWaitFor([&]{return active->property("foreground").toBool();}));
        auto fold=w->findChild<QQuickItem*>("foldModules"),entries=w->findChild<QQuickItem*>("moduleEntries");
        CHECK(fold&&entries&&QMetaObject::invokeMethod(fold,"clicked")&&!entries->isVisible());
        auto strip=w->findChild<QQuickItem*>("activeModules");
        auto more=w->findChild<QQuickItem*>("moreModules");
        auto lamp=w->findChild<QQuickItem*>("activity-alpha");
        CHECK(strip&&more&&lamp&&!lamp->isVisible()&&!more->isVisible());
        auto report=[](QObject *p,QString state,QString detail={}){
            return p->setProperty("railActivity",QVariantMap{{"state",state},{"detail",detail}});
        };
        auto sim=manager.providers();
        CHECK(report(a,"running","传输中")&&report(b,"busy","检查中"));
        QTest::qWait(80);
        // A Repeater gives its visual children the row as parentItem.
        auto icon=[&](QString key)->QQuickItem*{
            for(auto *i:strip->childItems())if(i->objectName()=="mini-"+key)return i;
            return nullptr;
        };
        CHECK(icon("alpha")&&icon("bravo")&&!more->isVisible()&&icon("alpha")->property("tip").toString().contains("传输中"));
        auto click=[&](QQuickItem *item,Qt::MouseButton button){
            QTest::mouseClick(w,button,Qt::NoModifier,item->mapToScene(item->boundingRect().center()).toPoint());
            QTest::qWait(50);
        };
        click(icon("alpha"),Qt::RightButton);
        CHECK(a->property("quickInvoked").toBool()&&w->property("mode")==14);
        click(icon("alpha"),Qt::LeftButton);
        CHECK(w->property("mode")==5&&w->property("entryFold").toBool());
        CHECK(report(a,"error","任务出错")&&icon("alpha")->property("tip").toString().contains("任务出错"));
        for(int i=2;i<sim.size();i++)CHECK(report(sim[i].toMap()["plugin"].value<QObject*>(),"running","运行中"));
        QTest::qWait(80);
        CHECK(more->isVisible()&&more->property("text").toString().startsWith("+"));
        CHECK(strip->width()<=strip->parentItem()->width()-34);
        click(more,Qt::LeftButton);
        auto popup=w->findChild<QObject*>("moduleOverflow");
        CHECK(popup&&popup->property("visible").toBool());
        auto view=popup->property("contentItem").value<QQuickItem*>();
        CHECK(view);
        QTest::qWait(120);
        auto delegate=view->property("currentItem").value<QQuickItem*>();
        CHECK(delegate&&delegate->isVisible());
        if(!qEnvironmentVariableIsEmpty("CINESYNC_RAIL_SHOT"))w->grabWindow().save(qEnvironmentVariable("CINESYNC_RAIL_SHOT"));
        click(delegate,Qt::LeftButton);
        CHECK(!popup->property("visible").toBool()&&w->property("mode").toInt()>6);
        for(int i=1;i<sim.size();i++)CHECK(report(sim[i].toMap()["plugin"].value<QObject*>(),""));
        CHECK(icon("alpha")&&!icon("bravo")&&!more->isVisible());
        CHECK(QMetaObject::invokeMethod(fold,"clicked")&&entries->isVisible());
        CHECK(lamp->isVisible()&&report(a,"")&&!lamp->isVisible());
        CHECK(invoke("openPage",14));
        CHECK(w->setProperty("entryHeight",110)&&entries->height()==110);
        auto divider=w->findChild<QQuickItem*>("moduleDivider");
        CHECK(divider);
        const auto point=divider->mapToScene(divider->boundingRect().center()).toPoint();
        drag(point,point-QPoint(0,32));
        CHECK(entries->height()>110&&desk.preferenceText("layout/entryHeight").toInt()>110);
        QList<int> cues;
        const auto observeCues=QObject::connect(&desk,&Desktop::cuePlayed,&desk,[&](bool in,int effect,int volume){
            if(volume>0)cues.append(in?effect:-effect);
        });
        desk.uiValue("notify/out",3);
        desk.room.host("Local","127.0.0.1",0);
        CHECK(QTest::qWaitFor([&]{return desk.room.online();},3000));
        CHECK(cues==QList<int>{1});
        desk.room.leave();
        CHECK(cues==QList<int>({1,-3}));
        desk.uiValue("notify/in",0);desk.uiValue("notify/out",0);
        desk.room.host("Local","127.0.0.1",0);
        CHECK(QTest::qWaitFor([&]{return desk.room.online();},3000));
        desk.room.leave();CHECK(cues.size()==2);
        QObject::disconnect(observeCues);
        return 0;
    }
    CHECK(manager.subscriptions().size()==2);
    CHECK(panel(a)&&panel(a)->parentItem()->objectName()=="addonContainer-alpha");
    auto first=panel(a);
    auto open=[&](QString button){
        auto entry=w->findChild<QQuickItem*>(button);
        if(!entry)return false;
        auto row=entry->property("item").value<QObject*>();
        return row&&QMetaObject::invokeMethod(row,"requested");
    };
    CHECK(open("addonEntry")&&w->property("mode")==5&&first->isVisible()&&!second->isVisible());
    CHECK(open("addonEntry-bravo")&&w->property("mode")==6&&!first->isVisible()&&second->isVisible());
    CHECK(open("addonEntry")&&panel(a)==first&&panel(b)==second);
    CHECK(QMetaObject::invokeMethod(w,"preferences",Q_ARG(QVariant,QVariant(11))));
    auto toggle=w->findChild<QQuickItem*>("toggleLocalAddon");
    auto other=w->findChild<QQuickItem*>("toggleLocalAddon-bravo");
    CHECK(toggle&&other&&toggle->isVisible()&&other->isVisible());
    auto settings=w->findChild<QQuickItem*>("addonSettings");
    auto noSettings=w->findChild<QQuickItem*>("addonSettings-bravo");
    CHECK(settings&&settings->isVisible()&&noSettings&&!noSettings->isVisible());
    CHECK(QMetaObject::invokeMethod(settings,"clicked")&&panel(a)->property("openedTab")==1);
    CHECK(w->property("mode")==5&&panel(a)==first&&panel(b)==second);
    CHECK(QMetaObject::invokeMethod(w,"preferences",Q_ARG(QVariant,QVariant(11))));
    CHECK(QMetaObject::invokeMethod(toggle,"clicked")&&!panel(a)&&panel(b)==second);
    CHECK(!settings->isVisible()&&toggle->isVisible());
    CHECK(w->property("mode")==6&&second->isVisible());
    CHECK(QMetaObject::invokeMethod(toggle,"clicked")&&panel(a)&&settings->isVisible()&&open("addonEntry"));
    CHECK(QMetaObject::invokeMethod(toggle,"clicked")&&!panel(a)&&panel(b)==second);
    net.requested.clear();
    net.files["alpha.json"]=net.files["bravo.json"];
    manager.refresh("");CHECK(settle());
    CHECK(net.requested.size()==2&&manager.status().contains("标识不一致")&&manager.status().contains("bravo"));
    // Download a new version with both modules attached. Break only the staged
    // version and verify the per-module fallback on a fresh engine next time.
    net.files["alpha.json"]=net.newerIndex;
    net.files["alpha.csaddon"]=net.newerArchive;
    net.requested.clear();
    manager.refresh("");CHECK(settle());
    CHECK(manager.pending()==QStringList{"alpha"}&&panel(b)==second&&!panel(a));
    CHECK(net.requested.join(",")=="alpha.json,alpha.csaddon,bravo.json");
    QSettings prefs(dir+"/addon-host.ini",QSettings::IniFormat);
    const auto digest=prefs.value("packages/alpha/current").toString();
    CHECK(digest.size()==64&&prefs.value("packages/alpha/previous")!=digest);
    QFile staged(dir+"/addon-host/"+digest+"/provider.dll");
    CHECK(staged.open(QFile::Append)&&staged.write("!")>0);staged.close();
    manager.unsubscribe("alpha");
    CHECK(manager.subscriptions()==QStringList{"bravo"}&&panel(b)==second);
    CHECK(!panel(a)&&panel(b)==second);
    return 0;
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    if(!qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")){
        QFontDatabase::addApplicationFont(qEnvironmentVariable("QT_QPA_FONTDIR")+"/msyh.ttc");
        app.setFont(QFont("Microsoft YaHei",10));
    }
    QQuickStyle::setStyle("Basic");app.setProperty("offlineArtwork",true);
    QTemporaryDir root;CHECK(root.isValid()&&app.platformName()=="offscreen");
    QFile fixture(app.arguments().value(1));CHECK(fixture.open(QFile::ReadOnly));
    QByteArray lib=fixture.readAll();
    auto key=EVP_PKEY_Q_keygen(nullptr,nullptr,"ED25519");
    unsigned char pub[32];size_t size=sizeof(pub);
    CHECK(key&&EVP_PKEY_get_raw_public_key(key,pub,&size)==1);
    moduleVerificationKey=QByteArray(reinterpret_cast<const char*>(pub),size).toHex();
    Catalog net;
    net.package(key,lib,"alpha",2);
    net.newerIndex=net.files["alpha.json"];net.newerArchive=net.files["alpha.csaddon"];
    net.package(key,lib,"alpha");net.package(key,lib,"bravo");
    for(int n=0;n<8;++n)net.package(key,lib,"lazy"+QString::number(n));
    EVP_PKEY_free(key);
    int result=run(app,root.path(),net,0);
    if(!result)result=run(app,root.path(),net,1);
    AddonManager::releaseTestImage();
    if(!result)qInfo()<<"PASS signed subscriptions, deferred first use, tab overflow, ordering, focus, sidebar, room cues, restart and rollback";
    return result;
}
