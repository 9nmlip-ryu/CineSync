#include "platform_paths.h"
#include "room.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QtConcurrentRun>
#include <QFloat16>
#include <complex>
#include <vector>
#include <array>
#include <numbers>
#include <QRegularExpression>
#include <QElapsedTimer>

QList<AudioTrack> parseTracks(const QString &text){
    QList<AudioTrack> out;
    const QRegularExpression stream(R"(^\s*Stream #\d+:\d+(?:\[[^\]]+\])?(?:\(([^)]*)\))?:\s*Audio:\s*([^,]+)(?:,[^,]+)?(?:,\s*([^,]+))?)");
    const QRegularExpression title(R"(^\s*title\s*:\s*(.+))",QRegularExpression::CaseInsensitiveOption);
    const QMap<QString,QString> languages={{"chi","中文"},{"zho","中文"},{"cmn","普通话"},{"yue","粤语"},{"jpn","日语"},{"eng","英语"},{"kor","韩语"},{"fre","法语"},{"fra","法语"},{"spa","西班牙语"},{"deu","德语"}};
    bool reading=false;
    for(auto line:text.split('\n')){
        if(line.trimmed().startsWith("Stream #")){
            auto m=stream.match(line);
            reading=m.hasMatch()&&out.size()<64;
            if(!reading)continue;
            auto lang=m.captured(1).trimmed().toLower();
            bool primary=line.contains("(default)");
            auto layout=m.captured(3).section(" (default)",0,0).trimmed();
            QStringList parts{QString("音轨 %1").arg(out.size()+1)};
            if(primary)parts<<"默认";
            if(!lang.isEmpty()&&lang!="und")parts<<languages.value(lang,lang);
            parts<<m.captured(2).trimmed();
            if(!layout.isEmpty())parts<<layout;
            out.append({parts.join(" · ").left(120),primary});
        }else if(reading){
            auto m=title.match(line);
            if(m.hasMatch()){out.last().description+=" · "+m.captured(1).simplified().left(64);reading=false;}
        }
    }
    return out;
}
QList<AudioTrack> probeTracks(QString path){
    if(!QFileInfo(path).isFile())return {};
    QProcess probe;
    probe.start(QCoreApplication::applicationDirPath()+platform::ffmpeg,{"-nostdin","-hide_banner","-protocol_whitelist","file,pipe","-i",path});
    if(!probe.waitForFinished(5000)){probe.kill();probe.waitForFinished(500);return {};}
    return parseTracks(QString::fromUtf8(probe.readAllStandardError().left(512*1024)));
}
static QList<int> trackOrder(const QString &src,int wanted){
    if(wanted>=0)return {wanted};
    auto tracks=probeTracks(src);
    QList<int> order;
    for(int i=0;i<tracks.size();++i)if(tracks[i].primary)order.prepend(i);else order.append(i);
    if(order.isEmpty())order<<0;
    return order;
}

