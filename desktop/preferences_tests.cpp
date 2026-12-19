#include "desktop.h"
#include <QApplication>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QPointer>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpServer>

#define CHECK(c) do{if(!(c)){qCritical()<<"Failed"<<__LINE__<<#c;return false;}}while(false)

// Use the visual children, including controls created by Repeaters.
static QQuickItem *findVisible(QQuickItem *parent,const QString &name){
    if(!parent->isVisible())return nullptr;
    if(parent->objectName()==name||parent->property("text").toString()==name)return parent;
    for(auto item:parent->childItems())if(auto found=findVisible(item,name))return found;
    return nullptr;
}

struct VoiceChecks {
    static bool sidebar(const QString &path){
        Desktop desk(path);
        auto &v=desk.voice;
        v.preview();
        for(int id=1;id<=48;++id){
            v.channels[id]=QString("Room %1").arg(id,2,10,QChar('0'));
            v.parents[id]=0;
        }
        v.users[2].channel=48;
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
        auto tab=get("voiceTab");auto card=win->findChild<QObject*>("connectionCard");
        CHECK(tab&&card&&!win->findChild<QObject*>("brandButton")&&get("homeTab"));
        CHECK(get("homeTab")->y()==10&&get("homeTab")->mapToScene(QPointF()).y()<tab->mapToScene(QPointF()).y());
        const auto center=tab->mapToScene(tab->boundingRect().center()).toPoint();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(4))));
        v.speaking.insert(3);v.unread[-1]=7;v.mic=false;emit v.changed();
        CHECK(tab->property("count")==7&&tab->property("pulse").toBool()&&get("railMicMuted"));
        QTest::mouseMove(win,center);QTest::qWait(460);
        CHECK(!card->property("visible").toBool());
        QTest::mouseClick(win,Qt::RightButton,Qt::NoModifier,center);QTest::qWait(100);
        CHECK(card->property("visible").toBool());
        CHECK(QMetaObject::invokeMethod(card,"close"));
        QTest::mouseMove(win,QPoint(18,24));QTest::qWait(100);
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(230);
        QTest::mouseMove(win,center);QTest::qWait(520);
        CHECK(card->property("visible").toBool());
        if(qEnvironmentVariableIsSet("CINESYNC_VOICE_SHOT"))win->grabWindow().save(qEnvironmentVariable("CINESYNC_VOICE_SHOT"));
        QTest::mouseMove(win,QPoint(18,24));CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));
        v.speaking.remove(3);v.mic=true;emit v.changed();
        QTest::qWait(380);QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center);
        QTest::qWait(240);
        CHECK(win->property("mode")==3&&tab->property("count")==0&&!tab->property("pulse").toBool());
        QTest::mouseMove(win,QPoint(18,24));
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
        desk.room.leave();
        win->resize(1280,760);
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(350);
        CHECK(get("roomLobby")&&get("channelRoomBanner")&&get("createRoomNow")&&get("joinRoomNow"));
        CHECK(!get("syncHost")&&!get("roomMethod"));
        const auto folder=QFileInfo(qEnvironmentVariable("CINESYNC_VOICE_SHOT")).absolutePath();
        auto snapshot=[&](QString file){
            if(qEnvironmentVariableIsSet("CINESYNC_VOICE_SHOT"))win->grabWindow().save(folder+"/"+file+".png");
        };
        snapshot("room-offline");
        v.leave();
        QTest::qWait(300);
        win->resize(1280,760);
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        win->resize(1280,760);
        QTest::qWait(320);
        CHECK(get("voiceStart")&&get("temporaryServer")&&get("addVoiceServer")&&!get("recentServer"));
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
        snapshot("voice-saved");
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
        get("roomMethod")->setProperty("currentIndex",3);
        QTest::qWait(100);
        CHECK(get("roomInterface")&&get("roomInterface")->property("currentText")=="127.0.0.1");
        QTcpServer reserve;
        CHECK(reserve.listen(QHostAddress::LocalHost,0));
        CHECK(get("roomPort"));
        get("roomPort")->setProperty("text",QString::number(reserve.serverPort()));
        reserve.close();
        CHECK(press("createRoomNow")&&QTest::qWaitFor([&]{return desk.room.online();},2500));
        CHECK(desk.room.invitation().startsWith("cinesync://127.0.0.1:"));
        Room applicant;
        applicant.join("小林",desk.room.invitation());
        CHECK(QTest::qWaitFor([&]{return applicant.online()&&desk.room.info()["members"].toList().size()==2;},2500));
        auto lamp=get("movieLamp");
        CHECK(lamp&&get("navRail"));
        const auto normal=lamp->property("color").value<QColor>();
        const auto busy=get("navRail")->property("busyColor").value<QColor>();
        CHECK(normal.isValid()&&busy.isValid()&&normal!=busy);
        win->resize(1280,760);QTest::qWait(400);
        snapshot("rail-idle");
        applicant.requestLead(true);
        CHECK(QTest::qWaitFor([&]{return lamp->property("color").value<QColor>()==busy;},2000));
        CHECK(!desk.room.info()["waiting"].toBool());
        QTest::qWait(230);
        snapshot("rail-request");
        applicant.requestLead(false);
        CHECK(QTest::qWaitFor([&]{return lamp->property("color").value<QColor>()==normal;},2000));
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
        desk.room.leave();guestHost.leave();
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
    CHECK(go(11)&&!has("扫描与迁移")&&!has("toggleLocalAddon-library")&&!has("installLocalAddon-library"));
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
    CHECK(QMetaObject::invokeMethod(win,"closePreferences")&&!page->isVisible());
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
