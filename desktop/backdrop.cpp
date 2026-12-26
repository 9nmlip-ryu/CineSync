#include "backdrop.h"
#include <QGuiApplication>
#include <QOperatingSystemVersion>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <utility>
#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#include <QFileInfo>
#include <QLibrary>
#include <windows.h>
#include <dcomp.h>
#include <hstring.h>
#include <inspectable.h>

// Windows.UI.Composition by its binary interface: the headers of MinGW do not have it.
// The numbers are places in the tables of functions, counted from the first own function.
namespace {
constexpr GUID idCompositor{0xb403ca50,0x7f8c,0x4e83,{0x98,0x5f,0xcc,0x45,0x06,0x00,0x36,0xd8}};
constexpr GUID idCompositor3{0xc9dd8ef0,0x6eb1,0x4e3c,{0xa6,0x58,0x67,0x5d,0x9c,0x64,0xd4,0xab}};
constexpr GUID idDesktopInterop{0x29e691fa,0x4567,0x4dca,{0xb3,0x19,0xd0,0xf2,0x07,0xeb,0x68,0x07}};
constexpr GUID idTarget{0xa1bea8ba,0xd726,0x4663,{0x81,0x29,0x6b,0x5e,0x79,0x27,0xff,0xa6}};
constexpr GUID idVisual{0x117e202d,0xa859,0x4c89,{0x87,0x3b,0xc2,0xaa,0x56,0x67,0x88,0xe3}};
constexpr GUID idVisual2{0x3052b611,0x56c3,0x4c3e,{0x8b,0xf3,0xf6,0xe1,0xad,0x47,0x3f,0x06}};
constexpr GUID idBrush{0xab0d7608,0x30c0,0x40e9,{0xb5,0x68,0xb6,0x0a,0x6b,0xd1,0xfb,0x46}};
constexpr GUID idParameterFactory{0xb3d9f276,0xaba3,0x4724,{0xac,0xf3,0xd0,0x39,0x74,0x64,0xdb,0x1c}};
constexpr GUID idEffect{0xcb51c0ce,0x8fe6,0x4636,{0xb2,0x02,0x86,0x1f,0xaa,0x07,0xd8,0xf3}};
constexpr GUID idEffectSource{0x2d8f9ddc,0x4339,0x4eb9,{0x92,0x16,0xf9,0xde,0xb7,0x56,0x58,0xa2}};
constexpr GUID idEffectInterop{0x2fc57384,0xa068,0x44d7,{0xa3,0x31,0x30,0x98,0x2f,0xcf,0x71,0x77}};
constexpr GUID idValues{0x629bdbc8,0xd932,0x4ff4,{0x96,0xb9,0x8d,0x96,0xc5,0xc1,0xe8,0x58}};
constexpr GUID idClosable{0x30d5a829,0x7fa4,0x4026,{0x83,0xbb,0xd7,0x5b,0xae,0x4e,0xa9,0x9e}};
constexpr GUID idGaussianBlur{0x1feb6d69,0x2fe6,0x4ac9,{0x8c,0x58,0x1d,0x7f,0x93,0xe7,0xa6,0xa5}};
constexpr GUID idUnknown{0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
constexpr GUID idInspectable{0xaf86e2e0,0xb12d,0x4c6a,{0x9c,0x5a,0xd7,0xaa,0x65,0x10,0x1e,0x90}};
constexpr GUID idComposition{0xc37ea93a,0xe7aa,0x450d,{0xb1,0x6f,0x97,0x46,0xcb,0x04,0x07,0xf3}};
constexpr GUID idSaver{0xe00958c0,0xc213,0x4ace,{0xac,0x77,0xfe,0xcc,0xed,0x2e,0xee,0xa5}};

constexpr int plain=3,winrt=6;          // functions every interface of the two kinds begins with
template<class... A> HRESULT call(IUnknown *object,int place,A... a){
    using Function=HRESULT(STDMETHODCALLTYPE*)(IUnknown*,A...);
    return object?reinterpret_cast<Function>((*reinterpret_cast<void***>(object))[place])(object,a...):E_POINTER;
}
// A reference that is counted.
struct Ref {
    IUnknown *it=nullptr;
    Ref()=default;
    Ref(Ref &&other)noexcept:it(std::exchange(other.it,nullptr)){}
    Ref &operator=(Ref &&other)noexcept{std::swap(it,other.it);return *this;}
    ~Ref(){drop();}
    void drop(){if(auto old=std::exchange(it,nullptr))old->Release();}
    operator IUnknown*()const{return it;}
    IUnknown **out(){drop();return &it;}
    Ref as(const GUID &id)const{Ref r;if(it)it->QueryInterface(id,reinterpret_cast<void**>(&r.it));return r;}
};
struct Text {
    HSTRING it=nullptr;
    explicit Text(const wchar_t *value){
        using Create=HRESULT(WINAPI*)(const wchar_t*,UINT32,HSTRING*);
        static const auto create=reinterpret_cast<Create>(QLibrary::resolve("combase","WindowsCreateString"));
        if(create)create(value,UINT32(wcslen(value)),&it);
    }
    ~Text(){
        using Delete=HRESULT(WINAPI*)(HSTRING);
        static const auto drop=reinterpret_cast<Delete>(QLibrary::resolve("combase","WindowsDeleteString"));
        if(it&&drop)drop(it);
    }
};
Ref factory(const wchar_t *name,const GUID &id){
    using Get=HRESULT(WINAPI*)(HSTRING,REFIID,void**);
    static const auto get=reinterpret_cast<Get>(QLibrary::resolve("combase","RoGetActivationFactory"));
    Ref r;if(get)get(Text(name).it,id,reinterpret_cast<void**>(&r.it));
    return r;
}

struct EffectSource:IInspectable {};
struct Effect:IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Name(HSTRING *)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Name(HSTRING)=0;
};
struct EffectInterop:IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetEffectId(GUID *)=0;
    virtual HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR,UINT *,int *)=0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT *)=0;
    virtual HRESULT STDMETHODCALLTYPE GetProperty(UINT,IUnknown **)=0;
    virtual HRESULT STDMETHODCALLTYPE GetSource(UINT,IUnknown **)=0;
    virtual HRESULT STDMETHODCALLTYPE GetSourceCount(UINT *)=0;
};
// Direct2D's Gaussian blur, described for the compositor.
struct Blur final:Effect,EffectSource,EffectInterop {
    Blur(float size,Ref source):size(size),source(std::move(source)),values(factory(L"Windows.Foundation.PropertyValue",idValues)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **out)override{
        if(id==idUnknown||id==idInspectable||id==idEffect)*out=static_cast<Effect*>(this);
        else if(id==idEffectSource)*out=static_cast<EffectSource*>(this);
        else if(id==idEffectInterop)*out=static_cast<EffectInterop*>(this);
        else{*out=nullptr;return E_NOINTERFACE;}
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++count;}
    ULONG STDMETHODCALLTYPE Release()override{const ULONG left=--count;if(!left)delete this;return left;}
    HRESULT STDMETHODCALLTYPE GetIids(ULONG *n,IID **ids)override{*n=0;*ids=nullptr;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING *name)override{*name=nullptr;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel *level)override{*level=BaseTrust;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_Name(HSTRING *name)override{*name=nullptr;return S_OK;}
    HRESULT STDMETHODCALLTYPE put_Name(HSTRING)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID *id)override{*id=idGaussianBlur;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR,UINT *,int *)override{return E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT *n)override{*n=3;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetProperty(UINT which,IUnknown **value)override{
        if(which==0)return call(values,winrt+8,size,value);
        if(which<3)return call(values,winrt+5,UINT32(which==1?0:1),value); // fast; the edge repeats
        return E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE GetSource(UINT which,IUnknown **out)override{
        if(which)return E_INVALIDARG;
        source.it->AddRef();*out=source.it;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT *n)override{*n=1;return S_OK;}
private:
    ~Blur()=default;
    std::atomic<ULONG> count=1;float size;Ref source,values;
};

// A window has two layers for composition, and what is drawn on the lower one covers its
// own drawing. Qt asks for the lower layer. For this one window it gets the upper one, so
// that the backdrop fits below.
using MakeTarget=HRESULT(STDMETHODCALLTYPE*)(IDCompositionDevice*,HWND,BOOL,IDCompositionTarget**);
MakeTarget makeTarget=nullptr;
std::atomic<HWND> lifted=nullptr;
std::atomic<Backdrop*> owner=nullptr;
std::atomic<DWORD> own=0;                // the thread that makes the lower one
void (*seatTaken)(Backdrop*)=nullptr;
HRESULT STDMETHODCALLTYPE upperTarget(IDCompositionDevice *device,HWND window,BOOL top,IDCompositionTarget **target){
    if(own==GetCurrentThreadId()||window!=lifted.load())return makeTarget(device,window,top,target);
    const HRESULT made=makeTarget(device,window,TRUE,target);
    if(SUCCEEDED(made))if(auto it=owner.load())seatTaken(it);
    return made;
}
bool liftTargets(){
    if(makeTarget)return true;
    using Create=HRESULT(WINAPI*)(IUnknown*,REFIID,void**);
    const auto create=reinterpret_cast<Create>(QLibrary::resolve("dcomp","DCompositionCreateDevice"));
    static IUnknown *held=nullptr;      // keeps the table in place until the process ends
    if(!create||FAILED(create(nullptr,idComposition,reinterpret_cast<void**>(&held))))return false;
    const auto table=*reinterpret_cast<void***>(held);
    DWORD before=0;
    if(!VirtualProtect(table+6,sizeof(void*),PAGE_READWRITE,&before))return false;
    makeTarget=reinterpret_cast<MakeTarget>(table[6]);table[6]=reinterpret_cast<void*>(&upperTarget);
    VirtualProtect(table+6,sizeof(void*),before,&before);
    return true;
}
void attribute(HWND window,DWORD which,DWORD value){
    using Set=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
    static const auto set=reinterpret_cast<Set>(QLibrary::resolve("dwmapi","DwmSetWindowAttribute"));
    if(set)set(window,which,&value,sizeof(value));
}
struct Pair {float x,y;};

// Another program fills a whole display: exclusive or borderless, a game or a film.
bool fullScreen(HWND w,HWND film){
    DWORD pid=0;
    if(!w||w==film||!GetWindowThreadProcessId(w,&pid)||pid==GetCurrentProcessId())return false;
    if(!IsWindowVisible(w)||IsIconic(w))return false;
    RECT r{};MONITORINFO m{};m.cbSize=sizeof m;
    if(!GetWindowRect(w,&r)||!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&m))return false;
    const auto &all=m.rcMonitor;
    if(r.left>all.left||r.top>all.top||r.right<all.right||r.bottom<all.bottom)return false;
    // Maximised with a task bar that hides itself is as large, but keeps its frame.
    const auto style=GetWindowLongPtrW(w,GWL_STYLE);
    if(IsZoomed(w)&&(style&(WS_CAPTION|WS_THICKFRAME)))return false;
    if(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)return false;
    // Desktop, start menu, search, lock screen and the picture snipping cover a display too.
    const HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return true;
    wchar_t path[1024]={};DWORD size=1023;
    const bool named=QueryFullProcessImageNameW(process,0,path,&size);CloseHandle(process);
    static const QStringList shell{"explorer.exe","startmenuexperiencehost.exe","searchhost.exe","searchapp.exe",
        "shellexperiencehost.exe","shellhost.exe","lockapp.exe","logonui.exe","screenclippinghost.exe","snippingtool.exe","textinputhost.exe"};
    return !named||!shell.contains(QFileInfo(QString::fromWCharArray(path)).fileName().toLower());
}
Backdrop *watcher=nullptr;
void (*foregroundMoved)(Backdrop*)=nullptr;
void CALLBACK foreground(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD){if(watcher)foregroundMoved(watcher);}
}

