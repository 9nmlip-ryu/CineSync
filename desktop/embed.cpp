#include "desktop.h"

#include <QCoreApplication>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTimer>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

// "嵌入画面": PotPlayer keeps its own process, window, input queue, renderer and audio path.
// CineSync only strips its frame, hides it from the taskbar and keeps it on the picture area,
// directly above the main window. No SetParent and no owner window: both attach the two
// processes' input queues, so a busy PotPlayer would freeze CineSync's input.

#ifdef Q_OS_WIN
static DWORD potProcess(HWND h) {
    wchar_t name[64]={}; DWORD pid=0;
    if(!h||!GetClassNameW(h,name,64))return 0;
    if(wcscmp(name,L"PotPlayer")&&wcscmp(name,L"PotPlayer64")&&
       wcscmp(name,L"PotPlayerMini")&&wcscmp(name,L"PotPlayerMini64"))return 0;
    GetWindowThreadProcessId(h,&pid);
    return pid;
}
// The skin, including any docked playlist, is drawn inside the top-level
// window. Locate the video container, not the renderer (which may letterbox).
static HWND videoSurface(HWND pot,QMargins &insets){
    RECT frame{};
    if(!GetWindowRect(pot,&frame))return nullptr;
    for(auto child=GetWindow(pot,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        const auto style=GetWindowLongPtrW(child,GWL_STYLE);
        if((style&(WS_VISIBLE|WS_CLIPSIBLINGS|WS_CLIPCHILDREN))!=(WS_VISIBLE|WS_CLIPSIBLINGS))continue;
        wchar_t name[64]={};
        RECT r{};
        if(!GetClassNameW(child,name,64)||wcsncmp(name,L"AfxWnd",6)!=0||!GetWindowRect(child,&r))continue;
        if(r.right-r.left<80||r.bottom-r.top<45||r.top<frame.top||r.left<frame.left||
           r.right>frame.right||r.bottom>frame.bottom||r.left-frame.left>(frame.right-frame.left)/2)continue;
        insets=QMargins(r.left-frame.left,r.top-frame.top,frame.right-r.right,frame.bottom-r.bottom);
        return child;
    }
    return nullptr;
}
static bool belongsToPlayer(HWND pot,HWND surface,DWORD pid){
    DWORD owner=0;
    if(!surface||GetParent(surface)!=pot||!GetWindowThreadProcessId(surface,&owner)||owner!=pid)return false;
    wchar_t name[64]={};
    return GetClassNameW(surface,name,64)&&wcsncmp(name,L"AfxWnd",6)==0;
}
static QRect childBounds(HWND pot,HWND surface){
    RECT r{};
    if(!GetWindowRect(surface,&r))return {};
    MapWindowPoints(nullptr,pot,reinterpret_cast<POINT*>(&r),2);
    return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);
}
static void placeSurface(HWND surface,const QRect &area){
    SetWindowPos(surface,nullptr,area.x(),area.y(),area.width(),area.height(),
        SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS|SWP_NOSENDCHANGING);
}
static void restoreRegion(HWND pot,const QByteArray &saved){
    HRGN original=saved.isEmpty()?nullptr:ExtCreateRegion(nullptr,DWORD(saved.size()),reinterpret_cast<const RGNDATA*>(saved.constData()));
    if(!SetWindowRgn(pot,original,TRUE)&&original)DeleteObject(original);
}
#endif

bool Desktop::snapAvailable() const {
#ifdef Q_OS_WIN
    return primary&&qApp->platformName()=="windows"&&potProcess(reinterpret_cast<HWND>(room.activePlayer().window));
#else
    return false;
#endif
}

QVariantMap Desktop::embedding() const {
    return {{"available",snapAvailable()},{"active",snap.held&&snap.window!=0},
            {"shown",snap.shown},{"fullscreen",snap.full}};
}

