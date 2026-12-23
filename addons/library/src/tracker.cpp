#include "tracker.h"
#include "version_policy.h"
#include <QStorageInfo>
#include <QDir>
#include "library.h"
#include "titles.h"
#include "download_source.h"
#include "extras.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMessageBox>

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
QVariantMap Tracker::decode(QString name,QString author,QString category)const{
    if(!parse.isCallable())return {};
    auto o=engine.newObject();o.setProperty("title",name.left(512));o.setProperty("author",author);
    if(!category.isEmpty())o.setProperty("category",category);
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
        QStringList undoable,resumeOffers;
        auto timeline=rule["timeline"].toMap();
        for(auto it=timeline.cbegin();it!=timeline.cend();++it){
            auto t=it->toMap();
            if(!t["switched"].toBool()||t["cleaning"].toBool()||t["recycled"].toBool())continue;
            undoable<<it.key();
            if(t["resumeOffered"].toBool()&&!lib->prefs.contains("items/"+t["newId"].toString()+"/position")&&
               lib->prefs.value("items/"+t["oldId"].toString()+"/position").toDouble()>0)resumeOffers<<it.key();
        }
        rule["undoable"]=undoable;
        rule["resumeOffers"]=resumeOffers;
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
        QMap<QString,QMap<int,QSet<QString>>> samples;
        for(const auto &field:VersionPolicy::fields)
            selected["global_"+field]=lib->prefs.value("tracking/default/"+field);
        for(const auto &item:std::as_const(lib->library)){
            const auto r=lib->decorate(item.toMap());
            auto c=r["ep"].toString();
            if(r["groupId"]!=group||r.contains("extraKind")||r["omitted"].toBool()||c.mid(1).section("E",0,0).toInt()!=season)continue;
            last=qMax(last,c.section('E',1).toInt());
            if(r["downloadSource"].toBool()||r["temporaryVersion"].toBool())continue;
            const auto tag=decode(QFileInfo(r["path"].toString()).fileName());
            for(QString k:{"team","quality","sub","codec"}){
                auto val=tag[k].toString();
                if(!val.isEmpty()&&!val.endsWith("未知")&&val!="其他发布")samples[k][c.section('E',1).toInt()].insert(val);
            }
        }
        for(auto k:samples.keys())for(const auto &values:samples[k])if(values.size()==1)++scores[k][*values.cbegin()];
        for(const auto &k:scores.keys()){
            int best=0;for(const auto &value:scores[k].keys())if(scores[k][value]>best){
                best=scores[k][value];selected["prefer_"+k]=value;
            }
        }
        for(const auto &k:scores.keys()){
            auto val=selected["prefer_"+k].toString();
            if(scores[k][val]>=3&&scores[k][val]*4>=samples[k].size()*3)selected["stable_"+k]=val;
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
    rule["strategy"]=qBound(0,opts.value("strategy",0).toInt(),2);
    rule["hours"]=qBound(0,opts.value("hours",12).toInt(),720);
    for(auto flag:{"only","weekly","trash","checkExisting"})rule[flag]=opts[flag].toBool();
    for(const auto &k:VersionPolicy::fields){
        rule["target_"+k]=opts["target_"+k].toString().simplified().left(55);
        rule["global_"+k]=lib->prefs.value("tracking/default/"+k);
    }
    rule["teamAliases"]=opts["teamAliases"].toString().left(240).split(QRegularExpression("[,， ]+"),Qt::SkipEmptyParts);
    rule["locks"]=opts["locks"].toString().left(512).split(QRegularExpression("[,， ]+"),Qt::SkipEmptyParts);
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
    if(opts["asDefault"].toBool())for(auto k:VersionPolicy::fields)lib->prefs.setValue("tracking/default/"+k,rule["target_"+k]);
    rule.remove("checkExisting");
    const auto previous=saved(rule["id"].toString());
    const bool alreadyOn=previous["enabled"].toBool();
    const bool start=alreadyOn||opts.value("startTracking").toBool();
    rule["enabled"]=start;
    rule["next"]=alreadyOn?previous["next"].toLongLong():qint64(0);
    rule["nextWeekly"]=alreadyOn&&previous["weekly"]==rule["weekly"]?previous["nextWeekly"].toLongLong():qint64(0);
    rule["status"]=alreadyOn?previous["status"].toString():QString(start?"等待自动检查":"已暂停");
    store(rule);offers.clear();
    message=alreadyOn?"条件已保存，下次定时检查时生效":start?"自动下载已开启，每 60 分钟检查一次。仅下载符合条件的新集。":"已保存条件，自动下载保持暂停";
    notify();
    if(start&&!alreadyOn&&timer.isActive())QTimer::singleShot(100,this,&Tracker::poll);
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
    lib->offerUndo("已删除追番规则",[this,key,original]{
        if(lib->prefs.contains(prefix+key))return false;
        store(original);notify();return true;
    });
    lib->prefs.remove(prefix+key);lib->prefs.sync();
    if(selected["id"]==key){selected.clear();offers.clear();}
    message="已删除追番规则，下载任务和文件均保留";notify();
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
    if(working()||!allowed()||panel||lib->refreshAvailability()||!lib->offlineRoots.isEmpty())return;
    reconcile();
    const auto now=QDateTime::currentSecsSinceEpoch();
    for(const auto &key:keys()){
        auto rule=saved(key);
        if(!rule["enabled"].toBool()||rule["next"].toLongLong()>now)continue;
        for(const auto &field:VersionPolicy::fields)
            rule["global_"+field]=lib->prefs.value("tracking/default/"+field);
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
    const auto now=QDateTime::currentSecsSinceEpoch();
    const int strategy=job["strategy"].toInt();
    const bool history=job["checkExisting"].toBool()||(automatic&&job["weekly"].toBool()&&job["nextWeekly"].toLongLong()<=now);
    auto timeline=job["timeline"].toMap();
    QSet<int> previews;
    const auto locked=job["locks"].toStringList();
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
        auto identity=download::identity(src);
        if(identity.isEmpty())identity=pathKey(src);
        if(seen.contains(identity)||job["ignored"].toStringList().contains(identity))continue;
        auto p=decode(title,strategy?QString():row["author"].toString());
        p["providerId"]=row["providerId"];
        const int n=p["episode"].toInt();
        if(!p["year"].toString().isEmpty()&&!job["year"].toString().isEmpty()&&p["year"]!=job["year"])continue;
        const auto number=QString::number(n);
        if(!eligible(p)||p["season"].toInt()!=season||!sameTitle(job,p)||locked.contains(number)||
           (until&&n>until)||!VersionPolicy::matches(job,p,true))continue;
        const bool replace=have.contains(n);
        auto record=timeline[number].toMap();
        QVariantMap old;
        if(replace){
            if(!strategy||record["finished"].toBool()||record["pending"].toBool()||!VersionPolicy::matches(job,p,false))continue;
            if(!history&&(!record["early"].toBool()||record["next"].toLongLong()>now||!VersionPolicy::interval(record["first"].toLongLong(),now)))continue;
            old=currentFile(job,n);
            if(old.isEmpty()||VersionPolicy::matches(job,decode(QFileInfo(old["path"].toString()).fileName()),false))continue;
            if(automatic){
                if(lib->state("busy").toBool()||!lib->workers.isEmpty())continue;
                if(!record["early"].toBool()||download::identity(src).isEmpty()||
                   p["team"].toString().isEmpty()||p["team"]=="其他发布"||
                   (!row["author"].toString().isEmpty()&&row["author"]!=p["team"])){
                    previews.insert(n);continue;
                }
            }
        }else if((automatic&&n<job["from"].toInt())||job["checkExisting"].toBool())continue;
        const bool preferred=strategy&&VersionPolicy::matches(job,p,false);
        if(strategy&&!record.contains("first")){
            record["first"]=now;timeline[number]=record;
        }
        if(automatic&&!VersionPolicy::mayFetch(strategy,preferred,job["only"].toBool(),job["hours"].toInt(),
                                             record["first"].toLongLong(),now))continue;
        int score=0;
        QStringList why,summary;
        for(QString k:{"team","quality","sub","codec"}){
            auto got=p[k].toString();
            if(strategy&&got==VersionPolicy::target(job,k))score+=k=="sub"?800:k=="team"?400:k=="quality"?200:100;
            if(got.isEmpty())continue;
            summary<<got;
            if(got==job["prefer_"+k].toString()){
                score+=k=="team"?80:k=="quality"?40:20;
                why<<(k=="team"?"同发布组":k=="quality"?"同画质":k=="sub"?"同字幕":"同编码");
            }
        }
        if(score<0)continue;
        if(preferred){score+=5000;why<<"符合首选";}
        seen.insert(identity);
        auto seeds=qMax(0,row["seeds"].toInt());
        score+=qMin(15,seeds)+(url.scheme()=="magnet"?2:0);
        if(best.contains(n)&&best[n]["score"].toInt()>=score)continue;
        if(why.isEmpty())why<<"片名与季集匹配";
        if(seeds)why<<QString("%1 做种").arg(seeds);
        auto size=row["size"].toString();
        if(replace){
            why.prepend("当前 "+QFileInfo(old["path"].toString()).fileName()+" → 首选 · 保留旧件");
            const auto bytes=old["bytes"].toLongLong();
            if(bytes>0)why<<QString("旧件 %1，回收站仍占空间").arg(QLocale().formattedDataSize(bytes));
        }
        best[n]={{"replace",replace},{"before",old},{"preferred",preferred},{"identity",identity},{"size",size},
                 {"episode",n},{"code",code(season,n)},{"title",title},{"summary",summary.join(" · ")},
                 {"source",src},{"why",why.join(" · ")},{"score",score}};
    }
    raw.clear();
    if(strategy){
        for(auto key:timeline.keys()){
            auto t=timeline[key].toMap();
            if(t["early"].toBool()&&!t["finished"].toBool()&&t["next"].toLongLong()<=now){
                t["next"]=now+VersionPolicy::interval(t["first"].toLongLong(),now);timeline[key]=t;
            }
        }
        job["timeline"]=timeline;
        if(automatic){
            auto rule=saved(job["id"].toString());rule["timeline"]=timeline;
            if(history)rule["nextWeekly"]=now+7*86400;
            store(rule);
        }
    }
    for(bool replacement:{false,true})for(const auto &row:std::as_const(best))
        if(row["replace"].toBool()==replacement)offers<<row;
    if(!previews.isEmpty())job["reviewCount"]=previews.size();
    if(offers.isEmpty()){done("未找到符合条件且尚未入库或排队的单集");return;}
    if(!automatic){
        plan=job;
        done(QString("找到 %1 集，每集推荐一个版本。勾选后才会下载。").arg(offers.size()));
        return;
    }
    if(!allowed()||!lib->offlineRoots.isEmpty()||lib->refreshAvailability()||!saved(job["id"].toString())["enabled"].toBool()){cancel();notify();return;}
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
        if(reserved.contains(n)&&!item["replace"].toBool())continue;
        if(item["replace"].toBool()&&currentFile(job,n)!=item["before"].toMap())continue;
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
    const bool swap=item["replace"].toBool();
    const auto number=QString::number(n);
    if(lib->quitting||lib->draining||(automatic&&(!allowed()||!saved(id)["enabled"].toBool()))||
       (!swap&&occupied(job,true).contains(n))){++errors;return;}
    if(swap){
        const auto rule=saved(id);
        if(rule["locks"].toStringList().contains(number)||rule["ignored"].toStringList().contains(item["identity"].toString())||
           rule["timeline"].toMap()[number].toMap()["pending"].toBool()){++errors;return;}
        auto current=currentFile(job,n);
        if(current.isEmpty()||current!=item["before"].toMap()||!item["preferred"].toBool()||
           lib->fileInUse(current["path"].toString())||lib->state("busy").toBool()||
           !lib->installed("organize")||!lib->prefs.value("sort/auto",true).toBool()||lib->prefs.value("sort/mode")=="index"||
           !saved(id)["enabled"].toBool()||saved(id)["strategy"]!=job["strategy"]){++errors;return;}
        const auto available=QStorageInfo(lib->prefs.value("sort/default").toString()).bytesAvailable();
        auto reserve=lib->prefs.value("sort/reserve",0).toLongLong()*1024*1024*1024;
        if(available<reserve+2*current["bytes"].toLongLong()){++errors;return;}
    }
    const auto old=lib->tasks.size();
    lib->addJob(torrentPath.isEmpty(),torrentPath.isEmpty()?item["source"].toString():torrentPath,
                item["title"].toString(),id+"/"+number+(swap?"/upgrade":""));
    if(lib->tasks.size()<=old){++errors;return;}
    ++added;
    if(!saved(id).isEmpty()){
        auto rule=saved(id);
        if(job["strategy"].toInt()){
            auto timeline=rule["timeline"].toMap();
            auto t=timeline[number].toMap();
            if(!t.contains("first"))t["first"]=QDateTime::currentSecsSinceEpoch();
            if(swap){
                auto prior=item["before"].toMap();
                t["pending"]=true;t["oldId"]=prior["ident"];t["sample"]=prior["sample"];
                t["modified"]=prior["modified"];t["oldPath"]=prior["path"];
            }else{
                t["early"]=!item["preferred"].toBool();t["finished"]=item["preferred"].toBool();
                t["next"]=QDateTime::currentSecsSinceEpoch()+3600;
            }
            timeline[number]=t;rule["timeline"]=timeline;
        }
        auto history=rule["queued"].toList();
        if(!history.contains(n))history.append(n);rule["queued"]=history;store(rule);
    }
}

void Tracker::done(QString note){
    if(automatic){
        auto rule=saved(job["id"].toString());
        if(!rule.isEmpty()){
            if(job["reviewCount"].toInt())note+=QString(" · %1 集待确认，请用「检查已有版本」查看").arg(job["reviewCount"].toInt());
            rule["status"]=note;
            rule["failures"]=succeeded?0:qMin(4,rule["failures"].toInt()+1);
            rule["next"]=QDateTime::currentSecsSinceEpoch()+3600*(1<<rule["failures"].toInt());
            store(rule);
            if(added)emit lib->toast(rule["title"].toString()+" · "+note,true);
        }
        offers.clear();
    }
    message=note;
    pending=0;automatic=false;job.clear();raw.clear();requests.clear();notify();
}

QVariantMap Tracker::currentFile(const QVariantMap &rule,int episode)const{
    QVariantMap result;
    const auto ep=code(rule["season"].toInt(),episode);
    for(auto v:std::as_const(lib->library)){
        auto r=lib->decorate(v.toMap());
        if(!VersionPolicy::regular(r)||r["ep"]!=ep||r["groupId"]!=rule["group"])continue;
        if(!result.isEmpty()||lib->prefs.value("items/"+r["ident"].toString()+"/hidden").toBool())return {};
        result=r;
    }
    return result;
}
void Tracker::batchCheck(){
    if(working())return;
    for(auto key:keys()){
        auto rule=saved(key);
        if(!rule["enabled"].toBool()||!rule["weekly"].toBool())continue;
        rule["nextWeekly"]=0;rule["next"]=0;store(rule);
    }
    message="仅已勾选每周检查的季将在关闭面板后分批检查";notify();
}
void Tracker::ignore(int index){
    if(working()||index<0||index>=offers.size())return;
    auto rule=saved(selected["id"].toString());
    if(rule.isEmpty())return;
    auto ignored=rule["ignored"].toStringList();
    ignored<<offers.takeAt(index).toMap()["identity"].toString();
    rule["ignored"]=ignored;store(rule);notify();
}
void Tracker::confirmResume(QString key,int n){
    auto rule=saved(key);
    auto timeline=rule["timeline"].toMap();
    const auto number=QString::number(n);
    auto t=timeline[number].toMap();
    const auto from=t["oldId"].toString(),to=t["newId"].toString();
    const auto old=t["oldPath"].toString(),path=t["newPath"].toString();
    const auto source="items/"+from+"/position",target="items/"+to+"/position";
    const auto pos=lib->prefs.value(source).toDouble();
    auto valid=[&](bool confirmed){
        if(!panel||selected["id"]!=key||saved(key)!=rule||working()||lib->state("busy").toBool()||
           !t["switched"].toBool()||!t["resumeOffered"].toBool()||t["retire"].toBool()||
           t["cleaning"].toBool()||t["recycled"].toBool()||from==to||rule["locks"].toStringList().contains(number)||
           lib->prefs.value(source).toDouble()!=pos||lib->prefs.value("preferred/"+to)!=t["newSample"]||
           lib->fileInUse(old)||lib->fileInUse(path))return false;
        QVariantMap a,b;
        for(const auto &v:std::as_const(lib->library)){
            auto r=v.toMap();
            if(r["path"]==old)a=lib->decorate(r);
            if(r["path"]==path)b=lib->decorate(r);
        }
        return a["ident"]==t["oldId"]&&b["ident"]==t["newId"]&&a["sample"]==t["sample"]&&b["sample"]==t["newSample"]&&
               a["modified"]==t["modified"]&&b["modified"]==t["newModified"]&&a["groupId"]==rule["group"]&&
               a["ep"]==code(rule["season"].toInt(),n)&&QFileInfo(old).isFile()&&QFileInfo(path).isFile()&&
               fileStamp(old).modified==a["modified"].toLongLong()&&fileStamp(path).modified==b["modified"].toLongLong()&&
               VersionPolicy::canCopyResume(a,b,pos,lib->prefs.contains(target),confirmed);
    };
    auto stale=[&]{message="版本信息或进度变化、文件正使用或已锁定，未复制断点";notify();};
    if(!valid(true)){stale();return;}
    QMessageBox box;
    box.setWindowTitle("核对换版断点");
    box.setTextFormat(Qt::PlainText);
    box.setText(QString("旧版  %1\n新版  %2\n\n请确认两版的片头、剪辑与时间轴一致。复制第 %3 集 %4 秒处的断点到新版？旧件及原进度均保留。")
        .arg(QFileInfo(old).fileName(),QFileInfo(path).fileName(),number,QString::number(qint64(pos))));
    box.setStandardButtons(QMessageBox::Yes|QMessageBox::No);box.setDefaultButton(QMessageBox::No);
    if(box.exec()!=QMessageBox::Yes)return;
    if(!valid(true)){stale();return;}
    lib->prefs.setValue(target,pos);
    lib->prefs.setValue("resumeTarget/"+from,QVariantMap{{"sample",t["sample"]},{"to",to},{"newSample",t["newSample"]},{"position",pos}});
    t["resumeOffered"]=false;timeline[number]=t;rule["timeline"]=timeline;store(rule);
    message="已复制断点，旧件和原进度均保留";lib->render();notify();
}
void Tracker::undoVersion(QString key,int n){
    auto rule=saved(key);auto all=rule["timeline"].toMap();
    auto t=all[QString::number(n)].toMap();
    const auto old=t["oldPath"].toString();
    if(!t["switched"].toBool()||lib->fileInUse(old)||!QFileInfo(old).isFile()||t["cleaning"].toBool())return;
    const auto retired="retired/"+t["oldId"].toString();
    bool original=false;
    for(const auto &value:std::as_const(lib->library)){
        auto r=value.toMap();
        if(r["ident"]==t["oldId"]&&r["path"]==old&&r["sample"]==t["sample"]){original=true;break;}
    }
    if(t["recycled"].toBool()||fileStamp(old).modified!=t["modified"].toLongLong()||
       lib->prefs.value("preferred/"+t["newId"].toString())!=t["newSample"]||
       (lib->prefs.contains(retired)?lib->prefs.value(retired)!=t["sample"]:(!original||t["retire"].toBool()))){
        message="文件或版本状态已变化，无法撤销换版";notify();return;
    }
    for(const auto id:lib->tasks.keys()){
        if(lib->tasks[id]["episodeKey"]==key+"/"+QString::number(n)){
            lib->tasks[id].remove("replaced");lib->saveJob(id);break;
        }
    }
    lib->prefs.remove("preferred/"+t["newId"].toString());
    lib->prefs.remove("resumeTarget/"+t["oldId"].toString());
    lib->prefs.setValue("preferred/"+t["oldId"].toString(),t["sample"]);
    lib->prefs.remove("retired/"+t["oldId"].toString());
    t["switched"]=false;t["finished"]=true;
    all[QString::number(n)]=t;rule["timeline"]=all;store(rule);
    message="已恢复旧版本，保留两份文件";lib->render();emit lib->downloadsChanged();notify();
}
// A completed torrent is only a candidate. Wait for the organizer's exact
// source-to-target mapping and a fresh, probed scan before changing defaults.
void Tracker::reconcile(){
    if(!allowed()||!lib->offlineRoots.isEmpty()||lib->state("busy").toBool()||!scanned)return;
    auto now=QDateTime::currentSecsSinceEpoch();
    QHash<QString,QVariantMap> byPath;
    for(auto v:std::as_const(lib->library)){
        auto r=v.toMap();byPath[r["path"].toString()]=r;
    }
    for(const auto &key:keys()){
        auto rule=saved(key);
        if(!rule["enabled"].toBool()||!rule["strategy"].toInt())continue;
        for(const auto &field:VersionPolicy::fields)
            rule["global_"+field]=lib->prefs.value("tracking/default/"+field);
        auto all=rule["timeline"].toMap();
        for(auto number:all.keys()){
            auto t=all[number].toMap();
            if(rule["locks"].toStringList().contains(number)||(!t["pending"].toBool()&&!t["switched"].toBool()))continue;
            const auto base=key+"/"+number;
            int first=0,upgrade=0;
            for(auto it=lib->tasks.cbegin();it!=lib->tasks.cend();++it){
                if(it.value()["episodeKey"]==base)first=it.key();
                if(it.value()["episodeKey"]==base+"/upgrade")upgrade=it.key();
            }
            const auto old=t["oldPath"].toString();
            auto next=lib->tasks.value(upgrade);
            auto videos=next["videoPaths"].toObject();
            if(!upgrade||!next["complete"].toBool()||!next["organized"].toBool()||videos.size()!=1||
               next["manualFiles"].toBool()||lib->workers.contains(upgrade)||lib->workers.contains(first))continue;
            auto path=videos.constBegin().value().toString();
            if(path.isEmpty()||old==path||!byPath.contains(old)||!byPath.contains(path)||lib->fileInUse(path)||lib->fileInUse(old))continue;
            const auto a=lib->decorate(byPath[old]),b=lib->decorate(byPath[path]);
            const auto tag=decode(QFileInfo(path).fileName());
            auto requirement=rule["sub"].toString();
            if(requirement.isEmpty())requirement=VersionPolicy::target(rule,"sub");
            const auto oldId=a["ident"].toString(),newId=b["ident"].toString();
            if(a["ident"]!=t["oldId"]||a["modified"]!=t["modified"]||a["sample"]!=t["sample"]||
               a["groupId"]!=rule["group"]||a["ep"]!=code(rule["season"].toInt(),number.toInt())||
               !VersionPolicy::matches(rule,tag,true)||!VersionPolicy::matches(rule,tag,false)||
               !VersionPolicy::comparable(a,b,requirement)||!relatedFiles(old).isEmpty()||
               lib->prefs.value("items/"+oldId+"/hidden").toBool()||lib->prefs.value("items/"+newId+"/hidden").toBool()){
                if(t["pending"].toBool()&&!t["review"].toBool()){
                    t["review"]=true;all[number]=t;rule["timeline"]=all;
                    rule["status"]="版本、时长、音轨或字幕无法核实，保留旧版待确认";store(rule);
                }
                continue;
            }
            const auto stamp=fileStamp(old),fresh=fileStamp(path);
            if(!stamp.links||!fresh.links||stamp.modified!=a["modified"].toLongLong()||fresh.modified!=b["modified"].toLongLong())continue;
            const auto source=lib->tasks.value(first);
            const auto originals=source["videoPaths"].toObject();
            auto single=[&](int task,const QString &file,const FileStamp &stamp){
                auto job=lib->tasks.value(task);
                const auto files=QJsonDocument::fromJson(download::readFile(lib->home+"/tasks/"+QString::number(task)+"/payload.json",32*1024*1024)).array();
                if(files.size()!=1||job["filePairs"].toObject().size()!=1||job["owner"].toString().isEmpty()||
                   !job["organized"].toBool()||job["manualFiles"].toBool()||job["selected"].toArray().size()!=1)return false;
                bool unknown=false;
                const auto cache=lib->pairedCache(file,&unknown);
                const auto entry=files.first().toArray();
                return !unknown&&!cache.isEmpty()&&job["filePairs"].toObject().contains(cache)&&entry.size()==3&&
                    entry.at(0)==job["selected"].toArray().first()&&entry.at(2).toInteger(-1)==stamp.bytes&&
                    cache==job["path"].toString()+"/"+QDir::fromNativeSeparators(entry.at(1).toString())&&
                    stamp.links==2&&fileStamp(cache)==stamp;
            };
            if(!single(upgrade,path,fresh)||!relatedFiles(path).isEmpty()){
                if(!t["review"].toBool()){
                    t["review"]=true;all[number]=t;rule["timeline"]=all;
                    rule["status"]="新版为独立副本、包含附属文件或归属待确认，保留原版";store(rule);
                }
                continue;
            }
            const bool owned=first&&single(first,old,stamp)&&t["early"].toBool()&&source["complete"].toBool()&&source["staged"].toBool()&&
                !source["manualFiles"].toBool()&&originals.size()==1&&originals.constBegin().value().toString()==old&&
                !source["owner"].toString().isEmpty()&&source["selected"].toArray().size()==1;
            if(!owned||source["seed"].toBool()||next["seed"].toBool()){
                if(!t["review"].toBool()){
                    t["review"]=true;all[number]=t;rule["timeline"]=all;
                    rule["status"]="新版本已入库，旧件归属不满足自动切换条件，请人工核对";store(rule);
                }
                continue;
            }
            if(t["pending"].toBool()){
                t["pending"]=false;t["finished"]=true;t["switched"]=true;t["newId"]=b["ident"];
                t["switchedAt"]=now;t["newSample"]=b["sample"];t["newModified"]=b["modified"];
                const auto priorPosition=lib->prefs.value("items/"+oldId+"/position").toDouble();
                t["newPath"]=path;
                t["resumeOffered"]=priorPosition>0&&!lib->prefs.contains("items/"+newId+"/position")&&!lib->prefs.contains("items/"+newId+"/played");
                t["retire"]=owned&&rule["trash"].toBool()&&priorPosition<=0;
                t["review"]=false;
                rule["status"]=QString("第 %1 集已换版 · 旧件 %2 · ").arg(number,QLocale().formattedDataSize(stamp.bytes))+
                    (t["retire"].toBool()?"保留 7 天后送回收站":"保留原件，可撤销");
                all[number]=t;rule["timeline"]=all;store(rule);
                if(lib->prefs.status()!=QSettings::NoError)return;
                for(auto field:{"favorite","seen","later","played"}){
                    auto from="items/"+oldId+"/"+field,to="items/"+newId+"/"+field;
                    if(lib->prefs.contains(from)&&!lib->prefs.contains(to))lib->prefs.setValue(to,lib->prefs.value(from));
                }
                lib->prefs.setValue("preferred/"+newId,b["sample"]);
                if(owned&&priorPosition<=0){
                    lib->prefs.setValue("retired/"+oldId,a["sample"]);
                    lib->tasks[first]["replaced"]=true;lib->saveJob(first);
                }
                lib->prefs.sync();lib->render();emit lib->downloadsChanged();notify();
                continue;
            }
            if(lib->prefs.value("items/"+oldId+"/position").toDouble()>0&&a["sample"]!=b["sample"])continue;
            if(!owned||!t["retire"].toBool()||!rule["trash"].toBool()||t["cleaning"].toBool()||
               now-t["switchedAt"].toLongLong()<604800||b["sample"]!=t["newSample"]||b["modified"]!=t["newModified"]||
               lib->prefs.value("preferred/"+newId)!=b["sample"]||lib->prefs.value("retired/"+oldId)!=a["sample"])continue;
            bool unknown=false;
            const auto cache=lib->pairedCache(old,&unknown);
            if(unknown||cache.isEmpty()||cache!=originals.constBegin().key()||stamp.links!=2||fileStamp(cache)!=stamp||
               !relatedFiles(cache).isEmpty()||lib->fileInUse(cache)||!lib->cleaning.isEmpty()||lib->removals.contains(first))continue;
            // Durable intent first. Interrupted cleanup always requires manual review.
            t["cleaning"]=true;all[number]=t;rule["timeline"]=all;store(rule);
            if(lib->prefs.status()!=QSettings::NoError)return;
            if(fileStamp(old)==stamp&&fileStamp(cache)==stamp&&QFile::moveToTrash(cache)&&
               fileStamp(old).inode==stamp.inode&&fileStamp(old).modified==stamp.modified&&QFile::moveToTrash(old)){
                t["cleaning"]=false;t["retire"]=false;t["recycled"]=true;all[number]=t;rule["timeline"]=all;
                rule["status"]="旧件已送回收站，预计可回收 "+QLocale().formattedDataSize(stamp.bytes)+"，实际释放量以清空后为准";
            }else rule["status"]="旧件清理中断，请人工检查回收站与文件";
            store(rule);lib->scan();notify();return;
        }
    }
}
