#include "room.h"
#ifdef Q_OS_WIN
#include "pot_keyframes.h"
#include <algorithm>
#endif
#include "mumble_wire.h"
#include <QJsonArray>
#include "sync_health.h"
#include <QtConcurrentRun>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QFileInfo>
#include <QDir>
#include <cmath>

extern "C" int cs_match(const unsigned int*,int,int*);
QJsonObject movieHint(const QVariantMap &entry) {
    QJsonObject result;
    for (QString k:{"title","year","ep","duration","bytes","sample"})
        result[k]=QJsonValue::fromVariant(entry.value(k));
    return result;
}
bool validMovie(const QJsonObject &movie) {
    static const QRegularExpression year("^(?:[0-9]{4})?$"),ep("^(?:S[0-9]{1,2}E[0-9]{1,4})?$"),
        hash("^[a-f0-9]{64}$"),unsafe(R"([/\\\x00-\x1f])");
    auto title=movie["title"].toString();
    auto size=movie["bytes"].toInteger(-1),duration=movie["duration"].toInteger(-1);
    return movie.size()==6 && !title.trimmed().isEmpty() && title.size()<=160 && !unsafe.match(title).hasMatch() &&
        movie["year"].isString() && year.match(movie["year"].toString()).hasMatch() &&
        movie["ep"].isString() && ep.match(movie["ep"].toString()).hasMatch() &&
        hash.match(movie["sample"].toString()).hasMatch() && size>0 && size<(1ll<<53) && duration>=0 && duration<10000000;
}
static QString normalized(QString s) {
    static QRegularExpression noise("[^\\p{L}\\p{N}]");
    return s.normalized(QString::NormalizationForm_KC).toCaseFolded().remove(noise);
}
namespace {
const QRegularExpression idPattern(R"(\A[a-z]{2,10}:[0-9A-Za-z]{1,16}\z)");
QString nameTag(const QString &name){
    quint64 h=14695981039346656037ULL;
    for(QChar c:name){h^=c.unicode();h*=1099511628211ULL;}
    return QString::number(h,16).rightJustified(16,'0').left(12);
}
}
bool validWork(const QJsonObject &w){
    static const QRegularExpression tag(R"(\A[0-9a-f]{12}\z)");
    if(w.size()!=2||!w["ids"].isArray()||!w["names"].isArray())return false;
    const auto ids=w["ids"].toArray(),names=w["names"].toArray();
    if(ids.size()>4||names.size()>10)return false;
    for(auto v:ids)if(!idPattern.match(v.toString()).hasMatch())return false;
    for(auto v:names)if(!tag.match(v.toString()).hasMatch())return false;
    return true;
}
QString mediaData(const QString &id,const QVariantMap &row){
    // Keep movie byte-compatible with the six-field v1.2.5 contract.
    QJsonObject body{{"id",id},{"movie",movieHint(row)}};
    QJsonArray ids,names;
    for(const auto &v:row.value("matchIds").toStringList())
        if(ids.size()<4&&idPattern.match(v).hasMatch()&&!ids.contains(v))ids.append(v);
    for(const auto &n:row.value("matchNames").toStringList()){
        if(names.size()==10)break;
        const auto h=nameTag(n);
        if(!n.isEmpty()&&!names.contains(h))names.append(h);
    }
    while(!names.isEmpty()||!ids.isEmpty()){
        body["work"]=QJsonObject{{"ids",ids},{"names",names}};
        auto data=QString::fromUtf8(QJsonDocument(body).toJson(QJsonDocument::Compact));
        QJsonObject frame{{"t","media"},{"from",QString(40,'s')},{"data",data}};
        if(data.size()<=2048&&QJsonDocument(frame).toJson(QJsonDocument::Compact).size()<=mumble::pluginDataMax)return data;
        if(!names.isEmpty())names.removeLast();else ids.removeLast();
    }
    body.remove("work");
    return QString::fromUtf8(QJsonDocument(body).toJson(QJsonDocument::Compact));
}
void Room::catalogue(const QVariantList &rows,bool autoOpen) {
    // Precompute once per distinct title, not once per file per incoming message.
    QHash<QString,QString> cached;
    library.clear();library.reserve(rows.size());
    for(const auto &entry:rows){
        auto row=entry.toMap();
        const auto title=row.value("title").toString();
        if(!cached.contains(title))cached.insert(title,normalized(title));
        auto names=row.value("matchNames").toStringList();
        if(!cached.value(title).isEmpty()&&!names.contains(cached.value(title)))names.append(cached.value(title));
        row["_keys"]=names;
        library<<row;
    }
    automatic=autoOpen;
    if (!hint.isEmpty()){updateMatches(false);tryProbe();}
    emit changed();
}
void Room::updateMatches(bool allowAuto) {
    matches.clear();
    if (hint.isEmpty()) return;
    QVector<unsigned int> evidence;
    QVector<int> scores(library.size());
    const auto name=normalized(hint["title"].toString());
    const auto remoteIds=work["ids"].toArray(),tags=work["names"].toArray();
    for (const auto &v:library) {
        auto row=v.toMap();
        auto r=movieHint(row);
        unsigned bits=0;
        for(const auto &n:row.value("_keys").toStringList())
            if(!n.isEmpty()&&(n==name||(!tags.isEmpty()&&tags.contains(nameTag(n))))){bits|=1;break;}
        for(const auto &id:row.value("matchIds").toStringList())for(const auto remoteId:remoteIds){
            const auto remoteKey=remoteId.toString();
            if(id==remoteKey)bits|=2048;
            else if(id.section(':',0,0)==remoteKey.section(':',0,0))bits|=8192;
        }
        const auto ep=r["ep"].toString(),other=hint["ep"].toString();
        if (!ep.isEmpty()&&!other.isEmpty()) bits|=ep==other?2:4;
        else if (ep!=other) bits|=1024;
        int year=r["year"].toString().toInt(),otherYear=hint["year"].toString().toInt();
        if(year&&otherYear){
            if(year==otherYear)bits|=8;
            else if(qAbs(year-otherYear)==1&&(bits&(1|2048)))bits|=4096;
            else if(!(bits&2048))bits|=16;
        }
        if (hint["sample"]==r["sample"]) bits|=32;
        if (hint["bytes"]==r["bytes"]) bits|=64;
        auto a=r["duration"].toInteger(),b=hint["duration"].toInteger();
        if (a&&b) bits|=qAbs(a-b)<=5?128:qAbs(a-b)>90?256:0;
        // An identical file is stronger evidence than inconsistent catalogue metadata.
        if((bits&96)==96)bits&=~(8192u|16u);
        const auto checked=checkedAudio.value(row.value("ident").toInt());
        if(checked.value("confirmed").toBool()&&checked["path"]==row.value("path")&&checked["sample"]==row.value("sample"))
            bits|=512;
        evidence.append(bits);
    }
    int exact=cs_match(evidence.data(),int(library.size()),scores.data());
    QList<int> indices;
    for(int i=0;i<scores.size();i++)if(scores[i]){
        const auto row=library[i].toMap();
        const auto checked=checkedAudio.value(row["ident"].toInt());
        if(scores[i]<100&&!checked.isEmpty()&&checked["path"]==row["path"]&&checked["sample"]==row["sample"]
            &&!checked["confirmed"].toBool())scores[i]=qMin(scores[i],45);
        indices<<i;
    }
    std::stable_sort(indices.begin(),indices.end(),[&](int a,int b){if(scores[a]!=scores[b])return scores[a]>scores[b];
        return (evidence[a]&2048)>(evidence[b]&2048);});
    for (auto index:indices) {
        auto r=library[index].toMap();
        const auto check=checkedAudio.value(r["ident"].toInt());
        const auto why=check["path"]==r["path"]&&check["sample"]==r["sample"]?check["note"].toString():QString();
        matches<<QVariantMap{{"ident",r["ident"]},{"title",QFileInfo(r["path"].toString()).fileName()},
                            {"sub",r["sub"]},{"exact",index==exact},{"score",scores[index]},
                            {"note",!why.isEmpty()?why:scores[index]==100?"文件指纹一致":evidence[index]&256?"时长不同":
                              evidence[index]&1024?"集数待核对":evidence[index]&2048?"编号一致":evidence[index]&4096?"年份差一年":"片名匹配"}};
        if (matches.size()==40) break;
    }
    if (!ready) notice=matches.isEmpty()?"本机暂无匹配，请添加片源或在影视库中手动选择":
        QString("本机找到 %1 个版本，请确认片源").arg(indices.size());
    if (allowAuto && automatic && exact>=0 && !(evidence[exact]&1024)){
        const auto row=library[exact].toMap();
        const int ident=row["ident"].toInt();
        if(scores[exact]==110)pendingMatch=checkedAudio.value(ident);
        if(ident>0)emit openLocal(ident,true);
    }
}
void Room::release(){
    if(!held)return;
    held=false;lastScan=-1500;
    if(online()&&!hint.isEmpty()){updateMatches(true);tryProbe();}
    emit changed();
}
bool Room::sameFilm(const QString &path)const{
    if(hint.isEmpty())return true;
    const auto file=QDir::cleanPath(path);
    for(const auto &v:library){
        const auto row=v.toMap();
        if(QDir::cleanPath(row["path"].toString()).compare(file,Qt::CaseInsensitive)!=0)continue;
        for(const auto &m:matches)if(m.toMap()["ident"]==row["ident"])return true;
        return false;
    }
    // Not in the library: the same file, or a name that says the same film and episode.
    const QFileInfo info(path);
    if(info.exists()&&info.size()==hint["bytes"].toInteger())return true;
    const auto name=info.completeBaseName(),title=normalized(hint["title"].toString());
    if(title.isEmpty()||!normalized(name).contains(title))return false;
    static const QRegularExpression numbered(R"([Ss]([0-9]{1,2})[Ee]([0-9]{1,4}))"),
        counted(R"((?:第|[Ee][Pp]?|[\s\[_-])0*([0-9]{1,4})(?:[话話集]|[\s\]_.v-]|$))");
    const auto wanted=numbered.match(hint["ep"].toString());
    if(!wanted.hasMatch())return true;
    if(const auto own=numbered.match(name);own.hasMatch())
        return own.captured(1).toInt()==wanted.captured(1).toInt()&&own.captured(2).toInt()==wanted.captured(2).toInt();
    if(const auto own=counted.match(name);own.hasMatch())return own.captured(1).toInt()==wanted.captured(2).toInt();
    return true;
}
void Room::choose(int id) {
    for (auto &m:matches) if (m.toMap()["ident"].toInt()==id) { emit openLocal(id,false);return; }
}
PotTarget selectPlayer(const QList<PotTarget> &players,quintptr previous){
    for(const auto &p:players)if(previous&&p.window==previous)return p;
    return players.size()==1?players.front():PotTarget{};
}
QList<PotTarget> followable(QList<PotTarget> players,const std::function<Transport(const PotTarget&)> &read){
    players.removeIf([&](const PotTarget &p){const auto now=read(p);return !now.valid||now.duration<=0;});
    return players;
}
double filteredPosition(double expected,double actual){
    return std::abs(expected-actual)<=.6?expected+(actual-expected)*.08:actual;
}
void Room::discover(){
    if(!discoverPlayers||simulated||browser||opening||identifying||ready||held||clock.elapsed()-lastScan<1100)return;
    identifying=true;lastScan=clock.elapsed();
    const auto stamp=epoch->load();
    auto job=new QFutureWatcher<QList<PotTarget>>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,stamp,job]{
        job->deleteLater();identifying=false;
        if(stamp!=epoch->load()||!discoverPlayers||!online()||browser||ready||opening||simulated||held)return;
        const auto players=job->result();
        auto p=selectPlayer(players,previousPlayer);
        if(p.window){
            auto ticket=beginOpen(p.window);
            opened(ticket,{{"path",p.path},{"title",QFileInfo(p.path).completeBaseName()}},p.window,false);
            emit event("已自动接管 PotPlayer 本地片源");
        }else if(players.size()>1){
            choosing=true;
            if(notice!="有多个播放器，请手动选择")dialogMessage("有多个播放器，请手动选择");
        }
    });
    // A stopped player still names its last film but answers no poll. Bound, it would be
    // lost again at once, then found again: an endless loop, seen as the picture leaving
    // and entering the page. Only take over what can be followed.
    job->setFuture(QtConcurrent::run([epoch=epoch,stamp]{
        return followable(openPlayers(),[&](const PotTarget &p){return exchangePlayer(p,{},epoch,stamp);});
    }));
}
void Room::invalidate(bool rejoin) {
    // Whatever changed in the room, the player's window may stay in the page.
    const auto keep=browser||simulated?0:ready?target.window:heldPlayer;
#ifdef Q_OS_WIN
    controlProbe.stop();
#endif
    clearProbe();
    pendingVolume=-1;
    if(ready)emit closingMedia();
    heldPlayer=keep;previousPlayer=rejoin?keep:0;opening=false;manualHold=false;missingSamples=0;
    stopLoopback(this);page={};
    browser=false;
    ++*epoch;
    ready=false;
    runId.clear();alignFile.clear();alignTrack=-1;
    ownId.clear();remoteId.clear();matches.clear();hint={};work={};local.clear();target={};
    state={};pending={};remote={};
    awaitingOp=0;recoveringState=false;
#ifdef Q_OS_WIN
    alignWake.stop();syncPoints.clear();lastPositionProbe=-1000;
#endif
    pot={};
    lastSample=lastOwn=commandAt=0;
    rememberedOffset=adjust=0;
    emit timeChanged();
}
quint64 Room::beginOpen(quintptr keep) {
    heldPlayer=keep;choosing=false;
    pendingVolume=-1;
    if(ready)emit closingMedia();
    if(leading())clearProbe();
    opening=true;manualHold=false;missingSamples=0;
    stopLoopback(this);if(leading())page={};
    if(!holdReason.isEmpty())webHold({});
    runId.clear();alignFile.clear();alignTrack=-1;rememberedOffset=adjust=0;
    browser=false;
    auto ticket=++*epoch;
    awaitingOp=0;recoveringState=false;
#ifdef Q_OS_WIN
    alignWake.stop();syncPoints.clear();lastPositionProbe=-1000;
#endif
    pot={};commandAt=lastSample=0;
    pending={};state={};ready=false;target={};local.clear();
    if (leading()&&!ownId.isEmpty()) {
        auto reset=QJsonDocument(QJsonObject{{"id",roomId()},{"movie",QJsonValue::Null}});
        write({{"t","media"},{"data",QString::fromUtf8(reset.toJson(QJsonDocument::Compact))}});
        ownId.clear();
    }
    notice="正在核对本地播放器…";
    emit changed();emit timeChanged();
    return ticket;
}
void Room::failed(quint64 ticket,const QString &why) {
    if (ticket==epoch->load()) {
        // The film before this one may still be in its window.
        heldPlayer=previousPlayer;
        opening=false;pendingMatch.clear();notice=why;emit changed();
    }
}
void Room::opened(quint64 ticket,const QVariantMap &record,quintptr window,bool announce) {
    if (ticket!=epoch->load() || !online() || !window) return;
    target={window,record["path"].toString()};
#ifdef Q_OS_WIN
    if(!simulated&&!browser&&!target.path.isEmpty()){
        auto *probe=new QFutureWatcher<PotSeek::Profile>(this);
        connect(probe,&QFutureWatcher<PotSeek::Profile>::finished,this,[this,ticket,probe]{
            if(ticket==epoch->load()){
                const auto index=probe->result();
                pot.frameSeekable=index.exact;
                syncPoints=index.points;
            }
            probe->deleteLater();
        });
        probe->setFuture(QtConcurrent::run(PotSeek::profile,target.path,record["bytes"].toLongLong()));
    }
#endif
    opening=false;previousPlayer=window;heldPlayer=0;
    manualHold=!leading()&&record.value("_manualPause").toBool();
    local=record;
    ready=true;
    rememberedOffset=adjust=0;
    lastSample=0;
    deviations=direction=0;
    lastBeat=-1000;
    write({{"t","offset"},{"on",false},{"value",0}});
    notice="已确认本机片源";
    if (leading() && announce && validMovie(movieHint(record))) {
        ownId=roomId();
        write({{"t","media"},{"data",mediaData(ownId,record)}});
        notice="已向影厅分享当前影片信息";
        publishProbe();
    }
    if(!pendingMatch.isEmpty()){
        const auto candidate=pendingMatch;pendingMatch.clear();
        if(!leading()&&candidate["run"]==remoteId&&candidate["ident"]==record.value("ident")
           &&candidate["path"]==record.value("path")&&candidate["sample"]==record.value("sample")){
            const auto v=candidate["offset"].toDouble();
            offset(v);notice=QString("已用声音确认片源，偏移 %1 秒").arg(v,0,'f',3);
        }
    }
    if(loopbackEnabled&&!simulated&&!startLoopback(this))notice+=" · 无法读取系统输出";
    if(record.value("_manualPause").toBool()){
        state={true,false,record.value("_landing").toDouble(),record.value("_length").toDouble()};
        lastSample=lastBeat=clock.elapsed();
        if(leading())push(state.position,false,"pause");
        else notice="本机已暂停，点击播放加入当前进度";
    }else if (!leading()) follow(true);
    emit changed();emit timeChanged();
}
void Room::useSimulator(const Transport &snapshot) {
    simulated=true;
    model=snapshot;
    modelTime=clock.elapsed();
}
void Room::useWeb(bool on){
    if(browser==on)return;
    beginOpen();
    browser=on;webAt=0;opening=false;
    if(on&&loopbackEnabled)startLoopback(this);
    if(on)local["title"]="浏览器";
    notice=on?"等待扩展报告视频进度":"已解除网页绑定";
    emit changed();
}
void Room::webState(Transport st){
    if(!online()||!browser)return;
    model=st;webAt=clock.elapsed();
    if(!ready){ready=true;notice="已连接浏览器视频";if(!leading())follow(true);emit changed();}
}
void Room::nudge(double step){
    if(!online()||!(qAbs(step)==.1||qAbs(step)==1.))return;
    if(calibrating){
        if(ready&&state.valid)seek(qMax(0.,state.position+step));
    }else offset(adjust+step);
}
void Room::enableOffset(bool enabled){
    if(!online()||enabled==(adjust!=0))return;
    if(enabled)offset(rememberedOffset);
    else{
        auto old=adjust;
        offset(0);
        rememberedOffset=old;
        emit changed();
    }
}
void Room::offset(double seconds) {
    if (!online() || !std::isfinite(seconds) || qAbs(seconds)>86400) return;
    rememberedOffset=adjust=seconds;
    write({{"t","offset"},{"value",seconds},{"on",seconds!=0}});
    if (!leading()) follow(true);
    emit changed();
}
void Room::push(double pos,bool playing,const QString &reason) {
    if (manualHold || !ready || !online() || (!leading() && locked)) return;
    QJsonObject packet{{"t","state"},{"op",++op},{"reason",reason},{"rate",browser?model.rate:1.},{"pos",pos-adjust},{"playing",playing},{"rtt",rtt}};
    auto id=leading()?ownId:remoteId;
    if (!id.isEmpty()) packet["clip"]=id;
    emit event(QString("发送%1 · %2 秒").arg(reason=="seek"?"跳转":playing?"播放":"暂停").arg(pos,0,'f',2));
    if(viaMumble){
        packet["order"]=++playClock;
        playOwner=uid;
    }else {awaitingOp=op;recoveringState=false;}
    lastOwn=clock.elapsed();
    write(packet);
#ifdef Q_OS_WIN
    alignWake.stop();
#endif
    remote={};
}
double Room::currentPosition()const{
    auto position=pending.active?pending.position:state.position;
    if(pending.active?pending.playing:state.playing)
        position+=qMax<qint64>(0,clock.elapsed()-(pending.active?queuedAt:lastSample))*state.rate/1000.;
    return qBound(0.,position,state.duration>0?state.duration:1e7);
}
void Room::enqueue(bool playing,double position,bool soft,PotIntent intent){
    // Coalesce same-turn changes. If a PotPlayer read is in flight its completion
    // drains this slot instead of making the command wait for another poll.
#ifdef Q_OS_WIN
    alignWake.stop();
#endif
    bool posted=pending.active;
    // Drift folded into a queued seek or play/pause keeps it a hard command.
    soft=soft&&(!posted||pending.soft);
    if(posted&&pending.intent==PotIntent::Position&&(intent==PotIntent::Toggle||intent==PotIntent::PeerToggle))intent=PotIntent::Position;
    pending={true,playing,position};pending.soft=soft;pending.intent=intent;queuedAt=clock.elapsed();
    if(!posted)QTimer::singleShot(0,this,[this]{if(pending.active)dispatch();});
}
void Room::seek(double seconds) {
    if (!ready || !state.valid || !std::isfinite(seconds)||(!leading()&&locked&&!calibrating)) return;
    seconds=qBound(0.,seconds,state.duration>0?state.duration:1e7);
    bool playing=pending.active?pending.playing:state.playing;
    enqueue(playing,seconds);
    if(!calibrating)push(seconds,playing,"seek");
}
void Room::toggle() {
    if(manualHold&&ready){
        manualHold=false;
        notice="已加入同步";
        if(!leading()&&remote.active)follow(true);
        else if(leading()||!locked)toggle();
        emit changed();return;
    }
    if (!ready||!state.valid||(!leading()&&locked)) return;
    bool playing=!(pending.active?pending.playing:state.playing);
    double pos=currentPosition();
    enqueue(playing,pos,false,PotIntent::Toggle);
    push(pos,playing,playing?"play":"pause");
}
#ifdef Q_OS_WIN
// A coarse player rounds down to the preceding sync sample. Meet the room
// as it crosses a known point instead of seeking backwards into the same GOP.
bool Room::alignAtKeyframe(double targetPos,double error){
    if(syncPoints.isEmpty()||pot.frameSeekable||!state.playing||!remote.playing||
       !correct||waiting||calibrating||!pot.allowCorrection(clock.elapsed(),error>0?1:-1))return false;
    if(alignWake.isActive())return true;
    auto it=std::lower_bound(syncPoints.cbegin(),syncPoints.cend(),targetPos+.025);
    if(it==syncPoints.cend()||*it-targetPos>10.5||*it>=state.duration-.25)return false;
    alignTarget=*it;
    alignStamp=clock.elapsed()+qRound64((*it-targetPos)*1000.);
    alignWake.start(qMax(1,int(alignStamp-clock.elapsed())));
    return true;
}
#endif
void Room::follow(bool exact,bool toggle) {
    if (manualHold || !remote.active || !ready) return;
#ifdef Q_OS_WIN
    const bool native=!browser&&!simulated;
    if(native&&!exact&&(pending.active||(pollTicket&&applying)||pot.busy(clock.elapsed())))return;
#endif
    double position=remote.position+adjust;
    if (remote.playing&&!waiting) position+=remote.rate*(remoteTransit+(clock.elapsed()-remoteTime)/1000.);
    position=qBound(0.,position,state.duration>0?state.duration:1e7);
    const auto error=position-currentPosition();
    auto limit=tolerance();
    const int sign=error>0?1:-1;
#ifdef Q_OS_WIN
    if(native&&!exact&&state.valid&&state.playing==remote.playing){
        if(qAbs(error)<=threshold){
            alignWake.stop();
            pot.converged();
        }
        // A large landing error can outlive the initial settling window.
        // Use two consistent beats before lining up an indexed correction.
        if(state.playing&&qAbs(error)>threshold&&sign==direction&&
           (alignWake.isActive()||deviations>=1)&&alignAtKeyframe(position,error))return;
        if(alignWake.isActive())alignWake.stop();
        // One cached progress interval can resemble drift. Require the normal
        // three consistent heartbeats for these errors, even on a quiet link.
        if(pot.settling(clock.elapsed(),error)&&state.playing&&!syncPoints.isEmpty()&&qAbs(error)>threshold){
            direction=sign;deviations=1;return;
        }
        if((!state.playing&&pot.keepPausedFrame(error))||pot.settling(clock.elapsed(),error)){
            deviations=direction=0;
            return;
        }
        if(state.playing)limit=qMax(limit,threshold+.50);
        if(qAbs(error)>threshold&&!pot.allowCorrection(clock.elapsed(),sign)){
            if(pot.firstLimitNotice()){emit event("PotPlayer 暂未对齐，将退避重试");emit changed();}
            return;
        }
    }
#endif
    if(exact||!state.valid||state.playing!=remote.playing||qAbs(error)<=threshold||direction!=sign)deviations=0;
    direction=sign;
    if(qAbs(error)>threshold)++deviations;
    // Commands, pause/play transitions and large errors are always immediate.
    // Permit at most two noisy heartbeats before correcting a persistent drift.
    if (exact || (browser&&qAbs(state.rate-remote.rate)>.001) || !state.valid || state.playing!=remote.playing || qAbs(error)>limit || deviations>=3){
#ifdef Q_OS_WIN
        if(native&&!exact&&state.valid&&qAbs(error)>threshold&&alignAtKeyframe(position,error))return;
#endif
        deviations=0;
        if(clock.elapsed()-lastCorrection>=3000){
            emit event(QString("跟随主控 · 校正 %1 ms").arg(qRound((position-currentPosition())*1000)));
            lastCorrection=clock.elapsed();
        }
        // A browser video can catch up on small drift by playback speed. Seeking
        // makes many streaming sites rebuffer, which causes new drift.
        const bool soft=browser&&!exact&&state.valid&&state.playing&&remote.playing&&qAbs(error)<.8;
        const auto intent=!exact&&state.valid?PotIntent::Correction:
            (toggle&&state.valid?PotIntent::PeerToggle:PotIntent::Position);
        enqueue(remote.playing,position,soft,intent);
    }
}
void Room::pulse() {
    auto now=clock.elapsed();
    if ((ws||socket) && now-lastSeen>(online()?14500:5500)) {lost();return;}
    if(viaMumble)mumbleTick();
    if (!online()) return;
    if(awaitingOp&&now-lastOwn>=echoTimeout()){
        awaitingOp=0;
        if(!leading()&&!viaMumble){
            // Legacy servers ignore this request. Accept the next authoritative
            // heartbeat once, even with automatic drift correction disabled.
            recoveringState=true;
            write({{"t","snapshot"}});
        }
    }
    if (now-lastPing>=(viaMumble?5000:2500)) {
        write({{"t","ping"},{"ts",now/1000.},{"last",rtt}});
        lastPing=now;
    }
    if(members.size()>1&&now-healthUpdate>=1000){healthUpdate=now;emit changed();}
    refreshRoute();syncTick();
    if(!ready)discover();
    dispatch();
}
void Room::setLocalVolume(int percent){
    if(!ready||!state.valid||state.localVolume<0)return;
    percent=qBound(0,percent,100);
    if(browser)emit webVolume(percent);
    else if(simulated){model.localVolume=state.localVolume=percent;emit timeChanged();}
    else {pendingVolume=percent;dispatch();}
}
void Room::dispatch(){
    if (!online() || !ready || pollTicket!=0) return;
    auto now=clock.elapsed();
    auto cmd=pending;
    if(cmd.active&&cmd.playing)cmd.position=currentPosition();
    pending={};
    if (cmd.active) commandAt=now;
    if(browser){
        if(now-webAt>3800){ready=false;state={};notice="网页视频暂不可用";emit changed();emit timeChanged();return;}
        auto current=model;if(current.playing&&!waiting)current.position+=current.rate*(now-webAt)/1000.;
        if(cmd.active){
            emit webCommand(cmd.position,cmd.playing,cmd.soft);
            // A speed correction does not move the video; keep the reported position.
            if(!cmd.soft){current.position=cmd.position;current.playing=cmd.playing;webAt=now;model=current;}
        }
        ingest(current,cmd.active);
    } else if (simulated) {
        if (model.playing) model.position+=(now-modelTime)/1000.;
        modelTime=now;
        if (cmd.active) { model.playing=cmd.playing; model.position=cmd.position; }
        ingest(model,cmd.active);
    } else {
        applying=cmd.active;
        cmd.localVolume=pendingVolume;pendingVolume=-1;
        cmd.issued=clock.msecsSinceReference()+now;
#ifdef Q_OS_WIN
        cmd.observation=pot;
        if(cmd.observation.changed>=0)cmd.observation.changed+=clock.msecsSinceReference();
        cmd.tolerance=tolerance();
        if(cmd.active&&cmd.intent!=PotIntent::Correction){
            // A second gesture can arrive before this worker completes. Base it
            // on the requested state, never on the pre-command player cache.
            deviations=direction=0;
            state.playing=cmd.playing;
            state.position=cmd.position;
            lastSample=now;
        }
#endif
        pollTicket=epoch->load();
        poller.setFuture(QtConcurrent::run(exchangePlayer,target,cmd,epoch,pollTicket));
    }
}
void Room::ingest(Transport st,bool applied) {
    if (!ready) return;
    if (!st.valid) {
        if(!browser&&!simulated&&++missingSamples<4)return;
        auto ticket=beginOpen(browser?0:target.window);
        failed(ticket,discoverPlayers?"检测到播放器关闭或换片，等待新片源":"播放器未响应或已换片，请从影视库重新确认");
        return;
    }
    const auto now=clock.elapsed();
    missingSamples=0;
    if(manualHold){
        state=st;lastSample=now;
        if(st.playing){
            manualHold=false;
            if(!leading()&&remote.active)follow(true);
            else if(!leading()&&locked)enqueue(false,st.position);
            emit changed();
        }
        emit timeChanged();return;
    }
    // PotPlayer reads carry the moment the position was taken on the worker
    // thread, before the remaining queries and the hop back to this thread.
    const qint64 at=st.sampled>0?qBound(now-1000,st.sampled-clock.msecsSinceReference(),now):now;
    const double expected=state.position+(state.playing?state.rate*(at-lastSample)/1000.:0);
    const bool change=state.playing!=st.playing||qAbs(st.rate-state.rate)>.001,seeked=qAbs(st.position-expected)>.55;
    bool publish=now-commandAt>550&&(change||seeked);
    bool heartbeat=true;
#ifdef Q_OS_WIN
    if(!browser&&!simulated){
        // A newer user operation supersedes an in-flight poll. In particular an
        // old heartbeat must not be sent while waiting for the requested landing.
        if(pending.active)return;
        if(applied&&!st.skipped){
            if(st.located)pot.raw=st.beforeSeek;
            pot.start(at,st.position,st.playing,st.located,st.correction);
            state=st;lastSample=at;
            emit timeChanged();
            return;
        }
        auto sample=pot.observe(at,st.position,st.playing);
        if(sample.event==PotSync::Event::Hold){
            state.localVolume=st.localVolume;
            emit timeChanged();
            return;
        }
        if(sample.event==PotSync::Event::Timeout)
            emit event("播放器未确认播放状态，等待同步复核");
        applied=false;
        publish=sample.event==PotSync::Event::Toggle||sample.event==PotSync::Event::Seek;
        st.position=st.duration>0?qBound(0.,sample.position,st.duration):qMax(0.,sample.position);
        if(publish)deviations=direction=0;
        heartbeat=!pot.busy(at);
    }
#else
    if(!seeked&&!simulated&&!browser&&state.valid&&!applied&&!pending.active&&!calibrating&&!waiting&&state.playing&&st.playing)
        st.position=qBound(0.,filteredPosition(expected,st.position),qMax(st.position,st.duration));
#endif
    if(calibrating||waiting){state=st;lastSample=at;emit timeChanged();return;}
    if (state.valid && !applied && !pending.active && publish) {
        if (leading()||!locked) push(st.position,st.playing,change?(st.playing?"play":"pause"):"seek");
        else follow(true);
    }
    state=st;lastSample=at;
#ifdef Q_OS_WIN
    // Two distinct, verified landing samples can schedule an indexed correction
    // before two more heartbeats. Do not act on stale state after a local edit.
    if(!simulated&&!browser&&!leading()&&!publish&&!pending.active&&!awaitingOp&&
       remote.active&&remote.playing&&state.playing&&remoteTime>lastOwn&&now-remoteTime<2000&&
       !alignWake.isActive()&&pot.confirmedLanding(now)){
        const double goal=remote.position+adjust+remoteTransit+(now-remoteTime)/1000.;
        const double diff=goal-currentPosition();
        if(qAbs(diff)>threshold&&qAbs(diff)<=pot.landingRange()&&alignAtKeyframe(goal,diff))
            direction=diff>0?1:-1;
    }
#endif
    // Mumble plugin data is limited to about 4 messages per second per user.
    if (heartbeat&&!pending.active&&now-lastBeat>=(viaMumble?(leading()?1500:3000):850)) {
        QJsonObject frame{{"t","hb"},{"playing",st.playing},{"rate",st.rate},{"pos",st.position-adjust},{"dur",st.duration},{"rtt",rtt}};
        auto clip=leading()?ownId:remoteId;
        if(viaMumble&&leading()&&playClock>0)frame["order"]=playClock;
        frame["check"]=SyncHealth::source(local,leader,browser);
        if (!clip.isEmpty()) frame["clip"]=clip;
        write(frame);
        lastBeat=now;
    }
    emit timeChanged();
}
