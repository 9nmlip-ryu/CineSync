#include "library.h"
#include <QBuffer>
#include <QMessageBox>
#include <QImageReader>
#include "local_art.h"
#include "art_selection.h"
#include "titles.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace LocalArt {
namespace {
QString yearOf(const QJsonObject &item,const QString &source,bool series){
    if(source=="anilist")return QString::number(item["seasonYear"].toInt());
    return item[source=="bangumi"?"date":source=="imdb"?"releaseInfo":series?"first_air_date":"release_date"].toString().left(4);
}
QString idOf(const QJsonObject &item,const QString &source){
    return source+":"+(source=="imdb"?item["id"].toString():QString::number(item["id"].toInt()));
}
QStringList labels(const QJsonObject &item,const QString &source,bool series){
    if(source=="bangumi")return {item["name"].toString(),item["name_cn"].toString()};
    if(source=="tmdb")return {item[series?"name":"title"].toString(),item[series?"original_name":"original_title"].toString()};
    if(source=="imdb")return {item["name"].toString()};
    const auto a=item["title"].toObject();
    QStringList names{a["native"].toString(),a["english"].toString(),a["romaji"].toString()};
    for(auto v:item["synonyms"].toArray())names<<v.toString();
    return names;
}
QSet<QString> keys(const QStringList &terms){
    QSet<QString> result;
    for(const auto &name:terms){
        const auto k=Titles::key(name);
        if(!k.isEmpty())result.insert(k);
    }
    return result;
}
bool typeOk(const QJsonObject &r,const QString &source,bool series){
    if(source=="bangumi"){
        if(r["type"].toInt()!=2)return false;
        const auto platform=r["platform"].toString();
        if(platform=="剧场版"||platform=="劇場版"||platform=="Movie")return !series;
        return series||platform.isEmpty();
    }
    if(source=="anilist"){
        const auto f=r["format"].toString();
        return series?(f=="TV"||f=="TV_SHORT"||f=="ONA"||f=="OVA"):f=="MOVIE";
    }
    if(source=="imdb")return r["type"]==(series?"series":"movie");
    // TMDB search uses separate movie and TV endpoints.
    return r.contains(series?"name":"title");
}
QString tmdbUrl(QString path,bool wide){
    static const QRegularExpression safe(R"(^/[a-zA-Z0-9_-]+\.(?:png|jpg|jpeg|webp)$)");
    return safe.match(path).hasMatch()?"https://image.tmdb.org/t/p/"+QString(wide?"w1280":"w780")+path:QString();
}
}

QJsonObject unique(const QVariantMap &query,QString source,QJsonArray candidates){
    const bool series=query["series"].toBool();
    const auto year=query["year"].toString();
    auto names=keys(query["aliases"].toStringList()<<query["name"].toString());
    if(series && (year.isEmpty()||year=="2011") && (source=="anilist"||source=="bangumi")){
        const auto tv=keys({"魔法少女小圆","魔法少女小圓","魔法少女まどか☆マギカ","Puella Magi Madoka Magica","Mahou Shoujo Madoka Magica"});
        if(names.intersects(tv))names.unite(tv);
    }
    const auto ids=query["ids"].toStringList();
    QJsonObject selected;
    for(auto value:candidates){
        const auto item=value.toObject();
        const auto id=idOf(item,source);
        if(source=="imdb"&&item.contains("imdb_id")&&item["id"]!=item["imdb_id"])continue;
        if(!Titles::validId(id)||!typeOk(item,source,series)||item["adult"].toBool()||item["nsfw"].toBool())continue;
        if(!keys(labels(item,source,series)).intersects(names))continue;
        if(!year.isEmpty()&&yearOf(item,source,series)!=year)continue;
        if(!ids.filter(QRegularExpression("^"+source+":")).isEmpty()&&!ids.contains(id))continue;
        if(!selected.isEmpty()&&selected!=item)return {};
        selected=item;
    }
    return selected;
}

