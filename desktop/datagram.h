#pragma once
#include <QByteArray>
#include <QSet>
#include <QUdpSocket>
#include <QElapsedTimer>
#include <QVariantMap>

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
    int tcpPing=-1,udpPing=-1;
    quint64 tcpCount=0,udpCount=0,upLost=0,upGood=0;
signals:
    void voice(QByteArray frame);
    void changed();
private:
    QUdpSocket sock;
    QElapsedTimer timer;
    qint64 last=0,lastProbe=-3000,drop=-100000,hold=5000;
    int streak=0;
    bool ready=false;
    QStringList history;
    void route(bool udp);
};
