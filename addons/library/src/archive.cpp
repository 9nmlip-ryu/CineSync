#include "archive.h"
#include "about.h"
#include "diary.h"
#include "library.h"
#include "organize.h"
#include "titles.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>

namespace {
// What the pages need to show an episode, and what tells the file when it comes back.
QVariantMap slim(const QVariantMap &row){
    static const QStringList fields{"ident","path","sample","bytes","filename","folder","ancestor","title","work","ep",
        "customTitle","customEpisode","numberedFilm","seriesName","displayTitle","bilingualTitle","groupId","year","edition",
        "category","aliases","countries","autoId","providerId","providerIds","quality","duration","sub","episodeTitle"};
    QVariantMap out;
    for(const auto &field:fields)if(const auto v=row.value(field);v.isValid()&&!v.isNull()&&v!=QVariant(QString()))out[field]=v;
    // Read back from the file they are lists of anything.
    for(const auto &field:{"aliases","countries","providerIds"})if(out.contains(field))out[field]=QVariantList(row.value(field).toList());
    out["bytes"]=row["bytes"].toString();
    return out;
}
QStringList idsOf(const QVariantMap &row){
    auto ids=row["providerIds"].toStringList();
    ids<<row["autoId"].toString()<<row["providerId"].toString();
    ids.removeIf([](const QString &id){return !Titles::validId(id);});
    ids.removeDuplicates();
    return ids;
}
bool under(const QString &path,const QStringList &roots){
    for(const auto &root:roots)
        if(!path.compare(root,Qt::CaseInsensitive)||path.startsWith(root.endsWith('/')?root:root+"/",Qt::CaseInsensitive))return true;
    return false;
}
// Films and shows have numbers of their own in most catalogues.
QString scope(const QString &key,const QVariantMap &row){return key.startsWith("film/")?"film/"+row["year"].toString()+"/":QString("series/");}
}

struct Archive::Work {
    QVariantList rows;
    QSet<int> ids;
};

Archive::Archive(Library *owner):QObject(owner),lib(owner){
    pool.setMaxThreadCount(1);pool.setThreadPriority(QThread::LowestPriority);
    load();
    connect(lib,&Library::statesChanged,this,[this]{review();});
    connect(lib,&Library::aboutChanged,this,[this](const QString &key){if(waiting.contains(key))tryLog(key);});
}
Archive::~Archive(){stop();}
void Archive::stop(){ended=true;pool.clear();pool.waitForDone();}
QString Archive::file()const{return lib->home+"/archive.json";}
QString Archive::folder(const QString &key)const{return lib->home+"/art/"+pathKey(key)+"/";}

void Archive::load(){
    QFile in(file());
    if(!in.open(QFile::ReadOnly))return;
    const auto root=QJsonDocument::fromJson(in.readAll()).object();
    logRead=root["log"].toBool();
    for(const auto &key:root["waiting"].toArray())waiting<<key.toString();
    const auto works=root["works"].toObject();
    for(auto it=works.begin();it!=works.end();++it){
        const auto one=it->toObject();
        records[it.key()]={one["by"].toString(),one["at"].toInteger(),one["art"].toObject().toVariantMap(),one["rows"].toArray().toVariantList()};
    }
}
void Archive::save(){
    QJsonObject works;
    for(auto it=records.cbegin();it!=records.cend();++it)
        works[it.key()]=QJsonObject{{"by",it->by},{"at",it->at},{"art",QJsonObject::fromVariantMap(it->art)},{"rows",QJsonArray::fromVariantList(it->rows)}};
    QSaveFile out(file());
    if(!out.open(QFile::WriteOnly))return;
    out.write(QJsonDocument(QJsonObject{{"version",1},{"log",logRead},{"waiting",QJsonArray::fromStringList(waiting.values())},{"works",works}}).toJson(QJsonDocument::Compact));
    out.commit();
}
QVariantMap Archive::works()const{
    QVariantMap out;
    for(auto it=records.cbegin();it!=records.cend();++it)
        if(it->by!="no")out[it.key()]=QVariantMap{{"at",it->at},{"by",it->by},{"gone",gone.contains(it.key())}};
    return out;
}
QString Archive::title(const QString &key)const{
    const auto it=records.constFind(key);
    return it==records.cend()||it->rows.isEmpty()?QString():it->rows.first().toMap()["work"].toString();
}
QStringList Archive::catalogue(const QString &key)const{
    const auto it=records.constFind(key);
    const auto rows=it==records.cend()?logged.value(key):it->rows;
    return rows.isEmpty()?QStringList():idsOf(rows.first().toMap());
}
bool Archive::seen(const QVariantMap &row)const{
    const auto known=row.constFind("seen");
    if(known!=row.cend())return known->toBool();
    return lib->prefs.value("items/"+row["ident"].toString()+"/seen").toBool();
}