void Desktop::embedPlayer(qreal x,qreal y,qreal width,qreal height) {
    const QRectF area(x,y,width,height);
    if(snap.held&&snap.area==area)return;
    if(!snapTimer){
        snapTimer=new QTimer(this);
        snapTimer->setInterval(60);
        connect(snapTimer,&QTimer::timeout,this,&Desktop::placePlayer);
        connect(qApp,&QCoreApplication::aboutToQuit,this,&Desktop::releasePlayer);
        if(primary){
            for(auto signal:{&QWindow::xChanged,&QWindow::yChanged,&QWindow::widthChanged,&QWindow::heightChanged})
                connect(primary,signal,this,[this]{if(snap.held)placePlayer();});
            connect(primary,&QWindow::visibilityChanged,this,[this]{if(snap.held)placePlayer();});
            connect(primary,&QWindow::activeChanged,this,[this]{if(snap.held)placePlayer();});
        }
    }
    snap.area=area;
    if(!snap.held){snap.held=true;snapTimer->start();}
    placePlayer();
}

void Desktop::releasePlayer() {
    if(snapTimer)snapTimer->stop();
    const bool was=snap.held||snap.window;
    freePlayer();
    snap.held=false;snap.area={};
    if(was)emit embeddingChanged();
}

void Desktop::freePlayer() {
#ifdef Q_OS_WIN
    auto pot=reinterpret_cast<HWND>(snap.window);
    if(snap.pid&&potProcess(pot)==snap.pid){
        const auto surface=reinterpret_cast<HWND>(snap.surface);
        if(!snap.full&&belongsToPlayer(pot,surface,snap.pid)&&!snap.originalSurface.isEmpty())
            placeSurface(surface,snap.originalSurface);
        if(!snap.clip.isNull())restoreRegion(pot,snap.originalRegion);
        SetWindowLongPtrW(pot,GWL_STYLE,snap.style);
        SetWindowLongPtrW(pot,GWL_EXSTYLE,snap.exStyle);
        SetWindowPos(pot,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED|SWP_SHOWWINDOW|SWP_ASYNCWINDOWPOS);
        if(snap.placement.size()==int(sizeof(WINDOWPLACEMENT))){
            WINDOWPLACEMENT wp;memcpy(&wp,snap.placement.constData(),sizeof(wp));
            if(wp.showCmd==SW_SHOWMINIMIZED||wp.showCmd==SW_MINIMIZE||wp.showCmd==SW_HIDE)wp.showCmd=SW_SHOWNOACTIVATE;
            wp.flags=0;
            SetWindowPlacement(pot,&wp);
        }
    }
#endif
    snap.surface=0;snap.originalSurface={};
    snap.clip={};snap.chrome={};snap.originalRegion.clear();
    snap.window=0;snap.pid=0;snap.placement.clear();snap.placed={};snap.full=false;snap.shown=false;
}

#ifdef Q_OS_WIN
// A menu, dialog or other popup of the main window that overlaps the picture.
// PotPlayer sits above the whole main window, so it would hide them; step aside instead.
static bool covered(QWindow *window,const QRectF &area) {
    auto quick=qobject_cast<QQuickWindow*>(window);
    if(!quick||!quick->contentItem())return false;
    for(auto layer:quick->contentItem()->childItems()){
        if(qstrcmp(layer->metaObject()->className(),"QQuickOverlay")!=0)continue;
        for(auto item:layer->childItems()){
            if(!item->isVisible()||item->opacity()<=0.01)continue;
            auto popup=item->parent();
            if(popup&&popup->inherits("QQuickToolTip"))continue;
            if(item->mapRectToScene(item->boundingRect()).intersects(area))return true;
        }
    }
    return false;
}
#endif

