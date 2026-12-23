#include "desktop.h"

#include <QCoreApplication>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTimer>
#ifdef Q_OS_WIN
#include <windows.h>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QAbstractNativeEventFilter>
#include <functional>
#endif

// "嵌入画面": PotPlayer keeps its own process, window, input queue, renderer and audio path.
// CineSync only strips its frame, hides it from the taskbar and keeps it on the picture area,
// directly above the main window. No SetParent and no owner window: both attach the two
// processes' input queues, so a busy PotPlayer would freeze CineSync's input.

#ifdef Q_OS_WIN
// Qt forwards both mouse and keyboard system resize loops to this
// window. Observe only the main HWND. A plain move retains normal tracking.
class EmbedResizeFilter final:public QObject,public QAbstractNativeEventFilter {
    QPointer<QWindow> window;
    std::function<void(bool)> resize;
public:
    EmbedResizeFilter(QObject *owner,QWindow *host,std::function<void(bool)> callback)
        :QObject(owner),window(host),resize(std::move(callback)){
        QCoreApplication::instance()->installNativeEventFilter(this);
    }
    ~EmbedResizeFilter()override{
        if(auto app=QCoreApplication::instance())app->removeNativeEventFilter(this);
    }
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        const auto m=static_cast<MSG*>(raw);
        if((m->message==WM_ENTERSIZEMOVE||m->message==WM_EXITSIZEMOVE||m->message==WM_CANCELMODE)
           &&window&&window->handle()&&m->hwnd==reinterpret_cast<HWND>(window->winId()))
            resize(m->message==WM_ENTERSIZEMOVE);
        return false;
    }
};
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
    // A resized video frame cannot reuse pixels from the previous bounds.
    // Let the renderer supply them instead of copying a stale sub-rectangle.
    SetWindowPos(surface,nullptr,area.x(),area.y(),area.width(),area.height(),
        SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS|SWP_NOSENDCHANGING|SWP_NOCOPYBITS);
}
static void restoreRegion(HWND pot,const QByteArray &saved){
    HRGN original=saved.isEmpty()?nullptr:ExtCreateRegion(nullptr,DWORD(saved.size()),reinterpret_cast<const RGNDATA*>(saved.constData()));
    if(!SetWindowRgn(pot,original,TRUE)&&original)DeleteObject(original);
}
// A crash can strand the native player with its frame stripped. Keep only
// geometry and style data. The property dies with this exact player HWND.
namespace {
constexpr auto recoveryFlag=L"CineSync.Detached.1";
// The frame is back, but the size waits until the player leaves its own fullscreen.
constexpr auto sizeFlag=L"CineSync.DetachedSize.1";
struct OriginalFrame {
    quintptr hwnd=0;
    quint32 pid=0;
    FILETIME birth{};
    qintptr style=0,extended=0;
    WINDOWPLACEMENT placement{};
};
bool born(DWORD pid,FILETIME *value){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return false;
    FILETIME end,kernel,user;
    bool ok=GetProcessTimes(process,value,&end,&kernel,&user);
    CloseHandle(process);
    return ok;
}
HANDLE frameToken(const QString &base,const QByteArray &bytes){
    auto digest=QCryptographicHash::hash(base.toUtf8()+'\0'+bytes,QCryptographicHash::Sha256);
    quintptr value=0;memcpy(&value,digest.constData(),sizeof(value));
    return reinterpret_cast<HANDLE>(value|1);
}
bool coversMonitor(HWND pot){
    RECT now{};MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
    if(!GetWindowRect(pot,&now)||!GetMonitorInfoW(MonitorFromWindow(pot,MONITOR_DEFAULTTONEAREST),&monitor))return false;
    const auto &m=monitor.rcMonitor;
    return now.left<=m.left&&now.top<=m.top&&now.right>=m.right&&now.bottom>=m.bottom;
}
bool frameStripped(HWND pot){
    constexpr auto mask=WS_EX_TOOLWINDOW|WS_EX_APPWINDOW;
    return (GetWindowLongPtrW(pot,GWL_EXSTYLE)&mask)==WS_EX_TOOLWINDOW;
}
void originalStyle(HWND pot,const OriginalFrame &frame){
    SetWindowLongPtrW(pot,GWL_STYLE,frame.style);
    SetWindowLongPtrW(pot,GWL_EXSTYLE,frame.extended);
    SetWindowPos(pot,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED|SWP_SHOWWINDOW|SWP_ASYNCWINDOWPOS);
}
void originalPlace(HWND pot,WINDOWPLACEMENT wp){
    wp.flags=0;
    if(wp.showCmd!=SW_SHOWMAXIMIZED)wp.showCmd=SW_SHOWNOACTIVATE;
    SetWindowPlacement(pot,&wp);
}
// A player found in fullscreen after a crash. Leaving fullscreen, it returns to the size
// it had inside CineSync, so its original size can only be set after that.
struct {
    QPointer<QTimer> timer;
    QString file;
    OriginalFrame frame;
    QByteArray region;
    int calm=0;
} waiting;
void stopWaiting(bool finished=false){
    if(finished&&!waiting.file.isEmpty())QFile::remove(waiting.file);
    if(waiting.timer)waiting.timer->deleteLater();
    waiting.timer=nullptr;
}
void checkWaiting(){
    auto pot=reinterpret_cast<HWND>(waiting.frame.hwnd);
    if(potProcess(pot)!=waiting.frame.pid||!GetPropW(pot,recoveryFlag)||!GetPropW(pot,sizeFlag)){
        // The player was closed. Its record is of no use to another window.
        stopWaiting(true);return;
    }
    // Fullscreen ends in several steps. Take the size only after the player has set its own.
    if(IsHungAppWindow(pot)||!IsWindowVisible(pot)||IsIconic(pot)||coversMonitor(pot)){waiting.calm=0;return;}
    if(++waiting.calm<2)return;
    if(frameStripped(pot))originalStyle(pot,waiting.frame);
    originalPlace(pot,waiting.frame.placement);
    RemovePropW(pot,sizeFlag);RemovePropW(pot,recoveryFlag);
    stopWaiting(true);
}
void waitForWindow(const QString &file,const OriginalFrame &frame,const QByteArray &region){
    stopWaiting();
    waiting.file=file;waiting.frame=frame;waiting.region=region;waiting.calm=0;
    waiting.timer=new QTimer(QCoreApplication::instance());
    QObject::connect(waiting.timer,&QTimer::timeout,waiting.timer,checkWaiting);
    waiting.timer->start(200);
}
}
// Embedding the same player again before it left fullscreen: the original frame is still the
// recorded one. The record and its flag stay valid for the new embedding.
bool resumeFrame(HWND pot,WINDOWPLACEMENT &wp,qintptr &style,qintptr &extended,QByteArray &region){
    if(!waiting.timer||waiting.frame.hwnd!=quintptr(pot)||!RemovePropW(pot,sizeFlag))return false;
    wp=waiting.frame.placement;style=waiting.frame.style;extended=waiting.frame.extended;region=waiting.region;
    stopWaiting();return true;
}
void saveFrame(const QString &base,HWND pot,const WINDOWPLACEMENT &wp,qintptr style,qintptr extended,const QByteArray &region){
    OriginalFrame frame{};
    frame.hwnd=quintptr(pot);frame.pid=potProcess(pot);
    if(!frame.pid||!born(frame.pid,&frame.birth)||region.size()>1024*1024||GetPropW(pot,recoveryFlag))return;
    frame.style=style;frame.extended=extended;frame.placement=wp;
    const auto data=QByteArray(reinterpret_cast<const char*>(&frame),sizeof(frame))+region;
    waiting.file.clear(); // From here on the record belongs to this player.
    QSaveFile file(base+"/embedded-window.bin");
    if(file.open(QIODevice::WriteOnly)&&file.write(data)==data.size()&&file.commit())
        SetPropW(pot,recoveryFlag,frameToken(base,data));
}
void restoreDetachedPlayer(const QString &base){
    QFile file(base+"/embedded-window.bin");
    if(file.size()<qint64(sizeof(OriginalFrame))||file.size()>qint64(sizeof(OriginalFrame))+1024*1024||
       QFileInfo(file).isSymLink()||!file.open(QIODevice::ReadOnly))return;
    auto data=file.read(1024*1024+sizeof(OriginalFrame));
    file.close();
    if(data.size()<qsizetype(sizeof(OriginalFrame)))return;
    OriginalFrame frame{};
    memcpy(&frame,data.constData(),sizeof(frame));
    auto pot=reinterpret_cast<HWND>(frame.hwnd);
    FILETIME current{};
    if(!frame.pid||frame.pid!=potProcess(pot)||GetPropW(pot,recoveryFlag)!=frameToken(base,data)||
       !born(frame.pid,&current)||CompareFileTime(&frame.birth,&current)!=0||
       frame.placement.length!=sizeof(WINDOWPLACEMENT)){file.remove();return;}
    const bool full=IsWindowVisible(pot)&&!IsIconic(pot)&&coversMonitor(pot),again=GetPropW(pot,sizeFlag);
    // Leave a player alone if the user or another application changed its mode.
    if(!IsHungAppWindow(pot)&&(again||frameStripped(pot))){
        const auto region=data.mid(sizeof(frame));
        if(!again){
            restoreRegion(pot,region);
            originalStyle(pot,frame);
            if(!full)originalPlace(pot,frame.placement);
        }
        // If fullscreen ended while CineSync was closed, the user may have placed the window since.
        if(full&&SetPropW(pot,sizeFlag,reinterpret_cast<HANDLE>(1))){waitForWindow(file.fileName(),frame,region);return;}
    }
    RemovePropW(pot,sizeFlag);
    RemovePropW(pot,recoveryFlag);
    file.remove();
}
// Keep the player and its render surface mapped across a page change. An
// empty window region excludes both drawing and hit testing. Check again on
// the placement timer because a skin change can reset a foreign window region.
static bool maskPicture(HWND pot){
    RECT bounds{};
    if(GetWindowRgnBox(pot,&bounds)==NULLREGION)return true;
    auto empty=CreateRectRgn(0,0,0,0);
    if(!empty)return false;
    if(!SetWindowRgn(pot,empty,TRUE)){DeleteObject(empty);return false;}
    return GetWindowRgnBox(pot,&bounds)==NULLREGION;
}
static bool applyClip(HWND pot,const QRect &area){
    if(area.isEmpty())return maskPicture(pot);
    RECT b{};
    if(GetWindowRgnBox(pot,&b)==SIMPLEREGION&&b.left==area.x()&&b.top==area.y()&&
       b.right==area.right()+1&&b.bottom==area.bottom()+1)return true;
    auto region=CreateRectRgn(area.x(),area.y(),area.right()+1,area.bottom()+1);
    if(!region)return false;
    if(SetWindowRgn(pot,region,TRUE))return true;
    DeleteObject(region);return false;
}
static QRect physicalRect(QWindow *window,const QRectF &area){
    const auto ratio=window->devicePixelRatio();
    POINT origin{};ClientToScreen(reinterpret_cast<HWND>(window->winId()),&origin);
    return QRect(origin.x+qRound(area.x()*ratio),origin.y+qRound(area.y()*ratio),
                 qRound(area.width()*ratio),qRound(area.height()*ratio));
}
#endif