// IMDb may include unrelated results even for an exact ID lookup. Only
// compare the target ID and keep an unavailable service distinct from a
// positive contradiction.
Review imdbReview(const QVariantMap &query,const QJsonObject &work,const QJsonArray &records){
    const bool series=query["series"].toBool();
    const auto names=keys(query["aliases"].toStringList()<<query["name"].toString()<<work["name"].toString());
    bool matched=false;
    for(auto entry:records){
        const auto item=entry.toObject();
        if(item["id"]!=work["id"])continue;
        const auto kind=item["qid"].toString();
        const auto year=item["y"].toInt();
        if(kind.isEmpty()||year<1888||item["l"].toString().isEmpty())continue;
        const bool correctType=series?(kind=="tvSeries"||kind=="tvMiniSeries"):
                                      (kind=="movie"||kind=="tvMovie"||kind=="video"||kind=="short");
        if(!correctType||year!=yearOf(work,"imdb",series).toInt()||
           !names.contains(Titles::key(item["l"].toString())))return Review::Conflict;
        matched=true;
    }
    return matched?Review::Confirmed:Review::Missing;
}

// The catalog and detail responses share a provider. Compare their identity
// and the linked Movie DB ID separately from the direct IMDb review.
bool sameDetails(const QVariantMap &query,const QJsonObject &catalog,const QJsonObject &detail){
    if(catalog.isEmpty()||unique(query,"imdb",{detail}).isEmpty())return false;
    if(catalog["id"]!=detail["id"]||detail["imdb_id"]!=catalog["id"]||
       Titles::key(catalog["name"].toString())!=Titles::key(detail["name"].toString()))return false;
    const auto y=yearOf(catalog,"imdb",false);
    if(y.toInt()<1888||y!=yearOf(detail,"imdb",false))return false;
    const auto tmdb=detail["moviedb_id"].toVariant().toString();
    const auto pinned=query["ids"].toStringList().filter(QRegularExpression("^tmdb:"));
    return Titles::validId("tmdb:"+tmdb)&&(pinned.isEmpty()||pinned.contains("tmdb:"+tmdb));
}