void Desktop::placePlayer() {
#ifdef Q_OS_WIN
    const auto before=embedding();
    auto finish=[&]{if(before!=embedding())emit embeddingChanged();};
    const auto target=snapAvailable()?room.activePlayer().window:0;
    if(snap.window&&snap.window!=target)freePlayer();
    auto pot=reinterpret_cast<HWND>(target);
    if(!snap.held||!pot||!IsWindow(pot)){if(snap.window&&!IsWindow(pot))snap.window=0;finish();return;}
    auto main=reinterpret_cast<HWND>(primary->winId());
    if(snap.window&&potProcess(pot)!=snap.pid){freePlayer();finish();return;}
    if(!snap.window){
        snap.pid=potProcess(pot);if(!snap.pid){finish();return;}
        WINDOWPLACEMENT wp{};wp.length=sizeof(wp);
        if(!GetWindowPlacement(pot,&wp)){finish();return;}
        snap.placement=QByteArray(reinterpret_cast<const char*>(&wp),sizeof(wp));
        snap.originalRegion.clear();snap.clip={};snap.chrome={};
        if(auto original=CreateRectRgn(0,0,0,0)){
            if(GetWindowRgn(pot,original)!=ERROR){
                const auto size=GetRegionData(original,0,nullptr);
                snap.originalRegion.resize(size);
                if(size&&!GetRegionData(original,size,reinterpret_cast<RGNDATA*>(snap.originalRegion.data())))snap.originalRegion.clear();
            }
            DeleteObject(original);
        }
        snap.style=GetWindowLongPtrW(pot,GWL_STYLE);
        snap.exStyle=GetWindowLongPtrW(pot,GWL_EXSTYLE);
        if(IsIconic(pot)||IsZoomed(pot))ShowWindowAsync(pot,SW_SHOWNOACTIVATE);
        SetWindowLongPtrW(pot,GWL_STYLE,snap.style&~qintptr(WS_CAPTION|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX));
        SetWindowLongPtrW(pot,GWL_EXSTYLE,(snap.exStyle|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
        snap.window=target;snap.placed={};
    }
    const qreal ratio=primary->devicePixelRatio();
    POINT corner{LONG(qRound(snap.area.x()*ratio)),LONG(qRound(snap.area.y()*ratio))};
    ClientToScreen(main,&corner);
    const QRect picture(corner.x,corner.y,qRound(snap.area.width()*ratio),qRound(snap.area.height()*ratio));
    RECT now{};GetWindowRect(pot,&now);
    const QRect current(now.left,now.top,now.right-now.left,now.bottom-now.top);
    // PotPlayer's own fullscreen or maximize: leave it alone until it comes back.
    MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(pot,MONITOR_DEFAULTTONEAREST),&monitor);
    const auto &m=monitor.rcMonitor;
    const bool wasFull=snap.full;
    snap.full=IsZoomed(pot)||(current!=snap.placed&&now.left<=m.left&&now.top<=m.top&&now.right>=m.right&&now.bottom>=m.bottom);
    if(snap.full){
        if(!snap.clip.isNull()){restoreRegion(pot,snap.originalRegion);snap.clip={};}
        snap.shown=true;finish();return;
    }
    if(wasFull){
        // Fullscreen transitions can rebuild the skinned top-level frame.
        SetWindowLongPtrW(pot,GWL_STYLE,snap.style&~qintptr(WS_CAPTION|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX));
        SetWindowLongPtrW(pot,GWL_EXSTYLE,(snap.exStyle|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
        snap.placed={};
    }
    const bool show=picture.width()>=8&&picture.height()>=8&&primary->isVisible()&&
                    primary->visibility()!=QWindow::Minimized&&primary->visibility()!=QWindow::Hidden&&!covered(primary,snap.area);
    if(!show){
        if(IsWindowVisible(pot))SetWindowPos(pot,nullptr,0,0,0,0,SWP_HIDEWINDOW|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
        snap.shown=false;finish();return;
    }
    // A top-level WM_SIZE makes PotPlayer discard its region and repaint
    // the skin. Reserve the available width once. Slide and resize only
    // the video container inside it as the two sidebars move.
    auto surface=reinterpret_cast<HWND>(snap.surface);
    if(wasFull||!belongsToPlayer(pot,surface,snap.pid)){
        snap.chrome={};
        surface=videoSurface(pot,snap.chrome);
        if(!belongsToPlayer(pot,surface,snap.pid)){
            surface=nullptr;
            snap.chrome={};
        }
        snap.surface=reinterpret_cast<quintptr>(surface);
        snap.originalSurface=surface?childBounds(pot,surface):QRect();
    }
    QRect viewport=picture;
    if(surface){
        POINT origin{};
        ClientToScreen(main,&origin);
        viewport.setLeft(qMin(int(origin.x),picture.left()));
        viewport.setWidth(qMax(viewport.width(),qRound(primary->width()*ratio)));
    }
    const auto wanted=viewport.marginsAdded(snap.chrome);
    const QRect clip=picture.translated(-wanted.topLeft());
    if(surface){
        POINT client{};
        ClientToScreen(pot,&client);
        const auto childArea=clip.translated(current.topLeft()-QPoint(client.x,client.y));
        if(childBounds(pot,surface)!=childArea)placeSurface(surface,childArea);
    }
    RECT bounds{};
    const auto shape=GetWindowRgnBox(pot,&bounds);
    if(clip!=snap.clip||shape!=SIMPLEREGION||bounds.left!=clip.x()||bounds.top!=clip.y()||
       bounds.right!=clip.right()+1||bounds.bottom!=clip.bottom()+1){
        auto region=CreateRectRgn(clip.x(),clip.y(),clip.right()+1,clip.bottom()+1);
        if(region){
            if(SetWindowRgn(pot,region,TRUE))snap.clip=clip;
            else DeleteObject(region);
        }
    }
    // Keep PotPlayer directly above the main window and below anything that is above both,
    // including CineSync's own dialogs.
    HWND above=GetWindow(main,GW_HWNDPREV);
    const bool reorder=above!=pot;
    // A decorated skin can impose its own minimum width (703 physical
    // pixels on the default skin) during WM_WINDOWPOSCHANGING. The
    // picture surface is frameless and must stay within its card.
    UINT flags=SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
    if(!reorder)flags|=SWP_NOZORDER;
    if(!IsWindowVisible(pot))flags|=SWP_SHOWWINDOW;
    if(snap.placed.isNull())flags|=SWP_FRAMECHANGED;
    if(reorder||current!=wanted||(flags&(SWP_SHOWWINDOW|SWP_FRAMECHANGED)))
        SetWindowPos(pot,reorder?(above?above:HWND_TOP):nullptr,wanted.x(),wanted.y(),wanted.width(),wanted.height(),flags);
    snap.placed=wanted;snap.shown=true;
    finish();
#endif
}

void Desktop::closeEmbeddedPlayer(){
#ifdef Q_OS_WIN
    const auto handle=snap.window;
    auto pot=reinterpret_cast<HWND>(handle);
    const auto pid=snap.pid;
    if(!snap.held||!pid||handle!=room.activePlayer().window||potProcess(pot)!=pid)return;
    releasePlayer();
    if(potProcess(pot)==pid)PostMessageW(pot,WM_CLOSE,0,0);
#endif
}

void Desktop::playerFullscreen() {
#ifdef Q_OS_WIN
    auto pot=reinterpret_cast<HWND>(room.activePlayer().window);
    const auto pid=potProcess(pot);if(!pid)return;
    // PotPlayer's own fullscreen keeps its OSD, subtitles, hotkeys and way out.
    // 10013 is its 全屏 menu command; the key below is the fallback for builds that ignore it.
    constexpr WPARAM fullscreenCommand=10013,sendKey=0x5010;
    const bool was=snap.full;
    SetForegroundWindow(pot);
    PostMessageW(pot,WM_COMMAND,fullscreenCommand,0);
    QTimer::singleShot(700,this,[this,pot,pid,was]{
        if(potProcess(pot)!=pid||room.activePlayer().window!=quintptr(pot))return;
        placePlayer();
        RECT now{};GetWindowRect(pot,&now);
        MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(pot,MONITOR_DEFAULTTONEAREST),&monitor);
        const auto &m=monitor.rcMonitor;
        const bool full=now.left<=m.left&&now.top<=m.top&&now.right>=m.right&&now.bottom>=m.bottom;
        if(full==was)PostMessageW(pot,WM_USER,sendKey,VK_RETURN);
    });
#endif
}
