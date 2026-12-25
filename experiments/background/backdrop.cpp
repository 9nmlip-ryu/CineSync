#define BACKDROP_BUILD
#include <unknwn.h>
#include "backdrop.h"
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <dcomp.h>
#include <dispatcherqueue.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <tlhelp32.h>
#include <windows.graphics.effects.interop.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <string>
#include <vector>

namespace fx=winrt::Windows::Graphics::Effects;
namespace ui=winrt::Windows::UI::Composition;
namespace abi=ABI::Windows::Graphics::Effects;

namespace {
// Direct2D's Gaussian blur, described for the compositor.
struct Blur:winrt::implements<Blur,fx::IGraphicsEffect,fx::IGraphicsEffectSource,abi::IGraphicsEffectD2D1Interop> {
    Blur(float size,fx::IGraphicsEffectSource const &from):size(size),from(from){}
    winrt::hstring Name()const{return name;}
    void Name(winrt::hstring const &value){name=value;}
    IFACEMETHODIMP GetEffectId(GUID *id)noexcept override{*id=CLSID_D2D1GaussianBlur;return S_OK;}
    IFACEMETHODIMP GetNamedPropertyMapping(LPCWSTR,UINT *,abi::GRAPHICS_EFFECT_PROPERTY_MAPPING *)noexcept override{return E_INVALIDARG;}
    IFACEMETHODIMP GetPropertyCount(UINT *count)noexcept override{*count=3;return S_OK;}
    IFACEMETHODIMP GetProperty(UINT index,ABI::Windows::Foundation::IPropertyValue **value)noexcept override try{
        using winrt::Windows::Foundation::PropertyValue;
        winrt::Windows::Foundation::IInspectable v{nullptr};
        if(index==0)v=PropertyValue::CreateSingle(size);
        else if(index==1)v=PropertyValue::CreateUInt32(D2D1_GAUSSIANBLUR_OPTIMIZATION_SPEED);
        else if(index==2)v=PropertyValue::CreateUInt32(D2D1_BORDER_MODE_HARD);
        else return E_BOUNDS;
        *value=static_cast<ABI::Windows::Foundation::IPropertyValue*>(winrt::detach_abi(v.as<winrt::Windows::Foundation::IPropertyValue>()));
        return S_OK;
    }catch(...){return winrt::to_hresult();}
    IFACEMETHODIMP GetSourceCount(UINT *count)noexcept override{*count=1;return S_OK;}
    IFACEMETHODIMP GetSource(UINT index,abi::IGraphicsEffectSource **source)noexcept override{
        if(index)return E_BOUNDS;
        auto copy=from;
        *source=static_cast<abi::IGraphicsEffectSource*>(winrt::detach_abi(copy));
        return S_OK;
    }
private:
    float size;fx::IGraphicsEffectSource from;winrt::hstring name{L"blur"};
};

// A window has two layers for composition, and what is drawn on the lower one covers the
// window's own drawing. Qt asks for the lower layer; it gets the upper one, so that the
// backdrop fits below.
using MakeTarget=HRESULT(STDMETHODCALLTYPE*)(IDCompositionDevice*,HWND,BOOL,IDCompositionTarget**);
MakeTarget makeTarget=nullptr;
bool own=false;
std::wstring story;             // who asked for which layer, for the check
HRESULT STDMETHODCALLTYPE upperTarget(IDCompositionDevice *device,HWND window,BOOL top,IDCompositionTarget **target){
    const HRESULT made=makeTarget(device,window,own?top:TRUE,target);
    wchar_t line[96];swprintf_s(line,L"%s target %s: %08lx; ",own?L"own":L"Qt",own?L"below":L"above",made);story+=line;
    return made;
}
winrt::com_ptr<IDCompositionDevice> held;
winrt::Windows::System::DispatcherQueueController queue{nullptr};
ui::Compositor compositor{nullptr};
ui::Desktop::DesktopWindowTarget target{nullptr};
HWND seat=nullptr;

void attribute(HWND window,DWORD which,DWORD value){DwmSetWindowAttribute(window,which,&value,sizeof(value));}
void accent(HWND window,int state){
    struct Policy{int state,flags;DWORD colour;int animation;} policy{state,0,0,0};
    struct Data{int attribute;void *data;ULONG size;} data{19,&policy,sizeof(policy)};
    using Set=BOOL(WINAPI*)(HWND,Data*);
    static const auto set=reinterpret_cast<Set>(GetProcAddress(GetModuleHandleW(L"user32"),"SetWindowCompositionAttribute"));
    if(set)set(window,&data);
}
ui::CompositionBrush brush(float blur,bool inner){
    const auto host=inner?compositor.CreateBackdropBrush():compositor.CreateHostBackdropBrush();
    if(blur<=0)return host;
    const auto effect=winrt::make<Blur>(blur,ui::CompositionEffectSourceParameter(L"behind"));
    const auto made=compositor.CreateEffectFactory(effect).CreateBrush();
    made.SetSourceParameter(L"behind",host);
    return made;
}

DWORD desktopManager(){
    DWORD session=0,found=0;ProcessIdToSessionId(GetCurrentProcessId(),&session);
    const HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    PROCESSENTRY32W e{sizeof(e)};
    for(BOOL on=Process32FirstW(list,&e);on;on=Process32NextW(list,&e)){
        DWORD s=0;
        if(!_wcsicmp(e.szExeFile,L"dwm.exe")&&ProcessIdToSessionId(e.th32ProcessID,&s)&&s==session)found=e.th32ProcessID;
    }
    CloseHandle(list);
    return found;
}
struct Meter {
    PDH_HQUERY query=nullptr;PDH_HCOUNTER gpu=nullptr,cpu=nullptr,ids=nullptr;
    DWORD dwm=0,self=GetCurrentProcessId();int cores=1;
    Meter(){
        SYSTEM_INFO s;GetSystemInfo(&s);cores=int(s.dwNumberOfProcessors);
        dwm=desktopManager();
        if(PdhOpenQueryW(nullptr,0,&query))return;
        if(PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&gpu))gpu=nullptr;
        if(PdhAddEnglishCounterW(query,L"\\Process(*)\\% Processor Time",0,&cpu))cpu=nullptr;
        if(PdhAddEnglishCounterW(query,L"\\Process(*)\\ID Process",0,&ids))ids=nullptr;
        PdhCollectQueryData(query);
    }
    std::vector<char> room;
    PDH_FMT_COUNTERVALUE_ITEM_W *all(PDH_HCOUNTER counter,DWORD &count){
        DWORD size=0;count=0;
        if(!counter||PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,&size,&count,nullptr)!=PDH_MORE_DATA)return nullptr;
        room.resize(size);
        const auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(room.data());
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,&size,&count,items)){count=0;return nullptr;}
        return items;
    }
    void read(BackdropLoad &load){
        load={-1,-1,-1,-1,-1};
        if(!query||PdhCollectQueryData(query))return;
        DWORD count=0;
        if(auto items=all(gpu,count)){
            load.gpuAll=load.gpuDwm=load.gpuSelf=0;
            for(DWORD i=0;i<count;++i){
                if(items[i].FmtValue.CStatus>PDH_CSTATUS_NEW_DATA||!wcsstr(items[i].szName,L"engtype_3D"))continue;
                const double v=items[i].FmtValue.doubleValue;const DWORD pid=wcstoul(items[i].szName+4,nullptr,10);
                load.gpuAll+=v;if(pid==dwm)load.gpuDwm+=v;if(pid==self)load.gpuSelf+=v;
            }
        }
        std::vector<DWORD> pids;
        if(auto items=all(ids,count))for(DWORD i=0;i<count;++i)pids.push_back(DWORD(items[i].FmtValue.doubleValue));
        const DWORD known=count;
        if(auto items=all(cpu,count);items&&count==known){
            load.cpuDwm=load.cpuSelf=0;
            for(DWORD i=0;i<count;++i){
                if(items[i].FmtValue.CStatus>PDH_CSTATUS_NEW_DATA)continue;
                if(pids[i]==dwm)load.cpuDwm+=items[i].FmtValue.doubleValue/cores;
                if(pids[i]==self)load.cpuSelf+=items[i].FmtValue.doubleValue/cores;
            }
        }
    }
};
std::wstring number(const wchar_t *key,const wchar_t *name,HKEY root,DWORD *value){
    DWORD size=sizeof(DWORD);wchar_t text[64]={};DWORD room=sizeof(text);
    if(value){*value=~0u;RegGetValueW(root,key,name,RRF_RT_REG_DWORD,nullptr,value,&size);return {};}
    RegGetValueW(root,key,name,RRF_RT_REG_SZ,nullptr,text,&room);return text;
}
}

