#include "tracker.h"
#include "library.h"
#include "titles.h"
#include "download_source.h"
#include "extras.h"
#include <QJsonArray>

#include <QTemporaryDir>
#include <QUrlQuery>
#include <QDateTime>
#include <QFile>
#include <algorithm>

QVariantList parseSearch(const QByteArray &,const QVariantMap &,QString &);
namespace {
const QString prefix="tracking/rules/";
QString code(int s,int n){
    return QString("S%1E%2").arg(s,2,10,QChar('0')).arg(n,2,10,QChar('0'));
}
bool sameTitle(const QVariantMap &rule,const QVariantMap &r){
    const auto ref=r["providerId"].toString(),local=rule["providerId"].toString();
    if(!ref.isEmpty()&&!local.isEmpty()&&local.section(':',0,0)==ref.section(':',0,0))return local==ref;
    auto names=r["names"].toStringList();names<<r["title"].toString()<<r["primary"].toString();
    const auto aliases=rule["aliases"].toStringList();
    for(const auto &name:names){
        auto key=Titles::key(name);
        if(key.size()>=2&&aliases.contains(key))return true;
    }
    return false;
}
bool eligible(const QVariantMap &r){
    return r["episode"].toInt()>0&&r["episode"].toInt()<=9999&&!r["pack"].toBool()&&
        !r["primary"].toString().isEmpty()&&r["series"].toBool();
}
QString cleanTerm(QString text){
    static const QRegularExpression unsafe(R"([\\/:?#&=\x00-\x1f]|www\.)",QRegularExpression::CaseInsensitiveOption);
    text=text.simplified();
    if(text.size()>80||unsafe.match(text).hasMatch()||Titles::key(text).size()<2)return {};
    return text;
}
}

