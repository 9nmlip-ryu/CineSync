#include "voice_quality.h"
#include <algorithm>
namespace cinema {
Profile Profile::select(const QVariantMap &s){
    Profile p;
    switch(s.value("quality",0).toInt()){
        case 1:p.kbps=64;p.balance=false;break;
        case 2:p.frameMs=10;p.floorMs=10;p.ceilingMs=40;break;
        case 3:p.kbps=48;p.floorMs=30;break;
        case 4:p.kbps=28;p.floorMs=60;p.ceilingMs=120;break;
        case 5:
            p.kbps=qBound(12,s.value("kbps",40).toInt(),96);
            p.frameMs=s.value("shortFrames").toBool()?10:20;
            p.floorMs=qBound(10,s.value("bufferMs",30).toInt(),100);
            p.ceilingMs=120;p.fec=s.value("fec",true).toBool();
            break;
    }
    p.deep=s.value("deepPLC",true).toBool();
    p.balance=s.value("balance",p.balance).toBool();
    return p;
}
int Profile::bitrate(int maxBps,bool tunnel) const{
    // Allow for transport and Mumble headers. Do not consume the entire allowance with payload.
    int budget=maxBps>0?maxBps-((tunnel?64:44)*8000/frameMs):96000;
    return qBound(6000,qMin(kbps*1000,budget),96000);
}
Stream::Stream(){
    int err;
    decoder=opus_decoder_create(48000,1,&err);
    jitter=jitter_buffer_init(1);
    int margin=0;
    if(jitter)jitter_buffer_ctl(jitter,JITTER_BUFFER_SET_MARGIN,&margin);
}
Stream::~Stream(){
    if(decoder)opus_decoder_destroy(decoder);
    if(jitter)jitter_buffer_destroy(jitter);
}
void Stream::reset(){
    jitter_buffer_reset(jitter);
    opus_decoder_ctl(decoder,OPUS_RESET_STATE);
    running=false;first=-1;newest=next=endAt=0;gaps=0;step=2;packets.clear();
}
bool Stream::put(quint64 seq,const QByteArray &bytes,bool end,qint64 now,const Profile &p){
    if(!jitter||!decoder||seq>(quint64(1)<<54)||bytes.size()>1275)return false;
    if(bytes.isEmpty()){
        if(end&&first>=0&&seq>=newest&&seq-newest<=12)endAt=seq;
        return false;
    }
    int samples=opus_packet_get_nb_samples(reinterpret_cast<const unsigned char*>(bytes.constData()),bytes.size(),48000);
    if(samples<=0||samples%480||samples>5760)return false;
    if(last>=0&&(now-last>480||seq>newest+90))reset();
    if(first<0&&last>=0&&now-last<=480&&havePlayed&&seq<playedUntil){++stats.discarded;return false;}
    if(last>=0&&now-last>480)havePlayed=false;
    if((running&&seq<next)||packets.contains(seq)||seq+90<newest){stats.discarded++;return false;}
    if(packets.size()>=30){stats.discarded+=packets.size();reset();}
    if(first<0){
        first=now;active=p;
        stats.delay=qBound(p.floorMs,p.floorMs+int(variation*2),p.ceilingMs);
        int margin=stats.delay/10;
        jitter_buffer_ctl(jitter,JITTER_BUFFER_SET_MARGIN,&margin);
        opus_decoder_ctl(decoder,OPUS_SET_COMPLEXITY(p.deep?6:0));
    }else if(seq>newest){
        lastVariation=now;
        variation+=.08*(qMin(150.,std::abs(double(now-last)-10.*(seq-newest)))-variation);
    }
    if(seq>=newest){newest=seq;last=now;}
    if(end&&seq>=newest)endAt=seq+samples/480;
    else if(seq>=endAt)endAt=0;
    JitterBufferPacket buf{};
    buf.timestamp=quint32(seq);buf.span=samples/480;buf.len=bytes.size();buf.data=const_cast<char*>(bytes.constData());
    jitter_buffer_put(jitter,&buf);
    packets.insert(seq,bytes);
    return true;
}
int Stream::take(qint64 now,short *out){
    if(first<0||(!running&&now-first<stats.delay))return 0;
    if(!running){next=packets.firstKey();running=true;}
    if(endAt&&next>=endAt){reset();return 0;}
    if(gaps>=2&&(packets.isEmpty()||packets.firstKey()>next)){
        // Long holes should restart at the next real packet, without seconds of PLC.
        auto tail=packets;const auto end=endAt;
        reset();
        for(auto it=tail.cbegin();it!=tail.cend();++it)put(it.key(),it.value(),false,now,active);
        endAt=end;return 0;
    }
    std::array<char,1275> data{};
    JitterBufferPacket buf{};buf.data=data.data();buf.len=data.size();
    spx_int32_t offset=0;
    int want=step;
    if(!packets.isEmpty()){
        if(packets.firstKey()==next){
            const auto &raw=packets.first();
            want=opus_packet_get_nb_samples(reinterpret_cast<const unsigned char*>(raw.constData()),raw.size(),48000)/480;
        }else want=qBound(1,int(packets.firstKey()-next),step);
    }
    const int status=jitter_buffer_get(jitter,&buf,want,&offset);
    int count=0;
    if(status==JITTER_BUFFER_OK){
        quint64 seq=next+qint32(buf.timestamp-quint32(next));
        step=qBound(1,int(buf.span),12);
        next=seq+step;gaps=0;
        count=opus_decode(decoder,reinterpret_cast<const unsigned char*>(data.data()),buf.len,out,5760,0);
        if(count>0){stats.decoded++;playedUntil=next;havePlayed=true;}
    }else{
        const int span=qBound(1,int(buf.span),12);
        const bool missing=status==JITTER_BUFFER_MISSING;
        // FEC is usable only if the following packet already arrived, without adding delay.
        const auto following=missing?packets.value(next+span):QByteArray();
        const auto *ptr=reinterpret_cast<const unsigned char*>(following.constData());
        const bool fec=!following.isEmpty()&&opus_packet_has_lbrr(ptr,following.size())==1;
        count=opus_decode(decoder,fec?ptr:nullptr,fec?following.size():0,out,span*480,fec);
        if(fec)++stats.fec;else ++stats.concealed;
        if(missing){next+=span;gaps++;}
    }
    while(!packets.isEmpty()&&packets.firstKey()<next)packets.erase(packets.begin());
    jitter_buffer_tick(jitter);
    return qMax(0,count);
}
double Gain::update(double rms,bool enabled){
    if(!enabled){energy=0;return scale=1;}
    if(rms>180)energy=energy>0?.92*energy+.08*rms:rms;
    const double target=energy>0?std::clamp(3100./energy,.4,2.0):1.;
    scale+=(target-scale)*(target<scale?.24:.025);
    return scale;
}
bool Gate::open(double level,double probability,double threshold,bool adaptive,int release){
    const bool probable=probability<0||probability>(hold>0?.24:.48);
    if(!hold&&(!probable||level<threshold))floor+=.03*(std::clamp(level,10.,1200.)-floor);
    const double trigger=adaptive?qMax(threshold,qMin(720.,floor*2.2)):threshold;
    if(probable&&level>trigger*(hold?.7:1.))hold=release;
    if(!hold)return false;
    --hold;return true;
}
}
