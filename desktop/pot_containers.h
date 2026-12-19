#pragma once
#include <QIODevice>
#include <QtEndian>
#include <QElapsedTimer>
#include <QSet>

namespace PotSeek::detail {
// Positive results require the complete local stream, never a cue or an
// extension alone. Bound input work even for corrupt or very large files.
struct PacketIndex {
    QIODevice &f;
    QElapsedTimer timer;
    int left=400000;
    explicit PacketIndex(QIODevice &device):f(device){timer.start();}
    bool next(){return --left>=0 && ((left&255)||timer.elapsed()<2500);}

    bool vint(qint64 end,quint64 &out,bool id=false){
        char c;
        if(f.pos()>=end||!f.getChar(&c)||!c)return false;
        unsigned mask=128,n=1;
        while(!(quint8(c)&mask)){mask>>=1;++n;}
        if((id&&n>4)||end-f.pos()<qint64(n-1))return false;
        out=id?quint8(c):quint8(c)&(mask-1);
        for(unsigned i=1;i<n;++i){
            if(!f.getChar(&c))return false;
            out=(out<<8)|quint8(c);
        }
        return id||out!=((quint64(1)<<(7*n))-1);
    }
    template<class F>bool elements(qint64 end,F visit){
        while(f.pos()<end){
            quint64 id,size;
            if(!next()||!vint(end,id,true)||!vint(end,size)||size>quint64(end-f.pos()))return false;
            const auto stop=f.pos()+qint64(size);
            if(!visit(id,stop)||f.pos()>stop||(f.pos()!=stop&&!f.seek(stop)))return false;
        }
        return f.pos()==end;
    }
    quint64 video=0;
    QSet<quint64> tracks;
    int samples=0;
    bool track(qint64 end){
        quint64 number=0,kind=0;
        if(!elements(end,[&](quint64 id,qint64 stop){
            if(id==0x6d80)return false; // encoded/encrypted track
            if(id!=0xd7&&id!=0x83)return true;
            auto &value=id==0xd7?number:kind;
            if(value||stop<=f.pos()||stop-f.pos()>8)return false;
            while(f.pos()<stop){
                char c;if(!f.getChar(&c))return false;
                value=(value<<8)|quint8(c);
            }
            return value!=0;
        })||!kind||!number||tracks.contains(number)||tracks.size()>=128)return false;
        tracks.insert(number);
        if(kind==1){
            if(video)return false;
            video=number;
        }
        return true;
    }
    bool block(qint64 stop,bool simple){
        quint64 id;
        if(!vint(stop,id)||!tracks.contains(id)||stop-f.pos()<=3)return false;
        if(id!=video)return true;
        char header[3];
        if(f.read(header,3)!=3)return false;
        const auto flags=quint8(header[2]);
        if((flags&0x0e)||(simple&&!(flags&0x80)))return false; // lacing, invisible or delta
        ++samples;
        return true;
    }
    bool cluster(qint64 end){
        return elements(end,[&](quint64 id,qint64 stop){
            if(id==0xa3)return block(stop,true);
            if(id==0xaf||id==0xa1||id==0xfb)return false;
            if(id!=0xa0)return true;
            bool have=false;
            return elements(stop,[&](quint64 key,qint64 bound){
                if(key==0xfb||key==0xfd||key==0xa4)return false;
                if(key!=0xa1)return true;
                if(have)return false;
                have=true;
                return block(bound,false);
            })&&have;
        });
    }
    bool matroska(){
        bool format=false,segment=false,seenTracks=false;
        return elements(f.size(),[&](quint64 id,qint64 stop){
            if(id==0x1a45dfa3){
                if(format||segment)return false;
                return elements(stop,[&](quint64 key,qint64 bound){
                    if(key!=0x4282)return true;
                    if(format||bound-f.pos()>8)return false;
                    const auto doc=f.read(bound-f.pos());
                    format=doc=="matroska"||doc=="webm";
                    return format;
                })&&format;
            }
            if(id==0xec||id==0xbf)return true;
            if(id!=0x18538067||!format||segment)return false;
            segment=true;
            return elements(stop,[&](quint64 key,qint64 bound){
                if(key==0x1654ae6b){
                    if(seenTracks)return false;
                    seenTracks=true;
                    return elements(bound,[&](quint64 k,qint64 to){return k!=0xae||track(to);})&&video;
                }
                if(key==0x1f43b675)return video&&cluster(bound);
                return true;
            });
        })&&segment&&samples>0;
    }

    // Classic, single-RIFF AVI. Match each indexed video frame to a real
    // movi chunk. Reject missing indexes, partial indexes and OpenDML chains.
    template<class F>bool chunks(qint64 begin,qint64 end,F visit){
        for(auto pos=begin;pos<end;){
            char head[8];
            if(!next()||end-pos<8||!f.seek(pos)||f.read(head,8)!=8)return false;
            qint64 size=qFromLittleEndian<quint32>(head+4);
            qint64 stop=pos+8+size+(size&1);
            if(stop>end||!visit(QByteArrayView(head,4),pos+8,size))return false;
            pos=stop;
        }
        return true;
    }
    bool avi(){
        char head[12];
        if(f.read(head,12)!=12||QByteArrayView(head+8,4)!="AVI "||
           qFromLittleEndian<quint32>(head+4)+8LL!=f.size())return false;
        qint64 movi=0,moviEnd=0,index=0,count=0;
        if(!chunks(12,f.size(),[&](auto id,qint64 at,qint64 n){
            if(id=="LIST"&&n>=4&&f.read(4)=="movi"){
                if(movi)return false;
                movi=at;moviEnd=at+n;
            }else if(id=="idx1"){
                if(index||!n||n%16||n/16>190000)return false;
                index=at;count=n/16;
            }
            return true;
        })||!index||!movi||!f.seek(index))return false;
        auto data=f.read(count*16);
        if(data.size()!=count*16)return false;
        auto isVideo=[](QByteArrayView k){return k.last(2)=="dc"||k.last(2)=="db";};
        qint64 cursor=0,base=-1;
        QByteArray stream;
        const auto advance=[&]{
            while(cursor<count&&!isVideo(QByteArrayView(data.constData()+16*cursor,4)))++cursor;
        };
        if(!chunks(movi+4,moviEnd,[&](auto id,qint64 at,qint64 n){
            if(id=="LIST")return false;
            if(!isVideo(id))return true;
            if(stream.isEmpty())stream=id.first(2).toByteArray();
            advance();
            if(cursor==count||stream!=id.first(2)||!n)return false;
            const auto entry=data.constData()+16*cursor++;
            const auto offset=qFromLittleEndian<quint32>(entry+8);
            if(base<0)base=offset==at-8?0:movi;
            ++samples;
            return QByteArrayView(entry,4)==id&&(qFromLittleEndian<quint32>(entry+4)&0x10)!=0&&
                offset+base==at-8&&qFromLittleEndian<quint32>(entry+12)==n;
        }))return false;
        advance();
        return samples>0&&cursor==count;
    }
};
}