struct Backdrop::System final:QAbstractNativeEventFilter {
    explicit System(Backdrop &owner):desk(owner){qApp->installNativeEventFilter(this);}
    ~System()override{
        if(qApp)qApp->removeNativeEventFilter(this);
        watch(false);
        if(power)UnregisterPowerSettingNotification(power);
    }
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        const auto m=static_cast<MSG*>(raw);
        if(m->message==WM_SETTINGCHANGE&&m->lParam&&!wcscmp(reinterpret_cast<const wchar_t*>(m->lParam),L"ImmersiveColorSet"))
            QTimer::singleShot(0,&desk,[this]{desk.surroundings();});
        else if(m->message==WM_DPICHANGED&&m->hwnd==handle)
            QTimer::singleShot(0,&desk,[this]{desk.follow();});
        else if(m->message==WM_POWERBROADCAST&&m->wParam==PBT_POWERSETTINGCHANGE&&m->lParam){
            const auto s=reinterpret_cast<const POWERBROADCAST_SETTING*>(m->lParam);
            if(s->PowerSetting==idSaver&&s->DataLength>=sizeof(DWORD)){
                saver=*reinterpret_cast<const DWORD*>(s->Data)!=0;
                QTimer::singleShot(0,&desk,[this]{desk.surroundings();});
            }
        }
        return false;
    }
    void watch(bool on){
        if(on==!!hook)return;
        if(on)hook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foreground,0,0,WINEVENT_OUTOFCONTEXT);
        else{UnhookWinEvent(hook);hook=nullptr;}
    }
    // The compositor stays once it is made; only the target draws.
    bool compose(){
        if(compositor)return true;
        struct Options {DWORD size;int thread,apartment;};
        using Create=HRESULT(WINAPI*)(Options,IUnknown**);
        const auto create=reinterpret_cast<Create>(QLibrary::resolve("CoreMessaging","CreateDispatcherQueueController"));
        static IUnknown *queue=nullptr;     // for this thread, until the process ends; fails when there is one
        if(create&&!queue)create({sizeof(Options),2,0},&queue);
        using Activate=HRESULT(WINAPI*)(HSTRING,IUnknown**);
        const auto activate=reinterpret_cast<Activate>(QLibrary::resolve("combase","RoActivateInstance"));
        Ref made;
        if(!activate||FAILED(activate(Text(L"Windows.UI.Composition.Compositor").it,made.out())))return false;
        compositor=made.as(idCompositor);
        return compositor;
    }
    Ref brush(float blur){
        Ref host,plainBrush;
        if(FAILED(call(compositor.as(idCompositor3),winrt+0,host.out())))return {};
        plainBrush=host.as(idBrush);
        if(blur<=0)return plainBrush;
        const Text name(L"behind");
        Ref parameter,effects,made;
        if(FAILED(call(factory(L"Windows.UI.Composition.CompositionEffectSourceParameter",idParameterFactory),winrt+0,name.it,parameter.out())))return {};
        Ref description;description.it=static_cast<Effect*>(new Blur(blur,parameter.as(idEffectSource)));
        if(FAILED(call(compositor,winrt+5,description.it,effects.out()))||FAILED(call(effects,winrt+0,made.out())))return {};
        if(FAILED(call(made,winrt+1,name.it,plainBrush.it)))return {};
        return made.as(idBrush);
    }
    bool start(HWND window,float blur){
        if(!compose())return false;
        if(!target){
            attribute(window,38,1);         // no material of Windows' own
            attribute(window,17,1);         // the backdrop may show what is behind the window
            Ref made;
            own=GetCurrentThreadId();
            const HRESULT done=call(compositor.as(idDesktopInterop),plain+0,window,BOOL(FALSE),made.out());
            own=0;
            if(FAILED(done))return false;
            target=made.as(idTarget);
            if(FAILED(call(compositor,winrt+16,sprite.out()))||
               FAILED(call(sprite.as(idVisual2),winrt+5,Pair{1,1}))||
               FAILED(call(target,winrt+1,sprite.as(idVisual).it)))return false;
            size=-1;
        }
        if(blur!=size){
            const Ref paint=brush(blur);
            if(!paint||FAILED(call(sprite,winrt+1,paint.it)))return false;
            size=blur;
        }
        return true;
    }
    void stop(HWND window){
        if(!target)return;
        call(target,winrt+1,static_cast<IUnknown*>(nullptr));
        call(target.as(idClosable),winrt+0);
        call(sprite.as(idClosable),winrt+0);
        sprite.drop();target.drop();
        if(window)attribute(window,17,0);
    }
    Backdrop &desk;
    HWINEVENTHOOK hook=nullptr;HPOWERNOTIFY power=nullptr;
    HWND handle=nullptr;
    bool saver=false;
    float size=-1;
    Ref compositor,target,sprite;
};
#else
struct Backdrop::System {};
#endif

