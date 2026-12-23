// A stand-in window with the player's class name, in this process. No real player is touched.
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <windows.h>

void saveFrame(const QString &base,HWND pot,const WINDOWPLACEMENT &wp,qintptr style,qintptr extended,const QByteArray &region);
bool resumeFrame(HWND pot,WINDOWPLACEMENT &wp,qintptr &style,qintptr &extended,QByteArray &region);
void restoreDetachedPlayer(const QString &base);

#define REQUIRE(x) do{if(!(x)){qCritical()<<"FAILED"<<__LINE__<<#x<<player.rect();return 1;}}while(false)
namespace {
constexpr auto recovery=L"CineSync.Detached.1",size=L"CineSync.DetachedSize.1";
constexpr qintptr frameBits=WS_CAPTION|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX;
struct Player {
    HWND h=nullptr;
    QRect own,embedded,screen,before;
    qintptr style=0,extended=0;
    QRect rect()const{RECT r{};GetWindowRect(h,&r);return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);}
    void place(const QRect &r){SetWindowPos(h,nullptr,r.x(),r.y(),r.width(),r.height(),SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);}
    // What embedding does to the window, with the same record, and then nothing: a crash.
    void embed(const QString &base){
        WINDOWPLACEMENT wp{};wp.length=sizeof(wp);GetWindowPlacement(h,&wp);
        style=GetWindowLongPtrW(h,GWL_STYLE);extended=GetWindowLongPtrW(h,GWL_EXSTYLE);
        saveFrame(base,h,wp,style,extended,{});
        SetWindowLongPtrW(h,GWL_STYLE,style&~frameBits);
        SetWindowLongPtrW(h,GWL_EXSTYLE,(extended|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
        place(embedded);
    }
    // Like the player, fullscreen returns to the size it found.
    void enter(){before=rect();place(screen);}
    void leave(){place(before);}
    bool framed()const{return GetWindowLongPtrW(h,GWL_STYLE)==style&&GetWindowLongPtrW(h,GWL_EXSTYLE)==extended;}
    ~Player(){if(h)DestroyWindow(h);}
};
}
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    Player player;
    WNDCLASSW type{};type.lpfnWndProc=DefWindowProcW;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"PotPlayer64";
    REQUIRE(RegisterClassW(&type));
    MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
    REQUIRE(GetMonitorInfoW(MonitorFromPoint({},MONITOR_DEFAULTTOPRIMARY),&monitor));
    const auto &m=monitor.rcMonitor;
    player.screen=QRect(m.left,m.top,m.right-m.left,m.bottom-m.top);
    player.own=QRect(m.left+90,m.top+110,480,320);
    player.embedded=player.screen.adjusted(0,60,0,-20);
    player.h=CreateWindowExW(WS_EX_APPWINDOW,type.lpszClassName,L"CineSync stand-in",WS_OVERLAPPEDWINDOW,
        player.own.x(),player.own.y(),player.own.width(),player.own.height(),nullptr,nullptr,type.hInstance,nullptr);
    REQUIRE(player.h);
    ShowWindow(player.h,SW_SHOWNOACTIVATE);QTest::qWait(100);
    REQUIRE(player.rect()==player.own);
    QTemporaryDir profile;REQUIRE(profile.isValid());
    const auto base=profile.path();
    const auto recorded=[&]{return QFile::exists(base+"/embedded-window.bin");};
    const auto flagged=[&](const wchar_t *name){return GetPropW(player.h,name)!=nullptr;};
    const auto clean=[&]{return !recorded()&&!flagged(recovery)&&!flagged(size);};

    // Crash inside CineSync: everything comes back at once.
    player.embed(base);REQUIRE(recorded()&&flagged(recovery)&&player.rect()==player.embedded);
    restoreDetachedPlayer(base);QTest::qWait(50);
    REQUIRE(player.framed()&&player.rect()==player.own&&clean());

    // Crash in the player's own fullscreen: it stays in fullscreen, also when minimized in between.
    player.embed(base);player.enter();
    restoreDetachedPlayer(base);QTest::qWait(700);
    REQUIRE(player.framed()&&player.rect()==player.screen&&recorded());
    ShowWindow(player.h,SW_SHOWMINNOACTIVE);QTest::qWait(700);REQUIRE(IsIconic(player.h));
    ShowWindow(player.h,SW_SHOWNOACTIVATE);QTest::qWait(700);REQUIRE(player.rect()==player.screen);
    // CineSync starts once more meanwhile. Then fullscreen ends.
    restoreDetachedPlayer(base);
    player.leave();REQUIRE(player.rect()==player.embedded);
    REQUIRE(QTest::qWaitFor([&]{return clean();},2000));
    REQUIRE(player.framed()&&player.rect()==player.own);
    player.place(player.own.translated(40,30));QTest::qWait(700);
    REQUIRE(player.rect()==player.own.translated(40,30));player.place(player.own);

    // The player puts back the bare frame it had before fullscreen.
    player.embed(base);player.enter();restoreDetachedPlayer(base);
    SetWindowLongPtrW(player.h,GWL_STYLE,player.style&~frameBits);
    SetWindowLongPtrW(player.h,GWL_EXSTYLE,(player.extended|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
    player.leave();
    REQUIRE(QTest::qWaitFor([&]{return clean();},2000));
    REQUIRE(player.framed()&&player.rect()==player.own);

    // Embedded again before fullscreen ended: the record still describes the original window.
    player.embed(base);player.enter();restoreDetachedPlayer(base);QTest::qWait(300);
    WINDOWPLACEMENT wp{};qintptr style=0,extended=0;QByteArray region;
    REQUIRE(resumeFrame(player.h,wp,style,extended,region));
    REQUIRE(style==player.style&&extended==player.extended&&wp.rcNormalPosition.right-wp.rcNormalPosition.left==player.own.width());
    REQUIRE(!resumeFrame(player.h,wp,style,extended,region)&&recorded()&&flagged(recovery)&&!flagged(size));
    player.leave();QTest::qWait(700);REQUIRE(player.rect()==player.embedded);
    SetWindowLongPtrW(player.h,GWL_EXSTYLE,(player.extended|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
    restoreDetachedPlayer(base);QTest::qWait(50);
    REQUIRE(player.framed()&&player.rect()==player.own&&clean());

    // Fullscreen ended while CineSync was closed. The window may have been arranged since.
    player.embed(base);
    SetWindowLongPtrW(player.h,GWL_STYLE,player.style);SetWindowLongPtrW(player.h,GWL_EXSTYLE,player.extended);
    SetPropW(player.h,size,reinterpret_cast<HANDLE>(1));
    restoreDetachedPlayer(base);QTest::qWait(700);
    REQUIRE(player.rect()==player.embedded&&clean());

    // Closed in fullscreen: the record goes, nothing else happens.
    player.place(player.own);player.embed(base);player.enter();restoreDetachedPlayer(base);
    DestroyWindow(player.h);player.h=nullptr;
    REQUIRE(QTest::qWaitFor([&]{return !recorded();},2000));
    qInfo()<<"PASS the player's own window returns after a crash, also from fullscreen";
    return 0;
}