Tracker::Tracker(Library *owner):QObject(owner),lib(owner){
    QFile script(":/Releases.js");
    if(script.open(QIODevice::ReadOnly))parse=engine.evaluate(QString::fromUtf8(script.readAll())+"\nparse");
    connect(&timer,&QTimer::timeout,this,&Tracker::poll);


}
void Tracker::start(){
    timer.start(60000);
    QTimer::singleShot(25000,this,&Tracker::poll);
}
void Tracker::notify(){emit changed();emit lib->railActivityChanged();}
void Tracker::cancel(){
    ++serial;
    auto active=requests;requests.clear();pending=0;automatic=false;job.clear();raw.clear();
    for(auto p:active)if(p&&p->isRunning())p->abort();
}
void Tracker::close(){
    panel=false;
    if(!automatic&&working()&&job["sending"]!=true)cancel();
}
QStringList Tracker::keys()const{
    lib->prefs.beginGroup("tracking/rules");
    auto ids=lib->prefs.childKeys();
    lib->prefs.endGroup();return ids;
}
QVariantMap Tracker::saved(QString key)const{
    if(key.size()!=64||key.contains('/')||key.contains('\\'))return {};
    return lib->prefs.value(prefix+key).toMap();
}
void Tracker::store(QVariantMap rule){
    const auto id=rule["id"].toString();
    if(id.size()!=64)return;
    lib->prefs.setValue(prefix+id,rule);lib->prefs.sync();
    if(selected.value("id")==id)selected=rule;
}
QVariantMap Tracker::decode(QString name,QString author)const{
    if(!parse.isCallable())return {};
    auto o=engine.newObject();o.setProperty("title",name.left(512));o.setProperty("author",author);
    auto row=parse.call({o}).toVariant().toMap();
    row.remove("raw");return row;
}
QSet<int> Tracker::occupied(const QVariantMap &rule,bool tasks)const{
    QSet<int> result;
    const int season=rule["season"].toInt();
    const auto id=rule["id"].toString();
    for(const auto &v:std::as_const(lib->library)){
        auto row=v.toMap();
        if(row["ep"].toString().isEmpty()&&!lib->prefs.contains("items/"+row["ident"].toString()+"/episode"))continue;
        row=lib->decorate(row);
        if(row.contains("extraKind")||row["omitted"].toBool())continue;
        const auto ep=row["ep"].toString();
        if(ep.mid(1).section('E',0,0).toInt()!=season)continue;
        const int n=ep.section('E',1).toInt();
        if(n<=0)continue;
        if(row["groupId"]==rule["group"]||(!row["manualGroup"].toBool()&&sameTitle(rule,
            {{"title",row["work"]},{"providerId",row["autoId"]},{"names",row["aliases"]}})))result.insert(n);
    }
    if(tasks)for(const auto &record:std::as_const(lib->tasks)){
        auto episodeKey=record["episodeKey"].toString();
        if(episodeKey.startsWith(id+"/")){result.insert(episodeKey.section('/',1).toInt());continue;}
        if(record["complete"].toBool())continue;
        auto row=decode(record["name"].toString());
        if(eligible(row)&&row["season"].toInt()==season&&sameTitle(rule,row))result.insert(row["episode"].toInt());
    }
    return result;
}
QVariantMap Tracker::state()const{
    QVariantList rules;for(const auto &key:keys())rules<<saved(key);
    auto rule=selected;
    if(!rule.isEmpty()){
        const auto have=occupied(rule,false);
        int last=0;for(const auto n:have)last=qMax(last,n);
        QStringList gaps;
        for(int n=1;n<=last;++n)if(!have.contains(n))gaps<<QString::number(n);
        rule["count"]=int(have.size());rule["last"]=last;rule["gaps"]=gaps.join("、");
        rule["saved"]=!saved(rule["id"].toString()).isEmpty();
    }
    return {{"rules",rules},{"current",rule},{"rows",offers},{"busy",working()},{"message",message}};
}
bool Tracker::open(int fileId){
    if(working()&&automatic&&!job.value("sending").toBool())cancel();
    if(working()){emit lib->toast("正在加入下载，请稍后再试",false);return false;}
    panel=true;offers.clear();selected.clear();message.clear();
    if(!fileId){notify();return true;}
    for(const auto &v:std::as_const(lib->library)){
        if(v.toMap()["ident"].toInt()!=fileId)continue;
        auto row=lib->decorate(v.toMap());
        const auto ep=row["ep"].toString();
        const auto season=ep.mid(1).section('E',0,0).toInt();
        if(season<1||ep.section('E',1).toInt()<=0||row.contains("extraKind"))break;
        auto group=row["groupId"].toString(),id=pathKey(group+"/"+QString::number(season));
        if(!saved(id).isEmpty())return select(id);
        // A metadata refresh can replace a local key with a catalogue ID.
        QStringList matches;
        if(!row["manualGroup"].toBool())for(const auto &key:keys()){
            const auto candidate=saved(key);
            if(!candidate["manual"].toBool()&&candidate["season"].toInt()==season&&
               sameTitle(candidate,{{"title",row["work"]},{"names",row["aliases"]},{"providerId",row["autoId"]}}))
                matches<<key;
        }
        if(matches.size()==1)return select(matches.first());
        QStringList aliases;
        for(const auto &name:row["aliases"].toStringList()+QStringList{row["displayTitle"].toString(),row["work"].toString(),row["autoOriginal"].toString()}){
            const auto token=Titles::key(name);if(token.size()>1&&!aliases.contains(token))aliases<<token;
        }
        selected={{"id",id},{"group",group},{"season",season},{"title",row["displayTitle"]},{"aliases",aliases},
                  {"providerId",row["autoId"]},{"manual",row["manualGroup"]},{"year",row["year"]},{"enabled",false},{"term",cleanTerm(row["displayTitle"].toString())}};
        int last=0;QMap<QString,QMap<QString,int>> scores;
        for(const auto &item:std::as_const(lib->library)){
            const auto r=lib->decorate(item.toMap());
            auto c=r["ep"].toString();
            if(r["groupId"]!=group||r.contains("extraKind")||r["omitted"].toBool()||c.mid(1).section("E",0,0).toInt()!=season)continue;
            last=qMax(last,c.section('E',1).toInt());
            const auto tag=decode(QFileInfo(r["path"].toString()).fileName());
            for(QString k:{"team","quality","sub","codec"}){
                auto val=tag[k].toString();
                if(!val.isEmpty()&&!val.endsWith("未知")&&val!="其他发布")++scores[k][val];
            }
        }
        for(const auto &k:scores.keys()){
            int best=0;for(const auto &value:scores[k].keys())if(scores[k][value]>best){
                best=scores[k][value];selected["prefer_"+k]=value;
            }
        }
        selected["from"]=qMin(9999,last+1);
        notify();return true;
    }
    panel=false;return false;
}
bool Tracker::select(QString key){
    if(working())return false;
    auto rule=saved(key);if(rule.isEmpty())return false;
    panel=true;offers.clear();selected=rule;message=rule["status"].toString();notify();return true;
}
QVariantMap Tracker::optionsFor(QVariantMap opts)const{
    auto rule=selected;
    const auto term=cleanTerm(opts["term"].toString());
    if(rule.isEmpty()||term.isEmpty())return {};
    rule["term"]=term;
    for(QString field:{"team","quality","sub","codec"})rule[field]=opts[field].toString().simplified().left(55);
    rule["from"]=qBound(1,opts["from"].toInt(),9999);
    rule["until"]=qBound(0,opts["until"].toInt(),9999);
    if(rule["until"].toInt()&&rule["until"].toInt()<rule["from"].toInt())return {};
    return rule;
}
void Tracker::save(QVariantMap opts){
    if(working())return;
    auto rule=optionsFor(opts);
    if(rule.isEmpty()){message="请核对搜索词及起止集数";notify();return;}
    if(lib->requireMediaRoot().isEmpty()){message="请先选择媒体库目录";notify();return;}
    if(!panel||lib->quitting||lib->draining)return;
    rule["enabled"]=true;rule["next"]=0;rule["status"]="等待自动检查";
    store(rule);offers.clear();
    message="自动下载已开启，每 60 分钟检查一次。仅下载符合条件的新集。";
    notify();
    if(timer.isActive())QTimer::singleShot(100,this,&Tracker::poll);
}
void Tracker::enable(QString key,bool on){
    auto rule=saved(key);if(rule.isEmpty())return;
    if(job["id"]==key&&automatic)cancel();
    rule["enabled"]=on;rule["next"]=0;rule["status"]=on?"等待自动检查":"已暂停";
    store(rule);message=rule["status"].toString();notify();
}
void Tracker::remove(QString key){
    const auto original=saved(key);
    if(original.isEmpty())return;
    if(job["id"]==key)cancel();
    lib->offerUndo("已删除自动下载规则",[this,key,original]{
        if(lib->prefs.contains(prefix+key))return false;
        store(original);notify();return true;
    });
    lib->prefs.remove(prefix+key);lib->prefs.sync();
    if(selected["id"]==key){selected.clear();offers.clear();}
    message="已删除自动下载规则，下载任务和文件均保留";notify();
}
bool Tracker::allowed()const{
    if(lib->draining||lib->quitting||lib->offlineTransfers||lib->queuePaused||!lib->enabled()||
       !lib->installed("search")||!lib->installed("download")||lib->transfersHeld()||
       lib->watcher.isRunning()||lib->filingActive||lib->refresh)return false;
    if(!lib->foreground&&lib->runMode()=="demand")return false;
    const QFileInfo root(lib->prefs.value("sort/default").toString());
    return root.isDir()&&root.isWritable()&&!root.isSymLink();
}
void Tracker::poll(){
    if(working()||!allowed()||panel)return;
    const auto now=QDateTime::currentSecsSinceEpoch();
    for(const auto &key:keys()){
        auto rule=saved(key);
        if(!rule["enabled"].toBool()||rule["next"].toLongLong()>now)continue;
        if(!scanned){
            if(lib->foreground||lib->scanOnStartup())lib->scan();
            return;
        }
        if(!lib->changedFolders.isEmpty()){lib->scanFolders(lib->changedFolders.values());return;}
        for(const auto &folder:lib->prefs.value("roots").toStringList()){
            const QFileInfo dir(folder);
            if(!dir.isDir()||!dir.isReadable()||dir.isSymLink())return;
        }
        search(rule,true);break;
    }
}
void Tracker::lookup(QVariantMap opts){
    if(working()||!panel||lib->quitting||lib->draining)return;
    auto rule=optionsFor(opts);
    if(rule.isEmpty()){message="请核对搜索词及起止集数";notify();return;}
    search(rule,false);
}
void Tracker::search(QVariantMap rule,bool background){
    if(!lib->installed("search")||!lib->installed("download"))return;
    cancel();job=rule;automatic=background;
    offers.clear();succeeded=added=errors=0;
    message="正在查找单集资源…";
    const int ticket=serial;
    const auto season=rule["season"].toInt();
    QStringList terms{rule["term"].toString()};
    if(season>1)terms<<terms.first()+QString(" S%1").arg(season,2,10,QChar('0'));
    else{
        auto expanded=Titles::queries(terms.first(),true);
        for(const auto &name:expanded)if(cleanTerm(name)==name&&!name.isEmpty()&&name!=terms.first()){terms<<name;break;}
    }
    for(const auto &v:lib->searchSites()){
        const auto site=v.toMap();const auto kind=site["kind"].toString();
        if(!site["enabled"].toBool()||kind=="web"||kind=="yts"||site["category"]=="电影")continue;
        if(background&&!site["builtin"].toBool())continue;
        for(const auto &term:terms){
            QUrl url=QUrl::fromEncoded(site["url"].toString().replace("{q}",QUrl::toPercentEncoding(term,{},".")).toUtf8(),QUrl::StrictMode);
            if(url.scheme()!="https"||!url.isValid()||!url.userInfo().isEmpty())continue;
            ++pending;
            requests.append(lib->fetch(url,4*1024*1024,[this,site,ticket](QByteArray data,QString error){
                if(ticket!=serial||lib->quitting||lib->draining)return;
                auto rows=error.isEmpty()?parseSearch(data,site,error):QVariantList{};
                if(error.isEmpty())++succeeded;
                if(raw.size()<1200)raw.append(rows.mid(0,1200-raw.size()));
                if(!--pending)finishSearch();
            }));
        }
    }
    if(!pending)done("没有启用可检索剧集的来源");else notify();
}

