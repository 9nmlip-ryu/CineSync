#include "brand.h"
#include "desktop.h"
#include "mumble_wire.h"
#include "avatar_letters.h"
#include "dotglobe.h"
#include "voiceline.h"
#include "fx/layer.h"
#include "backdrop.h"
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDialog>
#include <QMenu>
#include <QMessageBox>
#include <QLineEdit>
#include <QPushButton>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QScopeGuard>
#include <QPointer>
#include <QSslKey>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpServer>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#define CHECK(c) do{if(!(c)){qCritical()<<"Failed"<<__LINE__<<#c;return false;}}while(false)

// Stands for the window of a player. Windows asks whether such a window exists.
struct PlayerWindow {
#ifdef Q_OS_WIN
    const quintptr id=reinterpret_cast<quintptr>(CreateWindowExW(0,L"STATIC",L"",0,0,0,1,1,HWND_MESSAGE,nullptr,nullptr,nullptr));
    ~PlayerWindow(){DestroyWindow(reinterpret_cast<HWND>(id));}
#else
    static inline quintptr made=76;
    const quintptr id=++made;
#endif
    Q_DISABLE_COPY(PlayerWindow)
    PlayerWindow()=default;
};

// Use the visual children, including controls created by Repeaters.
static QQuickItem *findVisible(QQuickItem *parent,const QString &name){
    if(!parent->isVisible())return nullptr;
    if(parent->objectName()==name||parent->property("text").toString()==name)return parent;
    for(auto item:parent->childItems())if(auto found=findVisible(item,name))return found;
    return nullptr;
}

// A TLS endpoint with two channels. Both connections start in Lobby and
// moves require a separate server acknowledgement, just as on a real server.
class SyncFormPeer final:public QTcpServer {
public:
    QSslSocket seed;
    QPointer<QSslSocket> peer;
    QByteArray buffer;
    int logins=0,requested=-1;
    bool renamed=false;
    void acknowledge(){
        peer->write(mumble::frame(9,mumble::num(1,1)+mumble::num(5,requested)));
    }
    void incomingConnection(qintptr descriptor) override {
        auto s=new QSslSocket(this);
        peer=s;buffer.clear();requested=-1;
        s->setSocketDescriptor(descriptor);
        s->setPrivateKey(seed.privateKey());s->setLocalCertificate(seed.localCertificate());
        s->setPeerVerifyMode(QSslSocket::QueryPeer);
        connect(s,&QSslSocket::readyRead,this,[this,s]{
            using namespace mumble;
            if(s!=peer)return;
            buffer+=s->readAll();
            while(buffer.size()>=6){
                const auto length=qFromBigEndian<quint32>(buffer.constData()+2);
                if(length>1024*1024||buffer.size()<6+length)return;
                const auto type=qFromBigEndian<quint16>(buffer.constData());
                Packet message;
                const bool valid=message.parse(buffer.mid(6,length));
                buffer.remove(0,6+length);
                if(!valid)continue;
                if(type==2){
                    if(message.text(1)!="Viewer"||message.text(2)!="fixture-only"){
                        s->write(frame(4,num(1,4)));continue;
                    }
                    ++logins;
                    s->write(frame(7,num(1,0)+str(3,"Lobby"))+
                             frame(7,num(1,8)+num(2,0)+str(3,renamed?"NewRoom":"Balcony"))+
                             frame(9,num(1,1)+str(3,"Viewer")+num(5,0))+
                             frame(5,num(1,1)));
                }else if(type==9&&message.n.contains(5))requested=int(message.n.value(5));
            }
        });
        s->startServerEncryption();
    }
};

struct VoiceChecks {
    static bool syncForm(){
        QTemporaryDir root;CHECK(root.isValid());
        SyncFormPeer server;CHECK(server.listen(QHostAddress::LocalHost,0));
        Voice seed(root.filePath("server.ini"),true);
        seed.endpoint="fixture";CHECK(seed.identity(&server.seed));
        Desktop desk(root.path());desk.room.discoverPlayers=false;
        desk.layoutValue("view-00",0);
        auto &v=desk.voice;
        const QString host="127.0.0.1",port=QString::number(server.serverPort());
        const auto id=v.profileKey(host,server.serverPort());
        CHECK(v.profiles().isEmpty());
        const auto pin=QString::fromLatin1(server.seed.localCertificate().digest(QCryptographicHash::Sha256).toHex(':').toUpper());
        bool restoring=false,wrongChannel=false;
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
            for(const auto &e:errors)warnings<<e.toString();
        });
        QObject::connect(&desk.room,&Room::changed,&engine,[&]{
            if(restoring&&desk.room.overMumble()&&v.syncBus().channel()!=8)wrongChannel=true;
        });
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(1400,1050);win->show();win->requestActivate();
        auto get=[&](QString name){return findVisible(win->contentItem(),name);};
        auto open=[&]{
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
            QTest::qWait(260);
            CHECK(get("roomStart")&&get("roomMethod"));
            return true;
        };
        auto click=[&](QString name){
            auto item=get(name);CHECK(item&&item->isEnabled());
            QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,item->mapToScene(item->boundingRect().center()).toPoint());
            return true;
        };
        const bool snapshots=qApp->arguments().contains("--snapshot");
        auto connectForm=[&]{
            CHECK(get("roomMethod")&&get("roomMethod")->property("currentIndex")==4);
            CHECK(get("createRoomNow")&&get("createRoomNow")->property("text")=="连接并进入");
            if(!v.profiles().isEmpty()){
                CHECK(get("syncServers")->property("profile")==id&&!get("syncHost")&&!get("syncPassword"));
                CHECK(get("savedSyncChannel")&&get("savedSyncChannel")->property("currentText")=="Balcony");
                return click("createRoomNow");
            }
            CHECK(get("syncHost")&&get("syncHost")->property("text")==host);
            CHECK(get("syncPort")&&get("syncPort")->property("text")==port);
            CHECK(get("syncNick")&&get("syncNick")->property("text")=="Viewer");
            CHECK(get("rememberSync")&&get("rememberSync")->property("checked").toBool());
            return click("createRoomNow");
        };
        // The list of the field 服务器: an entry by its key.
        auto choose=[&](QString key){
            auto box=get("syncServer");CHECK(box&&click("syncServer"));QTest::qWait(260);
            const auto rows=box->property("entries").toList();
            for(int i=0;i<rows.size();++i)if(rows[i].toMap()["key"]==key||rows[i].toMap()["text"]==key){
                for(int k=0;k<9&&box->property("highlightedIndex").toInt()!=i;++k)
                    QTest::keyClick(win,box->property("highlightedIndex").toInt()<i?Qt::Key_Down:Qt::Key_Up);
                CHECK(box->property("highlightedIndex")==i);
                QTest::keyClick(win,Qt::Key_Return);QTest::qWait(260);
                return true;
            }
            return false;
        };
        auto serverMenu=[&]{
            auto box=get("syncServer");CHECK(box&&box->isEnabled());
            QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,box->mapToScene(box->boundingRect().center()).toPoint());
            QTest::qWait(210);
            CHECK(get("编辑")&&get("复制地址")&&get("移除"));
            return true;
        };
        CHECK(open());
        get("roomMethod")->setProperty("currentIndex",4);
        QTest::qWait(80);
        CHECK(get("syncHost")&&get("syncPort")&&get("syncNick")&&get("syncPassword"));
        get("syncHost")->setProperty("text",host);get("syncPort")->setProperty("text",port);
        get("syncNick")->setProperty("text","Viewer");get("syncPassword")->setProperty("text","fixture-only");
        // The other card stays, whatever the way to connect.
        CHECK(get("roomInvitation")&&get("joinRoomNow")&&get("syncServer")&&!get("savedSyncChannel"));
        CHECK(click("rememberSync")&&connectForm());
        CHECK(QTest::qWaitFor([&]{return v.pending==pin;},3500));
        QTest::qWait(140);
        CHECK(server.logins==0&&get("createRoomNow")->property("text")=="已核对指纹，信任并连接"&&get("cancelCreate"));
        CHECK(click("createRoomNow"));
        CHECK(QTest::qWaitFor([&]{return desk.room.online();},5000));
        CHECK(server.logins==1&&v.syncOnly()&&v.current()==0&&desk.room.overMumble());
        // Only the time of the kind of use there was.
        CHECK(qAbs(v.profiles().first().toMap()["syncUsedAt"].toLongLong()-QDateTime::currentSecsSinceEpoch())<30);
        CHECK(!v.config.contains("profiles/"+id+"/usedAt")&&v.profiles().first().toMap()["usedAt"]==0);
        v.changeChannel(8);
        CHECK(QTest::qWaitFor([&]{return server.requested==8;},1500));
        server.acknowledge();
        CHECK(QTest::qWaitFor([&]{return v.current()==8&&desk.room.online();},4000));
        desk.room.leave();
        CHECK(QTest::qWaitFor([&]{return !v.online()&&!desk.room.connected();},1000));

        // The previous hidden fields cannot satisfy the saved profile check.
        // The server will reject a second login without the expected password.
        v.config.setValue("profiles/"+id+"/lastChannel","Voice only");
        restoring=true;
        if(qApp->arguments().contains("--home-ticket")){
            const int originPage=qApp->arguments().contains("--docked")?3:4;
            // Reuse the saved fixture only. The live server withholds the channel
            // acknowledgement so an accidental join of Lobby is observable.
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(originPage))));
            QTest::qWait(520);
            // The side bar leaves with the page, on a busy machine a little later.
            CHECK(QTest::qWaitFor([&]{return bool(get("channelCards"))==(originPage==3);},2000));
            CHECK(get("homeVoicePage")&&get("homeScreenPage")&&get("homeTicketJoin"));
            QPointer<QQuickItem> stub=get("homeTicketJoin");
            auto foyer=get("homeFoyer"),paper=get("homeTicketBody");
            CHECK(foyer&&paper);
            CHECK(click("homeRoomMethod"));QTest::qWait(160);
            CHECK(click("homeMethod_mumble"));QTest::qWait(100);
            CHECK(click("homePickChannel"));
            QTest::qWait(310);
            if(snapshots)CHECK(win->grabWindow().save("home-channel.png"));
            CHECK(get("homeVoiceChannel8")&&click("homeVoiceChannel8"));
            CHECK(click("homeVoiceSubmit"));QTest::qWait(280);
            CHECK(click("homeApplyTicket"));QTest::qWait(170);
            CHECK(get("homeTicketKind")&&get("homeTicketKind")->property("text")=="MUMBLE");
            CHECK(get("homeTicketName")&&get("homeTicketName")->property("text")==v.syncPreference(id)["channel"].toMap()["name"]);
            CHECK(!v.online()&&server.logins==1);
            if(snapshots)CHECK(win->grabWindow().save("home-ticket.png"));
            const auto ticketSize=paper->size();
            CHECK(!ticketSize.isEmpty());
            CHECK(click("homeTicketJoin"));
            CHECK(QTest::qWaitFor([&]{return server.logins==2&&server.requested==8;},3600));
            QTest::qWait(320);
            CHECK(v.current()==0&&v.syncOnly()&&!desk.room.connected()&&!wrongChannel);
            server.acknowledge();
            CHECK(QTest::qWaitFor([&]{return v.current()==8&&desk.room.online();},4000));
            CHECK(!wrongChannel&&desk.room.overMumble()&&!v.mic&&v.syncOnly());
            CHECK(win->property("mode")==originPage);
            QTest::qWait(900);
            // In the column the poster stands in the middle and follows the height of the card.
            if(originPage==4)CHECK(paper->size()==ticketSize);
            else CHECK(paper->height()>=148);
            if(snapshots)CHECK(win->grabWindow().save("home-admitted.png"));
            if(qApp->platformName()=="offscreen"){
                CHECK(click("homeInvite"));
                const QUrl channel(QApplication::clipboard()->text());
                CHECK(channel.scheme()=="mumble"&&channel.host()=="127.0.0.1"&&channel.userInfo().isEmpty());
                CHECK(!channel.hasQuery()&&!channel.hasFragment()&&!channel.path().isEmpty());
                CHECK(!v.copyChannelInvite(0)&&v.syncOnly()&&!v.mic);
            }
            CHECK(click("homeChooseSource"));QTest::qWait(320);
            CHECK(get("homeSourceFile")&&get("homeSourceClose"));
            if(snapshots)CHECK(win->grabWindow().save("home-source.png"));
            CHECK(click("homeSourceClose"));QTest::qWait(200);
            CHECK(win->property("mode")==originPage&&desk.room.online()&&v.syncOnly()&&!v.mic);
            desk.preference("embedPlayer",false);
            emit desk.showPlayback();CHECK(win->property("mode")==originPage);
#ifdef Q_OS_WIN
            desk.preference("embedPlayer",true);
            emit desk.showPlayback();CHECK(win->property("mode")==2);
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(originPage))));
            QTest::qWait(510);