Backdrop::Backdrop(QObject *parent):QObject(parent){
    // A browser goes full screen without a change of the window in use.
    glance.setInterval(1000);glance.setTimerType(Qt::VeryCoarseTimer);
    connect(&glance,&QTimer::timeout,this,&Backdrop::look);
}
Backdrop::~Backdrop(){
#ifdef Q_OS_WIN
    if(owner==this){owner=nullptr;lifted=nullptr;}
    if(watcher==this)watcher=nullptr;
    if(system){
        system->stop(nullptr);
        system->compositor.it=nullptr;      // goes with the process, in an order of Windows' own
    }
#endif
}
QString Backdrop::reason()const{
    if(able())return {};
#ifdef Q_OS_WIN
    if(QOperatingSystemVersion::current()<QOperatingSystemVersion::Windows11)return "真实透出需要 Windows 11，现在显示柔光。";
    if(!effects)return "Windows 的“透明效果”关着，现在显示柔光。可以在 Windows 设置的“个性化 > 颜色”里打开。";
    if(saving)return "Windows 正在省电，现在显示柔光，结束省电后自动恢复。";
    return "这台电脑的图形组件不支持真实透出，现在显示柔光。";
#else
    return "真实透出需要 Windows 11，现在显示柔光。";
#endif
}
void Backdrop::adopt(QQuickWindow *shell){
    window=shell;
#ifdef Q_OS_WIN
    const auto windows=qApp->platformName()=="windows"&&QOperatingSystemVersion::current()>=QOperatingSystemVersion::Windows11;
    if(!shell||shell->handle()||!windows||QQuickWindow::graphicsApi()!=QSGRendererInterface::Direct3D11||!liftTargets())return;
    clear=true;
    emit changed();                         // the colour of the window becomes transparent
    if(shell->requestedFormat().alphaBufferSize()<8){clear=false;emit changed();return;}
    // Without the opaque surface every window has by itself. Only for this window: dialogs draw on theirs.
    const char *name="QT_QPA_DISABLE_REDIRECTION_SURFACE";
    const auto before=qgetenv(name);
    qputenv(name,"1");shell->create();
    if(before.isEmpty())qunsetenv(name);else qputenv(name,before);
    system=std::make_unique<System>(*this);
    system->handle=reinterpret_cast<HWND>(shell->winId());
    seatTaken=[](Backdrop *it){QMetaObject::invokeMethod(it,[it]{
        if(it->seated)return;
        it->seated=true;emit it->changed();it->follow();
    },Qt::QueuedConnection);};
    foregroundMoved=[](Backdrop *it){it->look();QTimer::singleShot(150,it,&Backdrop::look);};
    owner=this;watcher=this;lifted=system->handle;
    system->power=RegisterPowerSettingNotification(system->handle,&idSaver,DEVICE_NOTIFY_WINDOW_HANDLE);
    connect(shell,&QWindow::visibilityChanged,this,&Backdrop::follow);
    connect(shell,&QObject::destroyed,this,[this]{lifted=nullptr;system->handle=nullptr;system->stop(nullptr);});
    // Not seen before it has a picture: without its opaque surface only its shadow would be there.
    attribute(system->handle,13,1);
    const auto seen=[this]{if(std::exchange(cloaked,false)&&system->handle)attribute(system->handle,13,0);};
    cloaked=true;
    connect(shell,&QQuickWindow::frameSwapped,this,seen,Qt::ConnectionType(Qt::QueuedConnection|Qt::SingleShotConnection));
    connect(shell,&QWindow::visibleChanged,this,[this,seen](bool on){if(on&&cloaked)QTimer::singleShot(1000,this,seen);});
    surroundings();
#endif
}
void Backdrop::surroundings(){
#ifdef Q_OS_WIN
    DWORD on=1,size=sizeof on;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&on,&size);
    const bool now=on!=0;
    if(now!=effects||system->saver!=saving){effects=now;saving=system->saver;emit changed();}
    follow();
