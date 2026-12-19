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
int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setProperty("offlineArtwork",true);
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
    w->setProperty("settingsShown",true);
    REQUIRE(QTest::qWaitFor([&]{return !IsWindowVisible(h);},1500));
    w->setProperty("settingsShown",false);
    REQUIRE(QTest::qWaitFor(docked,1800));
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
        REQUIRE(gone);
        qInfo()<<"player closed, window and handle released OK";
        desk.releasePlayer();
        w->setProperty("showRoomUi",false);
        QTest::qWait(100);
        desk.preference("embedPlayer",false);
        w->setProperty("showRoomUi",true);
        toggle=w->findChild<QQuickItem*>("embedToggle");
        picture=w->findChild<QQuickItem*>("embedPicture");
        REQUIRE(toggle&&picture);
        desk.room.discoverPlayers=true;
        REQUIRE(QTest::qWaitFor([&]{
            auto next=desk.room.activePlayer().window;
            return next&&next!=quintptr(h)&&desk.embedding()["available"].toBool();
        },4000));
        REQUIRE(!desk.embedding()["active"].toBool());
        if(const auto peer=qEnvironmentVariable("CINESYNC_TEST_PEER_PID").toUInt()){
            h=reinterpret_cast<HWND>(desk.room.activePlayer().window);
            DWORD peerPid=0;GetWindowThreadProcessId(h,&peerPid);
            REQUIRE(peerPid==peer);
            DWORD_PTR state=0;
            REQUIRE(SendMessageTimeoutW(h,WM_USER,0x5006,0,SMTO_ABORTIFHUNG,650,&state)&&state==2);
            const auto original=rect();
            clickToggle();
            REQUIRE(QTest::qWaitFor(docked,2400));
            clickToggle();
            REQUIRE(QTest::qWaitFor([&]{return !desk.embedding()["active"].toBool()&&rect()==original;},1800));
            qInfo()<<"already playing, auto-discovered, click to dock and detach OK";
        }
        qInfo()<<"discovery re-enabled, second synthetic player available OK";
    }
    return 0;
}