#endif
            const bool animated=foyer->property("active").toBool();
            desk.layoutValue("view-00",1);
            CHECK(click("homeLeaveHall"));
            bool discarded=false,issued=false,tilted=false;
            QElapsedTimer timer;timer.start();
            do{
                QTest::qWait(12);
                CHECK(stub);
                if(foyer->property("replacing").toBool()){
                    CHECK(!stub->isEnabled());
                    if(foyer->property("retiring").toBool()){
                        CHECK(!issued&&!stub->isVisible()&&stub->opacity()<.01);
                        discarded=true;
                        if(paper->rotation()<-5&&paper->opacity()>.1)tilted=true;
                    }
                    if(foyer->property("issuing").toBool()&&paper->opacity()>.05){
                        CHECK(stub->isVisible()&&qAbs(stub->y()-paper->y()-paper->height())<1);
                        CHECK(qAbs(stub->opacity()-paper->opacity())<.01);
                        issued=true;
                    }
                }else if(!v.online()&&!desk.room.online()&&stub->isEnabled()&&stub->isVisible())break;
            }while(timer.elapsed()<2600);
            CHECK(!v.online()&&win->property("mode")==originPage&&!win->property("compact").toBool());
            CHECK(desk.preferenceText("layout/view-00")=="1");
            CHECK(!animated||(discarded&&tilted&&issued));
            CHECK(paper->size()==ticketSize);
            CHECK(stub->isEnabled()&&stub->isVisible()&&paper->opacity()>.99);
            CHECK(click("homeScreenPage"));CHECK(win->property("mode")==2);
            for(const auto &w:warnings)qWarning().noquote()<<w;
            CHECK(warnings.isEmpty());
            qInfo()<<"PASS homepage draft, verified TLS channel, confirmation barrier, no audio, source popup, explicit page link";
            return true;
        }
        CHECK(open());
        CHECK(get("syncServer")&&get("roomInvitation")&&!get("syncHost"));
        CHECK(!get("joinVoice")&&!get("roomAdvanced"));
        CHECK(connectForm());
        CHECK(QTest::qWaitFor([&]{return server.logins==2&&server.requested==8;},3000));
        QTest::qWait(240);
        CHECK(v.current()==0&&v.syncOnly()&&!desk.room.connected()&&!wrongChannel);
        server.acknowledge();
        CHECK(QTest::qWaitFor([&]{return v.current()==8&&desk.room.online();},4000));
        CHECK(!wrongChannel&&desk.room.overMumble()&&!v.mic);
        restoring=false;
        desk.room.leave();
        CHECK(QTest::qWaitFor([&]{return !v.online();},1000));
        // Reusing the ID for a differently named channel must pause. Only
        // a deliberate confirmation replaces the previously saved choice.
        server.renamed=true;
        CHECK(open()&&click("createRoomNow"));
        CHECK(QTest::qWaitFor([&]{return v.guard&&get("roomStart")&&!get("roomStart")->property("continueSync").toBool();},3500));
        CHECK(server.logins==3&&server.requested<0&&!desk.room.connected()&&v.current()==0);
        CHECK(v.syncPreference({})["channel"].toMap()["id"]==8);
        QTest::qWait(120);
        CHECK(get("syncLinked")&&get("changeSyncServer")&&get("syncChannel")&&get("createRoomNow")->property("text")=="在当前频道同步");
        CHECK(click("createRoomNow")&&QTest::qWaitFor([&]{return desk.room.online();},4500));
        CHECK(!v.guard&&v.syncPreference({})["channel"].toMap()["id"]==0);
        desk.room.leave();
        CHECK(QTest::qWaitFor([&]{return !v.online();},1000));
        CHECK(open()&&get("savedSyncChannel")&&get("savedSyncChannel")->property("currentText")=="Lobby");
        // The keyboard opens the list. Esc leaves everything as it was.
        get("syncServer")->forceActiveFocus();QTest::keyClick(win,Qt::Key_Down);QTest::qWait(260);
        CHECK(get("syncServer")->property("highlightedIndex")==0);
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(260);
        CHECK(get("syncServers")->property("profile")==id&&win->property("mode")==2);
        CHECK(choose("临时连接…"));
        CHECK(get("syncHost")&&get("syncNick")&&get("syncPassword")&&!get("savedSyncChannel"));
        get("syncPassword")->setProperty("text","do-not-reuse");
        CHECK(click("rememberSync"));
        get("syncNick")->forceActiveFocus();
        QTest::keyClick(win,Qt::Key_X);
        CHECK(get("syncPassword")->property("text").toString().isEmpty());
        CHECK(get("rememberSync")&&!get("rememberSync")->property("checked").toBool());
        CHECK(choose(id)&&!get("syncHost")&&get("savedSyncChannel"));
        // One filled key at a time.
        CHECK(get("createRoomNow")->property("kind")=="primary"&&get("joinRoomNow")->property("kind")=="outline");
        get("roomInvitation")->setProperty("text","cinesync://127.0.0.1:1/x");
        CHECK(get("createRoomNow")->property("kind")=="outline"&&get("joinRoomNow")->property("kind")=="primary");
        CHECK(QTest::qWaitFor([&]{return get("joinNickname")!=nullptr;},500));
        get("roomInvitation")->setProperty("text","");QTest::qWait(60);
        // The shared server editor must connect to the sync room, not audio.
        CHECK(serverMenu());
        QTimer::singleShot(200,&desk,[&]{
            auto box=qobject_cast<QDialog*>(qApp->activeModalWidget());
            if(!box)return;
            for(auto *button:box->findChildren<QPushButton*>())if(button->text()=="连接"){button->click();return;}
            box->reject();
        });
        CHECK(click("编辑")&&QTest::qWaitFor([&]{return desk.room.online();},5000));
        CHECK(server.logins==4&&v.syncOnly()&&!v.mic&&desk.room.overMumble());
        desk.room.leave();
        CHECK(QTest::qWaitFor([&]{return !v.online();},1000));
        CHECK(open());
        CHECK(v.config.value("profiles/"+id+"/lastChannel")=="Voice only");
        CHECK(v.syncPreference(id)["channel"].toMap()["name"]=="Lobby");
        // Add via the same deferred native dialog, without dialing.
        bool saved=false;
        QTimer::singleShot(1000,&desk,[&]{
            auto box=qobject_cast<QDialog*>(qApp->activeModalWidget());
            if(!box)return;
            const auto edits=box->findChildren<QLineEdit*>(QString(),Qt::FindDirectChildrenOnly);
            for(auto *edit:edits)if(edit->echoMode()==QLineEdit::Normal)edit->setText("studio.invalid");
            for(auto *button:box->findChildren<QPushButton*>())if(button->text()=="保存"){saved=true;button->click();return;}
            box->reject();
        });
        CHECK(choose("add")&&QTest::qWaitFor([&]{return saved&&v.profiles().size()==2;},2500));
        CHECK(!v.online()&&!v.socket);QTest::qWait(60);
        // The new one is chosen, but not connected to.
        CHECK(get("syncServers")->property("profile")==v.profileKey("studio.invalid",64738));
        CHECK(choose(id));
        const auto alt="profiles/"+v.profileKey("studio.invalid",64738)+"/";
        v.config.setValue(alt+"title","周末放映室");v.config.setValue(alt+"name","小林");
        v.config.setValue(alt+"syncChannel",QVariantMap{{"name","二号厅"},{"id",3}});
        v.config.setValue("profiles/"+id+"/title","星空影院");
        for(int i=1;i<=4;++i){
            auto h=QString("studio%1.example").arg(i);
            const auto k="profiles/"+v.profileKey(h,64738)+"/";
            v.config.setValue(k+"server",h);v.config.setValue(k+"port",64738);
            v.config.setValue(k+"name","小林");
            v.config.setValue(k+"title",QStringList{"深夜剧场","纪录片小组","朋友的客厅","动画放映社"}[i-1]);
        }
        // A different recent voice server must not replace the last sync card.
        v.config.setValue("server","studio.invalid");v.config.setValue("port",64738);
        emit v.profilesChanged();
        win->resize(1440,920);QTest::qWait(420);
        CHECK(open()&&get("syncServers")->property("profile")==id);
        // Newest first, those without a time behind them in their old order.
        const auto k1="profiles/"+v.profileKey("studio3.example",64738)+"/";
        v.config.setValue(k1+"syncUsedAt",QDateTime::currentSecsSinceEpoch()+60);emit v.profilesChanged();QTest::qWait(60);
        const auto entries=get("syncServer")->property("entries").toList();
        CHECK(entries.size()==8&&entries[0].toMap()["text"]=="朋友的客厅"&&entries[1].toMap()["key"]==id);
        CHECK(entries[0].toMap()["note"]=="今天"&&entries[3].toMap()["note"]==""&&entries[7].toMap()["key"]=="other");
        CHECK(get("syncServers")->property("profile")==id);
        if(snapshots)CHECK(win->grabWindow().save("sync-cards.png"));
        CHECK(serverMenu());
        if(snapshots)CHECK(win->grabWindow().save("sync-menu.png"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(200);
        auto both=[&](const char *what){
            auto join=get("joinRoomNow"),make=get("createRoomNow"),form=get("roomLobby");
            if(!join||!make||!form)return false;
            const auto view=form->mapRectToScene(form->boundingRect());
            const auto a=join->mapRectToScene(join->boundingRect()),b=make->mapRectToScene(make->boundingRect());
            qInfo()<<"Room form"<<what<<win->size()<<view<<a<<b;
            return a.width()>=60&&b.width()>=150&&view.adjusted(-1,-1,1,1).contains(a)&&view.adjusted(-1,-1,1,1).contains(b);
        };
        CHECK(both("wide"));
        for(const auto size:{QSize(1000,700),QSize(900,600),QSize(790,520),QSize(820,520)}){
            win->resize(size);QTest::qWait(360);CHECK(both("small"));
            auto server=get("syncServer"),method=get("roomMethod"),picker=get("syncServers");
            CHECK(server&&method&&picker);
            if(picker->property("flat").toBool()&&picker->width()<276){
                auto heading=get("createRoomHeading");
                CHECK(heading&&heading->isVisible()&&!heading->property("truncated").toBool());
                const auto a=method->mapRectToScene(method->boundingRect());
                const auto b=server->mapRectToScene(server->boundingRect());
                CHECK(a.width()>=85&&a.bottom()<=b.top()+1&&b.width()>=picker->width()-1);
            }
        }
        if(snapshots)CHECK(win->grabWindow().save("sync-narrow.png"));
        win->resize(1440,920);QTest::qWait(320);
        const auto profile=QVariantMap{{"id",v.profileKey("studio1.example",64738)}};
        CHECK(choose(profile["id"].toString())&&get("syncServers")->property("profile")==profile["id"]);
        CHECK(serverMenu());
        // This action is deferred. Confirm only inside the isolated test process.
        QTimer::singleShot(100,&desk,[] {
            if(auto box=qobject_cast<QMessageBox*>(qApp->activeModalWidget()))
                box->button(QMessageBox::Yes)->click();
        });
        CHECK(click("移除")&&QTest::qWaitFor([&]{return v.profiles().size()==5;},2500));
        CHECK(!v.config.contains("profiles/"+profile["id"].toString()+"/server"));
        CHECK(v.syncPreference({})["id"]==id);QTest::qWait(60);
        CHECK(get("syncServers")->property("profile")==id);
        for(int mode=0;mode<4;++mode){
            get("roomMethod")->setProperty("currentIndex",mode);QTest::qWait(70);
            CHECK(!get("syncServers")&&get("roomInvitation")&&get("roomAdvanced")&&get("createRoomNow")&&both("way"));
        }
        CHECK(QMetaObject::invokeMethod(win,"resizePanel"));QTest::qWait(400);
        CHECK(QMetaObject::invokeMethod(win,"connection",Q_ARG(QVariant,QVariant(true))));
        QTest::qWait(350);
        bool popup=false;
        for(auto window:qApp->allWindows())if(window->objectName()=="connectionWindow"&&window->isVisible()){
            auto pop=qobject_cast<QQuickWindow*>(window);CHECK(pop);
            auto field=findVisible(pop->contentItem(),"syncServer"),go=findVisible(pop->contentItem(),"createRoomNow");
            CHECK(field&&field->width()>180&&go&&go->mapToScene({0,0}).y()+go->height()<=pop->height());
            CHECK(findVisible(pop->contentItem(),"savedSyncChannel")&&go->property("text")=="连接并进入");
            if(snapshots)CHECK(pop->grabWindow().save("sync-mini.png"));
            pop->close();popup=true;
        }
        CHECK(popup&&server.logins==4&&!v.online()&&!desk.room.online());
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS sync form: remembered TLS login, restored channel after ACK, manual nickname isolation";
        return true;
    }
    static bool views(const QString &path,bool snapshots){
        CHECK(QGuiApplication::platformName()=="offscreen");
        Desktop desk(path);desk.room.discoverPlayers=false;desk.voice.preview();
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
            for(const auto &e:errors)warnings<<e.toString();
        });
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
        ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        const auto screen=win->screen()->geometry();
        const int full=qMin(1180,qMax(790,screen.width()));
        win->setProperty("autoFoldChannels",false);
        win->setGeometry(screen.right()+1-full,32,full,700);
        win->show();win->requestActivate();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
        QTest::qWait(330);
        auto get=[&](QString name){return findVisible(win->contentItem(),name);};
        auto active=[&]{return win->property("viewChanging").toBool();};
        auto click=[&](QString name){
            auto b=get(name);if(!b)return false;
            QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,b->mapToScene(b->boundingRect().center()).toPoint());
            QTest::mouseMove(win,QPoint(1,1));
            return true;
        };
        const bool still=win->property("motionReduced").toBool();
        auto bounds=[&](int width,int minimum){
            qInfo()<<"window bounds"<<win->geometry()<<"minimum"<<win->minimumWidth()<<win->minimumHeight();
            return win->minimumWidth()==minimum&&win->minimumHeight()==520&&win->width()==width&&
                win->height()==700&&win->y()==32&&qAbs(win->x()+width-screen.right()-1)<=1;
        };
        auto settle=[&](QString name){
            bool middle=false;
            // Save only this synthetic offscreen scene. Compress after the
            // transition to keep PNG encoding out of the measured intervals.
            QVector<QImage> frames;
            QElapsedTimer elapsed;elapsed.start();
            for(int frame=0;frame<60;++frame){
                auto page=get("pageContent"),side=get("channelSidebar");
                if(active()&&page&&side){
                    CHECK(qAbs(page->x()-side->mapToScene({side->width(),0}).x())<1.1);
                    if(name.startsWith("panel")){
                        CHECK(qAbs(win->x()+win->width()-screen.right()-1)<=1);
                        if(win->width()>315&&win->width()<full)middle=true;
                    }else if(page->x()>0&&page->x()<78+306)middle=true;
                }
                // Cinema mode gives the whole page to the main card: the panel and the
                // rail of the page go, nothing sticks out of the page on the way.
                if(name.startsWith("cinema")){
                    auto chat=get("roomChatCard"),stage=get("roomStage");
                    // A narrow page keeps the panel and hides the chat.
                    CHECK(stage&&(chat||!win->property("theaterOnly").toBool()));
                    if(chat)CHECK(chat->x()>=-1&&chat->x()+chat->width()<=stage->width()+1);
                    if(!active()){
                        const bool in=win->property("theaterOnly").toBool();
                        CHECK(QTest::qWaitFor([&]{
                            auto hall=get("roomPanel"),strip=get("roomStrip");
                            if(in)return !hall&&!strip&&qAbs(chat->width()-stage->width())<=1;
                            return hall&&strip&&(!get("roomChatCard")||qAbs(qMax(hall->x()-chat->x()-chat->width(),chat->x()-hall->x()-hall->width())-10)<=1);
                        },1500));
                    }
                }
                qInfo()<<"view"<<name<<elapsed.elapsed()<<win->geometry()<<(page?page->x():-1)<<active();
                if(snapshots)frames.append(win->grabWindow());
                if(!active())break;
                QTest::qWait(snapshots?9:15);
            }
            CHECK(!active()&&(still||middle));
            if(snapshots){
                for(int i=0;i<frames.size();++i)
                    CHECK(frames[i].save(QString("%1-%2.png").arg(name).arg(i,2,10,QChar('0'))));
                QTest::qWait(320);
                CHECK(win->grabWindow().save(name+"-end.png"));
            }
            return true;
        };
        if(snapshots)CHECK(win->grabWindow().save("panel-start.png"));
        CHECK(click("panelButton")&&settle("panel-in"));
        CHECK(bounds(315,260)&&win->property("compact").toBool()&&!get("pageContent"));
        CHECK(click("panelButton")&&settle("panel-out"));
        CHECK(bounds(full,790)&&!win->property("compact").toBool());
        CHECK(click("panelButton"));QTest::qWait(75);
        CHECK(QMetaObject::invokeMethod(win,"resizePanel"));
        CHECK(QTest::qWaitFor([&]{return !active();},900));
        CHECK(bounds(full,790)&&win->property("sideWidth")==315&&!win->property("compact").toBool());
        desk.room.host("小林","127.0.0.1",0);
        CHECK(QTest::qWaitFor([&]{return desk.room.online();},2000));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(320);
        if(snapshots)CHECK(win->grabWindow().save("cinema-start.png"));
        CHECK(click("theaterToggle")&&settle("cinema-in"));
        CHECK(bounds(full,560)&&win->property("theaterOnly").toBool()&&!get("navRail")&&get("pageContent")&&get("pageContent")->x()==0);
        {
            // The rails come over the picture at the very edge and leave again. The page
            // keeps its size, and nothing of it is saved.
            const auto width=get("roomChatCard")->width(),bar=get("playbackCard")->height();
            CHECK(bar==50&&!desk.setting("hallPlayerFold")&&!desk.setting("hallMembersFold"));
            auto out=[&](const char *name,bool on){return QTest::qWaitFor([&]{return !!get(name)==on;},1500);};
            auto over=[&](qreal x){QTest::mouseMove(win,QPoint(int(x),400));QTest::qWait(30);QTest::mouseMove(win,QPoint(int(x),401));};
            over(win->width()/2);QTest::qWait(200);CHECK(!get("navRail")&&!get("roomStrip"));
            over(40);QTest::qWait(250);CHECK(!get("navRail"));
            over(2);CHECK(out("navRail",true)&&!get("roomStrip"));
            QTest::qWait(250);CHECK(get("navRail")->mapToScene({0,0}).x()==0&&get("navRail")->width()==78);
            over(50);QTest::qWait(700);CHECK(get("navRail")&&get("roomChatCard")->width()==width);
            over(win->width()/2);CHECK(out("navRail",false));
            over(win->width()-3);CHECK(out("roomStrip",true)&&!get("navRail"));
            QTest::qWait(250);
            // An entry shows its page beside the rail, which waits for it.
            auto seats=get("seatsTab");CHECK(seats);
            const auto at=seats->mapToScene(seats->boundingRect().center()).toPoint();
            QTest::mouseMove(win,at);QTest::qWait(40);QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,at);
            auto preview=win->findChild<QObject*>("roomPreview");
            CHECK(preview&&QTest::qWaitFor([&]{return preview->property("visible").toBool();},800)&&!get("roomPanel"));
            QTest::qWait(700);CHECK(get("roomStrip"));
            over(win->width()/3);
            CHECK(QTest::qWaitFor([&]{return !preview->property("visible").toBool();},1500)&&out("roomStrip",false));
            CHECK(get("roomChatCard")->width()==width&&!desk.setting("hallMembersFold"));
            // The player can be opened for this once.
            auto unfold=[&]{auto page=get("roomStage")->parentItem()->parentItem();page->setProperty("barOpen",true);};
            unfold();CHECK(QTest::qWaitFor([&]{return get("playbackCard")->height()>100;},1000)&&!desk.setting("hallPlayerFold"));
        }
        QTest::keyClick(win,Qt::Key_Escape);
        CHECK(settle("cinema-out")&&!win->property("theaterOnly").toBool());
        CHECK(get("navRail")&&get("channelSidebar")&&bounds(full,790));
        // Default auto-fold should settle without a second slide after a
        // view change. Check the shared edge and a second, user-sized panel.
        win->setProperty("autoFoldChannels",true);
        QTest::qWait(270);
        CHECK(!get("channelSidebar")&&get("pageContent")&&get("pageContent")->x()==78);
        CHECK(click("panelButton")&&QTest::qWaitFor([&]{return !active();},900)&&bounds(315,260));
        win->setGeometry(screen.right()+1-380,32,380,700);
        CHECK(QMetaObject::invokeMethod(win,"resizePanel"));
        CHECK(QTest::qWaitFor([&]{return !active();},900)&&bounds(full,790));
        CHECK(!win->property("channelSliding").toBool()&&win->property("sideWidth")==380);
        CHECK(!get("channelSidebar")&&get("pageContent")&&get("pageContent")->x()==78);
        // Even an idle/voice scene configured to be mini must not steal an exit.
        const bool captureExit=qApp->arguments().contains("--exit-snapshot");
        desk.layoutValue("view-00",1);desk.layoutValue("view-10",1);
        const auto beforeExit=win->geometry();
        desk.room.leave();QTest::qWait(370);
        CHECK(win->property("mode")==2&&get("roomLobby")&&get("roomStart"));
        CHECK(desk.voice.online()&&!active()&&win->geometry()==beforeExit);
        if(captureExit)CHECK(win->grabWindow().save("exit-room.png"));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::qWait(280);
        desk.voice.leave();QTest::qWait(450);
        CHECK(win->property("mode")==3&&get("voiceStart")&&!desk.voice.online());
        CHECK(!active()&&win->geometry()==beforeExit&&!win->property("compact").toBool());
        if(captureExit)CHECK(win->grabWindow().save("exit-voice.png"));
        auto hostHere=[&]{
            desk.room.host("本机","127.0.0.1",0);
            CHECK(QTest::qWaitFor([&]{return desk.room.online();},2500));
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
            QTest::qWait(320);
            return true;
        };
        CHECK(hostHere()&&click("theaterToggle"));QTest::qWait(330);
        CHECK(win->property("theaterOnly").toBool());
        desk.room.leave();QTest::qWait(380);
        CHECK(win->property("mode")==2&&win->property("theaterOnly").toBool());
        CHECK(win->geometry()==beforeExit&&get("roomLobby")&&get("theaterToggle"));
        if(captureExit)CHECK(win->grabWindow().save("exit-theater.png"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(320);
        CHECK(!win->property("theaterOnly").toBool()&&get("navRail"));
        // Leaving the session must not overwrite the saved in-room view.
        // Rejoining restores theatre. Exit it explicitly before testing mini.
        CHECK(desk.preferenceText("layout/view-01")=="2"&&hostHere());
        CHECK(win->property("theaterOnly").toBool()&&click("theaterToggle"));
        QTest::qWait(320);
        CHECK(click("panelButton"));QTest::qWait(350);
        const auto mini=win->geometry();
        CHECK(win->property("compact").toBool());
        desk.layoutValue("view-00",0);
        desk.room.leave();QTest::qWait(380);
        CHECK(win->property("compact").toBool()&&win->geometry()==mini&&win->property("mode")==2);
        qInfo()<<"PASS disconnect retains room, voice, theatre and mini layouts";
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS full, compact, right edge, reversal, theatre and Escape";
        return true;
    }
    // Closing the window and going somewhere without a name.
    static bool leaving(const QString &path){
        {QSettings old(path+"/native.ini",QSettings::IniFormat);old.setValue("nickname","我");}
        Desktop desk(path);
        auto &v=desk.voice;auto &r=desk.room;r.discoverPlayers=false;
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&r);ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(1360,810);win->show();win->requestActivate();
        desk.primary=win;
        auto box=[&](const char *name){return win->findChild<QObject*>(name);};
        auto open=[&](const char *name){auto o=box(name);return o&&o->property("visible").toBool();};
        auto find=[&](const char *name){return findVisible(win->contentItem(),name);};
        auto press=[&](const char *name){auto o=find(name);return o&&QMetaObject::invokeMethod(o,"clicked");};
        auto wait=[&](auto f){return QTest::qWaitFor(f,2000);};
        // ---- the name
        CHECK(win->property("nickname").toString().isEmpty()&&!desk.prefs.contains("nickname"));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        CHECK(wait([&]{return bool(find("roomStart"));}));
        auto start=find("roomStart");
        start->setProperty("addresses",QStringList{"127.0.0.1"});
        auto go=[&]{return QMetaObject::invokeMethod(start,"start",Q_ARG(QVariant,false));};
        auto cancel=[&](const char *name){return QMetaObject::invokeMethod(box(name),"close")&&wait([&]{return !open(name);});};
        // Not named: asked first. Turned down: nobody connects and no name is made up.
        CHECK(QMetaObject::invokeMethod(start,"openRoom",Q_ARG(QVariant,false),Q_ARG(QVariant,"lan")));
        CHECK(go()&&wait([&]{return open("nameAsk");})&&!r.connected());
        CHECK(!find("decisionMain")->isEnabled()&&cancel("nameAsk"));
        CHECK(!r.connected()&&win->property("nickname").toString().isEmpty());
        CHECK(go()&&wait([&]{return open("nameAsk");}));
        find("nameField")->setProperty("text"," 小九 ");
        CHECK(find("decisionMain")->isEnabled()&&press("decisionMain"));
        CHECK(win->property("nickname")=="小九"&&desk.prefs.value("nickname")=="小九"&&find("roomNickname")&&find("roomNickname")->property("text")=="小九");
        CHECK(wait([&]{return !open("nameAsk");}));
        r.leave();QTest::qWait(200);
        // With a name nobody is asked again.
        CHECK(go());QTest::qWait(250);CHECK(!open("nameAsk"));r.leave();QTest::qWait(200);
        // ---- closing
        bool ready=true;desk.trayReady=[&]{return ready;};
        CHECK(desk.closingWay()=="ask");
        auto shut=[&]{const bool gone=win->close();QTest::qWait(60);return gone;};
        CHECK(!shut()&&wait([&]{return open("quitAsk");})&&win->isVisible());
        CHECK(find("decisionOther")&&find("quitKeep")&&cancel("quitAsk")&&win->isVisible());
        // Only this time: the next one asks again, the window comes back with its sign.
        CHECK(!shut()&&wait([&]{return open("quitAsk");})&&press("decisionOther"));
        CHECK(!win->isVisible()&&win->property("inTray").toBool()&&desk.closingWay()=="ask");
        win->show();QTest::qWait(200);
        // Kept: no question any more.
        CHECK(!shut()&&wait([&]{return open("quitAsk");}));
        find("quitKeep")->setProperty("checked",true);CHECK(press("decisionOther"));
        CHECK(!win->isVisible()&&desk.closingWay()=="tray"&&desk.prefs.value("tray").toBool());
        win->show();QTest::qWait(200);
        CHECK(!shut()&&!win->isVisible()&&!open("quitAsk"));
        win->show();QTest::qWait(200);
        // Gone for good, but not with a room that others are in.
        desk.setClosing("quit");CHECK(desk.closingWay()=="quit"&&!desk.prefs.value("tray").toBool());
        // ---- where the film stands does not change with the room
        QQmlComponent part(&engine);
        part.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Item {
    property bool open:false
    property string log
    property alias on:choice.on
    B.EmbedChoice {id:choice;objectName:"choice";film:()=>open;onChosen:(seated,on)=>log+=(seated?"r":"a")+(on?"1":"0")}
})QML",QUrl("qrc:/choice.qml"));
        std::unique_ptr<QObject> holder(part.create());CHECK(holder);
        auto place=holder->findChild<QObject*>("choice");CHECK(place);
        auto on=[&]{return holder->property("on").toBool();};
        for(bool room:{false,true})for(bool alone:{false,true})for(bool now:{false,true}){
            place->setProperty("seated",false);place->setProperty("inRoom",room);place->setProperty("alone",alone);
            holder->setProperty("open",true);place->setProperty("wanted",now);
            for(int i=0;i<4;++i){place->setProperty("seated",i%2==0);CHECK(on()==now);}
            // Nothing open: the habits count, and a page that shows the picture keeps it.
            holder->setProperty("open",false);place->setProperty("wanted",now);
            place->setProperty("seated",true);CHECK(on()==(room||now));
            place->setProperty("seated",false);CHECK(on()==alone);
            holder->setProperty("open",true);place->setProperty("wanted",now);
            place->setProperty("mini",true);CHECK(!on());place->setProperty("mini",false);CHECK(on()==now);
        }
        CHECK(holder->property("log").toString().isEmpty());
        place->setProperty("wanted",false);
        CHECK(QMetaObject::invokeMethod(place,"toggle")&&on()&&holder->property("log")=="a1");
        place->setProperty("alone",true);place->setProperty("alone",false);CHECK(!on());
        // A player that a room had found goes on in the page after leaving it.
        r.demo(3);CHECK(wait([&]{return r.online();}));
        CHECK(!win->property("hosting").toBool()&&desk.wasSeated);
        const PlayerWindow first,second,third;
        desk.roomFilm={first.id,"/films/a.mkv"};desk.snap.window=first.id;
        r.leave();CHECK(!desk.wasSeated&&desk.watching.window==first.id&&desk.watching.path=="/films/a.mkv"&&desk.filmOpen());
        desk.watching={};desk.snap.window=0;desk.remember.stop();
        r.demo(3);CHECK(wait([&]{return r.online();})&&!desk.roomFilm.window);
        desk.roomFilm={second.id,"/films/b.mkv"};
        r.leave();CHECK(!desk.watching.window);          // in its own window: left alone
        r.demo(3);CHECK(wait([&]{return r.online();}));
        // Somebody else shows a film: is it the one in the page? A real room over the loopback.
        r.leave();QTest::qWait(50);desk.roomFilm={};
        Room host;
        const QVariantMap other{{"title","银河铁道之夜"},{"year","1985"},{"ep",""},{"duration",6400},{"bytes",12345},{"sample",QString(64,'a')},{"path","/films/host.mkv"}};
        const auto show=[&](QVariantMap movie){host.useSimulator({true,true,60,6400,70});host.opened(host.beginOpen(),movie,1,true);};
        const auto enter=[&](const QString &path,bool playing){
            r.leave();host.leave();QTest::qWait(50);
            host.host("主控","127.0.0.1",0);
            if(!wait([&]{return host.online();}))return false;
            if(playing)show(other);
            desk.watching={third.id,path};desk.snap.window=third.id;
            r.join("小九",host.invitation());
            return wait([&]{return r.online()&&!r.leading();})&&(!playing||wait([&]{return !r.hint.isEmpty();}));
        };
        CHECK(enter("/films/午夜列车.mkv",true));
        CHECK(r.onHold()&&wait([&]{return open("filmAsk");})&&desk.embedTarget().window==third.id);
        CHECK(desk.filmQuestion()["own"]=="午夜列车"&&desk.filmQuestion()["room"]=="银河铁道之夜");
        CHECK(QMetaObject::invokeMethod(box("filmAsk"),"close"));
        CHECK(wait([&]{return !open("filmAsk")&&!r.onHold();})&&desk.filmQuestion().isEmpty());
        // Later changes of the room follow the usual rules.
        auto next=other;next["title"]="别的片子";show(next);
        CHECK(wait([&]{return r.hint["title"]=="别的片子";}));QTest::qWait(60);CHECK(!open("filmAsk")&&!r.onHold());
        CHECK(enter("/films/[Group] 银河铁道之夜 (1985) [1080p].mkv",true));
        QTest::qWait(60);CHECK(!open("filmAsk")&&!r.onHold());
        // Nothing shown yet: asked when the first film is.
        CHECK(enter("/films/别的.mkv",false));QTest::qWait(60);CHECK(!open("filmAsk"));
        show(other);CHECK(wait([&]{return open("filmAsk");}));
        CHECK(press("decisionOther")&&!desk.watching.window&&r.onHold());
        CHECK(QTest::qWaitFor([&]{return !r.onHold();},2500));
        CHECK(enter("/films/别的.mkv",true)&&wait([&]{return open("filmAsk");}));
        r.leave();CHECK(wait([&]{return !open("filmAsk");})&&!r.onHold());
        host.leave();
        // The same episode or another one.
        r.hint=movieHint(other);r.hint["ep"]="S01E05";
        for(const auto &same:{"银河铁道之夜 S01E05.mkv","[A] 银河铁道之夜 - 05 [x].mkv","银河铁道之夜 第5话.mkv"})CHECK(r.sameFilm(same));
        for(const auto &not_:{"银河铁道之夜 S01E06.mkv","银河铁道之夜 第15话.mkv","银河铁道之夜 - 06.mkv","别的 S01E05.mkv"})CHECK(!r.sameFilm(not_));
        r.hint={};desk.watching={};desk.snap.window=0;desk.roomFilm={};desk.remember.stop();
        v.preview();v.previewing=false;
        r.leave();QTest::qWait(100);
        CHECK(shut()&&!win->isVisible());
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS the name is asked for once, closing asks, remembers and comes back";
        return true;
    }
    // The chats of the cards and of the watch page, in the real window. All data is
    // made up and nothing is connected: what would be sent is only written down.
    static bool cardTalk(const QString &path){
        Desktop desk(path);
        auto &v=desk.voice;auto &r=desk.room;
        r.discoverPlayers=false;v.preview();
        v.users[1].name="小九";v.channels[0]="周末闲聊";
        v.users[2].name="Yuki";v.users[2].channel=v.users[1].channel;v.speaking.clear();
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&r);ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(1360,810);win->show();win->requestActivate();
        auto page=[&](int n){return QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(n)));};
        auto get=[&](const char *name){return findVisible(win->contentItem(),name);};
        auto click=[&](const char *name){
            auto b=get(name);if(!b)return false;
            QTest::mouseClick(win,Qt::LeftButton,{},b->mapToScene(b->boundingRect().center()).toPoint());return true;
        };
        // Fields one could type into, over the whole window.
        std::function<int(QQuickItem*)> fields=[&](QQuickItem *item){
            if(!item->isVisible()||!item->isEnabled()||item->opacity()<.01)return 0;
            int n=item->objectName()=="voiceMessage"||item->objectName()=="movieMessage";
            for(auto c:item->childItems())n+=fields(c);
            return n;
        };
        auto shown=[&]{return fields(win->contentItem());};
        auto sent=[&](int peer){QStringList out;for(auto &m:v.chat)if(m.toMap()["mine"].toBool()&&m.toMap()["peer"].toInt()==peer)out<<m.toMap()["body"].toString();return out;};
        auto text=[&](const char *field){auto f=get(field);return f?f->property("text").toString():QString("-");};
        auto type=[&](const char *field,const QString &line){auto f=get(field);if(f)f->setProperty("text",line);return bool(f);};
        auto enter=[&](const char *field){auto f=get(field);if(!f)return false;f->forceActiveFocus();QTest::keyClick(win,Qt::Key_Return);return true;};
        CHECK(page(2));QTest::qWait(900);
        // The watch page without a room has no chat of its own.
        CHECK(click("foldRoomCard"));QTest::qWait(600);
        // With the other one folded the voice card is tall enough for its chat, which starts open.
        CHECK(get("voiceCardTalk")&&shown()==1&&text("voiceMessage").isEmpty());
        CHECK(type("voiceMessage","给频道的草稿"));
        // The draft belongs to the conversation, on whichever page it is.
        CHECK(page(3));QTest::qWait(900);
        CHECK(shown()==1&&text("voiceMessage")=="给频道的草稿");
        v.privateChat(2);QTest::qWait(60);
        CHECK(text("voiceMessage").isEmpty()&&type("voiceMessage","给 Yuki 的草稿"));
        CHECK(page(2));QTest::qWait(900);
        CHECK(shown()==1&&text("voiceMessage")=="给 Yuki 的草稿");
        CHECK(enter("voiceMessage"));QTest::qWait(60);
        CHECK(sent(2)==QStringList{"给 Yuki 的草稿"}&&sent(-1).isEmpty()&&text("voiceMessage").isEmpty());
        v.privateChat(-1);QTest::qWait(60);
        CHECK(text("voiceMessage")=="给频道的草稿");
        // Put away it stays away, also when something new arrives.
        CHECK(click("voiceTalkKey"));QTest::qWait(500);
        CHECK(shown()==0&&desk.setting("cardTalkOffVoice"));
        v.post("Yuki","在吗",-1);QTest::qWait(300);
        CHECK(shown()==0&&v.unread.value(-1)==1);
        // While the key carries a number it leads to what is new, in the floating chat.
        CHECK(click("voiceTalkKey")&&QTest::qWaitFor([&]{return get("floatChat")&&!v.unread.value(-1);},2000));
        CHECK(desk.setting("cardTalkOffVoice"));
        QTest::qWait(400);CHECK(click("floatClose")&&QTest::qWaitFor([&]{return !get("floatChat");},2000));
        CHECK(click("voiceTalkKey"));QTest::qWait(500);
        CHECK(shown()==1&&!desk.setting("cardTalkOffVoice")&&!v.unread.value(-1));
        // With a private chat open, a line for the channel goes to the channel. So
        // does an answer, and neither is taken for the private one.
        v.privateChat(2);
        const auto line=v.channelMessages().last().toMap()["lineId"].toString();
        CHECK(v.submit("只给频道",true)&&v.replyTo("回答频道",line,"Yuki · 在吗",true));
        CHECK(sent(-1)==(QStringList{"只给频道","回答频道"})&&sent(2).size()==1);
        CHECK(!v.replyTo("不该发出",line,"Yuki · 在吗")&&sent(2).size()==1);
        v.privateChat(-1);
        // ---- a message nobody is looking at. In the column it comes and goes.
        CHECK(click("voiceTalkKey"));QTest::qWait(500);
        CHECK(shown()==0&&!get("messageNote"));
        // A private one shows up like the others and opens its own chat.
        v.post("Yuki","悄悄话",2);
        CHECK(QTest::qWaitFor([&]{return get("messageNote")&&get("messageNote")->opacity()>.99;},1500));
        CHECK(v.unread.value(2)==1&&get("messageNote")->property("secret").toBool());
        QTest::qWait(350);
        CHECK(click("messageNote")&&QTest::qWaitFor([&]{return !v.unread.value(2)&&!get("messageNote");},2500));
        CHECK(get("floatChat")&&v.beside()==2&&v.info()["peer"].toInt()==-1&&win->property("mode")==2);
        QTest::qWait(400);CHECK(click("floatClose")&&QTest::qWaitFor([&]{return !get("floatChat")&&v.beside()==-1;},2000));
        CHECK(shown()==0);
        v.post("小九","自己说的",-1,{},true);QTest::qWait(400);
        CHECK(!get("messageNote"));
        v.post("Yuki","周六还有人吗",-1);
        CHECK(QTest::qWaitFor([&]{return get("messageNote")&&get("messageNote")->opacity()>.99;},1500));
        CHECK(get("messageNote")->property("said").toMap()["text"]=="周六还有人吗");
        QTest::qWait(350);
        CHECK(click("messageNote")&&QTest::qWaitFor([&]{return get("floatChat")&&!get("messageNote")&&!v.unread.value(-1);},2000));
        QTest::qWait(400);CHECK(click("floatClose")&&QTest::qWaitFor([&]{return !get("floatChat");},2000));
        CHECK(click("voiceTalkKey"));QTest::qWait(500);CHECK(shown()==1);
        // Folded, the second line of the bar says it.
        CHECK(click("foldVoiceCard"));QTest::qWait(600);
        v.post("Yuki","还在吗",-1);QTest::qWait(300);
        CHECK(!get("messageNote")&&get("voiceCardBar")&&get("voiceCardBar")->property("note")=="Yuki：还在吗");
        CHECK(click("voiceCardBar"));QTest::qWait(600);
        CHECK(shown()==1&&!v.unread.value(-1));
        // The home page keeps it until it is read, and opens the chat without leaving.
        CHECK(page(4));QTest::qWait(900);
        v.post("Yuki","第一条",-1);v.post("Yuki","第二条",-1);QTest::qWait(6600);
        CHECK(get("voiceNote")&&get("messageNote")&&get("messageNote")->property("said").toMap()["text"]=="第二条");
        CHECK(get("voiceNote")->property("rest")=="还有 1 条");
        CHECK(click("messageNote"));QTest::qWait(900);
        CHECK(win->property("mode")==4&&get("floatChat")&&!v.unread.value(-1)&&!get("messageNote"));
        CHECK(click("floatClose")&&QTest::qWaitFor([&]{return !get("floatChat");},2000));
        CHECK(page(3));QTest::qWait(900);CHECK(shown()==1);
        // With the column folded it comes from the rail, but not on the watch page.
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0))));QTest::qWait(500);
        v.post("Yuki","卡片还在",-1);QTest::qWait(300);
        CHECK(shown()==1&&!v.unread.value(-1)&&!get("messageNote")); // the card beside the settings shows it
        win->setProperty("foldedByUser",true);QTest::qWait(500);
        v.post("Yuki","在设置页",-1);QTest::qWait(500);
        CHECK(get("railNote")&&get("messageNote"));
        CHECK(QMetaObject::invokeMethod(win,"closePreferences"));QTest::qWait(500);
        CHECK(QTest::qWaitFor([&]{return !v.unread.value(-1)&&!get("messageNote");},1500));
        CHECK(page(2));QTest::qWait(900);
        v.post("Yuki","别盖住电影",-1);QTest::qWait(500);
        CHECK(!get("messageNote")&&v.unread.value(-1)==1);
        // ---- the microphone once: on the card, or in the rail when no card shows it
        CHECK(get("gainInput")&&get("gainOutput"));
        win->setProperty("foldedByUser",false);
        CHECK(QTest::qWaitFor([&]{return !get("gainInput")&&!get("gainOutput")&&get("cardMic");},2000));
        CHECK(page(4));QTest::qWait(900);
        CHECK(!get("gainInput")&&get("cardMic")&&get("cardHeadphones"));
        {
            auto key=get("cardMic"),card=get("homeVoiceCard");CHECK(card);
            const auto spot=key->mapToScene(key->boundingRect().center()).toPoint();
            QTest::mouseMove(win,spot-QPoint(3,0));QTest::mouseMove(win,spot);
            CHECK(QTest::qWaitFor([&]{return get("gainLevel");},1500));QTest::qWait(250);
            auto level=get("gainLevel");
            CHECK(card->mapRectToScene(card->boundingRect()).contains(level->mapRectToScene(level->boundingRect())));
            const int before=v.info()["gain"].toInt();
            QWheelEvent turn(spot,win->mapToGlobal(spot),{},QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(win,&turn);
            CHECK(QTest::qWaitFor([&]{return v.info()["gain"].toInt()==before-5;},1000));
            QTest::mouseMove(win,QPoint(5,5));
            CHECK(QTest::qWaitFor([&]{return !get("gainLevel");},2000));
            const bool mic=v.mic;
            CHECK(click("cardMic")&&v.mic!=mic&&click("cardMic")&&v.mic==mic);
        }
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0))));
        win->setProperty("foldedByUser",true);
        CHECK(QTest::qWaitFor([&]{return get("gainInput")&&get("gainInput")->isEnabled();},2000));
        CHECK(QMetaObject::invokeMethod(win,"closePreferences"));
        // While the keys change places there is always one that works.
        CHECK(page(2));QTest::qWait(700);
        for(int i=0;i<6;++i){
            const bool folding=i%2;
            const char *next=folding?"gainInput":"cardMic";
            QElapsedTimer watch;watch.start();
            win->setProperty("foldedByUser",folding);
            const int moment=QList<int>{40,90,140}[i/2];
            while(watch.elapsed()<moment){
                QTest::qWait(4);
                // Both centres must fit the revealed part of the rail, including the lower key.
                const auto share=win->property("ownSound").toReal();
                if(share<.35||share>.8)continue;
                for(auto name:{"gainInput","gainOutput"}){
                    auto key=get(name);CHECK(key&&key->isEnabled());
                    const auto center=key->mapToScene(key->boundingRect().center());
                    for(auto p=key->parentItem();p;p=p->parentItem())
                        if(p->clip())CHECK(p->boundingRect().contains(p->mapFromScene(center)));
                }
            }
            const bool mic=v.mic;int tried=0;
            // On a busy machine a key can slide away between press and release: try
            // again, but only for as long as the keys are still on their way.
            do for(const char *name:{"gainInput","cardMic"}){
                auto key=get(name);if(!key||!key->isEnabled())continue;
                const auto spot=key->mapToScene(key->boundingRect().center()).toPoint();
                if(!QRect(QPoint(),win->size()).contains(spot))continue;
                ++tried;
                QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,spot);
                if(v.mic!=mic)break;
            } while(v.mic==mic&&win->property("ownSound").toReal()>0&&win->property("ownSound").toReal()<1);
            qInfo()<<"Microphone key on the way"<<folding<<moment<<win->property("ownSound").toReal()<<tried<<(v.mic!=mic);
            CHECK(v.mic!=mic);
            CHECK(QTest::qWaitFor([&]{auto key=get(next);return key&&key->isEnabled()&&!get(folding?"cardMic":"gainInput");},2000));
            QTest::qWait(300);
            CHECK(click(next)&&v.mic==mic);
        }
        // A tap shows the quiet keys and they stay, also when a made up pointer follows.
        win->setProperty("foldedByUser",false);QTest::qWait(900);
        {
            auto deck=get("sessionDeck"),card=get("homeRoomCard");CHECK(deck&&card);
            std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
            const auto spot=card->mapToScene({card->width()/2,card->height()*.45}).toPoint();
            QTest::mouseMove(win,QPoint(5,5));QTest::qWait(60);
            CHECK(!deck->property("touched").toBool());
            QTest::touchEvent(win,screen.get()).press(0,spot,win);QTest::qWait(40);
            QTest::touchEvent(win,screen.get()).release(0,spot,win);
            QTest::mouseMove(win,spot);QTest::mouseMove(win,QPoint(5,5));QTest::qWait(200);
            CHECK(deck->property("touched").toBool());QTest::qWait(700);
            QTest::mouseMove(win,spot);QTest::qWait(30);
            CHECK(!deck->property("touched").toBool());
            // The made up pointer may stay on the card: it counts once it leaves.
            QTest::touchEvent(win,screen.get()).press(0,spot,win);QTest::qWait(40);
            QTest::touchEvent(win,screen.get()).release(0,spot,win);
            QTest::mouseMove(win,spot+QPoint(1,0));QTest::qWait(1000);
            CHECK(deck->property("touched").toBool());
            QTest::mouseMove(win,spot+QPoint(12,5));QTest::qWait(30);
            QTest::mouseMove(win,QPoint(5,5));QTest::qWait(60);
            CHECK(!deck->property("touched").toBool());
        }
        if(!warnings.isEmpty())qWarning()<<warnings;
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS one chat at a time, drafts by conversation, channel text never in a private chat, notes for what nobody sees";
        return true;
    }
    // The window of 1.6: its history, settings, side bar with two pages, chat field and links.
    static bool newWindow(const QString &path){
        {
            // A computer that cannot do it: opaque, with one sentence why, and nothing runs.
            Backdrop source;int told=0;
            QObject::connect(&source,&Backdrop::changed,&source,[&]{++told;});
            QQuickWindow shell;source.adopt(&shell);source.setWanted(true);
            CHECK(!source.layered()&&!source.able()&&!source.running()&&!source.reason().isEmpty()&&!shell.handle());
            const int before=told;source.setWanted(true);source.setSoftness(1);source.setChosen(true);CHECK(told==before);
            source.pretend(true);CHECK(source.able()&&source.running()&&source.reason().isEmpty());
            source.setWanted(false);CHECK(source.able()&&!source.running());
        }
        Desktop desk(path);
        auto &v=desk.voice;auto &r=desk.room;
        r.discoverPlayers=false;v.preview();
        v.users[1].name="小九";v.channels[0]="周末闲聊";
        v.users[2].name="Yuki";v.users[2].channel=v.users[1].channel;v.speaking.clear();
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&r);ctx->setContextProperty("webPlayer",&desk.web);
        QQmlComponent stand(&engine);
        stand.setData(R"QML(
import QtQuick
import "qrc:/ui/Links.js" as Links
QtObject {
    id:mods
    property var removed:[]
    property var subscriptions:[]
    property var pending:[]
    function wake(id){return false}
    function startup(){}
    function links(text){return Links.parts(text).filter(p=>p.href).map(p=>p.href).join(" ")}
    function same(text){return Links.parts(text).map(p=>p.text).join("")===text}
    function rich(text){return Links.rich(text,"#fff")}
    function allowed(url){return Links.allowed(url)}
    property Component blank:Component {Rectangle {}}
    property QtObject net:QtObject {property var panel:mods.blank;property string label:"网络代理";property string icon:"route";property var railActivity:({state:"idle"})}
    property var providers:[{id:"netch",page:5,plugin:net,label:"网络代理"}]
})QML",QUrl("qrc:/stand.qml"));
        if(stand.isError())qWarning()<<stand.errors();
        std::unique_ptr<QObject> mods(stand.create());CHECK(mods);
        ctx->setContextProperty("addonManager",mods.get());
        // ---- links
        auto ask=[&](const char *what,const QString &text){QVariant out;QMetaObject::invokeMethod(mods.get(),what,Q_RETURN_ARG(QVariant,out),Q_ARG(QVariant,QVariant(text)));return out;};
        const QList<QPair<QString,QString>> cases{
            {"看这个 https://example.com/a?b=1&c=2，很好","https://example.com/a?b=1&c=2"},
            {"（www.example.com）。","https://www.example.com"},
            {"http://a.cn/x. 还有 https://b.cn/y!","http://a.cn/x https://b.cn/y"},
            {"https://zh.example.org/wiki/A_(B)","https://zh.example.org/wiki/A_(B)"},
            {"(https://example.com/a)","https://example.com/a"},
            {"javascript:alert(1) file:///c:/x ftp://a.b/c cinesync://join",""},
            {"https://用户@evil",""},{"没有网址",""}};
        for(const auto &[text,found]:cases){
            const auto got=ask("links",text).toString();
            if(got!=found)qWarning()<<text<<got;
            CHECK(got==found&&ask("same",text).toBool());
        }
        const auto rich=ask("rich","<b>x</b> https://a.cn/\"onclick").toString();
        CHECK(!rich.contains("<b>")&&!rich.contains("\"onclick"));
        CHECK(ask("allowed","https://a.cn").toBool()&&!ask("allowed","javascript:alert(1)").toBool()&&!ask("allowed","file:///c:/x").toBool());
        // ---- the window
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(1360,810);win->show();win->requestActivate();
        auto page=[&](int n){return QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(n)));};
        auto get=[&](const QString &name){return findVisible(win->contentItem(),name);};
        auto settled=[&]{QTest::qWait(60);return QTest::qWaitFor([&]{return !win->property("viewChanging").toBool()&&!win->property("pageMoving").toBool();},3000);};
        auto click=[&](const QString &name){
            auto b=get(name);if(!b)return false;
            QTest::mouseClick(win,Qt::LeftButton,{},b->mapToScene(b->boundingRect().center()).toPoint());return true;
        };
        auto mode=[&]{return win->property("mode").toInt();};
        auto options=[&]{return win->property("settingsShown").toBool();};
        QTest::qWait(600);
        CHECK(page(4)&&settled());
        // ---- back and forward, like a browser
        CHECK(page(3)&&settled()&&page(2)&&settled());
        CHECK(get("backButton")&&get("forwardButton")&&!get("forwardButton")->isEnabled());
        CHECK(click("backButton")&&settled()&&mode()==3&&get("forwardButton")->isEnabled());
        CHECK(click("backButton")&&settled()&&mode()==4);
        CHECK(click("forwardButton")&&settled()&&mode()==3);
        CHECK(click("forwardButton")&&settled()&&mode()==2&&!get("forwardButton")->isEnabled());
        CHECK(click("backButton")&&settled()&&mode()==3);
        CHECK(page(4)&&settled()&&!get("forwardButton")->isEnabled());      // another way empties it
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0)))&&settled()&&options());
        CHECK(click("backButton")&&settled()&&!options()&&get("forwardButton")->isEnabled());
        CHECK(click("forwardButton")&&settled()&&options());
        CHECK(QMetaObject::invokeMethod(win,"closePreferences")&&settled());
        // ---- soft light where nothing can shine through, with the reason; otherwise the choice
        auto cover=[&]{return win->property("cover").toDouble();};
        auto covered=[&](bool all){return QTest::qWaitFor([&]{return cover()==(all?1:0);},2500);};
        CHECK(!get("glassGround")&&get("softGround")&&cover()==1&&!desk.backdrop->able()&&!desk.backdrop->reason().isEmpty());
        CHECK(win->color().alpha()==255&&!desk.backdrop->running());
        desk.backdrop->pretend(true);
        CHECK(covered(false)&&win->color().alpha()==0&&desk.backdrop->running()&&desk.backdrop->reason().isEmpty());
        CHECK(get("glassGround")&&!get("softGround")&&qAbs(get("glassGround")->property("show").toDouble()-.3)<.001);
        CHECK(desk.backdrop->property("softness").toInt()==1);
        desk.uiValue("ui/groundShow",90);QTest::qWait(40);
        CHECK(qAbs(get("glassGround")->property("show").toDouble()-.5)<.001);
        // White behind it: what stands on the ground itself stays readable.
        const auto worst=get("glassGround")->property("extreme").value<QColor>();
        CHECK(qAbs(worst.red()-qRound(get("glassGround")->property("base").value<QColor>().red()*.5+127.5))<=1);
        desk.uiValue("ui/groundShow",1);QTest::qWait(40);
        CHECK(qAbs(get("glassGround")->property("show").toDouble()-.1)<.001);
        for(const int soft:{0,2,7}){desk.uiValue("ui/groundSoft",soft);CHECK(desk.backdrop->property("softness").toInt()==qMin(soft,2));}
        // Another program's full screen, and back: it fades, and stops once it is covered.
        desk.backdrop->pretend(true,true);
        if(cover()<1)CHECK(desk.backdrop->running());
        CHECK(covered(true)&&!get("glassGround")&&get("softGround")&&!desk.backdrop->running());
        desk.backdrop->pretend(true);CHECK(covered(false)&&desk.backdrop->running());
        desk.uiValue("ui/ground",1);CHECK(covered(true)&&!get("glassGround")&&!desk.backdrop->running());
        desk.uiValue("ui/ground",0);CHECK(covered(false)&&get("glassGround")&&!get("softGround"));
        {
            // A film that is on: its banner instead of what stands behind the window.
            const auto home=win->findChild<QObject*>("homeCards");CHECK(home);
            const auto kept=home->property("library");
            const auto file=[&](const char *name,const QColor &left,const QColor &right){
                QImage p(960,540,QImage::Format_RGB32);p.fill(left);
                for(int y=0;y<p.height();++y)for(int x=480;x<p.width();++x)p.setPixelColor(x,y,right);
                const auto to=path+"/"+name;p.save(to);return QUrl::fromLocalFile(to).toString();
            };
            const QVariantMap art{{"a",QVariantMap{{"banner",file("a.png",Qt::white,Qt::black)}}},{"b",QVariantMap{{"banner",file("b.png","#204080","#a03020")}}},
                {"c",QVariantMap{{"poster",file("c.png",Qt::white,Qt::red)}}},{"d",QVariantMap{{"banner","https://example.invalid/x.jpg"}}}};
            QVariantList rows;for(const char *k:{"a","b","c","d"})rows<<QVariantMap{{"path",QString("/films/%1.mkv").arg(k)},{"groupId",k}};
            home->setProperty("library",QVariantMap{{"homeRows",rows},{"artwork",art}});
            auto play=[&](const char *k){desk.watching=k?PotTarget{5,QString("/films/%1.mkv").arg(k)}:PotTarget{};emit desk.soloChanged();};
            auto share=[&](double v){return QTest::qWaitFor([&]{return win->property("picture").toDouble()==v;},3000);};
            play("a");CHECK(share(1)&&get("filmGround")&&!get("glassGround")&&!desk.backdrop->running()&&cover()==0);
            // The brightest spot leaves grey text its contrast, and the picture is still there.
            const auto spot=get("filmGround")->property("extreme").value<QColor>(),ink=get("filmGround")->property("ink").value<QColor>();
            const auto light=[](QColor c){auto f=[](double v){return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};return .2126*f(c.redF())+.7152*f(c.greenF())+.0722*f(c.blueF());};
            const double ratio=(std::max(light(spot),light(ink))+.05)/(std::min(light(spot),light(ink))+.05);
            CHECK(ratio>=4.5&&spot!=get("filmGround")->property("base").value<QColor>());
            // Another film: out, and in again with the new one. Nothing suitable: as without a film.
            play("b");CHECK(QTest::qWaitFor([&]{return win->property("groundArt").toString().endsWith("b.png");},2000)&&share(1));
            for(const char *none:{"c","d"}){play(none);CHECK(share(0)&&get("glassGround")&&desk.backdrop->running());}
            play("a");CHECK(share(1));
            // Soft light by choice stays soft light, until the hall settings ask for the banner.
            desk.uiValue("ui/ground",1);CHECK(covered(true)&&share(0)&&!get("filmGround")&&get("softGround"));
            desk.uiValue("hall/banner",1);CHECK(share(1)&&get("filmGround")&&!get("softGround")&&cover()==1);
            // Its blur is a value of its own.
            const int behind=desk.backdrop->property("softness").toInt();
            for(int soft:{2,0}){
                desk.uiValue("hall/bannerSoft",soft);
                CHECK(get("filmGround")->property("softness").toInt()==soft&&desk.backdrop->property("softness").toInt()==behind);
            }
            // Lights out covers the banner too.
            win->setProperty("calm",1.);CHECK(!get("filmGround")&&get("softGround"));win->setProperty("calm",0.);
            desk.uiValue("hall/banner",0);CHECK(share(0)&&!get("filmGround")&&get("softGround"));
            desk.uiValue("ui/ground",0);CHECK(covered(false)&&share(0)&&get("glassGround"));
            desk.uiValue("hall/banner",1);CHECK(share(1));
            desk.uiValue("ui/ground",1);
            desk.uiValue("ui/ground",0);CHECK(covered(false)&&share(1));
            play(nullptr);CHECK(share(0)&&get("glassGround")&&!get("filmGround"));
            home->setProperty("library",kept);
        }
        CHECK(!desk.setting("hallDusk")&&!win->property("filmPlays").toBool()&&win->property("calm").toDouble()==0);
        // ---- the look: light or dark on the first level, everything else one level deeper
        auto settings=[&](int n){return QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(n)))&&settled();};
        CHECK(settings(0)&&get("colorMode")&&!get("groundStyle")&&!get("railNames")&&!get("uiScale")&&!get("lookPreview"));
        CHECK(click("settingsDoor14")&&settled()&&!get("colorMode"));
        // Its group in the list leads back to the first level, like the arrow.
        CHECK(click("preference0")&&settled()&&get("colorMode")&&options());
        CHECK(click("settingsDoor14")&&settled()&&!get("colorMode"));
        for(const char *name:{"interfacePalette","logoColours","groundStyle","groundSoft","groundShow","railNames","uiScale","useOpening","lookPreview"})CHECK(get(name));
        CHECK(!get("groundReason"));                                    // it can be shown here
        {
            // The preview stays in sight, beside the settings or above them, never over them.
            const auto size=win->size();
            for(const QSize next:{QSize(1500,820),QSize(900,640)}){
                win->resize(next);QTest::qWait(160);
                const auto small=get("lookPreview"),list=get("settingsContent");CHECK(small&&list);
                const auto one=small->mapRectToScene(QRectF(0,0,small->width(),small->height())),two=list->mapRectToScene(QRectF(0,0,list->width(),list->height()));
                CHECK(!one.intersects(two)&&one.right()<=win->width()&&two.height()>200);
                CHECK(next.width()>1400?one.left()>=two.right():one.bottom()<=two.top());
            }
            win->resize(size);QTest::qWait(160);
        }
        const int scheme=desk.themeColors()["scheme"].toInt();
        CHECK(!get("surfaceCode")&&click("ownSurface")&&desk.themeColors()["scheme"].toInt()==2&&get("surfaceCode"));
        CHECK(settings(0)&&get("colorMode")->property("model").toList().size()==3&&get("colorMode")->property("currentIndex").toInt()==2);
        CHECK(settings(14)&&click("ownSurface")&&desk.themeColors()["scheme"].toInt()==scheme&&!get("surfaceCode"));
        desk.uiValue("ui/ground",1);QTest::qWait(40);CHECK(!get("groundSoft")&&!get("groundShow")&&get("groundStyle"));
        desk.uiValue("ui/ground",0);CHECK(covered(false));
        CHECK(QMetaObject::invokeMethod(get("lookPreview")->property("item").value<QObject*>(),"play"));
        CHECK(QTest::qWaitFor([&]{return !get("lookPreview")->property("item").value<QObject*>()->property("playing").toBool();},6000));
        CHECK(click("backButton")&&settled()&&options()&&get("colorMode")&&!get("lookPreview"));
        CHECK(click("backButton")&&settled()&&!options());
        // ---- the module card moves to the second page of the side bar and comes back
        auto inside=[](QQuickItem *item,const QString &name){for(auto p=item;p;p=p->parentItem())if(p->objectName()==name)return true;return false;};
        const QString cell="homeCell-addon:netch";
        CHECK(get(cell)&&inside(get(cell),"homeView")&&!inside(get(cell),"moduleCards"));
        CHECK(page(3)&&settled());QTest::qWait(500);
        CHECK(get("channelCards")&&!get("moduleCards"));
        // The same margin at both sides. The dots come with the pointer.
        {
            auto bar=get("channelSidebar"),cards=get("channelCards");const auto at=cards->mapRectToItem(bar,cards->boundingRect());
            CHECK(qAbs(at.left()-15)<.6&&qAbs(bar->width()-at.right()-14)<.6);
            QTest::mouseMove(win,QPoint(win->width()-40,win->height()/2));
            CHECK(get("sidePages")&&QTest::qWaitFor([&]{return get("sidePages")->opacity()<.01;},2000));
            QTest::mouseMove(win,bar->mapToScene({bar->width()/2,60}).toPoint());
            CHECK(QTest::qWaitFor([&]{return get("sidePages")->opacity()>.99;},2000));
        }
        auto wheel=[&](int delta){
            auto side=get("channelSidebar");const auto spot=side->mapToScene(QPointF(side->width()/2,side->height()/2));
            QWheelEvent turn(spot,win->mapToGlobal(spot),{},QPoint(0,delta),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(win,&turn);
        };
        wheel(-120);
        CHECK(QTest::qWaitFor([&]{return get("moduleCards")&&!get("channelCards");},2000));
        CHECK(get(cell)&&inside(get(cell),"moduleCards")&&get("channelSidebar")->property("leaf")==1);
        QTest::qWait(700);wheel(120);
        CHECK(QTest::qWaitFor([&]{return get("channelCards")&&!get("moduleCards");},2000));
        CHECK(click("sidePage1")&&QTest::qWaitFor([&]{return get("moduleCards")&&!get("channelCards");},2000));
        CHECK(page(4)&&settled());QTest::qWait(300);
        CHECK(get(cell)&&!inside(get(cell),"moduleCards")&&get(cell)->opacity()==1);
        // Turned round half way, again and again, the cards still end where they belong.
        for(int wait:{40,140,260}){
            CHECK(page(3));QTest::qWait(wait);CHECK(page(4));QTest::qWait(wait);CHECK(page(3));
            CHECK(settled());QTest::qWait(500);
            if(!get("homeVoiceCard"))qInfo()<<"No card after"<<wait<<mode()<<win->size()<<win->property("leftSize")<<win->property("channelsOpen")
                <<bool(get("channelSidebar"))<<bool(get("channelCards"))<<bool(get("moduleCards"))<<bool(get("sessionDeck"));
            CHECK(QTest::qWaitFor([&]{return get("homeVoiceCard");},3000));
            const auto card=get("homeVoiceCard")->mapRectToScene(get("homeVoiceCard")->boundingRect());
            const auto side=get("channelSidebar")->mapRectToScene(get("channelSidebar")->boundingRect());
            CHECK(side.adjusted(-1,-1,1,1).contains(card));
            CHECK(page(4)&&settled());QTest::qWait(300);
        }
        {
            // Every module has a page of its own: the list of the library first, then the
            // cards of the others. One dot for each, one step of the wheel for each.
            auto write=[&](const char *name,const QByteArray &text){QFile f(path+"/"+name);if(f.open(QIODevice::WriteOnly))f.write(text);return QUrl::fromLocalFile(f.fileName()).toString();};
            const auto list=write("side.qml","import QtQuick\nRectangle {objectName:\"mockList\";property var provider;property bool folded;property bool onPage;property bool quiet;property bool awake;signal open(string id);signal section(string name);signal fold(bool on)}");
            const auto card=write("card.qml","import QtQuick\nRectangle {objectName:\"mockCard\"}");
            QQmlComponent maker(&engine);
            maker.setData(("import QtQuick\nQtObject {property string label:\"影视库\";property string sideList:\""+list+"\";property var homeRows:[];property var artwork:({});property bool hasDirectories:true}").toUtf8(),QUrl("qrc:/shelf.qml"));
            std::unique_ptr<QObject> shelf(maker.create());CHECK(shelf&&desk.bindWorkspace(shelf.get()));
            const auto plain=mods->property("providers");
            QQmlComponent second(&engine);
            second.setData(("import QtQuick\nQtObject {property Component blank:Component {Rectangle {}}\nproperty var panel:blank\nproperty string label:\"别的\";property string homeCard:\""+card+"\"}").toUtf8(),QUrl("qrc:/other.qml"));
            std::unique_ptr<QObject> other(second.create());CHECK(other);
            auto all=plain.toList();if(all.isEmpty())all=qvariant_cast<QJSValue>(plain).toVariant().toList();
            all<<QVariantMap{{"id","other"},{"page",6},{"label","别的"},{"plugin",QVariant::fromValue(other.get())}};
            mods->setProperty("providers",all);QTest::qWait(60);
            CHECK(page(3)&&settled());QTest::qWait(400);
            auto side=get("channelSidebar");
            CHECK(side->property("modules").toInt()==3&&get("sidePage3")&&!get("sidePage4"));
            auto turned=[&](int n){return QTest::qWaitFor([&]{return side->property("leaf").toInt()==n&&side->property("turn").toDouble()==n;},2000);};
            const auto window=side->mapRectToScene(side->boundingRect());
            auto fills=[&](const QString &name){
                const auto it=get(name);if(!it)return false;
                const auto r=it->mapRectToScene(it->boundingRect());
                return window.adjusted(-1,-1,1,1).contains(r)&&r.height()>window.height()-60;
            };
            wheel(-120);CHECK(turned(1)&&fills("libraryCard")&&!get("homeCell-addon:netch")&&!get("homeCell-addon:other"));
            // The list folds to one row and remembers it. The other pages stay as they are.
            QMetaObject::invokeMethod(get("mockList"),"fold",Q_ARG(bool,true));
            CHECK(QTest::qWaitFor([&]{return get("libraryCard")->height()==64;},1500)&&desk.preferenceText("layout/sideOpen")=="-");
            QTest::qWait(700);wheel(-120);CHECK(turned(2)&&fills("homeCell-addon:netch")&&!get("libraryCard"));
            QTest::qWait(700);wheel(-120);CHECK(turned(3)&&fills("homeCell-addon:other")&&!get("homeCell-addon:netch"));
            QTest::qWait(700);wheel(-120);QTest::qWait(300);CHECK(turned(3));
            CHECK(click("sidePage1")&&turned(1)&&get("libraryCard")->height()==64);
            QMetaObject::invokeMethod(get("mockList"),"fold",Q_ARG(bool,false));
            CHECK(QTest::qWaitFor([&]{return fills("libraryCard");},1500));
            // A module that goes takes its page along.
            CHECK(click("sidePage3")&&turned(3));
            mods->setProperty("providers",plain);CHECK(turned(2)&&fills("homeCell-addon:netch"));
            desk.bindWorkspace(nullptr);CHECK(turned(1)&&fills("homeCell-addon:netch")&&get("sidePage1")&&!get("sidePage2"));
            QTest::qWait(60);CHECK(click("sidePage0")&&turned(0)&&get("channelCards"));
        }
        // ---- the chat field: a key each for emoji and pictures, sending only with text
        CHECK(page(3)&&settled());QTest::qWait(400);
        v.privateChat(-1);
        CHECK(get("voiceMessage")&&get("addEmoji")&&get("addPicture")&&!get("addKey"));
        CHECK(get("addPicture")->mapToScene(QPointF()).x()<get("addEmoji")->mapToScene(QPointF()).x());
        CHECK(click("addEmoji"));
        CHECK(QTest::qWaitFor([&]{auto o=win->findChild<QObject*>("emojiPicker");return o&&o->property("visible").toBool();},1500));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(300);
        // ---- a private conversation opens where it is asked for
        auto talk=[&](const char *key,int peer){return QMetaObject::invokeMethod(win,"openTalk",Q_ARG(QVariant,QVariant(key)),Q_ARG(QVariant,QVariant(peer)));};
        auto gone=[&]{return QTest::qWaitFor([&]{return !get("floatChat");},2000);};
        auto typed=[&]{auto o=win->activeFocusItem();return o?o->property("text").toString():QString("-");};
        auto write=[&](const QString &text){auto o=win->activeFocusItem();if(o)o->setProperty("text",text);QTest::qWait(30);return bool(o);};
        auto mine=[&](int peer){QStringList out;for(auto &m:v.chat)if(m.toMap()["mine"].toBool()&&m.toMap()["peer"].toInt()==peer)out<<m.toMap()["body"].toString();return out;};
        auto title=[&]{auto t=get("floatTitle");return t?t->property("text").toString():QString("-");};
        auto field=[&]{auto o=win->activeFocusItem();return o?o->objectName():QString();};
        // The chat of the page turns to it, nothing opens on top.
        CHECK(!desk.setting("voiceCards")&&talk("private",2)&&settled());QTest::qWait(400);
        CHECK(!get("floatChat")&&v.beside()==-1&&v.info()["peer"].toInt()==2&&mode()==3&&field()=="voiceMessage");
        CHECK(talk("voice",-1));QTest::qWait(100);CHECK(!get("floatChat")&&v.info()["peer"].toInt()==-1);
        // Beside the members a card with a field takes it, else the page turns to its chat.
        CHECK(click("成员"));QTest::qWait(1500);
        CHECK(win->property("voiceShowsMembers").toBool()&&get("voiceCardSheet"));
        CHECK(talk("private",2));QTest::qWait(300);
        CHECK(!get("floatChat")&&win->property("voiceShowsMembers").toBool()&&v.info()["peer"].toInt()==2&&field()=="voiceMessage");
        win->setProperty("foldedByUser",true);QTest::qWait(500);
        CHECK(talk("voice",-1));QTest::qWait(300);
        CHECK(!get("floatChat")&&!win->property("voiceShowsMembers").toBool()&&v.info()["peer"].toInt()==-1&&field()=="voiceMessage");
        win->setProperty("foldedByUser",false);QTest::qWait(500);
        // Where no field is in sight it floats.
        CHECK(page(4)&&settled());QTest::qWait(400);
        CHECK(talk("private",2));QTest::qWait(400);
        CHECK(get("floatChat")&&title()=="Yuki"&&v.beside()==2&&v.info()["peer"].toInt()==-1&&mode()==4);
        CHECK(talk("private",999)&&talk("private",1)&&title()=="Yuki");      // someone who is gone, and oneself
        // It keeps its own draft and never writes into the chat of the page.
        CHECK(write("只给 Yuki")&&QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0)))&&settled());QTest::qWait(500);
        CHECK(get("floatChat")&&title()=="Yuki");                          // stays when the page changes
        CHECK(QMetaObject::invokeMethod(win,"closePreferences")&&settled());QTest::qWait(400);
        CHECK(talk("private",2));QTest::qWait(100);CHECK(typed()=="只给 Yuki");
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(60);
        CHECK(mine(2)==QStringList{"只给 Yuki"}&&mine(-1).isEmpty());
        v.post("Yuki","收到",2);QTest::qWait(120);
        CHECK(!v.unread.value(2)&&v.besideMessages().size()>=2);            // in sight, so it is read
        // One at a time: another conversation takes its place, the draft waits.
        CHECK(write("写到一半")&&talk("voice",-1));QTest::qWait(200);
        CHECK(title()!="Yuki"&&v.beside()==-1&&typed().isEmpty());
        v.post("Yuki","没人看见",2);QTest::qWait(60);CHECK(v.unread.value(2)==1);
        CHECK(talk("private",2));QTest::qWait(200);CHECK(typed()=="写到一半"&&!v.unread.value(2));
        // The title row moves it, inside the window; it is found there again.
        {
            auto box=get("floatChat"),head=get("floatHead");CHECK(box&&head);
            const auto from=head->mapToScene(QPointF(box->width()*.6,20)).toPoint();const auto was=box->mapToScene({}).toPoint();
            QTest::mousePress(win,Qt::LeftButton,{},from);QTest::mouseMove(win,from-QPoint(60,40));QTest::mouseMove(win,from-QPoint(200,120));
            QTest::mouseRelease(win,Qt::LeftButton,{},from-QPoint(200,120));QTest::qWait(40);
            const auto now=box->mapToScene({}).toPoint();
            CHECK((was-now-QPoint(200,120)).manhattanLength()<=4);
            QTest::mousePress(win,Qt::LeftButton,{},from-QPoint(200,120));QTest::mouseMove(win,from-QPoint(300,200));QTest::mouseMove(win,QPoint(-900,-900));
            QTest::mouseRelease(win,Qt::LeftButton,{},QPoint(-900,-900));QTest::qWait(40);
            CHECK(QRectF(0,0,win->width(),win->height()).contains(box->mapRectToScene(box->boundingRect())));
        }
        QTest::keyClick(win,Qt::Key_Escape);CHECK(gone()&&v.beside()==-1);
        // On a page with a chat of its own the conversation goes on there, with its draft.
        CHECK(talk("private",2));QTest::qWait(200);CHECK(get("floatChat")&&write("还没写完"));
        CHECK(page(3)&&settled()&&gone());QTest::qWait(300);
        CHECK(v.info()["peer"].toInt()==2&&v.beside()==-1&&field()=="voiceMessage"&&typed()=="还没写完");
        CHECK(write({}));v.privateChat(-1);
        // The small window answers in its cards.
        CHECK(page(4)&&settled()&&talk("private",2));QTest::qWait(300);CHECK(get("floatChat"));
        CHECK(QMetaObject::invokeMethod(win,"resizePanel")&&gone());QTest::qWait(500);
        CHECK(QMetaObject::invokeMethod(win,"resizePanel"));QTest::qWait(700);win->resize(1360,810);CHECK(settled());
        v.privateChat(-1);
        // ---- the side bar: pulled very wide it leads home and keeps its width, pulled narrow it folds
        CHECK(page(3)&&settled());QTest::qWait(500);
        auto drag=[&](const QString &name,QPoint by,QPointF at={.5,.5},bool drop=true){
            auto o=get(name);if(!o)return false;
            const auto from=o->mapToScene({o->width()*at.x(),o->height()*at.y()}).toPoint();
            QTest::mousePress(win,Qt::LeftButton,{},from);
            for(int i=1;i<=8;++i){QTest::mouseMove(win,from+by*i/8);QTest::qWait(8);}
            if(drop)QTest::mouseRelease(win,Qt::LeftButton,{},from+by);
            return true;
        };
        const double rail=win->property("rail").toDouble();
        CHECK(drag("railHandle",{330,0},{.5,.5},false));CHECK(get("railHint")&&get("railHint")->property("goal")=="home");
        {
            auto handle=get("railHandle");CHECK(handle);
            const auto spot=handle->mapToScene({6,handle->height()/2}).toPoint();
            QTest::mouseMove(win,spot-QPoint(80,0));QTest::qWait(30);
            CHECK(handle->property("goal").toString()!="home");              // back again: nothing happens
            QTest::mouseRelease(win,Qt::LeftButton,{},spot-QPoint(80,0));QTest::qWait(300);CHECK(mode()==3);
        }
        win->setProperty("rail",rail);QTest::qWait(60);
        CHECK(drag("railHandle",{520,0})&&settled()&&mode()==4&&qAbs(win->property("rail").toDouble()-rail)<1);
        CHECK(page(3)&&settled());QTest::qWait(500);
        CHECK(drag("railHandle",{-260,0}));QTest::qWait(500);
        CHECK(!get("homeVoiceCard")&&mode()==3&&qAbs(win->property("rail").toDouble()-rail)<1);
        win->setProperty("foldedByUser",false);QTest::qWait(600);
        // ---- the watch card: the poster first, the name below it, and what the page lacks
        r.demo(3);QTest::qWait(900);
        CHECK(QTest::qWaitFor([&]{return get("roomCardSheet")&&get("cardFilmSign")&&get("sheetProgress")&&get("cardPlay");},6000));
        QTest::qWait(500);
        CHECK(!get("sheetCrew")&&get("sheetInvite"));
        // A line for the room leads from the voice page to the chat of the watch page. That
        // turns to the channel and to a private one as well, and the cross leads back.
        CHECK(!win->property("voiceShowsMembers").toBool()&&talk("room",-1));
        CHECK(QTest::qWaitFor([&]{return mode()==2&&field()=="movieMessage";},4000)&&!get("floatChat"));CHECK(settled());QTest::qWait(300);
        CHECK(talk("private",2));QTest::qWait(300);
        CHECK(!get("floatChat")&&get("hallWhisper")&&v.beside()==2&&field()=="voiceMessage"&&get("leaveWhisper")&&!get("whisperTo"));
        CHECK(get("hallTitle")&&get("hallTitle")->property("text")=="Yuki");
        CHECK(write("看着片说"));QTest::keyClick(win,Qt::Key_Return);QTest::qWait(60);
        CHECK(mine(2).last()=="看着片说"&&mine(-1).filter("看着片说").isEmpty());
        v.post("Yuki","好",2);QTest::qWait(100);CHECK(!v.unread.value(2));
        CHECK(click("leaveWhisper"));QTest::qWait(100);CHECK(!get("hallWhisper")&&v.beside()==-1&&get("movieMessage"));
        CHECK(talk("voice",-1));QTest::qWait(400);CHECK(field()=="voiceMessage"&&!get("movieMessage")&&!get("floatChat"));
        CHECK(talk("private",2));QTest::qWait(100);CHECK(click("leaveWhisper"));QTest::qWait(300);CHECK(!get("movieMessage")&&get("voiceMessage"));
        CHECK(page(2)&&settled()&&QTest::qWaitFor([&]{return get("roomCardSheet")&&!get("sheetProgress")&&!get("cardPlay");},3000));
        CHECK(win->property("filmShowsMembers").toBool()?!get("sheetInvite"):bool(get("sheetInvite")));
        CHECK(page(3)&&settled()&&QTest::qWaitFor([&]{return get("sheetProgress")&&get("cardPlay");},3000));QTest::qWait(500);
        // ---- the gap between the cards: taller shows more, half way and a double click level it
        const auto half=[&]{return get("homeRoomCard")->height();};
        const double level=half();
        CHECK(drag("cardSeam",{0,-166},{.2,.5}));QTest::qWait(700);
        CHECK(half()>level+100&&get("sheetCrew")&&get("sheetProgress"));
        CHECK(drag("cardSeam",{0,162},{.2,.5}));QTest::qWait(700);
        CHECK(qAbs(half()-level)<2&&!get("sheetCrew"));                    // close to the half it snaps
        CHECK(drag("cardSeam",{0,80},{.2,.5}));QTest::qWait(500);CHECK(half()<level-60);
        {
            auto seam=get("cardSeam");CHECK(seam);
            QTest::mouseDClick(win,Qt::LeftButton,{},seam->mapToScene({seam->width()*.2,seam->height()/2}).toPoint());QTest::qWait(500);
            CHECK(qAbs(half()-level)<2);
        }
        CHECK(drag("cardSeam",{0,330},{.2,.5}));QTest::qWait(600);
        CHECK(get("roomCardBar"));                                         // pulled past the lowest it folds
        CHECK(click("roomCardBar"));QTest::qWait(1000);
        // ---- a double click folds a card, on its first line only and not on a key there
        CHECK(!get("roomCardBar"));
        auto twice=[&](const QString &name,double x,double y){
            auto c=get(name);if(!c)return false;
            QTest::mouseDClick(win,Qt::LeftButton,{},c->mapToScene({x,y}).toPoint());QTest::qWait(500);return true;
        };
        CHECK(twice("homeRoomCard",30,140)&&!get("roomCardBar"));
        CHECK(twice("homeRoomCard",50,60)&&!get("roomCardBar"));
        CHECK(twice("homeRoomCard",130,38)&&get("roomCardBar"));
        CHECK(click("roomCardBar"));QTest::qWait(1000);CHECK(!get("roomCardBar"));
        if(!warnings.isEmpty())qWarning()<<warnings;
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS links, history, ground, two side pages, floating chat, side bar, watch card and seam";
        return true;
    }
    // A conversation in the panel over the film: what is new stands on the handle, a press
    // opens the last messages with the cursor in the field, sending puts it away again.
    static bool filmTalk(const QString &path){
        Desktop desk(path);
        auto &v=desk.voice;v.preview();v.users[2].name="Yuki";v.users[3].name="阿夏";emit v.changed();
        desk.room.demo(3);
        QStringList warnings;
        QQmlEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
        QQmlComponent fixture(&engine);
        fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Item {
    id:page
    property bool interactive:false
    property bool inRoom:true
    property bool talksOver:true
    property int waiting:0
    property int answered:0
    property int gone:0
    property var info:({mediaPath:""})
    property alias shell:desk_
    function answer(){answered++}
    function talkGone(){gone++}
    function exclusiveNotice(){}
    QtObject {id:desk_;readonly property var talk:voice.info;property var voiceDrafts:({});property alias roomTalk:room_}
    B.RoomTalk {id:room_}
    B.VideoChat {objectName:"hud";page:page}
})QML",QUrl("qrc:/filmtalk.qml"));
        if(fixture.isError())qWarning()<<fixture.errors();
        std::unique_ptr<QObject> page(fixture.create());CHECK(page);
        auto hud=page->findChild<QObject*>("hud");CHECK(hud);
        hud->findChild<QObject*>("overlayPoll")->setProperty("running",false);
        auto panel=hud->findChild<QQuickWindow*>("moviePanel"),handle=hud->findChild<QQuickWindow*>("movieHandle");CHECK(panel&&handle);
        // On Windows the player's panel takes the keyboard through its native window.
        panel->setFlag(Qt::WindowDoesNotAcceptFocus,false);
        auto talk=[&](const char *key,int peer){QVariant ok;QMetaObject::invokeMethod(hud,"talkTo",Q_RETURN_ARG(QVariant,ok),Q_ARG(QVariant,QVariant(key)),Q_ARG(QVariant,QVariant(peer)));if(ok.toBool()){QTest::qWait(60);panel->requestActivate();QTest::qWait(60);for(bool on:{false,true})QMetaObject::invokeMethod(panel,"focusText",Q_ARG(QVariant,on));}return ok.toBool();};
        // The offscreen platform gives the focus to every window that comes up, also to the
        // picture layer over the film, which a real desktop never activates. Hand it back.
        auto field=[&]{
            auto w=QGuiApplication::focusWindow();
            if(w!=panel&&(!w||w->flags()&Qt::WindowDoesNotAcceptFocus)){
                panel->requestActivate();QTest::qWait(60);
                for(bool on:{false,true})QMetaObject::invokeMethod(panel,"focusText",Q_ARG(QVariant,on));
                QTest::qWait(30);
            }
            return panel->activeFocusItem();
        };
        CHECK(!talk("voice",-1)&&!panel->isVisible());                           // no film, no panel
        const QVariantMap film{{"x",0},{"y",0},{"w",1280},{"h",720},{"top",0},{"bottom",0},{"full",false},{"embedded",true}};
        hud->setProperty("area",film);
        auto look=[&](const char *name){return findVisible(panel->contentItem(),name);};
        auto poke=[&](double x,double y,bool down){QMetaObject::invokeMethod(hud,"sample",Q_ARG(QVariant,x),Q_ARG(QVariant,y),Q_ARG(QVariant,down));};
        // The handle shows up anywhere over the film as soon as something is new.
        poke(900,300,false);poke(905,300,false);QTest::qWait(150);CHECK(!handle->isVisible());
        page->setProperty("waiting",3);poke(910,300,false);QTest::qWait(150);
        CHECK(handle->isVisible()&&findVisible(handle->contentItem(),"movieUnread"));
        QTest::mouseClick(handle,Qt::LeftButton,{},QPoint(handle->width()/2,handle->height()/2));
        CHECK(page->property("answered")==1&&!panel->isVisible());
        // The panel keeps to the edge of the film and never covers its lower part.
        CHECK(talk("private",2));QTest::qWait(500);
        CHECK(panel->isVisible()&&look("panelTalk")&&!look("panelInput")&&v.beside()==2&&v.info()["peer"].toInt()==-1);
        CHECK(look("panelTitle")&&look("panelTitle")->property("text")=="Yuki"&&look("panelFeed"));
        CHECK(panel->x()==72&&panel->width()==384&&panel->height()<=318&&panel->y()+panel->height()<=720*.84+1);
        CHECK(field()&&field()->objectName()=="voiceMessage");
        CHECK(hud->property("talkKey")=="private");
        // Outside it stays, a press on the film puts it away. What was written waits.
        field()->setProperty("text","写到一半");
        poke(900,400,false);QTest::qWait(700);CHECK(panel->isVisible());
        poke(900,400,true);CHECK(QTest::qWaitFor([&]{return !panel->isVisible();},1500));
        CHECK(hud->property("talkKey").toString().isEmpty()&&v.beside()==-1&&page->property("gone").toInt()>0);
        CHECK(talk("private",2));QTest::qWait(300);
        CHECK(field()->property("text")=="写到一半");
        // From one conversation to the next in the same panel, then sent and gone.
        CHECK(talk("voice",-1));QTest::qWait(200);
        CHECK(v.beside()==-1&&field()->property("text").toString().isEmpty()&&look("panelTitle")->property("text")!="Yuki");
        CHECK(talk("private",2));QTest::qWait(200);
        const int before=v.chat.size();
        QTest::keyClick(panel,Qt::Key_Return);QTest::qWait(30);
        CHECK(v.chat.size()==before+1&&v.chat.last().toMap()["peer"]==2&&v.chat.last().toMap()["body"]=="写到一半");
        CHECK(QTest::qWaitFor([&]{return !panel->isVisible();},1500));
        // Still writing: it stays.
        CHECK(talk("private",2));QTest::qWait(300);
        field()->setProperty("text","第一句");QTest::keyClick(panel,Qt::Key_Return);QTest::qWait(30);
        field()->setProperty("text","第二句");QTest::qWait(700);CHECK(panel->isVisible());
        QTest::keyClick(panel,Qt::Key_Escape);CHECK(QTest::qWaitFor([&]{return !panel->isVisible();},1500));
        // The room's chat. Whoever leaves takes their conversation along.
        CHECK(talk("room",-1));QTest::qWait(300);CHECK(field()->objectName()=="movieMessage");
        CHECK(talk("private",3));QTest::qWait(200);
        v.users.remove(3);emit v.changed();CHECK(QTest::qWaitFor([&]{return !panel->isVisible();},1500));
        if(!warnings.isEmpty())qWarning()<<warnings;
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS chat over the film: number, place, drafts, sending, leaving";
        return true;
    }
    static bool voiceLayers(const QString &path,bool snapshots){
        Desktop desk(path);
        desk.preference("voiceCards",true);
        auto &v=desk.voice;
        v.preview();
        v.users[1].name="小九";
        v.channels[0]="周末闲聊";v.users[2].name="Yuki";v.users[3].name="阿夏";
        auto add=[&](int i,const QString &name){v.users[i].name=name;v.users[i].serial=++v.nextSerial;};
        add(4,"小林");v.speaking.clear();emit v.changed();
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
            for(const auto &e:errors)warnings<<e.toString();
        });
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(1180,810);win->show();win->requestActivate();
        auto page=[&](int n){return QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(n)));};
        auto get=[&](const char *name){return findVisible(win->contentItem(),name);};
        auto capture=[&](QString name){if(snapshots)win->grabWindow().save(name+".png");};
        auto feed=[&](int a,int b,int c,int d,int steps){
            for(int i=0;i<steps;++i){
                if(a){v.level=a;emit v.meter();}
                if(b)emit v.speakerLevel(2,b);
                if(c)emit v.speakerLevel(3,c);
                if(d)emit v.speakerLevel(4,d);
                QTest::qWait(76);
            }
        };
        CHECK(page(4));QTest::qWait(650);
        auto w=get("homeVoiceWave");CHECK(w);
        auto count=[&]{return w->property("activeCount").toInt();};
        auto lead=[&]{return w->property("person").toInt();};
        CHECK(count()==0);
        // The first audio sample can precede the UI's speaking transition.
        v.activity[2]=v.elapsed.elapsed();v.users[2].amplitude=67;
        emit v.speakerLevel(2,67);
        v.speaking={2};emit v.changed();QTest::qWait(45);
        if(desk.reduceMotion()){
            CHECK(!w->property("live").toBool()&&count()==0);
            return warnings.isEmpty();
        }
        CHECK(count()==1&&lead()==2);
        feed(0,74,0,0,3);capture("solo");
        v.speaking={1,2,3,4};emit v.changed();
        feed(36,81,55,40,5);
        CHECK(count()==4&&lead()==2);capture("four");
        feed(15,54,90,40,1);CHECK(lead()==2);
        feed(14,24,88,37,11);CHECK(lead()==3);
        v.users[4].muted=true;v.users[2].selfMute=true;
        v.users[3].selfDeaf=true;emit v.changed();feed(25,90,85,90,2);
        CHECK(count()==1&&lead()==1);
        v.deaf=true;emit v.changed();CHECK(!count());
        v.deaf=false;v.users[4].muted=false;v.users[2].selfMute=false;v.users[3].selfDeaf=false;
        v.speaking={2,3};emit v.changed();feed(0,69,61,0,5);
        CHECK(count()==2);capture("duo");
        QTest::qWait(680);CHECK(count()==0);
        // A quiet line only breathes, with a few pictures a second.
        const auto quiet=w->property("phase").toReal();QTest::qWait(200);
        const auto drift=w->property("phase").toReal()-quiet;CHECK(drift>=0&&drift<.4&&count()==0);
        capture("quiet");
        CHECK(page(3));QTest::qWait(570);
        CHECK(!w->property("live").toBool());
        auto background=get("voicePageWave");CHECK(background);
        const auto idleHome=w->property("phase");
        v.speaking={1,2,3,4};emit v.changed();
        feed(27,73,56,44,6);
        CHECK(background->property("activeCount")==4&&count()==0&&idleHome==w->property("phase"));
        auto frame=[&](const QString &name){
            const double center=background->y()+background->height()/2,limit=background->parentItem()->height();
            const double gain=background->property("layoutGain").toDouble(),focus=background->property("focusX").toDouble();
            qInfo()<<name<<"center"<<center<<"height"<<limit<<"gain"<<gain<<"focus"<<focus;
            capture(name);
            const double peak=background->height()*.37*gain;
            return center-peak>=0&&center+peak<=limit&&gain>0&&gain<=1&&focus>=.28&&focus<=.72;
        };
        CHECK(frame("members4"));const auto first=background->y();
        add(5,"小禾");add(6,"安安");emit v.changed();feed(27,73,56,44,7);
        CHECK(frame("members6"));
        add(7,"凯文");add(8,"星野");emit v.changed();win->resize(1040,716);feed(27,73,56,44,9);
        CHECK(frame("members8")&&qAbs(first-background->y())>1);
        // All eight can speak. A late loudspeaker outside the previous four
        // must be eligible to take the lead as well.
        v.speaking={1,2,3,4,5,6,7,8};emit v.changed();
        for(int j=0;j<12;++j){
            for(int id=5;id<=8;++id)emit v.speakerLevel(id,id==8?86:22);
            feed(9,45,38,32,1);
        }
        CHECK(background->property("activeCount")==8&&background->property("person")==8);
        v.speaking={1,2,3,4};emit v.changed();
        auto tabs=get("voiceView");CHECK(tabs);
        CHECK(QMetaObject::invokeMethod(tabs,"picked",Q_ARG(int,1)));
        feed(27,73,56,44,6);CHECK(frame("chat"));
        CHECK(background->opacity()<.5);
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(10))));
        QTest::qWait(100);CHECK(!background->property("live").toBool());
        CHECK(QMetaObject::invokeMethod(win,"closePreferences"));
        CHECK(page(4));QTest::qWait(460);feed(20,67,56,44,2);CHECK(count()==4);
        desk.leanOffered=true;desk.preference("simpleHome",true);QTest::qWait(160);
        CHECK(!w->property("live").toBool()&&count()==0);
        if(!warnings.isEmpty())qWarning()<<warnings;
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS early sample, 1/2/4/8 speakers, stable lead handoff, mute/deaf, idle stop, layout, settings and simple mode";
        return true;
    }
    static bool members(const QString &path,bool snapshots){
        Desktop desk(path);
        desk.preference("voiceCards",true);
        auto &v=desk.voice;
        v.preview();
        // Exercise reduced motion without changing the user's Windows settings.
        {
            std::unique_ptr<QObject> proxy;
            QQmlEngine still;
            still.rootContext()->setContextProperty("host",&desk);
            still.rootContext()->setContextProperty("voice",&v);
            QQmlComponent facade(&still);
            facade.setData(R"(import QtQuick
                QtObject {
                    signal updated()
                    property var themeColors:host.themeColors
                    property bool light:host.light
                    function preferenceText(key){return host.preferenceText(key)}
                    function reduceMotion(){return true}
                    function avatarLetter(name,group){return host.avatarLetter(name,group)}
                })",QUrl("qrc:/ReducedMotion.qml"));
            proxy.reset(facade.create());
            CHECK(proxy);
            still.rootContext()->setContextProperty("desk",proxy.get());
            QQmlComponent preview(&still);
            preview.setData(R"(import QtQuick
                import "qrc:/ui" as B
                B.MemberCard {
                    width:184;compact:false
                    person:({id:2,name:"模拟成员",talking:true});info:({session:1})
                    readonly property int frame:border.width
                })",QUrl("qrc:/MemberPreview.qml"));
            std::unique_ptr<QObject> card(preview.create());
            CHECK(card);
            emit v.speakerLevel(2,85);
            QTest::qWait(70);
            CHECK(card->property("frame")==3&&card->property("glow")==0.0&&card->property("level")==85);
        }
        v.channels[0]="放映厅";v.channels[1]="休息室";v.parents[1]=0;
        QStringList names{"小刘","丁一狼","HalcyonAzure","mraz77","neko","阿杰","Momo","Kai"};
        for(int i=0;i<names.size();++i)v.users[i+1].name=names[i];
        v.users[8].channel=1;v.users[8].listening.insert(0);
        v.users[3].recording=true;v.users[4].selfMute=true;v.users[5].selfDeaf=true;
        v.users[6].muted=true;v.setMemberVolume(3,126);
        v.speaking={1,2};v.unread[2]=2;
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
            for(const auto &e:errors)warnings<<e.toString();
        });
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);
        ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&desk.room);
        ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        CHECK(win);
        win->resize(1280,720);win->show();win->requestActivate();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::mouseMove(win,{12,24});QTest::qWait(350);
        auto get=[&](QString name){return findVisible(win->contentItem(),name);};
        auto center=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
        auto capture=[&](QString name){if(snapshots)win->grabWindow().save(name+".png");};
        auto talk=[&]{
            v.users[2].directed=v.elapsed.elapsed();emit v.changed();QTest::qWait(30);
            emit v.speakerLevel(1,80);emit v.speakerLevel(2,85);emit v.mutedActivity(6);
            QTest::qWait(155);
        };
        talk();capture("members");
        auto cards=get("voiceCards"),self=get("memberCard1"),other=get("memberCard2"),muted=get("memberCard6");
        CHECK(cards&&self&&other&&muted&&get("memberListeners")&&!get("memberCard8"));
        CHECK(self->x()==0&&self->y()==0&&self->height()==152&&get("memberCard7")&&get("memberCard7")->y()==164);
        CHECK(cards->property("contentHeight").toReal()<=cards->height());
        CHECK(self->property("glowColor")!=other->property("glowColor")&&muted->property("talking").toBool());
        CHECK(muted->property("glow").toReal()==0&&muted->property("glowColor")!=self->property("glowColor"));
        CHECK(get("memberAvatar5")&&get("memberAvatar5")->opacity()<.45&&get("memberName5")->opacity()==1);
        CHECK(!get("memberMore2")&&get("memberVolumeTag3"));
        auto tag=center(get("memberVolumeTag3"));
        QTest::mouseMove(win,center(get("memberCard3")));QTest::qWait(30);
        QTest::mouseMove(win,tag);QTest::qWait(300);
        CHECK(get("memberVolumeTag3"));
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,tag);
        QTest::qWait(220);capture("members-menu");
        auto slider=get("memberVolume3");
        CHECK(slider&&slider->property("value").toInt()==126&&get("录音"));
        QTest::mouseDClick(win,Qt::LeftButton,Qt::NoModifier,center(slider)+QPoint(20,0));
        QTest::qWait(80);
        CHECK(slider->property("value").toInt()==100&&v.memberPreference("people",3,0).toInt()==100);
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        self->forceActiveFocus();QTest::keyClick(win,Qt::Key_Tab);QTest::qWait(140);
        CHECK(other->hasActiveFocus()&&get("memberMore2"));
        QTest::keyClick(win,Qt::Key_F10,Qt::ShiftModifier);QTest::qWait(210);
        CHECK(get("memberVolume2"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,center(self));QTest::qWait(210);
        CHECK(get("memberGain1"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        other->setFocus(false);QTest::mouseMove(win,{12,24});
        for(int id=9;id<=24;++id)v.users[id].name=QString("观众 %1").arg(id);
        talk();capture("members-compact");
        CHECK(self->height()==46);
        QTest::mouseMove(win,center(other));QTest::qWait(160);
        CHECK(get("memberRowMore2"));
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center(get("memberRowMore2")));QTest::qWait(210);
        CHECK(get("memberVolume2")&&!get("成员显示"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        auto layout=get("memberLayout");CHECK(layout);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center(layout));QTest::qWait(210);
        CHECK(get("卡片"));
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center(get("卡片")));
        QTest::qWait(100);
        CHECK(self->height()==152&&desk.preferenceText("layout/memberView")=="cards");
        CHECK(QMetaObject::invokeMethod(layout,"selectMode",Q_ARG(QString,"compact")));
        for(int id=9;id<=24;++id)v.users.remove(id);
        emit v.changed();QTest::qWait(130);
        CHECK(self->height()==46);
        auto side=get("channelSidebar"),content=get("pageContent");
        CHECK(side&&content);
        QTest::mouseMove(win,{12,24});
        desk.preference("light",true);
        CHECK(QMetaObject::invokeMethod(layout,"selectMode",Q_ARG(QString,"auto")));
        talk();capture("members-light");
        CHECK(self->height()==152&&other->property("glowColor").value<QColor>()==QColor("#7357d6"));
        CHECK(QMetaObject::invokeMethod(layout,"selectMode",Q_ARG(QString,"compact")));
        win->resize(1100,720);QTest::qWait(260);
        CHECK(content->x()==78);
        for(int i=0;i<2;++i){
            CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));
            for(int f=0;f<16;++f){
                QTest::qWait(16);
                // In a narrow window the side bar slides over the page, which stays where it is.
                CHECK(content->x()==78&&content->x()+content->width()==win->width());
            }
            CHECK(win->property("sideOver").toBool()==!i);
            if(!i)CHECK(QTest::qWaitFor([&]{return side->mapToScene({side->width(),0}).x()==78+side->width();},1500));
            capture(i?"channels-closed":"channels-open");
        }
        const bool priorMic=v.mic;
        self->forceActiveFocus();
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(200);
        CHECK(get("memberGain1")&&v.mic==priorMic);
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        other->forceActiveFocus();
        QTest::keyClick(win,Qt::Key_Return);
        // No card with a field is in sight, so the page turns to its chat.
        CHECK(QTest::qWaitFor([&]{return v.info()["peer"].toInt()==2&&!desk.setting("voiceCards");},1500)&&v.beside()==-1&&!get("floatChat"));
        CHECK(warnings.isEmpty());
        return true;
    }
    static bool sidebar(const QString &path){
        Desktop desk(path);
        auto &v=desk.voice;
        v.preview();
        for(int id=1;id<=48;++id){
            v.channels[id]=QString("Room %1").arg(id,2,10,QChar('0'));
            v.parents[id]=0;
        }
        v.users[2].channel=48;
        // Reuse the session id before dispatch. The old action must not reach
        // the replacement member, even when the name and channel are identical.
        int opened=0;
        bool returned=false,early=false,closedOnMove=false;
        QTimer close;
        QObject::connect(&close,&QTimer::timeout,&desk,[&]{
            if(auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget())){
                ++opened;
                early|=!returned;
                if(opened==2){
                    v.users[2].channel=47;
                    emit v.changed();
                    closedOnMove=!box->isVisible();
                }
                box->reject();
            }else if(auto menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                ++opened;
                early|=!returned;
                menu->close();
            }
        });
        close.start(15);
        v.memberVolume(2);
        ++v.users[2].serial;
        CHECK(QTest::qWaitFor([&]{return !v.dialog.busy();},1000)&&!opened);
        v.action("person",2);
        v.users[2].channel=47;
        CHECK(QTest::qWaitFor([&]{return !v.dialog.busy();},1000)&&!opened);
        v.users[2].channel=48;
        v.memberVolume(2);v.memberVolume(2);
        returned=true;
        CHECK(QTest::qWaitFor([&]{return !v.dialog.busy();},1000)&&opened==1&&!early);
        returned=false;
        v.action("person",2);
        returned=true;
        CHECK(QTest::qWaitFor([&]{return !v.dialog.busy();},1000)&&opened==2&&!early&&closedOnMove);
        v.users[2].channel=48;
        returned=false;
        desk.shellOptions("addServer");
        returned=true;
        CHECK(QTest::qWaitFor([&]{return opened==3;},1000)&&!early);
        returned=false;
        desk.roomMenu("tools");
        returned=true;
        CHECK(QTest::qWaitFor([&]{return opened==4;},1000)&&!early);
        close.stop();
        QStringList warnings;
        QQmlApplicationEngine engine;
        QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
            for(const auto &e:errors)warnings<<e.toString();
        });
        auto ctx=engine.rootContext();
        ctx->setContextProperty("desk",&desk);
        ctx->setContextProperty("voice",&v);
        ctx->setContextProperty("screening",&desk.room);
        ctx->setContextProperty("webPlayer",&desk.web);
        engine.load(QUrl("qrc:/Main.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        CHECK(win);
        // This test drives the channel column, so keep it open below 1200 px.
        win->setProperty("autoFoldChannels",false);
        win->show();
        QTest::qWait(280);
        auto get=[&](QString name){return findVisible(win->contentItem(),name);};
        const auto folder=QFileInfo(qEnvironmentVariable("CINESYNC_VOICE_SHOT")).absolutePath();
        auto snapshot=[&](QString file){
            if(qEnvironmentVariableIsSet("CINESYNC_VOICE_SHOT"))win->grabWindow().save(folder+"/"+file+".png");
        };
        auto itemCenter=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
        auto tab=get("voiceTab");auto card=win->findChild<QObject*>("connectionCard");
        CHECK(tab&&card&&!win->findChild<QObject*>("brandButton")&&get("homeTab"));
        CHECK(get("homeTab")->y()==10&&get("homeTab")->mapToScene(QPointF()).y()<tab->mapToScene(QPointF()).y());
        const auto center=tab->mapToScene(tab->boundingRect().center()).toPoint();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
        v.speaking.insert(3);v.unread[-1]=7;v.mic=false;emit v.changed();
        CHECK(tab->property("count")==7&&!tab->property("pulse").toBool()&&get("railVoice")&&get("railMicMuted"));
        QTest::mouseMove(win,center);QTest::qWait(460);
        CHECK(!card->property("visible").toBool());
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,center);QTest::qWait(100);
        CHECK(card->property("visible").toBool());
        CHECK(QMetaObject::invokeMethod(card,"close"));
        QTest::mouseMove(win,QPoint(18,24));QTest::qWait(100);
        // The home deck owns this space. Opening the column there would duplicate it.
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(230);
        CHECK(!win->property("channelsShown").toBool()&&!get("railHandle"));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(460);
        CHECK(get("channelCards")&&get("homeVoiceCard")&&get("homeRoomCard")&&!tab->property("filled").toBool());
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(300);
        CHECK(tab->property("connected").toBool()&&tab->property("filled").toBool());
        // The line lives in the ring of the rail, whether the card is in sight or not.
        CHECK(get("railVoice")->property("live").toBool());
        QTest::mouseMove(win,center);QTest::qWait(520);
        CHECK(card->property("visible").toBool());
        if(qEnvironmentVariableIsSet("CINESYNC_VOICE_SHOT"))win->grabWindow().save(qEnvironmentVariable("CINESYNC_VOICE_SHOT"));
        auto leave=get("cardLeave");CHECK(leave);
        const auto exitCenter=itemCenter(leave);
        // The 14 px padding and the button must both keep the card open.
        QTest::mouseMove(win,leave->mapToScene({-8,leave->height()/2}).toPoint());QTest::qWait(540);
        CHECK(card->property("visible").toBool());
        QTest::mouseMove(win,exitCenter);
        v.speaking.clear();emit v.changed();QTest::qWait(540);
        CHECK(card->property("visible").toBool()&&qAbs(itemCenter(leave).y()-exitCenter.y())<=1);
        QTest::mouseMove(win,QPoint(520,420));
        CHECK(QTest::qWaitFor([&]{return !card->property("visible").toBool();},1000));
        QTest::mouseMove(win,QPoint(18,24));CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));
        v.speaking.remove(3);v.mic=true;emit v.changed();
        QTest::qWait(380);QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center);
        QTest::qWait(240);
        CHECK(win->property("mode")==3&&tab->property("count")==0&&!tab->property("pulse").toBool());
        QTest::mouseMove(win,QPoint(18,24));
        auto directory=get("channelDirectory");CHECK(directory);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,itemCenter(directory));QTest::qWait(100);
        auto tree=get("voiceTree");
        CHECK(tree&&tree->property("count").toInt()>48);
        CHECK(QMetaObject::invokeMethod(tree,"positionViewAtEnd"));
        QTest::qWait(60);
        const auto top=tree->property("contentY").toReal();
        QPointer<QQuickItem> peer=get("voiceMemberRow2");
        CHECK(top>300&&peer);
        for(int tick=0;tick<32;++tick){
            if(tick%2)v.speaking.insert(2);else v.speaking.remove(2);
            v.unread[2]=tick%3;
            emit v.changed();
            emit v.speakerLevel(2,60);
            QTest::qWait(10);
        }
        qInfo()<<"Voice tree scroll before/after"<<top<<tree->property("contentY")<<"same member"<<bool(peer);
        CHECK(qAbs(tree->property("contentY").toReal()-top)<1);
        CHECK(peer&&peer==get("voiceMemberRow2")&&get("speakerWave2"));
        v.speaking.remove(2);
        emit v.changed();
        CHECK(!get("speakerWave2"));
        v.users[2].amplitude=70;
        v.activity[2]=v.elapsed.elapsed();
        v.speaking.insert(2);
        emit v.changed();
        auto wave=get("speakerWave2");
        CHECK(wave&&wave->property("levels").value<QJSValue>().property(4).toInt()==70);
        v.users[3].listening.insert(1);
        emit v.changed();
        QTest::qWait(50);
        CHECK(peer&&peer==get("voiceMemberRow2"));
        CHECK(qAbs(peer->mapToItem(tree,QPointF(0,peer->height())).y()-tree->height())<1);
        v.users[3].listening.clear();
        emit v.changed();
        QTest::qWait(50);
        CHECK(peer&&peer==get("voiceMemberRow2"));
        auto search=get("voiceTreeSearch");
        CHECK(search);
        search->setProperty("text","Room 48");
        QTest::qWait(50);
        CHECK(tree->property("count").toInt()<10&&get("voiceChannelRow48"));
        search->setProperty("text","");
        QTest::qWait(50);
        CHECK(tree->property("count").toInt()>48);
        engine.collectGarbage();
        const auto normalHeight=tree->height();
        for(int i=0;i<48;i++){
            const bool chat=i%4<2;
            auto button=get(chat?"voiceSection":"movieSection");
            CHECK(button);
            auto prop=chat?"voiceFold":"roomFold";
            bool previous=win->property(prop).toBool();
            const auto at=button->mapToScene({button->width()/2,button->height()/2}).toPoint();
            QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,at);
            CHECK(win->property(prop).toBool()!=previous);
            emit v.changed();
            QTest::qWait(i<4?280:20);
            if(i<4){
                auto arrow=get(chat?"voiceFoldArrow":"movieFoldArrow");
                CHECK(arrow&&qAbs(arrow->rotation()-(previous?90:0))<1);
                if(i==2)CHECK(tree->height()>normalHeight);
            }
        }
        QTest::qWait(260);
        CHECK(get("voiceTree")&&get("movieSection")&&qAbs(tree->height()-normalHeight)<1);
        CHECK(refresh(desk,win));
        // v1.5.0 could remember an open empty auditorium outside a room.
        desk.preference("hallIdleOpen",true);
        desk.room.leave();
        win->resize(1280,760);
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(350);
        CHECK(get("roomLobby")&&!get("channelRoomBanner")&&get("createRoomNow")&&get("joinRoomNow"));
        // Without a room the form has the main card, so the strip has no 连接.
        CHECK(get("roomStrip")&&!get("connectTab")&&!get("chatTab"));
        CHECK(get("seatsTab")&&!get("seatsTab")->isEnabled()&&get("timeTab")&&!get("timeTab")->isEnabled());
        CHECK(!get("roomPanel"));
        CHECK(get("playbackCard")&&get("togglePlay")&&!get("togglePlay")->isEnabled()&&!get("movieProgress")->isEnabled());
        QTest::mouseMove(win,itemCenter(get("seatsTab")));QTest::qWait(470);
        CHECK(!get("roomPreview"));
        QTest::mouseClick(win,Qt::LeftButton,{},itemCenter(get("seatsTab")));QTest::qWait(320);
        CHECK(get("roomLobby")&&!get("roomPanel"));
        CHECK(!get("syncHost")&&get("roomMethod"));
        snapshot("room-offline");
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(320);
        CHECK(win->property("channelsFolded").toBool()&&v.online());
        auto switcher=get("voiceView");CHECK(switcher);
        const int previousView=switcher->property("currentIndex").toInt();
        CHECK(QMetaObject::invokeMethod(switcher,"picked",Q_ARG(int,0)));
        QTest::qWait(240);CHECK(get("voiceCards"));
        snapshot("voice-connected");
        QTest::mouseMove(win,itemCenter(tab));
        CHECK(QTest::qWaitFor([&]{return card->property("visible").toBool();},900));
        leave=get("cardLeave");CHECK(leave);
        QTest::mouseMove(win,itemCenter(leave));QTest::qWait(540);
        CHECK(card->property("visible").toBool()&&leave->property("hovered").toBool());
        snapshot("voice-hover");
        CHECK(QMetaObject::invokeMethod(switcher,"picked",Q_ARG(int,previousView)));
        QTest::qWait(240);
        CHECK(switcher->property("currentIndex").toInt()==previousView&&card->property("visible").toBool());
        QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,itemCenter(leave));
        QTest::qWait(520);
        CHECK(card->property("visible").toBool()&&leave->property("pressed").toBool());
        QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,itemCenter(leave));
        CHECK(QTest::qWaitFor([&]{return !v.online()&&!card->property("visible").toBool();},1000));
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));
        qInfo()<<"PASS folded voice card: padding, speaker change, leave, reopen and held exit";
        QTest::qWait(300);
        win->resize(1280,760);
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        // Complete the automatic expansion before requesting the fixture's
        // exact size, even on the 800-pixel offscreen display.
        CHECK(QTest::qWaitFor([&]{return !win->property("viewChanging").toBool();},900));
        win->resize(1280,760);
        QTest::qWait(320);
        CHECK(win->size()==QSize(1280,760));
        CHECK(get("voiceStart")&&get("temporaryServer")&&get("addVoiceServer")&&!get("recentServer"));
        auto serverArea=[&](const QString &item){
            auto list=get("voiceStart"),tile=get(item);
            if(!list||!tile)return false;
            const auto top=list->mapToScene({0,0}).y();
            const auto y=tile->mapToItem(list,{0,0}).y();
            qInfo()<<"Voice server viewport"<<win->size()<<top<<list->height()<<item<<y<<tile->height();
            return list->height()>win->height()*.55&&top<win->height()*.4&&y>=0&&y+tile->height()<=list->height();
        };
        CHECK(serverArea("temporaryServer"));
        snapshot("voice-empty");
        for(int i=0;i<3;++i){
            const QString host=QString("voice%1.example").arg(i);
            const QString k="profiles/"+v.profileKey(host,64738)+"/";
            v.config.setValue(k+"server",host);
            v.config.setValue(k+"name","小刘");
            v.config.setValue(k+"port",64738);
            v.config.setValue(k+"title",QStringList{"同步影院","朋友的服务器","东京节点"}.at(i));
            v.config.setValue(k+"lastChannel","放映厅");
        }
        v.config.setValue("server","voice1.example");v.config.setValue("port",64738);
        v.host="voice2.example";v.port=64738;v.notice="需要密码";v.passwordNeeded=true;
        emit v.profilesChanged();emit v.changed();QTest::qWait(300);
        CHECK(get("recentServer")&&get("serverTile")&&get("重新验证密码")&&get("addVoiceServer"));
        CHECK(findVisible(get("recentServer"),"朋友的服务器"));
        snapshot("voice-offline");
        v.passwordNeeded=false;v.pending=QString(64,'a');emit v.changed();QTest::qWait(140);
        CHECK(get("已核对指纹，信任并连接")&&!get("重新验证密码"));
        snapshot("voice-trust");
        v.pending.clear();v.notice.clear();emit v.changed();QTest::qWait(120);
        CHECK(!get("已核对指纹，信任并连接")&&get("recentServer"));
        CHECK(serverArea("recentServer"));
        snapshot("voice-saved");
        win->resize(790,520);QTest::qWait(280);
        CHECK(serverArea("recentServer"));
        snapshot("voice-small");
        QStringList extra;
        for(int i=0;i<20;++i){
            const auto host=QString("room%1.invalid").arg(i);
            const auto path="profiles/"+v.profileKey(host,64738);
            extra<<path;
            v.config.setValue(path+"/server",host);
            v.config.setValue(path+"/title",QString("放映厅 %1").arg(i+1));
            v.config.setValue(path+"/name","小刘");
        }
        emit v.profilesChanged();QTest::qWait(230);
        auto servers=get("voiceStart");CHECK(servers);
        const auto end=servers->property("contentHeight").toReal()-servers->height();
        CHECK(end>2*servers->height()&&serverArea("recentServer"));
        servers->setProperty("contentY",end);QTest::qWait(180);
        CHECK(serverArea("addVoiceServer")&&serverArea("temporaryConnection"));
        snapshot("voice-long-bottom");
        servers->setProperty("contentY",0.0);
        for(const auto &key:extra)v.config.remove(key);
        emit v.profilesChanged();QTest::qWait(150);
        CHECK(serverArea("recentServer"));
        // One server, one line. The one used last leads, and only when the page opens.
        const auto lines=[&]{QStringList list;for(const auto &id:get("voiceStart")->property("rows").toList())list<<v.config.value("profiles/"+id.toString()+"/server").toString();return list;};
        CHECK(lines().size()==3&&lines().first()=="voice1.example");
        CHECK(get("recentServer")->height()==62&&get("serverTile")->height()==62);
        v.config.setValue("profiles/"+v.profileKey("voice2.example",64738)+"/usedAt",QDateTime::currentSecsSinceEpoch()-86400*3);
        emit v.profilesChanged();QTest::qWait(80);
        CHECK(lines().first()=="voice1.example"&&findVisible(win->contentItem(),"3 天前"));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));QTest::qWait(300);
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));QTest::qWait(400);
        CHECK(lines().first()=="voice2.example"&&lines()[1]=="voice1.example");
        QTest::mouseClick(win,Qt::LeftButton,{},itemCenter(get("temporaryConnection")));QTest::qWait(250);
        CHECK(get("temporaryServer")&&get("temporaryHost")&&get("temporaryConnect"));
        QTest::mouseClick(win,Qt::LeftButton,{},itemCenter(get("temporaryConnection")));QTest::qWait(250);
        CHECK(!get("temporaryServer"));
        qInfo()<<"PASS long server list, top, add and temporary connection reachable";
        win->resize(1280,760);QTest::qWait(280);
        // Start in sync-only mode without ever reporting an online audio session.
        v.dataOnly=true;v.preview();v.mic=false;emit v.changed();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::qWait(280);
        CHECK(!get("railVoice")->property("live").toBool()&&get("voiceStart"));
        CHECK(serverArea("闭麦加入语音"));
        snapshot("voice-sync-only");
        v.leave();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::qWait(260);
        CHECK(serverArea("recentServer"));
        // Exercise the actual form buttons, restricting both listeners to loopback.
        desk.room.discoverPlayers=false;
        auto press=[&](const QString &key){
            auto item=get(key);if(!item)return false;
            QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,item->mapToScene(item->boundingRect().center()).toPoint());
            QTest::qWait(160);
            return true;
        };
        CHECK(press("movieTab")&&get("roomLobby")&&press("roomAdvanced"));
        CHECK(get("roomMethod")&&get("roomStart"));
        get("roomStart")->setProperty("addresses",QStringList{"127.0.0.1"});
        get("roomMethod")->setProperty("currentIndex",2);
        QTest::qWait(100);
        CHECK(get("roomInterface")&&get("roomInterface")->property("currentText")=="127.0.0.1");
        QTcpServer reserve;
        CHECK(reserve.listen(QHostAddress::LocalHost,0));
        CHECK(get("roomPort"));
        get("roomPort")->setProperty("text",QString::number(reserve.serverPort()));
        reserve.close();
        // Nobody has given a name yet: it is asked for, and the room opens with it.
        CHECK(press("createRoomNow")&&!desk.room.online());
        const auto ask=win->findChild<QObject*>("nameAsk");
        CHECK(ask&&ask->property("visible").toBool());
        for(QChar c:QString("Tester"))QTest::keyClick(win,c.toLatin1());
        QTest::keyClick(win,Qt::Key_Return);
        CHECK(QTest::qWaitFor([&]{return desk.room.online();},2500)&&win->property("nickname").toString()=="Tester");
        CHECK(desk.room.invitation().startsWith("cinesync://127.0.0.1:"));
        CHECK(desk.room.info()["inviteMark"].toString()==desk.room.invitation().right(4));
        if(qApp->platformName()=="offscreen"){
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
            QTest::qWait(520);
            CHECK(press("homeInvite")&&QApplication::clipboard()->text()==desk.room.invitation());
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
            QTest::qWait(520);
        }
        Room applicant;
        applicant.join("小林",desk.room.invitation());
        CHECK(QTest::qWaitFor([&]{return applicant.online()&&desk.room.info()["members"].toList().size()==2;},2500));
        const auto busy=get("navRail")->property("busyColor").value<QColor>();
        CHECK(!get("movieLamp")&&busy.isValid()&&!win->property("compact").toBool());
        win->resize(1280,760);QTest::qWait(400);
        snapshot("rail-idle");
        applicant.requestLead(true);
        CHECK(QTest::qWaitFor([&]{auto lamp=get("movieLamp");return lamp&&lamp->property("color").value<QColor>()==busy;},2000));
        CHECK(!desk.room.info()["waiting"].toBool());
        QTest::qWait(230);
        snapshot("rail-request");
        applicant.requestLead(false);
        CHECK(QTest::qWaitFor([&]{return !get("movieLamp");},2000));
        // The word 主控 in the card opens the rights, only for whoever leads.
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));QTest::qWait(700);
        auto inside=[&](const char *name){
            auto item=get(name),card=get("homeRoomCard");
            return item&&card&&card->mapRectToScene(card->boundingRect()).contains(item->mapRectToScene(item->boundingRect()));
        };
        const bool locked=desk.room.info()["locked"].toBool();
        CHECK(press("cardHostKey")&&inside("hostEverybody")&&inside("hostHandOver")&&press("hostEverybody"));
        CHECK(QTest::qWaitFor([&]{return desk.room.info()["locked"].toBool()!=locked;},1500)&&get("hostEverybody"));
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(250);
        CHECK(!get("hostEverybody")&&press("cardHostKey")&&press("cardHostKey")&&!get("hostEverybody"));
        CHECK(press("cardHostKey")&&press("hostHandOver"));QTest::qWait(250);
        CHECK(inside("hostHeir")&&press("hostHeir"));QTest::qWait(250);
        // The safe answer has the focus.
        CHECK(inside("hostGive")&&get("hostKeep")&&get("hostKeep")->hasActiveFocus());
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(250);
        CHECK(!get("hostGive")&&desk.room.leading());
        CHECK(press("cardHostKey"));QTest::keyClick(win,Qt::Key_Down);
        CHECK(get("hostHandOver")&&get("hostHandOver")->hasActiveFocus());
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(250);
        CHECK(press("hostHeir"));QTest::qWait(250);
        CHECK(press("hostGive")&&QTest::qWaitFor([&]{return applicant.leading();},2000));
        CHECK(QTest::qWaitFor([&]{return !get("cardHostKey")&&!get("hostGive");},1500));
        applicant.give(desk.room.info()["me"].toString());
        CHECK(QTest::qWaitFor([&]{return desk.room.leading()&&get("cardHostKey");},2000));
        QTest::qWait(150);
        // Losing the lead closes the open menu. The watch page has its own key.
        CHECK(press("cardHostKey")&&get("hostEverybody"));
        desk.room.give(applicant.info()["me"].toString());
        CHECK(QTest::qWaitFor([&]{return !get("hostEverybody")&&!get("cardHostKey");},2000));
        // The other side hears of it a moment later, and can only give back what it already has.
        CHECK(QTest::qWaitFor([&]{return applicant.leading();},2000));
        applicant.give(desk.room.info()["me"].toString());
        CHECK(QTest::qWaitFor([&]{return desk.room.leading();},2000));
        applicant.leave();
        desk.room.leave();
        Room guestHost;
        guestHost.host("Test","127.0.0.1",0);
        CHECK(QTest::qWaitFor([&]{return guestHost.online();},2500));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(300);
        CHECK(get("roomInvitation"));
        get("roomInvitation")->setProperty("text",guestHost.invitation());
        CHECK(press("joinRoomNow")&&QTest::qWaitFor([&]{return desk.room.online();},2500));
        v.preview();v.mic=false;v.speaking.clear();emit v.changed();
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(300);
        auto movie=get("movieTab");CHECK(movie&&win->property("channelsFolded").toBool());
        QTest::mouseMove(win,QPoint(22,30));QTest::qWait(170);
        for(bool light:{false,true}){
            desk.preference("light",light);QTest::qWait(220);
            // The rings carry the connection; no lamp without a reason.
            CHECK(get("railVoice")->property("live").toBool()&&get("railFilm")->property("live").toBool());
            CHECK(!get("movieLamp")&&get("railMicMuted"));
            snapshot(light?"rail-both-light":"rail-both-dark");
        }
        desk.preference("light",false);QTest::qWait(200);
        QTest::mouseMove(win,itemCenter(tab));
        CHECK(QTest::qWaitFor([&]{return card->property("visible").toBool();},1000));
        // Briefly crossing the room icon en route to the voice card must
        // not redirect the button to the other connection.
        QTest::mouseMove(win,itemCenter(movie));QTest::qWait(100);
        leave=get("cardLeave");CHECK(leave);
        QTest::mouseMove(win,itemCenter(leave));QTest::qWait(540);
        CHECK(card->property("visible").toBool()&&card->property("page").toInt()==3);
        CHECK(leave->property("text").toString()=="退出语音");
        QTest::mouseMove(win,itemCenter(movie));
        CHECK(QTest::qWaitFor([&]{return card->property("visible").toBool()&&card->property("page").toInt()==2;},1000));
        leave=get("cardLeave");CHECK(leave&&leave->property("text").toString()=="退出影厅");
        QTest::mouseMove(win,itemCenter(leave));QTest::qWait(540);
        CHECK(leave->property("hovered").toBool());
        snapshot("movie-hover");
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,itemCenter(leave));
        CHECK(QTest::qWaitFor([&]{return !desk.room.online()&&!card->property("visible").toBool();},1000));
        CHECK(v.online()&&get("railVoice")->property("live").toBool()&&!get("railFilm")->property("live").toBool());
        qInfo()<<"PASS cross-icon hover and explicit room exit preserved voice";
        v.leave();guestHost.leave();
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS voice tree updates, listener changes, filtering and rapid section clicks";
        return true;
    }
    static bool refresh(Desktop &desk,QQuickWindow *win){
        auto &v=desk.voice;
        auto get=[&](QString name){return findVisible(win->contentItem(),name);};
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::qWait(250);
        auto feed=get("voiceFeed");
        CHECK(feed);
        for(int i=0;i<70;++i)v.post("Test",QString("Message %1").arg(i),-1,{},false);
        QTest::qWait(120);
        feed->setProperty("follow",false);
        feed->setProperty("contentY",600.);
        QTest::qWait(80);
        const auto before=feed->property("contentY").toReal();
        v.post("Other","DM",2,{},false);
        QTest::qWait(80);
        const auto other=feed->property("contentY").toReal();
        v.post("Test","New", -1,{},false);
        QTest::qWait(80);
        const auto after=feed->property("contentY").toReal();
        qInfo()<<"Chat reading position before, after DM and after channel message"<<before<<other<<after;
        CHECK(before>0&&qAbs(other-before)<1&&qAbs(after-before)<1);
        auto target=get("chatTarget");
        CHECK(target);
        auto model=target->property("model").value<QObject*>();
        CHECK(model);
        v.privateChat(2);
        QTest::qWait(60);
        CHECK(target->property("currentValue").toInt()==2);
        CHECK(feed->property("count").toInt()==1&&feed->property("follow").toBool());
        for(int i=0;i<12;++i){v.users[2].selfMute=bool(i%2);emit v.changed();}
        CHECK(target->property("model").value<QObject*>()==model&&target->property("currentValue").toInt()==2);
        v.privateChat(-1);
        QTest::qWait(120);
        CHECK(feed->property("count").toInt()==71&&feed->property("atYEnd").toBool());
        v.post("Test","New",-1,{},false);
        QTest::qWait(100);
        CHECK(feed->property("count").toInt()==72&&feed->property("atYEnd").toBool());
        auto view=get("voiceView");
        CHECK(view&&view->property("currentIndex").toInt()==1);
        const auto origin=view->mapToScene(QPointF());
        const auto roomId=v.info()["channel"].toInt();
        CHECK(v.channels.contains(roomId));
        const auto originalName=v.channels[roomId];
        v.channels[roomId]=QString(90,QChar(0x5f71));
        emit v.changed();
        for(int choice:{0,1,0,1}){
            CHECK(QMetaObject::invokeMethod(view,"picked",Q_ARG(int,choice)));
            QTest::qWait(240);
            qInfo()<<"voiceView"<<win->size()<<choice<<origin<<view->mapToScene(QPointF());
            CHECK(view->property("currentIndex").toInt()==choice&&view->mapToScene(QPointF())==origin);
        }
        v.channels[roomId]=originalName;
        emit v.changed();
        desk.room.demo(2);
        CHECK(QTest::qWaitFor([&]{return desk.room.info()["members"].toList().size()==3;},4000));
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(420);
        QPointer<QQuickItem> seat=get("seatA1"),button=get("roomMemberActions");
        CHECK(seat&&button);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,button->mapToScene({button->width()/2,button->height()/2}).toPoint());
        QTest::qWait(180);
        bool menu=get("转交主控");
        for(int i=0;i<8;++i){emit desk.room.changed();QTest::qWait(16);}
        qInfo()<<"Same seat, member button, menu before/after"<<bool(seat)<<bool(button)<<menu<<bool(get("转交主控"));
        CHECK(seat&&button&&menu&&get("转交主控"));
        QTest::keyClick(win,Qt::Key_Escape);
        return true;
    }
};

