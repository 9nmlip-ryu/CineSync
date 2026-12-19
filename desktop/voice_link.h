#pragma once
#include "datagram.h"
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QtEndian>
#include <atomic>
#include <climits>
#include <memory>

namespace mumble {
// Integers in legacy voice packets (Mumble's PacketDataStream encoding).
inline QByteArray voiceInt(quint64 n){
    QByteArray b(8,0);
    qToBigEndian(n,b.data());
    for(int i=1;i<=4;++i) if(n<(quint64(1)<<(7*i))){
        auto v=b.right(i);v[0]=char(uchar(v[0])|(256-(256>>(i-1))));return v;
    }
    return n<=0xffffffffu?QByteArray(1,char(240))+b.right(4):QByteArray(1,char(244))+b;
}
inline bool takeVoiceInt(const QByteArray &b,int &i,quint64 &n){
    if(i>=b.size())return false;
    uchar c=b[i++];
    int more=c<128?0:c<192?1:c<224?2:c<240?3:c<244?4:c<248?8:-1;
    if(more<0||i+more>b.size())return false;
    n=more<4?c&(127>>more):0;
    while(more--)n=(n<<8)|uchar(b[i++]);
    return true;
}
struct Speaker {int channel=0;quint64 serial=0;bool heard=false;};
struct Listener {bool open=false;int session=-1,target=0,channel=0;};
struct Heard {quint32 from=0;quint64 seq=0,serial=0;QByteArray payload;bool end=false,directed=false;};
// Who may be heard. Shared by the TLS path (UI thread, live state) and the UDP
// path (link thread, a copy of that state). find(id,speaker) looks a user up;
// quiet(channel) tells whether we stopped listening to that channel.
template<class Find,class Quiet,class Silent>
bool hear(const QByteArray &data,const Listener &me,Find find,Quiet quiet,Silent silent,Heard &out){
    if(!me.open||data.isEmpty()||(uchar(data[0])>>5)!=4)return false;
    quint64 from,seq,size;int i=1;
    if(!takeVoiceInt(data,i,from)||!takeVoiceInt(data,i,seq)||!takeVoiceInt(data,i,size))return false;
    const bool end=size&8192;size&=8191;
    if((!size&&!end)||size>1275||i+size>quint64(data.size())||from>INT_MAX)return false;
    Speaker u;
    if(!find(int(from),u)||(me.session==int(from)&&me.target!=31))return false;
    const int context=uchar(data[0])&31;
    const bool directed=context==1||context==2;
    if(!directed&&u.channel!=me.channel&&quiet(u.channel))return false;
    // Only signal presence for a muted peer. Never copy or decode their payload.
    if(!u.heard){
        if(size&&int(from)!=me.session)silent(int(from),u.serial);
        return false;
    }
    out={quint32(from),seq,u.serial,data.mid(i,int(size)),end,directed};
    return true;
}
}

// The UI thread's view of who may be heard, copied for the link thread.
struct VoiceRoute {
    mumble::Listener me;
    QHash<int,mumble::Speaker> users;
    QSet<int> quiet;
};
struct LinkStats {
    bool active=false;
    int ping=-1,jitter=-1,switches=0;
    quint64 good=0,lost=0,late=0,received=0,sent=0,sentUdp=0;
    QStringList history;
};

// Mumble UDP voice on its own thread. Datagrams are decrypted, checked against
// the route and handed to the audio thread, and encoded frames go out, without
// waiting for the UI thread. Frames that must use TLS come back via tunnel().
class VoiceLink final:public QObject {
    Q_OBJECT
public:
    static constexpr quint64 closed=~quint64(0);
    VoiceLink();
    // Any thread. Each runs on the link thread, in call order.
    void begin();
    void setup(const QHostAddress &host,quint16 port,const QByteArray &key,const QByteArray &tx,const QByteArray &rx);
    void resume(const QHostAddress &host,quint16 port);
    void store(const QByteArray &key,const QByteArray &tx,const QByteArray &rx);
    void reset(bool keepCipher);
    void requestNonce();
    void post(const QByteArray &payload,bool end,int target);
    // Any thread, effective immediately.
    void setRoute(std::shared_ptr<const VoiceRoute> next);
    void setGate(quint64 ticket){gate.store(ticket);}
    void setTarget(int value){target.store(value);}
    LinkStats stats()const;
    // Link thread.
    void encoded(const QByteArray &payload,quint64 ticket);
    void finish();
signals:
    void packet(quint32 session,quint64 seq,const QByteArray &payload,bool end,quint64 serial);
    void tunnel(const QByteArray &frame,quint64 ticket);
    void whispered(int session);
    void silentFrame(int session,quint64 serial);
    void talking(bool on);
    void changed();
    void resync();
    void nonce(const QByteArray &tx);
private:
    Datagram udp;
    QTimer tick;
    QElapsedTimer clock;
    mutable QMutex lock;
    std::shared_ptr<const VoiceRoute> route;
    LinkStats published;
    std::atomic<quint64> gate{closed};
    std::atomic_int target{0};
    quint64 sequence=0,sent=0,sentUdp=0;
    qint64 talkedAt=-1000;
    void receive(const QByteArray &frame);
    void send(const QByteArray &payload,bool end,int to,quint64 ticket);
    void publish();
    template<class F> void later(F &&f){QMetaObject::invokeMethod(this,std::forward<F>(f),Qt::QueuedConnection);}
};
