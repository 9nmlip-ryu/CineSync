#include "diary.h"
#include "library.h"
#include "season.h"
#include "titles.h"
#include "tracker.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>
#include <QRegularExpression>

namespace {
const QString planPrefix="diary/plan/";
const QString wantedKey="diary/wanted";
const QString startPrefix="diary/start/";
const QString logPrefix="diary/log/",airPrefix="diary/air/",matchPrefix="diary/match/";
constexpr qint64 freshFor=6*3600,missRetry=24*3600;
const QString bangumi="https://api.bgm.tv",anilist="https://graphql.anilist.co",cinemeta="https://v3-cinemeta.strem.io";
const QString weekdays=QStringLiteral("一二三四五六日");

// "S01E07" -> {1,7}
QPair<int,int> episodeOf(const QString &code){
    if(!code.startsWith('S')||!code.contains('E'))return {0,0};
    return {code.mid(1).section('E',0,0).toInt(),code.section('E',1).toInt()};
}
QString clock(int seconds){
    return QString("%1:%2:%3").arg(seconds/3600,2,10,QChar('0')).arg(seconds/60%60,2,10,QChar('0')).arg(seconds%60,2,10,QChar('0'));
}
QString episodeName(int season,int n){
    if(n<=0)return {};
    return season>1?QString(" 第 %1 季 第 %2 集").arg(season).arg(n):QString(" 第 %1 集").arg(n);
}
QString shortCode(int season,int n){
    if(n<=0)return {};
    return season>1?QString(" S%1E%2").arg(season).arg(n,2,10,QChar('0')):QString(" E%1").arg(n,2,10,QChar('0'));
}
// Episode number in a web entry's label ("12", "E12", "第12集"), 0 if unknown.
int webEpisode(const QString &label){
    static const QRegularExpression digits(R"((\d{1,4})\s*(?:[话話集回期])?\s*$)");
    const auto m=digits.match(label.normalized(QString::NormalizationForm_KC).simplified());
    return m.hasMatch()?m.captured(1).toInt():0;
}
// The work a subject belongs to, as the library names it. Nothing for a wanted one.
QString groupOf(const QVariantMap &subject){
    if(subject.contains("wanted"))return {};
    if(const int web=subject["web"].toInt())return "web/"+QString::number(-web);
    return subject["key"].toString().section('#',0,-2);
}
bool networkAllowed(){return !QCoreApplication::instance()->property("offlineArtwork").toBool();}
}

Diary::Diary(Library *owner):QObject(owner),lib(owner),shows(new Season(owner,this)){
    step.setSingleShot(true);
    connect(&step,&QTimer::timeout,this,&Diary::next);
    connect(&timer,&QTimer::timeout,this,[this]{refresh(false);});
    // Library rescans and tracking rule changes alter what the month shows.
    settle.setSingleShot(true);
    connect(&settle,&QTimer::timeout,this,&Diary::bump);
    connect(lib,&Library::updated,&settle,[this]{settle.start(300);});
    connect(lib->tracker,&Tracker::changed,&settle,[this]{settle.start(300);});
    connect(lib,&Library::statesChanged,this,[this]{bump();if(online)refresh(false);});
}
void Diary::start(){
    online=true;
    timer.start(3*3600*1000);
    QTimer::singleShot(40000,this,[this]{refresh(false);});
}
QObject *Diary::season()const{return shows;}
void Diary::stop(){online=false;timer.stop();step.stop();queue.clear();}
QString Diary::hash(const QString &key){
    return QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha1).toHex().left(24));
}
QString Diary::catalogueOf(const QString &group)const{
    for(int season=1;season<=3;++season)
        if(const auto id=lib->prefs.value(matchPrefix+hash(group+"#"+QString::number(season))).toMap()["id"].toString();!id.isEmpty())return id;
    return {};
}
QVariantMap Diary::air(const QString &key)const{return lib->prefs.value(airPrefix+hash(key)).toMap();}

void Diary::record(const QVariantMap &row,double position,double duration,bool done){
    const auto markSeen=[&]{if(done){
        const QString key="items/"+row["ident"].toString()+"/seen";
        if(!lib->prefs.value(key).toBool()){lib->prefs.setValue(key,true);invalidateIndex();}
    }};
    if(row.contains("extraKind")||(position<60&&!done)){markSeen();return;}
    const auto now=QDateTime::currentDateTime();
    const auto key=logPrefix+now.toString("yyyy-MM");
    auto list=lib->prefs.value(key).toList();
    const int day=now.date().day(),id=row["ident"].toInt();
    bool added=true,flipped=false;
    for(auto &v:list){
        auto e=v.toMap();
        if(e["day"].toInt()!=day||e["id"].toInt()!=id)continue;
        if(e["manualDone"].toBool())done=e["done"].toBool();
        added=false;flipped=done&&!e["done"].toBool();
        e["pos"]=int(position);e["dur"]=int(duration);e["done"]=e["done"].toBool()||done;e["at"]=now.toSecsSinceEpoch();
        v=e;break;
    }
    if(added){
        if(list.size()>=3000){markSeen();return;}
        auto names=row["aliases"].toStringList().mid(0,6);names.prepend(row["work"].toString());
        list<<QVariantMap{{"day",day},{"id",id},{"work",row["displayTitle"]},{"group",row["groupId"]},{"ep",row["ep"]},
            {"providerId",row["autoId"]},{"anime",row["category"]=="动画"},{"names",names},
            {"pos",int(position)},{"dur",int(duration)},{"done",done},{"at",now.toSecsSinceEpoch()},{"with",companions()}};
    }
    lib->prefs.setValue(key,list);
    if(progressReady&&duration>0)progressCache[QString::number(id)]=qBound(0.,position/duration,1.);
    markSeen();
    // Progress shown on the home page moves at most once a minute.
    if(added||flipped||now.toSecsSinceEpoch()-lastBump>=60)bump();
}
void Diary::clearLog(){
    removals.clear();progressReady=false;progressCache.clear();
    lib->prefs.remove("diary/webDone");
    lib->prefs.remove("webBackup1/diary");
    lib->prefs.beginGroup("diary/log");
    const auto months=lib->prefs.childKeys();
    lib->prefs.endGroup();
    for(const auto &m:months)lib->prefs.remove(logPrefix+m);
    bump();
}