static bool checkCards(const QString &path,bool restart,bool snapshot){
    Desktop desk(path);
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
        for(const auto &e:errors){warnings<<e.toString();qWarning()<<e;}
    });
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);
    ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("screening",&desk.room);
    ctx->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));
    CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
    win->resize(1180,810);win->show();win->requestActivate();
    auto get=[&](const QString &name){return findVisible(win->contentItem(),name);};
    auto click=[&](const QString &name){
        auto p=get(name);
        if(!p||!p->isEnabled()){qWarning()<<"Missing or disabled"<<name;return false;}
        const auto pos=p->mapToScene(p->boundingRect().center()).toPoint();
        if(!QRect(QPoint(),win->size()).contains(pos)){qWarning()<<"Off screen"<<name<<pos;return false;}
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,pos);
        QTest::qWait(145);return true;
    };
    auto close=[&]{QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(350);return bool(get("homeManage"));};
    auto shot=[&](QString name){return !snapshot||win->grabWindow().save(name+".png");};
    CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
    QTest::qWait(450);
    CHECK(get("voiceTab")&&get("movieTab")&&get("homeManage"));
    if(!restart){
        auto voice=get("homeVoiceCard");CHECK(voice&&get("homeRoomCard")&&get("homeSetup"));
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,voice->mapToScene(voice->boundingRect().center()).toPoint());
        QTest::qWait(230);
        CHECK(shot("remove")&&get("从首页移除")&&click("从首页移除"));QTest::qWait(230);
        CHECK(!get("homeVoiceCard")&&get("homeRoomCard")&&get("voiceTab"));
        CHECK(get("homeRoomCard")->width()==get("homeCell-quick")->width());
        CHECK(shot("single")&&click("homeManage"));QTest::qWait(370);
        CHECK(get("homeCardsList")&&shot("manage"));
        CHECK(click("homeCardToggle-sync")&&click("homeCardToggle-quick")&&close());
        CHECK(get("首页暂无卡片")&&!get("homeRoomCard")&&!get("homeCell-quick")&&shot("empty"));
        CHECK(click("homeManage"));QTest::qWait(370);
        CHECK(click("homeCardToggle-voice")&&close());
        CHECK(get("homeVoiceCard")&&!get("homeRoomCard")&&get("movieTab"));
        CHECK(desk.preferenceText("layout/homeHidden")=="sync,quick");
    }else{
        CHECK(get("homeVoiceCard")&&!get("homeRoomCard")&&!get("homeCell-quick"));
        CHECK(QMetaObject::invokeMethod(win,"resetLayout"));QTest::qWait(150);
        CHECK(get("homeRoomCard")&&get("homeCell-quick"));
        CHECK(QMetaObject::invokeMethod(win,"undoLayout"));QTest::qWait(150);
        CHECK(!get("homeRoomCard")&&!get("homeCell-quick"));
        CHECK(click("homeManage"));QTest::qWait(370);
        CHECK(click("resetHomeCards")&&close());
        CHECK(get("homeVoiceCard")&&get("homeRoomCard")&&get("homeSetup"));
        CHECK(desk.preferenceText("layout/homeHidden").isEmpty());
    }
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS home card mouse and persistence, restarted"<<restart;
    return true;
}

