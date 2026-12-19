#include "voice_link.h"
#include <opus.h>

VoiceLink::VoiceLink(){
    // Children move to the link thread with this object.
    udp.setParent(this);tick.setParent(this);
    tick.setInterval(250);
    connect(&tick,&QTimer::timeout,this,[this]{udp.tick(gate.load()!=closed);publish();});
    connect(&udp,&Datagram::voice,this,&VoiceLink::receive);
    connect(&udp,&Datagram::changed,this,[this]{publish();emit changed();});
    connect(&udp,&Datagram::resync,this,&VoiceLink::resync);
}
void VoiceLink::begin(){later([this]{clock.start();tick.start();});}
void VoiceLink::setup(const QHostAddress &host,quint16 port,const QByteArray &key,const QByteArray &tx,const QByteArray &rx){
    later([this,host,port,key,tx,rx]{udp.setup(host,port,key,tx,rx);publish();});
}
void VoiceLink::resume(const QHostAddress &host,quint16 port){
    later([this,host,port]{
        const auto c=udp.cipher;
        if(c.key.size()==16)udp.setup(host,port,c.key,c.tx,c.rx);
        publish();
    });
}
void VoiceLink::store(const QByteArray &key,const QByteArray &tx,const QByteArray &rx){
    // Sync-only sessions keep the negotiated keys without opening UDP.
    later([this,key,tx,rx]{
        if(key.size()==16&&tx.size()==16&&rx.size()==16){udp.cipher.key=key;udp.cipher.tx=tx;udp.cipher.rx=rx;}
        else if(key.isEmpty()&&rx.size()==16)udp.cipher.rx=rx;
    });
}
void VoiceLink::reset(bool keepCipher){
    {QMutexLocker hold(&lock);published={};route.reset();}
    later([this,keepCipher]{
        auto cipher=udp.cipher;
        udp.reset();
        // Turning voice off and on within one TLS session must not reuse nonces.
        if(keepCipher)udp.cipher=std::move(cipher);
        else sequence=sent=sentUdp=0;
        talkedAt=-1000;
        publish();
    });
}
void VoiceLink::requestNonce(){
    later([this]{
        if(udp.cipher.tx.size()==16)emit nonce(udp.cipher.tx);
        else{udp.reset();publish();}
    });
}
void VoiceLink::post(const QByteArray &payload,bool end,int to){
    later([this,payload,end,to,stamp=gate.load()]{send(payload,end,to,stamp);});
}
void VoiceLink::setRoute(std::shared_ptr<const VoiceRoute> next){
    QMutexLocker hold(&lock);route=std::move(next);
}
LinkStats VoiceLink::stats()const{
    QMutexLocker hold(&lock);return published;
}
void VoiceLink::encoded(const QByteArray &payload,quint64 ticket){
    const int recipient=target.load();
    if(ticket==closed||ticket!=gate.load())return;
    const auto now=clock.elapsed();
    if(payload.isEmpty()){talkedAt=-1000;emit talking(false);}
    else if(now-talkedAt>=100){talkedAt=now;emit talking(true);}
    send(payload,payload.isEmpty(),recipient,ticket);
}
void VoiceLink::finish(){
    tick.stop();udp.reset();
}
void VoiceLink::receive(const QByteArray &frame){
    std::shared_ptr<const VoiceRoute> r;
    {QMutexLocker hold(&lock);r=route;}
    mumble::Heard heard;
    if(!r||!mumble::hear(frame,r->me,
        [&r](int id,mumble::Speaker &u){
            auto it=r->users.constFind(id);
            if(it==r->users.cend())return false;
            u=*it;return true;
        },
        [&r](int channel){return r->quiet.contains(channel);},
        [this](int id,quint64 serial){emit silentFrame(id,serial);},heard))return;
    if(heard.directed)emit whispered(int(heard.from));
    emit packet(heard.from,heard.seq,heard.payload,heard.end,heard.serial);
}
void VoiceLink::send(const QByteArray &payload,bool end,int to,quint64 stamp){
    if(stamp!=gate.load())return;
    if(payload.isEmpty()&&!end)return;
    auto frame=QByteArray(1,char(128|(to&31)))+mumble::voiceInt(sequence)+mumble::voiceInt(payload.size()|(end?8192:0))+payload;
    if(udp.deliver(frame))++sentUdp;else emit tunnel(frame,stamp);
    ++sent;
    sequence+=end?1:qMax(1,opus_packet_get_nb_samples(reinterpret_cast<const unsigned char*>(payload.constData()),payload.size(),48000)/480);
}
void VoiceLink::publish(){
    LinkStats s;
    s.active=udp.active;s.ping=udp.udpPath.ms;s.jitter=udp.udpPath.jitter();s.switches=udp.switches;
    s.good=udp.cipher.good;s.lost=udp.cipher.lost;s.late=udp.cipher.late;s.received=udp.udpCount;
    s.sent=sent;s.sentUdp=sentUdp;s.history=udp.events();
    QMutexLocker hold(&lock);published=std::move(s);
}