bool Diary::finished(double position,double duration,double runtime,bool web){
    if(duration<=60||position<=0)return false;
    // Page players often append unrelated clips; the online runtime caps the length.
    double length=duration;
    if(runtime>60&&duration>runtime*1.03)length=runtime;
    if(web)return false;
    return length-position<=qMin(600.,length*.15);
}
bool Diary::opened(const QVariantMap &row){
    const auto [season,n]=episodeOf(row["ep"].toString());
    if(n<=1||row.contains("extraKind"))return false;
    const auto today=QDate::currentDate();
    // A fresh library has no episode to auto-complete.
    if(!lib->prefs.contains(logPrefix+today.toString("yyyy-MM"))&&
       !lib->prefs.contains(logPrefix+today.addMonths(-1).toString("yyyy-MM")))return false;
    int previous=0;
    for(const auto &v:std::as_const(lib->library)){
        const auto r=v.toMap();
        if(r["ep"].toString().isEmpty())continue;
        const auto d=lib->decorate(r);
        if(d["groupId"]==row["groupId"]&&episodeOf(d["ep"].toString())==qMakePair(season,n-1)&&!d.contains("extraKind")){previous=d["ident"].toInt();break;}
    }
    if(!previous||lib->prefs.value("items/"+QString::number(previous)+"/seen").toBool())return false;
    for(int back=0;back<2;++back){
        const auto key=logPrefix+today.addMonths(-back).toString("yyyy-MM");
        auto list=lib->prefs.value(key).toList();
        for(int i=list.size()-1;i>=0;--i){
            auto e=list[i].toMap();
            if(e["id"].toInt()!=previous)continue;
            if(e["manualDone"].toBool()||e["done"].toBool()||e["dur"].toInt()<=0||e["pos"].toDouble()<e["dur"].toDouble()*.7)return false;
            e["done"]=true;list[i]=e;
            lib->prefs.setValue(key,list);
            lib->prefs.setValue("items/"+QString::number(previous)+"/seen",true);
            lib->prefs.setValue("items/"+QString::number(previous)+"/position",0);
            bump();return true;
        }
    }
    return false;
}
namespace {
QString watchPart(int order,const QString &source){
    return order==0&&!source.isEmpty()?"part-"+pathKey(source):QString::number(order);
}
bool samePart(const QVariantMap &entry,const QString &episode,const QString &source){
    return entry["ep"].toString()==episode&&(!episode.isEmpty()||!entry["web"].toBool()||entry["sourceId"].toString()==source);
}
}
bool Diary::webDone(int id,int order,QString source)const{
    const auto token=lib->links.value(id)["key"].toString();
    return lib->prefs.contains("diary/webDone/"+hash(QString::number(id)+"/"+token)+"/"+watchPart(order,source));
}
void Diary::recordWeb(int id,int season,int episode,bool manual,QString source){
    const auto item=lib->links.value(id);
    if(id>=0||item.isEmpty())return;
    const auto now=QDateTime::currentDateTime();
    const auto key=logPrefix+now.toString("yyyy-MM");
    auto list=lib->prefs.value(key).toList();
    const auto ep=episode>0?QString("S%1E%2").arg(qMax(1,season),2,10,QChar('0')).arg(episode,2,10,QChar('0')):QString();
    const int order=episode>0?qMax(1,season)*10000+episode:0;
    const auto mark="diary/webDone/"+hash(QString::number(id)+"/"+item["key"].toString())+"/"+watchPart(order,source);
    if(!manual&&lib->prefs.value(mark+"-undo").toLongLong()>now.toSecsSinceEpoch())return;
    for(auto &v:list){
        auto e=v.toMap();
        if(e["day"].toInt()!=now.date().day()||e["id"].toInt()!=id||!samePart(e,ep,source))continue;
        if(!source.isEmpty())e["sourceId"]=source;
        e["viewed"]=true;e[manual?"manual":"actual"]=true;
        e["done"]=false;e["at"]=now.toSecsSinceEpoch();v=e;
        lib->prefs.setValue(mark,true);lib->prefs.setValue(key,list);bump();
        return;
    }
    if(list.size()>=3000)return;
    lib->prefs.setValue(mark,true);
    const auto title=item["title"].toString();
    const auto group="web/"+QString::number(-id);
    const auto display=lib->prefs.value("work/"+pathKey(group)+"/displayName").toString();
    list<<QVariantMap{{"day",now.date().day()},{"id",id},{"work",display.isEmpty()?title:display},{"group",group},{"ep",ep},
        {"providerId",QString()},{"anime",item["category"].toString()=="动画"},{"names",Titles::names(title)<<title},
        {"pos",0},{"dur",0},{"done",false},{"viewed",true},{"sourceId",source},{manual?"manual":"actual",true},{"web",true},{"at",now.toSecsSinceEpoch()},{"with",companions()}};
    lib->prefs.setValue(key,list);
    bump();
}
QStringList Diary::companions()const{
    // Asked of the host; empty outside a room or in tests without a host.
    return lib->call("state",{{"companions",true}}).toStringList();
}
int Diary::runtime(const QString &key,int episode)const{
    QList<int> lengths;
    for(const auto &v:air(key)["eps"].toList()){
        const auto e=v.toMap();
        if(e["n"].toInt()==episode&&e["len"].toInt()>0)return e["len"].toInt();
        if(e["len"].toInt()>0)lengths<<e["len"].toInt();
    }
    if(lengths.isEmpty())return 0;
    std::sort(lengths.begin(),lengths.end());
    return lengths[lengths.size()/2];
}

// Library files grouped by work and season.
static QHash<QString,QVariantMap> libraryIndex(QSettings &prefs,
                                               const std::function<QVariantMap(QVariantMap)> &decorate,const QVariantList &rows){
    QHash<QString,QVariantMap> out;
    for(const auto &v:rows){
        auto row=v.toMap();
        if(row["ep"].toString().isEmpty()&&!prefs.contains("items/"+row["ident"].toString()+"/episode"))continue;
        row=decorate(row);
        if(row.contains("extraKind")||row["omitted"].toBool()||row["web"].toBool())continue;
        const auto [season,n]=episodeOf(row["ep"].toString());
        if(n<=0)continue;
        const auto key=row["groupId"].toString()+"#"+QString::number(season);
        auto &entry=out[key];
        if(entry.isEmpty())entry={{"title",row["displayTitle"]},{"providerId",row["autoId"]},{"names",row["aliases"]},
                                   {"anime",row["category"]=="动画"},{"group",row["groupId"]},{"season",season}};
        auto eps=entry["eps"].toMap();
        const auto ident=row["ident"].toString();
        eps[QString::number(n)]=QVariantMap{{"ident",row["ident"]},{"seen",prefs.value("items/"+ident+"/seen").toBool()}};
        entry["eps"]=eps;
    }
    return out;
}

QHash<QString,QVariantMap> Diary::episodeIndex()const{
    if(!indexValid){
        cachedIndex=libraryIndex(lib->prefs,[this](QVariantMap r){return lib->decorate(r);},lib->library);
        indexValid=true;
    }
    return cachedIndex;
}

