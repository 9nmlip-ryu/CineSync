#pragma once
#include "pot_seek.h"
#include <cmath>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace PotSeek {
// An index can suggest where to try a correction. It never authorizes
// precise paused-frame seeking, which still needs the complete proof.
struct Profile {
    bool exact=false;
    QList<double> points;
    bool append(double seconds){
        if(!std::isfinite(seconds)||seconds<0||seconds>1e7||points.size()>=65536||
            (!points.isEmpty()&&seconds<=points.last()))return false;
        points.append(seconds);return true;
    }
};

inline bool mp4Points(QIODevice &f,Profile &out){
    using namespace detail;
    Index ix{f};
    Box moov;
    if(!ix.only({0,f.size()},"moov",moov))return false;
    bool video=false;
    return ix.walk(moov,[&](auto name,Box trak){
        if(name=="mvex")return false;
        if(name!="trak")return true;
        Box mdia,hdlr,head,minf,table,sync,times;
        if(!ix.only(trak,"mdia",mdia)||!ix.only(mdia,"hdlr",hdlr)||
           hdlr.end-hdlr.data<12||!f.seek(hdlr.data+8))return false;
        if(f.read(4)!="vide")return true;
        if(video||!ix.only(mdia,"mdhd",head)||!ix.only(mdia,"minf",minf)||
           !ix.only(minf,"stbl",table)||!ix.only(table,"stss",sync)||
           !ix.only(table,"stts",times))return false;
        video=true;
        // Bound the table work by run count, never by untrusted sample numbers.
        auto clockScale=[&](Box box)->quint32{
            if(box.end-box.data<16||!f.seek(box.data))return 0;
            auto a=f.read(qMin<qint64>(24,box.end-box.data));
            if(a.size()<16||quint8(a[0])>1||(a[0]&&a.size()<24))return 0;
            return qFromBigEndian<quint32>(a.constData()+(a[0]?20:12));
        };
        const auto scale=clockScale(head);
        Box composition,edits;
        auto optional=[&](Box parent,QByteArrayView key,Box &slot){
            return ix.walk(parent,[&](auto k,Box b){
                if(k!=key)return true;
                if(slot.data)return false;
                slot=b;return true;
            });
        };
        if(!scale||!optional(table,"ctts",composition)||!optional(trak,"edts",edits))return false;
        // One linear edit, optionally preceded by empty movie time. Reject
        // splices and rate changes rather than guessing a playback timeline.
        double shift=0;
        if(edits.data){
            Box el;
            if(!ix.only(edits,"elst",el)||el.end-el.data>48||!f.seek(el.data))return false;
            auto a=f.read(el.end-el.data);
            if(a.size()<20||quint8(a[0])>1)return false;
            const int w=a[0]?8:4,stride=w*2+4;
            auto n=qFromBigEndian<quint32>(a.constData()+4);
            if((n!=1&&n!=2)||a.size()!=8+stride*n)return false;
            for(unsigned i=0;i<n;i++){
                auto e=a.constData()+8+stride*i;
                if(qFromBigEndian<quint32>(e+2*w)!=65536)return false;
                qint64 t=w==4?qFromBigEndian<qint32>(e+w):qFromBigEndian<qint64>(e+w);
                if(i+1<n){
                    Box movie;
                    if(t!=-1||!ix.only(moov,"mvhd",movie))return false;
                    const auto rate=clockScale(movie);
                    if(!rate)return false;
                    shift=double(w==4?qFromBigEndian<quint32>(e):qFromBigEndian<quint64>(e))/rate;
                }else{
                    if(t<0)return false;
                    shift-=double(t)/scale;
                }
            }
        }
        auto readTable=[&](Box b,int width,int cap,bool allowSigned=false){
            const auto size=b.end-b.data;
            if(size<8+width||size>8+qint64(width)*cap||(size-8)%width||!f.seek(b.data))return QByteArray();
            auto a=f.read(size);
            if(a.size()!=size||qFromBigEndian<quint32>(a.constData()+4)!=(size-8)/width||
               (qFromBigEndian<quint32>(a.constData())&~(allowSigned?0x01000000u:0u)))return QByteArray();
            return a;
        };
        const auto ids=readTable(sync,4,65536);
        if(ids.isEmpty())return false;
        QList<double> pts;
        // Walk the two RLE tables independently, visiting only sync samples.
        auto runs=[&](Box box,bool offsets)->quint64{
            auto a=readTable(box,8,1048576,offsets);
            quint64 count=0;
            double dts=0;
            int j=8;
            for(int i=8;i<a.size();i+=8){
                auto p=a.constData()+i;
                const auto n=qFromBigEndian<quint32>(p);
                const double value=a[0]?double(qFromBigEndian<qint32>(p+4)):double(qFromBigEndian<quint32>(p+4));
                if(!n||(!offsets&&!value)||count+n>0xffffffffULL)return 0;
                while(j<ids.size()){
                    auto id=qFromBigEndian<quint32>(ids.constData()+j);
                    if(id>count+n)break;
                    if(id<=count||(j>8&&id<=qFromBigEndian<quint32>(ids.constData()+j-4)))return 0;
                    if(offsets)pts[(j-8)/4]+=value;
                    else pts.append(dts+value*(id-count-1));
                    j+=4;
                }
                if(!offsets)dts+=value*n;
                count+=n;
            }
            return j==ids.size()?count:0;
        };
        const auto samples=runs(times,false);
        if(!samples||(composition.data&&runs(composition,true)!=samples))return false;
        std::sort(pts.begin(),pts.end());
        for(double t:pts){
            double pos=t/scale+shift;
            if(pos>=-1e-6&&!out.append(qMax(0.,pos)))return false;
        }
        return true;
    })&&video&&out.points.size()>1;
}