void Tracker::finishSearch(){
    if(!succeeded){done("来源暂不可用，请稍后重试");return;}
    const auto season=job["season"].toInt(),until=job["until"].toInt();
    auto have=occupied(job,true);
    if(automatic)for(const auto &v:job["queued"].toList())have.insert(v.toInt());
    QMap<int,QVariantMap> best;
    QSet<QString> seen;
    for(const auto &value:std::as_const(raw)){
        const auto row=value.toMap();
        const QString title=row["title"].toString(),src=row["source"].toString();
        static const QRegularExpression bonus(R"((?i)(?:^|[^a-z\d])(?:PV|CM|OVA|OAD|SP|OP|ED|NCOP|NCED|Trailer|Teaser|Interview|Special|Extras?)(?:\d+)?(?![a-z\d])|访谈|訪談|预告|予告|預告|宣传片|花絮|特典|特别篇|特別篇|剧场版|劇場版)");
        static const QRegularExpression multi(R"((?i)(?:\bS00E|\bE\d+\s*[-+~至]\s*(?:S\d+)?E?\d+|S\d+E\d+.*S\d+E\d+|第\d+\s*[-~至]\s*\d+[集话話]))");
        if(src.isEmpty()||title.isEmpty()||seen.contains(src)||bonus.match(title).hasMatch()||multi.match(title).hasMatch())continue;
        const QUrl url(src,QUrl::StrictMode);
        if(src.startsWith("magnet:?",Qt::CaseInsensitive)){
            if(src.size()>8192||download::identity(src).isEmpty())continue;
        }else if(!url.isValid()||url.scheme()!="https"||url.host().isEmpty()||!url.userInfo().isEmpty())continue;
        auto p=decode(title,row["author"].toString());
        p["providerId"]=row["providerId"];
        const int n=p["episode"].toInt();
        if(!p["year"].toString().isEmpty()&&!job["year"].toString().isEmpty()&&p["year"]!=job["year"])continue;
        if(!eligible(p)||p["season"].toInt()!=season||!sameTitle(job,p)||have.contains(n)
           ||(until&&n>until)||(automatic&&n<job["from"].toInt()))continue;
        int score=0;
        QStringList why,summary;
        for(QString k:{"team","quality","sub","codec"}){
            auto want=job[k].toString(),got=p[k].toString();
            if(!want.isEmpty()&&want.compare(got,Qt::CaseInsensitive)){score=-1;break;}
            if(got.isEmpty())continue;
            summary<<got;
            if(got==job["prefer_"+k].toString()){
                score+=k=="team"?80:k=="quality"?40:20;
                why<<(k=="team"?"同发布组":k=="quality"?"同画质":k=="sub"?"同字幕":"同编码");
            }
        }
        if(score<0)continue;
        seen.insert(src);
        auto seeds=qMax(0,row["seeds"].toInt());
        score+=qMin(15,seeds)+(url.scheme()=="magnet"?2:0);
        if(best.contains(n)&&best[n]["score"].toInt()>=score)continue;
        if(why.isEmpty())why<<"片名与季集匹配";
        if(seeds)why<<QString("%1 做种").arg(seeds);
        best[n]={{"episode",n},{"code",code(season,n)},{"title",title},{"summary",summary.join(" · ")},
                 {"source",src},{"why",why.join(" · ")},{"score",score}};
    }
    raw.clear();
    for(const auto &row:std::as_const(best))offers<<row;
    if(offers.isEmpty()){done("未找到符合条件且尚未入库或排队的单集");return;}
    if(!automatic){
        plan=job;
        done(QString("找到 %1 集，每集推荐一个版本。勾选后才会下载。").arg(offers.size()));
        return;
    }
    if(!allowed()||!saved(job["id"].toString())["enabled"].toBool()){cancel();notify();return;}
    QVariantList indexes;
    for(int i=0;i<qMin(4,int(offers.size()));++i)indexes<<i;
    enqueue(indexes);
}

