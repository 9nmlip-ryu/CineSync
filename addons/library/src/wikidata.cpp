#include "library.h"
#include "titles.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

namespace {
QString property(const QString &id,bool series){
    return id.startsWith("imdb:")?"P345":series?"P4983":"P4947";
}
QStringList claims(const QJsonObject &entity,const QString &key){
    QStringList values;
    for(const auto &c:entity["claims"].toObject()[key].toArray()){
        const auto claim=c.toObject();
        if(claim["rank"]=="deprecated")continue;
        auto v=claim["mainsnak"].toObject()["datavalue"].toObject()["value"];
        auto s=v.toString();
        if(key=="P1476")s=v.toObject()["text"].toString().simplified();
        if(key=="P31"||key=="P495"||key=="P364")s=v.toObject()["id"].toString();
        if(key=="P577"&&v.toObject()["precision"].toInt()>=9){
            const auto date=v.toObject()["time"].toString();
            if(date.startsWith('+'))s=date.mid(1,4);
        }
        if(!s.isEmpty()&&!values.contains(s))values<<s;
    }
    return values;
}
const QString api="https://www.wikidata.org/w/api.php?format=json&";
QUrl searchUrl(const QVariantMap &q){
    const auto id=q["id"].toString();
    if(id.isEmpty()){
        const auto lang=q["english"].toBool()?"en":"zh";
        return QUrl::fromEncoded(api.toLatin1()+"action=wbsearchentities&language="+lang+"&type=item&limit=15&search="+
            QUrl::toPercentEncoding(Titles::convert(q["name"].toString())));
    }
    auto statement="haswbstatement:"+property(id,q["series"].toBool())+"="+id.section(':',1);
    return QUrl::fromEncoded(api.toLatin1()+"action=query&list=search&srnamespace=0&srlimit=15&srsearch="+QUrl::toPercentEncoding(statement));
}
}
QVariantMap Titles::identityQuery(const QVariantMap &row){
    if(row["skipGrouping"].toBool()||row.contains("extraLabel")||row["omitted"].toBool())return {};
    const bool series=!row["ep"].toString().isEmpty();
    const auto year=row["year"].toString();
    auto ids=row["providerIds"].toStringList();
    ids<<row["providerId"].toString()<<row["autoId"].toString();
    ids.removeDuplicates();
    ids.removeIf([](const auto &v){return !validId(v)||(!v.startsWith("imdb:")&&!v.startsWith("tmdb:"));});
    if(ids.size()>1)return {};
    if(!ids.isEmpty())return {{"id",ids.first()},{"series",series},{"year",year}};
    if(!row["autoId"].toString().isEmpty()||!row["autoOriginal"].toString().isEmpty()||
       !row["nfoOriginal"].toString().isEmpty()||year.size()!=4||year.toInt()<1800)return {};
    // Only send a parsed title. Reject paths, URLs, release labels and file suffixes.
    const auto name=row["title"].toString().simplified();
    static const QRegularExpression safe(R"(^[\p{Han}\p{N} A-Za-z·，。《》：!！'"()（）-]{1,64}$)");
    static const QRegularExpression han(R"(\p{Han})");
    if(!safe.match(name).hasMatch())return {};
    if(!han.match(name).hasMatch()){
        static const QRegularExpression plain(R"((?i)^[a-z][a-z0-9'() -]{2,63}$)");
        static const QRegularExpression release(R"((?i)\b(?:[48]k|(?:480|720|1080|2160)[pi]|web|hevc|avc|bluray|dts|remux|[xh]26[45]|s\d+e\d+)\b)");
        if(!plain.match(name).hasMatch()||release.match(name).hasMatch())return {};
        return {{"name",name},{"year",year},{"series",series},{"english",true}};
    }
    return {{"name",name},{"year",year},{"series",series}};
}
QVariantMap Titles::wikiRecord(const QVariantMap &query,const QJsonObject &entities){
    const bool series=query["series"].toBool();
    const QString id=query["id"].toString(),name=key(query["name"].toString());
    const int year=query["year"].toInt();
    if(id.isEmpty()&&(name.isEmpty()||!year))return {};
    // Conservative allow-list of film and series classes including feature,
    // animated, documentary and television films. Never accept a TV episode.
    static const QSet<QString> movie{"Q11424","Q24869","Q202866","Q506240","Q93204"};
    static const QSet<QString> tv{"Q5398426","Q1259759"};
    QVariantMap selected;
    for(const auto &value:entities){
        auto e=value.toObject();
        const auto types=claims(e,"P31");
        if(!std::any_of(types.cbegin(),types.cend(),[&](auto t){return (series?tv:movie).contains(t);}))continue;
        QStringList names;QString original;
        for(const QString lang:{"zh-hans","zh-cn","zh","zh-hant","zh-tw","en"}){
            auto label=e["labels"].toObject()[lang].toObject()["value"].toString().simplified();
            // A localized label alone cannot establish the original language or title.
            if(!label.isEmpty())names<<label;
        }
        auto originals=claims(e,"P1476");
        if(originals.size()==1){original=originals.first();names<<original;}
        QStringList countries;
        static const QMap<QString,QString> region{{"Q142","法国"},{"Q30","美国"},{"Q17","日本"},{"Q148","中国"},{"Q145","英国"},{"Q183","德国"},{"Q16","加拿大"},{"Q884","韩国"},{"Q38","意大利"},{"Q408","澳大利亚"}};
        for(auto c:claims(e,"P495"))countries<<region.value(c,c);
        const auto aliases=e["aliases"].toObject();
        for(const auto &group:aliases)for(auto a:group.toArray()){
            const auto term=a.toObject()["value"].toString().simplified();
            if(!term.isEmpty())names<<term;
        }
        names.removeDuplicates();
        if(names.isEmpty())continue;
        auto years=claims(e,"P577");years.sort();
        if(id.isEmpty()){
            if(years.isEmpty()||qAbs(years.first().toInt()-year)>1||
               !std::any_of(names.cbegin(),names.cend(),[&](auto n){return key(n)==name;}))continue;
            if(!selected.isEmpty())return {};
        }
        const auto im=claims(e,"P345"),tm=claims(e,series?"P4983":"P4947");
        if(!id.isEmpty()&&!claims(e,property(id,series)).contains(id.section(':',1)))continue;
        if(!selected.isEmpty()||im.size()!=1||tm.size()>1)return {};
        const auto imdb="imdb:"+im.first(),tmdb="tmdb:"+tm.value(0);
        if(!validId(imdb)||(!tm.isEmpty()&&!validId(tmdb)))return {};
        QStringList ids{imdb};if(!tm.isEmpty())ids<<tmdb;
        const auto localYear=year?QString::number(year):years.value(0);
        if(!series&&localYear.isEmpty())return {};
        if(!name.isEmpty())names.prepend(query["name"].toString());
        selected={{"providerId",imdb},{"providerIds",ids},{"names",names},{"original",original},
                  {"year",localYear},{"series",series},{"source","wikidata"},{"countries",countries},{"languages",claims(e,"P364")},{"basis",id.isEmpty()?"名称、类型与年份":"来源编号与类型"}};
    }
    return selected;
}
bool Library::canResolveIdentity()const{
    return started&&!offlineTransfers&&!quitting&&!draining&&autoArtwork()
        &&prefs.value("search/translate",true).toBool();
}
void Library::queueIdentities(){
    identityQueue.clear();
    if(!canResolveIdentity())return;
    QSettings cache(home+"/titles.ini",QSettings::IniFormat);
    const auto now=QDateTime::currentSecsSinceEpoch();
    for(const auto &v:std::as_const(library)){
        const auto row=v.toMap();
        if(prefs.value("items/"+row["ident"].toString()+"/hidden").toBool())continue;
        const auto q=Titles::identityQuery(row);
        if(q.isEmpty())continue;
        const auto k="lookup/"+pathKey(QString::fromUtf8(QJsonDocument::fromVariant(q).toJson(QJsonDocument::Compact)));
        if(cache.value(k).toLongLong()<=now)identityQueue.insert(k,q);
    }
    if(!identityBusy)resolveNextIdentity();
}
void Library::endIdentity(const QString &key,const QVariantMap &info,bool cache){
    identityQueue.remove(key);
    if(cache&&canResolveIdentity()){
        if(!info.isEmpty())rememberTitle(info);
        QSettings index(home+"/titles.ini",QSettings::IniFormat);
        index.setValue(key,QDateTime::currentSecsSinceEpoch()+(info.isEmpty()?86400*3:86400*90));
    }
    QTimer::singleShot(cache?1500:6000,this,[this]{identityBusy=false;resolveNextIdentity();});
}
void Library::resolveNextIdentity(){
    if(identityBusy||identityQueue.isEmpty()||!canResolveIdentity())return;
    const auto key=identityQueue.firstKey();
    const auto query=identityQueue.value(key);
    identityBusy=true;
    fetch(searchUrl(query),256*1024,[=,this](QByteArray data,QString error){
        const auto result=QJsonDocument::fromJson(data).object();
        const bool byName=query["id"].toString().isEmpty();
        const auto list=byName?result["search"]:result["query"].toObject()["search"];
        if(!error.isEmpty()||!list.isArray()||!canResolveIdentity()||!identityQueue.contains(key))
            return endIdentity(key,{},false);
        // A truncated result set cannot establish uniqueness.
        if(result.contains("continue")||result.contains("search-continue"))return endIdentity(key,{},true);
        static const QRegularExpression valid("^Q[1-9][0-9]{0,11}$");
        QStringList ids;
        for(auto v:list.toArray()){
            auto id=v.toObject()[byName?"id":"title"].toString();
            if(!valid.match(id).hasMatch()||ids.size()>=15)return endIdentity(key,{},false);
            ids<<id;
        }
        if(ids.isEmpty())return endIdentity(key,{},true);
        const QUrl url(api+"action=wbgetentities&props=labels|aliases|claims&languages=zh|zh-hans|zh-cn|zh-hant|zh-tw|en&ids="+ids.join('|'));
        fetch(url,4*1024*1024,[=,this](QByteArray body,QString failure){
            const auto entities=QJsonDocument::fromJson(body).object()["entities"].toObject();
            if(!failure.isEmpty()||!identityQueue.contains(key)||!canResolveIdentity())return endIdentity(key,{},false);
            for(const auto &id:ids)if(!entities.contains(id)||entities[id].toObject().contains("missing"))
                return endIdentity(key,{},false);
            endIdentity(key,Titles::wikiRecord(query,entities),true);
        });
    });
}