QList<QVariantMap> Diary::subjects(bool watched)const{
    const auto hidden=lib->prefs.value("diary/hidden").toStringList();
    QMap<QString,QVariantMap> out;
    lib->prefs.beginGroup("tracking/rules");
    const auto ids=lib->prefs.childKeys();
    lib->prefs.endGroup();
    for(const auto &id:ids){
        const auto rule=lib->prefs.value("tracking/rules/"+id).toMap();
        if(rule["group"].toString().isEmpty())continue;
        const int season=qMax(1,rule["season"].toInt());
        const auto key=rule["group"].toString()+"#"+QString::number(season);
        if(hidden.contains(hash(key))&&!rule["enabled"].toBool())continue;
        out[key]={{"key",key},{"title",rule["title"]},{"providerId",rule["providerId"]},{"season",season},
                  {"names",QStringList{rule["title"].toString()}+rule["aliases"].toStringList()},{"rule",id},{"enabled",rule["enabled"]},
                  {"anime",Titles::animated(rule["title"].toString())}};
    }
    // Saved web entries that follow episodes.
    for(auto it=lib->links.cbegin();it!=lib->links.cend();++it){
        const auto &item=it.value();
        if(item["episode"].toString().isEmpty()||!item["tracking"].toBool(true))continue;
        const auto season=qMax(1,episodeOf(item["episode"].toString().toUpper()).first);
        const auto key="web/"+QString::number(-it.key())+"#"+QString::number(season);
        if(hidden.contains(hash(key)))continue;
        const auto title=item["title"].toString();
        const auto display=lib->prefs.value("work/"+pathKey("web/"+QString::number(-it.key()))+"/displayName").toString();
        out[key]={{"key",key},{"title",display.isEmpty()?title:display},{"providerId",QString()},{"season",season},
                  {"names",Titles::names(title)<<title},{"anime",item["category"].toString()=="动画"},{"web",it.key()}};
    }
    // Series watched in the last 60 days.
    const auto today=QDate::currentDate(),since=today.addDays(-60);
    if(watched)for(auto m=QDate(since.year(),since.month(),1);m<=today;m=m.addMonths(1)){
        for(const auto &v:lib->prefs.value(logPrefix+m.toString("yyyy-MM")).toList()){
            const auto e=v.toMap();
            if(QDate(m.year(),m.month(),e["day"].toInt())<since)continue;
            const auto [season,n]=episodeOf(e["ep"].toString());
            if(n<=0||e["group"].toString().isEmpty())continue;
            const auto key=e["group"].toString()+"#"+QString::number(season);
            if(out.contains(key)||hidden.contains(hash(key))||e["web"].toBool())continue;
            out[key]={{"key",key},{"title",e["work"]},{"providerId",e["providerId"]},{"season",season},
                      {"names",e["names"]},{"anime",e["anime"]}};
        }
    }
    // What the owner said about a work.
    const auto states=lib->watchStates();
    for(auto it=states.cbegin();it!=states.cend();++it){
        if(it.value()!="following")continue;
        if(std::any_of(out.keyBegin(),out.keyEnd(),[&](const QString &key){return key.section('#',0,-2)==it.key();}))continue;
        QVariantMap newest;
        for(const auto &entry:episodeIndex())
            if(entry["group"]==it.key()&&entry["season"].toInt()>=newest["season"].toInt())newest=entry;
        if(newest["season"].toInt()<1)continue;
        const auto key=it.key()+"#"+newest["season"].toString();
        out[key]={{"key",key},{"title",newest["title"]},{"providerId",newest["providerId"]},{"season",newest["season"]},
                  {"names",newest["names"]},{"anime",newest["anime"]}};
    }
    // Followed from the season's list, with nothing of it on this computer yet.
    const auto wanted=lib->prefs.value(wantedKey).toMap();
    for(auto it=wanted.cbegin();it!=wanted.cend();++it){
        const auto work=it.value().toMap();
        const auto names=QStringList{work["title"].toString(),work["native"].toString()};
        if(std::any_of(out.cbegin(),out.cend(),[&](const QVariantMap &s){
            if(s["providerId"]==it.key())return true;
            const auto known=s["names"].toStringList()<<s["title"].toString();
            return std::any_of(known.cbegin(),known.cend(),[&](const QString &name){
                return std::any_of(names.cbegin(),names.cend(),[&](const QString &n){return !Titles::key(n).isEmpty()&&Titles::key(n)==Titles::key(name);});});
        }))continue;
        const auto key="want/"+it.key()+"#1";
        out[key]={{"key",key},{"title",work["title"]},{"providerId",it.key()},{"season",1},{"names",names},{"anime",true},
                  {"wanted",it.key()},{"cover",work["cover"]}};
    }
    out.removeIf([&](const auto &it){
        const auto said=states.value(it.key().section('#',0,-2)).toString();
        return !it.value()["enabled"].toBool()&&(said=="parked"||said=="done"||said=="none");
    });
    QList<QVariantMap> list;
    for(auto it=out.begin();it!=out.end();++it){
        auto s=it.value();
        if(s["anime"].toBool()==false){
            const auto id=s["providerId"].toString();
            if(id.startsWith("bangumi:")||id.startsWith("anilist:"))s["anime"]=true;
        }
        list<<s;
    }
    return list;
}
QVariantMap Diary::subject(const QString &key)const{
    for(const auto &s:subjects(true))if(s["key"]==key)return s;
    return {};
}

QVariantMap Diary::status()const{
    QVariantList missing;
    QSet<QString> followed;
    if(!failed.isEmpty())for(const auto &s:subjects())followed<<s["key"].toString();
    for(const auto &key:failed)if(followed.contains(key)&&!lib->prefs.contains(planPrefix+hash(key))&&air(key)["eps"].toList().isEmpty())missing<<key;
    return {{"loading",running>0||!queue.isEmpty()},{"failed",!missing.isEmpty()},{"unmatched",int(unmatched.size())}};
}

namespace {
QString revisionOf(const QVariantMap &entry){
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument::fromVariant(entry).toJson(QJsonDocument::Compact),
                                                      QCryptographicHash::Sha256).toHex());
}
QDate inputDate(QString text){
    auto date=QDate::fromString(text,Qt::ISODate);
    return date.year()>=1000&&date.toString(Qt::ISODate)==text?date:QDate();
}
int number(QString text){
    static const QRegularExpression digits("^[0-9]{1,4}$");
    return digits.match(text).hasMatch()?text.toInt():-1;
}
}

// Tickets live with the diary so changing the selected day or unloading
// the calendar view cannot cancel a deletion or delete a different delegate.
namespace {
QString watchKey(QString date,int id,QString ep,QString source){
    return date+"/"+QString::number(id)+"/"+ep+(id<0&&ep.isEmpty()?"/"+source:QString());
}
}
void Diary::deferRemoval(QString date,int id,QString episode,QString source){
    const auto day=inputDate(date);
    if(!day.isValid()||!id)return;
    const auto key=watchKey(date,id,episode,source);
    if(removals.contains(key))return;
    const auto path=logPrefix+day.toString("yyyy-MM");
    for(const auto &v:lib->prefs.value(path).toList()){
        const auto e=v.toMap();
        if(e["day"].toInt()!=day.day()||e["id"].toInt()!=id||!samePart(e,episode,source))continue;
        const int ticket=++ticketId;
        removals.insert(key,ticket);
        QTimer::singleShot(6000,Qt::PreciseTimer,this,[=,this]{
            if(removals.value(key)!=ticket)return;
            removals.remove(key);
            // Never discard a fresh playback event received during the grace period.
            if(lib->prefs.value(path).toList().contains(v))removeWatch(date,id,episode,source);
            else bump();
        });
        bump();return;
    }
}
void Diary::undoWatch(int ticket){
    if(ticket>0&&removals.remove(removals.key(ticket)))bump();
}
QHash<QString,QVariantList> Diary::finishedWorks()const{
    lib->prefs.beginGroup("diary/log");
    auto months=lib->prefs.childKeys();
    lib->prefs.endGroup();
    months.sort();
    QHash<QString,QMap<QString,QVariantMap>> found;
    for(const auto &month:std::as_const(months))for(const auto &v:lib->prefs.value(logPrefix+month).toList()){
        const auto e=v.toMap();
        const auto key=e["group"].toString(),ep=e["ep"].toString();
        if(!e["done"].toBool()||e["web"].toBool()||e["id"].toInt()<=0||key.isEmpty())continue;
        const auto names=e["names"].toStringList();
        const bool film=key.startsWith("film/");
        found[key][ep]={{"ident",e["id"]},{"ep",ep},{"at",e["at"]},{"displayTitle",e["work"]},{"groupId",key},
            {"work",names.value(0,e["work"].toString())},{"title",names.value(0,e["work"].toString())},{"seriesName",names.value(0,e["work"].toString())},
            {"aliases",QVariant(names.mid(1)).toList()},{"autoId",e["providerId"]},{"customTitle",true},{"customEpisode",true},
            {"category",e["anime"].toBool()?"动画":film?"电影":"电视剧"},{"year",film?key.section('/',-1):QString()}};
    }
    QHash<QString,QVariantList> out;
    for(auto it=found.cbegin();it!=found.cend();++it)for(const auto &row:it.value())out[it.key()]<<row;
    return out;
}
QVariantMap Diary::progress()const{
    if(progressReady)return progressCache;
    QVariantMap result;
    lib->prefs.beginGroup("diary/log");
    auto months=lib->prefs.childKeys();
    lib->prefs.endGroup();
    months.sort();
    for(const auto &month:months)for(const auto &v:lib->prefs.value(logPrefix+month).toList()){
        const auto e=v.toMap();
        const double dur=e["dur"].toDouble();
        if(!e["web"].toBool()&&dur>0)
            result[e["id"].toString()]=qBound(0.,e["pos"].toDouble()/dur,1.);
    }
    progressReady=true;progressCache=result;
    return result;
}
bool Diary::removeWatch(QString date,int id,QString episode,QString source){
    return changeWatch(date,id,episode,false,true,source);
}
bool Diary::setWatchDone(QString date,int id,QString episode,bool done,QString source){
    return changeWatch(date,id,episode,done,false,source);
}
bool Diary::changeWatch(QString date,int id,QString episode,bool done,bool remove,QString source){
    const auto day=inputDate(date);
    if(!day.isValid()||!id)return false;
    const auto path=logPrefix+day.toString("yyyy-MM");
    auto rows=lib->prefs.value(path).toList();
    for(int index=0;index<rows.size();++index){
        auto e=rows.at(index).toMap();
        if(e["id"].toInt()!=id||e["day"].toInt()!=day.day()||!samePart(e,episode,source))continue;
        const auto status=e["web"].toBool()?QStringLiteral("viewed"):QStringLiteral("done");
        if(!remove&&e.value(status,e["done"]).toBool()==done)return true;
        removals.remove(watchKey(date,id,episode,source));
        if(remove){rows.removeAt(index);progressReady=false;}
        else {e[status]=done;e["manualDone"]=true;rows[index]=e;}
        lib->prefs.setValue(path,rows);
        // Only this diary row changes. A different viewing may still count
        // towards the work's aggregate watched flag. Never move the resume point.
        bool seen=done;
        if(!seen){
            lib->prefs.beginGroup("diary/log");
            const auto months=lib->prefs.childKeys();
            lib->prefs.endGroup();
            for(const auto &month:months){
                for(const auto &v:lib->prefs.value(logPrefix+month).toList()){
                    const auto other=v.toMap();
                    if(other["id"].toInt()==id&&other.value(status,other["done"]).toBool()&&samePart(other,episode,source)){
                        seen=true;break;
                    }
                }
                if(seen)break;
            }
        }
        if(e["web"].toBool()&&lib->links.contains(id)){
            const auto [season,n]=episodeOf(episode);
            const auto key=hash(QString::number(id)+"/"+lib->links.value(id)["key"].toString());
            const auto mark="diary/webDone/"+key+"/"+watchPart(n?season*10000+n:0,source);
            if(!done)lib->prefs.setValue(mark+"-undo",QDateTime::currentSecsSinceEpoch()+300);
            if(seen)lib->prefs.setValue(mark,true);else lib->prefs.remove(mark);
        }else if(id>0){
            lib->prefs.setValue("items/"+QString::number(id)+"/seen",seen);
        }
        lib->render();bump();return true;
    }
    bump();return false;
}

