#include "titles.h"
#include "library.h"
#include "art_selection.h"
#include <QCoreApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QBuffer>
#include <QUrl>
#include <QNetworkInformation>

// Match the localized or original title, never simply the first search hit.
namespace {
QString normalizedTitle(QString title){
    const auto family=Titles::names(title);
    return Titles::key(family.value(0,title));
}
bool complete(const QVariantMap &entry){
    return entry.contains("poster")&&entry.contains("banner")&&!entry["needsRegion"].toBool()&&!entry["needsName"].toBool();
}
bool allowed(const QUrl &url,bool anime){
    if(!url.isValid()||url.scheme()!="https"||url.port(443)!=443||!url.userInfo().isEmpty())return false;
    if(anime)return url.host()=="s4.anilist.co"&&url.path().startsWith("/file/anilistcdn/media/anime/");
    return url.host()=="images.metahub.space"||url.host()=="live.metahub.space";
}
}

QVariantMap matchArtwork(QJsonArray items,QString title,QString year,bool anime,bool series,QVariantMap *metadata){
    if(metadata)metadata->clear();
    const auto query=normalizedTitle(title);
    if(query.isEmpty())return {};
    const auto type=series?"series":"movie";
    QMap<QString,QVariantMap> matches,records;
    for(auto v:items){
        auto item=v.toObject();
        QStringList aliases;
        QVariantMap urls;
        QString id;
        if(anime){
            auto format=item["format"].toString();
            if(format.isEmpty()||(series&&format=="MOVIE"))continue;
            if(!series&&year.size()==4&&item["seasonYear"].toInt()!=year.toInt())continue;
            auto names=item["title"].toObject();
            for(auto lang:{"romaji","english","native"})aliases<<names[lang].toString();
            for(auto s:item["synonyms"].toArray())aliases<<s.toString();
            auto cover=item["coverImage"].toObject();
            urls["poster"]=cover["extraLarge"].toString(cover["large"].toString());
            urls["banner"]=item["bannerImage"].toString();
            id=QString::number(item["id"].toInt());
            if(id=="0")continue;
        }else{
            if(item["type"]!=type)continue;
            if(!series&&year.size()==4&&item["releaseInfo"].toString().left(4)!=year)continue;
            aliases<<item["name"].toString();
            id=item["id"].toString();
            static const QRegularExpression imdb("^tt[0-9]{6,12}$");
            if(!imdb.match(id).hasMatch())continue;
            if(!item["poster"].toString().isEmpty())urls["poster"]="https://images.metahub.space/poster/medium/"+id+"/img";
            urls["banner"]=item["background"].toString();
        }
        if(std::none_of(aliases.cbegin(),aliases.cend(),[&](const QString &alias){return normalizedTitle(alias)==query;}))continue;
        for(auto key:urls.keys())if(!allowed(urls[key].toUrl(),anime))urls.remove(key);
        if(matches.contains(id)&&matches.value(id)!=urls)return {};
        matches.insert(id,urls);
        records[id]={{"providerId",(anime?"anilist:":"imdb:")+id},{"names",aliases},{"original",anime?item["title"].toObject()["native"].toString():QString()},{"series",series},{"year",year}};
        const auto country=item[anime?"countryOfOrigin":"country"].toString().simplified();
        if(!country.isEmpty()&&country.size()<160)records[id]["countries"]=country.split(QRegularExpression("[,，]\\s*"),Qt::SkipEmptyParts);
        records[id]["source"]=anime?"AniList":"Cinemeta";records[id]["basis"]="名称与类型唯一匹配";

    }
    if(metadata&&matches.size()==1)*metadata=records.first();
    return matches.size()==1?matches.first():QVariantMap{};
}