// Cross-check the work before considering either image. Never combine a
// portrait and a backdrop just because they have nearly identical names.
QVariantMap select(const QVariantMap &query,const QJsonObject &primary,const QJsonObject &other){
    const bool anime=query["anime"].toBool(),series=query["series"].toBool();
    const QString first=anime?"bangumi":"tmdb",second=anime?"anilist":"imdb";
    const auto ids=query["ids"].toStringList();
    const auto a=idOf(primary,first),b=idOf(other,second);
    const bool pinnedA=!primary.isEmpty()&&ids.contains(a),pinnedB=!other.isEmpty()&&ids.contains(b);
    const bool paired=!primary.isEmpty()&&!other.isEmpty();
    const auto mapped="tmdb:"+other["moviedb_id"].toVariant().toString();
    const bool hasMapping=!anime&&Titles::validId(mapped);
    if(hasMapping&&((!primary.isEmpty()&&mapped!=a)||
       (!ids.filter(QRegularExpression("^tmdb:")).isEmpty()&&!ids.contains(mapped))))return {};
    const bool pinnedMapping=hasMapping&&query["detailsMatched"].toBool()&&ids.contains(mapped);
    if(!paired&&!pinnedA&&!pinnedB&&!pinnedMapping){
        // Without TMDB credentials, a local NFO or year-scoped dictionary
        // record can corroborate an exact Cinemeta match.
        if(anime||other.isEmpty()||!ids.isEmpty())return {};
        if(!query["imdbConfirmed"].toBool()&&(query["year"].toString().isEmpty()||
            (!query["known"].toBool()&&!query["detailsMatched"].toBool())))return {};
    }
    const bool tvPair=anime&&series&&a=="bangumi:9717"&&b=="anilist:9756"&&
        yearOf(primary,first,true)=="2011"&&ids.filter(QRegularExpression("^(bangumi|anilist):")).isEmpty();
    if(!ids.isEmpty()&&!pinnedA&&!pinnedB&&!pinnedMapping&&!tvPair)return {};
    if(paired){
        auto y=yearOf(primary,first,series);
        if(y.toInt()<1888||y!=yearOf(other,second,series))return {};
        if(!keys(labels(primary,first,series)).intersects(keys(labels(other,second,series)))&&!(pinnedA&&pinnedB))return {};
        const auto cross=primary["external_ids"].toObject()["imdb_id"].toString();
        if(!anime&&!cross.isEmpty()&&"imdb:"+cross!=b)return {};
    }
    QVariantMap result;
    auto append=[&](QString field,QString address,const QStringList &domains){
        QUrl url(address);
        if(!url.isValid()||url.scheme()!="https"||!domains.contains(url.host())||url.port(443)!=443||!url.userInfo().isEmpty())return;
        if(anime){
            // Both public CDNs commonly encode the subject number in the
            // filename. A conflicting number must never cross works.
            static const QRegularExpression subject(R"(^(?:[bsmlx]+)?([0-9]+)[_.-])");
            auto candidate=subject.match(url.fileName());
            if(candidate.hasMatch()&&candidate.captured(1).toInt()!=(url.host()=="s4.anilist.co"?other:primary)["id"].toInt())return;
        }
        auto list=result.value(field).toStringList();list<<address;result[field]=list;
    };
    if(anime){
        const auto img=primary["images"].toObject();
        append("poster",img["large"].toString(img["common"].toString()),{"lain.bgm.tv","lain.bangumi.tv"});
        const auto cover=other["coverImage"].toObject();
        append("poster",cover["extraLarge"].toString(cover["large"].toString()),{"s4.anilist.co"});
        append("banner",other["bannerImage"].toString(),{"s4.anilist.co"});
    }else{
        const auto images=primary["images"].toObject();
        for(QString kind:{"poster","banner","logo"}){
            const bool wide=kind=="banner";
            auto path=preferredImage(images[wide?"backdrops":kind=="poster"?"posters":"logos"].toArray(),kind);
            if(path.isEmpty()&&kind!="logo")path=primary[wide?"backdrop_path":"poster_path"].toString();
            append(kind,tmdbUrl(path,wide),{"image.tmdb.org"});
        }
        const auto imdb=other["id"].toString();
        if(!imdb.isEmpty()){
            const QString host="https://images.metahub.space/";
            const QUrl poster(other["poster"].toString());
            if(poster.host()=="images.metahub.space"&&poster.path().split('/').contains(imdb)&&poster.path().startsWith("/poster/"))
                append("poster",host+"poster/medium/"+imdb+"/img",{"images.metahub.space"});
            QUrl background(other["background"].toString());
            if(background.path().startsWith("/background/")&&background.path().split('/').contains(imdb))
                append("banner",background.toString(),{"images.metahub.space","live.metahub.space"});
        }
    }
    // Metadata remains useful when both image slots are protected, or when
    // the verified providers have no usable artwork.
    QStringList regions;
    static const QHash<QString,QString> countries{
        {"JP","日本"},{"JAPAN","日本"},{"CN","中国大陆"},{"CHINA","中国大陆"},{"TW","中国台湾"},{"HK","中国香港"},
        {"KR","韩国"},{"SOUTH KOREA","韩国"},{"US","美国"},{"USA","美国"},{"UNITED STATES","美国"},
        {"UNITED STATES OF AMERICA","美国"},{"GB","英国"},{"UK","英国"},{"UNITED KINGDOM","英国"},
        {"FR","法国"},{"FRANCE","法国"},{"CA","加拿大"},{"CANADA","加拿大"},{"DE","德国"},{"GERMANY","德国"},
        {"IT","意大利"},{"AU","澳大利亚"},{"IN","印度"},{"ES","西班牙"},{"TH","泰国"},{"RU","俄罗斯"},
        {"NZ","新西兰"},{"BR","巴西"},{"SE","瑞典"},{"DK","丹麦"},{"MX","墨西哥"},{"BE","比利时"}};
    auto add=[&](QString place){
        place=place.simplified();
        if(place.isEmpty()||place.size()>=64||place.compare("unknown",Qt::CaseInsensitive)==0)return;
        const auto mapped=countries.value(place.toUpper(),place);
        if(!regions.contains(mapped))regions<<mapped;
    };
    for(auto c:primary["origin_country"].toArray())add(c.toString());
    for(auto c:primary["production_countries"].toArray())add(c.toObject()["iso_3166_1"].toString());
    if(anime)add(other["countryOfOrigin"].toString());
    else for(const auto &c:other["country"].toString().split(QRegularExpression("[,，/、]")))add(c);
    if(!regions.isEmpty())result["regions"]=regions;
    // Identity and image availability are independent. A missing portrait
    // must not suppress a cross-checked translation (or vice versa).
    const auto zh=primary[anime?"name_cn":series?"name":"title"].toString().simplified();
    static const QRegularExpression han(R"(\p{Han})"),unsafe(R"([\\/\p{Katakana}\p{Hiragana}\x00-\x1f]|://)");
    if((paired||pinnedA)&&zh.size()<=120&&han.match(zh).hasMatch()&&!unsafe.match(zh).hasMatch())
        result["zh"]=Titles::convert(zh);
    if(!result.isEmpty()){
        if(!primary.isEmpty())result["primary"]=a;
        if(!other.isEmpty())result["other"]=b;
    }
    return result;
}
}