// ---- when a work is seen to its end ------------------------------------------------------
bool Archive::ruled(const QString &key)const{
    lib->prefs.beginGroup("tracking/rules");
    const auto rules=lib->prefs.childKeys();
    bool found=false;
    for(const auto &id:rules)if(lib->prefs.value(id).toMap()["group"]==key){found=true;break;}
    lib->prefs.endGroup();
    return found;
}
bool Archive::finished(const QString &key,const QVariantList &rows)const{
    const auto said=lib->watchStates().value(key).toString();
    if(!said.isEmpty())return said=="done";
    if(rows.isEmpty())return false;
    if(key.startsWith("film/"))return std::any_of(rows.cbegin(),rows.cend(),[this](const auto &v){return seen(v.toMap());});
    // Every episode once, whichever of its versions was seen. Specials do not count.
    QHash<QString,bool> episodes;
    for(const auto &v:rows){
        const auto row=v.toMap();
        const auto ep=row["ep"].toString();
        if(!ep.startsWith("S00",Qt::CaseInsensitive))episodes[ep]=episodes.value(ep)||seen(row);
    }
    if(episodes.isEmpty()||episodes.values().contains(false))return false;
    // The files at hand may be a part of the show only.
    const int all=lib->aboutOf(key)["episodes"].toInt();
    return all>0?episodes.size()>=all:!ruled(key);
}