// Exercise the live timer and the actual room controls, including interrupted transitions.
struct SoloChecks {
    static bool folded(Desktop &desk,QQuickWindow *win){
        auto find=[&](const QString &n){return findVisible(win->contentItem(),n);};
        desk.preference("hallPlayerFold",true);
        QTest::qWait(270);
        QPromise<Transport> gate;
        gate.start();
        auto &s=desk.alone;
        s.poll.setFuture(gate.future());
        auto cleanup=qScopeGuard([&]{
            desk.preference("hallPlayerFold",false);
            desk.soloWatch(false);
            gate.addResult(Transport{});gate.finish();
        });
        CHECK(s.on&&find("playerTitle")&&!find("movieProgress"));
        CHECK(find("screeningDrop")&&find("screeningDrop")->isEnabled());
        s.state={true,false,10.,300.,40};
        s.path="sample-"+QString(160,'x')+".mp4";
        emit desk.soloChanged();
        QTest::qWait(80);
        auto title=find("playerTitle");CHECK(title);
        auto point=title->mapToScene(title->boundingRect().center()).toPoint();
        QTest::mouseMove(win,point);
        CHECK(QTest::qWaitFor([&]{return find("movieProgress")&&!find("playerTitle");},500));
        auto bar=find("movieProgress");CHECK(bar&&bar->isEnabled()&&bar->width()>70);
        auto at=[&](double f){return bar->mapToScene(QPointF(bar->width()*f,bar->height()/2)).toPoint();};
        QTest::mousePress(win,Qt::LeftButton,{},at(.3));
        const auto outside=at(.75)-QPoint(0,48);
        QTest::mouseMove(win,outside);
        s.state.position=12;emit desk.soloChanged();QTest::qWait(45);
        CHECK(bar->isVisible()&&bar->property("pressed").toBool()&&!s.next.active);
        CHECK(qAbs(bar->property("value").toDouble()-225)<12);
        QTest::mouseRelease(win,Qt::LeftButton,{},outside);
        CHECK(s.next.active&&!s.next.playing&&qAbs(s.next.position-225)<12);
        CHECK(QTest::qWaitFor([&]{return find("playerTitle")&&!find("movieProgress");},500));
        desk.preference("hallPlayerFold",false);QTest::qWait(270);
        CHECK(find("movieProgress")==bar&&find("playerTitle"));
        return true;
    }
    static bool pending(Desktop &desk){
        desk.soloWatch(true);
        QPromise<Transport> gate;
        gate.start();
        auto &s=desk.alone;
        s.poll.setFuture(gate.future());
        s.reading=desk.playbackEpoch->load();
        const auto before=s.reading;
        s.state={true,true,10.,300.,40};
        desk.soloSeek(120);desk.soloToggle();desk.soloVolume(65);
        const bool kept=s.next.active&&s.next.intent==PotIntent::Position&&!s.next.playing&&
                         qAbs(s.next.position-120)<.1&&s.volume==65;
        desk.soloWatch(false);
        const bool cancelled=desk.playbackEpoch->load()!=before&&!s.next.active&&!s.state.valid&&s.volume<0;
        gate.addResult(Transport{});gate.finish();
        qInfo()<<"queued seek + toggle"<<kept<<"cancel in-flight"<<cancelled;
        return kept&&cancelled;
    }
};
static bool checkMotion(const QString &path){
    Desktop desk(path);
    desk.preference("homeSetupHidden",true);
    desk.preference("hallMembersFold",true);
    QQmlApplicationEngine engine;
    QStringList warnings;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){
        for(const auto &e:errors)warnings<<e.toString();
    });
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);
    ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("screening",&desk.room);
    ctx->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));
    CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    CHECK(win);
    win->resize(1320,800);win->show();win->requestActivate();
    auto page=[&](int n){return QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(n)));};
    auto find=[&](QString name){return findVisible(win->contentItem(),name);};
    auto center=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
    auto click=[&](QQuickItem *item){QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center(item));};
    CHECK(page(4));
    QTest::qWait(350);
    auto home=find("homeView");
    CHECK(home&&find("homeVoiceCard")&&find("homeRoomCard"));
    if(qApp->arguments().contains("--audit")){
        const bool commands=SoloChecks::pending(desk);
        CHECK(page(2));QTest::qWait(400);
        CHECK(SoloChecks::folded(desk,win));
        CHECK(page(4));QTest::qWait(360);
        auto wave=home->findChild<QObject*>("homeVoiceWave");
        CHECK(wave);
        const auto shots=qEnvironmentVariable("CINESYNC_AUDIT_DIR");
        if(!shots.isEmpty()){
            for(QSize size:{QSize(790,520),QSize(1200,560),QSize(1236,736),QSize(900,1000),QSize(1920,1080)}){
                win->resize(size);QTest::qWait(300);
                qInfo()<<"requested"<<size<<"got"<<win->size();
                CHECK(win->grabWindow().save(shots+"/home-"+QString::number(size.width())+".png"));
                CHECK(page(2));QTest::qWait(420);
                CHECK(win->grabWindow().save(shots+"/offline-"+QString::number(size.width())+".png"));
                CHECK(page(4));QTest::qWait(350);
            }
        }
        for(int delay:{100,400,800,1400}){
            wave->setProperty("info",QVariantMap{{"online",true},{"channel",1}});
            QTest::qWait(delay);
            wave->setProperty("info",QVariantMap{{"online",false}});
            QTest::qWait(110);win->grabWindow();
            qInfo()<<"exit"<<delay<<"ms"<<wave->property("transitionKind")<<wave->property("live");
            QTest::qWait(400);
        }
        QQuickItem *cards=nullptr;
        for(auto child:home->findChildren<QQuickItem*>())if(child->metaObject()->indexOfProperty("foldJoint")>=0){cards=child;break;}
        CHECK(cards);
        for(auto key:{"Voice","Room","Joint"})
            CHECK(QMetaObject::invokeMethod(cards,"foldCard",Q_ARG(QVariant,QVariant(key)),Q_ARG(QVariant,QVariant(true))));
        const QStringList habits{"cardJoined","miniCardJoined","miniCardFoldVoice","miniCardFoldRoom","miniCardFoldJoint","miniCardsReady"};
        for(auto key:habits)desk.preference(key,true);
        CHECK(QMetaObject::invokeMethod(win,"resetLayout"));QTest::qWait(100);
        bool reset=true,undo=true;
        for(auto key:{"Voice","Room","Joint"}) reset&=!desk.setting(QString("cardFold")+key)&&!cards->property(qPrintable(QString("fold")+key)).toBool();
        for(auto key:habits)reset&=!desk.setting(key);
        CHECK(QMetaObject::invokeMethod(win,"undoLayout"));QTest::qWait(100);
        for(auto key:habits)undo&=desk.setting(key);
        for(auto key:{"Voice","Room","Joint"}) undo&=desk.setting(QString("cardFold")+key)&&cards->property(qPrintable(QString("fold")+key)).toBool();
        qInfo()<<"reset"<<reset<<"undo"<<undo<<"warnings"<<warnings.size()<<warnings.value(0);
        CHECK(commands&&reset&&undo&&warnings.isEmpty());
        return true;
    }
    const auto frames=qEnvironmentVariable("CINESYNC_MOTION_FIXTURE");
    if(!frames.isEmpty()){
        // Real dashboard with a local model only. No provider is loaded.
        ctx->setContextProperty("sampleCover",QUrl::fromLocalFile(frames+"/../poster.jpg"));
        ctx->setContextProperty("sampleBanner",QUrl::fromLocalFile(frames+"/../banner.jpg"));
        QQmlComponent fixture(&engine);
        fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Window {
    id:view;visible:true;width:1152;height:604;color:B.Theme.bg
    property int step:0
    property bool enabledVoice:step>=2&&step<6
    property bool watching:step>=3&&step<7
    property var talk:Object.assign({},voice.info,{online:enabledVoice,busy:step===1,
        title:"CineSync",room:"周末闲聊",channel:7,members:enabledVoice?voice.info.members:[]})
    property var room:({online:watching,mumble:step>=5,canControl:true,mumbleChannel:7,members:watching?voice.info.members:[],
        film:step>=4&&watching?"魔法少女小圆":"",mediaPath:step>=4&&watching?"sample":"",ep:step>=4&&watching?"S01E01":""})
    property bool hasLibrary:true
    property bool settingsShown:false
    property bool hasVoice:true
    property bool hasSync:true
    property var entryPages:[0,8]
    property var providers:[{page:8,glyph:"route",dormant:true,plugin:{railActivity:{state:"idle"}}}]
    function homeShows(key){return true}
    property var homeEntries:[{key:"addon:library",label:"影视库",page:0,card:true,
        provider:board.library,url:"qrc:/addons/library/home/LibraryCard.qml"},
        {key:"addon:netch",page:8,source:providers[0],card:true,legacy:true}]
    B.Dashboard {id:board;objectName:"fixture";x:22;y:21;width:parent.width-44;height:implicitHeight;shell:view;firstUse:false
        library:({homeRows:[{title:"魔法少女小圆",groupId:"show",ident:1,ep:"S01E01",path:"sample"}],
                  artwork:{show:{poster:sampleCover,banner:sampleBanner}}})
        time:({position:708,duration:1440,ready:view.watching&&view.step>=4,playing:true})
    }
})QML",QUrl("qrc:/fixture.qml"));
        if(fixture.isError())qWarning()<<fixture.errors();
        std::unique_ptr<QObject> holder(fixture.create());
        auto view=qobject_cast<QQuickWindow*>(holder.get());CHECK(view);
        desk.voice.preview();
        auto dashboard=view->findChild<QQuickItem*>("fixture");CHECK(dashboard);
        dashboard->setProperty("joinCards",true);
        QTest::qWait(170);
        QElapsedTimer timer;timer.start();
        auto grip=findVisible(view->contentItem(),"homeDivider");
        CHECK(grip);
        const QPoint press=center(grip);
        const auto original=dashboard->property("leftSize").toReal();
        for(int i=0;i<264;++i){
            if(i==2)QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,press);
            if(i>=3&&i<=15)QTest::mouseMove(view,press+QPoint((i-2)*5,0),1);
            if(i==16){
                QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,press+QPoint(65,0));
                CHECK(dashboard->property("leftSize").toReal()>original+45);
                CHECK(!desk.preferenceText("layout/homeWidths").isEmpty());
            }
            int state=i<18?0:i<44?1:i<78?2:i<108?3:i<132?4:i<181?5:i<222?6:7;
            view->setProperty("step",state);
            if((i>=57&&i<76)||(i>=156&&i<176))emit desk.voice.speakerLevel(2,75);
            if(i==174)CHECK(dashboard->property("merged").toBool());
            if(i==215)CHECK(!dashboard->property("merged").toBool());
            QTest::qWait(qMax(1,static_cast<int>(i*1000/24+40-timer.elapsed())));
            const auto shot=view->grabWindow();
            CHECK(shot.save(frames+QString("/frame%1.png").arg(i,3,10,QChar('0'))));
        }
        CHECK(warnings.isEmpty());
        return true;
    }
    desk.leanOffered=true;desk.preference("simpleHome",true);
    CHECK(QTest::qWaitFor([&]{return find("homeVoiceCard")->height()<230;},800));
    desk.preference("simpleHome",false);
    CHECK(QTest::qWaitFor([&]{return find("homeVoiceCard")->height()>250;},800));
    const auto wave=home->findChild<QObject*>("homeVoiceWave");
    CHECK(wave);
    const auto phase=wave->property("phase");
    const bool still=desk.reduceMotion();
    if(!still){
        CHECK(QTest::qWaitFor([&]{return wave->property("phase")!=phase;},1200));
    }else CHECK(!home->property("waveActive").toBool());
    CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(10))));
    // It goes on while the cards are on their way into the side bar.
    CHECK(QTest::qWaitFor([&]{return !home->property("waveActive").toBool();},1200));
    CHECK(QMetaObject::invokeMethod(win,"closePreferences"));
    desk.room.demo(3);
    CHECK(QTest::qWaitFor([&]{return desk.room.online();},3000));
    CHECK(page(2));
    QTest::qWait(460);
    // A visible sidebar owns the original canvas. Folding it must pause
    // the clock, and returning to Home must reuse the same instance.
    CHECK(find("channelCards")&&find("homeVoiceWave")==wave);
    if(!still)CHECK(wave->property("live").toBool());
    CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));
    CHECK(QTest::qWaitFor([&]{return !find("channelCards")&&!wave->property("live").toBool();},1000));
    auto seats=find("seatsTab"),timer=find("timeTab");
    auto panel=win->findChild<QQuickItem*>("roomPanel");
    auto preview=win->findChild<QObject*>("roomPreview");
    CHECK(seats&&seats->isEnabled()&&timer&&timer->isEnabled()&&panel&&preview&&!panel->isVisible());
    auto connectionTab=find("connectTab");
    CHECK(connectionTab&&connectionTab->isEnabled());
    // Hovering it opens the same as a popup, without unfolding the panel.
    QTest::mouseMove(win,center(connectionTab));
    CHECK(QTest::qWaitFor([&]{return preview->property("visible").toBool()&&find("roomConnection");},2000)&&!panel->isVisible());
    QTest::mouseMove(win,QPoint(220,36));
    CHECK(QTest::qWaitFor([&]{return !preview->property("visible").toBool();},1800));
    click(connectionTab);
    CHECK(QTest::qWaitFor([&]{return find("roomConnection")&&panel->opacity()==1;},1300));
    click(connectionTab);
    CHECK(QTest::qWaitFor([&]{return !panel->isVisible()&&!find("roomConnection");},1300));
    const auto pausedPhase=wave->property("phase");
    QTest::mouseMove(win,center(seats));
    CHECK(QTest::qWaitFor([&]{return preview->property("visible").toBool()&&preview->property("opacity").toDouble()==1;},2000));
    CHECK(!panel->isVisible());
    QTest::mouseMove(win,QPoint(220,36));
    CHECK(QTest::qWaitFor([&]{return !preview->property("visible").toBool();},1800));
    bool intermediate=false;
    auto connection=QObject::connect(panel,&QQuickItem::opacityChanged,[&]{
        if(panel->opacity()>0&&panel->opacity()<1)intermediate=true;
    });
    click(seats);
    CHECK(QTest::qWaitFor([&]{return panel->isVisible()&&panel->opacity()==1;},1400));
    QObject::disconnect(connection);
    CHECK(still||intermediate);
    CHECK(panel->property("shownKey")=="hall");
    click(seats);QTest::qWait(40);click(timer);QTest::qWait(320);
    CHECK(panel->property("shownKey")=="timer"&&panel->opacity()==1&&panel->isEnabled());
    click(timer);QTest::mouseMove(win,QPoint(220,36));
    CHECK(QTest::qWaitFor([&]{return !panel->isVisible();},1200));
    CHECK(wave->property("phase")==pausedPhase);
    CHECK(page(4));
    if(!still)CHECK(QTest::qWaitFor([&]{return wave->property("phase")!=pausedPhase;},1300));
