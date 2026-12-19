#pragma once
#include <QDir>
#include "pot_containers.h"
#include <QFile>
#include <QFileInfo>
#include <QtEndian>

// PotPlayer may round a seek down to the previous sync sample. Only allow
// sub-second transport alignment when the local video index proves that all
// samples are sync samples. Unknown formats keep the coarse-seek policy.
namespace PotSeek {
namespace detail {
struct Box { qint64 data=0,end=0; };
struct Index {
    QIODevice &file;
    int remaining=512;

    // Walk just the requested level, never searching inside media payloads.
    template<class F> bool walk(Box parent,F visit) {
        auto pos=parent.data;
        while(pos<parent.end){
            if(--remaining<0||parent.end-pos<8||!file.seek(pos))return false;
            char bytes[8];
            if(file.read(bytes,8)!=8)return false;
            quint64 size=qFromBigEndian<quint32>(bytes);
            const QByteArrayView name(bytes+4,4);
            int header=8;
            if(size==1){
                char large[8];
                if(parent.end-pos<16||file.read(large,8)!=8)return false;
                size=qFromBigEndian<quint64>(large);
                header=16;
            }
            if(size<quint64(header)||size>quint64(parent.end-pos))return false;
            const auto end=pos+qint64(size);
            if(!visit(name,Box{pos+header,end}))return false;
            pos=end;
        }
        return true;
    }
    bool only(Box parent,QByteArrayView type,Box &found) {
        return walk(parent,[&](auto key,Box box){
            if(key!=type)return true;
            if(found.data)return false;
            found=box;
            return true;
        })&&found.data;
    }
    bool allSync(Box table){
        Box sizes,times,sync;
        if(!walk(table,[&](auto key,Box box){
            if(key=="stps"||key=="stz2")return false;
            Box *slot=key=="stsz"?&sizes:key=="stts"?&times:key=="stss"?&sync:nullptr;
            if(!slot)return true;
            if(slot->data)return false;
            *slot=box;
            return true;
        }))return false;
        char head[12];
        if(sizes.end-sizes.data<12||!file.seek(sizes.data)||file.read(head,12)!=12)return false;
        const auto n=qFromBigEndian<quint32>(head+8);
        if(!n||qFromBigEndian<quint32>(head)!=0||
           sizes.end-sizes.data!=12+(qFromBigEndian<quint32>(head+4)?0:4LL*n))return false;
        // ISO BMFF omits stss when every sample is independently seekable.
        // Reject partial, empty or ambiguous tables and malformed timing data.
        if(sync.data){
            if(sync.end-sync.data!=8+4LL*n||!file.seek(sync.data)||file.read(head,8)!=8||
               qFromBigEndian<quint32>(head)!=0||qFromBigEndian<quint32>(head+4)!=n)return false;
            if(n>262144)return false;
            const auto ids=file.read(4LL*n);
            if(ids.size()!=4LL*n)return false;
            for(quint32 i=0;i<n;++i)if(qFromBigEndian<quint32>(ids.constData()+4*i)!=i+1)return false;
        }
        if(times.end-times.data<16||!file.seek(times.data)||file.read(head,8)!=8)return false;
        const auto entries=qFromBigEndian<quint32>(head+4);
        if(qFromBigEndian<quint32>(head)!=0||entries>8192||times.end-times.data!=8+8LL*entries)return false;
        quint64 total=0;
        for(quint32 i=0;i<entries;++i){
            if(file.read(head,8)!=8||!qFromBigEndian<quint32>(head+4))return false;
            total+=qFromBigEndian<quint32>(head);
        }
        return total==n;
    }
    bool inspect(){
        Box moov;
        bool media=false;
        if(!walk({0,file.size()},[&](auto key,Box box){
            if(key=="moof")return false;
            if(key=="mdat"&&box.data<box.end)media=true;
            if(key!="moov")return true;
            if(moov.data)return false;
            moov=box;
            return true;
        })||!moov.data||!media)return false;
        Box video;
        return walk(moov,[&](auto key,Box box){
            if(key=="mvex")return false;
            if(key!="trak")return true;
            Box mdia,handler,minf;
            if(!only(box,"mdia",mdia)||!only(mdia,"hdlr",handler)||handler.end-handler.data<12||
               !file.seek(handler.data+8))return false;
            const auto kind=file.read(4);
            if(kind.size()!=4)return false;
            if(kind!="vide")return true;
            return !video.data&&only(mdia,"minf",minf)&&only(minf,"stbl",video);
        })&&video.data&&allSync(video);
    }
};
}
inline bool frameSeekable(const QString &path,qint64 bytes){
    // Attaching to an already open player supplies a path but no library size.
    // Accept only an absolute, local drive path. A supplied size must match.
    const auto local=QDir::fromNativeSeparators(path);
    if(bytes<0||local.size()<3||!local[0].isLetter()||local.sliced(1,2)!=":/")return false;
    const QFileInfo info(path);
    if(!info.isFile()||info.isSymLink()||(bytes&&info.size()!=bytes))return false;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return false;
    const auto magic=file.peek(4);
    if(magic==QByteArray::fromHex("1a45dfa3"))return detail::PacketIndex(file).matroska();
    if(magic=="RIFF")return detail::PacketIndex(file).avi();
    return detail::Index{file}.inspect();
}
}