// ---- the works there are -----------------------------------------------------------------
void Archive::review(const QList<QVariantMap> &lost){
    if(ended)return;
    QHash<QString,Work> here;
    for(const auto &item:std::as_const(lib->viewRows)){
        const auto &row=item.view;
        auto &work=here[row.value("groupId").toString()];
        work.ids<<row.value("ident").toInt();
        if(!row.contains("extraKind"))work.rows<<row;
    }
    const auto before=records;
    const auto were=gone;
    join(here);
    for(auto it=here.cbegin();it!=here.cend();++it){
        if(it->rows.isEmpty())continue;
        auto found=records.find(it.key());
        if(found!=records.end()&&found->by=="no")continue;
        if(found==records.end()){
            if(!finished(it.key(),it->rows))continue;
            found=records.insert(it.key(),{"seen",QDateTime::currentSecsSinceEpoch(),{},{}});
        }
        // One row for every episode. Those whose file is gone already stay.
        QMap<QString,QVariantMap> kept;
        for(const auto &v:std::as_const(found->rows)){const auto row=v.toMap();kept[row["ep"].toString()]=row;}
        QMap<QString,QVariantMap> now;
        for(const auto &v:it->rows){
            const auto row=v.toMap();
            auto &best=now[row["ep"].toString()];
            if(best.isEmpty()||(!seen(best)&&seen(row))||(seen(best)==seen(row)&&row["ident"].toInt()<best["ident"].toInt()))best=row;
        }
        bool unseen=false;
        for(auto one=now.begin();one!=now.end();++one){
            const auto old=kept.value(one.key());
            // Loaded once more: what was seen stays seen.
            if(!old.isEmpty()&&!it->ids.contains(old["ident"].toInt())&&seen(old)&&!seen(*one)){
                const int id=(*one)["ident"].toInt();
                lib->prefs.setValue("items/"+QString::number(id)+"/seen",true);
                auto &view=lib->viewRows[id].view;
                view["seen"]=true;view["badge"]="已看";view["_revision"]=++lib->rowRevision;
            }else if(!old.isEmpty()&&!seen(*one))unseen=true;
            kept[one.key()]=slim(*one);
        }
        if(found->by=="seen"&&unseen&&!finished(it.key(),it->rows)){records.erase(found);continue;}
        found->rows.clear();
        for(const auto &row:std::as_const(kept))found->rows<<row;
        keepPictures(it.key(),*found);
    }
    gone.clear();
    for(auto it=records.begin();it!=records.end();){
        if(here.contains(it.key())){++it;continue;}
        if(it->by=="no"){it=records.erase(it);continue;}
        gone<<it.key();++it;
    }
    // The files went away and nothing says that the work should stay.
    QMap<QString,QVariantList> dropped;
    QSet<int> ids;
    for(const auto &work:std::as_const(here))ids|=work.ids;
    for(const auto &row:lost){
        const auto key=row["groupId"].toString();
        if(key.isEmpty()||here.contains(key)||records.contains(key)||before.contains(key)||row.contains("extraKind")||row["omitted"].toBool()||
           row["offline"].toBool()||ids.contains(row["ident"].toInt())||!under(row["path"].toString(),lib->indexedRoots)||
           lib->prefs.value("items/"+row["ident"].toString()+"/hidden").toBool())continue;
        dropped[key]<<slim(row);
    }
    if(!dropped.isEmpty())offer(dropped);
    locate();
    if(records!=before)save();
    if(gone!=were)addPictures();
    if(records!=before||gone!=were)emit changed();
}
// A work may be filed under another name now, or its files came back under one.
void Archive::join(const QHash<QString,Work> &here){
    QStringList alone;
    for(auto it=records.cbegin();it!=records.cend();++it)if(!here.contains(it.key()))alone<<it.key();
    if(alone.isEmpty())return;
    QHash<int,QString> byId;
    QHash<QString,QString> bySample,byNumber;
    for(auto it=here.cbegin();it!=here.cend();++it){
        for(int id:it->ids)byId[id]=it.key();
        for(const auto &v:it->rows){
            const auto row=v.toMap();
            if(const auto sample=row["sample"].toString();!sample.isEmpty())bySample[sample+"|"+row["bytes"].toString()]=it.key();
        }
        if(!it->rows.isEmpty()){
            const auto row=it->rows.first().toMap();
            for(const auto &id:idsOf(row))byNumber[scope(it.key(),row)+id]=it.key();
        }
    }
    for(const auto &key:std::as_const(alone)){
        const auto old=records.value(key);
        QString to;
        for(const auto &v:old.rows){
            const auto row=v.toMap();
            to=byId.value(row["ident"].toInt());
            if(to.isEmpty()&&!row["sample"].toString().isEmpty())to=bySample.value(row["sample"].toString()+"|"+row["bytes"].toString());
            if(!to.isEmpty())break;
        }
        if(to.isEmpty()&&!old.rows.isEmpty())for(const auto &id:idsOf(old.rows.first().toMap()))if(to.isEmpty())to=byNumber.value(scope(key,old.rows.first().toMap())+id);
        if(to.isEmpty())continue;
        records.remove(key);
        if(!records.contains(to)){auto moved=old;moved.art.clear();records[to]=moved;}
        const auto said=lib->watchStates().value(key).toString();
        if(!said.isEmpty()&&!lib->watchStates().contains(to)){
            const QSignalBlocker quiet(lib);
            lib->setWatchState(to,said);
        }
    }
}