QString Diary::backdate(QString date,int id,QString ep,QString source){
    const auto day=inputDate(date);
    if(!day.isValid()||day>=QDate::currentDate()||!id)return "请选择今天以前的日期";
    return addViewing(day,id,ep,source);
}
QString Diary::markAired(QString date,int id,QString episode){
    const auto day=inputDate(date);
    if(!day.isValid()||day>QDate::currentDate()||id<=0)return "还没到这一天";
    return addViewing(day,id,episode,{});
}
QString Diary::addViewing(QDate day,int id,QString ep,QString source){
    const auto date=day.toString(Qt::ISODate);
    QVariantMap row;
    for(const auto &v:lib->homeRows())if(v.toMap()["ident"].toInt()==id){row=v.toMap();break;}
    if(row.isEmpty())return "作品已变更，请重新选择";
    QString partTitle;
    if(id<0){
        if(!lib->links.contains(id))return "网页作品不存在";
        ep.clear();
        if(!source.isEmpty()){
            bool found=false;
            for(const auto &v:row["parts"].toList()){
                auto part=v.toMap();
                if(part["sourceId"]!=source)continue;
                found=true;
                const int order=part["order"].toInt();
                if(order<=0){
                    partTitle=part["episode"].toString().trimmed();
                    if(partTitle.isEmpty())partTitle="分段 "+part["part"].toString();
                }
                if(order>0)ep=QString("S%1E%2").arg(qMax(1,order/10000),2,10,QChar('0')).arg(order%10000,2,10,QChar('0'));
                break;
            }
            if(!found)return "该分集已变更";
        }
    }else if(ep!=row["ep"].toString())return "集号已变更，请重新选择";
    const auto key=logPrefix+day.toString("yyyy-MM");
    auto rows=lib->prefs.value(key).toList();
    for(const auto &v:rows){
        auto old=v.toMap();
        if(old["day"].toInt()!=day.day()||!samePart(old,ep,source))continue;
        if(old["id"].toInt()==id||(!row["groupId"].toString().isEmpty()&&old["group"]==row["groupId"]))return "当天已有该观看记录";
    }
    if(rows.size()>=3000)return "该月记录已满";
    rows<<QVariantMap{{"day",day.day()},{"id",id},{"ep",ep},{"work",row.value("displayTitle",row["title"])},
        {"group",row["groupId"]},{"sourceId",source},{"partTitle",partTitle},{"backdated",true},{"web",id<0},{"manual",true},
        {"done",false},{"at",day.startOfDay().toSecsSinceEpoch()}};
    lib->prefs.setValue(key,rows);
    if(!changeWatch(date,id,ep,true,false,source)){rows.removeLast();lib->prefs.setValue(key,rows);return "保存失败";}
    lib->prefs.sync();
    return lib->prefs.status()==QSettings::NoError?QString():QStringLiteral("无法保存，请检查空间和权限");
}

QString Diary::editPlan(QVariantMap original,QVariantMap fields,bool restore){
    const auto key=original["key"].toString(),path=planPrefix+hash(key);
    auto plan=lib->prefs.value(path).toMap();
    if(key.isEmpty()||subject(key).isEmpty()||revisionOf(plan)!=original["token"].toString())
        return "追番条目已更改，请重新打开编辑";
    if(restore){lib->prefs.remove(path);bump();return {};}
    const auto title=fields["title"].toString().trimmed();
    if(title.isEmpty()||title.size()>512)return "请输入 1 至 512 字的片名";
    const auto date=inputDate(fields["date"].toString());
    const auto timeText=fields["time"].toString();
    const auto time=QTime::fromString(timeText,"HH:mm");
    if(!date.isValid()||(!timeText.isEmpty()&&!time.isValid()))return "请填写正确的日期和时间";
    const int start=number(fields["episode"].toString()),end=number(fields["end"].toString());
    const int step=number(fields["interval"].toString());
    if(start<1||end<start||end-start>=500)return "请检查起止集数，每次最多设置 500 集";
    if(step<0||step>365)return "间隔请填 0 至 365 天";
    // Merge by episode so corrections to other dates survive both edits and online refreshes.
    auto dates=plan["dates"].toMap();
    const bool series=original["series"].toBool();
    if(series){
        const int priorLast=qMin(9999,plan["end"].toInt());
        for(int n=qMax(1,plan["episode"].toInt());n<=priorLast;++n){
            const auto k=QString::number(n);
            if(dates.value(k).toMap()["series"].toBool())dates.remove(k);
        }
    }
    for(int n=start;n<=end;++n){
        const auto d=date.addDays((n-start)*step);
        const QDateTime airTime(d,time);
        if(d.year()>9999||(time.isValid()&&!airTime.isValid()))return "排期超出有效日期或当地时间不存在";
        dates[QString::number(n)]=QVariantMap{{"series",series},{"n",n},{"date",d.toString(Qt::ISODate)},{"at",time.isValid()?airTime.toSecsSinceEpoch():0}};
    }
    if(series||plan.isEmpty()){
        plan["episode"]=start;plan["end"]=end;plan["interval"]=step;
    }
    plan["title"]=title;plan["dates"]=dates;
    lib->prefs.setValue(path,plan);
    bump();return {};
}