bool Desktop::snapAvailable() const {
#ifdef Q_OS_WIN
    return primary&&qApp->platformName()=="windows"&&potProcess(reinterpret_cast<HWND>(embedTarget().window));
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
    embedViewport(area,area,false);
}

void Desktop::embedViewport(QRectF area,QRectF target,bool hold) {
    // When shrinking, retain the previous render size while the channel
    // column covers it. On expansion, size once and uncover progressively.
    if(hold&&snap.held&&snap.shown&&!snap.content.isEmpty()&&snap.content.intersects(area)
       &&(target==area||snap.content.contains(target)||target.isEmpty()))target=snap.content;
    if(target.isEmpty())target=area;
    if(snap.held&&!snap.dirty&&snap.area==area&&snap.content==target){
#ifdef Q_OS_WIN
        // A left/top drag can move the client origin before Qt delivers
        // the new size. Trim the old cutout to this intermediate frame.
        // Moving the child now would move it back again on the next frame.
        if(!snap.sizingSurface.isEmpty()&&snap.shown&&!snap.full&&primary&&!area.isEmpty()){
            auto pot=reinterpret_cast<HWND>(snap.window);
            if(potProcess(pot)!=snap.pid)return;
            const auto limit=physicalRect(primary,area).translated(-snap.placed.topLeft());
            const auto trimmed=snap.clip.intersected(limit);
            if(trimmed!=snap.clip&&applyClip(pot,trimmed)){
                if(!trimmed.isEmpty())snap.clip=trimmed;
                else snap.dirty=true;
            }
        }
#endif
        return;
    }
    if(!snapTimer){
        snapTimer=new QTimer(this);
        snapTimer->setInterval(60);
        connect(snapTimer,&QTimer::timeout,this,&Desktop::placePlayer);
        connect(qApp,&QCoreApplication::aboutToQuit,this,&Desktop::releasePlayer);
        if(primary){
#ifdef Q_OS_WIN
            new EmbedResizeFilter(snapTimer,primary,[this](bool enter){
                if(!enter){
                    if(snap.sizingSurface.isEmpty())return;
                    snap.sizingSurface={};
                    snap.dirty=true;
                    if(primary)primary->requestUpdate();
                    return;
                }
                auto pot=reinterpret_cast<HWND>(snap.window);
                auto surface=reinterpret_cast<HWND>(snap.surface);
                RECT r{};
                if(!snap.held||!snap.shown||snap.full||!primary||
                   !belongsToPlayer(pot,surface,snap.pid)||!GetWindowRect(surface,&r))return;
                snap.sizingStart=primary->size();
                snap.sizingSurface=QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);
            });
#endif
            // Window state, size and coordinates change separately before
            // QML finishes the same layout. Consume them together on the
            // next animation step. The timer also covers a stopped scene.
            auto update=[this]{
                if(!snap.held||!primary)return;
                if(!primary->isVisible()||primary->visibility()==QWindow::Minimized){
                    placePlayer();
                    return;
                }
                snap.dirty=true;
                primary->requestUpdate();
            };
            for(auto signal:{&QWindow::xChanged,&QWindow::yChanged,&QWindow::widthChanged,&QWindow::heightChanged})
                connect(primary,signal,this,update);
            connect(primary,&QWindow::visibilityChanged,this,update);
            connect(primary,&QWindow::activeChanged,this,update);
            connect(primary,&QWindow::screenChanged,this,update);
        }
    }
    snap.area=area;snap.content=target;snap.dirty=false;
    if(!snap.held){snap.held=true;snapTimer->start();}
    placePlayer();
}