// ---- pictures ----------------------------------------------------------------------------
// Pictures that were found online stay where they are. One that lay beside the film would go
// away with it, so there is a copy.
bool Archive::keepPictures(const QString &key,Record &record){
    const auto art=lib->pictures.value(key).toMap();
    const auto dir=folder(key);
    bool different=false;
    for(const QString kind:{"poster","banner","logo","thumb"}){
        const auto path=QUrl(art[kind].toString()).toLocalFile();
        if(path.isEmpty())continue;
        const QFileInfo info(path);
        const bool own=QDir::cleanPath(info.absolutePath())==QDir::cleanPath(QFileInfo(dir+"x").absolutePath());
        const auto name=own?info.fileName():kind+"-kept-"+pathKey(path).left(12)+"."+info.suffix().toLower();
        if(record.art[kind]==name)continue;
        record.art[kind]=name;different=true;
        if(!own)pool.start([path,dir,name]{
            if(QFileInfo::exists(dir+name)||QFileInfo(path).size()>40*1024*1024)return;
            QDir().mkpath(dir);
            const auto part=dir+name+".part";
            QFile::remove(part);
            if(!QFile::copy(path,part)||!QFile::rename(part,dir+name))QFile::remove(part);
        });
    }
    return different;
}
void Archive::addPictures(){
    bool different=false;
    for(const auto &key:std::as_const(gone)){
        const auto dir=folder(key);
        const auto &record=records[key];
        auto entry=lib->pictures.value(key).toMap();
        const auto before=entry;
        const auto files=QDir(dir).entryList({"*.png","*.jpg","*.jpeg","*.webp"},QDir::Files,QDir::Time);
        for(const QString kind:{"poster","banner","logo","thumb"}){
            if(QFileInfo::exists(QUrl(entry[kind].toString()).toLocalFile()))continue;
            entry.remove(kind);
            QString name=files.contains(kind+"-user.png")?kind+"-user.png":files.contains(record.art[kind].toString())?record.art[kind].toString():QString();
            for(const QString way:{"-verified-","-kept-","-auto","-scene"})for(const auto &f:files)if(name.isEmpty()&&f.startsWith(kind+way))name=f;
            if(!name.isEmpty())entry[kind]=QUrl::fromLocalFile(dir+name).toString();
        }
        if(entry!=before||!lib->pictures.contains(key)){lib->pictures[key]=entry;different=true;}
        if(entry.contains("poster")||record.rows.isEmpty())continue;
        const auto row=record.rows.first().toMap();
        const auto ids=idsOf(row);
        lib->queueArtwork(key,row["work"].toString(),row["year"].toString(),row["category"]=="动画",!key.startsWith("film/"),ids.value(0));
    }
    if(different)emit lib->artChanged();
}

// ---- works without files -----------------------------------------------------------------
// A directory that was taken out of the library still has its films: those are not gone.
void Archive::locate(){
    if(lib->indexedRoots!=knownRoots){knownRoots=lib->indexedRoots;elsewhere.clear();}
    QHash<QString,QString> ask;
    for(const auto &key:std::as_const(gone)){
        if(elsewhere.contains(key))continue;
        const auto &rows=records[key].rows;
        const auto path=rows.isEmpty()?QString():rows.first().toMap()["path"].toString();
        if(path.isEmpty()||under(path,knownRoots))elsewhere[key]=false;
        else{elsewhere[key]=true;ask[key]=path;}
    }
    if(ask.isEmpty())return;
    pool.start([this,ask,roots=knownRoots]{
        QStringList missing;
        for(auto it=ask.cbegin();it!=ask.cend();++it)if(!QFileInfo::exists(it.value()))missing<<it.key();
        QMetaObject::invokeMethod(this,[this,missing,roots]{
            if(ended||missing.isEmpty()||roots!=knownRoots)return;
            for(const auto &key:missing)elsewhere[key]=false;
            publish();
        },Qt::QueuedConnection);
    });
}
QVariantList Archive::rows(){
    QVariantList out;
    QHash<int,QPair<QVariantMap,quint64>> next;
    for(const auto &key:std::as_const(gone)){
        if(elsewhere.value(key))continue;
        const auto name=lib->prefs.value("work/"+pathKey(key)+"/displayName").toString();
        for(const auto &v:std::as_const(records[key].rows)){
            auto row=v.toMap();
            const int id=row["ident"].toInt();
            const auto item="items/"+QString::number(id)+"/";
            row["groupId"]=key;row["absent"]=true;
            if(!name.isEmpty())row["displayTitle"]=name;
            row["seen"]=lib->prefs.value(item+"seen").toBool();
            row["played"]=lib->prefs.value(item+"played",0);
            row["favorite"]=lib->prefs.value(item+"favorite").toBool();
            const auto last=shown.value(id);
            const auto revision=last.first==row?last.second:++lib->rowRevision;
            next[id]={row,revision};
            row["_revision"]=revision;
            out<<row;
        }
    }
    shown=next;
    return out;
}
void Archive::publish(){
    if(ended)return;
    lib->filterRows();emit lib->moviesChanged();emit lib->updated();emit changed();
}
bool Archive::mark(const QString &key,bool on){
    if(!gone.contains(key))return false;
    for(const auto &v:std::as_const(records[key].rows))lib->prefs.setValue("items/"+v.toMap()["ident"].toString()+"/seen",on);
    publish();
    return true;
}