QVariantMap Diary::month(int year,int month)const{
    const QDate first(year,month,1);
    if(!first.isValid())return {};
    const auto today=QDate::currentDate();
    const auto index=episodeIndex();
    QMap<int,QVariantMap> days;
    auto push=[&](int day,const QString &list,const QVariantMap &item){
        auto &d=days[day];
        auto l=d[list].toList();l<<item;d[list]=l;
    };
    for(const auto &v:lib->prefs.value(logPrefix+first.toString("yyyy-MM")).toList()){
        const auto e=v.toMap();
        const auto [season,n]=episodeOf(e["ep"].toString());
        const auto work=e["work"].toString();
        const bool done=e.value("viewed",e["done"]).toBool();
        const auto date=first.addDays(e["day"].toInt()-1).toString(Qt::ISODate);
        const QString note=e["backdated"].toBool()?QStringLiteral("补记观看"):done?QDateTime::fromSecsSinceEpoch(e["at"].toLongLong()).toString("M月d日 HH:mm"):
            e["web"].toBool()?QStringLiteral("网页"):QStringLiteral("看到 ")+clock(e["pos"].toInt())+
            (e["dur"].toInt()>0?" / "+clock(e["dur"].toInt()):QString());
        const auto part=e["partTitle"].toString();
        push(e["day"].toInt(),"watched",QVariantMap{{"title",work+(part.isEmpty()?episodeName(season,n):" · "+part)},{"short",work+shortCode(season,n)},
            {"date",date},{"episode",e["ep"].toString()},{"sourceId",e["sourceId"].toString()},{"note",note},
            {"ticket",removals.value(watchKey(date,e["id"].toInt(),e["ep"].toString(),e["sourceId"].toString()))},
            {"id",e["id"]},{"web",e["web"]},{"done",done},{"with",e["with"]},
            {"name",work},{"part",part},{"group",e["group"]},{"season",season},{"n",n},{"at",e["at"]},
            {"share",e["dur"].toInt()>0?qBound(0.,e["pos"].toDouble()/e["dur"].toDouble(),1.):0.}});
    }
    QVariantList follows;
    for(const auto &s:subjects()){
        const auto key=s["key"].toString();
        const int season=s["season"].toInt();
        const auto local=index.value(key)["eps"].toMap();
        const auto cached=air(key);
        const auto plan=lib->prefs.value(planPrefix+hash(key)).toMap();
        const auto title=plan.value("title",s["title"]).toString();
        const auto dates=plan["dates"].toMap();
        QVariantList eps;
        for(const auto &v:cached["eps"].toList())
            if(!dates.contains(v.toMap()["n"].toString()))eps<<v;
        eps.append(dates.values());
        const auto planToken=revisionOf(plan);
        auto draft=[&](QVariantMap ep){
            const auto at=ep["at"].toLongLong();
            const int n=qMax(1,ep["n"].toInt());
            return QVariantMap{{"key",key},{"token",planToken},{"title",title},{"season",season},{"manual",!plan.isEmpty()},
                {"date",ep.value("date",today.toString(Qt::ISODate))},{"time",at?QDateTime::fromSecsSinceEpoch(at).toString("HH:mm"):QString()},
                {"episode",n},{"end",n},{"interval",7}};
        };
        QVariantMap closest;
        QDate next;QList<QDate> aired;
        for(const auto &v:eps){
            const auto ep=v.toMap();
            const auto date=QDate::fromString(ep["date"].toString(),Qt::ISODate);
            const int n=ep["n"].toInt();
            if(!date.isValid())continue;
            if(date>=today&&(!next.isValid()||date<next)){next=date;closest=ep;}
            if(date<=today)aired<<date;
            if(date.year()!=year||date.month()!=month)continue;
            QString state,act;QVariant ident;
            const auto file=local.value(QString::number(n)).toMap();
            const int web=s["web"].toInt();
            const qint64 at=ep["at"].toLongLong();
            const auto time=at>0?QDateTime::fromSecsSinceEpoch(at).toString("HH:mm")+" ":QString();
            if(date>today){
                const auto wait=today.daysTo(date);
                state=time+(wait==1?QStringLiteral("明天更新"):QString("%1 天后更新").arg(wait));
            }else if(web){
                state=webDone(web,qMax(1,season)*10000+n)?QStringLiteral("网页入口 · 已看"):QStringLiteral("网页入口 · 还没看");
                act="web";ident=web;
            }else if(!file.isEmpty()){
                state=file["seen"].toBool()?QStringLiteral("已入库 · 已看"):QStringLiteral("已入库 · 还没看");
                act="play";ident=file["ident"];
            }else{
                bool downloading=false;
                const auto rule=s["rule"].toString();
                if(!rule.isEmpty())for(const auto &task:std::as_const(lib->tasks))
                    if(task["episodeKey"].toString()==rule+"/"+QString::number(n)&&!task["complete"].toBool())downloading=true;
                state=downloading?QStringLiteral("下载中"):date==today?time+QStringLiteral("今天更新 · 未入库"):QStringLiteral("已更新 · 未入库");
                if(downloading)act="downloads";
            }
            push(date.day(),"updates",QVariantMap{{"key",key},{"edit",draft(ep)},{"title",title+episodeName(season,n)},
                {"short",title+shortCode(season,n)},{"state",state},{"season",season},{"episode",n},{"canMark",act=="web"&&!webDone(web,qMax(1,season)*10000+n)},{"act",act},{"ident",ident},{"future",date>today},
                {"name",title},{"group",groupOf(s)},{"cover",s["cover"]},{"time",time.trimmed()},{"at",at},
                {"seen",web?webDone(web,qMax(1,season)*10000+n):file["seen"].toBool()},{"out",date<today||date==today&&(!at||at<=QDateTime::currentSecsSinceEpoch())}});
        }
        QString note;
        if(plan.isEmpty()&&unmatched.contains(key))note="未匹配到在线资料";
        else if(eps.isEmpty())note=failed.contains(key)?"更新日期暂不可用":cached.isEmpty()?"正在获取更新日期":"暂无播出日期";
        else if(next.isValid()){
            note=QString("下次更新 %1 月 %2 日").arg(next.month()).arg(next.day());
            if(aired.size()>=2){
                std::sort(aired.begin(),aired.end());
                if(aired[aired.size()-2].daysTo(aired.last())==7)note=QStringLiteral("每周")+weekdays[next.dayOfWeek()-1]+"更新 · "+note;
            }
        }else note="已全部播出";
        auto form=draft(closest);
        form["series"]=true;
        if(!plan.isEmpty()){
            form=draft(dates.value(plan["episode"].toString()).toMap());
            form["series"]=true;form["end"]=plan["end"];form["interval"]=plan["interval"];
            note="手动排期 · "+note;
        }
        follows<<QVariantMap{{"key",key},{"edit",form},{"title",title+(season>1?QString(" 第 %1 季").arg(season):QString())},{"note",note},
            {"rule",s["rule"]},{"enabled",s["enabled"]},{"group",groupOf(s)},{"wanted",s["wanted"]},{"unmatched",plan.isEmpty()&&unmatched.contains(key)},{"next",next.isValid()?next.toString(Qt::ISODate):QString()}};
    }
    std::sort(follows.begin(),follows.end(),[](const QVariant &a,const QVariant &b){
        auto x=a.toMap()["next"].toString(),y=b.toMap()["next"].toString();
        if(x.isEmpty()!=y.isEmpty())return y.isEmpty();
        return x<y;
    });
    QVariantMap byDay;
    for(auto it=days.cbegin();it!=days.cend();++it)byDay[QString::number(it.key())]=it.value();
    return {{"days",byDay},{"follows",follows},{"today",today.year()==year&&today.month()==month?today.day():0}};
}

