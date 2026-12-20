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
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <windows.h>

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
    desk.room.host("Test","127.0.0.1",0);
    REQUIRE(QTest::qWaitFor([&]{return desk.room.online();},2500));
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