#ifdef Q_OS_WIN
    // A pinned hall stays available on rejoin but cannot cover solo playback.
    CHECK(page(2));QTest::qWait(420);
    CHECK(find("embedToggle"));
    click(find("embedToggle"));QTest::qWait(320);
    desk.preference("embedIdle",true);
    click(seats);
    CHECK(QTest::qWaitFor([&]{return panel->isVisible()&&panel->property("shownKey")=="hall"&&panel->opacity()==1;},1300));
    desk.room.leave();
    CHECK(QTest::qWaitFor([&]{return !panel->isVisible()&&!seats->isEnabled()&&!timer->isEnabled();},1300));
    CHECK(find("connectTab")&&find("connectTab")->isEnabled()&&desk.preferenceText("layout/embedPanel")=="hall");
    desk.room.demo(3);
    CHECK(QTest::qWaitFor([&]{return seats->isEnabled()&&timer->isEnabled()&&panel->isVisible()&&panel->property("shownKey")=="hall";},3000));
#endif
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS home clock, dock transfer, folded pause, room hover, pin, reversal and resume; reduced motion"<<still;
    return true;
}

// Two session cards or one: only by choice, remembered for each window.
static bool checkJoining(const QString &path,bool restart){
    Desktop desk(path);
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
    QQmlComponent fixture(&engine);
    // The real cards in a stand-in window. Nothing here connects anywhere.
    fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Window {
    id:view;visible:true;width:1000;height:820;color:B.Theme.bg
    property bool compact:false
    property bool homeActive:false
    property int roomChannel:7
    property bool inRoom:true
    readonly property bool cardsInMini:true
    readonly property bool channelsShown:true
    readonly property bool channelsFolded:false
    readonly property bool initialized:true
    readonly property bool viewChanging:false
    readonly property bool theaterOnly:false
    readonly property int mode:homeActive?4:0
    readonly property int navSize:78
    readonly property real homeScroll:0
    readonly property Item channelDock:dock
    readonly property Item flightLayer:layer
    property var people:[{id:1,uid:"a",name:"甲"},{id:2,uid:"b",name:"乙"}]
    // Match Voice::channelTarget(). An empty key disables drafts when the editor is unloaded.
    property var talk:({online:true,busy:false,title:"测试服务器",room:"大厅",channel:7,channelTarget:"channel/1/7/1",session:1,mic:true,deaf:false,members:people,channels:[{id:7,name:"大厅"}]})
    property var room:({online:inRoom,mumble:true,canControl:true,leading:true,me:"a",leader:"a",mumbleChannel:roomChannel,members:inRoom?people:[],film:inRoom?"测试影片":"",ep:""})
    readonly property bool hasLibrary:false
    readonly property bool settingsShown:false
    readonly property bool hasVoice:true
    readonly property bool hasSync:true
    property var entryPages:[]
    property var homeEntries:[]
    function homeShows(key){return key!=="quick"}
    property int dockHeight:700
    property string pageChat:""
    readonly property var voiceDrafts:({})
    B.RoomTalk {id:talkLine}
    readonly property alias roomTalk:talkLine
    Item {id:dock;x:20;y:60;width:300;height:view.dockHeight;property real scroll:0}
    B.Dashboard {id:board;objectName:"fixture";x:340;y:60;width:640;height:implicitHeight;shell:view;firstUse:false
        time:({position:60,duration:600,ready:view.inRoom,playing:true})}
    Item {id:layer;anchors.fill:parent}
})QML",QUrl("qrc:/joining.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> holder(fixture.create());
    auto view=qobject_cast<QQuickWindow*>(holder.get());CHECK(view);
    auto board=view->findChild<QQuickItem*>("fixture");CHECK(board);
    auto find=[&](const char *name){return findVisible(view->contentItem(),name);};
    auto is=[&](const char *name){return board->property(name).toBool();};
    auto center=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
    auto at=[&](double seam){return QTest::qWaitFor([&]{return board->property("seam").toDouble()==seam;},2500);};
    auto press=[&](const char *name){auto item=find(name);if(!item)return false;QTest::mouseClick(view,Qt::LeftButton,{},center(item));return true;};
    QTest::qWait(300);
    CHECK(is("mergeable"));
    if(restart){
        // Kept over a restart, both sets apart.
        CHECK(is("merged")&&is("talkOffJoint")&&board->property("seam").toDouble()==1&&!find("homeVoiceCard"));
        view->setProperty("compact",true);
        CHECK(!is("merged")&&is("foldVoice"));
        CHECK(warnings.isEmpty());
        return true;
    }
    // The same channel alone joins nothing.
    CHECK(!is("merged")&&find("homeVoiceCard")&&find("homeRoomCard")&&find("cardRings"));
    // By the rings, there and back, and turned round on the way.
    CHECK(press("cardRings"));
    if(!desk.reduceMotion()){
        CHECK(QTest::qWaitFor([&]{return board->property("seam").toDouble()>.25;},1500)&&is("fusing")&&find("cardOutline"));
        board->metaObject()->invokeMethod(board,"joinOrPart");
        CHECK(!is("merged")&&at(0));
        board->metaObject()->invokeMethod(board,"joinOrPart");
    }
    CHECK(at(1)&&is("merged")&&desk.setting("cardJoined"));
    CHECK(!find("homeVoiceCard")&&!find("cardOutline")&&find("mergedChannelPicker")&&find("cardRings"));
    // The fold key waits for the pointer or the keyboard, and takes no press before.
    {
        auto fold=[&]{QQuickItem *out=nullptr;for(auto item:board->findChildren<QQuickItem*>("foldRoomCard"))out=item;return out;};
        QTest::mouseMove(view,QPoint(4,4));
        CHECK(fold()&&QTest::qWaitFor([&]{return fold()->opacity()==0;},1500));
        fold()->forceActiveFocus(Qt::TabFocusReason);
        CHECK(QTest::qWaitFor([&]{return fold()->opacity()==1;},1500));
        fold()->setFocus(false);
        CHECK(QTest::qWaitFor([&]{return fold()->opacity()==0;},1500)&&!is("foldJoint"));
        QTest::mouseMove(view,center(find("homeRoomCard")));
        CHECK(QTest::qWaitFor([&]{return fold()->opacity()==1;},1500));
    }
    // Folded there is no ring key. Open the card first.
    CHECK(press("foldRoomCard")&&QTest::qWaitFor([&]{return find("roomCardBar")&&!find("cardRings");},1200)&&desk.setting("cardFoldJoint"));
    CHECK(QTest::qWaitFor([&]{return board->property("fj").toDouble()==1;},1200));
    CHECK(press("roomCardBar")&&QTest::qWaitFor([&]{return !find("roomCardBar")&&find("cardRings");},1200)&&!desk.setting("cardFoldJoint"));
    // Another channel parts them and keeps the choice, and so does leaving the room.
    view->setProperty("roomChannel",9);
    CHECK(!is("mergeable")&&!is("merged")&&desk.setting("cardJoined")&&at(0));
    CHECK(QTest::qWaitFor([&]{return find("homeVoiceCard")&&!find("cardRings");},1000));
    view->setProperty("roomChannel",7);
    CHECK(is("merged")&&at(1));
    view->setProperty("inRoom",false);CHECK(!is("merged")&&at(0));
    view->setProperty("inRoom",true);CHECK(is("merged")&&at(1));
    // The home page shares the choice with the column.
    view->setProperty("homeActive",true);QTest::qWait(700);
    CHECK(is("merged")&&press("cardRings")&&at(0)&&!desk.setting("cardJoined"));
    CHECK(press("cardRings")&&at(1)&&desk.setting("cardJoined"));
    view->setProperty("homeActive",false);QTest::qWait(700);
    // The first mini mode starts like the full window. After that each has its own.
    view->setProperty("compact",true);
    CHECK(desk.setting("miniCardsReady")&&is("merged")&&board->property("seam").toDouble()==1);
    CHECK(!find("cardScreenPage")||!find("cardScreenPage")->isEnabled());
    board->metaObject()->invokeMethod(board,"joinOrPart");CHECK(at(0));
    CHECK(press("foldVoiceCard")&&is("foldVoice")&&desk.setting("miniCardFoldVoice")&&!desk.setting("cardFoldVoice"));
    CHECK(desk.setting("cardJoined")&&!desk.setting("miniCardJoined"));
    view->setProperty("compact",false);
    // At once, without the animation.
    CHECK(is("merged")&&!is("foldVoice")&&board->property("seam").toDouble()==1&&!is("fusing"));
    view->setProperty("compact",true);
    CHECK(!is("merged")&&is("foldVoice")&&board->property("seam").toDouble()==0);
    view->setProperty("compact",false);
    // The merged card holds two conversations, each with its own field, and shows one.
    std::function<int(QQuickItem*)> fields=[&](QQuickItem *item){
        if(!item->isVisible()||!item->isEnabled()||item->opacity()<.01)return 0;
        int n=item->objectName()=="voiceMessage"||item->objectName()=="movieMessage";
        for(auto c:item->childItems())n+=fields(c);
        return n;
    };
    auto shown=[&]{return fields(view->contentItem());};
    CHECK(QTest::qWaitFor([&]{return shown()==1&&find("movieMessage")&&!find("voiceMessage");},1500));
    CHECK(is("showsRoomChat")&&!is("showsChannelChat")&&find("movieMessage")->setProperty("text","影厅草稿"));
    CHECK(QTest::qWaitFor([&]{return board->property("tj").toDouble()==1;},1500));
    QTest::qWait(80); // One frame, so that the row of the field has its places.
    // Typing goes on in the other field at once.
    CHECK(press("movieMessage")&&press("chatAim"));QTest::keyClick(view,Qt::Key_X);
    CHECK(find("voiceMessage")&&find("voiceMessage")->property("text")=="x");
    CHECK(QTest::qWaitFor([&]{return !find("movieMessage");},1500));QTest::qWait(80);
    CHECK(press("chatAim"));QTest::qWait(450);
    // Without a real room this one takes no text, but it has the focus.
    CHECK(find("movieMessage")&&view->activeFocusItem()==find("movieMessage"));
    find("movieMessage")->setProperty("text","影厅草稿");
    CHECK(press("chatAim"));QTest::qWait(400);find("voiceMessage")->setProperty("text","");
    CHECK(press("chatAim"));QTest::qWait(400);
    CHECK(press("chatAim"));
    CHECK(is("showsChannelChat")&&!is("showsRoomChat")&&desk.setting("cardJointVoice"));
    CHECK(QTest::qWaitFor([&]{return shown()==1&&find("voiceMessage")&&!find("movieMessage");},1500));
    CHECK(find("voiceMessage")->property("text").toString().isEmpty());
    CHECK(press("chatAim")&&QTest::qWaitFor([&]{return shown()==1&&find("movieMessage");},1500));
    CHECK(find("movieMessage")->property("text")=="影厅草稿");
    // The page has the room's chat: the card shows none and has no key for it.
    view->setProperty("pageChat","room");
    CHECK(QTest::qWaitFor([&]{return !shown();},1500)&&!find("roomTalkKey")&&!is("showsRoomChat"));
    view->setProperty("pageChat","voice");
    CHECK(QTest::qWaitFor([&]{return shown()==1&&find("movieMessage")&&!find("chatAim");},1500));
    view->setProperty("pageChat","");
    CHECK(press("roomTalkKey")&&desk.setting("cardTalkOffJoint")&&!desk.setting("miniCardTalkOffJoint"));
    CHECK(QTest::qWaitFor([&]{return !shown();},1500)&&find("roomCardCrew"));
    // Two cards that are both tall enough: only the one opened last.
    view->resize(1000,1420);view->setProperty("dockHeight",1300);
    CHECK(press("cardRings")&&at(0));QTest::qWait(500);
    CHECK(is("canTalkV")&&is("canTalkR")&&is("chatV")&&!is("chatR")&&shown()==1);
    // Half a word of an input method is not thrown away with a card that gets lower.
    QTest::mouseMove(view,center(find("voiceMessage")));QTest::qWait(80); // The tools come with the pointer.
    CHECK(press("voiceMessage"));
    {
        QInputMethodEvent begun("zhong",{});
        QCoreApplication::sendEvent(find("voiceMessage"),&begun);
        view->setProperty("dockHeight",920);QTest::qWait(500);
        CHECK(shown()==1&&find("voiceMessage")&&find("voiceMessage")->property("preeditText")=="zhong");
        QInputMethodEvent done;done.setCommitString("中");
        QCoreApplication::sendEvent(find("voiceMessage"),&done);
        CHECK(QTest::qWaitFor([&]{return !shown();},1500));
        // Let the collapsed card really unload, even with animations enabled.
        CHECK(QTest::qWaitFor([&]{return !board->findChild<QObject*>("voiceMessage");},1500));
        view->setProperty("dockHeight",1300);
        CHECK(QTest::qWaitFor([&]{return shown()==1&&find("voiceMessage")&&find("voiceMessage")->property("text")=="中";},1500));
        QTest::qWait(400);
    }
    CHECK(press("roomTalkKey")&&QTest::qWaitFor([&]{return shown()==1&&is("chatR")&&!is("chatV");},1500));
    view->setProperty("dockHeight",700);view->resize(1000,820);
    CHECK(QTest::qWaitFor([&]{return !shown();},1500)&&press("cardRings")&&at(1));
    // Reset and undo carry both sets.
    QVariant saved;
    CHECK(QMetaObject::invokeMethod(board,"habits",Q_RETURN_ARG(QVariant,saved)));
    CHECK(QMetaObject::invokeMethod(board,"restoreHabits",Q_ARG(QVariant,QVariant(QVariantMap{}))));
    for(auto key:{"cardJoined","cardFoldVoice","miniCardJoined","miniCardFoldVoice","miniCardsReady","cardTalkOffJoint","cardJointVoice"})CHECK(!desk.setting(key));
    CHECK(!is("merged")&&at(0));
    CHECK(QMetaObject::invokeMethod(board,"restoreHabits",Q_ARG(QVariant,saved)));
    CHECK(is("merged")&&desk.setting("cardTalkOffJoint")&&desk.setting("miniCardsReady")&&desk.setting("miniCardFoldVoice")&&!desk.setting("miniCardJoined")&&at(1));
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS joined by choice, one chat for two conversations, own habits for each window, reset and undo";
    return true;
}