long __stdcall backdropStart()try{
    if(FAILED(DCompositionCreateDevice(nullptr,__uuidof(IDCompositionDevice),held.put_void())))return E_FAIL;
    auto table=*reinterpret_cast<void***>(held.get());
    DWORD before=0;
    if(!VirtualProtect(table+6,sizeof(void*),PAGE_READWRITE,&before))return HRESULT_FROM_WIN32(GetLastError());
    makeTarget=reinterpret_cast<MakeTarget>(table[6]);table[6]=reinterpret_cast<void*>(&upperTarget);
    VirtualProtect(table+6,sizeof(void*),before,&before);
    return S_OK;
}catch(...){return winrt::to_hresult();}

long __stdcall backdropShow(HWND window,const BackdropLook *look)try{
    const bool real=look->kind==BackdropReal;
    if(target&&(!real||seat!=window)){target.Root(nullptr);target.Close();target=nullptr;}
    seat=window;
    // First: it takes the permission for the host backdrop away again.
    static int state=0;
    const int wanted=look->kind==BackdropBlur?3:real&&look->trial&1?5:0;
    if(state!=wanted)accent(window,state=wanted);
    attribute(window,17,real);                                          // DWMWA_USE_HOSTBACKDROPBRUSH
    attribute(window,20,1);                                             // DWMWA_USE_IMMERSIVE_DARK_MODE
    const MARGINS frame=look->kind==BackdropAcrylic||look->trial&4?MARGINS{-1,-1,-1,-1}:MARGINS{};
    DwmExtendFrameIntoClientArea(window,&frame);
    attribute(window,38,look->kind==BackdropAcrylic?3:1);               // DWMWA_SYSTEMBACKDROP_TYPE
    if(!real)return S_OK;
    if(!compositor){
        if(!winrt::Windows::System::DispatcherQueue::GetForCurrentThread()){
            const DispatcherQueueOptions options{sizeof(options),DQTYPE_THREAD_CURRENT,DQTAT_COM_NONE};
            winrt::check_hresult(CreateDispatcherQueueController(options,
                reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(queue))));
        }
        compositor=ui::Compositor();
    }
    if(!target){
        own=true;
        const HRESULT made=compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            window,FALSE,reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target)));
        own=false;winrt::check_hresult(made);
    }
    const auto root=compositor.CreateContainerVisual();
    root.RelativeSizeAdjustment({1,1});
    const auto paint=brush(look->blur,look->trial&2);
    const auto add=[&](winrt::Windows::Foundation::Numerics::float2 relative,winrt::Windows::Foundation::Numerics::float2 size,winrt::Windows::Foundation::Numerics::float3 at){
        const auto s=compositor.CreateSpriteVisual();
        s.RelativeSizeAdjustment(relative);s.Size(size);s.Offset(at);s.Brush(paint);root.Children().InsertAtTop(s);
    };
    if(look->whole)add({1,1},{0,0},{0,0,0});
    else {add({1,0},{0,float(look->top)},{0,0,0});add({0,1},{float(look->side),-float(look->top)},{0,float(look->top),0});}
    target.Root(root);
    return S_OK;
}catch(...){return winrt::to_hresult();}

