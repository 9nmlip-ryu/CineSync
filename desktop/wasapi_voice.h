#pragma once
#ifdef Q_OS_WIN
#include <windows.h>
#include "spatial.h"
#include <mmdeviceapi.h>
#include <mmddk.h>
#include <propsys.h>
#include <atomic>
#include <audioclient.h>
#include <wrl/client.h>
#include <QByteArray>
#include <QString>

// MinGW declares PKEY_AudioEndpoint_FormFactor but does not export its data symbol.
inline constexpr PROPERTYKEY formKey={{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},0};
// Notifications only set a flag. All COM endpoint work stays on the audio thread.
class OutputNotice final: public IMMNotificationClient {
    std::atomic<ULONG> refs{1};
public:
    std::atomic_bool dirty{false};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **obj) override {
        if(!obj)return E_POINTER;
        *obj=nullptr;
        if(id!=__uuidof(IUnknown)&&id!=__uuidof(IMMNotificationClient))return E_NOINTERFACE;
        *obj=static_cast<IMMNotificationClient*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f,ERole r,LPCWSTR) override {
        if(f==eRender&&r==eMultimedia)dirty=true;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY key) override {
        if(key.pid==formKey.pid&&IsEqualGUID(key.fmtid,formKey.fmtid))dirty=true;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR,DWORD) override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override{return S_OK;}
};
class OutputMonitor {
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devs;
    Microsoft::WRL::ComPtr<OutputNotice> watch;
    bool ownsCom=false;
    UINT selected=WAVE_MAPPER;
public:
    ~OutputMonitor(){close();}
    void close(){
        if(watch&&devs)devs->UnregisterEndpointNotificationCallback(watch.Get());
        watch.Reset();devs.Reset();
        if(ownsCom)CoUninitialize();
        ownsCom=false;
    }
    void start(UINT id){
        close();selected=id;
        auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return;
        ownsCom=SUCCEEDED(hr);
        if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devs))))return;
        watch.Attach(new OutputNotice);
        if(FAILED(devs->RegisterEndpointNotificationCallback(watch.Get())))watch.Reset();
    }
    bool pending(){return watch&&watch->dirty.exchange(false);}
    OutputStyle style()const{
        if(!devs)return OutputStyle::Unknown;
        Microsoft::WRL::ComPtr<IMMDevice> device;
        if(selected==WAVE_MAPPER){
            if(FAILED(devs->GetDefaultAudioEndpoint(eRender,eMultimedia,&device)))return OutputStyle::Unknown;
        }else{
            const auto handle=reinterpret_cast<HWAVEOUT>(DWORD_PTR(selected));
            DWORD bytes=0;
            if(waveOutMessage(handle,DRV_QUERYFUNCTIONINSTANCEIDSIZE,DWORD_PTR(&bytes),0)||!bytes||bytes>4096)return OutputStyle::Unknown;
            wchar_t id[2049]={};
            if(waveOutMessage(handle,DRV_QUERYFUNCTIONINSTANCEID,DWORD_PTR(id),bytes)||FAILED(devs->GetDevice(id,&device)))return OutputStyle::Unknown;
        }
        Microsoft::WRL::ComPtr<IPropertyStore> props;
        if(FAILED(device->OpenPropertyStore(STGM_READ,&props)))return OutputStyle::Unknown;
        PROPVARIANT v{};
        auto form=OutputStyle::Unknown;
        if(SUCCEEDED(props->GetValue(formKey,&v))&&v.vt==VT_UI4)form=outputStyle(v.ulVal);
        PropVariantClear(&v);return form;
    }
};
// Default endpoints use the shared Windows audio engine. Explicit legacy
// device names still resolve through WinMM, without silently changing devices.
// A loopback endpoint captures what the default output plays (Windows only).
class SharedEndpoint {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<IMMDeviceEnumerator> devices;
    Ptr<IAudioClient> client;
    Ptr<IAudioCaptureClient> capture;
    Ptr<IAudioRenderClient> render;
    UINT32 frames=0;
    int frameBytes=2;
    EDataFlow flow=eRender;
    bool ownsCom=false,input=false;
    QString name;
    static QString identity(IMMDevice *endpoint){
        LPWSTR raw=nullptr;
        if(FAILED(endpoint->GetId(&raw)))return {};
        auto code=QString::fromWCharArray(raw);CoTaskMemFree(raw);return code;
    }
public:
    int latency=0;
    QByteArray pending;
    explicit operator bool()const{return bool(client);}
    ~SharedEndpoint(){close();}
    void close(){
        if(client)client->Stop();
        capture.Reset();render.Reset();client.Reset();devices.Reset();
        if(ownsCom)CoUninitialize();
        ownsCom=false;pending.clear();name.clear();latency=0;
    }
    bool open(bool mic,WAVEFORMATEX &format,bool loopback=false){
        close();input=mic||loopback;flow=mic?eCapture:eRender;
        frameBytes=qMax(1,int(format.nBlockAlign));
        DWORD flags=AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if(loopback)flags|=AUDCLNT_STREAMFLAGS_LOOPBACK;
        const auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return false;
        ownsCom=SUCCEEDED(init);
        Ptr<IMMDevice> device;
        if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices)))||
            FAILED(devices->GetDefaultAudioEndpoint(flow,eMultimedia,&device))||
            FAILED(device->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(client.GetAddressOf())))||
            FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,loopback?2000000:600000,0,&format,nullptr))||
            FAILED(client->GetBufferSize(&frames))||frames<960||
            FAILED(input?client->GetService(IID_PPV_ARGS(&capture)):client->GetService(IID_PPV_ARGS(&render)))||
            FAILED(client->Start())){
            device.Reset();close();return false;
        }
        name=identity(device.Get());
        REFERENCE_TIME ns=0;
        if(SUCCEEDED(client->GetStreamLatency(&ns)))latency=qBound(0,int(ns/10000),120);
        return true;
    }
    bool changed()const{
        if(!client)return false;
        Ptr<IMMDevice> device;
        return FAILED(devices->GetDefaultAudioEndpoint(flow,eMultimedia,&device))||
            identity(device.Get())!=name;
    }
    bool read(){
        if(!capture)return false;
        for(int i=0;i<16;++i){
            UINT32 n=0;DWORD flags=0;BYTE *data=nullptr;
            if(FAILED(capture->GetNextPacketSize(&n)))return false;
            if(!n)return true;
            HRESULT hr=capture->GetBuffer(&data,&n,&flags,nullptr,nullptr);
            if(hr==AUDCLNT_S_BUFFER_EMPTY)return true;
            if(FAILED(hr))return false;
            if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)pending.clear();
            if(!data||(flags&AUDCLNT_BUFFERFLAGS_SILENT))pending.append(QByteArray(n*frameBytes,0));
            else pending.append(reinterpret_cast<const char*>(data),frameBytes*n);
            if(FAILED(capture->ReleaseBuffer(n)))return false;
        }
        return true;
    }
    int padding()const{
        UINT32 n=0;
        if(!render||FAILED(client->GetCurrentPadding(&n))||n>frames)return -1;
        return int(n);
    }
    bool ready(int n)const{return n>=0&&frames>=UINT32(n+960);}
    bool write(const short *pcm){
        BYTE *data=nullptr;
        if(FAILED(render->GetBuffer(960,&data)))return false;
        memcpy(data,pcm,3840);return SUCCEEDED(render->ReleaseBuffer(960,0));
    }
    void clear(){
        if(client){client->Stop();client->Reset();client->Start();}
    }
};
#endif