// The poster leans only towards a pointer that is near, and rests otherwise.
static bool checkPoster(){
    QQmlEngine engine;
    QQmlComponent fixture(&engine);
    fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Window {
    visible:true;width:400;height:400
    property alias hovered:sway.hovered
    property alias at:sway.at
    property alias resting:sway.still
    property alias k:sway.k
    property alias toRight:sway.x_
    readonly property bool quiet:B.Theme.still
    B.PrintSway {id:sway;box:Qt.rect(200,100,100,150)}
    B.Cover {objectName:"cover";width:100;height:150;title:"没有海报的影片"}
})QML",QUrl("qrc:/poster.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> view(fixture.create());CHECK(view);
    auto k=[&]{return view->property("k").toDouble();};
    auto resting=[&]{return view->property("resting").toBool();};
    auto cover=view->findChild<QObject*>("cover"),title=view->findChild<QObject*>("coverTitle");
    CHECK(cover&&cover->property("painted").toBool()&&title&&title->property("text")=="没有海报的影片");
    QTest::qWait(100);
    view->setProperty("hovered",true);view->setProperty("at",QPointF(20,20));
    QTest::qWait(60);CHECK(k()==0&&resting());
    view->setProperty("at",QPointF(298,175));
    if(view->property("quiet").toBool()){QTest::qWait(100);CHECK(k()==0&&resting());return true;}
    CHECK(QTest::qWaitFor([&]{return k()==1&&resting();},2500)&&view->property("toRight").toDouble()>.9);
    view->setProperty("hovered",false);
    CHECK(QTest::qWaitFor([&]{return k()==0&&view->property("toRight").toDouble()==0&&resting();},2500));
    qInfo()<<"PASS poster leans near the pointer only, painted cover without a poster";
    return true;
}

// The field in every width a card can have, and what counts as read.
static bool checkField(const QString &path){
    Desktop desk(path);
    QStringList warnings;
    QQmlEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
    QQmlComponent fixture(&engine);
    fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Window {
    id:view;visible:true;width:420;height:420;color:B.Theme.bg
    property int sent:0
    property alias showing:line.showing
    property alias unread:line.unread
    B.RoomTalk {id:line}
    QtObject {
        id:hall
        property bool localMovie:true
        property bool inRoom:true
        property bool floatLine:true
        property string chatDraft:""
        property string replyLine:""
        property string replyQuote:""
        function submitLine(){view.sent++;return true}
    }
    Item {id:card;x:20;y:20;width:340;height:360}
    B.Composer {objectName:"field";x:20;y:340;width:298;height:40;sheet:card;room:hall;twoWay:true;shy:true;searchable:false}
})QML",QUrl("qrc:/field.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> holder(fixture.create());
    auto view=qobject_cast<QQuickWindow*>(holder.get());CHECK(view);
    view->requestActivate();QTest::qWait(300);
    auto find=[&](const char *name){return findVisible(view->contentItem(),name);};
    auto center=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
    auto box=find("field");CHECK(box);
    for(int width:{185,195,220,240,298}){
        box->setWidth(width);
        find("movieMessage")->setProperty("text","");
        QTest::mouseMove(view,center(box)-QPoint(2,0));QTest::mouseMove(view,center(box));QTest::qWait(60);
        // Empty: the tools can be reached. With text it has room, and so has the send key.
        CHECK(find("floatKey"));
        QTest::mouseClick(view,Qt::LeftButton,{},center(find("movieMessage")));
        find("movieMessage")->setProperty("text","两个汉字");QTest::qWait(60);
        auto send=find("sendKey");CHECK(send);
        const auto key=send->mapRectToItem(box,send->boundingRect());
        CHECK(key.right()<=width&&find("movieMessage")->width()>=70);
        const int before=view->property("sent").toInt();
        QTest::mouseClick(view,Qt::LeftButton,{},center(send));QTest::qWait(30);
        CHECK(view->property("sent").toInt()==before+1);
    }
    // Its settings close with Escape.
    QTest::mouseClick(view,Qt::RightButton,{},center(find("floatKey")));QTest::qWait(250);
    auto options=holder->findChild<QObject*>("interactionOptions");
    CHECK(options&&options->property("visible").toBool());
    QTest::keyClick(view,Qt::Key_Escape);
    CHECK(QTest::qWaitFor([&]{return !options->property("visible").toBool();},1000));
    // A chat that is there for a moment only, while pages change, was not read.
    view->setProperty("unread",2);
    view->setProperty("showing",true);QTest::qWait(120);view->setProperty("showing",false);
    QTest::qWait(400);CHECK(view->property("unread").toInt()==2);
    view->setProperty("showing",true);
    CHECK(QTest::qWaitFor([&]{return view->property("unread").toInt()==0;},1000));
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS sending from every width, options closed by Escape, read only when it stands";
    return true;
}

// Icon, name and the & of a wait: when it may be seen, its colours, and that nothing runs unseen.
static bool checkBrand(const QString &path,bool light,const QString &shots){
    const auto run=[](Brand::Waiting &wait,double seconds){for(double t=0;t<seconds-1e-9;t+=.01)wait.step(.01);};
    {
        Brand::Waiting wait;
        wait.set(true);run(wait,.2);CHECK(wait.active()&&wait.strength()==0);
        wait.set(false);run(wait,.02);CHECK(!wait.active());
        wait.set(true);run(wait,.45);CHECK(wait.strength()==1);
        // Once seen it stays for its shortest time and then fades.
        wait.set(false);run(wait,.05);CHECK(wait.strength()==1);
        run(wait,.5);CHECK(!wait.active()&&wait.strength()==0);
        wait.set(true);wait.settle();CHECK(wait.strength()==1);
        wait.set(false);wait.settle();CHECK(!wait.active());
    }
    for(auto file:{":/icon.ico",":/icon64.png",":/brand/tray-dark.ico",":/brand/tray-light.ico"})CHECK(!QIcon(file).pixmap(16,16).isNull());
    {QSettings config(path+"/native.ini",QSettings::IniFormat);config.setValue("light",light);}
    Desktop desk(path);
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
    auto context=engine.rootContext();
    context->setContextProperty("desk",&desk);context->setContextProperty("voice",&desk.voice);
    context->setContextProperty("screening",&desk.room);context->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
    win->resize(1280,760);win->show();QTest::qWait(300);
    const auto shot=[&](QQuickWindow *window,const QString &name){
        return shots.isEmpty()||window->grabWindow().save(shots+(light?"/light-":"/dark-")+name+".png");
    };
    QQmlComponent mark(&engine);mark.setData("import \"qrc:/ui\" as B\nB.Logo{}",QUrl("qrc:/logo.qml"));
    const std::unique_ptr<QObject> logo(mark.create(context));CHECK(logo);
    CHECK(logo->property("green").value<QColor>()==QColor(light?"#18a866":"#3fcf8e"));
    CHECK(shot(win,"home"));
    desk.logoStyle(1,"#a98bf0");
    CHECK(logo->property("green").value<QColor>()==QColor("#a98bf0")&&logo->property("blue").value<QColor>()==QColor("#a98bf0"));
    CHECK(QSettings(path+"/native.ini",QSettings::IniFormat).value("ui/logoTint").toInt()==1);
    CHECK(QMetaObject::invokeMethod(win,"preferencesWindow",Q_ARG(QVariant,QVariant(0))));
    auto prefs=win->findChild<QQuickWindow*>("optionsWindow");CHECK(prefs);
    QTest::qWait(300);CHECK(shot(prefs,"settings"));
    auto pane=findVisible(prefs->contentItem(),"optionsPane");CHECK(pane);
    CHECK(QMetaObject::invokeMethod(pane,"go",Q_ARG(QVariant,QVariant(14))));QTest::qWait(200);
    auto colours=findVisible(prefs->contentItem(),"logoColours");CHECK(colours);
    for(auto item=colours->parentItem();item;item=item->parentItem())if(item->property("contentY").isValid()){
        const double most=item->property("contentHeight").toDouble()-item->height();
        item->setProperty("contentY",qBound(0.,colours->mapToItem(item,QPointF()).y()+item->property("contentY").toDouble()-40,qMax(0.,most)));break;
    }
    QTest::qWait(150);CHECK(shot(prefs,"colours"));
    desk.logoStyle(0,"");
    CHECK(QMetaObject::invokeMethod(prefs,"go",Q_ARG(QVariant,QVariant(10))));
    QPointer about=findVisible(prefs->contentItem(),"aboutLogo");CHECK(about);
    if(!desk.reduceMotion()){
        CHECK(QTest::qWaitFor([&]{return about->property("seconds").toDouble()>.3;},2000));
        CHECK(shot(prefs,"about-start"));
    }else{
        // Windows shows no animations: the whole logo from the start, also after a click.
        CHECK(QMetaObject::invokeMethod(about->parentItem()->parentItem(),"play"));
        QTest::qWait(100);CHECK(about->property("seconds").toDouble()<0);
    }
    CHECK(QTest::qWaitFor([&]{return about->property("seconds").toDouble()<0;},8000));
    CHECK(shot(prefs,"about"));
    // Closed: the page may be gone, or it shows the whole logo with no clock left running.
    CHECK(QMetaObject::invokeMethod(about->parentItem()->parentItem(),"play"));
    prefs->hide();
    CHECK(QTest::qWaitFor([&]{return !about||about->property("seconds").toDouble()<0;},400));
    QQmlComponent sign(&engine);
    sign.setData("import QtQuick\nimport \"qrc:/ui\" as B\nItem{property alias running:mark.running;property alias shown:mark.visible;property alias wide:mark.implicitWidth;width:60;height:60;B.LoadingMark{id:mark}}",QUrl("qrc:/sign.qml"));
    std::unique_ptr<QObject> made(sign.create(context));
    auto holder=qobject_cast<QQuickItem*>(made.get());CHECK(holder);holder->setParentItem(win->contentItem());
    CHECK(!holder->property("shown").toBool());
    holder->setProperty("running",true);
    CHECK(holder->property("wide").toDouble()==0);
    CHECK(QTest::qWaitFor([&]{return holder->property("wide").toDouble()==26;},3000));
    holder->setProperty("running",false);
    CHECK(QTest::qWaitFor([&]{return !holder->property("shown").toBool();},3000));
    holder->setProperty("running",true);QTest::qWait(500);holder->setVisible(false);holder->setProperty("running",false);
    holder->setVisible(true);CHECK(!holder->property("shown").toBool());
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS logo colours, motion in the about page, waiting sign"<<light;
    return true;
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
    Desktop desk(path);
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
    CHECK(QMetaObject::invokeMethod(win,"preferencesWindow",Q_ARG(QVariant,QVariant(12))));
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
    CHECK(go(2,sessions)&&has("语音频道")==voice&&has("聊天气泡")==sync&&has("settingsDoor17")==sync&&has("settingsDoor18")==sessions);
    CHECK(go(3,voice));
#ifdef Q_OS_MACOS
    CHECK(go(5,false));
#else
    CHECK(go(5,voice)&&has("保存为观影预设")==(voice&&sync));
#endif
    CHECK(go(6,sync)&&has("自动打开本机的同一部影片")==(sync&&library));
    CHECK(go(7,sync)&&has("settingsDoor4")==(voice&&sync));
    CHECK(go(4,voice&&sync));
    CHECK(go(8)&&has("settingsDoor23")==sync&&has("语音掉线自动重连")==voice&&!has("extensionManager"));
    CHECK(go(23,sync)&&has("同步服务器")==sync);
    CHECK(go(9)&&has("开始自检")&&has("网络诊断")==voice&&!has("启动演示"));
    CHECK(go(13,sync||library)&&has("extensionManager")==(sync||library)&&has("网页播放")==sync);
    if(snapshot&&sync&&library&&!voice){
        QTest::qWait(240);CHECK(prefs->grabWindow().save("settings-no-voice.png"));
    }
    CHECK(go(999,false));
    CHECK(go(11)&&!has("扫描与迁移")&&!has("toggleLocalAddon-library")&&!has("installLocalAddon-library"));
    if(voice&&sync){
        // Exercise the real settings dispatcher from a disposable QML row.
        // Use a local, cancel-only widget in place of an uninstall prompt.
        auto pane=get("optionsPane");
        CHECK(pane);
        QQmlComponent row(&engine);
        row.setData(R"(
            import QtQuick
            import QtQuick.Controls.Basic
            Loader {
                required property var pane
                sourceComponent: Button {
                    onClicked: pane.moduleDialog(voice,"options",["add"])
                }
            }
        )",QUrl());
        CHECK(row.isReady());
        QScopedPointer<QObject> loader(row.createWithInitialProperties({{"pane",QVariant::fromValue(pane)}}));
        CHECK(loader);
        QPointer<QObject> button=loader->property("item").value<QObject*>();
        CHECK(button);
        bool returned=false,early=false;
        int dialogs=0;
        QTimer close;
        QObject::connect(&close,&QTimer::timeout,loader.data(),[&]{
            if(auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget())){
                ++dialogs;
                early|=!returned;
                if(returned)loader->setProperty("active",false);
                box->reject();
            }
        });
        close.start(15);
        CHECK(QMetaObject::invokeMethod(button,"clicked",Qt::DirectConnection));
        CHECK(QMetaObject::invokeMethod(button,"clicked",Qt::DirectConnection));
        returned=true;
        CHECK(QTest::qWaitFor([&]{return !button&&!pane->property("moduleDialogPending").toBool();},1500));
        CHECK(!early&&dialogs==1);
    }
    if(snapshot&&sync&&!installed&&voice){
        QTest::qWait(240);CHECK(prefs->grabWindow().save("settings-no-library.png"));
    }
    // Changes affecting bundled pages only take effect in the next process.
    desk.setModuleEnabled("sync",!sync);
    CHECK(has("preference6")==sync&&has("preference12")==library);
    CHECK(desk.modules().last().toMap()["pending"].toBool());
    prefs->close();
    // In the full window, settings open as a page over the current one.
    CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(10))));
    auto page=findVisible(win->contentItem(),"optionsPage");
    CHECK(page&&!prefs->isVisible()&&win->property("settingsShown").toBool()&&page->property("page").toInt()==10);
    CHECK(QMetaObject::invokeMethod(win,"closePreferences")&&QTest::qWaitFor([&]{return !page->isVisible();},1200));
    CHECK(warnings.isEmpty());
    return true;
}

