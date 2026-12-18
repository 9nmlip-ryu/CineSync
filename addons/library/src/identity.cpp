#include "titles.h"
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
}
