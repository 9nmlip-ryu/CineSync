#include "datagram.h"
#include <QDateTime>
#include <QtEndian>
extern "C" int packet(uchar*,uchar*,uchar*,int,int,uchar*,uchar*);
namespace {
QByteArray next(QByteArray nonce,int delta){
    for(int i=0;i<16&&delta;++i){
        int n=uchar(nonce[i])+delta;
        nonce[i]=char(n);delta=n<0?-1:n>255?1:0;
    }
    return nonce;
}
QByteArray transform(QByteArray key,QByteArray nonce,QByteArray data,bool decrypt){
    if(key.size()!=16||nonce.size()!=16||data.size()>8192||data.isEmpty())return {};
    QByteArray result(data.size()+4,0);uchar tag[16]{};
    auto ptr=[](QByteArray &a){return reinterpret_cast<uchar*>(a.data());};
    if(!packet(ptr(key),ptr(nonce),ptr(data),int(data.size()),decrypt,ptr(result)+4,tag))return {};
    result[0]=nonce[0];memcpy(result.data()+1,tag,3);return result;
}
}
QByteArray MumbleCipher::seal(QByteArray data){
    if(tx.size()!=16)return {};
    tx=next(tx,1);return transform(key,tx,data,false);
}
QByteArray MumbleCipher::open(QByteArray raw){
    if(raw.size()<5||rx.size()!=16)return {};
    int gap=qint8(uchar(raw[0])-uchar(rx[0]));
    if(!gap||gap< -30)return {};
    auto nonce=next(rx,gap);
    if(seen.contains(nonce))return {};
    auto out=transform(key,nonce,raw.mid(4),true);
    if(out.isEmpty())return {};
    unsigned mismatch=0;
    for(int i=1;i<=3;++i)mismatch|=uchar(raw[i])^uchar(out[i]);
    if(mismatch)return {};
    if(gap>0){rx=nonce;lost+=gap-1;}else ++late;
    ++good;seen.insert(nonce);
    if(seen.size()>96){
        QSet<QByteArray> keep;
        for(int i=0;i<=30;++i)if(auto n=next(rx,-i);seen.contains(n))keep.insert(n);
        seen=keep;
    }
    return out.mid(4);
}
Datagram::Datagram(){
    // Parented so that the socket follows the link onto its thread.
    sock.setParent(this);
    connect(&sock,&QUdpSocket::readyRead,this,[this]{
        while(sock.hasPendingDatagrams()){
            QByteArray raw(8200,0);
            auto n=sock.readDatagram(raw.data(),raw.size());
            if(n<0)return;
            auto frame=cipher.open(raw.left(n));
            if(frame.isEmpty()){
                // The receive nonce can fall out of step after a long burst of
                // loss. Without a resync UDP would stay broken until reconnect.
                auto now=timer.elapsed();
                if(now-lastGood>5000&&now-lastResync>5000){
                    lastResync=now;
                    note("UDP 解密失步，已请求重新同步");
                    emit resync();
                }
                continue;
            }
            lastGood=timer.elapsed();
            if(uchar(frame[0])==32&&frame.size()==10&&uchar(frame[1])==244){
                auto now=timer.elapsed(),stamp=qFromBigEndian<qint64>(frame.constData()+2);
                if(stamp<0||stamp>now||now-stamp>4000)continue;
                recordPing(true,int(now-stamp));
                streak=now-last<3000?streak+1:1;last=now;
                if(drop<0||(streak>=3&&now-drop>=hold))route(true);
            }else if((uchar(frame[0])>>5)==4){++udpCount;emit voice(frame);}
        }
    });
}
void Datagram::route(bool udp){
    if(active==udp)return;
    active=udp;++switches;
    if(!active){
        hold=timer.elapsed()-drop<60000?qMin<qint64>(60000,hold*2):5000;streak=0;drop=timer.elapsed();
    }
    note(udp?"UDP 可用":"UDP 无响应，改用 TLS");
}
void Datagram::note(const QString &text){
    history<<QTime::currentTime().toString("HH:mm:ss")+"  "+text;
    while(history.size()>8)history.removeFirst();
    emit changed();
}
void Datagram::reset(){
    sock.abort();ready=active=false;cipher={};streak=0;last=0;lastProbe=-3000;drop=-100000;hold=5000;lastGood=0;lastResync=-100000;
    history.clear();switches=0;tcpPath=udpPath={};upGood=upLost=tcpCount=udpCount=0;
}
void Datagram::setup(QHostAddress host,quint16 port,QByteArray key,QByteArray tx,QByteArray rx){
    if(key.isEmpty()&&rx.size()==16){
        cipher.rx=rx;cipher.seen.clear();
        if(ready)note("UDP 解密已重新同步");
        return;
    }
    reset();
    if(key.size()!=16||tx.size()!=16||rx.size()!=16)return;
    timer.start();lastGood=0;lastResync=-100000;cipher.key=key;cipher.rx=rx;cipher.tx=tx;
    sock.connectToHost(host,port);ready=true;tick(false);
}
void Datagram::tick(bool speaking){
    if(!ready)return;
    auto now=timer.elapsed();
    if(active&&now-last>(speaking?2000:4700))route(false);
    if(now-lastProbe<(speaking?800:1500))return;
    QByteArray ping(10,0);ping[0]=32;ping[1]=char(244);qToBigEndian(now,ping.data()+2);
    auto data=cipher.seal(ping);lastProbe=now;
    if(data.isEmpty()||sock.write(data)!=data.size())route(false);
}
bool Datagram::deliver(const QByteArray &data){
    if(!active)return false;
    auto raw=cipher.seal(data);
    if(!raw.isEmpty()&&sock.write(raw)==raw.size())return true;
    route(false);return false;
}
QString Datagram::stats()const{
    auto rate=[](quint64 good,quint64 lost){
        return good+lost?QString::number(100.*lost/(good+lost),'f',1)+"%":QString("—");
    };
    return QString("语音路径   %1\nTLS 延迟   %2 ms     UDP 延迟   %3 ms\n接收语音包   UDP %4    TLS %5\n上行丢包   %6    下行丢包   %7    迟到 %8\n\n%9")
        .arg(active?"UDP":"TLS").arg(tcpPath.ms).arg(udpPath.ms).arg(udpCount).arg(tcpCount)
        .arg(rate(upGood,upLost)).arg(rate(cipher.good,cipher.lost>cipher.late?cipher.lost-cipher.late:0)).arg(cipher.late).arg(history.join("\n"));
}