// 🍅 and 🍿 without a window: numbers only.
static bool checkEffects(){
    using fx::Stage;
    auto same=[](const fx::Sprites &a,const fx::Sprites &b){
        if(a.list.size()!=b.list.size())return false;
        for(int i=0;i<a.list.size();++i){
            const auto &p=a.list[i],&q=b.list[i];
            if(qAbs(p.x-q.x)+qAbs(p.y-q.y)+qAbs(p.w-q.w)+qAbs(p.h-q.h)+qAbs(p.angle-q.angle)+qAbs(p.alpha-q.alpha)>1e-4||
               p.cell.x!=q.cell.x||p.cell.y!=q.cell.y||p.cell.sheet!=q.cell.sheet||
               p.light!=q.light||p.red!=q.red||p.green!=q.green||p.blue!=q.blue||p.spare!=q.spare)return false;
        }
        return true;
    };
    auto shot=[](const fx::Effect &e,double age){fx::Sprites out;e.draw(out,age);return out;};
    // Any moment can be asked for in any order.
    const auto a=fx::tomato(7,.9,{1.2,.3},1.78,1),b=fx::tomato(7,.9,{1.2,.3},1.78,1),c=fx::tomato(8,.9,{1.2,.3},1.78,1);
    const auto p=fx::popcorn(7,.9,1.78,22,true),q=fx::popcorn(7,.9,1.78,22,true);
    const auto latest=shot(*a,2.9);
    for(double t:{0.,.2,.5,.56,.9,1.7,2.9}){
        CHECK(same(shot(*a,t),shot(*b,t))&&same(shot(*p,t),shot(*q,t)));
        CHECK(!shot(*a,t).list.isEmpty()&&(t==0||!shot(*p,t).list.isEmpty()));
    }
    CHECK(same(latest,shot(*b,2.9))&&!same(shot(*a,.8),shot(*c,.8)));
    CHECK(shot(*a,a->length()+.01).list.isEmpty()&&shot(*p,p->length()+.01).list.isEmpty());
    // Landing: clear of the edges and of the subtitles, a second one close to the first.
    for(int n=0;n<300;++n){
        Stage stage;stage.aspect=n%3?16/9.:2.39;
        const auto who=QString::number(n%9);
        for(int k=0;k<3;++k){stage.play(Stage::Tomatoes,who,{},n%9==0,n*5+k);stage.step(.2);}
        QPointF before;
        for(const auto &act:stage.all()){
            const double x=act.to.x()/stage.aspect,y=act.to.y();
            CHECK(x>=.0899&&x<=.9101&&y>=.1499&&y<=.5601);
            if(!before.isNull())CHECK(qAbs(act.to.x()-before.x())<=.1701&&qAbs(y-before.y())<=.1201);
            before=act.to;
        }
        CHECK(stage.all().size()==3);
    }
    // The ninth stain dries the first one.
    {
        Stage stage;
        for(int i=0;i<8;++i){stage.play(Stage::Tomatoes,QString::number(i),{},false,i+1);stage.step(.05);}
        stage.step(.6);
        CHECK(stage.all().size()==8&&stage.all()[0].dry==qInf());
        stage.play(Stage::Tomatoes,"9",{},false,99);
        CHECK(stage.all().size()==9&&stage.all()[0].dry<qInf()&&stage.all()[1].dry==qInf());
        const auto second=stage.all()[1].actor;
        stage.step(.7);
        CHECK(stage.all().size()==8&&stage.all()[0].actor==second);
        // One long step ends where many short ones do.
        Stage one,many;
        for(auto s:{&one,&many}){s->play(Stage::Tomatoes,"a",{},true,3);s->play(Stage::Popcorn,"b",{},false,4);}
        one.step(1.2);for(int i=0;i<60;++i)many.step(.02);
        fx::Sprites x,y;one.draw(x);many.draw(y);CHECK(same(x,y));
        many.clear();CHECK(!many.busy());
        // Reduced motion: one picture that comes and goes.
        Stage calm;calm.still=true;calm.play(Stage::Tomatoes,"a",{},true,3);
        fx::Sprites early,late;calm.step(.5);calm.draw(early);calm.step(.8);calm.draw(late);
        CHECK(!early.list.isEmpty()&&same(early,late));
        calm.step(1);CHECK(calm.all().empty());
    }
    // Reference samples from the design (aspect 1.78). Time is absolute and
    // rendering a late frame first must not affect an earlier one.
    {
        const auto burst=fx::party(7,.9,1.78,1,true),repeat=fx::party(7,.9,1.78,1,true);
        const auto full=fx::party(7,.9,1.78,1,false);
        CHECK(burst->count==85&&qAbs(burst->length()-4.44623)<1e-5);
        CHECK(burst->pose()==.95&&burst->poseLength()==1.9);
        CHECK(fx::party(8,.3,1.78,.45,true)->count==38&&fx::party(21,1.5,1.78,.12,true)->count==11);
        CHECK(fx::party(7,.9,1.78,0,true)->count==0);
        const auto rain=fx::partyRain(7,1.78,true),repeatRain=fx::partyRain(7,1.78,true);
        CHECK(shot(*burst,.95).list.size()==114&&shot(*rain,3).list.size()==50);
        CHECK(shot(*burst,-.01).list.isEmpty()&&shot(*burst,burst->length()+.1).list.isEmpty());
        CHECK(shot(*rain,-.01).list.isEmpty()&&shot(*rain,rain->length()+.1).list.isEmpty());
        for(double t:{3.5,.02,.95,.4,.1,2.,7.}){
            CHECK(same(shot(*burst,t),shot(*repeat,t))&&same(shot(*rain,t),shot(*repeatRain,t)));
        }
        CHECK(!same(shot(*burst,.1),shot(*full,.1)));
        for(int i=0;i<6;++i)CHECK(fx::pulp(i).x+fx::pulp(i).w<=fx::foil(0,0).x);
        Stage group;
        auto send=[&](int person){group.play(Stage::Party,QString::number(person),"A",false,person+3);};
        send(1);send(2);send(1);
        CHECK(!group.raining()&&group.crowd().isEmpty());
        send(3);
        CHECK(group.raining()&&group.crowd()=="3 人一起撒花 🎉 ×4");
        fx::Sprites early;group.step(.2);group.draw(early);
        int single=0;
        for(const auto &a:group.all())single+=shot(*a.effect,.2).list.size();
        CHECK(single==early.list.size());
        group.step(1.1);send(2);
        group.step(6.8);CHECK(group.all().empty()&&group.busy()&&group.raining());
        group.step(1);CHECK(!group.raining()&&!group.busy());
        send(1);group.step(1);send(2);group.step(1);send(3);
        CHECK(!group.raining());
        send(1);CHECK(group.raining());
        group.clear();CHECK(!group.busy()&&!group.raining());
        for(double gap:{4.,5.}){
            send(1);send(2);send(3);group.step(gap);
            fx::Sprites oldFrame,newFrame;
            group.draw(oldFrame);
            CHECK(!oldFrame.list.isEmpty());
            send(1);send(2);send(3);
            group.draw(newFrame);
            CHECK(newFrame.list.size()>=oldFrame.list.size());
            const auto &flake=oldFrame.list.last();
            CHECK(std::any_of(newFrame.list.cbegin(),newFrame.list.cend(),[&](const auto &s){
                return s.x==flake.x&&s.y==flake.y&&s.alpha==flake.alpha;
            }));
            group.clear();CHECK(!group.busy());
        }
        group.still=true;send(1);send(2);send(3);
        CHECK(!group.raining());
        fx::Sprites first,last;group.step(.45);group.draw(first);group.step(.8);group.draw(last);
        CHECK(!first.list.isEmpty()&&same(first,last));
    }
    {
        Stage stage;QElapsedTimer timer;double total=0;int peak=0;
        for(int i=0;i<600;++i){
            timer.start();
            for(int j=2*i;j<2*i+2;++j)
                stage.play(Stage::Kind((j+j/30)%3),QString::number(j%30),"N",false,j+1);
            stage.step(1/60.);
            fx::Sprites out;stage.draw(out);total+=timer.nsecsElapsed()/1e6;
            peak=qMax<int>(peak,out.list.size());
            CHECK(out.list.size()<=fx::Sprites::Limit);
            for(const auto &a:stage.all())if(a.kind==Stage::Party)CHECK(a.confetti>0);
        }
        CHECK(stage.raining());stage.step(12);CHECK(!stage.busy());
        qInfo()<<"Party mix: 120/s, 30 people, peak sprites"<<peak<<"mean ms/frame"<<total/600;
    }
    // Everybody at once.
    {
        Stage stage;fx::Dice r(5);int most=0,seen=0;double cost=0;QElapsedTimer clock;
        for(int i=0;i<600;++i){
            for(int k=0;k<(i%2?3:1);++k)stage.play(r()<.5?Stage::Tomatoes:Stage::Popcorn,QString::number(int(r(0,30))),"N",false,++seen);
            stage.step(1/60.);
            clock.start();fx::Sprites out;stage.draw(out);cost+=clock.nsecsElapsed()/1e6;
            most=qMax<int>(most,out.list.size());CHECK(out.list.size()<=fx::Sprites::Limit);
        }
        qInfo()<<"Effects: 120 a second from 30 people"<<most<<"sprites at most"<<cost/600<<"ms a frame";
        CHECK(most>200);
        stage.step(5);stage.step(5);CHECK(!stage.busy());
    }
    return true;
}
// The same through the overlay: which way each emoji goes, words, switches, clearing.
static bool checkEffectLayer(const QString &path,bool snapshots,bool invertMotion=false){
    Desktop desk(path);
    QStringList warnings;
    QQmlEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
    QQmlComponent fixture(&engine);
    fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Item {
    id:page
    property bool interactive:true
    property bool inRoom:true
    property var info:({mediaPath:""})
    function exclusiveNotice(){}
    B.VideoChat {objectName:"hud";page:page}
})QML",QUrl("qrc:/effects.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> page(fixture.create());CHECK(page);
    auto hud=page->findChild<QObject*>("hud");CHECK(hud);
    auto poll=hud->findChild<QObject*>("overlayPoll");CHECK(poll);
    poll->setProperty("running",false);
    auto paint=hud->findChild<QQuickWindow*>("moviePaint");
    auto layer=hud->findChild<FxLayer*>("movieEffects");CHECK(paint&&layer);
    const bool still=desk.reduceMotion()!=invertMotion;
    if(invertMotion)CHECK(hud->setProperty("stillReactions",still));
    CHECK(layer->property("still").toBool()==still);
    qInfo()<<"Overlay reduced motion:"<<still;
    hud->setProperty("area",QVariantMap{{"x",0},{"y",0},{"w",1280},{"h",720},{"top",0},{"bottom",0},{"full",false},{"embedded",true}});
    CHECK(hud->property("usable").toBool());
    auto send=[&](const char *mark,int who){emit desk.room.playbackMessage(mark,QString("成员%1").arg(who),true,QString::number(who),who==1);};
    auto count=[&]{return hud->property("count").toInt();};
    auto wipe=[&]{QMetaObject::invokeMethod(hud,"clear",Q_ARG(QVariant,QVariant()));QTest::qWait(30);};
    // Same 4 x 6 layout as Room::info(). Deliberately give everyone the same name.
    auto sit=[&](int first){
        QVariantList seats;
        for(int i=0;i<24;++i){
            const int uid=i==first?1:i==2?2:i==23?3:i==18?4:0;
            seats<<QVariantMap{{"uid",uid?QString::number(uid):QString()},{"name","同名"}};
        }
        page->setProperty("info",QVariantMap{{"mediaPath",""},{"seats",seats}});
    };
    sit(0);
    send("😂",3);send("👏",1);send("❤️",2);send("😮",4);
    CHECK(count()==4);
    auto firstMark=findVisible(paint->contentItem(),"floatingMark");CHECK(firstMark);
    // The transparent window receives its content size on the first show.
    auto canvas=firstMark->parentItem();
    CHECK(QTest::qWaitFor([&]{return canvas->width()==1280&&canvas->height()==720;},1000));
    auto marks=[canvas]{return canvas->childItems();};
    const auto batch=marks();CHECK(batch.size()==4);
    auto at=[&](int col,int row)->QQuickItem*{
        for(auto item:batch)if(item->property("slot")==col&&item->property("row")==row)return item;
        return nullptr;
    };
    auto a1=at(0,0),a3=at(2,0),d6=at(5,3),d1=at(0,3);
    CHECK(a1&&a3&&d6&&d1&&a1->x()<a3->x()&&a3->x()<d6->x());
    CHECK(a1->property("rise").toReal()>d1->property("rise").toReal());
    sit(10);send("😱",1);send("😱",1);send("😱",1);send("😂",8);
    CHECK(count()==8&&a1->property("slot")==0);
    QList<QQuickItem*> moved;
    for(auto m:marks())if(m->property("slot")==4)moved<<m;
    CHECK(moved.size()==3&&moved.first()->property("row")==1);
    if(still){
        QTest::qWait(40);
        CHECK(count()==8&&marks().size()==8);
        for(auto item:moved)CHECK(item->isVisible()&&item->y()>=0);
    }else{
        for(auto item:moved)CHECK(item->y()>=canvas->height());
        CHECK(moved[0]->property("side").toInt()==-moved[1]->property("side").toInt());
        CHECK(moved[0]->property("crowded").toBool()&&moved[2]->property("delay").toInt()>0);
        const auto x=a3->x(),y=a3->y();
        CHECK(QTest::qWaitFor([&]{return qAbs(x-a3->x())>2&&a3->y()<y;},1000));
        CHECK(QTest::qWaitFor([&]{return moved[2]->opacity()>.9;},1000));
        CHECK(qAbs(moved[0]->x()-moved[1]->x())>moved[0]->width()*.7);
        CHECK(moved[2]->y()-moved[0]->y()>moved[0]->height()*.8);
        CHECK(moved[0]->y()+moved[0]->height()<canvas->height());
    }
    for(auto m:marks()){
        CHECK(m->x()>=0&&m->x()+m->width()<=paint->width());
        if(m->property("who").toString()=="成员8")CHECK(m->property("slot")==5&&m->property("row")==3);
    }
    wipe();CHECK(count()==0);
    qInfo()<<"PASS ordinary emoji: rows, columns, movement, changing seats, rapid burst, missing seat";
    if(snapshots){
        // With a graphics card: real pictures, at chosen moments.
        CHECK(layer->ready());paint->setColor("#1b2036");
        QDir().mkpath("effects");
        send("🍅",1);
        CHECK(QTest::qWaitFor([&]{return paint->isExposed()&&layer->busy();},2000));
        QTest::qWait(700);                     // the pictures are loaded
        struct Scene {const char *name;int people;const char *marks[2];double gap;QList<double> moments;};
        for(const auto &scene:QList<Scene>{{"tomato",1,{"🍅","🍅"},0,{.1,.3,.45,.6,.8,1.4,2.2,3}},{"popcorn",1,{"🍿","🍿"},0,{.15,.35,.5,.7,1,1.6,2.2,2.8}},{"crowd",8,{"🍅","🍿"},.09,{.5,1,1.5,2.5}}}){
            for(auto object:layer->findChildren<QObject*>())if(object->inherits("QQuickFrameAnimation"))object->setProperty("running",false);
            layer->stage.clear();double now=0;
            for(int i=0;i<scene.people;++i){
                layer->stage.play(QByteArray(scene.marks[i%2])=="🍅"?fx::Stage::Tomatoes:fx::Stage::Popcorn,QString::number(i),QString("成员%1").arg(i+1),i==0,11+i);
                layer->stage.step(scene.gap);now+=scene.gap;
            }
            for(double t:scene.moments){
                while(t-now>1e-6){const double step=qMin(.02,t-now);layer->advance(step);now+=step;}
                QTest::qWait(20);
                paint->grabWindow().save(QString("effects/%1-%2.png").arg(scene.name).arg(int(t*100),3,10,QChar('0')));
            }
        }
        // The window and its pictures are given back after a while, and come again.
        layer->clear();QTest::qWait(1500);
        send("🍅",1);send("🍿",2);QTest::qWait(1100);
        CHECK(layer->busy()&&layer->holdsPictures());paint->grabWindow().save("effects/again.png");
        layer->clear();QTest::qWait(100);
        // Without taking pictures: it comes to its end and gives everything back.
        send("🍅",1);CHECK(layer->busy());
        CHECK(QTest::qWaitFor([&]{return !layer->busy();},12000));
        CHECK(count()==0&&!paint->isVisible());
        CHECK(QTest::qWaitFor([&]{return !layer->holdsPictures();},5000));
        qInfo()<<"PASS drawn with the graphics card, given back, drawn again";
        return true;
    }
    // The tests draw in software: every emoji floats as before.
    CHECK(!layer->ready());
    send("🍅",1);QTest::qWait(60);send("🍿",2);send("😂",3);QTest::qWait(40);
    CHECK(count()==3&&!layer->busy()&&paint->isVisible());
    wipe();CHECK(count()==0&&!paint->isVisible());
    send("🎉",1);CHECK(count()==1&&!layer->busy());wipe();
    layer->rehearsal=true;
    send("🎉",1);send("🎉",2);send("🎉",3);
    CHECK(layer->busy()&&layer->stage.raining()==!still&&count()==1);
    CHECK(layer->crowd()=="3 人一起撒花 🎉 ×3");
    desk.configureInteraction("emoji",false);
    send("🎉",1);CHECK(!layer->stage.raining()&&!layer->busy()&&count()==0&&!paint->isVisible());
    desk.configureInteraction("emoji",true);
    send("🍅",1);send("🍅",1);send("🍿",2);QTest::qWait(60);
    CHECK(layer->busy()&&count()==1&&paint->isVisible()&&layer->stage.all().size()==3);
    CHECK(layer->names().join("").isEmpty()&&layer->crowd().isEmpty());
    send("😂",3);send("👏",3);CHECK(count()==3);
    // Danmaku alone goes, the picture stays.
    CHECK(QMetaObject::invokeMethod(hud,"clear",Q_ARG(QVariant,false)));CHECK(layer->busy()&&count()==3);
    wipe();CHECK(!layer->busy()&&count()==0&&!paint->isVisible());
    // Names follow their switch; three people make one line.
    desk.configureInteraction("names",true);
    send("🍅",1);send("🍅",1);send("🍅",2);QTest::qWait(40);
    CHECK(layer->names()[0]=="成员1 ×2"&&layer->names()[1]=="成员2"&&layer->crowd().isEmpty());
    send("🍅",3);send("🍿",3);QTest::qWait(40);
    CHECK(layer->names()[2]=="成员3"&&layer->crowd()=="3 人一起扔了 🍅 ×4");
    // It ends by itself, and the window goes with it.
    CHECK(QTest::qWaitFor([&]{return !layer->busy();},9000));
    CHECK(count()==0&&!paint->isVisible()&&layer->names().join("").isEmpty()&&layer->crowd().isEmpty());
    send("🍿",1);CHECK(layer->busy());
    desk.configureInteraction("emoji",false);
    CHECK(!layer->busy()&&count()==0);
    send("🍿",1);CHECK(!layer->busy()&&count()==0);
    desk.configureInteraction("emoji",true);
    send("🍅",1);CHECK(layer->busy());
    page->setProperty("info",QVariantMap{{"mediaPath","another"}});emit desk.room.changed();
    CHECK(!layer->busy()&&count()==0);
    QTest::qWait(1400);                         // the window is given back
    send("🍅",1);QTest::qWait(40);CHECK(layer->busy()&&count()==1&&paint->isVisible());
    wipe();
    // The pictures never come. What was cleared stays away, the rest floats, once each.
    send("🍅",4);wipe();
    send("🍿",1);send("🍅",2);CHECK(layer->busy()&&count()==1);
    layer->loaded({});QTest::qWait(40);
    CHECK(!layer->ready()&&!layer->busy()&&count()==2&&paint->isVisible());
    send("🍿",3);CHECK(count()==3&&!layer->busy());
    send("🎉",3);CHECK(count()==4&&!layer->busy());
    wipe();CHECK(count()==0);
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS tomato, popcorn and party: numbers, limits, words, switches, clearing, fallback";
    return true;
}

// One letter per person, the same from the voice session and from a room without voice.
// Menus take every colour from the theme, whatever the system palette is.
static bool checkPortraits(const QString &path){
    Desktop desk(path);
    QQmlEngine engine;
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
    QQmlComponent fixture(&engine);
    fixture.setData(R"QML(
import QtQuick
import QtQuick.Controls.Basic
import "qrc:/ui" as B
Window {
    visible:true;width:400;height:400
    function letters(names){return names.map(n=>desk.avatarLetter(n,names))}
    function roomLetter(names,at){
        const members=names.map((name,i)=>({uid:"u"+i,name:name}))
        return B.Theme.avatarText(B.Theme.roomIdentity(members[at],{members:members,me:"u0"},null),null)
    }
    function reopen(){menu.popup(20,20);menu.itemAt(1).highlighted=true}
    property alias row:sample
    B.ActionMenu {id:menu;MenuItem {text:"复制"}MenuItem {id:sample;objectName:"sample";text:"发送私信"}MenuItem {text:"不可用";enabled:false}}
    property bool host:true
    property alias at:keys.currentIndex
    function openKeys(){keys.popup(20,20);keys.currentIndex=0}
    function closeKeys(){keys.close()}
    B.ActionMenu {
        id:keys
        MenuItem {text:"全员可控"}
        MenuItem {text:"申请主控";visible:!host;height:visible?implicitHeight:0}
        MenuSeparator {}
        MenuItem {text:"同步"}
        MenuItem {text:"移交主控";visible:host;height:visible?implicitHeight:0}
    }
})QML",QUrl("qrc:/portraits.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> view(fixture.create());CHECK(view);
    const QList<QPair<QStringList,QStringList>> cases{
        {{"Mia","小林","7号"},{"M","小","7"}},
        {{"小明","小红","阿杰"},{"明","红","阿"}},
        {{"Alice","Alan","bob"},{"I","N","B"}},
        {{"player1","Player2"},{"1","2"}},
        {{"1001","1002","20"},{"1","2","2"}},
        {{"小明","小明2"},{"小","2"}},             // one name is the beginning of the other
        {{"Guest","guest","GUEST "},{"G","G","G"}}, // equal names: the colour tells them apart
        {{"★Leo★","[Kit] Ann","  "},{"L","K","?"}},
        {{QStringLiteral("😀"),QStringLiteral("𠮷野"),QStringLiteral("𠮷田")},{QStringLiteral("😀"),"野","田"}},
        {{"小王","小红","王五"},{"王","红","王"}},
        {{"小明华","小明丽","小红华"},{"明","丽","红"}},
    };
    for(const auto &[names,expected]:cases){
        QVariant answer;
        CHECK(QMetaObject::invokeMethod(view.get(),"letters",Q_RETURN_ARG(QVariant,answer),Q_ARG(QVariant,names)));
        QHash<int,QString> group;for(int i=0;i<names.size();++i)group[i]=names[i];
        const auto native=Avatar::letters(group);
        for(int i=0;i<names.size();++i){
            if(native[i]!=expected[i]||answer.toList()[i]!=expected[i])qWarning()<<names[i]<<native[i]<<answer.toList()[i]<<expected[i];
            CHECK(native[i]==expected[i]&&answer.toList()[i]==expected[i]);
            QVariant seen;
            CHECK(QMetaObject::invokeMethod(view.get(),"roomLetter",Q_RETURN_ARG(QVariant,seen),Q_ARG(QVariant,names),Q_ARG(QVariant,i)));
            CHECK(seen==expected[i]);
        }
    }
    // The arrow keys of a menu pass over rows that are hidden, also after they changed.
    auto window=qobject_cast<QQuickWindow*>(view.get());CHECK(window);
    window->requestActivate();CHECK(QTest::qWaitForWindowActive(window));
    for(bool host:{true,false,true}){
        view->setProperty("host",host);
        CHECK(QMetaObject::invokeMethod(view.get(),"openKeys"));QTest::qWait(250);
        QList<int> stops;
        for(auto key:{Qt::Key_Down,Qt::Key_Down,Qt::Key_Down,Qt::Key_Up,Qt::Key_Up}){QTest::keyClick(window,key);stops<<view->property("at").toInt();}
        const auto expected=host?QList<int>{3,4,4,3,0}:QList<int>{1,3,3,1,0};
        if(stops!=expected)qWarning()<<host<<stops;
        CHECK(stops==expected);
        CHECK(QMetaObject::invokeMethod(view.get(),"closeKeys"));QTest::qWait(250);
    }
    auto light=[](const QColor &c){
        auto part=[](double v){return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
        return .2126*part(c.redF())+.7152*part(c.greenF())+.0722*part(c.blueF());
    };
    const auto systemPalette=QGuiApplication::palette();
    auto restore=qScopeGuard([&]{QGuiApplication::setPalette(systemPalette);});
    for(bool brightSystem:{true,false}){
        QPalette system;
        const QColor paper=brightSystem?QColor("#f0f0f0"):QColor("#202020"),ink=brightSystem?Qt::black:Qt::white;
        for(auto role:{QPalette::Window,QPalette::Light,QPalette::Midlight,QPalette::Base,QPalette::Button})system.setColor(role,paper);
        for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})system.setColor(role,ink);
        QGuiApplication::setPalette(system);
        for(int mode:{0,1,2}){
            desk.setInterface(mode,"#5a3b22","#c56a2b");
            CHECK(QMetaObject::invokeMethod(view.get(),"reopen"));QTest::qWait(20);
            auto row=qvariant_cast<QQuickItem*>(view->property("row"));CHECK(row);
            const auto paint=qvariant_cast<QQuickItem*>(row->property("background"))->property("color").value<QColor>();
            const auto words=qvariant_cast<QQuickItem*>(row->property("contentItem"))->property("color").value<QColor>();
            const double a=light(paint),b=light(words),contrast=(std::max(a,b)+.05)/(std::min(a,b)+.05);
            if(contrast<4.5||paint.alphaF()<1)qWarning()<<brightSystem<<mode<<paint<<words<<contrast;
            CHECK(row->property("highlighted").toBool()&&paint.alphaF()==1&&contrast>=4.5);
        }
    }
    qInfo()<<"PASS one letter per person in every view, menus readable in every theme";
    return true;
}

// A room left and entered again at once, and who is silent in a list of names.
static bool checkReturn(const QString &path){
    Desktop desk(path);
    QStringList warnings;
    QQmlEngine engine;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
    QQmlComponent fixture(&engine);
    fixture.setData(R"QML(
import QtQuick
import "qrc:/ui" as B
Window {
    visible:true;width:620;height:420;color:B.Theme.bg
    property bool here:true
    readonly property bool quiet:B.Theme.still
    property var people:[{id:1,name:"小九"},{id:2,name:"小林",mute:true},{id:3,name:"阿夏",deaf:true,mute:true},{id:4,name:"Momo",talking:true}]
    B.Foyer {objectName:"hall";width:300;height:260;inside:parent.Window.window.here;showing:true;active:true;art:({poster:"",banner:""});sourceName:"";filmTitle:"午夜列车"}
    B.CrewList {objectName:"names";x:310;width:290;room:200;talk:({session:1,mic:false});people:parent.Window.window.people;motion:false}
})QML",QUrl("qrc:/return.qml"));
    if(fixture.isError())qWarning()<<fixture.errors();
    std::unique_ptr<QObject> holder(fixture.create());
    auto view=qobject_cast<QQuickWindow*>(holder.get());CHECK(view);
    auto hall=findVisible(view->contentItem(),"hall"),names=findVisible(view->contentItem(),"names");
    CHECK(hall&&names);
    auto is=[&](const char *what){return hall->property(what).toBool();};
    auto stage=[&]{return hall->property("stage").toDouble();};
    QTest::qWait(60);CHECK(stage()==2&&!is("replacing"));
    if(view->property("quiet").toBool()){
        view->setProperty("here",false);CHECK(stage()==0&&!is("replacing"));
        view->setProperty("here",true);CHECK(stage()==2&&!is("replacing"));
    }else{
        // Back while the old sheet falls: the poster comes in at once, no ticket is torn.
        for(int away:{15,150}){
            view->setProperty("here",false);QTest::qWait(away);CHECK(is("retiring"));
            view->setProperty("here",true);CHECK(is("returning"));
            bool torn=false;QElapsedTimer clock;clock.start();
            while(is("replacing")&&clock.elapsed()<2500){QTest::qWait(8);if(is("issuing")&&stage()<2)torn=true;}
            CHECK(!torn&&!is("replacing")&&!is("returning")&&stage()==2);
        }
        // Gone again before the poster has arrived, and gone for good: a new ticket stands there.
        view->setProperty("here",false);QTest::qWait(40);view->setProperty("here",true);
        CHECK(QTest::qWaitFor([&]{return is("issuing");},1500));
        view->setProperty("here",false);
        CHECK(QTest::qWaitFor([&]{return !is("replacing")&&stage()==0;},3500));
        // Back and gone while the sheet still falls: the usual ticket.
        view->setProperty("here",true);CHECK(QTest::qWaitFor([&]{return stage()==2;},3500));
        view->setProperty("here",false);view->setProperty("here",true);view->setProperty("here",false);
        CHECK(!is("returning"));
        CHECK(QTest::qWaitFor([&]{return !is("replacing")&&stage()==0;},2500));
    }
    // Own microphone closed, muted, deaf: marked. The one who speaks is not.
    int marked=0,speaking=0,letters=0;
    std::function<void(QQuickItem*)> look=[&](QQuickItem *item){
        if(item->property("silent").isValid()&&item->property("marks").toBool()){
            ++letters;marked+=item->property("silent").toBool();speaking+=item->property("speaking").toBool();
        }
        for(auto child:item->childItems())look(child);
    };
    look(names);
    CHECK(letters==4&&marked==3&&speaking==1);
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS room left and entered again without a second ticket, silent members marked";
    return true;
}

