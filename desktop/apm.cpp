#include "version.h"
#include "apm.h"
#include <QCoreApplication>
#include <QLibrary>

namespace {
enum Request { NewApm=50, Forward=51, Reverse=52, Delay=53 };
QByteArray varint(uint64_t n){
    QByteArray b;
    while(n>127){b+=char((n&127)|128);n>>=7;}
    b+=char(n);
    return b;
}
QByteArray field(int n,uint64_t value){return varint(n*8)+varint(value);}
bool unwrap(QByteArray &message,int fieldNumber){
    QByteArray tag=varint(fieldNumber*8+2);
    // These four responses only use small (<128 byte) submessages.
    if(!message.startsWith(tag)||message.size()<=tag.size())return false;
    int length=uchar(message.at(tag.size()));
    if(length>=128||length!=message.size()-tag.size()-1)return false;
    message.remove(0,tag.size()+1);
    return true;
}
struct LiveKit {
    using Event=void (*)(const uint8_t*,size_t);
    using Init=void (*)(Event,bool,const char*,const char*);
    using RequestFn=uint64_t (*)(const uint8_t*,size_t,const uint8_t**,size_t*);
    using Drop=bool (*)(uint64_t);
    using Dispose=void (*)();
    QLibrary lib{QCoreApplication::applicationDirPath()+"/livekit_ffi.dll"};
    RequestFn request=nullptr;
    Drop drop=nullptr;
    Dispose dispose=nullptr;
    LiveKit(){
        lib.setLoadHints(QLibrary::PreventUnloadHint);
        auto init=reinterpret_cast<Init>(lib.resolve("livekit_ffi_initialize"));
        auto invoke=reinterpret_cast<RequestFn>(lib.resolve("livekit_ffi_request"));
        drop=reinterpret_cast<Drop>(lib.resolve("livekit_ffi_drop_handle"));
        dispose=reinterpret_cast<Dispose>(lib.resolve("livekit_ffi_dispose"));
        if(!init||!invoke||!drop||!dispose)return;
        init([](const uint8_t*,size_t){},false,"cpp",CINESYNC_VERSION);
        request=invoke;
    }
    ~LiveKit(){if(request)dispose();}
    bool call(Request op,const QByteArray &body,QByteArray *out=nullptr){
        if(!request)return false;
        const auto data=varint(op*8+2)+varint(body.size())+body;
        const uint8_t *result=nullptr;
        size_t len=0;
        auto owner=request(reinterpret_cast<const uint8_t*>(data.constData()),data.size(),&result,&len);
        if(!owner)return false;
        QByteArray response;
        if(result&&len<512)response=QByteArray(reinterpret_cast<const char*>(result),len);
        drop(owner);
        if(!unwrap(response,op-1))return false;
        if(out)*out=response;
        // Successful process/delay replies have no error field.
        return out||response.isEmpty();
    }
};
LiveKit &api(){static LiveKit shared;return shared;}
}
void AudioProcessor::clear(){
    if(handle)api().drop(handle);
    handle=0;
}
bool AudioProcessor::open(bool echo,bool agc,bool noise){
    clear();
    if(!echo&&!agc&&!noise)return false;
    QByteArray response;
    if(!api().call(NewApm,field(1,echo)+field(2,agc)+field(3,0)+field(4,noise),&response)||
       !unwrap(response,1)||!unwrap(response,1)||!response.startsWith(char(8)))return false;
    uint64_t id=0;
    for(int i=1;i<response.size()&&i<=10;++i){
        auto byte=uchar(response[i]);
        id|=uint64_t(byte&127)<<(7*(i-1));
        if(byte<128){handle=id;break;}
    }
    if(!handle)return false;
    // Two 20 ms render buffers plus a 10 ms analysis block.
    if(echo&&!api().call(Delay,field(1,handle)+field(2,50))){clear();return false;}
    return true;
}
void AudioProcessor::delay(int ms){
    if(handle)api().call(Delay,field(1,handle)+field(2,qBound(0,ms,300)));
}
bool AudioProcessor::apply(short *samples,bool reverse){
    if(!handle)return false;
    static_assert(sizeof(short)==2);
    for(int i:{0,480}){
        auto body=field(1,handle)+field(2,reinterpret_cast<uintptr_t>(samples+i))
            +field(3,480*sizeof(short))+field(4,48000)+field(5,1);
        if(!api().call(reverse?Reverse:Forward,body)){clear();return false;}
    }
    return true;
}
bool AudioProcessor::render(const std::array<short,1920> &stereo){
    std::array<short,960> mono;
    for(int i=0;i<960;++i)mono[i]=short((int(stereo[i*2])+stereo[i*2+1])/2);
    return apply(mono.data(),true);
}
bool AudioProcessor::capture(std::array<short,960> &mono){
    return apply(mono.data(),false);
}