namespace {
using Band=std::array<float,16>;
using Features=std::vector<Band>;
using Complex=std::complex<float>;
constexpr double pi=std::numbers::pi;
struct Basis {
    std::array<float,512> win;
    std::array<int,512> rev{};
    std::array<int,256> bands;
    std::array<Complex,256> tw;
    Basis(){
        for(int i=0;i<512;++i){
            win[i]=.5-.5*std::cos(2*pi*i/511);
            for(int b=0;b<9;b++)rev[i]|=((i>>b)&1)<<(8-b);
        }
        for(int k=0;k<256;k++){
            tw[k]=std::polar(1.f,float(-2*pi*k/512));
            bands[k]=k?int(std::floor(std::log(k*8000./512/120)*16/std::log(3800./120))):-1;
        }
    }
};
Features spectrum(const QByteArray &pcm){
    static const Basis basis;
    Features result;
    auto in=reinterpret_cast<const short*>(pcm.constData());
    for(int at=0;at+512<=pcm.size()/2;at+=160){
        std::array<Complex,512> a;
        for(int i=0;i<512;i++)a[basis.rev[i]]=in[at+i]*basis.win[i];
        for(int n=1;n<512;n*=2)for(int k=0;k<512;k+=2*n)for(int j=0;j<n;++j){
            auto d=a[k+j+n]*basis.tw[j*256/n];
            a[k+j+n]=a[k+j]-d;a[k+j]+=d;
        }
        Band b{};
        for(int k=1;k<256;++k)if(basis.bands[k]>=0&&basis.bands[k]<16)b[basis.bands[k]]+=std::norm(a[k]);
        for(auto &v:b)v=std::log10(v+1e-9f);
        result.push_back(b);
    }
    return result;
}
Features novelty(Features x){
    if(x.size()<3)return {};
    std::vector<float> flat;
    for(auto &row:x)flat.insert(flat.end(),row.begin(),row.end());
    auto p=flat.begin()+flat.size()*95/100;
    std::nth_element(flat.begin(),p,flat.end());float cutoff=*p-2;
    for(auto &row:x)for(auto &v:row)v=std::max(v,cutoff);
    Features out(x.size()-1);
    for(int i=1;i<int(x.size());++i){
        auto a=std::max(0,i-7),b=std::min(int(x.size()),i+8);
        for(int k=0;k<16;++k){
            double total=0;
            for(int j=a;j<b;++j)total+=x[j][k];
            out[i-1][k]=x[i][k]-total/(b-a);
        }
    }
    return out;
}
struct Hit{double offset=0,confidence=0;int track=0;};
struct Peak{double pos=0,peak=0,second=0;};
Peak search(const Features &haystack,const Features &needle){
    int n=needle.size(),m=haystack.size();
    if(n<2||m<n)return {};
    double power=0;
    for(auto &row:needle)for(auto x:row)power+=x*x;
    if(power<n*16*.045*.045)return {};
    std::vector<double> energy(m+1),score(m-n+1);
    for(int i=0;i<m;i++){
        energy[i+1]=energy[i];
        for(auto x:haystack[i])energy[i+1]+=x*x;
    }
    int best=0;
    for(int i=0;i<=m-n;++i){
        float dot=0;
        for(int j=0;j<n;++j)for(int b=0;b<16;++b)dot+=needle[j][b]*haystack[i+j][b];
        score[i]=dot/std::sqrt(power*std::max(1e-9,energy[i+n]-energy[i]));
        if(score[i]>score[best])best=i;
    }
    double other=0,frac=0;
    for(int i=0;i<=m-n;++i)if(std::abs(i-best)>25)other=std::max(other,score[i]);
    if(best>0&&best<m-n){
        double l=score[best-1],r=score[best+1],d=l+r-2*score[best];
        if(std::abs(d)>1e-9)frac=std::clamp(.5*(l-r)/d,-.5,.5);
    }
    return {(best+frac)*.02,score[best],other};
}
QByteArray readTrack(QString src,int track,double start,double duration){
    QProcess p;
    p.start(QCoreApplication::applicationDirPath()+platform::ffmpeg,{"-nostdin","-v","error","-protocol_whitelist","file,pipe","-ss",QString::number(start,'f',3),"-i",src,"-t",QString::number(duration,'f',3),"-map","0:a:"+QString::number(track),"-ac","1","-ar","8000","-f","s16le","pipe:1"});
    if(!p.waitForFinished(20000)){p.kill();p.waitForFinished(500);return {};}
    return p.exitCode()==0?p.readAllStandardOutput():QByteArray();
}
}
void feedAudio(Room* room,QByteArray pcm,double start){
    if(pcm.size()>32000||pcm.size()%2||pcm.isEmpty()||!std::isfinite(start))return;
    auto bytes=room->property("pcm").toByteArray();
    auto from=room->property("pcmStart").toDouble();
    if(bytes.isEmpty()||std::abs(from+bytes.size()/16000.-start)>.32){bytes.clear();from=start;}
    bytes+=pcm;
    if(bytes.size()>32*16000){bytes.remove(0,16000);from+=1.;}
    room->setProperty("pcm",bytes);room->setProperty("pcmStart",from);
    room->setProperty("pcmTime",QDateTime::currentMSecsSinceEpoch());
}
static QJsonObject signatureBytes(QByteArray pcm,double from){
    auto f=spectrum(pcm);
    if(f.size()<97)return {};
    int skip=std::max(0,int(f.size())-125);
    QByteArray raw;
    for(int i=skip;i<int(f.size());++i)for(float x:f[i]){
        qfloat16 v(x);raw.append(reinterpret_cast<const char*>(&v),2);
    }
    return {{"t0",from+.032+skip*.02},{"d",QString::fromLatin1(raw.toBase64())}};
}
QJsonObject audioSignature(QString src,int track,double pos){
    double from=qMax(0.,pos-2.);
    for(int index:trackOrder(src,track)){
        auto result=signatureBytes(readTrack(src,index,from,4),from);
        if(!result.isEmpty())return result;
    }
    return {};
}
static QJsonObject matchBytes(QString src,int track,double pos,QJsonObject signature,QByteArray samples={},double stamp=0,double radius=60){
    auto d=signature["d"].toString();
    if(d.size()>6200||!signature["t0"].isDouble())return {};
    auto raw=QByteArray::fromBase64(d.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    if(raw.size()%32||raw.size()<97*32||raw.size()>125*32)return {};
    Features query(raw.size()/32);
    int off=0;
    for(auto &row:query)for(auto &x:row){
        qfloat16 v;memcpy(&v,raw.constData()+off,2);off+=2;x=float(v);
        if(!std::isfinite(x)||std::abs(x)>50)return {};
    }
    auto needle=novelty(query);auto mid=query.begin()+query.size()/2;
    auto first=novelty(Features(query.begin(),mid)),second=novelty(Features(mid,query.end()));
    const double start=samples.isEmpty()?qMax(0.,pos-radius):stamp;
    Hit best;
    QElapsedTimer budget;budget.start();
    for(int k:trackOrder(src,track)){
        if(budget.elapsed()>30000)break;
        auto pcm=samples.isEmpty()?readTrack(src,k,start,pos+radius-start):samples;
        if(pcm.isEmpty())continue;
        auto local=novelty(spectrum(pcm));auto peak=search(local,needle);
        auto gap=peak.peak-peak.second;
        if(peak.peak<.4||gap<.115)continue;
        auto a=search(local,first),b=search(local,second);
        if(a.peak<.25||b.peak<.25||std::abs(a.pos-peak.pos)>.07||std::abs(b.pos-peak.pos-.02*(query.size()/2))>.07)continue;
        auto conf=std::min(1.,gap/.25)*std::min(1.,peak.peak/.6);
        if(conf>best.confidence)best={start+.032+peak.pos-signature["t0"].toDouble(),conf,k};
        if(conf>.999)break;
    }
    return {{"value",best.offset},{"conf",best.confidence},{"track",best.track}};
}
QJsonObject matchSignature(QString src,int track,double pos,QJsonObject signature){
    return matchBytes(src,track,pos,signature);
}
void Room::configureAudio(bool loopback,bool file){
    loopbackEnabled=loopback;autoFile=file;runId.clear();
    if(!file||loopback)clearProbe();
    if(!loopback){
        if(alignFile=="loopback")alignFile.clear();
        stopLoopback(this);
    }else if(online()&&ready&&!simulated&&!startLoopback(this))dialogMessage("无法读取系统输出");
}
void Room::setAlignmentSource(QString file,int track){
    clearProbe();
    stopLoopback(this);
    if((file=="loopback"||loopbackEnabled)&&!startLoopback(this)){dialogMessage("无法读取系统输出");return;}
    alignFile=file;alignTrack=track;runId.clear();
    dialogMessage(file=="loopback"?"已启用系统声音对齐，仅本片有效":"已切换音轨来源");
}
void Room::align(){
    if(!leading()||!ready||!state.valid)return dialogMessage("请由主控选片后发起");
    if(viaMumble&&members.size()<2)return dialogMessage("请等待其他成员加入后再对齐");
    if(viaMumble)resetFeatures();
    clearProbe();runId=roomId();
    autoSync({{"t","begin"},{"run",runId}});
}
void Room::autoSync(const QJsonObject &o){
    const auto t=o["t"].toString(),sender=o["from"].toString(),run=o["run"].toString();
    if(run.isEmpty()||run.size()>80||!online())return;
    if(t=="align_probe"){acceptProbe(o);return;}
    bool reverse=t=="align_back";
    if(t=="align_report"){
        if(run==runId)dialogMessage(o["text"].toString().left(150));return;
    }
    if(t=="align_result"){
        if(sender!=leader||run!=runId||leading())return;
        if(o["conf"].toDouble()<.35||std::abs(o["value"].toDouble(1e8))>3600)return dialogMessage("没有可靠匹配，请手动对齐");
        offset(o["value"].toDouble());dialogMessage("反向对齐完成");return;
    }
    if(t=="align_feat"){
        if(sender!=leader||leading()||clock.elapsed()-lastAlign<3000)return;
        runId=run;lastAlign=clock.elapsed();
    }else if(reverse){if(!leading()||run!=runId)return;}
    else if(t!="begin"&&t!="reverse")return;
    auto src=alignFile.isEmpty()&&autoFile?target.path:alignFile;
    QByteArray samples;
    double start=0;
    if(src=="loopback"||(src.isEmpty()&&loopbackEnabled)){
        samples=property("pcm").toByteArray();start=property("pcmStart").toDouble();
        if(samples.size()<32000||QDateTime::currentMSecsSinceEpoch()-property("pcmTime").toLongLong()>5000)
            return dialogMessage("请播放至少 3 秒，或在影厅操作中指定声音来源");
    }else if(!state.valid||!QFileInfo(src).isFile())return dialogMessage("请在对齐设置里选择本机影片");
    QByteArray fallback;
    if(loopbackEnabled&&alignFile.isEmpty()&&samples.isEmpty()&&QDateTime::currentMSecsSinceEpoch()-property("pcmTime").toLongLong()<3000){
        fallback=property("pcm").toByteArray();start=property("pcmStart").toDouble();
    }
    bool generate=t=="begin"||t=="reverse";
    if(findChildren<QFutureWatcherBase*>().size()>=8)return;
    auto job=new QFutureWatcher<QJsonObject>(this);
    auto stamp=epoch->load();
    connect(job,&QFutureWatcher<QJsonObject>::finished,this,[=,this]{
        job->deleteLater();
        --comparing;
        if(runId!=run||stamp!=epoch->load()||!online()){emit changed();return;}
        auto r=job->result();
        if(generate){
            if(r.isEmpty())return dialogMessage("音轨不可用或太短，请检查音轨选择");
            r["t"]=t=="begin"?"align_feat":"align_back";r["run"]=run;
            if(t=="begin")r["t0"]=r["t0"].toDouble()-adjust;
            write(r);dialogMessage(viaMumble?"正在分段发送声音特征，等待匹配":"已发送声音特征，等待匹配");return;
        }
        double v=r["value"].toDouble(),confidence=r["conf"].toDouble();
        if(reverse){
            write({{"t","align_result"},{"run",run},{"to",sender},{"value",adjust-v},{"conf",confidence}});
        }else if(confidence>=.35&&std::abs(v)<=3600){
            offset(v);dialogMessage(QString("对齐完成  ·  音轨 %1  ·  偏移 %2 秒").arg(r["track"].toInt()+1).arg(v,0,'f',3));
            write({{"t","align_report"},{"run",run},{"ok",true},{"text",notice},{"offset",v}});
        }else autoSync({{"t","reverse"},{"run",run}});
    });
    int track=alignTrack;double pos=state.position;
    ++comparing;
    job->setFuture(QtConcurrent::run([=]()mutable{
        if(samples.isEmpty()){
            auto result=generate?audioSignature(src,track,pos):matchSignature(src,track,pos,o);
            if(fallback.size()<32000||(generate?!result.isEmpty():result["conf"].toDouble()>=.35))return result;
            samples=fallback;
        }
        if(!generate)return matchBytes({},0,pos,o,samples,start);
        auto excerpt=samples.right(64000);
        return signatureBytes(excerpt,start+(samples.size()-excerpt.size())/16000.);
    }));
    dialogMessage("正在比对音轨…");
}

// Two independent audio landmarks. Never send source paths, track names or PCM.
namespace {
QList<double> landmarks(double duration){
    if(duration<250||duration>=10000000)return {};
    return {std::max(120.,duration*.30),std::min(duration-120.,duration*.70)};
}
bool safeProbe(const QJsonObject &o,double duration){
    const auto coords=landmarks(duration);
    const auto points=o["points"].toArray();
    if(coords.size()!=2||points.size()!=2||QJsonDocument(o).toJson(QJsonDocument::Compact).size()>14000)return false;
    double shift=0;
    for(int i=0;i<2;++i){
        auto v=points[i].toObject();
        if(v.size()!=3||!v["at"].isDouble()||!v["t0"].isDouble()||
           qAbs(v["at"].toDouble()-coords[i])>.01||qAbs(v["t0"].toDouble()-coords[i])>3602)return false;
        double delta=v["t0"].toDouble()-coords[i];
        if(i&&qAbs(delta-shift)>.05)return false;
        shift=delta;
        const auto payload=v["d"].toString();
        if(payload.size()>6200)return false;
        auto raw=QByteArray::fromBase64(payload.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(raw.size()%32||raw.size()<97*32||raw.size()>125*32)return false;
    }
    return true;
}
}
void Room::clearProbe(){
    probe={};checkedRun.clear();checkedAudio.clear();probing.clear();pendingMatch.clear();
    if(featureTx.probe)resetFeatures();
}
void Room::publishProbe(){
    if(!online()||!leading()||ownId.isEmpty()||members.size()<2||!ready||browser||
       !autoFile||loopbackEnabled||!alignFile.isEmpty()||!runId.isEmpty()||probing==ownId)return;
    if(!probe.isEmpty()&&probe["run"]==ownId){write(probe);return;}
    const auto times=landmarks(local.value("duration").toDouble());
    const auto path=target.path;
    if(times.isEmpty()||!QFileInfo(path).isFile()||findChildren<QFutureWatcherBase*>().size()>=8)return;
    const auto run=ownId;probing=run;
    const auto counter=epoch;const auto stamp=counter->load();
    auto *job=new QFutureWatcher<QJsonArray>(this);
    connect(job,&QFutureWatcherBase::finished,this,[=,this]{
        job->deleteLater();
        if(probing!=run||ownId!=run||!leading()||stamp!=counter->load())return;
        probing.clear();
        QJsonArray points=job->result();
        if(points.size()!=2||!autoFile||loopbackEnabled||!runId.isEmpty())return;
        for(int i=0;i<2;++i){
            auto part=points[i].toObject();part["t0"]=part["t0"].toDouble()-adjust;points[i]=part;
        }
        probe={{"t","align_probe"},{"run",run},{"points",points}};
        write(probe);
    });
    job->setFuture(QtConcurrent::run([=]{
        QJsonArray result;
        for(auto at:times){
            if(counter->load()!=stamp)return QJsonArray{};
            auto part=audioSignature(path,-1,at);
            if(part.isEmpty())return QJsonArray{};
            part["at"]=at;result.append(part);
        }
        return result;
    }));
}
void Room::acceptProbe(const QJsonObject &o){
    if(leading()||o["from"]!=leader||remoteId.isEmpty()||o["run"]!=remoteId||browser||ready||opening||
       !autoFile||loopbackEnabled||!runId.isEmpty()||!safeProbe(o,hint["duration"].toDouble()))return;
    probe=o;tryProbe();
}
void Room::tryProbe(){
    // Manual choices, exact matches (including ambiguous duplicates), and
    // untrusted messages never trigger an automatic audio-based selection.
    if(leading()||remoteId.isEmpty()||probe["run"]!=remoteId||checkedRun==remoteId||
       !probing.isEmpty()||!autoFile||loopbackEnabled||ready||opening||browser||
       !runId.isEmpty()||!online()||findChildren<QFutureWatcherBase*>().size()>=8)return;
    QVariantList rows;
    for(const auto &m:matches){
        const auto hit=m.toMap();int score=hit["score"].toInt();
        if(score>=100)return;
        if(score<55||rows.size()==3)break;
        for(const auto &v:library){
            const auto row=v.toMap();
            if(row["ident"]==hit["ident"]&&QFileInfo(row["path"].toString()).isFile()){
                rows.append(row);break;
            }
        }
    }
    if(rows.isEmpty()||clock.elapsed()-lastProbeAt<2500)return;
    lastProbeAt=clock.elapsed();
    const auto run=remoteId;probing=run;
    const auto points=probe["points"].toArray();
    const auto counter=epoch;const auto stamp=counter->load();
    auto *job=new QFutureWatcher<QVariantList>(this);
    connect(job,&QFutureWatcherBase::finished,this,[=,this]{
        job->deleteLater();
        if(run!=remoteId||run!=probing||counter->load()!=stamp||!online()||leading()||opening||ready)return;
        probing.clear();checkedRun=run;
        if(!autoFile||loopbackEnabled||!runId.isEmpty())return;
        for(const auto &v:job->result()){
            const auto r=v.toMap();checkedAudio.insert(r["ident"].toInt(),r);
        }
        updateMatches(true);
        if(!matches.isEmpty()&&!opening&&!ready){
            const auto best=matches.first().toMap();
            if(best["score"].toInt()==110&&!best["exact"].toBool())notice="多个片源的声音均匹配，请手动选择";
            else if(best["score"].toInt()<100)notice=best["note"].toString()+"，请手动选择";
        }
        emit changed();
    });
    job->setFuture(QtConcurrent::run([=]{
        QVariantList results;
        for(const auto &entry:rows){
            auto row=entry.toMap();
            const auto path=row["path"].toString();
            QJsonObject hits[2];
            for(int i=0;i<2;++i){
                if(counter->load()!=stamp)return QVariantList{};
                const auto point=points[i].toObject();
                hits[i]=matchBytes(path,i?hits[0]["track"].toInt(-1):-1,point["at"].toDouble(),point,{},0,120.);
                if(hits[i]["conf"].toDouble()<.5)break;
            }
            double a=hits[0]["value"].toDouble(),b=hits[1]["value"].toDouble();
            bool both=hits[0]["conf"].toDouble()>=.5&&hits[1]["conf"].toDouble()>=.5;
            bool ok=both&&qAbs(a-b)<=.25&&qAbs(a+b)<=7200;
            row["run"]=run;row["offset"]=(a+b)/2;row["confirmed"]=ok;
            row["note"]=ok?"声音已确认":!both?"声音不一致":qAbs(a-b)>1?"片源剪辑不同":"声音偏移不稳定";
            results<<row;
        }
        return results;
    }));
}