// ---- by hand -----------------------------------------------------------------------------
void Archive::set(const QString &key,bool on){
    if(ended||key.isEmpty()||key.startsWith("web/"))return;
    const auto it=records.constFind(key);
    const bool had=it!=records.cend()&&it->by!="no";
    if(on==had)return;
    if(!on&&gone.contains(key)){
        const auto name=title(key);
        const auto back=drop(key);
        lib->offerUndo("已删除“"+name+"”的归档记录，观影日历不变",[back]{back();return true;},6000);
        publish();
        return;
    }
    auto record=records.value(key);
    record.by=on?"hand":"no";record.at=QDateTime::currentSecsSinceEpoch();
    if(!on)record.rows.clear();
    records[key]=record;
    review();save();emit changed();
}
std::function<void()> Archive::drop(const QString &key){
    if(!records.contains(key))return []{};
    const auto old=records.take(key);
    gone.removeAll(key);save();emit changed();
    return [this,key,old]{
        if(records.contains(key))return;
        records[key]=old;save();review();publish();
    };
}
// Works that were not seen to the end go with their files, unless the owner says otherwise.
void Archive::offer(const QMap<QString,QVariantList> &lost){
    const auto name=lost.first().first().toMap()["displayTitle"].toString();
    lib->offerUndo(lost.size()==1?"“"+name+"”的文件已删除":QString("%1 部作品的文件已删除").arg(lost.size()),[this,lost]{
        const auto now=QDateTime::currentSecsSinceEpoch();
        for(auto it=lost.cbegin();it!=lost.cend();++it)if(!records.contains(it.key()))records[it.key()]={"hand",now,{},it.value()};
        save();review();publish();
        return true;
    },20000,"保留到归档");
}

// ---- what was seen before there was an archive -------------------------------------------
void Archive::readLog(){
    if(ended||reading)return;
    reading=true;
    if(!logRead)logged=lib->journal->finishedWorks();
    else if(!waiting.isEmpty()){
        logged=lib->journal->finishedWorks();
        logged.removeIf([this](auto it){return !waiting.contains(it.key());});
    }
    if(!logRead){
        logRead=true;
        QSet<int> ids;
        QSet<QString> numbers;
        for(const auto &item:std::as_const(lib->viewRows)){
            ids<<item.view["ident"].toInt();
            for(const auto &id:idsOf(item.view))numbers<<scope(item.view["groupId"].toString(),item.view)+id;
        }
        logged.removeIf([&](auto it){
            if(records.contains(it.key()))return true;
            for(const auto &v:it.value()){
                const auto row=v.toMap();
                if(ids.contains(row["ident"].toInt())||lib->prefs.value("items/"+row["ident"].toString()+"/hidden").toBool())return true;
                for(const auto &id:idsOf(row))if(numbers.contains(scope(it.key(),row)+id))return true;
            }
            waiting<<it.key();
            return false;
        });
        save();
    }
    // What needs a catalogue is asked for one after the other.
    int turn=0;
    for(const auto &key:waiting.values())if(!tryLog(key))QTimer::singleShot(1500*turn++,this,[this,key]{if(!ended&&waiting.contains(key))lib->needAbout(key);});
}
// A film is seen or not. Of a show the log has the episodes, and a catalogue how many there
// are. False while that is not known.
bool Archive::tryLog(const QString &key){
    const auto rows=logged.value(key);
    const bool film=key.startsWith("film/");
    const auto said=lib->watchStates().value(key).toString();
    const auto about=lib->aboutOf(key);
    if(!film&&said.isEmpty()&&about.isEmpty()&&!rows.isEmpty())return false;
    const int all=about["episodes"].toInt();
    waiting.remove(key);logged.remove(key);
    if(!rows.isEmpty()&&!records.contains(key)&&(said=="done"||(said.isEmpty()&&(film||(all>0&&rows.size()>=all))))){
        qint64 at=0;
        for(const auto &v:rows){
            const auto row=v.toMap();
            at=qMax(at,row["at"].toLongLong());
            lib->prefs.setValue("items/"+row["ident"].toString()+"/seen",true);
        }
        records[key]={"seen",at,{},rows};
        save();review();publish();
    }else save();
    return true;
}
