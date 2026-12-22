#include "desktop.h"
#include "chatlog.h"
#include <QGuiApplication>
#include <QScreen>
#include <QCursor>
#include <QQuickWindow>
#include <QAbstractNativeEventFilter>
#include <QInputMethod>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
const QVariantMap defaults{
    {"danmaku",true},{"emoji",true},{"size",26},{"opacity",85},{"speed",3},
    {"region",0},{"lanes",0},{"stroke",1},{"avoid",true},{"subtitles",true},{"names",false},
    {"marks",QStringList{"🍿","🍅","😂","👏","😮","😭","😱","❤️"}},
    {"right",false},{"level",.5},{"key",QString()}
};
QString defaultKey(){
#ifdef Q_OS_WIN
    const SHORT key=VkKeyScanExW(L'`',GetKeyboardLayout(0));
    if(key!=-1&&!HIBYTE(key))return "`";
#endif
    return {};
}
#ifdef Q_OS_WIN
QPointer<QWindow> inputPanel;
HWND previousWindow=nullptr;
bool panelForeground(HWND win){
    return win&&inputPanel&&inputPanel->isVisible()&&win==reinterpret_cast<HWND>(inputPanel->winId());
}
// These bindings belong only to the current playback window. The global
// shortcut service intentionally never sees unmodified interaction keys.
class MovieKeys final:public QObject,public QAbstractNativeEventFilter {
    QSet<int> ids;
    HWINEVENTHOOK hook=nullptr;
    static inline MovieKeys *current=nullptr;
    static void CALLBACK foreground(HWINEVENTHOOK,DWORD,HWND window,LONG,LONG,DWORD,DWORD){
        if(current&&window!=current->owner)current->clear();
    }
public:
    HWND owner=nullptr;
    Desktop *desktop;
    int mode=-1;
    QString label;
    explicit MovieKeys(Desktop *d):QObject(d),desktop(d){
        current=this;
        qApp->installNativeEventFilter(this);
        hook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foreground,0,0,WINEVENT_OUTOFCONTEXT);
    }
    ~MovieKeys() override {
        clear();
        if(hook)UnhookWinEvent(hook);
        if(current==this)current=nullptr;
        if(qApp)qApp->removeNativeEventFilter(this);
    }
    void clear(){
        for(int id:std::as_const(ids))UnregisterHotKey(nullptr,id);
        ids.clear();mode=-1;owner=nullptr;
    }
    bool bind(int n,UINT vk){
        if(!RegisterHotKey(nullptr,6200+n,MOD_NOREPEAT,vk))return false;
        ids.insert(6200+n);return true;
    }
    void apply(HWND window,int next,const QString &key){
        if(!hook||!window||next<0){clear();return;}
        if(window==owner&&mode==next&&label==key)return;
        clear();owner=window;mode=next;label=key;
        if(mode==2){bind(27,VK_ESCAPE);return;}
        SHORT code=key.isEmpty()?-1:VkKeyScanExW(key.front().unicode(),GetKeyboardLayout(GetWindowThreadProcessId(window,nullptr)));
        const bool conflict=!key.isEmpty()&&(code==-1||HIBYTE(code)||!bind(0,LOBYTE(code)));
        if(mode==1){
            for(int i=1;i<=8;i++)bind(i,'0'+i);
            bind(13,VK_RETURN);bind(27,VK_ESCAPE);
        }
        if(desktop->interactionConflict!=conflict){
            desktop->interactionConflict=conflict;emit desktop->interactionChanged();
        }
    }
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        auto m=static_cast<MSG*>(raw);
        if(m->message!=WM_HOTKEY||!ids.contains(int(m->wParam)))return false;
        if(owner==GetForegroundWindow())emit desktop->interactionKey(int(m->wParam)-6200);
        return true;
    }
};
#endif
}
QVariantMap Desktop::interaction()const {
    auto result=defaults;
    result["key"]=defaultKey();
    for(auto it=result.begin();it!=result.end();++it){
        auto v=prefs.value("interaction/"+it.key(),it.value());
        if(v.convert(it.value().metaType()))it.value()=v;
    }
    // Older preferences used pixels/second and a boolean outline.
    int speed=result["speed"].toInt();
    if(speed>5)result["speed"]=qBound(1,qRound(speed/35.),5);
    result["size"]=qBound(16,result["size"].toInt(),40);
    result["level"]=qBound(.15,result["level"].toDouble(),.80);
    return result;
}
void Desktop::configureInteraction(QString key,QVariant value){
    if(key=="reset"){
        for(const auto &k:{"size","opacity","speed","region","lanes","stroke","avoid","subtitles","names"})
            prefs.remove(QString("interaction/")+k);
    }else{
        if(!defaults.contains(key))return;
        if(key=="marks"){
            auto marks=value.toStringList();
            if(marks.size()!=8||marks.removeDuplicates())return;
            for(const auto &mark:marks)if(!ChatLog::emoji(mark))return;
            value=marks;
        }else if(key=="size")value=qBound(16,value.toInt(),40);
        else if(key=="speed")value=qBound(1,value.toInt(),5);
        else if(key=="opacity")value=qBound(20,qRound(value.toInt()/5.)*5,100);
        else if(key=="region")value=qBound(0,value.toInt(),3);
        else if(key=="lanes")value=qBound(0,value.toInt(),12);
        else if(key=="stroke")value=qBound(0,value.toInt(),2);
        else if(key=="level")value=qBound(.15,value.toDouble(),.80);
        else if(key=="key"){
            QString k=value.toString().toLower();
            if(k.size()>1||(!k.isEmpty()&&(!k[0].isPrint()||k[0].isSpace()||k[0].isDigit())))return;
            value=k;interactionConflict=false;
        }else value=value.toBool();
        prefs.setValue("interaction/"+key,value);
        if(key=="emoji"&&!value.toBool())room.cancelEmoji();
    }
    emit interactionChanged();
}
void Desktop::videoKeys(int mode){
#ifdef Q_OS_WIN
    static QPointer<MovieKeys> keys;
    const HWND fg=GetForegroundWindow();
    const HWND pot=reinterpret_cast<HWND>(room.activePlayer().window);
    const bool main=primary&&snap.held&&snap.shown&&fg==reinterpret_cast<HWND>(primary->winId());
    if(!fg||!pot||mode<0||!room.online()||(fg!=pot&&!main)||
       (main&&QInputMethod::queryFocusObject(Qt::ImEnabled,{}).toBool())){
        if(keys)keys->clear();
        return;
    }
    if(!keys)keys=new MovieKeys(this);
    keys->apply(fg,mode,prefs.value("interaction/key",defaultKey()).toString());
#else
    Q_UNUSED(mode);
#endif
}
void Desktop::releaseMovieSurface(QWindow *window){
    auto surface=qobject_cast<QQuickWindow*>(window);
    if(!surface||surface->isVisible()||surface->objectName()!="moviePaint")return;
    // The 4K software backing store can otherwise survive a fullscreen exit.
    surface->setPersistentSceneGraph(false);
    surface->setPersistentGraphics(false);
    surface->releaseResources();
    surface->destroy();
}
void Desktop::videoInput(QWindow *panel,bool editing){
#ifdef Q_OS_WIN
    if(!panel)return;
    const HWND win=reinterpret_cast<HWND>(panel->winId());
    if(editing){
        if(inputPanel!=panel)previousWindow=GetForegroundWindow();
        inputPanel=panel;videoKeys(-1);
        SetWindowLongPtrW(win,GWL_EXSTYLE,GetWindowLongPtrW(win,GWL_EXSTYLE)&~WS_EX_NOACTIVATE);
        SetForegroundWindow(win);SetFocus(win);
    }else{
        SetWindowLongPtrW(win,GWL_EXSTYLE,GetWindowLongPtrW(win,GWL_EXSTYLE)|WS_EX_NOACTIVATE);
        if(inputPanel==panel){
            if(GetForegroundWindow()==win&&previousWindow&&IsWindow(previousWindow))SetForegroundWindow(previousWindow);
            inputPanel=nullptr;previousWindow=nullptr;
        }
    }
#else
    Q_UNUSED(panel);Q_UNUSED(editing);
#endif
}
QVariantMap Desktop::videoArea()const{
#ifdef Q_OS_WIN
    // Read-only observation. Never reparent, resize or capture the renderer.
    const auto bound=room.activePlayer();
    const auto pot=reinterpret_cast<HWND>(bound.window);
    if(!room.online()||!pot||!IsWindowVisible(pot)||IsIconic(pot)||!snapAvailable())return {};
    const HWND fg=GetForegroundWindow()?GetForegroundWindow():GetActiveWindow();
    const bool main=primary&&fg==reinterpret_cast<HWND>(primary->winId());
    if(fg!=pot&&!(main&&snap.held&&!snap.full)&&!panelForeground(fg))return {};
    RECT frame{};
    if(!GetWindowRect(pot,&frame))return {};
    MONITORINFO mi{sizeof(mi)};
    if(!GetMonitorInfoW(MonitorFromWindow(pot,MONITOR_DEFAULTTONEAREST),&mi))return {};
    bool full=snap.full||(frame.left<=mi.rcMonitor.left&&frame.top<=mi.rcMonitor.top&&
        frame.right>=mi.rcMonitor.right&&frame.bottom>=mi.rcMonitor.bottom&&!IsZoomed(pot));
    RECT r{};
    if(snap.held&&!full){
        if(!snap.shown||snap.window!=bound.window||GetWindowRgnBox(pot,&r)!=SIMPLEREGION)return {};
        OffsetRect(&r,frame.left,frame.top);
    }else{
        if(fg!=pot&&primary&&fg==reinterpret_cast<HWND>(primary->winId()))return {};
        bool found=false;
        for(auto h=GetWindow(pot,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT)){
            wchar_t cls[64]{};
            if(!IsWindowVisible(h)||!GetClassNameW(h,cls,64)||wcsncmp(cls,L"AfxWnd",6))continue;
            RECT candidate{};
            if(!GetWindowRect(h,&candidate)||candidate.right-candidate.left<160||candidate.bottom-candidate.top<90)continue;
            if(!found||(candidate.right-candidate.left)*(candidate.bottom-candidate.top)>(r.right-r.left)*(r.bottom-r.top)){
                r=candidate;found=true;
            }
        }
        if(!found&&!full)return {};
        if(!found)r=frame;
    }
    if(!IntersectRect(&r,&r,&frame)||r.right-r.left<160||r.bottom-r.top<90)return {};
    auto screen=QGuiApplication::primaryScreen();
    for(auto s:QGuiApplication::screens())if(s->geometry().topLeft()==QPoint(mi.rcMonitor.left,mi.rcMonitor.top))screen=s;
    if(!screen)return {};
    const auto scale=screen->devicePixelRatio();
    auto origin=screen->geometry().topLeft();
    QRect area(origin.x()+qRound((r.left-origin.x())/scale),origin.y()+qRound((r.top-origin.y())/scale),
               qRound((r.right-r.left)/scale),qRound((r.bottom-r.top)/scale));
    QUERY_USER_NOTIFICATION_STATE state{};
    if(full&&fg==pot&&SUCCEEDED(SHQueryUserNotificationState(&state))&&state==QUNS_RUNNING_D3D_FULL_SCREEN)
        return {{"exclusive",true},{"full",true}};
    const auto mouse=QCursor::pos()-area.topLeft();
    const int top=full?qMax(0,qRound((r.top-frame.top)/scale)):0;
    const int bottom=full?qMax(0,qRound((frame.bottom-r.bottom)/scale)):0;
    return {{"x",area.x()},{"y",area.y()},{"w",area.width()},{"h",area.height()},{"full",full},
            {"mx",mouse.x()},{"my",mouse.y()},{"embedded",snap.held},{"down",bool(GetAsyncKeyState(VK_LBUTTON)&0x8000)},
            {"top",full&&!top?48:0},{"bottom",full&&!bottom?64:0}};
#else
    return {};
#endif
}
