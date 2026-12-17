#include "captions.h"
#include "library_update.h"
#include "desktop.h"
#include "organize.h"
#include "vault.h"
#include <QtConcurrent>
#include <QtWidgets>

using namespace CaptionIO;
namespace {
template<class Job,class Done> void background(QObject *parent,Job task,Done done){
    using T=std::invoke_result_t<Job>;
    auto w=new QFutureWatcher<T>(parent);
    QObject::connect(w,&QFutureWatcher<T>::finished,parent,[w,done]{w->deleteLater();done(w->result());});
    w->setFuture(QtConcurrent::run(std::move(task)));
}
const QStringList providers{"ASSRT","OpenSubtitles","SubDL"};
QString sourceKey(const QString &s){return "subtitles/sources/"+s+"/";}
struct Index {QHash<int,Rows> rows;QStringList dirs;};
struct Choice {int id;Row video;File file;QString lang;Row online;};
struct Saved {QHash<int,QString> keys;QStringList errors;bool stopped=false;};
bool hasChinese(const Rows &tracks){
    for(auto &t:tracks)if(chinese(t.toMap()))return true;
    return false;
}
QString fileLanguage(const File &f,const QString &hint={}){
    const auto ext=QFileInfo(f.name).suffix().toLower();
    auto l=language(QFileInfo(f.name).completeBaseName(),ext=="sup"||ext=="idx"?QByteArray():f.body.left(65536));
    return (l=="und"&&!hint.isEmpty())?hint:l;
}
bool matches(const File &f,const Row &v,bool requireEpisode){
    auto stem=f.name.left(f.name.lastIndexOf('.'));
    if(requireEpisode&&stem.contains(QRegularExpression(R"((?i)(?:^|[ ._\[/\-])(?:OVA|OAD|SP|NCOP|NCED|OP|ED|PV)\s*\d*(?![a-z]))")))return false;
    auto e=episode(stem),wanted=episode(v["ep"].toString());
    if(e.first>=0&&wanted.first>=0&&e.first!=wanted.first)return false;
    if(e.second<0)return !requireEpisode;
    if(wanted.second<0)return e.first<0;
    return e.second==wanted.second&&(e.first<0||wanted.first<0||e.first==wanted.first);
}
QString langLabel(const Row &r){return label(r["lang"].toString())+" · "+r["format"].toString().toUpper();}
}

