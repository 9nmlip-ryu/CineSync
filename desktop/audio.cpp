#include "voice.h"
#include "apm.h"
#include <QElapsedTimer>
#include <QLibrary>
#include <QMetaMethod>
#include <QCoreApplication>
#include <QThread>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <map>
#include <tuple>
#include <windows.h>
#include <mmsystem.h>

namespace {
constexpr int samples=960;
using Frame=std::array<short,samples>;
template<int channels> struct Clip {
    WAVEHDR hdr{};
    std::array<short,samples*channels> pcm{};
    void setup() {
        hdr={};
        hdr.lpData=reinterpret_cast<char*>(pcm.data());
        hdr.dwBufferLength=sizeof(pcm);
    }
};
struct Codec {
    QLibrary dll{QCoreApplication::applicationDirPath()+"/opus.dll"};
    using CreateEncoder=void*(*)(int,int,int,int*);
    using CreateDecoder=void*(*)(int,int,int*);
    using Destroy=void(*)(void*);
    using Encode=int(*)(void*,const short*,int,unsigned char*,int);
    using Decode=int(*)(void*,const unsigned char*,int,short*,int,int);
    CreateEncoder encoder=reinterpret_cast<CreateEncoder>(dll.resolve("opus_encoder_create"));
    CreateDecoder decoder=reinterpret_cast<CreateDecoder>(dll.resolve("opus_decoder_create"));
    Destroy freeEncoder=reinterpret_cast<Destroy>(dll.resolve("opus_encoder_destroy"));
    Destroy freeDecoder=reinterpret_cast<Destroy>(dll.resolve("opus_decoder_destroy"));
    Encode encode=reinterpret_cast<Encode>(dll.resolve("opus_encode"));
    Decode decode=reinterpret_cast<Decode>(dll.resolve("opus_decode"));
    bool valid() const {return encoder&&decoder&&freeEncoder&&freeDecoder&&encode&&decode;}
    QByteArray compress(void *enc,const Frame &frame) {
        QByteArray raw(1275,Qt::Uninitialized);
        int n=encode(enc,frame.data(),samples,reinterpret_cast<unsigned char*>(raw.data()),raw.size());
        return n>0?raw.left(n):QByteArray{};
    }
};
Codec &codec() {static Codec instance;return instance;}
struct RNNoise {
    QLibrary lib{QCoreApplication::applicationDirPath()+"/rnnoise.dll"};
    using Create=void*(*)(void*);
    using Free=void(*)(void*);
    using Run=float(*)(void*,float*,const float*);
    Create create=reinterpret_cast<Create>(lib.resolve("rnnoise_create"));
    Free destroy=reinterpret_cast<Free>(lib.resolve("rnnoise_destroy"));
    Run process=reinterpret_cast<Run>(lib.resolve("rnnoise_process_frame"));
    void *state=nullptr;
    bool ready()const{return create&&destroy&&process;}
    ~RNNoise(){clear();}
    void clear(){if(state)destroy(state);state=nullptr;}
    void filter(Frame &frame){
        if(!ready())return;
        if(!state)state=create(nullptr);
        if(!state)return;
        float x[480];
        for(int i=0;i<960;i+=480){
            for(int j=0;j<480;++j)x[j]=frame[i+j];
            process(state,x,x);
            for(int j=0;j<480;++j)frame[i+j]=short(std::clamp(x[j],-32768.f,32767.f));
        }
    }
};
struct Speaker {
    void *decoder=nullptr;
    std::deque<short> queue;
    Spatializer space;
    std::unique_ptr<RNNoise> reducer;
    ~Speaker(){if (decoder) codec().freeDecoder(decoder);}
};
}
struct VoiceAudio::Data {
    HWAVEIN input=nullptr;
    HWAVEOUT output=nullptr;
    std::array<Clip<1>,6> captured;
    std::array<Clip<2>,4> playback;
    WAVEFORMATEX stereo={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    RNNoise noise;
    AudioProcessor apm;
    QElapsedTimer systemReference;
    QElapsedTimer inputClock;
    void processSettings(){
        if(!input){apm.clear();return;}
        apm.open(echo&&output,agc,denoise&&!noise.ready());
    }
    Seats angles;
    QMap<int,int> levels,reduce;
    int globalReduce=0;
    bool hrtf=true;
    QString mic,out;
    bool denoise=true,agc=false,echo=true,gate=true,spatial=false,reverb=false,ptt=false;
    int tail=0,delay=0,pttKey=VK_F8;
    double gateLevel=184.,wet=1.;
    double gain=1,volume=1,envelope=0,farLevel=0;
    std::array<double,4201> reflections{};
    std::array<double,2837> early{};
    bool filter(Frame &x){
        const bool processed=apm.active()&&apm.capture(x);
        if(ptt&&!(GetAsyncKeyState(pttKey)&0x8000))return false;
        if(denoise)noise.filter(x);
        double energy=0;
        for(auto v:x)energy+=double(v)*v;
        double level=std::sqrt(energy/samples);
        envelope=.87*envelope+.13*level;
        farLevel*=.87;
        // Fallback if the optional processing library failed to load.
        double g=gain;
        if(!processed&&echo&&farLevel>200&&level<farLevel*.32)g*=.15;
        if(!processed&&agc&&envelope>100)g*=std::clamp(2900./envelope,.35,3.);
        if(gate&&!ptt){
            if(level*g>gateLevel)tail=14;
            if(tail<=0)return false;
            --tail;
        }
        for(auto &v:x)v=short(std::clamp(v*g,-32768.,32767.));
        return true;
    }
    WAVEFORMATEX format={WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
    std::map<quint32,Speaker> streams;
    void *encoder=nullptr;
    bool simulation=false,muted=false,active=false;
    int next=0;
    quint64 ticket=0;
    std::atomic_int decoded{0};
};
VoiceAudio::VoiceAudio(bool simulated):data(std::make_unique<Data>()) {
    data->simulation=simulated;
    timer.setParent(this);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer,&QTimer::timeout,this,&VoiceAudio::poll);
}
VoiceAudio::~VoiceAudio(){close();}
bool VoiceAudio::codecReady() const {return codec().valid();}
int VoiceAudio::decoded() const {return data->decoded.load();}
QByteArray VoiceAudio::testTone() {
    if (!codec().valid()) return {};
    int error=0;
    void *encoder=codec().encoder(48000,1,2048,&error);
    if (!encoder) return {};
    Frame frame;
    for (int i=0;i<samples;++i) frame[i]=short(3000*std::sin(i*.12));
    auto result=codec().compress(encoder,frame);
    codec().freeEncoder(encoder);
    return result;
}
QStringList VoiceAudio::devices(bool input){
    QStringList list;WAVEINCAPSW in{};WAVEOUTCAPSW out{};
    for(UINT i=0;i<(input?waveInGetNumDevs():waveOutGetNumDevs());++i){
        if(input){if(!waveInGetDevCapsW(i,&in,sizeof(in)))list<<QString::fromWCharArray(in.szPname);else list<<"";}
        else if(!waveOutGetDevCapsW(i,&out,sizeof(out)))list<<QString::fromWCharArray(out.szPname);else list<<"";
    }
    return list;
}
static UINT deviceId(QString name,bool input){
    if(name.isEmpty())return WAVE_MAPPER;
    auto list=VoiceAudio::devices(input);
    return list.count(name)==1?UINT(list.indexOf(name)):UINT(-2);
}
void VoiceAudio::configure(QVariantMap s){
    auto &d=*data;
    d.mic=s["input"].toString();d.out=s["output"].toString();
    d.globalReduce=qBound(0,s.value("receiveFilter",0).toInt(),2);
    d.gain=qBound(0,s.value("gain",100).toInt(),200)/100.;
    d.volume=qBound(0,s.value("volume",100).toInt(),200)/100.;
    auto old=std::make_tuple(d.denoise,d.echo,d.agc);
    d.denoise=s.value("noise",true).toBool();d.echo=s.value("echo",true).toBool();
    int vk=s.value("pttKey",VK_F8).toInt();
    d.pttKey=(vk>=112&&vk<=123)||vk==5||vk==6||vk==163?vk:VK_F8;
    d.gateLevel=32767.*std::pow(10.,qBound(-80,s.value("gateDb",-45).toInt(),-10)/20.);
    d.wet=qBound(0,s.value("wet",25).toInt(),100)/25.;
    d.gate=s.value("gate",true).toBool();d.ptt=s["ptt"].toBool();
    d.hrtf=s.value("hrtf",true).toBool();d.agc=s["agc"].toBool();d.spatial=s["spatial"].toBool();d.reverb=s["reverb"].toBool();
    if(old!=std::make_tuple(d.denoise,d.echo,d.agc))d.processSettings();
}
void VoiceAudio::userVolume(int id,int percent,int reduction){
    data->levels[id]=qBound(0,percent,200);
    data->reduce[id]=qBound(-1,reduction,2);
}
void VoiceAudio::forgetUser(int id){
    data->levels.remove(id);data->reduce.remove(id);data->streams.erase(quint32(id));
}
void VoiceAudio::seating(Seats angles){data->angles=angles;}
bool VoiceAudio::noiseAvailable(){RNNoise n;return n.ready();}
void VoiceAudio::start() {
    close();
    auto &d=*data;
    d.active=true;
    d.muted=false;
    d.decoded=0;
    if (d.simulation) return;
    if (deviceId(d.out,false)==UINT(-2)||waveOutOpen(&d.output,deviceId(d.out,false),&d.stereo,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) {
        d.output=nullptr;
        emit warning("无法打开所选音频输出，请检查播放设备");
    } else {
        for (auto &block:d.playback) {
            block.setup();
            if (waveOutPrepareHeader(d.output,&block.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
                emit warning("音频播放缓冲区初始化失败");
        }
    }
    timer.start(5);
}
bool VoiceAudio::microphone(bool on,quint64 ticket) {
    auto &d=*data;
    d.ticket=ticket;
    if (d.input && !on) {
        waveInReset(d.input);
        for (auto &b:d.captured) if (b.hdr.dwFlags&WHDR_PREPARED) waveInUnprepareHeader(d.input,&b.hdr,sizeof(WAVEHDR));
        waveInClose(d.input);
        d.input=nullptr;
    }
    if(!on){d.apm.clear();d.noise.clear();d.envelope=0;d.tail=0;}
    if (!on && d.encoder) {codec().freeEncoder(d.encoder);d.encoder=nullptr;}
    if (!on || d.input) return true;
    if (!d.active || d.muted || !codecReady()) return false;
    if (d.simulation) return true;
    int error=0;
    d.encoder=codec().encoder(48000,1,2048,&error);
    if (!d.encoder || deviceId(d.mic,true)==UINT(-2)||waveInOpen(&d.input,deviceId(d.mic,true),&d.format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) {
        d.input=nullptr;
        microphone(false);
        return false;
    }
    for (auto &b:d.captured) {
        b.setup();
        if (waveInPrepareHeader(d.input,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR ||
            waveInAddBuffer(d.input,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {
            microphone(false);return false;
        }
    }
    d.next=0;
    d.processSettings();d.inputClock.start();
    if (waveInStart(d.input)!=MMSYSERR_NOERROR) {microphone(false);return false;}
    return true;
}
void VoiceAudio::silence(bool on) {
    data->muted=on;
    if (on) {
        microphone(false);
        data->streams.clear();data->early.fill(0);data->reflections.fill(0);data->farLevel=0;
        if (data->output) waveOutReset(data->output);
    }
}
void VoiceAudio::close() {
    auto &d=*data;
    timer.stop();
    silence(true);
    d.active=false;d.levels.clear();d.reduce.clear();
    if (d.output) {
        for (auto &b:d.playback) if (b.hdr.dwFlags&WHDR_PREPARED) waveOutUnprepareHeader(d.output,&b.hdr,sizeof(WAVEHDR));
        waveOutClose(d.output);
        d.output=nullptr;
    }
}
void VoiceAudio::receive(quint32 session,const QByteArray &opus) {
    auto &d=*data;
    if (!d.active || d.muted || !codecReady() || (d.streams.size()>=64&&!d.streams.contains(session))) return;
    auto &speaker=d.streams[session];
    if (!speaker.decoder) {
        int error=0;
        speaker.decoder=codec().decoder(48000,1,&error);
        if (!speaker.decoder) return;
    }
    std::array<short,5760> pcm;
    int n=codec().decode(speaker.decoder,reinterpret_cast<const unsigned char*>(opus.constData()),opus.size(),pcm.data(),pcm.size(),0);
    if (n<=0) return;
    int mode=d.reduce.value(int(session),-1);
    if(mode<0)mode=d.globalReduce;
    // Keep an independent 10 ms denoising stream for each remote speaker.
    if(mode>0&&n>=480){
        if(!speaker.reducer)speaker.reducer=std::make_unique<RNNoise>();
        auto &fx=*speaker.reducer;
        if(fx.ready()&&!fx.state)fx.state=fx.create(nullptr);
        for(int pos=0;fx.state&&pos+480<=n;pos+=480){
            float x[480];
            for(int i=0;i<480;i++)x[i]=pcm[pos+i];
            fx.process(fx.state,x,x);
            float wet=mode==1?.58f:1.f;
            for(int i=0;i<480;i++)pcm[pos+i]=short(std::clamp(x[i]*wet+pcm[pos+i]*(1.f-wet),-32768.f,32767.f));
        }
    }else speaker.reducer.reset();
    ++d.decoded;
    if (!d.output) return;
    auto &q=speaker.queue;
    q.insert(q.end(),pcm.begin(),pcm.begin()+n);
    while (q.size()>samples*10) q.pop_front();
}
void VoiceAudio::renderSystem(QByteArray pcm){
    auto &d=*data;
    if(!d.input||!d.echo||!d.apm.active()||pcm.size()!=1920)return;
    std::array<short,1920> stereo;
    const auto mono=reinterpret_cast<const short*>(pcm.constData());
    for(int i=0;i<960;++i)stereo[2*i]=stereo[2*i+1]=mono[i];
    if(d.apm.render(stereo))d.systemReference.start();
}
void VoiceAudio::poll(){
    auto &d=*data;
    if(d.input&&d.inputClock.elapsed()>1500&&!(d.captured[d.next].hdr.dwFlags&WHDR_DONE)){
        microphone(false);
        emit warning("麦克风长时间无数据，已停止发送，请确认设备");
        return;
    }
    for (int i=0;d.input&&i<int(d.captured.size());i++) {
        auto &b=d.captured[d.next];
        if (!(b.hdr.dwFlags&WHDR_DONE)) break;
        if(b.hdr.dwBytesRecorded==sizeof(b.pcm))d.inputClock.restart();
        if(b.hdr.dwBytesRecorded==sizeof(b.pcm)&&isSignalConnected(QMetaMethod::fromSignal(&VoiceAudio::level))){
            int peak=0;for(auto v:b.pcm)peak=qMax(peak,std::abs(int(v)));emit level(peak*100/32767);
        }
        if (b.hdr.dwBytesRecorded==sizeof(b.pcm)&&isSignalConnected(QMetaMethod::fromSignal(&VoiceAudio::encoded))&&d.filter(b.pcm)) {
            auto payload=codec().compress(d.encoder,b.pcm);
            if (!payload.isEmpty()) emit encoded(payload,d.ticket);
        }
        b.hdr.dwBytesRecorded=0;
        if (waveInAddBuffer(d.input,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {
            microphone(false);
            emit warning("麦克风已断开，已停止发送");
            return;
        }
        d.next=(d.next+1)%int(d.captured.size());
    }
    if (!d.output || d.muted) return;
    const bool reference=d.echo&&d.apm.active();
    int queued=0;
    for(auto &block:d.playback)if(block.hdr.dwFlags&WHDR_INQUEUE)++queued;
    for (auto &b:d.playback) {
        if(reference&&queued>=2)break;
        if ((b.hdr.dwFlags&WHDR_INQUEUE) || !(b.hdr.dwFlags&WHDR_PREPARED)) continue;
        std::array<double,samples> left{},right{};
        bool any=false;
        for (auto &[id,speaker]:d.streams) {
            auto &q=speaker.queue;
            if (q.empty()) continue;
            any=true;
            std::array<float,samples> pcm{};
            float gain=d.levels.value(id,100)/100.f;
            for(int i=0;i<samples&&!q.empty();i++){pcm[i]=q.front()*gain;q.pop_front();}
            if(d.spatial&&d.angles.contains(id))speaker.space.render(d.angles[id],d.hrtf,pcm,left,right);
            else for(int i=0;i<samples;++i){left[i]+=pcm[i];right[i]+=pcm[i];}
        }
        if (!any&&!reference) break;
        double loudness=0;
        for(int i=0;i<samples;++i){
            double mono=.5*(left[i]+right[i]);loudness+=mono*mono;
            if(d.spatial&&d.reverb){
                auto &a=d.reflections[d.delay%d.reflections.size()],&f=d.early[d.delay%d.early.size()];
                left[i]+=d.wet*(a*.18+f*.1);right[i]+=d.wet*(a*.1+f*.18);
                a=mono+a*.39;f=mono+f*.31;d.delay=(d.delay+1)%(4201*2837);
            }
            b.pcm[i*2]=short(std::clamp(left[i]*d.volume,-32768.,32767.));
            b.pcm[i*2+1]=short(std::clamp(right[i]*d.volume,-32768.,32767.));
        }
        d.farLevel=std::max(d.farLevel,d.volume*std::sqrt(loudness/samples));
        if(waveOutWrite(d.output,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){
            close();emit warning("播放设备不可用，请重新连接语音");return;
        }
        ++queued;
        if(reference&&(!d.systemReference.isValid()||d.systemReference.elapsed()>95))d.apm.render(b.pcm);
    }
}