void Tracker::queue(QVariantList indexes){
    if(working()||!panel||indexes.isEmpty()||plan.value("id")!=selected.value("id")||offers.isEmpty())return;
    if(lib->requireMediaRoot().isEmpty()||!panel||lib->quitting||lib->draining)return;
    job=plan;
    enqueue(indexes);
}

void Tracker::enqueue(QVariantList indexes){
    const int ticket=serial;
    reserved=occupied(job,true);
    QVariantList batch;
    for(const auto &v:indexes){
        bool ok=false;int i=v.toInt(&ok);
        if(!ok||i<0||i>=offers.size())continue;
        auto item=offers.at(i).toMap();
        int n=item["episode"].toInt();
        if(reserved.contains(n))continue;
        reserved.insert(n);batch<<item;
        if(batch.size()>=24)break;
    }
    if(batch.isEmpty()){done("所选集数已经入库或排队");return;}
    job["sending"]=true;
    pending=batch.size();added=errors=0;
    message="正在添加下载…";notify();
    auto complete=[this,ticket]{
        if(ticket!=serial||--pending)return;
        const auto have=occupied(job,true);
        offers.removeIf([&](const QVariant &v){return have.contains(v.toMap()["episode"].toInt());});
        done(QString("已加入 %1 集下载").arg(added)+(errors?QString("，%1 集未添加，请检查来源、重复任务或目录").arg(errors):""));
    };
    for(const auto &v:batch){
        if(ticket!=serial)return;
        auto item=v.toMap();auto src=item["source"].toString();
        if(src.startsWith("magnet:?",Qt::CaseInsensitive)){
            submit(item);complete();continue;
        }
        requests.append(lib->fetch(QUrl(src),16*1024*1024,[this,ticket,item,complete](QByteArray data,QString error){
            if(ticket!=serial)return;
            QTemporaryDir tmp;
            QFile file(tmp.filePath("track.torrent"));
            if(error.isEmpty()&&tmp.isValid()&&!download::torrentId(data).isEmpty()&&
               file.open(QIODevice::WriteOnly)&&file.write(data)==data.size()&&file.flush()){
                file.close();submit(item,file.fileName());
            }else ++errors;
            complete();
        }));
    }
}