QMap<int,QVariantMap> Diary::schedule(const QVariantMap &s)const{
    const auto key=s["key"].toString();
    QMap<int,QVariantMap> eps;
    for(const auto &v:air(key)["eps"].toList())eps[v.toMap()["n"].toInt()]=v.toMap();
    for(const auto &v:lib->prefs.value(planPrefix+hash(key)).toMap()["dates"].toMap())eps[v.toMap()["n"].toInt()]=v.toMap();
    // Followed from a later episode on: the ones before are not waited for.
    const int from=startOf(key);
    eps.removeIf([&](const auto &it){return it.key()<from;});
    return eps;
}
int Diary::startOf(QString key)const{return qMax(1,lib->prefs.value(startPrefix+hash(key),1).toInt());}
void Diary::startAt(QString key,int episode){
    if(key.isEmpty()||episode==startOf(key))return;
    if(episode>1)lib->prefs.setValue(startPrefix+hash(key),qMin(episode,9999));
    else lib->prefs.remove(startPrefix+hash(key));
    bump();
}
QVariantMap Diary::span(QString from,int count)const{
    const auto first=inputDate(from);
    QVariantMap out;
    if(!first.isValid())return out;
    const auto last=first.addDays(qBound(1,count,62)-1);
    for(auto m=QDate(first.year(),first.month(),1);m<=last;m=m.addMonths(1)){
        const auto days=month(m.year(),m.month())["days"].toMap();
        for(auto it=days.cbegin();it!=days.cend();++it){
            const auto date=m.addDays(it.key().toInt()-1);
            if(date>=first&&date<=last)out[date.toString(Qt::ISODate)]=it.value();
        }
    }
    return out;
}
QVariantMap Diary::year(int year)const{
    QVariantMap out;
    for(int m=1;m<=12;++m){
        auto list=lib->prefs.value(logPrefix+QDate(year,m,1).toString("yyyy-MM")).toList();
        std::stable_sort(list.begin(),list.end(),[](const QVariant &a,const QVariant &b){return a.toMap()["day"].toInt()>b.toMap()["day"].toInt();});
        QVariantList works;QSet<QString> known;
        for(const auto &v:std::as_const(list)){
            const auto e=v.toMap();
            const auto group=e["group"].toString(),id=group.isEmpty()?e["work"].toString():group;
            if(known.contains(id))continue;
            known.insert(id);
            works<<QVariantMap{{"group",group},{"title",e["work"]}};
        }
        if(!works.isEmpty())out[QString::number(m)]=works;
    }
    return out;
}
QVariantList Diary::followed()const{
    const auto index=episodeIndex();
    const auto now=QDateTime::currentDateTime();
    QVariantList list;
    for(const auto &s:subjects()){
        const auto key=s["key"].toString();
        const auto local=index.value(key)["eps"].toMap();
        const int web=s["web"].toInt(),season=s["season"].toInt();
        QVariantList eps;QVariantMap next;int seen=0;
        for(auto it=local.cbegin();it!=local.cend();++it)if(it.value().toMap()["seen"].toBool())seen=qMax(seen,it.key().toInt());
        for(const auto &ep:schedule(s)){
            const int n=ep["n"].toInt();
            const auto date=QDate::fromString(ep["date"].toString(),Qt::ISODate);
            if(!date.isValid())continue;
            const auto at=ep["at"].toLongLong();
            const bool out=date<now.date()||date==now.date()&&(!at||at<=now.toSecsSinceEpoch());
            const bool done=n<=seen||(web&&webDone(web,qMax(1,season)*10000+n));
            const QVariantMap one{{"n",n},{"date",ep["date"]},{"time",at?QDateTime::fromSecsSinceEpoch(at).toString("HH:mm"):QString()},{"out",out},{"seen",done}};
            eps<<one;
            if(next.isEmpty()&&!done)next=one;
        }
        const auto plan=lib->prefs.value(planPrefix+hash(key)).toMap();
        list<<QVariantMap{{"key",key},{"group",groupOf(s)},{"title",plan.value("title",s["title"])},{"season",season},{"cover",s["cover"]},
            {"wanted",s["wanted"]},{"rule",s["rule"]},{"enabled",s["enabled"]},{"eps",eps},{"next",next},{"seen",seen},{"failed",eps.isEmpty()&&failed.contains(key)}};
    }
    std::stable_sort(list.begin(),list.end(),[](const QVariant &a,const QVariant &b){
        const auto x=a.toMap()["next"].toMap()["date"].toString(),y=b.toMap()["next"].toMap()["date"].toString();
        return x.isEmpty()!=y.isEmpty()?y.isEmpty():x<y;
    });
    return list;
}
void Diary::want(QVariantMap work){
    const auto id=work["id"].toString();
    if(!Titles::validId(id)||work["title"].toString().isEmpty())return;
    auto wanted=lib->prefs.value(wantedKey).toMap();
    if(wanted.size()>=200)return;
    wanted[id]=QVariantMap{{"title",work["title"].toString().left(200)},{"native",work["native"].toString().left(200)},{"cover",work["cover"].toString().left(500)}};
    lib->prefs.setValue(wantedKey,wanted);
    bump();refresh(false);
}
void Diary::unwant(QString id){
    auto wanted=lib->prefs.value(wantedKey).toMap();
    const auto was=wanted.take(id).toMap();
    if(was.isEmpty())return;
    lib->prefs.setValue(wantedKey,wanted);
    lib->offerUndo("不再追“"+was["title"].toString()+"”",[this,id,was]{
        auto wanted=lib->prefs.value(wantedKey).toMap();
        wanted[id]=was;lib->prefs.setValue(wantedKey,wanted);bump();return true;
    },6000);
    bump();
}

QVariantMap Diary::news()const{
    const auto index=episodeIndex();
    const auto now=QDateTime::currentDateTime();
    const auto today=now.date();
    QVariantList list;
    bool known=false;
    const auto all=subjects();
    for(const auto &s:all){
        const auto key=s["key"].toString();
        const auto plan=lib->prefs.value(planPrefix+hash(key)).toMap();
        const auto eps=schedule(s);
        known=known||!eps.isEmpty();
        const auto local=index.value(key)["eps"].toMap();
        const int web=s["web"].toInt(),season=s["season"].toInt();
        // One line for a work: the first episode of this week that waits to be seen.
        for(const auto &ep:std::as_const(eps)){
            const int n=ep["n"].toInt();
            const auto date=QDate::fromString(ep["date"].toString(),Qt::ISODate);
            if(!date.isValid()||date>today||date.daysTo(today)>6)continue;
            const auto at=ep["at"].toLongLong();
            const bool out=date<today||!at||at<=now.toSecsSinceEpoch();
            const auto file=local.value(QString::number(n)).toMap();
            QString how="find";QVariant ident;double share=0;
            if(web){
                if(webDone(web,qMax(1,season)*10000+n))continue;
                how=out?"play":"wait";ident=web;
            }else if(!file.isEmpty()){
                if(file["seen"].toBool())continue;
                how="play";ident=file["ident"];
            }else{
                const auto rule=s["rule"].toString()+"/"+QString::number(n);
                for(const auto &task:std::as_const(lib->tasks))if(!s["rule"].toString().isEmpty()&&task["episodeKey"].toString()==rule&&!task["complete"].toBool()){
                    how="load";
                    share=task["size"].toDouble()>0?task["received"].toDouble()/task["size"].toDouble():0;
                }
                if(how=="find"&&!out)how="wait";
            }
            const auto wait=date.daysTo(today);
            const auto day=wait==0?QStringLiteral("今天"):wait==1?QStringLiteral("昨天"):QString("%1 天前").arg(wait);
            const auto time=at?QDateTime::fromSecsSinceEpoch(at).toString(" HH:mm"):QString();
            list<<QVariantMap{{"id",key+"/"+QString::number(n)},{"key",key},{"group",groupOf(s)},{"cover",s["cover"]},{"title",plan.value("title",s["title"])},
                {"season",season},{"episode",n},{"how",how},{"ident",ident},{"share",share},{"when",how=="wait"?day+time+" 更新":day+"已更新"},
                {"order",qlonglong(at?at:date.startOfDay().toSecsSinceEpoch())}};
            break;
        }
    }
    std::sort(list.begin(),list.end(),[](const QVariant &a,const QVariant &b){return a.toMap()["order"].toLongLong()>b.toMap()["order"].toLongLong();});
    return {{"rows",list},{"failed",!all.isEmpty()&&!known&&!failed.isEmpty()}};
}

