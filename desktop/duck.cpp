#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QElapsedTimer>
#include <wrl/client.h>
#include <cmath>

// A separate process restores per-session volumes on EOF even if the UI exits unexpectedly.
namespace {
using Microsoft::WRL::ComPtr;
struct Track{
    ComPtr<ISimpleAudioVolume> control;
    float base=0,last=0;
    bool manual=false;
};
using Tracks=QMap<QString,Track>;
void restore(Track &t){
    float v;
    if(!t.manual&&SUCCEEDED(t.control->GetMasterVolume(&v))&&std::abs(v-t.last)<.002f)
        t.control->SetMasterVolume(t.base,nullptr);
}
void refresh(Tracks &tracks,const QJsonObject &cfg){
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> output;
    ComPtr<IAudioSessionManager2> mgr;
    ComPtr<IAudioSessionEnumerator> list;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&output))||
       FAILED(output->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(mgr.GetAddressOf())))||
       FAILED(mgr->GetSessionEnumerator(&list)))return;
    auto names=cfg["apps"].toString().toLower().split(QRegularExpression("[,，;；\\s]+"),Qt::SkipEmptyParts);
    int mode=cfg["target"].toInt(1),n=0;list->GetCount(&n);
    QSet<QString> seen;
    for(int i=0;i<n;i++){
        ComPtr<IAudioSessionControl> control;ComPtr<IAudioSessionControl2> session;
        DWORD pid=0;
        if(FAILED(list->GetSession(i,&control))||FAILED(control.As(&session))||FAILED(session->GetProcessId(&pid))||!pid||pid==GetCurrentProcessId())continue;
        HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!process)continue;
        wchar_t buffer[1024];DWORD size=1024;
        bool ok=QueryFullProcessImageNameW(process,0,buffer,&size);CloseHandle(process);if(!ok)continue;
        auto name=QFileInfo(QString::fromWCharArray(buffer,size)).fileName().toLower();
        if(name.startsWith("cinesync")||(mode==1&&!names.contains(name))||(mode==2&&names.contains(name)))continue;
        LPWSTR ptr=nullptr;
        if(FAILED(session->GetSessionInstanceIdentifier(&ptr))||!ptr)continue;
        QString key=QString::fromWCharArray(ptr);CoTaskMemFree(ptr);
        seen<<key;
        if(tracks.contains(key))continue;
        Track t;
        if(FAILED(control.As(&t.control))||FAILED(t.control->GetMasterVolume(&t.base)))continue;
        t.last=t.base;tracks.insert(key,t);
    }
    for(auto k:tracks.keys())if(!seen.contains(k)){restore(tracks[k]);tracks.remove(k);}
}
void run(){
    QElapsedTimer clock;clock.start();qint64 next=0,lastVoice=-5000,lastInput=-5000;
    auto pipe=GetStdHandle(STD_INPUT_HANDLE);
    QByteArray line;QJsonObject cfg;Tracks tracks;double factor=1;
    for(;;){
        DWORD count=0,read=0;
        if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&count,nullptr))break;
        if(count){
            char b[4096];
            if(!ReadFile(pipe,b,qMin<DWORD>(count,4096),&read,nullptr)||!read)break;
            line.append(b,read);if(line.size()>32768)break;
            int ix;
            while((ix=line.indexOf('\n'))>=0){
                cfg=QJsonDocument::fromJson(line.left(ix)).object();line.remove(0,ix+1);
                lastInput=clock.elapsed();if(cfg["active"].toBool())lastVoice=lastInput;
            }
        }
        auto now=clock.elapsed();
        bool active=now-lastVoice<=cfg["wait"].toInt(600)&&now-lastInput<1600;
        double goal=active?qBound(0,cfg["level"].toInt(45),100)/100.:1.;
        auto step=25./qMax(25,cfg[active?"down":"up"].toInt(active?150:800));
        factor+=qBound(-step,goal-factor,step);
        if(factor>=.99999){
            for(auto &track:tracks)restore(track);tracks.clear();factor=1;
        }else{
            if(now>=next){refresh(tracks,cfg);next=now+450;}
            for(auto &t:tracks){
                float cur;
                if(t.manual||FAILED(t.control->GetMasterVolume(&cur)))continue;
                if(std::abs(cur-t.last)>.002f){t.manual=true;continue;}
                float value=t.base*factor;
                if(SUCCEEDED(t.control->SetMasterVolume(value,nullptr)))t.last=value;
            }
        }
        Sleep(25);
    }
    for(auto &t:tracks)restore(t);
}
}
int duckWorker(){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
    run();CoUninitialize();return 0;
}
