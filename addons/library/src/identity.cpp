#include "titles.h"
#include "organize.h"
#include <QRegularExpression>
#include <QSet>
#include <QMap>

namespace Titles {
bool validId(const QString &id){
    static const QRegularExpression re(R"(\A(?:imdb:tt[0-9]{6,12}|(?:tmdb|tvdb|anilist|bangumi):[1-9][0-9]{0,11})\z)");
    return re.match(id).hasMatch();
}
void matchKeys(QVariantMap &r){
    QStringList ids,names;
    auto addId=[&](const QString &id){if(validId(id)&&!ids.contains(id))ids<<id;};
    auto addName=[&](const QString &name){
        const auto n=key(name);
        if(!n.isEmpty()&&!names.contains(n))names<<n;
    };
    for(auto field:{"autoId","providerId","groupRef"})addId(r.value(field).toString());
    for(const auto &id:r.value("providerIds").toStringList())addId(id);
    for(auto field:{"work","displayTitle","autoOriginal","title"})addName(r.value(field).toString());
    for(const auto &name:r.value("aliases").toStringList())addName(name);
    r["matchIds"]=ids;r["matchNames"]=names;
}
QString stripIds(QString name,QStringList &ids){
    static const QRegularExpression tags(R"((?i)[\[{【]\s*(tmdb|imdb|tvdb|bangumi|bgm|anilist)(?:id)?[\s:=_-]+((?:tt)?[0-9]{1,12})\s*[\]}】])");
    auto it=tags.globalMatch(name);
    QString clean;qsizetype pos=0;
    while(it.hasNext()){
        auto m=it.next();
        auto type=m.captured(1).toLower();
        auto id=(type=="bgm"?"bangumi":type)+":"+m.captured(2).toLower();
        if(!validId(id))continue;
        clean+=name.mid(pos,m.capturedStart()-pos);
        pos=m.capturedEnd();
        if(!ids.contains(id))ids<<id;
    }
    return (clean+name.mid(pos)).simplified();
}

// Only explicit co-occurrence may bridge namespaces. Reject the entire
// connected component if it would merge distinct IDs from one database.
void reconcile(QVariantList &rows,QVariantList &refs){
    QHash<QString,QSet<QString>> edges;
    QHash<QString,QString> canonical;
    auto scope=[](const QVariantMap &v){
        return v.value("series",!v["ep"].toString().isEmpty()).toBool()?QString("s/"):QString("m/");
    };
    auto idsFor=[](const QVariantMap &r){
        auto ids=r["providerIds"].toStringList();
        auto primary=r["providerId"].toString();
        if(validId(primary))ids.prepend(primary);
        ids.removeDuplicates();ids.removeIf([](const auto &id){return !validId(id);});
        return ids;
    };
    auto connect=[&](const QVariantList &list){
        for(const auto &v:list){
            auto r=v.toMap();const auto ids=idsFor(r);
            if(ids.size()<2)continue;
            const auto prefix=scope(r),first=prefix+ids.first();
            for(const auto &id:ids){
                edges[first].insert(prefix+id);edges[prefix+id].insert(first);
            }
        }
    };
    connect(rows);connect(refs);
    QSet<QString> visited;
    for(auto it=edges.cbegin();it!=edges.cend();++it){
        if(visited.contains(it.key()))continue;
        QStringList todo{it.key()},members;
        QMap<QString,QString> known;bool conflict=false;
        while(!todo.isEmpty()){
            const auto next=todo.takeLast();
            if(visited.contains(next))continue;
            visited.insert(next);members<<next;
            const auto id=next.mid(2),type=id.section(':',0,0);
            if(known.contains(type)&&known[type]!=id)conflict=true;
            known[type]=id;
            todo.append(edges.value(next).values());
        }
        if(!conflict)for(QString type:{"tmdb","tvdb","imdb","anilist","bangumi"})if(known.contains(type)){
            for(const auto &member:members)canonical[member]=known[type];
            break;
        }
    }
    auto normalize=[&](QVariantList &list){
        for(auto &v:list){
            auto r=v.toMap();const auto ids=idsFor(r);
            if(ids.isEmpty())continue;
            r["providerId"]=canonical.value(scope(r)+ids.first(),ids.first());v=r;
        }
    };
    normalize(rows);normalize(refs);
    // Fill a missing movie year only when all evidence for the ID agrees.
    QHash<QString,QSet<QString>> years;
    for(const auto &v:rows+refs){
        const auto r=v.toMap();const auto id=r["providerId"].toString(),year=r["year"].toString();
        if(validId(id)&&scope(r)=="m/"&&year.size()==4)years[id].insert(year);
    }
    for(auto &v:rows){
        auto r=v.toMap();const auto options=years.value(r["providerId"].toString());
        if(scope(r)=="m/"&&options.size()==1&&r["year"].toString().isEmpty()){
            r["year"]=*options.cbegin();v=r;
        }
    }
}

// View-only grouping. Keep raw years, provider IDs and filenames intact.
// Never bridge chains of adjacent years (or merge a remake via an undated file).
void groupFilms(QVariantList &rows){
    struct Film {
        QString id;
        int year=0;
        QSet<QString> keys;
        QList<double> lengths;
        QList<int> rows;
    };
    QMap<QString,Film> films;
    QHash<QString,QSet<QString>> known;
    for(int i=0;i<rows.size();++i){
        const auto row=rows[i].toMap();
        if(row["skipGrouping"].toBool()||!row["ep"].toString().isEmpty()||row.contains("extraLabel"))continue;
        auto title=row["autoWork"].toString();
        if(title.isEmpty())title=row["title"].toString();
        if(key(title).isEmpty())continue;
        auto year=row["autoYear"].toString();if(year.isEmpty())year=row["year"].toString();
        const auto id=row["autoId"].toString(),group=workKey(id.isEmpty()?title:"@"+id,false,year);
        auto &f=films[group];f.id=id;f.year=year.toInt();f.rows<<i;
        auto terms=row["aliases"].toStringList();
        terms<<title<<row["title"].toString()<<row["autoOriginal"].toString();
        for(const auto &v:terms){
            const auto k=key(v);
            if(k.isEmpty())continue;
            f.keys.insert(k);if(f.year)known[k].insert(group);
        }
        auto len=row["duration"].toDouble();if(len>0)f.lengths<<len;
    }
    auto candidates=[&](const Film &film){
        QSet<QString> result;
        for(const auto &k:film.keys)result.unite(known.value(k));
        return result;
    };
    auto compatible=[](const Film &a,const Film &b){
        if(!a.id.isEmpty()&&!b.id.isEmpty())return a.id==b.id;
        for(double x:a.lengths)for(double y:b.lengths)if(qAbs(x-y)<=120.)return true;
        return false;
    };
    QMap<QString,QSet<QString>> adjacent;
    for(auto i=films.cbegin();i!=films.cend();++i)if(i->year){
        for(const auto &k:candidates(i.value())){
            const auto &b=films.constFind(k).value();
            if(qAbs(i->year-b.year)==1&&compatible(i.value(),b))adjacent[i.key()].insert(k);
        }
    }
    QMap<QString,QString> target;
    for(auto i=adjacent.cbegin();i!=adjacent.cend();++i)if(i->size()==1){
        const auto other=*i->cbegin();
        if(adjacent.value(other).size()!=1)continue;
        const auto &a=films.constFind(i.key()).value(),&b=films.constFind(other).value();
        // Prefer a known provider and then the earlier release.
        if(a.id.isEmpty()!=b.id.isEmpty()?a.id.isEmpty():a.year>b.year)target[i.key()]=other;
    }
    for(auto i=films.cbegin();i!=films.cend();++i)if(!i->year){
        QSet<QString> options;
        for(const auto &k:candidates(i.value()))options.insert(target.value(k,k));
        if(options.size()!=1)continue;
        const auto k=*options.cbegin(),id=films.value(k).id;
        if(i->id.isEmpty()||i->id==id)target[i.key()]=k;
    }
    for(auto it=target.cbegin();it!=target.cend();++it){
        for(int i:films.value(it.key()).rows){
            auto r=rows[i].toMap();r["filmGroup"]=it.value();
            rows[i]=r;
        }
    }
}
}
