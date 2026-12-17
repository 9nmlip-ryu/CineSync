#pragma once
// Minimal Mumble control-channel helpers shared by Voice, the sync tests and the
// headless Mumble probe. Only the protobuf subset CineSync needs is implemented.
#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QtEndian>

namespace mumble {
// Limits enforced by murmur 1.5 (src/MumbleConstants.h, Server::msgPluginDataTransmission).
constexpr int pluginDataType=26;
constexpr int pluginDataMax=1000;
constexpr int pluginIdMax=100;

inline QByteArray varint(quint64 n){
    QByteArray out;
    while(n>127){out.append(char(128|(n&127)));n>>=7;}
    return out.append(char(n));
}
inline QByteArray num(int id,quint64 n){return varint(quint64(id)*8)+varint(n);}
inline QByteArray bytes(int id,const QByteArray &b){return varint(quint64(id)*8+2)+varint(quint64(b.size()))+b;}
inline QByteArray str(int id,const QString &s){return bytes(id,s.toUtf8());}
inline QByteArray frame(int type,const QByteArray &payload){
    QByteArray b(6,0);
    qToBigEndian(quint16(type),b.data());qToBigEndian(quint32(payload.size()),b.data()+2);
    return b+payload;
}

struct Packet{
    QMap<int,quint64> n;
    QMap<int,QByteArray> t;
    QMap<int,QList<quint64>> numbers;
    QMap<int,QList<QByteArray>> fields;
    QMap<int,quint32> fixed;
    QList<quint64> repeated;   // unpacked or packed varints of field `list`
    int list=-1;
    QString text(int k)const{return QString::fromUtf8(t.value(k));}
    bool parse(const QByteArray &data,int listField=-1){
        int i=0;n.clear();t.clear();numbers.clear();fields.clear();fixed.clear();list=listField;repeated.clear();
        auto read=[&](const QByteArray &src,int &at,quint64 &v){
            v=0;
            for(int bit=0;bit<64&&at<src.size();bit+=7){
                uchar c=src[at++];v|=quint64(c&127)<<bit;if(!(c&128))return true;
            }
            return false;
        };
        for(int j=0;i<data.size();++j){
            quint64 k,v;
            if(j>10000||!read(data,i,k)||k<8||k>0xffffffffu)return false;
            int id=int(k>>3);
            switch(k&7){
                case 0: if(!read(data,i,v))return false;n[id]=v;numbers[id]<<v;if(id==list)repeated<<v;break;
                case 1: if(data.size()-i<8)return false;i+=8;break;
                case 2:{
                    if(!read(data,i,v)||v>quint64(data.size()-i))return false;
                    auto field=data.mid(i,int(v));t[id]=field;fields[id]<<field;i+=int(v);
                    if(id==list){
                        int at=0;quint64 item;
                        while(at<field.size()){if(!read(field,at,item))return false;repeated<<item;}
                    }
                    break;
                }
                case 5: if(data.size()-i<4)return false;fixed[id]=qFromLittleEndian<quint32>(data.constData()+i);i+=4;break;
                default:return false;
            }
        }
        return i==data.size();
    }
};

// MumbleProto::PluginDataTransmission (message type 26).
struct PluginMessage{
    int sender=-1;
    QList<quint32> receivers;
    QByteArray data,id;
};
inline QByteArray pluginData(const QList<quint32> &receivers,const QByteArray &id,const QByteArray &data){
    QByteArray packed;
    for(auto r:receivers)packed+=varint(r);
    return (packed.isEmpty()?QByteArray():bytes(2,packed))+bytes(3,data)+bytes(4,id);
}
inline bool parsePluginData(const QByteArray &raw,PluginMessage &out){
    Packet p;
    if(!p.parse(raw,2)||!p.t.contains(3)||!p.t.contains(4))return false;
    out.sender=p.n.contains(1)?int(p.n.value(1)):-1;
    out.receivers.clear();
    for(auto r:p.repeated)out.receivers<<quint32(r);
    out.data=p.t.value(3);out.id=p.t.value(4);
    return true;
}
}