inline bool mkvPoints(QIODevice &f,Profile &out){
    detail::PacketIndex ix(f);
    ix.left=100000;
    auto integer=[&](qint64 end,quint64 &v){
        if(end<=f.pos()||end-f.pos()>8)return false;
        v=0;char c;
        while(f.pos()<end){if(!f.getChar(&c))return false;v=(v<<8)|quint8(c);}
        return true;
    };
    quint64 scale=1000000;
    qint64 cues=0,stop=0;
    // Skip cluster bodies. Read the cue table after the track and clock
    // have been identified, regardless of their order in the segment.
    if(!ix.elements(f.size(),[&](quint64 k,qint64 end){
        if(k!=0x18538067)return true;
        const auto origin=f.pos();
        qint64 hint=-1;
        bool haveInfo=false;
        // Read indexed Cues before visiting clusters, including unknown-size
        // clusters. Only accept an in-segment pointer to the correct element.
        while(f.pos()<end){
            quint64 id,len;
            if(!ix.next()||!ix.vint(end,id,true)||!ix.vint(end,len)||len>quint64(end-f.pos()))return false;
            const auto bound=f.pos()+qint64(len);
            auto visit=[&](){
            if(id==0x114d9b74)return ix.elements(bound,[&](quint64 k,qint64 until){
                if(k!=0x4dbb)return true;
                quint64 type=0,pos=quint64(end);
                if(!ix.elements(until,[&](quint64 field,qint64 b){
                    if(field==0x53ab)return integer(b,type);
                    if(field==0x53ac)return integer(b,pos);
                    return true;
                }))return false;
                if(type==0x1c53bb6b&&pos<quint64(end-origin))hint=origin+qint64(pos);
                return true;
            });
            if(id==0x1549a966)haveInfo=true;
            if(ix.timer.elapsed()>350)return false;
            if(id==0x1654ae6b)return ix.elements(bound,[&](quint64 tag,qint64 b){return tag!=0xae||ix.track(b);});
            if(id==0x1549a966)return ix.elements(bound,[&](quint64 tag,qint64 b){return tag!=0x2ad7b1||integer(b,scale);});
            if(id==0x1c53bb6b){cues=f.pos();stop=bound;}
            return true;
            };
            if(!visit()||!f.seek(bound))return false;
            if(ix.video&&haveInfo&&hint>=bound&&!cues){
                if(f.seek(hint)&&ix.vint(end,id,true)&&id==0x1c53bb6b&&ix.vint(end,len)&&len<=quint64(end-f.pos())){
                    cues=f.pos();stop=cues+qint64(len);
                }
                hint=-1;
                if(!f.seek(bound))return false;
            }
            if(ix.video&&haveInfo&&cues)return f.seek(end);
        }
        return true;
    })||!ix.video||!cues||!scale||stop-cues>4*1024*1024||!f.seek(cues))return false;
    return ix.elements(stop,[&](quint64 id,qint64 end){
        if(id!=0xbb)return true;
        quint64 time=0;
        bool have=false,video=false;
        if(!ix.elements(end,[&](quint64 key,qint64 b){
            if(key==0xb3)return have=integer(b,time);
            if(key!=0xb7)return true;
            return ix.elements(b,[&](quint64 field,qint64 stop){
                if(field!=0xf7)return true;
                quint64 track;
                if(!integer(stop,track))return false;
                if(track==ix.video)video=true;
                return true;
            });
        }))return false;
        return !video||(have&&out.append(double(time)*scale/1e9));
    })&&out.points.size()>1;
}
inline Profile profile(const QString &path,qint64 bytes){
    Profile p;
#ifdef Q_OS_WIN
    auto name=QDir::fromNativeSeparators(path);
    if(name.size()<3||name.mid(1,2)!=":/"||!name[0].isLetter()||
       GetDriveTypeW(QDir::toNativeSeparators(name.left(3)).toStdWString().c_str())!=DRIVE_FIXED)return p;
#endif
    const QFileInfo info(path);
    if(!info.isFile()||info.isSymLink()||(bytes&&info.size()!=bytes))return p;
    p.exact=frameSeekable(path,bytes);
    if(p.exact)return p;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly))return p;
    if(!(f.peek(4)==QByteArray::fromHex("1a45dfa3")?mkvPoints(f,p):mp4Points(f,p)))p.points.clear();
    return p;
}
}
