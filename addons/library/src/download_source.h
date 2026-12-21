#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <QUrlQuery>
#include "../transfer/public_tracker.h"

// Compare binary info hashes, not display names or the spelling of a magnet.
namespace download {
inline QString identity(QString hash){
    if(hash.startsWith("magnet:?",Qt::CaseInsensitive)){
        const auto ids=QUrlQuery(QUrl(hash)).allQueryItemValues("xt",QUrl::FullyDecoded);
        QString v2;
        for(const auto &id:ids){
            if(id.startsWith("urn:btih:",Qt::CaseInsensitive))return identity(id.mid(9));
            if(id.startsWith("urn:btmh:1220",Qt::CaseInsensitive)&&id.size()==77)
                v2=QString::fromLatin1(QByteArray::fromHex(id.mid(13).toLatin1()).toHex());
        }
        return v2.size()==64&&v2!=QString(64,'0')?v2:QString();
    }
    if(hash.size()==32){
        static const QString digits="ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        QByteArray bytes;quint32 word=0;int bits=0;
        for(auto ch:hash.toUpper()){
            int n=digits.indexOf(ch);if(n<0)return {};
            word=(word<<5)|quint32(n);bits+=5;
            if(bits>=8){bits-=8;bytes+=char(word>>bits);}
        }
        hash=QString::fromLatin1(bytes.toHex());
    }
    static const QRegularExpression valid("^[A-Fa-f0-9]{40}\\z");
    return valid.match(hash).hasMatch()&&hash!=QString(40,'0')?hash.toLower():QString();
}
inline QString magnet(QString hint,QString alternate={}){
    auto id=identity(hint);if(id.isEmpty())id=identity(alternate);
    if(id.isEmpty())return {};
    auto result=QString("magnet:?xt=urn:")+(id.size()==40?"btih:":"btmh:1220")+id;
    QStringList seen;
    for(const auto &link:{hint,alternate}){
        if(!link.startsWith("magnet:?",Qt::CaseInsensitive)||identity(link)!=id)continue;
        const auto trackers=QUrlQuery(QUrl(link)).allQueryItemValues("tr",QUrl::FullyDecoded);
        for(const auto &item:trackers){
            const auto tracker=QString::fromStdString(transfer_policy::publicTracker(item.toStdString()));
            QUrl url(tracker,QUrl::StrictMode);
            if(!url.isValid()||url.host().isEmpty()||seen.contains(tracker))continue;
            const auto suffix="&tr="+QUrl::toPercentEncoding(tracker);
            if(result.size()+suffix.size()>8192||seen.size()>=32)break;
            result+=suffix;seen<<tracker;
        }
    }
    return result;
}
inline QByteArray readFile(const QString &file,int limit=16*1024*1024){
    QFile f(file);
    if(!f.open(QIODevice::ReadOnly)||f.size()>limit)return {};
    auto raw=f.read(limit+1);
    return raw.size()<=limit?raw:QByteArray();
}
// Locate the exact encoded info dictionary. The worker still validates the
// torrent layout, priorities and paths using libtorrent before any transfer.
inline QString torrentId(QByteArrayView raw,QString *display=nullptr){
    if(raw.size()<10||raw.size()>16*1024*1024||raw[0]!='d')return {};
    qsizetype pos=1;
    auto string=[&](QByteArrayView &out){
        if(pos>=raw.size()||raw[pos]<'0'||raw[pos]>'9')return false;
        qsizetype len=0;
        while(pos<raw.size()&&raw[pos]>='0'&&raw[pos]<='9'){
            len=len*10+raw[pos++]-'0';if(len>raw.size())return false;
        }
        if(pos>=raw.size()||raw[pos++]!=':'||len>raw.size()-pos)return false;
        out=raw.sliced(pos,len);pos+=len;return true;
    };
    QString name;
    bool v2=false,pieces=false;
    auto skip=[&](auto &self,int depth,bool info)->bool{
        if(depth>80||pos>=raw.size())return false;
        const char tag=raw[pos];
        if(tag=='i'){
            ++pos;const auto start=pos;
            while(pos<raw.size()&&raw[pos]!='e'){
                if((raw[pos]<'0'||raw[pos]>'9')&&(pos!=start||raw[pos]!='-'))return false;
                ++pos;
            }
            if(pos==start||pos>=raw.size())return false;
            ++pos;return true;
        }
        QByteArrayView key;
        if(tag!='d'&&tag!='l')return string(key);
        ++pos;
        while(pos<raw.size()&&raw[pos]!='e'){
            if(tag=='d'&&!string(key))return false;
            if(info&&key=="meta version")v2=true;
            if(info&&key=="pieces")pieces=true;
            if(info&&display&&(key=="name"||key=="name.utf-8")&&pos<raw.size()&&raw[pos]>='0'&&raw[pos]<='9'){
                QByteArrayView value;if(!string(value))return false;
                if(value.size()<=1024&&(name.isEmpty()||key=="name.utf-8"))name=QString::fromUtf8(value);
                continue;
            }
            if(!self(self,depth+1,false))return false;
        }
        if(pos>=raw.size())return false;
        ++pos;return true;
    };
    QByteArrayView info;
    while(pos<raw.size()&&raw[pos]!='e'){
        QByteArrayView key;if(!string(key))return {};
        const auto start=pos;
        if(!skip(skip,0,key=="info"))return {};
        if(key=="info"){
            if(!info.isEmpty()||raw[start]!='d')return {};
            info=raw.sliced(start,pos-start);
        }
    }
    if(info.isEmpty()||pos+1!=raw.size())return {};
    if(display)*display=name.simplified();
    return QString::fromLatin1(QCryptographicHash::hash(info,v2&&!pieces?QCryptographicHash::Sha256:QCryptographicHash::Sha1).toHex());
}
}
