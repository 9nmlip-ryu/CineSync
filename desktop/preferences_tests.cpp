#include "desktop.h"
#include <QApplication>
#include <QDialog>
#include <QMenu>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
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
                if(name.startsWith("cinema")){
                    auto chat=get("roomChatCard"),hall=get("roomPanel");
                    if(chat&&hall){
                        const auto gap=qMax(hall->x()-chat->x()-chat->width(),chat->x()-hall->x()-hall->width());
                        CHECK(qAbs(gap-10)<=1);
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
        CHECK(warnings.isEmpty());
        qInfo()<<"PASS full, compact, right edge, reversal, theatre and Escape";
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
                CHECK(side->mapToScene({side->width(),0}).x()==content->x());
                CHECK(content->x()+content->width()==win->width());
            }
            CHECK(content->x()==(i?78:78+side->width()));
            capture(i?"channels-closed":"channels-open");
        }
        const bool priorMic=v.mic;
        self->forceActiveFocus();
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(200);
        CHECK(get("memberGain1")&&v.mic==priorMic);
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(180);
        other->forceActiveFocus();
        QTest::keyClick(win,Qt::Key_Return);
        CHECK(v.info()["peer"].toInt()==2&&!desk.setting("voiceCards"));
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
        CHECK(get("roomLobby")&&!get("channelRoomBanner")&&get("createRoomNow")&&get("joinRoomNow"));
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
        CHECK(serverArea("addVoiceServer")&&serverArea("temporaryServer"));
        snapshot("voice-long-bottom");
        servers->setProperty("contentY",0.0);
        for(const auto &key:extra)v.config.remove(key);
        emit v.profilesChanged();QTest::qWait(150);
        CHECK(serverArea("recentServer"));
        qInfo()<<"PASS long server list, top, add and temporary connection reachable";
        win->resize(1280,760);QTest::qWait(280);
        // Start in sync-only mode. Emitting an online voice session first would
        // cause Main to close its tab when that synthetic voice session ends.
        v.dataOnly=true;v.preview();v.mic=false;emit v.changed();
        CHECK(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(3))));
        QTest::qWait(280);
        CHECK(!get("voiceLamp")&&get("voiceStart"));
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
        v.preview();v.mic=false;v.speaking.clear();emit v.changed();
        CHECK(QMetaObject::invokeMethod(win,"toggleChannels"));QTest::qWait(300);
        auto movie=get("movieTab");CHECK(movie&&win->property("channelsFolded").toBool());
        QTest::mouseMove(win,QPoint(22,30));QTest::qWait(170);
        for(bool light:{false,true}){
            desk.preference("light",light);QTest::qWait(220);
            const auto color=tab->property("tint").value<QColor>();
            const auto normalFill=tab->property("liveFill").value<QColor>();
            CHECK(get("voiceLamp")&&get("movieLamp")&&get("railMicMuted"));
            CHECK(color.green()>color.red()&&color.green()>color.blue());
            CHECK(color==movie->property("tint").value<QColor>());
            CHECK(normalFill==movie->property("liveFill").value<QColor>());
            CHECK(normalFill.green()>normalFill.red()&&normalFill.green()>normalFill.blue());
            CHECK((normalFill.lightness()>125)==light);
            snapshot(light?"rail-both-light":"rail-both-dark");
            QTest::mouseMove(win,itemCenter(tab));QTest::qWait(165);
            const auto fill=tab->property("liveFill").value<QColor>();
            CHECK(fill!=normalFill&&fill.green()>fill.red()&&fill.green()>fill.blue());
            CHECK(movie->property("liveFill").value<QColor>()==normalFill);
            qInfo()<<"PASS rail colors"<<light<<color.name()<<normalFill.name()<<fill.name();
            QTest::mouseMove(win,QPoint(22,30));QTest::qWait(170);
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
        leave=get("cardLeave");CHECK(leave&&leave->property("text").toString()=="退出观影房间");
        QTest::mouseMove(win,itemCenter(leave));QTest::qWait(540);
        CHECK(leave->property("hovered").toBool());
        snapshot("movie-hover");
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,itemCenter(leave));
        CHECK(QTest::qWaitFor([&]{return !desk.room.online()&&!card->property("visible").toBool();},1000));
        CHECK(v.online()&&get("voiceLamp")&&!get("movieLamp"));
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

// Exercise the live timer and the actual room controls, including interrupted transitions.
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
    const auto clock=home->findChild<QObject*>("patternClock");
    CHECK(clock);
    const auto phase=home->property("patternPhase");
    const bool still=desk.reduceMotion();
    if(!still){
        CHECK(QTest::qWaitFor([&]{return home->property("patternPhase")!=phase;},1200));
    }else CHECK(!clock->property("running").toBool());
    CHECK(QMetaObject::invokeMethod(win,"preferences",Q_ARG(QVariant,QVariant(10))));
    CHECK(!clock->property("running").toBool());
    CHECK(QMetaObject::invokeMethod(win,"closePreferences"));
    desk.room.demo(3);
    CHECK(QTest::qWaitFor([&]{return desk.room.online();},3000));
    CHECK(page(2));
    QTest::qWait(410);
    CHECK(!clock->property("running").toBool());
    auto seats=find("seatsTab"),timer=find("timeTab");
    auto panel=win->findChild<QQuickItem*>("roomPanel");
    auto preview=win->findChild<QObject*>("roomPreview");
    CHECK(seats&&timer&&panel&&preview&&!panel->isVisible());
    const auto pausedPhase=home->property("patternPhase");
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
    CHECK(home->property("patternPhase")==pausedPhase);
    CHECK(page(4));
    if(!still)CHECK(QTest::qWaitFor([&]{return home->property("patternPhase")!=pausedPhase;},1300));
    if(!warnings.isEmpty())qWarning()<<warnings;
    CHECK(warnings.isEmpty());
    qInfo()<<"PASS home clock, settings cover, off-page pause, room hover, pin, reversal and resume; reduced motion"<<still;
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
    if(app.arguments().contains("--motion")){
        QTemporaryDir profile;
        return profile.isValid()&&checkMotion(profile.path())?0:1;
    }
    if(app.arguments().contains("--views")){
        QTemporaryDir profile;
        return profile.isValid()&&VoiceChecks::views(profile.path(),app.arguments().contains("--snapshot"))?0:1;
    }
    if(app.arguments().contains("--members")){
        QTemporaryDir profile;
        if(!profile.isValid()||!VoiceChecks::members(profile.path(),app.arguments().contains("--snapshot")))return 1;
        Desktop restarted(profile.path());
        return restarted.preferenceText("layout/memberView")=="compact"?0:1;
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
