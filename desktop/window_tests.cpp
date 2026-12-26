#include "desktop.h"
#include "dialog_labels.h"
#include <QtTest>
#include <QApplication>
#include <QAbstractNativeEventFilter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QPainter>
#include <windows.h>
#include <psapi.h>

extern void setupDialogs(QApplication &);

// Confirm the native move request without driving the workstation's mouse.
class MoveProbe final:public QAbstractNativeEventFilter{
public:
    HWND target=nullptr;
    bool started=false;
    bool nativeEventFilter(const QByteArray &,void *data,qintptr *result)override{
        const auto msg=static_cast<MSG*>(data);
        if(msg&&msg->hwnd==target&&((msg->message==WM_NCLBUTTONDOWN&&msg->wParam==HTCAPTION)
            ||(msg->message==WM_SYSCOMMAND&&(msg->wParam&0xfff0)==SC_MOVE))){
            started=true;
            if(result)*result=0;
            return true;
        }
        return false;
    }
};
#define REQUIRE(x) do {if(!(x)){qWarning()<<"FAIL"<<__LINE__<<#x;return 1;}}while(false)
struct SoloChecks {
    // The harness owns the process and verifies both its PID and film before binding.
    static int run(Desktop &desk,QQuickWindow *win,HWND h,const QFileInfo &video){
        desk.room.discoverPlayers=false;
        desk.preference("embedIdle",true);
        REQUIRE(QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(2))));
        QTest::qWait(350);
        REQUIRE(!desk.room.online()&&desk.alone.on);
        desk.watching={quintptr(h),video.absoluteFilePath()};
        ++*desk.playbackEpoch;
        emit desk.serviceEvent("media.opened",{});
        REQUIRE(QTest::qWaitFor([&]{return desk.solo()["ready"].toBool();},3500));
        REQUIRE(QTest::qWaitFor([&]{return desk.embedding()["shown"].toBool();},3500));
        auto query=[&](unsigned op){
            DWORD_PTR result=0;
            if(!SendMessageTimeoutW(h,WM_USER,op,0,SMTO_ABORTIFHUNG,500,&result))return -1;
            return int(result);
        };
        if(query(0x5006)==1)desk.soloToggle();
        REQUIRE(QTest::qWaitFor([&]{return query(0x5006)==2;},2400));
        qInfo()<<"before seek"<<desk.solo()<<query(0x5004);
        desk.soloSeek(4);desk.soloToggle();QTest::qWait(550);
        qInfo()<<"after seek"<<desk.solo()<<query(0x5004)<<query(0x5006);
        REQUIRE(QTest::qWaitFor([&]{return query(0x5006)==1&&qAbs(query(0x5004)-4000)<750;},2500));
        win->requestActivate();QTest::qWait(150);
        for(int attempt=0;attempt<4;attempt++){
        if(attempt)QTest::qWait(460);
        QTest::keyClick(win,Qt::Key_Right);
        REQUIRE(QTest::qWaitFor([&]{return qAbs(query(0x5004)-14000)<900;},2500));
        qInfo()<<"Right observed"<<desk.solo()<<query(0x5004);
        QTest::keyClick(win,Qt::Key_Left);
        qInfo()<<"Left requested"<<desk.solo()<<query(0x5004);
        const bool back=QTest::qWaitFor([&]{return qAbs(query(0x5004)-4000)<900;},2500);
        qInfo()<<"Left observed"<<desk.solo()<<query(0x5004);
        REQUIRE(back);
        }
        desk.soloVolume(0);
        REQUIRE(QTest::qWaitFor([&]{return query(0x5000)==0;},2000));
        QTest::keyClick(win,Qt::Key_Space);
        REQUIRE(QTest::qWaitFor([&]{return query(0x5006)==2;},2200));
        qInfo()<<"SOLO CHECK seek + pause, arrows, volume, space and native frame OK";
        return 0;
    }
};
// Only the test-created player and the three Qt windows are recorded. This
// runs on a noninteractive desktop and never moves the workstation cursor.
static int checkHud(Desktop &desk,QQuickWindow *win,HWND pot,QObject *hud){
    const auto thread=GetWindowThreadProcessId(pot,nullptr);
    const auto me=GetCurrentThreadId();
    const bool attach=!GetForegroundWindow()&&AttachThreadInput(me,thread,TRUE);
    auto release=qScopeGuard([&]{if(attach)AttachThreadInput(me,thread,FALSE);});
    auto poll=hud->findChild<QObject*>("overlayPoll");REQUIRE(poll);
    auto find=[](QString name)->QQuickWindow*{
        for(auto w:QGuiApplication::allWindows())if(w->objectName()==name)return qobject_cast<QQuickWindow*>(w);
        return nullptr;
    };
    const auto main=reinterpret_cast<HWND>(win->winId());
    auto page=hud->property("page").value<QObject*>();REQUIRE(page);
    int frames=0;
    auto folder=QString("../evidence-design/playback-%1").arg(win->devicePixelRatio());
    QDir().mkpath(folder);
    for(int state=0;state<4;++state){
        if(state==2){
            desk.playerFullscreen();QTest::qWait(1300);
            REQUIRE(QMetaObject::invokeMethod(page,"toggleEmbed"));
            QTest::qWait(800);
        }else if(state%2){
            desk.playerFullscreen();QTest::qWait(1400);
        }
        if(attach)SetActiveWindow(state?pot:main);
        QTest::qWait(260);
        auto a=desk.videoArea();
        qInfo()<<"WATCH"<<state<<desk.embedding()<<a<<"local pot"<<(GetActiveWindow()==pot);
        REQUIRE(a["w"].toInt()&&a["full"].toBool()==bool(state%2));
        REQUIRE(a["embedded"].toBool()==(state<2));
        REQUIRE(hud->property("usable").toBool());
        poll->setProperty("running",false);
        const int w=a["w"].toInt(),h=a["h"].toInt();
        if(state%2){
            for(auto level:{.15,.80}){
                desk.configureInteraction("level",level);
                REQUIRE(QMetaObject::invokeMethod(hud,"openPanel",Q_ARG(QVariant,false)));
                QTest::qWait(300);
                auto knob=find("movieHandle"),panel=find("moviePanel");
                REQUIRE(knob&&panel&&panel->isVisible());
                const int origin=a["y"].toInt();
                for(auto part:{knob,panel}){
                    REQUIRE(part->y()>=origin+a["top"].toInt());
                    REQUIRE(part->y()+part->height()<=origin+h-a["bottom"].toInt());
                }
                REQUIRE(QMetaObject::invokeMethod(hud,"closePanel",Q_ARG(QVariant,true)));
            }
            qInfo()<<"Both extreme heights inside fullscreen safety insets";
        }
        QPoint at(a["x"].toInt(),a["y"].toInt());
        auto point=[&](int x,int y){return QMetaObject::invokeMethod(hud,"sample",Q_ARG(QVariant,x),Q_ARG(QVariant,y),Q_ARG(QVariant,false));};
        QImage background;
        RECT box{};
        auto playerFrame=[&]{
            if(!GetWindowRect(pot,&box)||win->devicePixelRatio()>=1.1)return;
            auto dc=GetDC(pot);auto mem=CreateCompatibleDC(dc);
            auto bmp=CreateCompatibleBitmap(dc,box.right-box.left,box.bottom-box.top);
            auto old=SelectObject(mem,bmp);
            if(PrintWindow(pot,mem,2))background=QImage::fromHBITMAP(bmp);
            SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(pot,dc);
        };
        playerFrame();
        auto capture=[&](int delay){
            QElapsedTimer t;t.start();
            do{
                QElapsedTimer frame;frame.start();
                QTest::qWait(12);
                if(win->devicePixelRatio()<1.1){
                    // Sample only the bound film. Do not capture the monitor
                    // or any unrelated application, even on the test desktop.
                    if(frames%3==1)playerFrame();
                    QImage image(960,540,QImage::Format_RGB32);image.fill(QColor(20,25,35));
                    QPainter painter(&image);
                    const double r=qMin(960./w,540./h);
                    painter.translate((960-r*w)/2,(540-r*h)/2);painter.scale(r,r);
                    painter.setClipRect(0,0,w,h);
                    painter.drawImage(QPoint(box.left,box.top)-at,background);
                    for(auto name:{"moviePaint","movieHandle","moviePanel"}){
                        auto wrap=find(name);
                        if(wrap&&wrap->isVisible())painter.drawImage(wrap->position()-at,wrap->grabWindow());
                    }
                    painter.resetTransform();painter.setClipping(false);
                    painter.setPen(Qt::white);painter.drawText(12,22,QStringList{"Embedded","Embedded fullscreen","Detached","Detached fullscreen"}[state]);
                    painter.end();
                    image.save(folder+QString("/%1.jpg").arg(frames++,5,10,QChar('0')),"JPG",87);
                }
                QTest::qWait(qMax(1,83-int(frame.elapsed())));
            }while(t.elapsed()<delay);
            QTest::qWait(28);
        };
        if(state==0){
            REQUIRE(QMetaObject::invokeMethod(hud,"clear",Q_ARG(QVariant,QVariant())));
            QTest::qWait(200);
            auto layers=[&](QString text,int author,bool emoji){
                emit desk.room.playbackMessage(text,QString("P%1").arg(author),emoji,QString::number(author),author==1);
            };
            for(int i=0;i<20;i++)layers(i%2?"这是一条较长的弹幕 · "+QString::number(i):QString::number(i),i+1,false);
            for(int i=1;i<=4;i++)layers("👏",i,true);
            // At the moment of sending: taking pictures takes long enough for tracks to come free.
            const int tracks=hud->property("tracks").toInt();
            auto shown=[&]{return hud->property("count").toInt();};
            auto queued=[&]{return hud->property("waiting").value<QJSValue>().property("length").toInt();};
            qInfo()<<"Burst"<<tracks<<shown()<<queued();
            REQUIRE(shown()==tracks+4);
            layers("👏",1,true);layers("👏",1,true);
            REQUIRE(shown()==tracks+6);
            REQUIRE(queued()==12);
            capture(140);
            // Lines only move from the queue to the picture, and nothing gets lost.
            qInfo()<<"Burst under way"<<shown()<<queued();
            REQUIRE(queued()<=12&&shown()+queued()==tracks+6+12);
            capture(1100);
            REQUIRE(QMetaObject::invokeMethod(hud,"clear",Q_ARG(QVariant,true)));
            QTest::qWait(190);
            for(int i=0;i<4;i++)layers(QStringList{"😂","🍅","👏","🍿"}[i],i+1,true);
            capture(1350);
            REQUIRE(hud->property("count").toInt()>=3);
            // Everybody throws: for looking at, and for the load it makes.
            for(int i=0;i<48;i++){layers(i%2?"🍅":"🍿",1+i%8,true);if(i%8==7)capture(180);}
            capture(1800);
            REQUIRE(QMetaObject::invokeMethod(hud,"clear",Q_ARG(QVariant,QVariant())));
            QTest::qWait(120);
        }
        // Cross the sensor faster than its dwell time.
        REQUIRE(point(40,h/2));QTest::qWait(35);REQUIRE(point(w/2,h/2));QTest::qWait(135);
        REQUIRE(!hud->property("opened").toBool()&&!hud->property("button").toBool());
        for(int side=0;side<2;++side)for(double v:{.26,.5,.70}){
            desk.configureInteraction("right",bool(side));desk.configureInteraction("level",v);
            qInfo()<<"Anchor"<<state<<side<<v<<hud->property("opened");
            const int x=side?w-40:40,y=qRound(h*v);
            REQUIRE(point(w/2,h/2));QTest::qWait(30);
            REQUIRE(point(x,y));QTest::qWait(180);
            REQUIRE(!hud->property("opened").toBool());
            REQUIRE(QTest::qWaitFor([&]{return find("movieHandle")&&find("movieHandle")->isVisible();},250));
            auto knob=find("movieHandle");
            REQUIRE((GetWindowLongPtrW(HWND(knob->winId()),GWL_EXSTYLE)&WS_EX_NOACTIVATE)!=0);
            if(v!=.5)QTest::mouseClick(knob,Qt::LeftButton,{},QPoint(20,20));
            capture(v==.5?620:240);
            auto panel=find("moviePanel");REQUIRE(QTest::qWaitFor([&]{return panel&&panel->isVisible();},400));
            REQUIRE(hud->property("opened").toBool());
            REQUIRE(panel->x()>=at.x()&&panel->x()+panel->width()<=at.x()+w);
            REQUIRE(panel->y()>=at.y()+a["top"].toInt());
            REQUIRE(panel->y()+panel->height()<=at.y()+h-a["bottom"].toInt());
            if(!side&&v==.5&&state==0){
                auto before=desk.room.messages().size();
                REQUIRE(QMetaObject::invokeMethod(panel,"key",Q_ARG(QVariant,1)));
                capture(350);
                REQUIRE(QMetaObject::invokeMethod(panel,"key",Q_ARG(QVariant,1)));
                capture(380);REQUIRE(hud->property("opened").toBool());
                REQUIRE(QMetaObject::invokeMethod(panel,"change",Q_ARG(QVariant,1)));capture(480);
                REQUIRE(QMetaObject::invokeMethod(panel,"change",Q_ARG(QVariant,2)));capture(460);
                REQUIRE(QMetaObject::invokeMethod(panel,"change",Q_ARG(QVariant,0)));capture(300);
                auto input=panel->findChild<QQuickItem*>("panelInput");REQUIRE(input);
                QTest::mouseClick(panel,Qt::LeftButton,{},input->mapToScene(QPointF(50,16)).toPoint());
                QTest::qWait(180);
                qInfo()<<"Panel input focus"<<panel->isActive()<<input->hasActiveFocus()<<panel->property("editing");
                REQUIRE(input->hasActiveFocus()&&panel->property("editing").toBool());
                REQUIRE(input->setProperty("text","HUD message"));
                QTest::keyClick(panel,Qt::Key_Return);
                QTest::keyClick(panel,Qt::Key_Return);
                capture(650);
                qInfo()<<"Panel send"<<before<<desk.room.messages().size()<<hud->property("opened")<<panel->property("draft");
                REQUIRE(desk.room.messages().size()==before+1&&!hud->property("opened").toBool());
                REQUIRE(!desk.embedding()["fullscreen"].toBool());
                qInfo()<<"Panel subpages, repeat emoji and double Enter OK";
            }
            REQUIRE(QMetaObject::invokeMethod(hud,"closePanel",Q_ARG(QVariant,false)));
            capture(140);QTest::qWait(410);
        }
        REQUIRE(point(w-40,qRound(h*.7)));QTest::qWait(210);
        REQUIRE(QTest::qWaitFor([&]{return find("movieHandle")&&find("movieHandle")->isVisible();},250));
        auto knob=find("movieHandle");
        QTest::mousePress(knob,Qt::LeftButton,{},QPoint(20,20));
        QTest::mouseMove(knob,QPoint(20-w/2-8,20-qRound(.2*h)));capture(200);
        QTest::mouseRelease(knob,Qt::LeftButton,{},QPoint(20,20));capture(280);
        qInfo()<<"Drag"<<state<<desk.interaction()["right"]<<desk.interaction()["level"];
        REQUIRE(!desk.interaction()["right"].toBool()&&!hud->property("opened").toBool());
        REQUIRE(qAbs(desk.interaction()["level"].toDouble()-.5)<.01);
        poll->setProperty("running",true);
    }
    PostMessageW(pot,WM_COMMAND,10013,0);QTest::qWait(1400);
    if(attach)SetActiveWindow(main);
    REQUIRE(QMetaObject::invokeMethod(page,"toggleEmbed"));QTest::qWait(1100);
    qInfo()<<"Re-embed"<<desk.embedding()<<page->property("embedded");
    qInfo()<<"OVERLAY 24 anchors + drag OK, frames"<<frames;
    REQUIRE(desk.embedding()["shown"].toBool());
    REQUIRE(QMetaObject::invokeMethod(page,"setPanel",Q_ARG(QVariant,QString("talk"))));
    QTest::qWait(850);
    auto findItem=[&](QString name)->QQuickItem*{
        std::function<QQuickItem*(QQuickItem*)> scan=[&](QQuickItem *v)->QQuickItem*{
            if(!v->isVisible())return nullptr;
            if(v->objectName()==name)return v;
            for(auto i:v->childItems())if(auto r=scan(i))return r;
            return nullptr;
        };
        return scan(win->contentItem());
    };
    auto entry=findItem("movieMessage");
    REQUIRE(entry);
    auto script=[](QObject *obj,const QString &code){
        QQmlExpression e(qmlContext(obj),obj,code);
        auto result=e.evaluate();
        if(e.hasError())qWarning()<<e.error();
        return result;
    };
    auto feed=script(entry,"box.feed").value<QObject*>();REQUIRE(feed);
    auto root=feed->findChild<QQuickItem*>("lineActions");REQUIRE(root);
    auto bubble=findItem("messageBubble");REQUIRE(bubble);
    const auto clip=desk.videoArea();
    auto stillShowing=[&](){
        QTest::qWait(320);
        auto a=desk.videoArea();
        return desk.embedding()["shown"].toBool()&&a["w"].toInt()>0&&a["w"]==clip["w"];
    };
    QTest::mouseClick(win,Qt::RightButton,{},bubble->mapToScene(QPointF(bubble->width()/2,12)).toPoint());
    REQUIRE(stillShowing()&&script(root,"menu.item.visible").toBool());
    script(root,"menu.item.close()");
    script(entry,"ordinary.need().present(box.width,box.feed.height)");
    REQUIRE(stillShowing()&&script(entry,"ordinary.item.visible").toBool());
    script(entry,"ordinary.item.close();box.showHistory()");
    REQUIRE(stillShowing()&&script(root,"search.visible").toBool());
    auto query=findItem("historyQuery");REQUIRE(query);
    script(query,"filters.need().type=1;filters.item.present(search.width/2,68)");
    REQUIRE(stillShowing()&&script(query,"filters.item.visible").toBool());
    qInfo()<<"Embedded popup crop stable"<<clip["w"]<<clip["h"]<<"chat width"<<feed->property("width");
    script(root,"search.reset()");
    REQUIRE(QMetaObject::invokeMethod(page,"setPanel",Q_ARG(QVariant,QString())));
    QTest::qWait(800);
    auto original=win->geometry();
    for(auto screen:QGuiApplication::screens()){
        auto available=screen->availableGeometry();
        if(screen!=win->screen()){
            win->setGeometry(QRect(available.topLeft()+QPoint(25,25),QSize(950,630).boundedTo(available.size())));
            QTest::qWait(1300);
        }
        auto a=desk.videoArea();
        qInfo()<<"Display"<<available<<"scale"<<win->devicePixelRatio()<<"HUD"<<a;
        REQUIRE(win->screen()==screen&&a["w"].toInt()>0);
        REQUIRE(QMetaObject::invokeMethod(hud,"openPanel",Q_ARG(QVariant,false)));
        QTest::qWait(360);
        auto knob=find("movieHandle");
        REQUIRE(knob&&knob->isVisible());
        REQUIRE(qAbs(knob->x()+20-a["x"].toInt()-40)<=2);
        REQUIRE(qAbs(knob->y()+20-a["y"].toInt()-a["h"].toInt()/2)<=2);
        REQUIRE(QMetaObject::invokeMethod(hud,"closePanel",Q_ARG(QVariant,true)));
    }
    win->setGeometry(original);
    QTest::qWait(1300);
    return 0;

}

