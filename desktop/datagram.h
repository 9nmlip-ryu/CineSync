#pragma once
#include <QByteArray>
#include <QSet>
#include <QUdpSocket>
#include <QElapsedTimer>
#include <QVariantMap>

// Round trip of one path and its smoothed variation.
struct PingTrack {
    int ms=-1;
    double noise=-1;
    void record(int value){
        if(value<0||value>60000)return;
        if(ms>=0){
            double delta=qAbs(ms-value);
            noise=noise<0?delta:.75*noise+.25*delta;
        }
        ms=value;
    }
    int jitter()const{return noise<0?-1:qRound(noise);}
};
struct MumbleCipher {
    QByteArray key,tx,rx;
    quint64 good=0,lost=0,late=0;
    QSet<QByteArray> seen;
    QByteArray seal(QByteArray data);
    QByteArray open(QByteArray data);
};
class Datagram final:public QObject {
    Q_OBJECT
public:
    Datagram();
    void reset();
    void setup(QHostAddress host,quint16 port,QByteArray key,QByteArray tx,QByteArray rx);
    void tick(bool speaking);
    bool deliver(const QByteArray &data);
    MumbleCipher cipher;
    bool active=false;
    QString stats() const;
    QStringList events()const{return history;}
    int switches=0;
    PingTrack tcpPath,udpPath;
    int jitterMs()const{return (active?udpPath:tcpPath).jitter();}
    void recordPing(bool udp,int ms){(udp?udpPath:tcpPath).record(ms);}
    quint64 tcpCount=0,udpCount=0,upLost=0,upGood=0;
signals:
    void voice(QByteArray frame);
    void changed();
    // Ask the server for a fresh decrypt nonce (an empty CryptSetup), as the
    // Mumble client does after 5 s without a datagram that decrypts.
    void resync();
private:
    QUdpSocket sock;
    QElapsedTimer timer;
    qint64 last=0,lastProbe=-3000,drop=-100000,hold=5000,lastGood=0,lastResync=-100000;
    int streak=0;
    bool ready=false;
    QStringList history;
    void route(bool udp);
    void note(const QString &text);
};