bool Library::autoArtwork()const{
    const auto app=QCoreApplication::instance();
    const bool offline=app->property("offlineArtwork").toBool();
    if(offline&&!app->property("labArtworkOptIn").toBool())return false;
    return installed("art")&&prefs.value(offline?"images/labAuto":"images/auto",!offline).toBool();
}
void Library::queueArtwork(QString key,QString title,QString year,bool animation,bool series,QString providerId){
    if(!autoArtwork()||lookedUp.contains("online/"+key)||complete(pictures.value(key).toMap()))return;
    title=title.simplified();
    static const QRegularExpression unsafe(R"((://|www\.|[\\?#&=]|^[A-Za-z]:|[\x00-\x1f]|^/|^[a-f0-9]{24,}$|^(menu|sample|trailer|bonus|正片|花絮)$))",QRegularExpression::CaseInsensitiveOption);
    if(title.isEmpty()||title.size()>120||unsafe.match(title).hasMatch()||title.count('/')>1)return;
    if(!Titles::validId(providerId))providerId.clear();
    artQueue[key]={{"providerId",providerId},{"name",title},{"year",year},{"anime",animation},{"series",series}};
    if(!artTimer.isActive()){
        connect(&artTimer,&QTimer::timeout,this,&Library::nextArtwork,Qt::UniqueConnection);
        artTimer.setSingleShot(true);artTimer.start(100);
    }
}
void Library::nextArtwork(){
    if(!autoArtwork()||quitting||draining){artQueue.clear();return;}
    if(recognizing){artTimer.start(1000);return;}
    if(!injectedNetwork){
        if(!observingNetwork){
            observingNetwork=true;
            if(!QNetworkInformation::instance())QNetworkInformation::loadDefaultBackend();
            if(auto net=QNetworkInformation::instance())
                connect(net,&QNetworkInformation::reachabilityChanged,this,[this](QNetworkInformation::Reachability status){
                    if(status!=QNetworkInformation::Reachability::Disconnected&&!artQueue.isEmpty()&&!quitting&&!draining)
                        artTimer.start(500);
                });
        }
        if(auto net=QNetworkInformation::instance();net&&net->reachability()==QNetworkInformation::Reachability::Disconnected){
            if(!artQueue.isEmpty())artTimer.start(30000);
            return;
        }
    }
    while(!artQueue.isEmpty()){
        // A large local library shouldn't make visible search results wait for
        // every background lookup. Keep the same rate limit for all sources.
        auto next=artQueue.find(focusedArt);
        if(next==artQueue.end()){
            next=artQueue.lowerBound("search/");
            if(next==artQueue.end()||!next.key().startsWith("search/"))next=artQueue.begin();
        }
        auto key=next.key();
        auto query=artQueue.take(key);
        if(!pictures.contains(key)||complete(pictures[key].toMap()))continue;
        lookedUp.insert("online/"+key);
        const auto id=query["providerId"].toString();
        if(query.contains("stamp"))localArtwork(key,query);
        else if(id.startsWith("bangumi:"))onlinePictures(key,query["name"].toString(),false,true,id);
        else if(id.startsWith("imdb:"))retrieveArtwork(key,query,false);
        else if(!apiToken.isEmpty())onlinePictures(key,query["name"].toString(),false,false,id);
        else retrieveArtwork(key,query,query["anime"].toBool());
        // Stagger lookups across a newly indexed library.
        artTimer.start(2250);
        break;
    }
}
void Library::retrieveArtwork(const QString &key,QVariantMap query,bool anime){
    if(!autoArtwork()||!pictures.contains(key)||complete(pictures[key].toMap()))return;
    const auto title=query["name"].toString();
    const bool series=query["series"].toBool();
    QUrl url;QByteArray payload;
    const auto ref=query["providerId"].toString();
    const bool exact=Titles::validId(ref)&&ref.startsWith("imdb:");
    if(exact){
        url=QUrl("https://v3-cinemeta.strem.io/meta/"+QString(series?"series/":"movie/")+ref.section(':',1)+".json");
    }else if(anime){
        url=QUrl("https://graphql.anilist.co");
        const auto body=QStringLiteral("query($s:String){Page(page:1,perPage:8){media(type:ANIME,search:$s,isAdult:false){id format seasonYear countryOfOrigin title{romaji english native} synonyms coverImage{large extraLarge} bannerImage}}}");
        payload=QJsonDocument(QJsonObject{{"query",body},{"variables",QJsonObject{{"s",title}}}}).toJson(QJsonDocument::Compact);
    }else{
        auto type=series?"series":"movie";
        url=QUrl::fromEncoded(QByteArray("https://v3-cinemeta.strem.io/catalog/")+type+"/top/search="+QUrl::toPercentEncoding(title)+".json");
    }
    auto retry=[this,key,query]{
        auto tag="retry/"+key;
        if(lookedUp.contains(tag))return;
        lookedUp.insert(tag);
        QTimer::singleShot(120000,this,[this,key,query]{
            if(!pictures.contains(key)||!autoArtwork()||complete(pictures[key].toMap()))return;
            lookedUp.remove("online/"+key);
            queueArtwork(key,query["name"].toString(),query["year"].toString(),query["anime"].toBool(),query["series"].toBool(),query["providerId"].toString());
        });
    };
    fetch(url,2*1024*1024,[=,this](QByteArray data,QString error){
        if(!autoArtwork()||!pictures.contains(key))return;
        auto root=QJsonDocument::fromJson(data).object();
        if(!error.isEmpty()||root.isEmpty()||root.contains("errors"))retry();
        auto items=anime?root["data"].toObject()["Page"].toObject()["media"].toArray():root["metas"].toArray();
        QVariantMap metadata;
        auto lookup=title;
        if(exact){
            const auto meta=root["meta"].toObject();
            if(meta["id"].toString()!=ref.section(':',1))return;
            lookup=meta["name"].toString();items=QJsonArray{meta};
        }
        auto found=matchArtwork(items,lookup,exact?QString():query["year"].toString(),anime,series,&metadata);
        if(exact)metadata["year"]=root["meta"].toObject()["releaseInfo"].toString().left(4);
        if(!metadata.isEmpty()){
            const auto matched=metadata["providerId"].toString();
            sourceIds[key]=matched;
            if(!ref.isEmpty()&&matched!=ref){
                bool linked=false;
                for(const auto &record:std::as_const(titleRecords)){
                    auto ids=record.toMap()["providerIds"].toStringList();
                    if(ids.contains(ref)&&ids.contains(matched)){linked=true;break;}
                }
                if(!linked)return;
            }
            if(!exact&&!series&&query["year"].toString().size()!=4)return;
            if(!key.startsWith("web/"))rememberTitle(metadata);
            else prefs.setValue("work/"+pathKey(key)+"/verified",metadata);
        }
        if(found.isEmpty()){
            if(exact)return;
            if(anime==query["anime"].toBool()&&(anime||series))retrieveArtwork(key,query,!anime);
            else if(query["anime"].toBool()&&!pictures[key].toMap().contains("poster"))
                onlinePictures(key,title,false,true);
            return;
        }
        for(const auto &part:found.keys()){
            if(pictures[key].toMap().contains(part))continue;
            fetch(found[part].toUrl(),12*1024*1024,[=,this](QByteArray bytes,QString failure){
                if(!autoArtwork()||!pictures.contains(key)||pictures[key].toMap().contains(part))return;
                if(!failure.isEmpty()){retry();return;}
                QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);
                QImageReader reader(&buffer);auto size=reader.size();
                if(size.width()<180||size.height()<100)return;
                double ratio=double(size.width())/size.height();
                if(part=="poster"?(ratio<.42||ratio>.92):(ratio<1.35||ratio>6.0))return;
                storeImage(key,part,bytes,false);
            });
        }
    },payload);
}