QJsonArray Tracker::safeSelection(const QVariantList &files,int episode){
    QJsonArray selected;
    QString base;
    static const QRegularExpression ep(R"((?i)(?:S\d{1,2}E|第|(?:^|[ ._-])EP?)[ ._-]*(\d{1,4})(?!\d))");
    for(const auto &v:files){
        const auto entry=v.toList();
        QFileInfo info(entry.value(1).toString());
        if(entry.size()!=3||!videoExtensions.contains(info.suffix().toLower())||!extraVideoKind(info.filePath()).isEmpty())continue;
        if(!selected.isEmpty())return {};
        auto match=ep.match(info.completeBaseName());
        if(match.hasMatch()&&match.captured(1).toInt()!=episode)return {};
        selected.append(entry.first().toInt());base=info.completeBaseName();
    }
    if(selected.isEmpty())return {};
    static const QSet<QString> subs{"srt","ass","ssa","vtt","sup","idx","sub"};
    for(const auto &v:files){
        const auto entry=v.toList();
        QFileInfo info(entry.value(1).toString());
        if(entry.size()==3&&subs.contains(info.suffix().toLower())&&info.fileName().startsWith(base+".",Qt::CaseInsensitive))
            selected.append(entry.first().toInt());
    }
    return selected;
}

void Tracker::submit(QVariantMap item,QString torrentPath){
    auto id=job["id"].toString();
    const int n=item["episode"].toInt();
    if(lib->quitting||lib->draining||(automatic&&(!allowed()||!saved(id)["enabled"].toBool()))||
       occupied(job,true).contains(n)){++errors;return;}
    const auto old=lib->tasks.size();
    lib->addJob(torrentPath.isEmpty(),torrentPath.isEmpty()?item["source"].toString():torrentPath,
                item["title"].toString(),id+"/"+QString::number(n));
    if(lib->tasks.size()<=old){++errors;return;}
    ++added;
    if(!saved(id).isEmpty()){
        auto rule=saved(id);
        auto history=rule["queued"].toList();
        if(!history.contains(n))history.append(n);rule["queued"]=history;store(rule);
    }
}

void Tracker::done(QString note){
    if(automatic){
        auto rule=saved(job["id"].toString());
        if(!rule.isEmpty()){
            rule["status"]=note;
            rule["next"]=QDateTime::currentSecsSinceEpoch()+3600;
            store(rule);
            if(added)emit lib->toast(rule["title"].toString()+" · "+note,true);
        }
        offers.clear();
    }
    message=note;
    pending=0;automatic=false;job.clear();raw.clear();requests.clear();notify();
}
