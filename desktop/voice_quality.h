#pragma once
#include <QVariantMap>
#include <QByteArray>
#include <QMap>
#include <array>
#include <cmath>
#include <opus.h>
#include <speex/speex_jitter.h>

// Mumble timestamps count 10 ms units, independently for every speaker.
// Audio remains compressed until playout so late packets cannot rewind Opus.
namespace cinema {
struct Profile {
    int kbps=40, frameMs=20, floorMs=20, ceilingMs=90;
    bool fec=true,deep=true,balance=true;
    static Profile select(const QVariantMap &settings);
    int bitrate(int maxBps,bool tunnel) const;
};
class Stream {
    JitterBuffer *jitter=nullptr;
    OpusDecoder *decoder=nullptr;
    QMap<quint64,QByteArray> packets;
    qint64 first=-1,last=-1,lastVariation=-1;
    quint64 newest=0,next=0,endAt=0;
    Profile active;
    double variation=0;
    int step=2,gaps=0;
    bool running=false,havePlayed=false;
    quint64 playedUntil=0;
    void reset();
public:
    struct Stats { int decoded=0,discarded=0,concealed=0,fec=0,delay=0; } stats;
    Stream();
    ~Stream();
    Stream(const Stream&)=delete;
    bool put(quint64 sequence,const QByteArray &bytes,bool end,qint64 now,const Profile &profile);
    int take(qint64 now,short *out);
    int jitterMs(qint64 now)const{
        return lastVariation>=0&&now-lastVariation<=2000?qRound(variation):-1;
    }
    bool expired(qint64 now)const{return last>=0&&now-last>15000;}
};
struct Gain {
    double scale=1,energy=0;
    double update(double rms,bool enabled);
};
struct Gate {
    int hold=0;
    double floor=64;
    double trigger=0;       // what the last frame had to be louder than
    bool open(double level,double probability,double threshold,bool adaptive,int release);
};
}