QVariantList Diary::recent(int count)const{
    count=qBound(1,count,24);
    QHash<int,QVariantMap> files;
    files.reserve(lib->library.size());
    for(const auto &v:std::as_const(lib->library)){
        const auto row=v.toMap();
        files.insert(row.value("ident").toInt(),row);
    }
    const auto index=episodeIndex();
    QVariantList out;QSet<QString> works;
    const auto today=QDate::currentDate();
    for(int back=0;back<4&&out.size()<count;++back){
        auto list=lib->prefs.value(logPrefix+today.addMonths(-back).toString("yyyy-MM")).toList();
        std::sort(list.begin(),list.end(),[](const QVariant &a,const QVariant &b){return a.toMap()["at"].toLongLong()>b.toMap()["at"].toLongLong();});
        for(const auto &v:list){
            if(out.size()>=count)break;
            const auto e=v.toMap();
            const auto group=e["group"].toString();
            int id=e["id"].toInt();
            if(e["backdated"].toBool()||group.isEmpty()||works.contains(group))continue;
            if(e["web"].toBool()){
                if(!lib->links.contains(id))continue;
                works.insert(group);
                const auto [season,n]=episodeOf(e["ep"].toString());
                const auto art=lib->pictures.value(group).toMap();
                out<<QVariantMap{{"title",e["work"]},{"group",group},{"ident",id},{"resume",false},{"progress",0.},{"web",true},
                    {"note",QString(e.value("viewed",e["done"]).toBool()?"网页 · 已看过":"网页 · 未看")+episodeName(season,n)},
                    {"banner",art.value("banner",art.value("thumb")).toString()},{"poster",art.value("poster").toString()}};
                continue;
            }
            if(!files.contains(id))continue;
            const auto migrated=lib->prefs.value("resumeTarget/"+QString::number(id)).toMap();
            const auto target=migrated["to"].toInt();
            if(target&&files.contains(target)&&files[id]["sample"]==migrated["sample"]&&files[target]["sample"]==migrated["newSample"]&&
               lib->prefs.value("items/"+QString::number(target)+"/position").toDouble()==migrated["position"].toDouble()&&
               lib->prefs.value("items/"+QString::number(id)+"/position").toDouble()==migrated["position"].toDouble())id=target;
            works.insert(group);
            const auto [season,n]=episodeOf(e["ep"].toString());
            const auto work=e["work"].toString();
            const int position=lib->prefs.value("items/"+QString::number(id)+"/position").toInt();
            const int duration=e["dur"].toInt();
            QVariantMap card{{"title",work},{"group",group}};
            if(!e["done"].toBool()&&position>0){
                card["ident"]=id;card["resume"]=true;
                card["progress"]=duration>0?qBound(0.,double(position)/duration,1.):0.;
                card["note"]=n>0?episodeName(season,n).trimmed()+" · 看到 "+clock(position)
                    :duration>position?QString("还剩 %1 分钟").arg(qMax(1,(duration-position+59)/60)):QStringLiteral("看到 ")+clock(position);
            }else if(n>0){
                const auto next=index.value(group+"#"+QString::number(season))["eps"].toMap().value(QString::number(n+1)).toMap();
                if(next.isEmpty()||next["seen"].toBool())continue;
                card["ident"]=next["ident"];card["resume"]=false;card["progress"]=0.;
                card["note"]=QStringLiteral("下一集 · ")+episodeName(season,n+1).trimmed();
            }else continue;
            const auto art=lib->pictures.value(group).toMap();
            card["banner"]=art.value("banner",art.value("thumb")).toString();
            card["poster"]=art.value("poster").toString();
            out<<card;
        }
    }
    return out;
}

void Diary::refresh(bool force){
    if(!online||!networkAllowed())return;
    const auto now=QDateTime::currentSecsSinceEpoch();
    for(const auto &s:subjects(true)){
        const auto key=s["key"].toString();
        if(queue.contains(key))continue;
        if(!force&&now-air(key)["fetched"].toLongLong()<freshFor)continue;
        queue<<key;
    }
    if(!queue.isEmpty()&&!step.isActive()&&!running)step.start(0);
    bump();
}
void Diary::rematch(QString key){
    for(const auto &v:std::as_const(lib->library)){
        auto row=lib->decorate(v.toMap());
        if(row["groupId"].toString()+"#"+QString::number(episodeOf(row["ep"].toString()).first)!=key)continue;
        lib->correctWork(row);
        break;
    }
    lib->prefs.remove(matchPrefix+hash(key));
    unmatched.remove(key);failed.remove(key);
    if(!queue.contains(key))queue.prepend(key);
    if(online&&!running)step.start(400);
    bump();
}
void Diary::hide(QString key){
    auto hidden=lib->prefs.value("diary/hidden").toStringList();
    if(key.isEmpty()||hidden.contains(hash(key)))return;
    const auto s=subject(key);
    const auto rule=s["rule"].toString();
    const bool resume=!rule.isEmpty()&&s["enabled"].toBool();
    if(resume)lib->tracker->enable(rule,false);
    const auto paused=lib->prefs.value("tracking/rules/"+rule);
    // A work marked as followed would come straight back.
    const auto group=groupOf(s),said=lib->watchStates().value(group).toString();
    const bool park=!group.isEmpty()&&(said=="following"||said=="watching");
    if(park)lib->setWatchState(group,"parked");
    hidden<<hash(key);
    lib->offerUndo(resume?"已停止追番并暂停下载":"已停止追番",[this,key,rule,resume,paused,park,group,said]{
        auto current=lib->prefs.value("diary/hidden").toStringList();
        if(!current.removeAll(hash(key)))return false;
        lib->prefs.setValue("diary/hidden",current);
        if(park&&lib->watchStates().value(group)=="parked")lib->setWatchState(group,said);
        if(resume&&lib->prefs.value("tracking/rules/"+rule)==paused)lib->tracker->enable(rule,true);
        bump();return true;
    },6000);
    lib->prefs.setValue("diary/hidden",hidden);
    bump();
}

