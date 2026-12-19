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
    e.loadData(R"(
import QtQuick
import QtQuick.Controls.Basic
ApplicationWindow {
    width:800;height:530;visible:true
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
    desk.room.opened(desk.room.beginOpen(),{{"path",video.absoluteFilePath()},{"bytes",video.size()}},quintptr(h),false);
    QTest::qWait(300);
    auto rect=[&]{RECT r={};GetWindowRect(h,&r);return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);};
    ShowWindowAsync(h,SW_RESTORE);QTest::qWait(280);
    const auto start=rect();const auto style=GetWindowLongPtrW(h,GWL_STYLE);
    auto guard=qScopeGuard([&]{desk.releasePlayer();});
    auto aligns=[&]{
        auto ratio=w->devicePixelRatio();
        POINT at{qRound(64*ratio),qRound(54*ratio)};
        ClientToScreen(reinterpret_cast<HWND>(w->winId()),&at);
        const QRect want(at.x,at.y,qRound((w->width()-128)*ratio),qRound(320*ratio));
        const bool ok=QTest::qWaitFor([&]{return IsWindowVisible(h)&&rect()==want;},1600);
        if(!ok)qWarning()<<"actual"<<rect()<<"want"<<want<<desk.embedding();
        return ok;
    };
    desk.embedPlayer(64,54,w->width()-128,320);REQUIRE(aligns());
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
        desk.embedPlayer(64,54,w->width()-128,320);REQUIRE(aligns());
        // Only the last run closes the disposable synthetic player.
        DWORD owner=0;GetWindowThreadProcessId(h,&owner);
        REQUIRE(owner==pid&&PostMessageW(h,WM_CLOSE,0,0));
        auto gone=QTest::qWaitFor([&]{return !IsWindow(h)&&!desk.embedding()["available"].toBool()
                                             &&!desk.embedding()["active"].toBool();},5500);
        qInfo()<<"after close"<<IsWindow(h)<<IsWindowVisible(h)<<IsIconic(h)<<desk.embedding();
        REQUIRE(gone);
        qInfo()<<"player closed, window and handle released OK";
        desk.releasePlayer();
        desk.room.discoverPlayers=true;
        REQUIRE(QTest::qWaitFor([&]{
            auto next=desk.room.activePlayer().window;
            return next&&next!=quintptr(h)&&desk.embedding()["available"].toBool();
        },4000));
        REQUIRE(!desk.embedding()["active"].toBool());
        qInfo()<<"discovery re-enabled, second synthetic player available OK";
    }
    return 0;
}