void Library::localArtwork(QString key,QVariantMap query,std::shared_ptr<int> batch){
    const auto stamp=query["stamp"].toString();
    const auto owner=query["owner"].toString();
    const auto mode=query.value("mode").toString();
    const auto cacheKey="recognition/v2/"+stamp;
    auto active=[this,key,owner,batch]{
        return (batch?*batch==recognitionGeneration:!lookedUp.contains("explicit/"+owner))&&!quitting&&!draining&&autoArtwork()&&pictures.value(key).toMap()["ownerStamp"]==owner;
    };
    if(!active())return;
    auto failed=std::make_shared<bool>(false);
    auto retry=[=,this](const QString &error){
        if(!active())return;
        if(!error.isEmpty()){
            *failed=true;
            auto memo=prefs.value(cacheKey).toMap();
            memo["until"]=QDateTime::currentSecsSinceEpoch()+300;
            memo["status"]="temporary";prefs.setValue(cacheKey,memo);
        }
        if(batch)return;
        const auto attempts=query.value("attempt").toInt();
        if(attempts>=2||error.isEmpty()||error.contains("404")||error.contains("403"))return;
        const auto token="retry/"+owner+"/"+QString::number(attempts);
        if(lookedUp.contains(token))return;
        lookedUp.insert(token);
        QTimer::singleShot(attempts?90000:15000,this,[=,this]{
            if(!active()||artQueue.contains(key))return;
            auto item=pictures.value(key).toMap();
            if(item.contains("poster")&&item.contains("banner")&&!item["needsRegion"].toBool()&&!item["needsName"].toBool())return;
            auto again=query;
            again["attempt"]=attempts+1;
            artQueue.insert(key,again);
            if(!artTimer.isActive())artTimer.start(500);
        });
    };
    const auto name=query["name"].toString();
    const bool anime=query["anime"].toBool(),series=query["series"].toBool();
    const auto ids=query["ids"].toStringList();
    auto number=[&](QString prefix){
        const auto list=ids.filter(QRegularExpression("^"+prefix+":"));
        return list.size()==1?list.first().section(':',1):QString();
    };
    QSet<QString> namespaces;
    for(auto id:ids){
        const auto source=id.section(':',0,0);
        if(namespaces.contains(source))return;
        namespaces.insert(source);
    }
    const auto imdb=number("imdb"),bgm=number("bangumi"),tm=number("tmdb"),ani=number("anilist");
    const auto endpoint="https://api.themoviedb.org/3/"+QString(series?"tv/":"movie/");
    const auto encoded=QString::fromLatin1(QUrl::toPercentEncoding(name));
    auto secondary=[=,this](const QJsonObject &first){
        if(!active())return;
        QUrl url;QByteArray body;
        if(anime){
            url=QUrl("https://graphql.anilist.co");
            const bool useId=ani.toInt()>0;
            const auto select=useId?QString("query($id:Int!){Page(page:1,perPage:8){media(type:ANIME,id:$id,"):
                                    QString("query($s:String){Page(page:1,perPage:8){media(type:ANIME,search:$s,");
            const auto variables=useId?QJsonObject{{"id",ani.toInt()}}:QJsonObject{{"s",first["name"].toString(name)}};
            body=QJsonDocument(QJsonObject{
                {"query",select+"isAdult:false){id format seasonYear countryOfOrigin title{romaji english native} synonyms coverImage{large extraLarge} bannerImage}}}"},
                {"variables",variables}}).toJson(QJsonDocument::Compact);
        }else{
            const QString kind=series?"series":"movie";
            const QString catalog="https://v3-cinemeta.strem.io/";
            url=QUrl(catalog+(imdb.isEmpty()?"catalog/"+kind+"/top/search="+encoded:"meta/"+kind+"/"+imdb)+".json");
        }
        fetch(url,2*1024*1024,[=,this](QByteArray data,QString error){
            if(!active())return;
            retry(error);
            const auto doc=QJsonDocument::fromJson(data).object();
            const auto items=anime?doc["data"].toObject()["Page"].toObject()["media"].toArray():
                              imdb.isEmpty()?doc["metas"].toArray():QJsonArray{doc["meta"]};
            const auto other=LocalArt::unique(query,anime?"anilist":"imdb",items);
            auto apply=[=,this](QVariantMap verified,const QJsonObject &match,QJsonObject primary={}){
                if(!active())return;
                if(primary.isEmpty())primary=first;
                const auto art=LocalArt::select(verified,primary,match);
                if(art.isEmpty()){
                    // A single exact but uncorroborated record may be presented
                    // on explicit retry. Never ask to override a source conflict.
                    if(mode=="single"&&batch&&ids.isEmpty()&&!*failed&&primary.isEmpty()!=match.isEmpty()){
                        const bool fromFirst=!primary.isEmpty();
                        const QString provider=anime?(fromFirst?"bangumi":"anilist"):(fromFirst?"tmdb":"imdb");
                        const auto &record=fromFirst?primary:match;
                        const auto id=LocalArt::idOf(record,provider);
                        const auto year=LocalArt::yearOf(record,provider,series);
                        const auto label=LocalArt::labels(record,provider,series).value(0).simplified().left(100);
                        if(!label.isEmpty()&&year.toInt()>=1888&&Titles::validId(id)){
                            auto box=new QMessageBox(QMessageBox::Question,"确认候选作品",{},QMessageBox::Yes|QMessageBox::No);
                            box->setTextFormat(Qt::PlainText);
                            box->setText(QString("仅一个来源符合「%1」。使用以下资料补全缺失项？\n%2 · %3 · %4").arg(name,label,year,id));
                            box->setDefaultButton(QMessageBox::No);
                            box->setAttribute(Qt::WA_DeleteOnClose);
                            connect(this,&QObject::destroyed,box,&QObject::deleteLater);
                            connect(box,&QMessageBox::finished,this,[=,this](int choice){
                                if(choice!=QMessageBox::Yes||!active())return;
                                auto accepted=verified;accepted["ids"]=QStringList{id};
                                localArtwork(key,accepted,batch);
                            });
                            box->open();
                            return;
                        }
                    }
                    if(!*failed){
                        auto memo=prefs.value(cacheKey).toMap();
                        memo["until"]=QDateTime::currentSecsSinceEpoch()+86400;
                        memo["status"]="unconfirmed";prefs.setValue(cacheKey,memo);
                    }
                    return;
                }
                auto confirmed=QStringList{art["primary"].toString(),art["other"].toString()};
                confirmed.removeAll(QString());
                auto memo=prefs.value(cacheKey).toMap();
                auto previous=memo["ids"].toStringList();
                for(const auto &id:confirmed){
                    const auto existing=previous.filter(QRegularExpression("^"+id.section(':',0,0)+":"));
                    if(!existing.isEmpty()&&!existing.contains(id))return;
                    if(!previous.contains(id))previous<<id;
                }
                if(memo["status"]=="verified")memo["regionRetry"]=true;
                memo["ids"]=previous;memo["status"]="verified";
                memo["until"]=QDateTime::currentSecsSinceEpoch()+(*failed?300:86400*7);
                prefs.setValue(cacheKey,memo);
                const auto zh=art["zh"].toString();
                const auto wk="work/"+pathKey(key)+"/";
                if(mode!="art"&&!zh.isEmpty()&&pictures.value(key).toMap()["needsName"].toBool()&&
                   !prefs.contains(wk+"displayName")&&prefs.value(wk+"zh").toString().isEmpty()){
                    prefs.setValue(wk+"zh",zh);
                    auto entry=pictures.value(key).toMap();entry["needsName"]=false;pictures[key]=entry;
                    titleRefresh.start(500);
                }
                if(mode=="names")return;
                const auto regions=art["regions"].toStringList();
                if(mode!="art"&&!regions.isEmpty()&&pictures.value(key).toMap()["needsRegion"].toBool()){
                    auto entry=pictures.value(key).toMap();
                    entry["needsRegion"]=false;pictures[key]=entry;
                    prefs.setValue("verifiedAreas/"+stamp,regions);
                    titleRefresh.start(500);
                }
                auto sources=QStringList{art["primary"].toString(),art["other"].toString()};
                sources.removeAll(QString());
                if(verified["detailsMatched"].toBool())sources<<"tmdb:"+match["moviedb_id"].toVariant().toString();
                for(QString kind:{"poster","banner","logo"}){
                    if(mode=="art"&&kind=="logo")continue;
                    fetchLocalImage(key,owner,kind,art[kind].toStringList(),sources,0,batch);
                }
            };
            auto review=[=,this](const QJsonObject &match,bool details){
                if(!active())return;
                // Only send the already validated public ID. Never pass
                // local paths, aliases or a raw filename to IMDb.
                const QUrl address("https://v3.sg.media-imdb.com/suggestion/t/"+match["id"].toString()+".json");
                fetch(address,256*1024,[=](QByteArray payload,QString error){
                    if(!active())return;
                    retry(error);
                    const auto records=QJsonDocument::fromJson(payload).object()["d"].toArray();
                    const auto check=LocalArt::imdbReview(query,match,records);
                    if(check==LocalArt::Review::Conflict)return;
                    auto verified=query;
                    verified["imdbConfirmed"]=check==LocalArt::Review::Confirmed;
                    verified["detailsMatched"]=details;
                    apply(verified,match);
                });
            };
            if(anime&&first.isEmpty()&&!other.isEmpty()&&bgm.isEmpty()){
                // The first search may have used romanisation. A unique
                // AniList match supplies one native spelling for Bangumi.
                const auto native=other["title"].toObject()["native"].toString().simplified();
                if(!native.isEmpty()&&native.size()<=120&&Titles::key(native)!=Titles::key(name)&&
                   !native.contains("://")&&!native.contains('\\')){
                    auto refined=query;
                    refined["aliases"]=query["aliases"].toStringList()<<native;
                    refined["year"]=QString::number(other["seasonYear"].toInt());
                    const auto payload=QJsonDocument(QJsonObject{{"keyword",native},{"filter",QJsonObject{{"type",QJsonArray{2}}}}}).toJson(QJsonDocument::Compact);
                    fetch(QUrl("https://api.bgm.tv/v0/search/subjects?limit=10"),2*1024*1024,
                        [=](QByteArray bytes,QString error){
                            if(!active())return;
                            retry(error);
                            const auto items=QJsonDocument::fromJson(bytes).object()["data"].toArray();
                            apply(refined,other,LocalArt::unique(refined,"bangumi",items));
                        },payload);
                    return;
                }
            }
            if(!anime&&!series&&first.isEmpty()&&other.isEmpty()&&ids.isEmpty()&&!query["known"].toBool()
               &&query["year"].toString().isEmpty()&&name.size()>=6&&!*failed){
                auto alt=query;alt["anime"]=true;
                localArtwork(key,alt,batch);
                return;
            }
            if(!anime&&imdb.isEmpty()&&first.isEmpty()&&!other.isEmpty()){
                const auto kind=QString(series?"series":"movie");
                const QUrl address("https://v3-cinemeta.strem.io/meta/"+kind+"/"+other["id"].toString()+".json");
                fetch(address,4*1024*1024,[=](QByteArray payload,QString error){
                    if(!active())return;
                    retry(error);
                    const auto detail=QJsonDocument::fromJson(payload).object()["meta"].toObject();
                    if(!LocalArt::sameDetails(query,other,detail)){
                        if(detail.isEmpty())review(other,false);
                        return;
                    }
                    review(detail,true);
                });
            }else apply(query,other);
        },body);
    };
    if(anime){
        const auto address=QString("https://api.bgm.tv/v0/")+(bgm.isEmpty()?"search/subjects?limit=10":"subjects/"+bgm);
        const auto body=bgm.isEmpty()?QJsonDocument(QJsonObject{{"keyword",name},{"filter",QJsonObject{{"type",QJsonArray{2}}}}}).toJson(QJsonDocument::Compact):QByteArray();
        fetch(QUrl(address),2*1024*1024,[=](QByteArray data,QString error){
            retry(error);
            const auto result=QJsonDocument::fromJson(data).object();
            secondary(LocalArt::unique(query,"bangumi",bgm.isEmpty()?result["data"].toArray():QJsonArray{result}));
        },body);
    }else if(!apiToken.isEmpty()){
        auto details=[=,this](QString id){
            if(!active())return;
            if(id.isEmpty()){secondary({});return;}
            const QUrl url(endpoint+id+"?language=zh-CN&append_to_response=external_ids,images&include_image_language=zh,ja,en,null");
            fetch(url,4*1024*1024,[=](QByteArray data,QString error){
                retry(error);
                const auto detail=QJsonDocument::fromJson(data).object();
                if(QString::number(detail["id"].toInt())!=id){secondary({});return;}
                secondary(LocalArt::unique(query,"tmdb",{detail}));
            });
        };
        if(!tm.isEmpty()){details(tm);return;}
        const QUrl url(QString("https://api.themoviedb.org/3/search/")+(series?"tv":"movie")+"?language=zh-CN&query="+encoded);
        fetch(url,2*1024*1024,[=](QByteArray data,QString error){
            retry(error);
            const auto rows=QJsonDocument::fromJson(data).object()["results"].toArray();
            const auto item=LocalArt::unique(query,"tmdb",rows);
            details(item.isEmpty()?QString():QString::number(item["id"].toInt()));
        });
    }else secondary({});
}