// The compact fixture below tests native operations. Exercise the real shell
// separately so its page translation and sync strip participate in layout.
static int mainPageSwitches(HWND h,DWORD pid,const QFileInfo &video){
    QTemporaryDir home;REQUIRE(home.isValid());
    Desktop desk(home.path());
    for(auto key:{"sync/discover","notify/movie","notify/voice","notify/popup"})desk.preference(key,false);
    QQmlApplicationEngine engine;
    auto ctx=engine.rootContext();
    ctx->setContextProperty("desk",&desk);
    ctx->setContextProperty("screening",&desk.room);
    ctx->setContextProperty("voice",&desk.voice);
    ctx->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));REQUIRE(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());REQUIRE(win);
    desk.shell(win);win->setGeometry(60,50,1180,810);win->show();
    if(qEnvironmentVariableIsSet("CINESYNC_SOLO_TEST")){
        REQUIRE(SoloChecks::run(desk,win,h,video)==0);
    }
    desk.room.host("Test","127.0.0.1",0);
    REQUIRE(QTest::qWaitFor([&]{return desk.room.online();},2500));
    REQUIRE(!desk.solo()["ready"].toBool());
    DWORD owner=0;GetWindowThreadProcessId(h,&owner);REQUIRE(owner==pid);
    desk.room.opened(desk.room.beginOpen(),{{"path",video.absoluteFilePath()},{"bytes",video.size()}},quintptr(h),false);
    desk.preference("embedPlayer",true);
    auto cleanup=qScopeGuard([&]{desk.preference("embedPlayer",false);desk.releasePlayer();});
    auto pages=win->findChild<QQuickItem*>("pageContent");
    auto picture=win->findChild<QQuickItem*>("embedPicture");
    REQUIRE(pages&&picture);
    auto nativeCrop=[&]{
        RECT window{},clip{};
        if(!IsWindowVisible(h)||!GetWindowRect(h,&window)||GetWindowRgnBox(h,&clip)!=SIMPLEREGION)return QRect();
        return QRect(window.left+clip.left,window.top+clip.top,clip.right-clip.left,clip.bottom-clip.top);
    };
    REQUIRE(QTest::qWaitFor([&]{return desk.embedding()["shown"].toBool()&&picture->isVisible();},2400));
    QTest::qWait(350);
    if(qEnvironmentVariableIsSet("CINESYNC_SOLO_TEST")){
        SetActiveWindow(reinterpret_cast<HWND>(win->winId()));
        QTest::qWait(250);
        qInfo()<<"Foreground"<<bool(GetForegroundWindow())<<"local active"<<bool(GetActiveWindow())<<"main"<<(GetActiveWindow()==reinterpret_cast<HWND>(win->winId()));
        auto layer=win->findChild<QObject*>("videoChatOverlay");
        qInfo()<<"Native interaction test"<<desk.room.timeline()<<desk.room.interactionReady()<<bool(layer)<<desk.videoArea();
        REQUIRE(QTest::qWaitFor([&]{return win->findChild<QObject*>("videoChatOverlay")!=nullptr;},2800));
        auto hud=win->findChild<QObject*>("videoChatOverlay");
        qInfo()<<"Video area and readiness"<<desk.videoArea()<<hud->property("usable");
        if(desk.room.timeline()["playing"].toBool())desk.room.toggle();
        REQUIRE(QTest::qWaitFor([&]{return desk.room.timeline()["ready"].toBool()&&!desk.room.timeline()["playing"].toBool();},2300));
        REQUIRE(desk.room.sendLine("local fixture"));
        REQUIRE(QTest::qWaitFor([&]{return desk.room.messages().size()==1;},2000));
        REQUIRE(hud->property("usable").toBool());
        REQUIRE(QTest::qWaitFor([&]{return hud->property("count").toInt()==1;},1200));
        if(hud->property("usable").toBool()){
            for(int i=0;i<3;++i){REQUIRE(desk.room.interact("👏"));QTest::qWait(100);}
            REQUIRE(QTest::qWaitFor([&]{return hud->property("count").toInt()==4;},1200));
            QTest::qWait(300);
            REQUIRE(!desk.room.timeline()["playing"].toBool());
            qInfo()<<"Paused: one scrolling message and three independent emoji"<<hud->property("count");
            // 🍅 and 🍿 count as one, however many there are, also while the film is paused.
            const auto effects=hud->findChild<QObject*>("movieEffects");
            REQUIRE(effects&&effects->property("ready").toBool());
            REQUIRE(desk.room.interact("🍿"));QTest::qWait(100);REQUIRE(desk.room.interact("🍅"));
            REQUIRE(QTest::qWaitFor([&]{return effects->property("busy").toBool()&&hud->property("count").toInt()==5;},1200));
            QTest::qWait(700);
            for(auto top:QGuiApplication::topLevelWindows()){
                auto item=qobject_cast<QQuickWindow*>(top);
                if(item&&item->isVisible()&&item->flags().testFlag(Qt::WindowTransparentForInput)){
                    REQUIRE(item->flags().testFlag(Qt::WindowDoesNotAcceptFocus));
                    item->grabWindow().save("interaction-"+QString::number(win->devicePixelRatio())+".png");
                    qInfo()<<"Overlay click-through, focus and size"<<item->geometry();
                }
            }
        }
        desk.room.toggle();
        REQUIRE(QTest::qWaitFor([&]{return desk.room.timeline()["playing"].toBool();},2300));
        REQUIRE(hud->property("count").toInt()>=1);
        if(qEnvironmentVariableIsSet("CINESYNC_HUD_RUN"))REQUIRE(checkHud(desk,win,h,hud)==0);
        const auto historyCount=desk.room.messages().size();
        auto sampleCpu=[&](QString tag){
            auto seconds=[]{
                FILETIME a,b,c,d;
                GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);
                auto t=[](FILETIME v){return (v.dwHighDateTime*4294967296.+v.dwLowDateTime)/1e7;};
                return t(c)+t(d);
            };
            QTest::qWait(700);
            const double begin=seconds();QElapsedTimer elapsed;elapsed.start();
            QTest::qWait(4000);
            PROCESS_MEMORY_COUNTERS used{};
            GetProcessMemoryInfo(GetCurrentProcess(),&used,sizeof used);
            qInfo()<<"Bench"<<tag<<"single core %"<<100000.*(seconds()-begin)/elapsed.elapsed()<<"working set MiB"<<used.WorkingSetSize/1048576.;
        };
        if(qEnvironmentVariableIsSet("CINESYNC_HUD_RUN"))sampleCpu("idle on");
        desk.configureInteraction("danmaku",false);desk.configureInteraction("emoji",false);
        if(qEnvironmentVariableIsSet("CINESYNC_HUD_RUN"))sampleCpu("idle off");
        REQUIRE(QTest::qWaitFor([&]{return !win->findChild<QObject*>("videoChatOverlay");},1600));
        REQUIRE(desk.room.messages().size()==historyCount);
        desk.configureInteraction("danmaku",true);desk.configureInteraction("emoji",true);
        QTest::qWait(240);
    }
    const auto crop=nativeCrop();
    const auto pos=picture->mapToScene(QPointF());
    REQUIRE(!crop.isEmpty());
    auto trace=[&](int i,int j){
        RECT r{},box{};
        GetWindowRect(h,&r);
        const auto shape=GetWindowRgnBox(h,&box);
        const auto scale=win->devicePixelRatio();
        const auto at=picture->mapToScene(QPointF());
        POINT point{qRound(at.x()*scale),qRound(at.y()*scale)};
        ClientToScreen(reinterpret_cast<HWND>(win->winId()),&point);
        const QRect want(point.x,point.y,qRound(picture->width()*scale),qRound(picture->height()*scale));
        qInfo()<<"Main.qml sample"<<i<<j<<"DPR"<<scale<<"desktop"<<win->screen()->availableGeometry()
               <<"window"<<win->geometry()<<"scene"<<at<<picture->size()<<"expected"<<want
               <<"native"<<nativeCrop()<<"frame"<<QRect(r.left,r.top,r.right-r.left,r.bottom-r.top)
               <<"region"<<shape<<box.left<<box.top<<box.right<<box.bottom
               <<"same handle"<<(desk.room.activePlayer().window==quintptr(h))<<"shown"<<desk.embedding()["shown"];
    };
    trace(-1,-1);
    auto open=[&](int n){return QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,QVariant(n)));};
    for(int i=0;i<4;++i){
        REQUIRE(open(4));
        QTest::qWait(i%2?50:260);
        RECT clip{};
        REQUIRE(IsWindowVisible(h)&&GetWindowRgnBox(h,&clip)==NULLREGION&&!picture->isVisible());
        REQUIRE(open(2));
        REQUIRE(QTest::qWaitFor([&]{return desk.embedding()["shown"].toBool();},1000));
        for(int j=0;j<16;++j){
            const auto sample=nativeCrop();
            const bool same=desk.room.activePlayer().window==quintptr(h);
            if(j==0||sample!=crop||!same)trace(i,j);
            REQUIRE(pages->opacity()==1&&picture->mapToScene(QPointF())==pos);
            REQUIRE(sample==crop&&same);
            QTest::qWait(15);
        }
    }
    qInfo()<<"Main.qml: 4 animated home / movie returns, stable origin, opacity and native crop at DPR"<<win->devicePixelRatio();
    // Run the actual channel button and the CineSync title-bar command.
    // Fullscreen of the external player is a separate test below.
    auto frameSize=[&]{
        RECT r{};
        if(!GetWindowRect(h,&r))return QSize();
        return QSize(r.right-r.left,r.bottom-r.top);
    };
    auto expected=[&]{
        const auto at=picture->mapToScene(QPointF());
        const auto scale=win->devicePixelRatio();
        POINT p{qRound(at.x()*scale),qRound(at.y()*scale)};
        ClientToScreen(reinterpret_cast<HWND>(win->winId()),&p);
        return QRect(p.x,p.y,qRound(picture->width()*scale),qRound(picture->height()*scale));
    };
    const auto frame=frameSize();
    REQUIRE(frame.isValid()&&nativeCrop()==expected());
    auto settles=[&]{
        return QTest::qWaitFor([&]{
            return !win->property("viewChanging").toBool()&&!win->property("channelSliding").toBool()
                &&desk.room.activePlayer().window==quintptr(h)&&desk.embedding()["shown"].toBool()
                &&!desk.embedding()["fullscreen"].toBool()&&frameSize()==frame&&nativeCrop()==expected();
        },1400);
    };
    for(int step=0;step<6;++step){
        const bool maximize=step==2||step==5;
        const bool prior=win->property("channelsShown").toBool();
        REQUIRE(QMetaObject::invokeMethod(win,maximize?"maximize":"toggleChannels"));
        QElapsedTimer elapsed;elapsed.start();
        bool slid=false;
        do{
            QTest::qWait(8);
            slid|=win->property("channelSliding").toBool();
            REQUIRE(desk.room.activePlayer().window==quintptr(h));
            REQUIRE(frameSize()==frame&&IsWindowVisible(h));
        }while(elapsed.elapsed()<300);
        REQUIRE(settles());
        REQUIRE((win->visibility()==QWindow::Maximized)==(step>=2&&step<=4));
        if(maximize)REQUIRE(!slid);
        else{
            REQUIRE(prior!=win->property("channelsShown").toBool());
            REQUIRE(slid||win->property("motionReduced").toBool());
        }
        trace(4,step);
    }
    REQUIRE(nativeCrop()==crop);
    for(int n:{1,0,2,0}){
        REQUIRE(QMetaObject::invokeMethod(win,"setView",Q_ARG(QVariant,QVariant(n))));
        QTest::qWait(280);
        REQUIRE(win->property("compact").toBool()==(n==1));
        REQUIRE(win->property("theaterOnly").toBool()==(n==2));
        if(n==1){
            RECT clip{};
            REQUIRE(IsWindowVisible(h)&&GetWindowRgnBox(h,&clip)==NULLREGION&&!desk.embedding()["shown"].toBool());
        }else REQUIRE(settles());
    }
    REQUIRE(nativeCrop()==crop);
    qInfo()<<"Main.qml: channel slides, app maximize/restore, compact, full and theater kept the native frame at DPR"<<win->devicePixelRatio();
    // Reproduce Windows' interactive size loop without moving the user's
    // cursor. Keep the child live and at one resolution until the release.
    auto bounds=[](HWND handle){
        RECT r{};
        if(!handle||!IsWindowVisible(handle)||!GetWindowRect(handle,&r))return QRect();
        return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);
    };
    HWND videoWindow=GetWindow(h,GW_CHILD);
    while(videoWindow&&bounds(videoWindow)!=crop)videoWindow=GetWindow(videoWindow,GW_HWNDNEXT);
    REQUIRE(videoWindow);
    const auto main=reinterpret_cast<HWND>(win->winId());
    const QRect original=win->geometry();
    // All four edges and all four corners, including a direction reversal
    // and both crossings of the automatic channel folding breakpoint.
    const QList<QMargins> motions{
        {-130,0,0,0},{0,-80,0,0},{0,0,210,0},{0,0,0,72},
        {-140,-88,0,0},{0,-80,190,0},{-120,0,0,82},{0,0,220,85}
    };
    int steps=0;
    for(const auto &m:motions){
        REQUIRE(settles());
        const auto startSize=bounds(videoWindow).size();
        SendMessageW(main,WM_ENTERSIZEMOVE,0,0);
        for(int i=1;i<=16;++i){
            const auto progress=(i<=12?i:24-i)/12.0;
            win->setGeometry(original.marginsAdded(m*progress));
            QTest::qWait(16);
            const auto child=bounds(videoWindow);
            REQUIRE(frameSize()==frame&&child.size()==startSize);
            const auto visible=nativeCrop();
            REQUIRE(!visible.isEmpty()&&child.contains(visible));
            REQUIRE(desk.room.activePlayer().window==quintptr(h)&&desk.embedding()["shown"].toBool());
            ++steps;
        }
        SendMessageW(main,WM_EXITSIZEMOVE,0,0);
        // A shrink already has a matching crop before the queued resize
        // reaches the child. Check both, including the released child.
        REQUIRE(QTest::qWaitFor([&]{return bounds(videoWindow)==expected()&&nativeCrop()==expected();},1000));
        REQUIRE(settles());
        qInfo()<<"Main.qml size loop"<<m<<"released to"<<win->geometry()<<"child"<<bounds(videoWindow);
        win->setGeometry(original);
        QTest::qWait(100);
        REQUIRE(settles()&&bounds(videoWindow)==crop);
    }
    qInfo()<<"Main.qml: 8 edge/corner resizing loops,"<<steps<<"steps with stable live video size, aligned on release at DPR"<<win->devicePixelRatio();
    return 0;
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setProperty("offlineArtwork",true);
    app.setProperty("offlineCaptions",true);
    const auto a=app.arguments();
    REQUIRE(a.size()==5&&a[1]=="--demo"&&app.platformName()=="windows");
    wchar_t name[180]={};DWORD n=0;
    REQUIRE(GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,name,sizeof(name),&n));
    const auto isolated=qEnvironmentVariable("AB_OWN_DESKTOP");
    REQUIRE(isolated.startsWith("CineLocalCompare")&&QString::fromWCharArray(name)==isolated);
    auto h=reinterpret_cast<HWND>(a[2].toULongLong());
    DWORD pid=0;GetWindowThreadProcessId(h,&pid);
    REQUIRE(pid&&pid==a[3].toUInt()&&GetClassNameW(h,name,180)&&QString::fromWCharArray(name).startsWith("PotPlayer"));
    QFileInfo video(a[4]);REQUIRE(video.isFile()&&video.fileName()=="abtest.mp4");
    DialogLabels labels;app.installTranslator(&labels);setupDialogs(app);
    REQUIRE(mainPageSwitches(h,pid,video)==0);
    QTemporaryDir t;REQUIRE(t.isValid());
    Desktop desk(t.path());
    // We have two fixtures on the same desktop. Otherwise closing the first
    // lets discovery bind the second before the released state can be read.
    desk.room.discoverPlayers=false;
    QQmlApplicationEngine e;
    e.rootContext()->setContextProperty("desk",&desk);
    e.rootContext()->setContextProperty("screening",&desk.room);
    e.rootContext()->setContextProperty("voice",&desk.voice);
    e.rootContext()->setContextProperty("webPlayer",&desk.web);
    e.loadData(R"(
import QtQuick
import QtQuick.Controls.Basic
import "qrc:/ui" as B
ApplicationWindow {
    width:800;height:530;visible:true
    id:win
    property string nickname:"test"
    property int mode:2
    property bool settingsShown:false
    property bool compact:false
    property bool previewChat:false
    property bool theater:false
    property real roomTime:0
    property bool showRoomUi:false
    Loader {anchors.fill:parent;active:win.showRoomUi;source:"qrc:/Screening.qml";onLoaded:item.shell=win}
    property var room:screening.info
    property var talk:voice.info
    property var railCore:[2]
    property var providers:[]
    property var entryPages:[]
    property bool hasVoice:false
    property bool channelsFolded:true
    function railName(page){return "同步观影"}
    B.NavRail {shell:win;width:78;height:parent.height;visible:win.showRoomUi}
    property alias pop:popup.visible
    Popup {id:popup; x:105;y:85;width:250;height:110}
})");
    REQUIRE(!e.rootObjects().isEmpty());
    auto w=qobject_cast<QQuickWindow*>(e.rootObjects().first());REQUIRE(w);
    desk.shell(w);w->setGeometry(60,50,800,530);w->show();
    qInfo()<<"Windows screens"<<app.screens().size()<<"DPR"<<w->devicePixelRatio();
    for(auto key:{Qt::Key_Return,Qt::Key_Escape}){
        QDialog dialog;
        auto l=new QVBoxLayout(&dialog);
        auto b=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        l->addWidget(b);
        QObject::connect(b,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        QObject::connect(b,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        dialog.show();QTest::qWait(260);
        REQUIRE(dialog.windowFlags().testFlag(Qt::FramelessWindowHint));
        REQUIRE(b->button(QDialogButtonBox::Ok)->text()=="确定"&&b->button(QDialogButtonBox::Cancel)->text()=="取消");
        auto header=dialog.findChild<QWidget*>("dialogHeading");
        REQUIRE(header&&header->isVisible());
        MoveProbe probe;probe.target=reinterpret_cast<HWND>(dialog.winId());
        app.installNativeEventFilter(&probe);
        QTest::mouseClick(header,Qt::LeftButton,Qt::NoModifier,QPoint(20,15));
        const bool nativeDrag=QTest::qWaitFor([&]{return probe.started;},750);
        app.removeNativeEventFilter(&probe);
        REQUIRE(nativeDrag);
        QTest::keyClick(&dialog,key);
        REQUIRE(!dialog.isVisible()&&dialog.result()==(key==Qt::Key_Return?1:0));
    }
    qInfo()<<"dialog native move, keys and labels OK";
    desk.room.host("Test","127.0.0.1",0);
    REQUIRE(QTest::qWaitFor([&]{return desk.room.online();},2200));
    // Load Screening before opening the fixture: the first read of
    // desk.embedding must be false for this regression test to be useful.
    w->setProperty("showRoomUi",true);
    auto toggle=w->findChild<QQuickItem*>("embedToggle");
    auto picture=w->findChild<QQuickItem*>("embedPicture");
    REQUIRE(toggle&&picture&&!desk.embedding()["available"].toBool());
    desk.room.opened(desk.room.beginOpen(),{{"path",video.absoluteFilePath()},{"bytes",video.size()}},quintptr(h),false);
    QTest::qWait(300);
    auto rect=[&]{RECT r={};GetWindowRect(h,&r);return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);};
    ShowWindowAsync(h,SW_RESTORE);QTest::qWait(280);
    const auto start=rect();const auto style=GetWindowLongPtrW(h,GWL_STYLE);
    auto guard=qScopeGuard([&]{desk.releasePlayer();});
    auto clickToggle=[&]{
        QTest::mouseClick(w,Qt::LeftButton,Qt::NoModifier,toggle->mapToScene(toggle->boundingRect().center()).toPoint());
    };
    clickToggle();
    auto visiblePicture=[&]{
        RECT clip{};
        if(GetWindowRgnBox(h,&clip)!=SIMPLEREGION)return QRect();
        const auto frame=rect();
        QRect visible(frame.x()+clip.left,frame.y()+clip.top,clip.right-clip.left,clip.bottom-clip.top);
        if(visible==frame)return QRect();
        for(auto child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            RECT r{};
            if(!IsWindowVisible(child)||!GetWindowRect(child,&r))continue;
            if(QRect(r.left,r.top,r.right-r.left,r.bottom-r.top)==visible)return visible;
        }
        return QRect();
    };
    auto docked=[&]{
        auto point=picture->mapToScene(QPointF());
        const auto scale=w->devicePixelRatio();
        POINT at{qRound(point.x()*scale),qRound(point.y()*scale)};
        ClientToScreen(reinterpret_cast<HWND>(w->winId()),&at);
        return picture->isVisible()&&desk.embedding()["shown"].toBool()&&IsWindowVisible(h)
            &&visiblePicture()==QRect(at.x,at.y,qRound(picture->width()*scale),qRound(picture->height()*scale));
    };
    REQUIRE(QTest::qWaitFor(docked,2400));
    std::function<QQuickItem*(QQuickItem*,QString)> entry=[&](QQuickItem* root,QString key)->QQuickItem*{
        if(root->objectName()==key)return root;
        for(auto item:root->childItems())if(auto found=entry(item,key))return found;
        return nullptr;
    };
    auto hover=[&](QString key,QString name){
        auto item=entry(w->contentItem(),key);
        auto popup=w->findChild<QObject*>(name);
        if(!item||!popup)return false;
        QTest::mouseMove(w,item->mapToScene(item->boundingRect().center()).toPoint());
        if(!QTest::qWaitFor([&]{return popup->property("visible").toBool();},1100))return false;
        auto body=popup->property("contentItem").value<QQuickItem*>();
        if(!body||!body->window()||body->window()==w)return false;
        for(int i=0;i<10;++i){QTest::qWait(32);if(!docked()||!popup->property("visible").toBool())return false;}
        // Move across the rail gap onto the native preview, then leave.
        auto window=body->window();
        const auto inside=body->mapToScene(QPointF(55,16)).toPoint();
        QTest::mouseMove(w,QPoint(310,470));
        QTest::mouseMove(window,inside);
        QTest::qWait(440);
        if(!docked()||!popup->property("visible").toBool())return false;
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(window,&leave);
        QTest::mouseMove(w,QPoint(340,470));
        return QTest::qWaitFor([&]{return !popup->property("visible").toBool();},1100)&&docked();
    };
    REQUIRE(hover("movieTab","connectionCard"));
    REQUIRE(hover("seatsTab","roomPreview"));
    REQUIRE(hover("chatTab","roomPreview"));
    REQUIRE(hover("timeTab","roomPreview"));
    qInfo()<<"both hover rails over native video OK";
    const auto frameBefore=rect();
    const auto pictureBefore=picture->size();
    auto masked=[&]{
        RECT clip{};
        const auto center=frameBefore.center();
        HWND hit=WindowFromPoint(POINT{center.x(),center.y()});
        return IsWindowVisible(h)&&GetWindowRgnBox(h,&clip)==NULLREGION&&IsRectEmpty(&clip)
            &&(!hit||GetAncestor(hit,GA_ROOT)!=h)&&!desk.embedding()["shown"].toBool();
    };
    auto player=[&](int command,int param=0){
        DWORD owner=0;DWORD_PTR result=0;
        GetWindowThreadProcessId(h,&owner);
        return owner==pid&&SendMessageTimeoutW(h,WM_USER,command,param,SMTO_ABORTIFHUNG,650,&result)
                ?int(result):-1;
    };
    for(int n=0;n<100;++n){
        const int state=n<50?2:1;
        if(n==0||n==50){
            REQUIRE(player(0x5007,state)>=0);
            REQUIRE(QTest::qWaitFor([&]{return player(0x5006)==state;},1200));
        }
        w->setProperty("mode",3);
        REQUIRE(masked());
        if(n%10==0){QTest::qWait(130);REQUIRE(masked());}
        REQUIRE(desk.embedding()["active"].toBool());
        w->setProperty("mode",2);
        REQUIRE(QTest::qWaitFor(docked,1100));
        REQUIRE(desk.room.activePlayer().window==quintptr(h)&&rect()==frameBefore);
        REQUIRE(player(0x5006)==state);
    }
    qInfo()<<"100 page cycles (50 playing, 50 paused), mapped and masked off-page, no hit or frame movement, aligned on return at DPR"<<w->devicePixelRatio();
    w->setProperty("settingsShown",true);
    REQUIRE(masked());
    w->resize(850,555);QTest::qWait(180);
    REQUIRE(masked());
    w->setProperty("settingsShown",false);
    REQUIRE(QTest::qWaitFor(docked,1800));
    // A resize updates the window first and the QML layout on the next frame.
    // Wait for the old size as well as alignment, or both rectangles can
    // still match the enlarged layout when we click the right-hand toggle.
    w->resize(800,530);
    REQUIRE(QTest::qWaitFor([&]{return picture->size()==pictureBefore&&rect()==frameBefore&&docked();},1800));
    REQUIRE(w->contentItem()->contains(toggle->mapToScene(toggle->boundingRect().center())));
    clickToggle();
    REQUIRE(QTest::qWaitFor([&]{return !desk.embedding()["active"].toBool()&&rect()==start;},1600));
    w->setProperty("showRoomUi",false);
    qInfo()<<"Screening first click after opening media, hide, resume, detach OK";
    auto aligns=[&](int offset=0){
        auto ratio=w->devicePixelRatio();
        POINT at{qRound((64+offset)*ratio),qRound(54*ratio)};
        ClientToScreen(reinterpret_cast<HWND>(w->winId()),&at);
        const QRect want(at.x,at.y,qRound((w->width()-128-offset)*ratio),qRound(320*ratio));
        const bool ok=QTest::qWaitFor([&]{return IsWindowVisible(h)&&visiblePicture()==want;},1600);
        if(!ok){
            RECT clip{};auto type=GetWindowRgnBox(h,&clip);
            qWarning()<<"actual"<<rect()<<"want"<<want<<desk.embedding()<<type<<clip.left<<clip.top<<clip.right<<clip.bottom;
            for(auto child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
                RECT r{};if(!IsWindowVisible(child)||!GetWindowRect(child,&r))continue;
                qWarning()<<"child"<<QRect(r.left,r.top,r.right-r.left,r.bottom-r.top)<<Qt::hex<<GetWindowLongPtrW(child,GWL_STYLE);
            }
        }
        return ok;
    };
    desk.embedPlayer(64,54,w->width()-128,320);REQUIRE(aligns());
    // A resize of the outer skin during a rail animation clears PotPlayer's
    // clipping region. Only the child and the visible region should change.
    const auto outer=rect();
    for(int offset:{32,96,168,220,170,95,18,0}){
        desk.embedPlayer(64+offset,54,w->width()-128-offset,320);
        REQUIRE(aligns(offset));
        REQUIRE(rect()==outer&&desk.embedding()["shown"].toBool());
    }
    qInfo()<<"Channel slide: stable frame, clip and video aligned at DPR"<<w->devicePixelRatio();
    w->setPosition(110,90);REQUIRE(aligns());
    w->resize(736,478);desk.embedPlayer(64,54,w->width()-128,320);REQUIRE(aligns());
    w->showMinimized();REQUIRE(QTest::qWaitFor([&]{return !IsWindowVisible(h);},1500));
    w->showNormal();REQUIRE(aligns());
    w->setProperty("pop",true);REQUIRE(QTest::qWaitFor([&]{return !IsWindowVisible(h);},1500));
    w->setProperty("pop",false);REQUIRE(aligns());
    qInfo()<<"position, resize, minimize and popup OK";
    desk.playerFullscreen();QTest::qWait(1350);
    REQUIRE(desk.embedding()["fullscreen"].toBool());
    desk.playerFullscreen();QTest::qWait(1350);REQUIRE(aligns());
    desk.releasePlayer();QTest::qWait(350);
    qInfo()<<"restore"<<start<<rect();
    REQUIRE(start==rect()&&GetWindowLongPtrW(h,GWL_STYLE)==style);
    qInfo()<<"fullscreen and placement restored OK";
    if(w->devicePixelRatio()>1.2){
        w->setProperty("showRoomUi",true);
        toggle=w->findChild<QQuickItem*>("embedToggle");
        picture=w->findChild<QQuickItem*>("embedPicture");
        REQUIRE(toggle&&picture);
        clickToggle();REQUIRE(QTest::qWaitFor(docked,2400));
        // Each scale gets fresh disposable synthetic players.
        DWORD owner=0;GetWindowThreadProcessId(h,&owner);
        auto close=w->findChild<QQuickItem*>("closeEmbeddedPlayer");
        REQUIRE(owner==pid&&close&&close->isVisible());
        QTest::mouseClick(w,Qt::LeftButton,Qt::NoModifier,close->mapToScene(close->boundingRect().center()).toPoint());
        auto gone=QTest::qWaitFor([&]{return !IsWindow(h)&&!desk.embedding()["available"].toBool()
                                             &&!desk.embedding()["active"].toBool();},5500);
        qInfo()<<"after close"<<IsWindow(h)<<IsWindowVisible(h)<<IsIconic(h)<<desk.embedding();
        REQUIRE(gone&&desk.setting("embedPlayer"));
        qInfo()<<"player closed, window and handle released OK";
        desk.releasePlayer();
        w->setProperty("showRoomUi",false);
        QTest::qWait(100);
        w->setProperty("showRoomUi",true);
        toggle=w->findChild<QQuickItem*>("embedToggle");
        picture=w->findChild<QQuickItem*>("embedPicture");
        REQUIRE(toggle&&picture);
        desk.room.discoverPlayers=true;
        REQUIRE(QTest::qWaitFor([&]{
            auto next=desk.room.activePlayer().window;
            return next&&next!=quintptr(h)&&desk.embedding()["available"].toBool();
        },4000));
        if(const auto peer=qEnvironmentVariable("CINESYNC_TEST_PEER_PID").toUInt()){
            h=reinterpret_cast<HWND>(desk.room.activePlayer().window);
            DWORD peerPid=0;GetWindowThreadProcessId(h,&peerPid);
            REQUIRE(peerPid==peer);
            DWORD_PTR state=0;
            REQUIRE(SendMessageTimeoutW(h,WM_USER,0x5006,0,SMTO_ABORTIFHUNG,650,&state)&&state==2);

            REQUIRE(QTest::qWaitFor(docked,2400));
            clickToggle();
            REQUIRE(QTest::qWaitFor([&]{return !desk.embedding()["active"].toBool()&&IsWindowVisible(h);},1800));
            qInfo()<<"already playing, auto-discovered, click to dock and detach OK";
        }
        qInfo()<<"discovery re-enabled, second synthetic player available OK";
    }
    return 0;
}