void Desktop::releasePlayer() {
    if(snapTimer)snapTimer->stop();
    const bool was=snap.held||snap.window;
    freePlayer();
    snap.held=false;snap.area={};snap.content={};snap.dirty=false;
    if(was)emit embeddingChanged();
}

void Desktop::freePlayer(bool closing) {
#ifdef Q_OS_WIN
    auto pot=reinterpret_cast<HWND>(snap.window);
    if(!closing&&snap.pid&&potProcess(pot)==snap.pid&&GetPropW(pot,recoveryFlag)&&frameStripped(pot)&&
       IsWindowVisible(pot)&&!IsIconic(pot)&&coversMonitor(pot)){
        // In its own fullscreen, which ends with the size it had in the page. Give the frame
        // back now and the size once fullscreen ends, as after a crash.
        restoreDetachedPlayer(home);
    }else if(snap.pid&&potProcess(pot)==snap.pid){
        RemovePropW(pot,recoveryFlag);
        QFile::remove(home+"/embedded-window.bin");
        const auto surface=reinterpret_cast<HWND>(snap.surface);
        if(!snap.full&&belongsToPlayer(pot,surface,snap.pid)&&!snap.originalSurface.isEmpty())
            placeSurface(surface,snap.originalSurface);
        if(!snap.clip.isNull())restoreRegion(pot,snap.originalRegion);
        SetWindowLongPtrW(pot,GWL_STYLE,snap.style);
        SetWindowLongPtrW(pot,GWL_EXSTYLE,snap.exStyle);
        SetWindowPos(pot,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED|SWP_ASYNCWINDOWPOS|
            (closing?SWP_HIDEWINDOW:SWP_SHOWWINDOW));
        if(snap.placement.size()==int(sizeof(WINDOWPLACEMENT))){
            WINDOWPLACEMENT wp;memcpy(&wp,snap.placement.constData(),sizeof(wp));
            if(wp.showCmd==SW_SHOWMINIMIZED||wp.showCmd==SW_MINIMIZE||wp.showCmd==SW_HIDE)wp.showCmd=SW_SHOWNOACTIVATE;
            if(closing)wp.showCmd=SW_HIDE;
            wp.flags=0;
            SetWindowPlacement(pot,&wp);
        }
    }
#endif
    snap.surface=0;snap.originalSurface={};snap.sizingSurface={};
    snap.clip={};snap.chrome={};snap.originalRegion.clear();
    // A film that had stopped was only kept for its place in the page.
    if(!room.online()&&watching.window&&watching.window==snap.window&&!remember.isActive()&&opening.isEmpty())watching={};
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
    const auto target=snapAvailable()?embedTarget().window:0;
    if(!target&&snap.window&&room.changingMedia()){
        auto old=reinterpret_cast<HWND>(snap.window);
        if(potProcess(old)==snap.pid&&!IsHungAppWindow(old)&&IsWindowVisible(old))ShowWindow(old,SW_HIDE);
        snap.shown=false;finish();return;
    }
    if(snap.window&&snap.window!=target)freePlayer();
    auto pot=reinterpret_cast<HWND>(target);
    if(pot&&IsHungAppWindow(pot)){finish();return;}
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
        if(resumeFrame(pot,wp,snap.style,snap.exStyle,snap.originalRegion))
            snap.placement=QByteArray(reinterpret_cast<const char*>(&wp),sizeof(wp));
        saveFrame(home,pot,wp,snap.style,snap.exStyle,snap.originalRegion);
        if(IsIconic(pot)||IsZoomed(pot))ShowWindowAsync(pot,SW_SHOWNOACTIVATE);
        SetWindowLongPtrW(pot,GWL_STYLE,snap.style&~qintptr(WS_CAPTION|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX));
        SetWindowLongPtrW(pot,GWL_EXSTYLE,(snap.exStyle|WS_EX_TOOLWINDOW)&~qintptr(WS_EX_APPWINDOW));
        snap.window=target;snap.placed={};
    }
    const qreal ratio=primary->devicePixelRatio();
    const QRect picture=physicalRect(primary,snap.area);
    RECT now{};GetWindowRect(pot,&now);
    const QRect current(now.left,now.top,now.right-now.left,now.bottom-now.top);
    // PotPlayer's own fullscreen or maximize: leave it alone until it comes back.
    MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(pot,MONITOR_DEFAULTTONEAREST),&monitor);
    const auto &m=monitor.rcMonitor;
    const bool wasFull=snap.full;
    snap.full=IsZoomed(pot)||(current!=snap.placed&&now.left<=m.left&&now.top<=m.top&&now.right>=m.right&&now.bottom>=m.bottom);
    const bool mainVisible=primary->isVisible()&&primary->visibility()!=QWindow::Minimized;
    if(snap.area.isEmpty()||!mainVisible){
        // Only page changes can reuse the last valid crop. Minimize/tray,
        // unplaced players and masking failures still require a real hide.
        if(IsWindowVisible(pot)&&(!mainVisible||snap.full||snap.clip.isNull()||!maskPicture(pot)))
            ShowWindow(pot,SW_HIDE);
        snap.shown=false;finish();return;
    }
    if(snap.full){
        if(!snap.clip.isNull()){restoreRegion(pot,snap.originalRegion);snap.clip={};}
        if(!IsWindowVisible(pot))SetWindowPos(pot,nullptr,0,0,0,0,
            SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
        snap.shown=IsWindowVisible(pot);finish();return;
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
        if(IsWindowVisible(pot))SetWindowPos(pot,nullptr,0,0,0,0,SWP_HIDEWINDOW|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        snap.shown=false;finish();return;
    }
    // The player redraws its entire skin and can discard its region on
    // WM_SIZE. Keep the same backing frame for a display's usable area.
    // A different monitor/DPI or a spanning window can still change it.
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
    QRect content=surface?physicalRect(primary,snap.content):picture;
    if(surface&&!snap.sizingSurface.isEmpty()&&primary->size()!=snap.sizingStart){
        // Keep the live video at its original physical size for the drag.
        // Pin it to the stationary edge where possible. A corner drag or
        // automatic column change can push the original completely outside
        // the picture, so keep the largest possible intersection on screen.
        content=snap.sizingSurface;
        auto pin=[](int pos,int low,int high){
            return qBound(qMin(low,high),pos,qMax(low,high));
        };
        content.moveLeft(pin(content.left(),picture.left(),picture.right()+1-content.width()));
        content.moveTop(pin(content.top(),picture.top(),picture.bottom()+1-content.height()));
    }
    QRect viewport=content;
    MONITORINFO host{};host.cbSize=sizeof(host);
    if(surface&&GetMonitorInfoW(MonitorFromWindow(main,MONITOR_DEFAULTTONEAREST),&host)){
        const auto &r=host.rcWork;
        // Leave enough space above and below that this frame cannot be
        // mistaken for the player's own fullscreen window.
        const int w=qMax(content.width(),int(r.right-r.left));
        const int h=qMax(content.height(),int(r.bottom-r.top)-qRound(80*ratio));
        viewport=QRect(qBound(content.right()+1-w,int(r.left),content.left()),
                       qBound(content.bottom()+1-h,int(r.top)+qRound(60*ratio),content.top()),w,h);
    }
    const QRect wanted=viewport.marginsAdded(snap.chrome);
    const QRect clip=picture.intersected(content).translated(-wanted.topLeft());
    // Never grow a cutout past the actual child. Its window belongs to
    // another process and may acknowledge a resize one frame later.
    auto childClip=[&]{
        RECT r{},p{};
        if(!GetWindowRect(surface,&r)||!GetWindowRect(pot,&p))return QRect();
        return QRect(r.left-p.left,r.top-p.top,r.right-r.left,r.bottom-r.top);
    };
    const bool hidden=!IsWindowVisible(pot);
    RECT bounds{};
    const bool masked=GetWindowRgnBox(pot,&bounds)==NULLREGION;
    const bool initial=snap.placed.isNull();
    if(surface&&current!=wanted&&!hidden&&!masked){
        const auto safe=clip.intersected(childClip());
        if(!applyClip(pot,safe))maskPicture(pot);
    }
    HWND above=GetWindow(main,GW_HWNDPREV);
    const bool reorder=above!=pot;
    UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
    if(!reorder)flags|=SWP_NOZORDER;
    if(current.topLeft()==wanted.topLeft())flags|=SWP_NOMOVE;
    if(current.size()==wanted.size())flags|=SWP_NOSIZE;
    if(initial)flags|=SWP_FRAMECHANGED;
    if(reorder||current!=wanted||initial)
        SetWindowPos(pot,reorder?(above?above:HWND_TOP):nullptr,wanted.x(),wanted.y(),wanted.width(),wanted.height(),flags);
    snap.placed=wanted;
    bool ready=true;
    QRect safe=clip;
    if(surface){
        const QRect goal=content.translated(-wanted.topLeft());
        const auto child=childClip();
        if(child!=goal){
            safe=clip.intersected(child);
            if(!masked&&!hidden&&!initial&&!applyClip(pot,safe))maskPicture(pot);
            POINT client{};ClientToScreen(pot,&client);
            placeSurface(surface,goal.translated(wanted.topLeft()-QPoint(client.x,client.y)));
            // Give the queued position change a bounded chance to land
            // before painting the expanded region. Never wait indefinitely.
            if(childClip()!=goal)SendMessageTimeoutW(surface,WM_NULL,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,4,nullptr);
            const auto actual=childClip();
            ready=actual==goal;
            safe=ready?clip:clip.intersected(actual);
        }
    }
    if(!ready&&(masked||hidden||initial))safe={};
    const bool cropped=applyClip(pot,safe);
    if(cropped&&!safe.isEmpty())snap.clip=safe;
    else if(!cropped||snap.clip.isNull())snap.clip=clip;
    if(!cropped&&!maskPicture(pot))ShowWindow(pot,SW_HIDE);
    if(hidden&&ready&&cropped&&!safe.isEmpty())
        SetWindowPos(pot,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_SHOWWINDOW|SWP_NOACTIVATE);
    snap.shown=cropped&&!safe.isEmpty()&&IsWindowVisible(pot);
    if((!ready||!cropped)&&!snap.retry){
        snap.retry=true;
        QTimer::singleShot(8,this,[this]{
            // At most one fast follow-up. A stalled foreign renderer
            // must fall back to the regular placement heartbeat.
            if(snap.held&&!snap.area.isEmpty())placePlayer();
            snap.retry=false;
        });
    }
    finish();

#endif
}

void Desktop::closeEmbeddedPlayer(){
#ifdef Q_OS_WIN
    const auto handle=snap.window;
    auto pot=reinterpret_cast<HWND>(handle);
    const auto pid=snap.pid;
    if(!snap.held||!pid||handle!=embedTarget().window||potProcess(pot)!=pid)return;
    releasePlayer();
    if(potProcess(pot)==pid)PostMessageW(pot,WM_CLOSE,0,0);
#endif
}

void Desktop::playerFullscreen() {
#ifdef Q_OS_WIN
    auto pot=reinterpret_cast<HWND>(embedTarget().window);
    const auto pid=potProcess(pot);if(!pid)return;
    // PotPlayer's own fullscreen keeps its OSD, subtitles, hotkeys and way out.
    // 10013 is its 全屏 menu command; the key below is the fallback for builds that ignore it.
    constexpr WPARAM fullscreenCommand=10013,sendKey=0x5010;
    const bool was=snap.full;
    SetForegroundWindow(pot);
    PostMessageW(pot,WM_COMMAND,fullscreenCommand,0);
    QTimer::singleShot(700,this,[this,pot,pid,was]{
        if(potProcess(pot)!=pid||embedTarget().window!=quintptr(pot))return;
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