// Everything that is built only when it is wanted, and what is drawn in C++.
class FirstUse {
public:
    // Every popup, picker and menu that waits for its first opening can be built.
    static bool popups(const QString &path){
        Stage stage(path);CHECK(stage.ready());
        auto win=stage.win;
        for(int page:{2,3,4}){
            CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(page))));QTest::qWait(120);
        }
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0))));QTest::qWait(60);
        QSet<QObject*> seen;
        for(bool more=true;more;){
            more=false;
            for(auto object:win->findChildren<QObject*>()){
                const auto meta=object->metaObject();
                if(seen.contains(object)||!QByteArray(meta->className()).startsWith("Later_"))continue;
                seen.insert(object);more=true;
                CHECK(!object->property("item").value<QObject*>());        // nothing was built ahead of time
                QVariant built;
                CHECK(QMetaObject::invokeMethod(object,"need",Q_RETURN_ARG(QVariant,built)));
                auto first=built.value<QObject*>();CHECK(first);
                CHECK(QMetaObject::invokeMethod(object,"need",Q_RETURN_ARG(QVariant,built)));
                CHECK(built.value<QObject*>()==first);                     // and never twice
            }
        }
        QTest::qWait(60);
        CHECK(seen.size()>=20&&stage.quiet());
        qInfo()<<"PASS"<<seen.size()<<"popups built on demand";
        return true;
    }
    static bool settings(const QString &path){
        Stage stage(path);CHECK(stage.ready());
        auto win=stage.win;
        CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(0))));
        auto page=findVisible(win->contentItem(),"optionsPage");CHECK(page);
        auto built=[&]{
            QList<int> list;
            for(auto item:sections(page))if(item->property("item").value<QObject*>())list<<item->property("number").toInt();
            return list;
        };
        CHECK(built()==QList<int>{0});
        auto field=findVisible(page,"settingsSearch");CHECK(field);
        auto list=page->findChild<QQuickItem*>("settingsMatches");CHECK(list);
        // A search right after the start finds rows of pages nobody has opened,
        // with the same page and order as when everything is there.
        auto found=[&]{
            QStringList rows;
            for(const auto &row:list->property("model").toList()){const auto m=row.toMap();rows<<m["n"].toString()+" "+m["title"].toString();}
            return rows;
        };
        field->setProperty("text",QStringLiteral("聊天记录"));
        const auto cold=found();
        CHECK(!cold.isEmpty()&&built().size()>8);
        field->setProperty("text","");
        for(int n:{1,2,3,6,7,8,9,10,11,15,16,17,18,19,20,21,22,23})CHECK(QMetaObject::invokeMethod(page,"go",Q_ARG(QVariant,QVariant(n))));
        field->setProperty("text",QStringLiteral("聊天记录"));
        CHECK(found()==cold);
        // The result opens the page and shows the row.
        CHECK(QMetaObject::invokeMethod(field,"accepted"));QTest::qWait(500);
        CHECK(field->property("text").toString().isEmpty()&&page->property("page").toString()==cold.first().section(' ',0,0));
        CHECK(QMetaObject::invokeMethod(win,"closePreferences"));QTest::qWait(80);

        {
            // Two levels: a row for every page below, with a way back. Nothing is lost.
            Stage two(path+"/two");CHECK(two.ready());
            CHECK(QMetaObject::invokeMethod(two.win,"preferences",Q_ARG(QVariant,QVariant(0))));
            auto pane=findVisible(two.win->contentItem(),"optionsPage");CHECK(pane);
            auto page=[&]{return pane->property("page").toInt();};
            auto to=[&](int n){return QMetaObject::invokeMethod(pane,"go",Q_ARG(QVariant,QVariant(n)))&&page()==n;};
            auto press=[&](const QString &name){
                auto b=findVisible(two.win->contentItem(),name);if(!b)return false;
                auto view=findVisible(pane,"settingsContent");
                const double y=b->mapToItem(view->property("contentItem").value<QQuickItem*>(),{0,0}).y();
                if(name.startsWith("settingsDoor")&&y+b->height()>view->height()){view->setProperty("contentY",y+b->height()-view->height()+4);QTest::qWait(20);}
                QTest::mouseClick(two.win,Qt::LeftButton,Qt::NoModifier,b->mapToScene(b->boundingRect().center()).toPoint());
                return true;
            };
            QVariantList entries=pane->property("navigation").toList();
            if(entries.isEmpty())entries=qvariant_cast<QJSValue>(pane->property("navigation")).toVariant().toList();
            int doors=0;
            for(const auto &e:entries)for(const auto &d:e.toMap()["deeper"].toList()){
                const int up=e.toMap()["page"].toInt(),down=d.toMap()["page"].toInt();
                CHECK(to(up));QTest::qWait(350);
                CHECK(!findVisible(pane,"settingsBack")&&press("settingsDoor"+QString::number(down))&&page()==down);
                QTest::qWait(350);CHECK(press("settingsBack")&&page()==up);++doors;
            }
            CHECK(doors>=11);
            auto search=findVisible(pane,"settingsSearch");search->setProperty("text","a");QTest::qWait(60);
            QHash<int,QStringList> has;
            const std::function<void(QQuickItem*,int)> collect=[&](QQuickItem *item,int n){
                if(const auto text=item->property("label").toString();!text.isEmpty())has[n]<<text;
                for(auto child:item->childItems())collect(child,n);
            };
            for(auto section:sections(pane))if(auto content=section->property("item").value<QQuickItem*>())collect(content,section->property("number").toInt());
            search->setProperty("text","");
            const QList<QPair<int,QStringList>> wanted{
                {0,{"深浅色","名称","关闭窗口时","迷你悬浮窗"}},{14,{"样式","柔和度","透出多少","左栏图标名称","界面缩放（重启后生效）","打开软件时播放"}},
                {15,{"首页卡片","快速开始","卡片宽度、顺序和侧边栏"}},{2,{"语音频道","影厅","右下角弹窗","提示音量","发言人悬浮窗","弹幕","互动表情","聊天气泡"}},
                {16,{"加入提示音","退出提示音","闭麦时朗读频道里的文字"}},{17,{"把手位置","呼出快捷键","最短停留","最长停留"}},
                {18,{"保存聊天记录到本机","保留期限","保存在本机的记录","记录目录","导出已保存的记录","清空本机记录","隐藏服务器欢迎消息"}},
                {3,{"麦克风","耳机 / 扬声器","麦克风音量","耳机音量","连接语音时","说话方式","说话 / 临时闭麦键","说话阈值","试麦","Mumble 配置与身份"}},
                {19,{"通话音质","目标码率","开始播放前缓冲","更短的数据包（10 ms）","丢包时自动纠错","网络不稳时补全声音","让每个人一样响","回声消除","降噪","自动增益","给别人的声音降噪",
                    "按住快捷键暂时闭麦","按周围噪声自动调整阈值","说完后再保持","试麦时听到自己（请戴耳机）","模拟延迟","模拟丢包","左右声道"}},
                {5,{"自动压低其他应用","别人说话时触发","自己说话时触发","音量保留","淡出","保持","恢复","应用范围","按是否进入影厅自动套用预设"}},
                {6,{"来源","记住播放进度和偏移","自动校正播放进度","等待成员缓冲和广告结束","进影厅后自动发现 PotPlayer","自动打开本机的同一部影片"}},
                {20,{"本地播放器","本机续播记录","单机定时播放","自动分析当前文件的音轨","听系统声音来认影片","自动校正阈值"}},
                {7,{"自动关灯","周围亮度","用影片横幅作背景","模糊程度","显示银幕","显示座位昵称","影厅卡片与侧栏"}},{21,{"座椅颜色","银幕颜色","圆角半径","银幕弧度","播放时光晕"}},
                {4,{"根据座位启用空间音效","耳机立体定位","影厅混响","混响强度","左右声道"}},{13,{"网页播放器"}},{8,{"语音掉线自动重连"}},
                {9,{"连接记录","延迟、抖动和丢包","优先用 UDP（重连后生效）","检查本机运行环境与组件"}},{10,{"每天自动检查，只提示","上次成功检查","检查更新"}}};
            for(const auto &[n,labels]:wanted)for(const auto &label:labels)if(!has[n].contains(label)){qWarning()<<"missing"<<n<<label<<has[n];CHECK(false);}
            CHECK(two.quiet());
        }
        // Pages that only a search needed are gone after settings closed, opened
        // pages stay with their state.
        Stage second(path+"/second");CHECK(second.ready());
        CHECK(QMetaObject::invokeMethod(second.win,"preferences",Q_ARG(QVariant,QVariant(1))));
        page=findVisible(second.win->contentItem(),"optionsPage");CHECK(page);
        const auto shown=built();CHECK(shown==(QList<int>{0,1})||shown==QList<int>{1});
        field=findVisible(page,"settingsSearch");CHECK(field);
        field->forceActiveFocus();
        CHECK(QTest::qWaitFor([&]{return built().size()>8;},4000));      // gathered while nothing is typed yet
        CHECK(QMetaObject::invokeMethod(second.win,"closePreferences"));
        CHECK(QTest::qWaitFor([&]{return built()==shown;},3000));

        // Fast switching ends on the last page, without a frozen picture above it.
        CHECK(QMetaObject::invokeMethod(second.win,"preferences",Q_ARG(QVariant,QVariant(0))));QTest::qWait(30);
        for(int round=0;round<4;++round)for(int n:{0,2,8,1,11,3,10,6}){
            CHECK(QMetaObject::invokeMethod(page,"go",Q_ARG(QVariant,QVariant(n))));QTest::qWait(round*7);
        }
        QTest::qWait(700);
        CHECK(page->property("page")==6);
        auto still=page->findChild<QQuickItem*>("settingsStill");CHECK(still&&!still->isVisible());
        for(auto item:sections(page))CHECK(item->isVisible()==(item->property("number")==6));
        CHECK(second.quiet()&&stage.quiet());
        qInfo()<<"PASS settings pages built on demand, search complete from a cold start";
        return true;
    }
    // The canvas and the painter of the connected line follow each other without
    // an empty picture, and nothing is drawn once nothing moves.
    static bool wave(const QString &path){
        Stage stage(path,R"(
            import QtQuick
            import "qrc:/ui" as B
            Window {
                visible:true;width:560;height:121;color:B.Theme.card
                property alias wave:line
                function talk(level){line.sampleLevel(2,level)}
                B.VoiceWave {id:line;anchors.fill:parent;info:({})}
            })");
        CHECK(stage.ready());
        auto win=stage.win;auto line=win->property("wave").value<QQuickItem*>();CHECK(line);
        auto steady=line->findChild<QQuickItem*>("voiceLine"),sheet=line->findChild<QQuickItem*>("voiceSheet");
        CHECK(steady&&sheet);
        const QVariantMap other{{"id",2},{"serial",1},{"mute",false},{"muted",false},{"deaf",false},{"volume",1},{"talking",true},{"amplitude",60}};
        const QVariantMap away{{"online",false},{"busy",false},{"members",QVariantList{}},{"session",1},{"channel",1}};
        auto joined=away;joined["online"]=true;
        auto loud=joined;loud["members"]=QVariantList{other};
        // Columns with ink, from the middle half of the window.
        auto inked=[&]{
            const auto shot=win->grabWindow().convertToFormat(QImage::Format_RGB32);
            const auto ground=shot.pixel(0,0);int count=0;
            for(int x=shot.width()/4;x<shot.width()*3/4;++x)for(int y=0;y<shot.height();++y)if(shot.pixel(x,y)!=ground){++count;break;}
            return count;
        };
        const int wide=win->grabWindow().width()/2;
        const bool still=stage.desk.reduceMotion();
        // Waiting for a channel needs no canvas either, and keeps moving. The
        // strands leave the middle open.
        const auto first=win->grabWindow();
        CHECK(steady->isVisible()&&!sheet->isVisible()&&inked()>wide/8);
        QTest::qWait(400);CHECK((win->grabWindow()!=first)!=still);
        line->setProperty("info",joined);QTest::qWait(still?200:1500);
        CHECK(steady->isVisible()&&!sheet->isVisible()&&inked()>wide*.98);
        // Connected it is green all over, as on the canvas; the waiting strands have both colours.
        const auto tint=[&](QObject *of,const char *name){return of->property(name).value<QColor>();};
        CHECK(tint(steady,"calm")==tint(line,"steady")&&tint(steady,"warm")==tint(line,"warm")&&tint(steady,"cool")==tint(line,"cool")&&tint(line,"steady")!=tint(line,"cool"));
        // Talking uses the same painter.
        if(!still){
            line->setProperty("info",loud);
            for(int i=0;i<10;++i){CHECK(QMetaObject::invokeMethod(win,"talk",Q_ARG(QVariant,QVariant(70))));QTest::qWait(30);CHECK(inked()>wide*.98);}
            CHECK(line->property("activeCount")==1&&steady->isVisible());
        }
        // Leaving and coming back, also in the middle of the animations. While
        // connected the line never misses.
        for(int pause:{30,120,700,1500}){
            line->setProperty("info",away);
            for(QElapsedTimer t;!t.isValid()||t.elapsed()<pause;){if(!t.isValid())t.start();QTest::qWait(8);CHECK(inked()>wide/8);}
            // The canvas has the departure, the painter what is left of it.
            const bool over=still||pause>1210;
            CHECK(QTest::qWaitFor([&]{return sheet->isVisible()!=over&&steady->isVisible()==over;},500));
            line->setProperty("info",joined);
            for(QElapsedTimer t;!t.isValid()||t.elapsed()<1500;){if(!t.isValid())t.start();QTest::qWait(8);CHECK(inked()>wide/8);}
            CHECK(steady->isVisible()&&!sheet->isVisible()&&inked()>wide*.98);
        }
        // Paused: no picture is made any more.
        line->setProperty("animate",false);QTest::qWait(200);
        int frames=0;QObject::connect(win,&QQuickWindow::frameSwapped,win,[&]{++frames;});
        QTest::qWait(300);CHECK(frames==0&&inked()>wide*.98);
        CHECK(stage.quiet());
        qInfo()<<"PASS voice line without a gap";
        return true;
    }
    // The strands on their own: the same moment gives the same picture, at any scale.
    static bool strands(){
        VoiceLine line;
        line.setProperty("area",QSizeF(560,121));line.setProperty("warm",QColor("#5a9cff"));line.setProperty("calm",QColor("#47dbcf"));line.setProperty("cool",QColor("#47dbcf"));
        auto ink=[](const QImage &image,int from,int to){double sum=0;for(int y=0;y<image.height();++y)for(int x=from;x<to;++x)sum+=qAlpha(image.pixel(x,y));return sum;};
        qreal top=0;
        line.wait(1.5);const auto plain=line.picture({560,121},1,&top);
        CHECK(!plain.isNull()&&plain.width()==560&&top>=0&&top+plain.height()<=121);
        CHECK(ink(plain,0,200)>5000&&ink(plain,360,560)>5000);
        // Blue comes from the left, green from the right.
        const auto a=plain.pixelColor(30,qRound(60.5-top)),b=plain.pixelColor(530,qRound(60.5-top));
        CHECK(a.blue()>a.green()&&b.green()>b.blue());
        line.wait(3);CHECK(line.picture({560,121},1,&top)!=plain);
        line.wait(1.5);CHECK(line.picture({560,121},1,&top)==plain);
        for(double ratio:{1.25,1.5,2.}){
            const auto sharp=line.picture({560,121},ratio,&top);
            CHECK(qAbs(ink(sharp,0,sharp.width())/ratio/ratio/ink(plain,0,560)-1)<.02);
        }
        // Back to the connected line.
        line.show(1.5,.88,0,{});const auto flat=line.picture({560,121},1,&top);
        CHECK(flat.height()<8&&ink(flat,200,360)>20000);
        qInfo()<<"PASS waiting strands";
        return true;
    }
    // A module that knows where it is connected: the globe goes there once and rests.
    static bool place(const QString &path){
        Stage stage(path,R"(
            import QtQuick
            import "qrc:/ui" as B
            Window {
                visible:true;width:560;height:250;color:B.Theme.card
                property alias card:card
                property QtObject source:QtObject {
                    property bool dormant:false
                    property QtObject plugin:QtObject {property var railActivity:({state:"running",detail:"26 ms"})}
                }
                function tell(place){source.plugin.railActivity=Object.assign({state:"running",detail:"26 ms"},place?{place:place}:{})}
                function join(origin,place){source.plugin.railActivity={state:"running",detail:"26 ms",origin:origin,place:place}}
                function stop(){source.plugin.railActivity={}}
                B.SignalGlobe {id:card;anchors.fill:parent;provider:source;awake:true;simple:false}
            })");
        CHECK(stage.ready());
        auto win=stage.win;auto card=win->property("card").value<QQuickItem*>();CHECK(card);
        auto view=card->findChild<QQuickItem*>("networkGlobe"),globe=card->findChild<QQuickItem*>("dotGlobe"),mark=card->findChild<QQuickItem*>("placeMark");
        CHECK(view&&globe&&mark);
        const bool still=stage.desk.reduceMotion();
        const auto turned=[&]{return globe->property("longitude").toDouble();};
        const auto there=[&](double to){return qAbs(std::remainder(turned()-to,360))<.01;};
        const auto tell=[&](const QVariant &where){QMetaObject::invokeMethod(win,"tell",Q_ARG(QVariant,where));};
        const auto start=turned();
        QTest::qWait(300);CHECK((turned()!=start)!=still);CHECK(!mark->isVisible());
        const QVariantMap japan{{"name","日本"},{"longitude",138.2},{"latitude",36.2}},america{{"name","美国"},{"longitude",-98.6},{"latitude",39.8}};
        for(const auto &where:{japan,america}){
            tell(where);
            if(!still){QTest::qWait(300);CHECK(!there(where["longitude"].toDouble())&&!mark->isVisible());}
            CHECK(QTest::qWaitFor([&]{return there(where["longitude"].toDouble())&&mark->isVisible()&&mark->parentItem()->opacity()==1;},3000));
            // On the visible side, in the right part of the card.
            CHECK(mark->x()>view->width()/2&&mark->x()<view->width()&&mark->y()>0&&mark->y()<view->height());
        }
        // The same place again, with another delay, and nothing is drawn any more.
        QTest::qWait(200);int frames=0;QObject::connect(win,&QQuickWindow::frameSwapped,win,[&]{++frames;});
        tell(america);QTest::qWait(400);CHECK(there(-98.6)&&frames<3);
        // Nonsense and nothing at all: no mark, the slow turn goes on.
        for(const QVariant &where:{QVariant(QVariantMap{{"name","?"},{"longitude",900},{"latitude",0}}),QVariant(QVariantMap{{"name",""}}),QVariant()}){
            tell(where);CHECK(QTest::qWaitFor([&]{return !mark->isVisible();},1000));
            const auto now=turned();QTest::qWait(200);CHECK((turned()!=now)!=still);
        }
        tell(japan);QTest::qWait(100);QMetaObject::invokeMethod(win,"stop");QTest::qWait(100);
        CHECK(!mark->isVisible()&&!view->property("placed").toBool());
        // Both ends known: closer until they fill the free part of the card, joined by a line.
        auto near_=card->findChild<QQuickItem*>("originMark");CHECK(near_);
        const auto join=[&](const QVariant &a,const QVariant &b){QMetaObject::invokeMethod(win,"join",Q_ARG(QVariant,a),Q_ARG(QVariant,b));};
        const auto zoom=[&]{return globe->property("zoom").toDouble();};
        const auto rest=[&]{return QTest::qWaitFor([&]{return view->property("settled").toBool()&&mark->isVisible()&&mark->parentItem()->opacity()==1;},4000);};
        const auto line=[&]{return view->findChild<QQuickItem*>("placeLine");};
        const auto within=[&](QQuickItem *pin){return pin->isVisible()&&pin->x()>view->width()/2&&pin->x()<view->width()-5&&pin->y()>5&&pin->y()<view->height()-40;};
        const QVariantMap china{{"name","中国"},{"longitude",103.8},{"latitude",36.6}},britain{{"name","英国"},{"longitude",-2.},{"latitude",54.}},brazil{{"name","巴西"},{"longitude",-53.1},{"latitude",-10.8}};
        for(const auto &pair:QList<QPair<QVariantMap,QVariantMap>>{{china,japan},{japan,china},{britain,america}}){
            join(pair.first,pair.second);
            if(!still){QTest::qWait(200);CHECK(!mark->isVisible()&&!near_->isVisible());}
            CHECK(rest()&&within(mark)&&within(near_)&&line()&&zoom()>1.3);
            CHECK(QLineF(mark->position(),near_->position()).length()>90);
            // West is left of east.
            CHECK((mark->x()<near_->x())==(pair.second["longitude"].toDouble()<pair.first["longitude"].toDouble()));
        }
        QTest::qWait(600);frames=0;join(britain,america);QTest::qWait(400);CHECK(frames<3);
        // Another size of the card keeps both on it, without a new move.
        win->setWidth(470);QTest::qWait(60);CHECK(view->property("settled").toBool()&&within(mark)&&within(near_));win->setWidth(560);
        // Too far apart for a local map: the whole globe, still joined.
        join(china,brazil);CHECK(rest()&&zoom()==1&&near_->isVisible()&&line());
        // The same country at both ends: its surroundings, one mark, no line.
        join(japan,japan);CHECK(rest()&&zoom()>2&&!near_->isVisible()&&QTest::qWaitFor([&]{return !line();},1000));
        // One end missing or nonsense: no line and no made-up place.
        for(const auto &odd:{QVariantMap{},QVariantMap{{"name","?"},{"longitude",900},{"latitude",0}}}){
            join(odd,japan);CHECK(rest()&&zoom()==1&&!near_->isVisible()&&!line()&&there(138.2));
            join(japan,odd);CHECK(QTest::qWaitFor([&]{return !mark->isVisible()&&!near_->isVisible()&&!line();},1000));
        }
        // Off in the middle of it all, and back to the free globe.
        join(china,japan);CHECK(rest());QMetaObject::invokeMethod(win,"stop");CHECK(QTest::qWaitFor([&]{return !mark->isVisible()&&!line();},500));
        CHECK(QTest::qWaitFor([&]{return zoom()==1&&globe->property("blend").toDouble()==0&&globe->property("latitude").toDouble()==17;},4000));
        CHECK(stage.quiet());
        qInfo()<<"PASS place on the globe";
        return true;
    }
    static bool globe(){
        DotGlobe globe;
        QList<qreal> land;
        globe.setLand(land);globe.setColor(QColor("#69d2b4"));globe.setTextEnd(120);
        auto ink=[](const QImage &image){double sum=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)sum+=qAlpha(image.pixel(x,y));return sum;};
        qreal left=0;
        const auto plain=globe.picture({560,250},1,&left);
        CHECK(!plain.isNull()&&plain.height()==250&&left>=0&&qRound(left)+plain.width()==560&&ink(plain)>10000);
        // The same turn gives the same picture, another one does not.
        globe.setLongitude(30);const auto turned=globe.picture({560,250},1,&left);
        CHECK(turned!=plain);
        globe.setLongitude(0);CHECK(globe.picture({560,250},1,&left)==plain);
        // Weight and place do not depend on the scale of the screen.
        for(double ratio:{1.25,1.5,2.}){
            const auto sharp=globe.picture({560,250},ratio,&left);
            CHECK(sharp.height()==qCeil(250*ratio)&&qAbs(ink(sharp)/ratio/ratio/ink(plain)-1)<.04);
        }
        CHECK(globe.picture({0,0},1,&left).isNull()&&globe.picture({560,250},0,&left).isNull());
        // Closer: the fine coastline is read, both places are where the view says, whichever comes first.
        const QPointF tokyo(139.7,35.7),shanghai(121.5,31.2);
        const auto near_=DotGlobe::frame({560,250},120,tokyo,shanghai),back=DotGlobe::frame({560,250},120,shanghai,tokyo);
        CHECK(near_["zoom"].toDouble()>3&&near_["zoom"].toDouble()<=9&&qAbs(near_["zoom"].toDouble()-back["zoom"].toDouble())<1e-6);
        for(const auto &p:{tokyo,shanghai}){const auto at=DotGlobe::spot({560,250},120,p,near_);CHECK(at.x()>169&&at.x()<560&&at.y()>0&&at.y()<250);}
        CHECK(DotGlobe::frame({560,250},120,{0,0},{180,0})["zoom"].toDouble()==1&&DotGlobe::frame({560,250},120,{0,90},{0,-90})["zoom"].toDouble()==1);
        CHECK(DotGlobe::frame({0,0},0,tokyo,shanghai)["zoom"].toDouble()>0);
        const auto whole=globe.picture({560,250},1,&left);
        for(auto i=near_.cbegin();i!=near_.cend();++i)CHECK(globe.setProperty(i.key().toUtf8().constData(),i.value()));
        const auto close=globe.picture({560,250},1,&left);CHECK(close!=whole&&ink(close)>10000);
        // Yokohama's side of the bay is land, the sea south of it is not.
        const auto weight=[&](QPointF p){const auto at=DotGlobe::spot({560,250},120,p,near_);double sum=0;for(int y=-6;y<=6;++y)for(int x=-6;x<=6;++x)sum+=qAlpha(close.pixel(qRound(at.x()-left)+x,qRound(at.y())+y));return sum;};
        CHECK(weight({138.2,35.9})>2*weight({137,32.5}));
        for(const auto &pair:{qMakePair("zoom",1.),qMakePair("centred",0.),qMakePair("blend",0.),qMakePair("longitude",0.),qMakePair("latitude",17.),qMakePair("tilt",-.19)})globe.setProperty(pair.first,pair.second);
        CHECK(globe.picture({560,250},1,&left)==whole);
        qInfo()<<"PASS dotted globe";
        return true;
    }
    // Closing in the middle of what is still being built or dissolved.
    static bool leaving(const QString &path){
        for(int moment=0;moment<6;++moment){
            Stage stage(path+QString("/leave%1").arg(moment));CHECK(stage.ready());
            QTest::qWait(30);
            CHECK(QMetaObject::invokeMethod(stage.win,"preferences",Q_ARG(QVariant,QVariant(0))));
            QTest::qWait(20);
            auto page=findVisible(stage.win->contentItem(),"optionsPage");CHECK(page);
            if(moment%2)CHECK(QMetaObject::invokeMethod(page,"go",Q_ARG(QVariant,QVariant(1))));
            CHECK(QMetaObject::invokeMethod(page,"gather",Q_ARG(QVariant,QVariant(true))));
            QTest::qWait(moment*4);
            CHECK(stage.quiet());
        }
        qInfo()<<"PASS closed while pages were being built";
        return true;
    }
private:
    // A profile of its own with the real window, or a small one around one part.
    struct Stage {
        explicit Stage(const QString &path,const QByteArray &source={}):desk((QDir().mkpath(path),path)){
            QObject::connect(&engine,&QQmlEngine::warnings,&engine,[this](const QList<QQmlError> &errors){for(const auto &e:errors)warnings<<e.toString();});
            desk.voice.preview();
            auto ctx=engine.rootContext();
            ctx->setContextProperty("desk",&desk);ctx->setContextProperty("voice",&desk.voice);
            ctx->setContextProperty("screening",&desk.room);ctx->setContextProperty("webPlayer",&desk.web);
            if(source.isEmpty())engine.load(QUrl("qrc:/Main.qml"));else engine.loadData(source,QUrl("qrc:/part.qml"));
            if(!engine.rootObjects().isEmpty())win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            if(win&&source.isEmpty())win->resize(1180,810);
            if(win){win->show();win->requestActivate();}
        }
        bool ready(){return win&&QTest::qWaitForWindowExposed(win);}
        bool quiet(){if(!warnings.isEmpty())qWarning()<<warnings;return warnings.isEmpty();}
        Desktop desk;
        QStringList warnings;
        QQmlApplicationEngine engine;
        QQuickWindow *win=nullptr;
    };
    static QList<QQuickItem*> sections(QQuickItem *page){
        QList<QQuickItem*> list;
        for(auto item:page->findChildren<QQuickItem*>())if(item->property("gathered").isNull()&&item->property("number").isValid()&&item->property("opened").isValid())list<<item;
        return list;
    }
};

int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setProperty("offlineArtwork",true);
    app.setProperty("offlineCaptions",true);
#ifdef Q_OS_WIN
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
    QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
    app.setFont(QFont("Microsoft YaHei",10));
#endif
    if(app.arguments().contains("--home-cards")){
        QTemporaryDir profile;
        const bool snapshot=app.arguments().contains("--snapshot");
        return profile.isValid()&&checkCards(profile.path(),false,snapshot)&&checkCards(profile.path(),true,snapshot)?0:1;
    }
    if(app.arguments().contains("--field")){
        QTemporaryDir profile;
        QTemporaryDir other;
        return profile.isValid()&&other.isValid()&&checkPoster()&&checkReturn(other.path())&&checkField(profile.path())?0:1;
    }
    if(app.arguments().contains("--effects")){
        QTemporaryDir profile;
        const bool snapshot=app.arguments().contains("--snapshot");
        if(!profile.isValid()||!checkEffects()||!checkEffectLayer(profile.path(),snapshot))return 1;
        if(snapshot)return 0;
        QTemporaryDir other;
        if(!other.isValid()||!checkEffectLayer(other.path(),false,true))return 1;
        QTemporaryDir third;
        return third.isValid()&&VoiceChecks::filmTalk(third.path())?0:1;
    }
    if(app.arguments().contains("--brand")){
        QTemporaryDir dark,light;
        const auto shots=qEnvironmentVariable("CINESYNC_BRAND_SHOTS");
        return dark.isValid()&&light.isValid()&&checkBrand(dark.path(),false,shots)&&checkBrand(light.path(),true,shots)?0:1;
    }
    if(app.arguments().contains("--joining")){
        QTemporaryDir profile;
        return profile.isValid()&&checkJoining(profile.path(),false)&&checkJoining(profile.path(),true)?0:1;
    }
    if(app.arguments().contains("--motion")){
        QTemporaryDir profile;
        return profile.isValid()&&checkMotion(profile.path())?0:1;
    }
    if(app.arguments().contains("--views")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::views(profile.path(),app.arguments().contains("--snapshot"))?0:1;
    }
    if(app.arguments().contains("--interface")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::newWindow(profile.path())?0:1;
    }
    if(app.arguments().contains("--leaving")){
        QTemporaryDir profile;return profile.isValid()&&VoiceChecks::leaving(profile.path())?0:1;
    }
    if(app.arguments().contains("--first-use")){
        QTemporaryDir profile;
        return profile.isValid()&&FirstUse::globe()&&FirstUse::strands()&&FirstUse::place(profile.filePath("place"))&&FirstUse::wave(profile.filePath("wave"))&&FirstUse::popups(profile.filePath("popups"))&&
               FirstUse::settings(profile.filePath("settings"))&&FirstUse::leaving(profile.filePath("leaving"))?0:1;
    }
    if(app.arguments().contains("--card-chat")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::cardTalk(profile.path())?0:1;
    }
    if(app.arguments().contains("--voice-layers")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::voiceLayers(profile.path(),app.arguments().contains("--snapshot"))?0:1;
    }
    if(app.arguments().contains("--members")){
        QTemporaryDir profile;
        QTemporaryDir other;
        if(!other.isValid()||!checkPortraits(other.path()))return 1;
        if(!profile.isValid()||!VoiceChecks::members(profile.path(),app.arguments().contains("--snapshot")))return 1;
        Desktop restarted(profile.path());
        return restarted.preferenceText("layout/memberView")=="compact"?0:1;
    }
    if(app.arguments().contains("--sync-form")){
#ifdef Q_OS_WIN
        if(QSslSocket::activeBackend()!="openssl")QSslSocket::setActiveBackend("openssl");
#endif
        return VoiceChecks::syncForm()?0:1;
    }
    if(app.arguments().contains("--sidebar")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::sidebar(profile.path())?0:1;
    }
    for(bool voice:{true,false})for(bool sync:{true,false})for(int state:{0}){
        QTemporaryDir profile;
        if(!profile.isValid()||!checkSettings(profile.path(),voice,sync,state!=0,state==2,
            app.arguments().contains("--snapshot")))return 1;
        Desktop restarted(profile.path());
        if(restarted.installed("voice")!=voice||restarted.installed("sync")==sync||
           restarted.workspace())return 1;
    }
    return 0;
}