#endif
}
void Backdrop::follow(){
    const bool before=shown;
    if(pretended||!clear){shown=pretended&&wanted;if(shown!=before)emit runs();return;}
#ifdef Q_OS_WIN
    const bool visible=window&&window->isVisible()&&window->visibility()!=QWindow::Minimized;
    const bool watch=visible&&chosen&&able();
    system->watch(watch);
    if(watch!=glance.isActive()){
        if(watch){glance.start();QTimer::singleShot(0,this,&Backdrop::look);}else glance.stop();
    }
    if(wanted&&visible&&able()){
        static constexpr float soft[]{0,30,60};
        shown=system->start(system->handle,soft[softness]*float(window->effectiveDevicePixelRatio()));
        if(!shown){
            system->stop(system->handle);broken=true;
            if(before)emit runs();
            QMetaObject::invokeMethod(this,&Backdrop::changed,Qt::QueuedConnection);
            return;
        }
    }else{system->stop(system->handle);shown=false;}
#endif
    if(shown!=before)emit runs();
}
void Backdrop::look(){
#ifdef Q_OS_WIN
    const HWND now=GetForegroundWindow();
    if(!now||!system)return;                // between two windows
    const bool next=glance.isActive()&&fullScreen(now,reinterpret_cast<HWND>(companion?companion():0));
    if(next!=covered){covered=next;emit changed();}
#endif
}
void Backdrop::setChosen(bool on){
    if(on==chosen)return;
    chosen=on;emit asked();follow();
}
void Backdrop::setWanted(bool on){
    if(on==wanted)return;
    wanted=on;emit asked();follow();
}
void Backdrop::setSoftness(int level){
    level=qBound(0,level,2);
    if(level==softness)return;
    softness=level;emit asked();follow();
}
void Backdrop::pretend(bool can,bool full){pretended=can;covered=full;emit changed();follow();}
