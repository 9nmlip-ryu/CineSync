#include "voice_quality.h"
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
#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#include "wasapi_voice.h"
#else
#include <QAudioSink>
#include <QAudioSource>
#include <QMediaDevices>
#include <QAudioDevice>
#include <ApplicationServices/ApplicationServices.h>
#endif

namespace {
constexpr int samples=960;
using Frame=std::array<short,samples>;
template<int channels> struct Clip {
#ifdef Q_OS_WIN
    WAVEHDR hdr{};
#endif
    std::array<short,samples*channels> pcm{};
#ifdef Q_OS_WIN
    void setup() {
        hdr={};
        hdr.lpData=reinterpret_cast<char*>(pcm.data());
        hdr.dwBufferLength=sizeof(pcm);
    }
#endif
};
#ifdef Q_OS_MACOS
constexpr int VK_F8=119;
bool held(int key){
    static const CGKeyCode codes[]={122,120,99,118,96,97,98,100,101,109,103,111};
    if(key==5||key==6)return CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState,CGMouseButton(key-2));
    if(key==163)return CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState,62);
    return key>=112&&key<=123&&CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState,codes[key-112]);
}
QAudioDevice device(QString name,bool input){
    if(name.isEmpty())return input?QMediaDevices::defaultAudioInput():QMediaDevices::defaultAudioOutput();
    const auto list=input?QMediaDevices::audioInputs():QMediaDevices::audioOutputs();
    QAudioDevice selected;
    for(const auto &d:list)if(d.description()==name){
        if(!selected.isNull())return {};
        selected=d;
    }
    return selected;
}
QAudioFormat format(int channels){
    QAudioFormat fmt;fmt.setSampleRate(48000);fmt.setChannelCount(channels);fmt.setSampleFormat(QAudioFormat::Int16);
    return fmt;
}
#endif
#ifdef Q_OS_WIN
// Register the voice thread with the Multimedia Class Scheduler like other
// low-latency Windows audio clients, so mixing keeps up while PotPlayer decodes
// or a game loads the CPU. avrt.dll is loaded on demand from System32 only.
struct ProAudio {
    using Join=HANDLE(WINAPI*)(LPCWSTR,LPDWORD);
    using Leave=BOOL(WINAPI*)(HANDLE);
    Join join=nullptr;
    Leave leave=nullptr;
    ProAudio(){
        if(auto dll=LoadLibraryExW(L"avrt.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){
            join=reinterpret_cast<Join>(reinterpret_cast<void*>(GetProcAddress(dll,"AvSetMmThreadCharacteristicsW")));
            leave=reinterpret_cast<Leave>(reinterpret_cast<void*>(GetProcAddress(dll,"AvRevertMmThreadCharacteristics")));
        }
    }
    static const ProAudio &api(){static const ProAudio shared;return shared;}
};
thread_local HANDLE proAudioTask=nullptr;
thread_local bool proAudioTried=false;
void joinProAudio(){
    auto app=QCoreApplication::instance();
    if(proAudioTried||!app||QThread::currentThread()==app->thread())return;
    proAudioTried=true;
    DWORD task=0;
    if(ProAudio::api().join)proAudioTask=ProAudio::api().join(L"Pro Audio",&task);
}
#endif
QByteArray compress(OpusEncoder *encoder,const short *pcm,int count){
    QByteArray bytes(1275,Qt::Uninitialized);
    int n=opus_encode(encoder,pcm,count,reinterpret_cast<unsigned char*>(bytes.data()),bytes.size());
    return n>0?bytes.left(n):QByteArray();
}
struct RNNoise {
#ifdef Q_OS_WIN
    QLibrary lib{QCoreApplication::applicationDirPath()+"/rnnoise.dll"};
#else
    QLibrary lib{QCoreApplication::applicationDirPath()+"/../Frameworks/librnnoise.dylib"};
#endif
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
    float filter(Frame &frame){
        if(!ready())return -1;
        if(!state)state=create(nullptr);
        if(!state)return -1;
        float probability=0;
        float x[480];
        for(int i=0;i<960;i+=480){
            for(int j=0;j<480;++j)x[j]=frame[i+j];
            probability=std::max(probability,process(state,x,x));
            for(int j=0;j<480;++j)frame[i+j]=short(std::clamp(x[j],-32768.f,32767.f));
        }
        return probability;
    }
};
struct Speaker {
    cinema::Stream stream;
    cinema::Gain gain;
    quint64 serial=0;
    qint64 announced=-500;
    double attenuation=1;
    std::deque<short> queue;
    Spatializer space;
    Reflections echoes;
    int flush=0;
    std::unique_ptr<RNNoise> reducer;

};
}
struct VoiceAudio::Data {
#ifdef Q_OS_WIN
    // systemEngine records the default output as the echo reference, so AEC
    // also removes PotPlayer, browser and other system sound picked up from
    // speakers. Windows only; otherwise the voice mix is the reference.
    SharedEndpoint micEngine,mixEngine,systemEngine;
    OutputMonitor monitorOutput;
    qint64 deviceCheck=0;
    HWAVEIN input=nullptr;
    HWAVEOUT output=nullptr;
    std::array<Clip<1>,6> captured;
    std::array<Clip<2>,4> playback;
    WAVEFORMATEX stereo={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
#else
    std::unique_ptr<QAudioSource> input;
    std::unique_ptr<QAudioSink> output;
    QIODevice *in=nullptr,*outStream=nullptr;
    QByteArray pending;
    std::array<Clip<2>,4> playback;
#endif
    RNNoise noise;
    AudioProcessor apm;
    QElapsedTimer systemReference;
    QElapsedTimer inputClock;
    bool hasInput()const{
#ifdef Q_OS_WIN
        return input||micEngine;
#else
        return bool(input);
#endif
    }
    bool hasOutput()const{
#ifdef Q_OS_WIN
        return output||mixEngine;
#else
        return bool(output);
#endif
    }
    void processSettings(){
        if(!hasInput())apm.clear();
        else apm.open(echo&&hasOutput(),agc,denoise&&!noise.ready());
#ifdef Q_OS_WIN
        // Only with the default output, which the loopback hears. If Windows
        // refuses the converted loopback format, keep the earlier references.
        if(!echo||!apm.active()||!mixEngine)systemEngine.close();
        else if(!systemEngine)systemEngine.open(false,stereo,true);
#endif
    }
    bool cinema=false;
    Seats angles;
    Positions positions;
    OutputStyle style=OutputStyle::Unknown;
    Hall hall;
    QMap<int,int> levels,reduce;
    QSet<int> priority;
    qint64 priorityAt=-500;
    bool monitor=false;
    std::deque<Frame> returnAudio;
    int globalReduce=0;
    bool hrtf=true;
    QString mic,out;
    bool denoise=true,agc=false,echo=true,gate=true,spatial=false,reverb=false,ptt=false;
    int pttKey=VK_F8;
    double gateLevel=184.,wet=1.;
    double gain=1,volume=1,envelope=0,farLevel=0;

    bool keyBlocked=false;
    double loudness=0;
    static double rms(const Frame &x){
        double energy=0;
        for(auto v:x)energy+=double(v)*v;
        return std::sqrt(energy/samples);
    }
    int seen=0,loudest=0;   // two frames are one step of the meter
    bool filter(Frame &x){
        const bool processed=apm.active()&&apm.capture(x);
#ifdef Q_OS_WIN
        bool pressed=GetAsyncKeyState(pttKey)&0x8000;
#else
        bool pressed=held(pttKey);
#endif
        keyBlocked=ptt?!pressed:(temporaryMute&&pressed);
        if(keyBlocked){loudness=rms(x)*gain;lead.clear();returnAudio.clear();detector.hold=0;noise.clear();return false;}
        const auto probability=denoise?noise.filter(x):-1.f;
        const double level=rms(x);
        envelope=.87*envelope+.13*level;
        farLevel*=.87;
        // Fallback if the optional processing library failed to load.
        double g=gain;
        if(!processed&&echo&&farLevel>200&&level<farLevel*.32)g*=.15;
        if(!processed&&agc&&envelope>100)g*=std::clamp(2900./envelope,.35,3.);
        for(auto &v:x)v=short(std::clamp(v*g,-32768.,32767.));
        loudness=level*g;
        return !gate||ptt||detector.open(level*g,adaptive?probability:-1,gateLevel,adaptive,release);
    }
#ifdef Q_OS_WIN
    WAVEFORMATEX format={WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
#endif
    std::map<quint32,Speaker> streams;
    void clearCinema(){
        hall.clear();
        for(auto &[id,speaker]:streams){speaker.space={};speaker.echoes={};speaker.flush=0;}
    }
    OpusEncoder *encoder=nullptr;
    QElapsedTimer playClock;
    qint64 report=-1000;
    std::array<float,2> clip{};
    std::deque<Frame> lead;
    cinema::Gate detector;
    cinema::Profile profile;
    int bandwidth=0,loss=0,frameMs=20,rate=40000,release=20;
    bool tunnel=true,transmitting=false,adaptive=true,temporaryMute=false;
    void tune(){
        frameMs=profile.frameMs;
        if(frameMs==10&&bandwidth>0&&bandwidth<64000)frameMs=20;
        auto p=profile;p.frameMs=frameMs;
        rate=p.bitrate(bandwidth,tunnel);
        if(!encoder)return;
        opus_encoder_ctl(encoder,OPUS_SET_BITRATE(rate));
        opus_encoder_ctl(encoder,OPUS_SET_VBR_CONSTRAINT(1));
        opus_encoder_ctl(encoder,OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
        opus_encoder_ctl(encoder,OPUS_SET_INBAND_FEC(profile.fec&&!tunnel&&loss>=2));
        opus_encoder_ctl(encoder,OPUS_SET_PACKET_LOSS_PERC(tunnel?0:loss));
    }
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
bool VoiceAudio::codecReady() const {return true;}
int VoiceAudio::decoded() const {return data->decoded.load();}
QByteArray VoiceAudio::testTone() {
    int error=0;
    auto *encoder=opus_encoder_create(48000,1,OPUS_APPLICATION_VOIP,&error);
    if (!encoder) return {};
    Frame frame;
    for (int i=0;i<samples;++i) frame[i]=short(3000*std::sin(i*.12));
    auto result=compress(encoder,frame.data(),samples);
    opus_encoder_destroy(encoder);
    return result;
}
#ifdef Q_OS_WIN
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
#else
QStringList VoiceAudio::devices(bool input){
    QStringList names;
    const auto list=input?QMediaDevices::audioInputs():QMediaDevices::audioOutputs();
    for(const auto &d:list)names<<d.description();
    return names;
}
#endif
void VoiceAudio::network(int bandwidth,int loss,bool tunnel){
    auto &d=*data;
    d.bandwidth=bandwidth;d.loss=qBound(0,loss,40);d.tunnel=tunnel;d.tune();
}
void VoiceAudio::configure(QVariantMap s){
    auto &d=*data;
    d.temporaryMute=s.value("holdMute").toBool();
    d.profile=cinema::Profile::select(s);
    d.adaptive=s.value("adaptive",true).toBool();
    d.release=qBound(5,s.value("release",400).toInt()/20,50);
    d.lead.clear();d.detector={};d.tune();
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
    if((d.spatial&&!s["spatial"].toBool())||(d.reverb&&!s["reverb"].toBool())||!d.wet){
        d.clearCinema();
    }
    d.hrtf=s.value("hrtf",true).toBool();d.agc=s["agc"].toBool();d.spatial=s["spatial"].toBool();d.reverb=s["reverb"].toBool();
    if(old!=std::make_tuple(d.denoise,d.echo,d.agc))d.processSettings();
}
void VoiceAudio::sidetone(bool enabled){
    data->monitor=enabled;data->returnAudio.clear();
}
void VoiceAudio::userVolume(int id,int percent,int reduction,bool priority){
    if(priority)data->priority.insert(id);else data->priority.remove(id);
    if(!percent)data->streams.erase(id);
    data->levels[id]=qBound(0,percent,400);
    data->reduce[id]=qBound(-1,reduction,2);
}
void VoiceAudio::forgetUser(int id){
    data->priority.remove(id);data->levels.remove(id);data->reduce.remove(id);data->streams.erase(quint32(id));
}
VoiceAudio::Effects VoiceAudio::effects() const{
    if(!data->cinema||!data->spatial)return Effects::Dry;
    return data->reverb&&data->wet>0?Effects::Hall:Effects::Spatial;
}
void VoiceAudio::seating(bool cinema,Seats angles,Positions positions){
    if(data->cinema&&!cinema)data->clearCinema();
    data->cinema=cinema;
    data->angles=std::move(angles);data->positions=std::move(positions);
}
bool VoiceAudio::noiseAvailable(){RNNoise n;return n.ready();}
void VoiceAudio::start() {
    close();
    auto &d=*data;
    d.priorityAt=-500;d.playClock.start();d.report=-1000;d.clip={};
    d.active=true;
    d.muted=false;
    d.decoded=0;
    if (d.simulation) return;
#ifdef Q_OS_WIN
    joinProAudio();
    d.deviceCheck=0;
    d.monitorOutput.start(deviceId(d.out,false));d.style=d.monitorOutput.style();
    if(d.out.isEmpty()&&d.mixEngine.open(false,d.stereo)){
        // No wave headers are needed for the shared render client.
    }else if (deviceId(d.out,false)==UINT(-2)||waveOutOpen(&d.output,deviceId(d.out,false),&d.stereo,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) {
        d.output=nullptr;
        emit warning("无法打开所选音频输出，请检查播放设备");
    } else {
        for (auto &block:d.playback) {
            block.setup();
            if (waveOutPrepareHeader(d.output,&block.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
                emit warning("音频播放缓冲区初始化失败");
        }
    }
#else
    const auto dev=device(d.out,false);
    if(!dev.isNull()){
        d.output=std::make_unique<QAudioSink>(dev,format(2));
        d.output->setBufferSize(15360);
        d.outStream=d.output->start();
        if(!d.outStream)d.output.reset();
    }
    if(!d.output)emit warning("无法打开所选音频输出，请检查播放设备");
#endif
    timer.start(5);
}
bool VoiceAudio::microphone(bool on,quint64 ticket) {
    auto &d=*data;
    d.ticket=ticket;
    if (d.hasInput() && !on) {
#ifdef Q_OS_WIN
        d.micEngine.close();
        if(d.input){
        waveInReset(d.input);
        for (auto &b:d.captured) if (b.hdr.dwFlags&WHDR_PREPARED) waveInUnprepareHeader(d.input,&b.hdr,sizeof(WAVEHDR));
        waveInClose(d.input);
        d.input=nullptr;
        }
#else
        d.input->stop();d.input.reset();d.in=nullptr;d.pending.clear();
#endif
    }
    if(!on){d.returnAudio.clear();d.apm.clear();d.noise.clear();d.envelope=0;d.lead.clear();d.transmitting=false;d.detector={};}
#ifdef Q_OS_WIN
    if(!on)d.systemEngine.close();
#endif
    if (!on && d.encoder) {opus_encoder_destroy(d.encoder);d.encoder=nullptr;}
    if (!on || d.hasInput()) return true;
    if (!d.active || d.muted || !codecReady()) return false;
    if (d.simulation) return true;
    int error=0;
    d.encoder=opus_encoder_create(48000,1,OPUS_APPLICATION_VOIP,&error);
#ifdef Q_OS_WIN
    if(d.encoder&&d.mic.isEmpty()&&d.micEngine.open(true,d.format)){
        d.tune();d.processSettings();d.inputClock.start();return true;
    }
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
#else
    const auto dev=device(d.mic,true);
    if(dev.isNull()||!d.encoder){microphone(false);return false;}
    d.input=std::make_unique<QAudioSource>(dev,format(1));
    d.input->setBufferSize(11520);d.in=d.input->start();
    if(!d.in){microphone(false);return false;}
#endif
    d.tune();d.next=0;
    d.processSettings();d.inputClock.start();
#ifdef Q_OS_WIN
    if (waveInStart(d.input)!=MMSYSERR_NOERROR) {microphone(false);return false;}
#endif
    return true;
}
void VoiceAudio::silence(bool on) {
    data->muted=on;
    if (on) {
        microphone(false);
        data->streams.clear();data->hall.clear();data->farLevel=0;
#ifdef Q_OS_WIN
        data->mixEngine.clear();
        if (data->output) waveOutReset(data->output);
#else
        if(data->output){
            data->output->reset();
            data->outStream=data->output->start();
            if(!data->outStream)data->output.reset();
        }
#endif
    }
}
void VoiceAudio::leaveThread(){
#ifdef Q_OS_WIN
    if(proAudioTask&&ProAudio::api().leave)ProAudio::api().leave(proAudioTask);
    proAudioTask=nullptr;proAudioTried=false;
#endif
}
void VoiceAudio::close() {
    auto &d=*data;
    timer.stop();
    silence(true);
    d.active=false;d.priority.clear();d.monitor=false;d.levels.clear();d.reduce.clear();
#ifdef Q_OS_WIN
    d.systemEngine.close();
    d.mixEngine.close();d.monitorOutput.close();
#endif
    if (d.output) {
#ifdef Q_OS_WIN
        for (auto &b:d.playback) if (b.hdr.dwFlags&WHDR_PREPARED) waveOutUnprepareHeader(d.output,&b.hdr,sizeof(WAVEHDR));
        waveOutClose(d.output);
        d.output=nullptr;
#else
        d.output->stop();d.output.reset();d.outStream=nullptr;
#endif
    }
}
void VoiceAudio::receive(quint32 session,const QByteArray &opus) {
    auto &d=*data;
    packet(session,0,opus,true,0);
    if(!d.simulation)decode(session,d.playClock.elapsed()+140);
}
void VoiceAudio::packet(quint32 id,quint64 seq,const QByteArray &payload,bool end,quint64 serial){
    auto &d=*data;
    if(!d.active||d.muted||!d.levels.value(id,100)||(!d.hasOutput()&&!d.simulation))return;
    if(!d.streams.contains(id)&&(payload.isEmpty()||d.streams.size()>=64))return;
    if(d.streams.contains(id)&&d.streams.at(id).serial!=serial)d.streams.erase(id);
    const bool fresh=!d.streams.contains(id);
    auto &speaker=d.streams[id];speaker.serial=serial;
    auto now=d.playClock.elapsed();
    if(speaker.stream.put(seq,payload,end,now,d.profile)){
        if(d.simulation)decode(id,now+140);
    }else if(fresh)d.streams.erase(id);
}
bool VoiceAudio::decode(quint32 session,qint64 now){
    auto &d=*data;
    auto &speaker=d.streams.at(session);
    std::array<short,5760> pcm;
    int n=speaker.stream.take(now,pcm.data());
    if(n<=0)return false;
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
    double energy=0;
    for(int i=0;i<n;i++)energy+=double(pcm[i])*pcm[i];
    const double rms=std::sqrt(energy/n);
    double scale=speaker.gain.update(rms,d.profile.balance);
    if(rms*scale*d.volume*d.levels.value(session,100)/100.>55&&now-speaker.announced>=100){
        if(d.priority.contains(session))d.priorityAt=now;
        // Display the remote envelope before automatic loudness balancing.
        // No PCM leaves the audio thread for the meter.
        const int strength=qBound(1,qRound(20.*std::log10(1.+rms/32.)*1.8),100);
        emit audible(session,speaker.serial,strength);speaker.announced=now;
    }
    if (!d.hasOutput()) return true;
    for(int i=0;i<n;++i)pcm[i]=short(std::clamp(scale*pcm[i],-32768.,32767.));
    auto &q=speaker.queue;
    q.insert(q.end(),pcm.begin(),pcm.begin()+n);
    return true;
}
void VoiceAudio::renderSystem(QByteArray pcm){
    auto &d=*data;
    if(!d.hasInput()||!d.echo||!d.apm.active()||pcm.size()!=1920)return;
#ifdef Q_OS_WIN
    if(d.systemEngine)return;
#endif
    std::array<short,1920> stereo;
    const auto mono=reinterpret_cast<const short*>(pcm.constData());
    for(int i=0;i<960;++i)stereo[2*i]=stereo[2*i+1]=mono[i];
    d.apm.delay(20);
    if(d.apm.render(stereo))d.systemReference.start();
}
void VoiceAudio::poll(){
    auto &d=*data;
    auto capture=[&](Frame &frame){
        static const auto packets=QMetaMethod::fromSignal(&VoiceAudio::encoded),meter=QMetaMethod::fromSignal(&VoiceAudio::gate);
        const bool wanted=isSignalConnected(packets),watched=isSignalConnected(meter);
        if(!d.encoder||(!wanted&&!watched))return;
        const bool open=d.filter(frame);
        if(watched){
            d.loudest=qMax(d.loudest,qRound(d.loudness));
            if(++d.seen>1){
                emit gate(d.loudest,d.gate&&!d.ptt?qRound(d.detector.trigger):0,open);
                d.seen=d.loudest=0;
            }
        }
        if(!wanted)return;
        if(!open){
            if(d.transmitting)emit encoded({},d.ticket);
            d.transmitting=false;
            if(!d.ptt&&!d.keyBlocked&&d.gate){
                d.lead.push_back(frame);
                if(d.lead.size()>5)d.lead.pop_front();
            }
            return;
        }
        if(d.monitor){
            d.returnAudio.push_back(frame);
            if(d.returnAudio.size()>2)d.returnAudio.pop_front();
        }
        auto encode=[&](const Frame &pcm){
            int size=d.frameMs*48;
            for(int i=0;i<samples;i+=size){
                auto payload=compress(d.encoder,pcm.data()+i,size);
                if(!payload.isEmpty()){emit encoded(payload,d.ticket);d.transmitting=true;}
            }
        };
        for(auto &buffer:d.lead)encode(buffer);
        d.lead.clear();encode(frame);
    };
#ifdef Q_OS_WIN
    // Feed the echo reference before the microphone frames it may appear in.
    if(d.systemEngine){
        auto &buffer=d.systemEngine.pending;
        if(!d.apm.active()||!d.systemEngine.read())d.systemEngine.close();
        else while(buffer.size()>=3840){
            std::array<short,1920> stereo;
            memcpy(stereo.data(),buffer.constData(),sizeof(stereo));
            buffer.remove(0,sizeof(stereo));
            d.apm.delay(10+(d.micEngine?d.micEngine.latency+int(d.micEngine.pending.size()/96):20));
            if(!d.apm.render(stereo)){d.systemEngine.close();break;}
            d.systemReference.start();
        }
    }
    const bool outputChanged=d.monitorOutput.pending();
    if(outputChanged)d.style=d.monitorOutput.style();
    if(outputChanged||d.playClock.elapsed()-d.deviceCheck>=1000){
        d.deviceCheck=d.playClock.elapsed();
        if(d.micEngine.changed()||d.mixEngine.changed()){
            microphone(false);timer.stop();emit routeChanged();return;
        }
    }
    if(d.micEngine){
        auto &buffer=d.micEngine.pending;
        if(!d.micEngine.read()||d.inputClock.elapsed()>1500){
            microphone(false);timer.stop();emit routeChanged();return;
        }
        while(buffer.size()>=qsizetype(sizeof(Frame))){
            Frame pcm;
            memcpy(pcm.data(),buffer.constData(),sizeof(pcm));
            buffer.remove(0,sizeof(pcm));d.inputClock.restart();
            int peak=0;for(auto v:pcm)peak=qMax(peak,std::abs(int(v)));emit level(peak*100/32767);
            capture(pcm);
        }
    }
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
        if(b.hdr.dwBytesRecorded==sizeof(b.pcm))capture(b.pcm);
        b.hdr.dwBytesRecorded=0;
        if (waveInAddBuffer(d.input,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {
            microphone(false);
            emit warning("麦克风已断开，已停止发送");
            return;
        }
        d.next=(d.next+1)%int(d.captured.size());
    }
#else
    if(d.input){
        d.pending+=d.in->read(11520);
        while(d.pending.size()>=qsizetype(sizeof(Frame))){
            Frame pcm;
            memcpy(pcm.data(),d.pending.constData(),sizeof(pcm));
            d.pending.remove(0,sizeof(pcm));d.inputClock.restart();
            if(isSignalConnected(QMetaMethod::fromSignal(&VoiceAudio::level))){
                int peak=0;for(auto v:pcm)peak=qMax(peak,std::abs(int(v)));emit level(peak*100/32767);
            }
            capture(pcm);
        }
        if(d.inputClock.elapsed()>1800){microphone(false);emit warning("麦克风无数据，已停止发送");}
    }
#endif
    if (!d.hasOutput() || d.muted) return;
    const bool reference=d.echo&&d.apm.active();
    int queued=0;
#ifdef Q_OS_WIN
    int padding=0;
    if(d.mixEngine){
        padding=d.mixEngine.padding();
        if(padding<0){microphone(false);timer.stop();emit routeChanged();return;}
        queued=(padding+959)/960;
    }else for(auto &block:d.playback)if(block.hdr.dwFlags&WHDR_INQUEUE)++queued;
#else
    queued=qMax(0,int(d.output->bufferSize()-d.output->bytesFree())/3840);
#endif
    const auto now=d.playClock.elapsed();
    if(now-d.report>=1000){
        d.report=now;
        std::erase_if(d.streams,[now](const auto &s){return s.second.stream.expired(now);});
        int delay=0,fec=0,lost=0,discarded=0,variation=-1;
        for(auto &[id,speaker]:d.streams){
            const auto &s=speaker.stream.stats;
            variation=qMax(variation,speaker.stream.jitterMs(now));
            delay=qMax(delay,s.delay);fec+=s.fec;lost+=s.concealed;discarded+=s.discarded;
        }
        emit quality(d.rate,d.frameMs,delay,fec,lost,discarded,variation);
    }
    for (auto &b:d.playback) {
        if(queued>=2)break;
#ifdef Q_OS_WIN
        if(d.mixEngine){if(!d.mixEngine.ready(padding))break;}
        else if ((b.hdr.dwFlags&WHDR_INQUEUE) || !(b.hdr.dwFlags&WHDR_PREPARED)) continue;
#else
        if(d.output->bytesFree()<qsizetype(sizeof(b.pcm)))break;
#endif
        std::array<double,samples> left{},right{};
        int sources=0;
        StereoBlock diffuse{};
        const auto mode=effects();
        const bool spatialOn=mode!=Effects::Dry,hallOn=mode==Effects::Hall;
        const double amount=d.wet*(d.style==OutputStyle::Speaker?.55:1.);
        bool any=!d.returnAudio.empty();
        if(any){
            for(int i=0;i<samples;i++)left[i]=right[i]=d.returnAudio.front()[i]*.32;
            d.returnAudio.pop_front();
        }
        for (auto &[id,speaker]:d.streams) {
            auto &q=speaker.queue;
            while(q.size()<samples&&decode(id,now)){}
            bool active=!q.empty();
            if(!active&&!speaker.flush)continue;
            any=true;
            if(active)++sources;
            std::array<float,samples> pcm{};
            const double target=now-d.priorityAt<280&&!d.priority.contains(id)?.36:1.;
            speaker.attenuation+=(target-speaker.attenuation)*(target<speaker.attenuation?.6:.12);
            float gain=d.levels.value(id,100)*speaker.attenuation/100.f;
            for(int i=0;i<samples&&!q.empty();i++){pcm[i]=q.front()*gain;q.pop_front();}
            if(active)speaker.flush=hallOn?2:spatialOn?1:0;else --speaker.flush;
            if(hallOn){
                speaker.echoes.locate(d.positions.value(id));
                speaker.echoes.render(pcm,left,right,amount);
                for(int i=0;i<samples;++i)diffuse[i]+=pcm[i];
            }
            if(spatialOn&&d.angles.contains(id))
                speaker.space.render(d.angles[id],d.hrtf&&d.style!=OutputStyle::Speaker,pcm,left,right);
            else for(int i=0;i<samples;++i){left[i]+=pcm[i];right[i]+=pcm[i];}
        }
        if(hallOn){
            if(sources)d.hall.remaining=44;
            if(d.hall.remaining){
                any=true;d.hall.render(diffuse,left,right,amount/(1.+qMax(0,sources-1)*.65));
                if(!--d.hall.remaining)d.hall.clear();
            }
        }
        if (!any&&!reference) break;
        double loudness=0;
        std::array<float,2*samples> mix{};
        for(int i=0;i<samples;++i){
            double mono=.5*(left[i]+right[i]);loudness+=mono*mono;
            mix[2*i]=float(left[i]*d.volume/32768.);
            mix[2*i+1]=float(right[i]*d.volume/32768.);
        }
        opus_pcm_soft_clip(mix.data(),samples,2,d.clip.data());
        for(int i=0;i<samples*2;i++)b.pcm[i]=short(mix[i]*32767);
        d.farLevel=std::max(d.farLevel,d.volume*std::sqrt(loudness/samples));
#ifdef Q_OS_WIN
        if(d.mixEngine){
            if(!d.mixEngine.write(b.pcm.data())){microphone(false);timer.stop();emit routeChanged();return;}
            padding+=960;
        }else if(waveOutWrite(d.output,&b.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){
#else
        if(d.outStream->write(reinterpret_cast<const char*>(b.pcm.data()),sizeof(b.pcm))!=sizeof(b.pcm)){
#endif
            close();emit warning("播放设备不可用，请重新连接语音");return;
        }
        ++queued;
        if(reference&&(!d.systemReference.isValid()||d.systemReference.elapsed()>95)){
            int delay=queued*20+10;
#ifdef Q_OS_WIN
            if(d.mixEngine)delay=padding/48+d.mixEngine.latency+10;
            if(d.micEngine)delay+=d.micEngine.latency+d.micEngine.pending.size()/96;
#endif
            d.apm.delay(delay);d.apm.render(b.pcm);
        }
    }
}