void Diary::next(){
    if(!online||!networkAllowed()){queue.clear();bump();return;}
    while(!queue.isEmpty()){
        const auto s=subject(queue.takeFirst());
        if(s.isEmpty())continue;
        const auto key=s["key"].toString();
        const auto match=lib->prefs.value(matchPrefix+hash(key)).toMap();
        auto id=match["id"].toString();
        if(id.isEmpty()){
            const auto own=s["providerId"].toString();
            if(Titles::validId(own)&&(!own.startsWith("tmdb:")||!lib->apiToken.isEmpty()))id=own;
        }
        if(!id.isEmpty()){lookup(s,id);return;}
        if(match.contains("at")&&QDateTime::currentSecsSinceEpoch()-match["at"].toLongLong()<missRetry){
            unmatched.insert(key);continue;
        }
        resolve(s,s["anime"].toBool()?QStringList{"bangumi","anilist"}:QStringList{"cinemeta"});
        return;
    }
    bump();
}
QString Diary::catalogQuery(const QString &title,const QStringList &names){
    // Cinemeta indexes original titles. Do not send a combined display label,
    // file name, URL or local path as a fallback. Matching still requires one ID.
    static const QRegularExpression han(QStringLiteral("[\\p{Han}]"));
    static const QRegularExpression latin(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 .,'!?&():’–-]{1,139}$"));
    if(han.match(title).hasMatch()){
        for(const auto &name:names){
            const auto candidate=name.simplified();
            if(latin.match(candidate).hasMatch()&&candidate.contains(QRegularExpression("[a-zA-Z]"))&&
               !candidate.endsWith(".mkv",Qt::CaseInsensitive)&&!candidate.endsWith(".mp4",Qt::CaseInsensitive))
                return candidate;
        }
    }
    return title;
}
void Diary::resolve(const QVariantMap &s,QStringList order,bool hadError){
    const auto key=s["key"].toString();
    if(order.isEmpty()){
        // A provider outage is not proof that an episode has no metadata.
        if(hadError){finish(s,false,true);return;}
        lib->prefs.setValue(matchPrefix+hash(key),QVariantMap{{"at",QDateTime::currentSecsSinceEpoch()}});
        unmatched.insert(key);finish(s,false,false);return;
    }
    const auto provider=order.takeFirst();
    const auto title=s["title"].toString();
    QUrl url;QByteArray body;
    if(provider=="bangumi"){
        url=QUrl(bangumi+"/v0/search/subjects?limit=10");
        body=QJsonDocument(QJsonObject{{"keyword",title},{"filter",QJsonObject{{"type",QJsonArray{2}}}}}).toJson(QJsonDocument::Compact);
    }else if(provider=="anilist"){
        url=QUrl(anilist);
        body=QJsonDocument(QJsonObject{{"query","query($s:String){Page(page:1,perPage:8){media(type:ANIME,search:$s,isAdult:false){id format title{romaji english native} synonyms}}}"},
                                       {"variables",QJsonObject{{"s",title}}}}).toJson(QJsonDocument::Compact);
    }else url=QUrl::fromEncoded((cinemeta+"/catalog/series/top/search=").toUtf8()+QUrl::toPercentEncoding(catalogQuery(title,s["names"].toStringList()))+".json");
    ++running;
    lib->fetch(url,2*1024*1024,[=,this](QByteArray data,QString error){
        --running;
        if(!error.isEmpty()){resolve(s,order,true);return;}
        const auto id=pick(provider,data,s["names"].toStringList()<<title,true);
        if(id.isEmpty()){resolve(s,order,hadError);return;}
        lib->prefs.setValue(matchPrefix+hash(key),QVariantMap{{"id",id},{"at",QDateTime::currentSecsSinceEpoch()}});
        lookup(s,id);
    },body);
}
void Diary::lookup(const QVariantMap &s,QString source){
    const auto id=source.section(':',1);
    const int season=qMax(1,s["season"].toInt());
    QUrl url;QByteArray body;
    QString provider=source.section(':',0,0);
    if(provider=="bangumi")url=QUrl(bangumi+"/v0/episodes?subject_id="+id+"&type=0&limit=200");
    else if(provider=="anilist"){
        url=QUrl(anilist);
        body=QJsonDocument(QJsonObject{{"query","query($id:Int){Media(id:$id){duration airingSchedule(perPage:50){nodes{episode airingAt}}}}"},
                                       {"variables",QJsonObject{{"id",id.toInt()}}}}).toJson(QJsonDocument::Compact);
    }else if(provider=="imdb"){provider="cinemeta";url=QUrl(cinemeta+"/meta/series/"+id+".json");}
    else if(provider=="tmdb")url=QUrl("https://api.themoviedb.org/3/tv/"+id+"/season/"+QString::number(season));
    else{finish(s,false,false);return;}
    ++running;
    lib->fetch(url,4*1024*1024,[=,this](QByteArray data,QString error){
        --running;
        if(!error.isEmpty()){finish(s,false,true);return;}
        const auto eps=episodes(provider,data,season);
        lib->prefs.setValue(airPrefix+hash(s["key"].toString()),QVariantMap{{"source",source},{"fetched",QDateTime::currentSecsSinceEpoch()},{"eps",eps}});
        finish(s,true,false);
    },body);
}
void Diary::finish(const QVariantMap &s,bool ok,bool network){
    const auto key=s["key"].toString();
    if(network)failed.insert(key);else failed.remove(key);
    if(ok)unmatched.remove(key);
    bump();
    if(!queue.isEmpty())step.start(1500);
}

QVariantList Diary::episodes(const QString &provider,const QByteArray &json,int season){
    const auto root=QJsonDocument::fromJson(json).object();
    QMap<int,QVariantMap> found;
    auto add=[&](int n,QDate date,qint64 at,int length=0){
        if(n<=0||n>9999||!date.isValid())return;
        found[n]={{"n",n},{"date",date.toString(Qt::ISODate)},{"at",at},{"len",length>0&&length<6*3600?length:0}};
    };
    auto clockSeconds=[](const QString &text){
        int total=0;
        for(const auto &part:text.split(':'))total=total*60+part.toInt();
        return text.count(':')>=1?total:0;
    };
    if(provider=="bangumi"){
        for(const auto &v:root["data"].toArray()){
            const auto e=v.toObject();
            if(e.contains("type")&&e["type"].toInt()!=0)continue;
            int n=e["ep"].toInt();
            if(n<=0)n=int(e["sort"].toDouble());
            const int length=e["duration_seconds"].toInt()>0?e["duration_seconds"].toInt():clockSeconds(e["duration"].toString());
            add(n,QDate::fromString(e["airdate"].toString(),Qt::ISODate),0,length);
        }
    }else if(provider=="anilist"){
        const auto media=root["data"].toObject()["Media"].toObject();
        const int length=media["duration"].toInt()*60;
        const auto nodes=media["airingSchedule"].toObject()["nodes"].toArray();
        for(const auto &v:nodes){
            const auto e=v.toObject();
            const qint64 at=e["airingAt"].toInteger();
            if(at>0)add(e["episode"].toInt(),QDateTime::fromSecsSinceEpoch(at).date(),at,length);
        }
    }else if(provider=="cinemeta"){
        static const QRegularExpression minutes(R"((\d{1,3})\s*min)");
        const auto runtime=minutes.match(root["meta"].toObject()["runtime"].toString());
        const int length=runtime.hasMatch()?runtime.captured(1).toInt()*60:0;
        for(const auto &v:root["meta"].toObject()["videos"].toArray()){
            const auto e=v.toObject();
            if(e["season"].toInt()!=season)continue;
            const auto when=QDateTime::fromString(e["released"].toString(),Qt::ISODateWithMs);
            if(when.isValid())add(e["episode"].toInt(),when.toUTC().date(),0,length);
        }
    }else if(provider=="tmdb"){
        for(const auto &v:root["episodes"].toArray()){
            const auto e=v.toObject();
            add(e["episode_number"].toInt(),QDate::fromString(e["air_date"].toString(),Qt::ISODate),0,e["runtime"].toInt()*60);
        }
    }
    return {found.cbegin(),found.cend()};
}
QString Diary::pick(const QString &provider,const QByteArray &json,const QStringList &names,bool series){
    QSet<QString> wanted;
    for(const auto &name:names){
        const auto key=Titles::key(name);
        if(key.size()>=2)wanted<<key;
    }
    const auto root=QJsonDocument::fromJson(json).object();
    QStringList hits;
    auto consider=[&](const QString &id,const QStringList &titles){
        if(hits.contains(id))return;
        for(const auto &t:titles)if(wanted.contains(Titles::key(t))){hits<<id;return;}
    };
    if(provider=="bangumi"){
        for(const auto &v:root["data"].toArray()){
            const auto e=v.toObject();
            const auto id=e["id"].toInteger();
            if(id>0)consider("bangumi:"+QString::number(id),{e["name"].toString(),e["name_cn"].toString()});
        }
    }else if(provider=="anilist"){
        for(const auto &v:root["data"].toObject()["Page"].toObject()["media"].toArray()){
            const auto e=v.toObject();
            if(series&&e["format"].toString()=="MOVIE")continue;
            const auto t=e["title"].toObject();
            QStringList titles{t["romaji"].toString(),t["english"].toString(),t["native"].toString()};
            for(const auto &n:e["synonyms"].toArray())titles<<n.toString();
            const auto id=e["id"].toInteger();
            if(id>0)consider("anilist:"+QString::number(id),titles);
        }
    }else if(provider=="cinemeta"){
        static const QRegularExpression imdb("^tt[0-9]{6,12}$");
        for(const auto &v:root["metas"].toArray()){
            const auto e=v.toObject();
            const auto id=e["id"].toString();
            if((series&&e["type"].toString()!="series")||!imdb.match(id).hasMatch())continue;
            consider("imdb:"+id,{e["name"].toString()});
        }
    }
    return hits.size()==1?hits.first():QString();
}
