#include "room.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <wrl/client.h>
#include <cmath>

using Microsoft::WRL::ComPtr;
void feedAudio(Room *room,QByteArray pcm,double start);
class Monitor:public QObject {
    Room *room;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> source;
    QTimer tick;
    QByteArray echo;
    int echoStep=0;
    int rate=0,channels=0,step=0;
    double sum=0;int count=0;
    bool floating=false;
public:
    explicit Monitor(Room *owner):QObject(owner),room(owner){setObjectName("speakerLoopback");}
    ~Monitor()override{if(client)client->Stop();}
    bool start(){
        ComPtr<IMMDeviceEnumerator> devices;ComPtr<IMMDevice> device;
        if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))||
           FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&device))||
           FAILED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf()))))return false;
        WAVEFORMATEX *mix=nullptr;
        if(FAILED(client->GetMixFormat(&mix)))return false;
        rate=mix->nSamplesPerSec;channels=mix->nChannels;
        int type=mix->wFormatTag;
        if(type==WAVE_FORMAT_EXTENSIBLE&&mix->cbSize>=22)type=reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->SubFormat.Data1;
        floating=type==WAVE_FORMAT_IEEE_FLOAT&&mix->wBitsPerSample==32;
        bool ok=rate>=8000&&channels>=1&&(floating||(type==WAVE_FORMAT_PCM&&mix->wBitsPerSample==16))&&
            SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,2000000,0,mix,nullptr));
        CoTaskMemFree(mix);
        if(!ok||FAILED(client->GetService(IID_PPV_ARGS(&source)))||FAILED(client->Start()))return false;
        connect(&tick,&QTimer::timeout,this,[this]{read();});tick.start(45);return true;
    }
    void read(){
        UINT32 n=0;QByteArray pcm;
        while(SUCCEEDED(source->GetNextPacketSize(&n))&&n){
            BYTE *data=nullptr;DWORD flags=0;
            if(FAILED(source->GetBuffer(&data,&n,&flags,nullptr,nullptr)))break;
            for(UINT32 i=0;i<n;++i){
                double mono=0;
                if(data&&!(flags&AUDCLNT_BUFFERFLAGS_SILENT)){
                    for(int j=0;j<channels;++j){
                        int k=i*channels+j;
                        mono+=floating?reinterpret_cast<const float*>(data)[k]*32767.:reinterpret_cast<const short*>(data)[k];
                    }
                }
                sum+=mono;
                echoStep+=48000;
                auto sample=short(std::clamp(mono/channels,-32768.,32767.));
                while(echoStep>=rate){echoStep-=rate;echo.append(reinterpret_cast<char*>(&sample),2);}
                count+=channels;
                step+=8000;
                if(step>=rate){
                    step-=rate;
                    auto y=short(std::clamp(sum/count,-32768.,32767.));
                    pcm.append(reinterpret_cast<char*>(&y),2);
                    sum=0;count=0;
                }
            }
            source->ReleaseBuffer(n);
        }
        auto st=room->timeline();
        if(!st["ready"].toBool()||!st["playing"].toBool())echo.clear();
        else while(echo.size()>=1920){emit room->speakerFrame(echo.left(1920));echo.remove(0,1920);}
        if(!pcm.isEmpty()&&st["ready"].toBool()&&st["playing"].toBool())
            feedAudio(room,pcm,st["position"].toDouble()-pcm.size()/16000.);
    }
};
void stopLoopback(Room *room){
    delete room->findChild<QObject*>("speakerLoopback",Qt::FindDirectChildrenOnly);
    room->setProperty("pcm",QByteArray());room->setProperty("pcmStart",0.);
}
bool startLoopback(Room *room){
    stopLoopback(room);auto m=new Monitor(room);if(m->start())return true;
    delete m;return false;
}