void Library::fetchLocalImage(QString key,QString stamp,QString kind,QStringList urls,QStringList sources,int attempt,std::shared_ptr<int> batch){
    auto wanted=[this,key,stamp,kind,batch]{
        if(batch?*batch!=recognitionGeneration:lookedUp.contains("explicit/"+stamp))return false;
        const auto item=pictures.value(key).toMap();
        return !quitting&&!draining&&autoArtwork()&&item["ownerStamp"]==stamp&&!item.contains(kind);
    };
    if(urls.isEmpty()||!wanted())return;
    const QUrl url(urls.takeFirst());
    fetch(url,12*1024*1024,[=,this](QByteArray bytes,QString error){
        if(!wanted())return;
        QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);
        const auto size=QImageReader(&buffer).size();
        const auto ratio=double(size.width())/qMax(1,size.height());
        if(error.isEmpty()&&size.isValid()&&
            (kind=="poster"?size.height()>=200&&ratio>=.44&&ratio<=1.05:
             kind=="banner"?size.width()>=420&&ratio>=1.32&&ratio<=(url.host()=="s4.anilist.co"?6.:4.2):size.width()>=100&&size.height()>=32)){
            storeImage(key,kind,bytes,false);
            if(!wanted()){
                prefs.setValue("work/"+pathKey(key)+"/art/"+kind,QVariantMap{
                    {"ids",sources},{"source",url.host()},{"identity",pictures.value(key).toMap()["identityStamp"]}});
                return;
            }
        }
        if(!urls.isEmpty())fetchLocalImage(key,stamp,kind,urls,sources,attempt,batch);
        else if(!batch&&!error.isEmpty()&&attempt<2&&!error.contains("404")&&!error.contains("403")){
            QTimer::singleShot(attempt?60000:10000,this,[=,this]{
                if(wanted())fetchLocalImage(key,stamp,kind,{url.toString()},sources,attempt+1);
            });
        }
    });
}