void __stdcall backdropStop(){
    try{if(target){target.Root(nullptr);target.Close();target=nullptr;}}catch(...){}
    // The rest ends with the process: Windows takes it down in an order of its own.
    winrt::detach_abi(compositor);winrt::detach_abi(queue);held.detach();
}

long __stdcall backdropLoad(BackdropLoad *load){static Meter meter;meter.read(*load);return S_OK;}

void __stdcall backdropSystem(wchar_t *text,int room){
    DWORD clear=0,revision=0;SYSTEM_POWER_STATUS power{};
    const auto version=L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    const auto build=number(version,L"CurrentBuild",HKEY_LOCAL_MACHINE,nullptr);
    number(version,L"UBR",HKEY_LOCAL_MACHINE,&revision);
    number(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"EnableTransparency",HKEY_CURRENT_USER,&clear);
    GetSystemPowerStatus(&power);
    std::wstring cards;IDXGIFactory1 *factory=nullptr;
    if(SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1),reinterpret_cast<void**>(&factory)))){
        IDXGIAdapter1 *card=nullptr;
        for(UINT i=0;factory->EnumAdapters1(i,&card)!=DXGI_ERROR_NOT_FOUND;++i){
            DXGI_ADAPTER_DESC1 d;card->GetDesc1(&d);card->Release();
            if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))cards+=(cards.empty()?L"":L"、")+std::wstring(d.Description);
        }
        factory->Release();
    }
    DEVMODEW mode{};mode.dmSize=sizeof(mode);EnumDisplaySettingsW(nullptr,ENUM_CURRENT_SETTINGS,&mode);
    swprintf_s(text,room,L"Windows 版本 %s.%u\n显卡：%s\n主屏幕：%u×%u，%u Hz\n系统的“透明效果”：%s\n省电模式：%s\n%s",build.c_str(),revision,
        cards.empty()?L"没有独立的图形硬件":cards.c_str(),mode.dmPelsWidth,mode.dmPelsHeight,mode.dmDisplayFrequency,clear==0?L"关":L"开",power.SystemStatusFlag&1?L"开":L"关",story.c_str());
}
