#pragma once
#include <QTemporaryDir>
#include <QDataStream>
#include <QFile>
#include <QtEndian>
#include <cmath>

// Deterministic 8 kHz mono clips. No capture device or personal media.
static QVariantMap probeFilm(const QTemporaryDir &dir,int kind){
    const auto path=dir.filePath(QString::number(kind)+".wav");
    QFile f(path);if(!f.open(QIODevice::WriteOnly))return {};
    const int n=400*8000;
    QVector<qint16> source(n);
    quint32 x=kind==4?23154:90;
    for(auto &v:source){x=x*1664525+1013904223;v=qToLittleEndian(qint16((x>>17)-16384));}
    QVector<qint16> pcm;
    if(kind==1)pcm.resize(12000);
    if(kind==2){
        pcm=source.mid(0,n/2);pcm.resize(n/2+90*8000);pcm+=source.mid(n/2);
    }else if(kind==3){
        for(qint64 i=0;i*25000/23976<n;i++)pcm.append(source[i*25000/23976]);
    }else pcm+=source;
    const auto bytes=pcm.size()*2;
    QDataStream out(&f);out.setByteOrder(QDataStream::LittleEndian);
    f.write("RIFF");out<<quint32(bytes+36);f.write("WAVEfmt ");
    out<<quint32(16)<<quint16(1)<<quint16(1)<<quint32(8000)<<quint32(16000)<<quint16(2)<<quint16(16);
    f.write("data");out<<quint32(bytes);
    if(f.write(reinterpret_cast<const char *>(pcm.constData()),bytes)!=bytes)return {};
    return {{"ident",kind+1},{"title","春日"},{"year","2026"},{"ep","S01E01"},
            {"duration",qRound(pcm.size()/8000.)},{"bytes",bytes+44},{"sample",QString(64,QChar('a'+kind))},{"path",path}};
}

static int exerciseProbe(Room &a,Room &b,bool relay){
    QTemporaryDir dir;
    const auto source=probeFilm(dir,0),delay=probeFilm(dir,1);
    CHECK(!source.isEmpty()&&!delay.isEmpty());
    a.useSimulator({true,false,40,400});b.useSimulator({true,false,40,402});
    int chosen=0;
    QObject guard;
    QObject::connect(&b,&Room::openLocal,&guard,[&](int id,bool automatic){
        chosen=automatic?id:-1;
        if(chosen==2)b.opened(b.beginOpen(),delay,1,false);
    });
    QVariantList rows{delay};
    if(!relay)rows<<probeFilm(dir,2)<<probeFilm(dir,3);
    b.catalogue(rows,true);
    a.opened(a.beginOpen(),source,1,true);
    auto note=[&](int id){for(auto row:b.candidates())if(row.toMap()["ident"]==id)return row.toMap()["note"].toString();return QString();};
    CHECK(until([&]{return chosen!=0||!note(2).isEmpty()&&note(2).contains("声音");},22000));
    CHECK(chosen==2&&qAbs(b.info()["offset"].toDouble()-1.5)<.03);
    CHECK(b.candidates().first().toMap()["score"]==110);
    if(!relay){
        CHECK(note(3).contains("剪辑不同")&&note(4)=="声音不一致");
        const auto other=probeFilm(dir,4);
        auto sig=audioSignature(source["path"].toString(),-1,120.);
        CHECK(!sig.isEmpty()&&matchSignature(other["path"].toString(),-1,120.,sig)["conf"].toDouble()<.5);
    }
    return 0;
}