Captions::Captions(Desktop *owner):QObject(owner),desk(owner){
    refresh.setSingleShot(true);
    connect(&watcher,&QFileSystemWatcher::directoryChanged,this,[this]{refresh.start(500);});
    connect(&watcher,&QFileSystemWatcher::fileChanged,this,[this]{refresh.start(500);});
    connect(&refresh,&QTimer::timeout,this,&Captions::index);
}
Captions::~Captions(){if(stop)stop->store(true);}
void Captions::index(){
    const auto rows=desk->library;
    videos.clear();
    for(const auto &item:rows){
        auto v=item.toMap();
        if(!v["web"].toBool()&&v["ident"].toInt()>0)videos.insert(v["ident"].toInt(),v);
    }
    scanning=true;
    background(this,[rows]{
        Index idx;idx.rows=externalTracks(rows);
        QSet<QString> dirs;
        for(const auto &item:rows){
            auto v=item.toMap();if(v["path"].toString().isEmpty())continue;
            auto dir=QFileInfo(v["path"].toString()).absolutePath();
            if(!dirs.contains(dir))for(auto &s:subdirectories(dir))dirs.insert(s);
            for(auto t:idx.rows.value(v["ident"].toInt()))dirs.insert(QDir(dir).filePath(t.toMap()["key"].toString()));
        }
        idx.dirs=dirs.values();return idx;
    },[this,g=++generation](const Index &idx){
        if(g!=generation)return;
        external=idx.rows;
        QSet<QString> now(idx.dirs.cbegin(),idx.dirs.cend());
        QStringList gone;
        for(auto p:watcher.directories()+watcher.files())if(!now.remove(p))gone<<p;
        if(!gone.isEmpty())watcher.removePaths(gone);
        if(!now.isEmpty())watcher.addPaths(now.values());
        scanning=false;++version;emit indexed();emit changed();
    });
}
QStringList Captions::languages() const {
    auto list=defaults();auto first=desk->prefs.value("subtitles/language","zh-Hans").toString();
    if(list.removeOne(first))list.prepend(first);
    return list;
}
static QList<Source> officialSources(QObject *object){
    // Only accept scripts from compiled resources or the verified in-memory package.
    auto update=qobject_cast<LibraryUpdate*>(object);
    if(!update)return {};
    QByteArray script=update->assets().value("SubtitleProviders.js");
    if(update->assets().isEmpty()){
        QFile f(":/SubtitleProviders.js");if(f.open(QIODevice::ReadOnly))script=f.readAll();
    }
    return publicSources(QString::fromUtf8(script));
}
QList<Source> Captions::sources() const {
    QList<Source> list;
    for(const auto &src:officialSources(desk->libraryUpdate)){
        if(desk->prefs.value(sourceKey(src.adapter)+"enabled",true).toBool())list<<src;
    }
    for(const auto &name:providers){
        auto k=sourceKey(name);
        if(!desk->prefs.value(k+"enabled",true).toBool())continue;
        auto key=QString::fromUtf8(vault(desk->prefs.value(k+"key").toByteArray(),true));
        if(!key.isEmpty())list<<Source{name,key,QString::fromUtf8(vault(desk->prefs.value(k+"token").toByteArray(),true))};
    }
    return list;
}
QString Captions::pref(const Row &v) const {
    auto s=(v["path"].toString().toCaseFolded()+"|"+v["sample"].toString()).toUtf8();
    return "subtitles/video/"+QString::fromLatin1(QCryptographicHash::hash(s,QCryptographicHash::Sha256).toHex())+"/";
}
Row Captions::status(int id) const {
    const auto v=videos.value(id);
    if(v.isEmpty())return {{"count",0},{"tip","等待识别"}};
    const auto k=pref(v);
    auto selected=desk->prefs.value(k+"key").toString();
    const auto order=languages();
    Rows tracks=external.value(id)+v["embedded"].toList();
    auto score=[&](const Row &t){
        int i=order.indexOf(t["lang"].toString());
        return (i<0?100:i)*4+(t["embedded"].toBool()?1:0)+(t["shared"].toBool()?2:0);
    };
    std::stable_sort(tracks.begin(),tracks.end(),[&](const QVariant &a,const QVariant &b){return score(a.toMap())<score(b.toMap());});
    QStringList tip;Row active;
    for(auto &item:tracks){
        auto t=item.toMap();
        t["label"]=(t["embedded"].toBool()?"内嵌 · ":"外挂 · ")+langLabel(t);
        if(t["shared"].toBool())t["label"]=t["label"].toString()+" · 需核对";
        if(t["key"].toString()==selected)active=t;
        tip<<t["label"].toString();item=t;
    }
    if(active.isEmpty()&&!tracks.isEmpty()){
        auto t=tracks.first().toMap();
        if(!t["shared"].toBool()&&!t["embedded"].toBool())active=t;
    }
    bool known=v["subtitleProbed"].toBool();
    if(tip.isEmpty())tip<<(!known?"内嵌轨道未确认":scanning?"正在识别外挂字幕":"未发现字幕轨或外挂文件");
    return {{"count",tracks.size()},{"tip",tip.join("\n")},{"chinese",hasChinese(tracks)},{"known",known},
        {"tracks",tracks},{"selected",active.value("key")},{"active",active},{"shift",desk->prefs.value(k+"shift",0)}};
}
void Captions::prepare(Row &video) const {
    int id=video["ident"].toInt();
    if(!videos.contains(id)||videos.value(id)["path"]!=video["path"])return;
    auto info=status(id);
    if(info["active"].toMap().isEmpty())return;
    video["captionTrack"]=info["active"];video["captionShift"]=info["shift"];video["captionCache"]=desk->home+"/subtitle-cache";
}
Row Captions::state() const {
    auto v=videos.value(current),s=status(current);
    int missing=0;
    for(int id:members)if(!status(id)["chinese"].toBool())++missing;
    s["valid"]=!v.isEmpty();s["title"]=query;s["filename"]=QFileInfo(v["path"].toString()).fileName();
    s["duration"]=v["durationMs"];s["fps"]=v["fps"];s["results"]=results;s["plan"]=plan;
    s["busy"]=working;s["querying"]=querying;s["writing"]=writing;s["season"]=seasonSearch;s["scanning"]=scanning;
    s["countSeason"]=members.size();s["missing"]=missing;s["note"]=note;
    return s;
}
void Captions::reset(){
    if(stop)stop->store(true);
    stop=std::make_shared<std::atomic_bool>(false);
    plan.clear();pack={};working=querying=false;note.clear();
}
void Captions::cancel(){
    if(writing){stop->store(true);note="正在停止，已保存的文件会保留";emit changed();return;}
    reset();current=0;members.clear();results.clear();emit changed();
}
void Captions::open(int id,QString title,Rows ids){
    if(writing)return;
    cancel();
    if(!videos.contains(id))return;
    current=id;
    for(auto item:ids){
        int n=item.toInt();
        if(videos.contains(n)&&!members.contains(n)&&episode(videos.value(n)["ep"].toString()).second>=0)members<<n;
    }
    query=title.simplified().left(160);seasonSearch=false;
    if(!status(current)["count"].toInt())search(query,false);
    else emit changed();
}
void Captions::search(QString title,bool batch){
    if(writing||!videos.contains(current))return;
    reset();results.clear();query=title.simplified().left(160);seasonSearch=batch;
    auto available=sources();
    if(qApp->property("offlineCaptions").toBool())note="离线演示";
    else if(query.isEmpty())note="请填写片名";
    else if(available.isEmpty())note="没有可用的在线来源，请检查「来源设置」或导入字幕。";
    else {
        working=querying=true;note=QString("正在搜索 %1 个来源…").arg(available.size());
        auto pending=std::make_shared<int>(available.size());
        auto errors=std::make_shared<QStringList>();
        for(auto &source:available){
            background(this,[source,video=videos.value(current),title=query,batch,c=stop]{return lookup(source,video,title,batch,c);},
                [this,c=stop,source,pending,errors,batch](Hits h){
                    if(c->load())return;
                    if(!h.error.isEmpty())*errors<<source.name+" · "+h.error;
                    results=ranked(results+h.rows,videos.value(current),languages(),batch);
                    for(int i=0;i<results.size();++i){auto r=results[i].toMap();r["index"]=i;results[i]=r;}
                    if(--*pending==0){
                        working=querying=false;
                        note=QString("共 %1 条候选").arg(results.size());
                        if(!errors->isEmpty())note+="    "+errors->join("   ");
                        else if(results.isEmpty())note+="，试试原名、英文名或导入字幕包";
                    }
                    emit changed();
                });
        }
    }
    emit changed();
}
void Captions::findEpisodes(){
    const auto enabled=sources();
    if(enabled.isEmpty()||query.trimmed().isEmpty()){note="请配置字幕来源并填写片名";emit changed();return;}
    QList<Row> missing;
    for(int id:members){
        if(status(id)["chinese"].toBool())continue;
        auto v=videos.value(id);auto n=episode(v["ep"].toString()).second;
        bool found=false;
        for(auto t:results){
            auto r=t.toMap();
            if(chinese(r)&&r["episode"].toInt()==n&&!r["pack"].toBool()){found=true;break;}
        }
        if(!found){v["episodic"]=true;missing<<v;}
    }
    if(missing.isEmpty()){buildPlan();return;}
    working=true;note=QString("正在为 %1 集逐集补查…").arg(missing.size());emit changed();
    auto pending=std::make_shared<int>(enabled.size());
    auto errors=std::make_shared<QStringList>();
    for(const auto &source:enabled){
        background(this,[missing,source,title=query,c=stop]{
            Hits combined;
            for(auto &v:missing){
                // Respect each provider's request interval and allow cancelling during the wait.
                const int interval=source.name=="ASSRT"?3200:1100;
                for(int ms=0;ms<interval&&!c->load();ms+=100)QThread::msleep(100);
                if(c->load())break;
                auto hits=lookup(source,v,title,false,c);
                if(!hits.error.isEmpty()){combined.error=hits.error;break;}
                auto ep=episode(v["ep"].toString()).second;
                for(auto &item:ranked(hits.rows,v,defaults(),false)){
                    auto row=item.toMap();
                    if(row["episode"].toInt()==ep&&!row["pack"].toBool())combined.rows<<row;
                }
            }
            return combined;
        },[this,c=stop,source,pending,errors](Hits h){
            if(c->load())return;
            if(!h.error.isEmpty())*errors<<source.name+" "+h.error;
            results=ranked(results+h.rows,videos.value(current),languages(),true);
            if(--*pending==0){
                working=false;
                for(int i=0;i<results.size();++i){auto r=results[i].toMap();r["index"]=i;results[i]=r;}
                buildPlan();
                if(!errors->isEmpty()){note+= "    "+errors->join("，");emit changed();}
            }
        });
    }
}
void Captions::buildPlan(){
        // A plan of individual releases is based on episode metadata, never on list order.
        plan.clear();pack={};
        for(int id:members){
            const auto v=videos.value(id);const auto ep=episode(v["ep"].toString());
            auto known=status(id);
            Row p{{"id",id},{"title",v["ep"]},{"file",QFileInfo(v["path"].toString()).fileName()},{"checked",false},{"chosen",0}};
            Rows choices;QStringList names;
            if(known["chinese"].toBool())p["note"]="已有中文字幕";
            else {
                for(auto item:ranked(results,v,languages(),false)){
                    auto t=item.toMap();
                    if(t["episode"].toInt()!=ep.second||!chinese(t)||t["pack"].toBool())continue;
                    choices<<t;names<<t["source"].toString()+" · "+langLabel(t)+" · "+t["name"].toString();
                }
                if(choices.isEmpty())p["note"]="无匹配项，可改用整季包";
                else if(!known["known"].toBool())p["note"]="内嵌轨未知，请核对";
                else if(choices.size()>1&&choices.first().toMap()["score"].toInt()<400)p["note"]="有多个版本，请选择";
                else if(choices.first().toMap()["score"].toInt()<100)p["note"]="版本可能不同";
                else p["checked"]=true;
            }
            p["identity"]=pref(v);p["createdFor"]=v["modified"];p["size"]=v["bytes"];
            p["candidates"]=choices;p["options"]=names;plan<<p;
        }
        note="按集下载将消耗相应来源的配额。请核对片名、集数和版本。";emit changed();
}
void Captions::fetch(int i,bool batch){
    if((working&&!querying)||!videos.contains(current))return;
    if(i<0&&batch){findEpisodes();return;}
    if(i<0||i>=results.size())return;
    auto item=results[i].toMap();
    for(auto s:sources())if(s.name==item["source"].toString()){
        reset();working=true;note="正在下载并检查字幕…";emit changed();
        background(this,[s,item,c=stop]{return download(s,item,c);},[this,c=stop,batch,item](Bundle b){
            if(!c->load())preview(b,batch,item["lang"].toString());
        });
        return;
    }
    note="来源已停用，请重新搜索";emit changed();
}
void Captions::importFile(bool batch){
    if(working||!videos.contains(current))return;
    auto path=QFileDialog::getOpenFileName(nullptr,"导入字幕或字幕包",{},"字幕文件和压缩包 (*.srt *.ass *.ssa *.vtt *.sup *.idx *.sub *.zip *.rar *.7z)");
    if(path.isEmpty())return;
    reset();working=true;note="正在读取字幕…";emit changed();
    background(this,[path]{
        QFile f(path);QFileInfo fi(f);
        if(fi.isSymLink()||!fi.isFile()||!f.open(QIODevice::ReadOnly))return Bundle{{},"无法读取文件"};
        auto bytes=f.read(32*1024*1024+1);
        if(bytes.size()>32*1024*1024)return Bundle{{},"文件超过 32 MB"};
        if(fi.suffix().toLower()=="idx"&&bytes.startsWith("# VobSub index file")){
            QFile sub(fi.dir().filePath(fi.completeBaseName()+".sub"));
            if(!QFileInfo(sub).isSymLink()&&sub.open(QIODevice::ReadOnly)&&sub.size()+bytes.size()<=32*1024*1024&&sub.peek(4)==QByteArray::fromHex("000001ba"))
                return Bundle{{File{fi.fileName(),bytes,sub.readAll()}},{}};
        }
        return unpack(bytes,fi.fileName());
    },[this,c=stop,batch](Bundle b){if(!c->load())preview(b,batch);});
}
void Captions::preview(Bundle bundle,bool batch,QString fallback){
    working=false;pack=std::move(bundle);plan.clear();seasonSearch=batch;
    if(!pack.error.isEmpty()||pack.files.isEmpty()){
        note=pack.error.isEmpty()?"没有可用字幕":pack.error;emit changed();return;
    }
    QStringList langs;
    for(auto &f:pack.files)langs<<fileLanguage(f,fallback);
    int eligible=0;
    for(int id:batch?members:QList<int>{current}){
        auto v=videos.value(id);auto info=status(id);
        Row row{{"id",id},{"title",v["ep"]},{"file",QFileInfo(v["path"].toString()).fileName()},{"checked",false},{"chosen",0}};
        QStringList names;Rows choices;
        if(batch&&info["chinese"].toBool())row["note"]="已有中文字幕";
        else {
            for(int i=0;i<pack.files.size();++i){
                const auto &f=pack.files.at(i);
                if(!matches(f,v,batch))continue;
                if(batch&&!langs[i].startsWith("zh")&&langs[i]!="und")continue;
                names<<label(langs[i])+" · "+f.name;
                choices<<Row{{"fileIndex",i},{"lang",langs[i]}};
            }
            if(choices.isEmpty())row["note"]="没有对应集数的字幕";
            else {
                ++eligible;
                if(batch&&!info["known"].toBool())row["note"]="内嵌轨未知，请核对";
                else if(choices.size()>1)row["note"]="有多个版本，请选择";
                else if(batch&&!chinese(choices[0].toMap()))row["note"]="语言未知，请核对";
                else row["checked"]=true;
            }
        }
        row["identity"]=pref(v);row["createdFor"]=v["modified"];row["size"]=v["bytes"];
        row["options"]=names;row["candidates"]=choices;plan<<row;
    }
    note=eligible?QString("可匹配 %1 个文件。保存在各视频旁，同名文件会自动编号。").arg(eligible):"没有可补全的集数。可返回后尝试单集导入。";
    emit changed();
}
void Captions::option(int row,int index,bool enabled){
    if(working||row<0||row>=plan.size())return;
    auto r=plan[row].toMap();if(index<0||index>=r["candidates"].toList().size())return;
    r["chosen"]=index;r["checked"]=enabled;plan[row]=r;emit changed();
}
void Captions::back(){
    if(writing)return;
    reset();emit changed();
}
void Captions::confirm(){
    if(working||plan.isEmpty())return;
    if(scanning||desk->filingActive){note="正在识别或整理文件，请稍后再试";emit changed();return;}
    QList<Choice> choices;
    for(auto item:plan){
        auto r=item.toMap();
        if(!r["checked"].toBool())continue;
        int id=r["id"].toInt();auto v=videos.value(id);
        if(v.isEmpty()||pref(v)!=r["identity"].toString()||v["modified"]!=r["createdFor"]||v["bytes"]!=r["size"]){
            note="影片已变化，请重新生成预览";emit changed();return;
        }
        auto opt=r["candidates"].toList().value(r["chosen"].toInt()).toMap();
        if(opt.isEmpty())continue;
        Choice c{id,v,{},opt["lang"].toString(),{}};
        if(opt.contains("fileIndex"))c.file=pack.files.value(opt["fileIndex"].toInt());
        else c.online=opt;
        choices<<c;
    }
    if(choices.isEmpty()){note="请先选择要保存的字幕";emit changed();return;}
    writing=true;working=true;note="正在校验并保存，请稍候…";emit changed();
    background(this,[choices,providers=sources(),batch=seasonSearch,c=stop]{
        Saved out;QElapsedTimer timer;timer.start();
        Rows videos;for(auto &entry:choices)videos<<entry.video;
        auto existing=batch?externalTracks(videos):QHash<int,Rows>{};
        for(auto entry:choices){
            if(c->load())break;
            auto v=entry.video;
            auto fail=[&](QString e){out.errors<<v["ep"].toString()+" "+e;};
            if(!validVideo(v)){fail("视频已变化");continue;}
            if(batch&&(hasChinese(existing.value(entry.id))||hasChinese(v["embedded"].toList()))){fail("已有中文字幕，跳过");continue;}
            if(!entry.online.isEmpty()){
                Bundle b{{},"来源未启用"};
                for(auto s:providers)if(s.name==entry.online["source"].toString()){
                    auto wait=(s.name=="ASSRT"?3200:1100)-timer.elapsed();
                    for(;wait>0&&!c->load();wait-=100)QThread::msleep(100);
                    if(c->load())break;
                    b=download(s,entry.online,c);timer.restart();break;
                }
                if(!b.error.isEmpty()){fail(b.error);continue;}
                QList<File> matching;
                for(auto &f:b.files)if(matches(f,v,b.files.size()!=1)&&fileLanguage(f,entry.lang).startsWith("zh"))matching<<f;
                if(matching.size()!=1){fail("字幕版本不唯一或集数、语言不符");continue;}
                entry.file=matching.first();entry.lang=fileLanguage(entry.file,entry.lang);
                if(hasChinese(externalTracks({v}).value(entry.id))){fail("已新增中文字幕");continue;}
            }
            QString error;
            if(c->load())break;
            auto key=save(v,entry.file,entry.lang,error);
            if(key.isEmpty())fail(error);else out.keys[entry.id]=key;
        }
        out.stopped=c->load();
        return out;
    },[this,choices](const Saved &saved){
        working=writing=false;plan.clear();pack={};
        for(auto &entry:choices)if(saved.keys.contains(entry.id)){
            const auto k=pref(entry.video);desk->prefs.setValue(k+"key",saved.keys.value(entry.id));desk->prefs.remove(k+"shift");
        }
        note=QString(saved.stopped?"已停止，已保存 %1 份字幕":"已保存 %1 份字幕").arg(saved.keys.size());
        if(!saved.errors.isEmpty())note+=QString("，%1 项未保存 · ").arg(saved.errors.size())+saved.errors.mid(0,3).join("，");
        if(saved.keys.contains(current)){
            connect(this,&Captions::indexed,this,[this,id=current]{if(current==id)attach();},Qt::SingleShotConnection);
        }
        index();emit changed();
    });
}
void Captions::attach(){
    auto v=videos.value(current);prepare(v);int ticket=++playTicket;
    auto target=desk->room.activePlayer();
    if(!target.window)target=desk->watching;
    if(!target.window||target.path.compare(v["path"].toString(),Qt::CaseInsensitive)!=0)return;
    auto exe=locatePlayer(desk->prefs.value("player").toString());
    if(exe.isEmpty()||v["captionTrack"].toMap().isEmpty())return;
    background(this,[v,target]{
        QString error;
        auto file=materialize(v,v["captionTrack"].toMap(),v["captionShift"].toInt(),v["captionCache"].toString(),error);
        auto players=openPlayers();
        if(players.size()!=1||players.first().window!=target.window||players.first().path.compare(target.path,Qt::CaseInsensitive)!=0)
            error="已保存，将在下次播放时加载";
        return qMakePair(file,error);
    },[this,exe,ticket,target](QPair<QString,QString> result){
        if(ticket!=playTicket)return;
        auto live=desk->room.activePlayer();if(!live.window)live=desk->watching;
        if(live.window!=target.window||live.path!=target.path||desk->player.isRunning())return;
        if(!result.second.isEmpty())note=result.second;
        else if(!result.first.isEmpty()&&QProcess::startDetached(exe,QStringList{"/current"}+arguments({},result.first),QFileInfo(exe).absolutePath()))
            note="已发送到本机 PotPlayer";
        else note="已保存，将在下次播放时加载";
        emit changed();
    });
}
void Captions::choose(QString key){
    if(working||!videos.contains(current))return;
    for(auto item:status(current)["tracks"].toList()){
        auto t=item.toMap();if(t["key"].toString()!=key)continue;
        auto v=videos.value(current);auto k=pref(v);
        if(!t["embedded"].toBool()&&pathFor(v,t).isEmpty()){note="字幕已移动或不可用";index();emit changed();return;}
        if(t["embedded"].toBool()&&!QStringList{"ass","ssa","srt","vtt","mov_text","sup"}.contains(t["format"].toString())){
            note="此内嵌轨请在 PotPlayer 的字幕菜单中选择";emit changed();return;
        }
        if(desk->prefs.value(k+"key").toString()!=key)desk->prefs.remove(k+"shift");
        desk->prefs.setValue(k+"key",key);
        note="已记住此视频的字幕";emit changed();attach();return;
    }
}
void Captions::offset(int delta){
    if(working)return;
    auto t=status(current)["active"].toMap();
    if(t.value("key").toString().isEmpty())return;
    if(!QStringList{"srt","vtt","ass","ssa","mov_text"}.contains(t["format"].toString())){
        note="图形字幕或该格式请在播放器中调整";emit changed();return;
    }
    auto k=pref(videos.value(current));desk->prefs.setValue(k+"key",t["key"]);
    desk->prefs.setValue(k+"shift",delta?qBound(-600000,desk->prefs.value(k+"shift").toInt()+delta,600000):0);
    note="时间偏移只在本机生效";emit changed();attach();
}
void Captions::remove(QString key){
    if(working||desk->filingActive)return;
    auto v=videos.value(current);
    for(auto item:status(current)["tracks"].toList()){
        auto t=item.toMap();
        if(t["key"]!=key||t["shared"].toBool()||t["embedded"].toBool())continue;
        auto path=pathFor(v,t);
        if(path.isEmpty()||t["format"]=="idx"){note="成对或无效文件请在所在目录管理";emit changed();return;}
        QMessageBox box(QMessageBox::Question,"移除外挂字幕","",QMessageBox::Cancel|QMessageBox::Ok);
        box.setTextFormat(Qt::PlainText);box.setText("将这份外挂字幕移入回收站？\n"+QDir::toNativeSeparators(path));box.setDefaultButton(QMessageBox::Cancel);
        if(box.exec()!=QMessageBox::Ok)return;
        QFileInfo f(path);
        if(!validVideo(v)||pathFor(v,t)!=path||!relatedFiles(v["path"].toString()).contains(path)||f.size()!=t["bytes"].toLongLong()||
           f.lastModified().toMSecsSinceEpoch()!=t["mtime"].toLongLong()||!QFile::moveToTrash(path)){
            note="文件已变化、可能共享或无法移入回收站，未移除";
        }else {
            auto k=pref(v);if(desk->prefs.value(k+"key").toString()==key)desk->prefs.remove(k);
            note="已移入回收站";++playTicket;
        }
        index();emit changed();return;
    }
}
void Captions::settings(){
    if(writing)return;
    QDialog dialog;dialog.setWindowTitle("字幕来源与语言偏好");dialog.setMinimumWidth(535);
    QFormLayout form(&dialog);
    QLabel help("只向启用的来源发送片名、季集、年份等信息。Stremio 会查询 IMDb。\n账户版 OpenSubtitles 还会使用影片指纹。密钥加密保存在本机。");
    form.addRow(&help);
    QComboBox order;auto langs=defaults();
    for(auto &l:langs)order.addItem(label(l),l);
    order.setCurrentIndex(langs.indexOf(languages().first()));
    form.addRow("首选语言",&order);
    const QStringList links{"https://secure.assrt.net/usercp.php","https://www.opensubtitles.com/consumers","https://subdl.com/panel/api"};
    QMap<QString,QLineEdit*> secrets;
    QMap<QString,QCheckBox*> switches,clears;
    auto available=officialSources(desk->libraryUpdate);
    if(!available.isEmpty()){
        auto publicRow=new QHBoxLayout;
        for(auto &src:available){
            auto k=sourceKey(src.adapter)+"enabled";
            auto on=new QCheckBox(src.name);on->setChecked(desk->prefs.value(k,true).toBool());
            switches[k]=on;publicRow->addWidget(on);
        }
        form.addRow("免密钥",publicRow);
        form.addRow(new QLabel("可选账户来源"));
    }
    int i=0;
    for(auto name:providers){
        auto k=sourceKey(name);
        auto on=new QCheckBox(name);on->setChecked(desk->prefs.value(k+"enabled",true).toBool());switches[k+"enabled"]=on;
        auto url=new QLabel(QString("<a href=\"%1\">申请密钥</a>").arg(links.at(i++)));url->setOpenExternalLinks(true);
        form.addRow(on,url);
        auto add=[&](QString field,QString title){
            auto edit=new QLineEdit;edit->setEchoMode(QLineEdit::Password);edit->setMaxLength(4096);
            edit->setPlaceholderText(desk->prefs.value(k+field).toByteArray().isEmpty()?"未配置":"已保存，留空不变");
            auto row=new QHBoxLayout;auto clear=new QCheckBox("清除");row->addWidget(edit);row->addWidget(clear);
            form.addRow(title,row);secrets[k+field]=edit;clears[k+field]=clear;
        };
        add("key",name=="ASSRT"?"Token":"API Key");
        if(name=="OpenSubtitles")add("token","登录令牌（可选）");
    }
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return;
    QMap<QString,QByteArray> encrypted;
    for(auto it=secrets.begin();it!=secrets.end();++it){
        const auto value=it.value()->text().trimmed();
        if(!clears[it.key()]->isChecked()&&!value.isEmpty()){
            auto bytes=vault(value.toUtf8());
            if(bytes.isEmpty()){QMessageBox::warning(nullptr,"字幕","加密失败，未保存");return;}
            encrypted[it.key()]=bytes;
        }
    }
    for(auto it=clears.begin();it!=clears.end();++it)if(it.value()->isChecked())desk->prefs.remove(it.key());
    for(auto it=encrypted.begin();it!=encrypted.end();++it)desk->prefs.setValue(it.key(),it.value());
    for(auto it=switches.begin();it!=switches.end();++it)desk->prefs.setValue(it.key(),it.value()->isChecked());
    desk->prefs.setValue("subtitles/language",order.currentData());
    ++version;emit indexed();
    if(current&&(!results.isEmpty()||!note.isEmpty()))search(query,seasonSearch);else emit changed();
}
