#include "titles.h"
#include "movie_search.h"
#include "tracker.h"
#include <QCoreApplication>
#include "library.h"
#include "download_source.h"
#include <QXmlStreamReader>
#include <QNetworkReply>
#include <QPointer>
#include <QScopeGuard>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>
#include <QFile>
#include <QMessageBox>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QClipboard>
#include <QApplication>
#include <QUrlQuery>
#include <algorithm>

static QUrl safeUrl(QString value,QString domain){
    QUrl u(value);
    if(u.host()!=domain||u.port()!=-1||!u.userInfo().isEmpty()||!QStringList{"http","https"}.contains(u.scheme()))return {};
    u.setScheme("https");return u;
}
static QString btih(const QString &hash){return download::magnet(hash);}
QVariantList parseSearch(const QByteArray &data,const QVariantMap &site,QString &error){
    error.clear();
    const QString kind=site["kind"].toString(),name=site["name"].toString();
    const QString domain=site["url"].toUrl().host();
    QVariantList items;
    auto add=[&](QString title,QString detail,QString source,QString size,int seeds,QString date,QString author,QString category,QString imdb={}){
        title=title.simplified().left(350);
        if(title.isEmpty()||(detail.isEmpty()&&source.isEmpty())||items.size()>=100)return;
        const auto ref="imdb:"+imdb.trimmed().toLower();
        items<<QVariantMap{{"providerId",Titles::validId(ref)?ref:QString()},{"title",title},{"provider",name},{"category",category},{"author",author.simplified().left(42)},
            {"size",size.left(22)},{"seeds",seeds},{"date",date.left(10)},{"detail",detail},{"source",source},{"available",!source.isEmpty()}};
    };
    if(kind=="bay"||kind=="yts"){
        const auto doc=QJsonDocument::fromJson(data);
        if(kind=="bay"&&doc.isArray()){
            for(auto value:doc.array()){
                auto row=value.toObject();
                auto id=row["id"].toVariant().toLongLong();
                int category=row["category"].toVariant().toInt();
                if(id<=0||category<200||category>=300)continue;
                QString type;
                if(category==205||category==208||category==212)type="电视剧";
                if(category==201||category==202||category==207||category==211)type="电影";
                auto source=btih(row["info_hash"].toString());if(source.isEmpty())continue;
                add(row["name"].toString(),"https://thepiratebay.org/description.php?id="+QString::number(id),source,
                    QLocale().formattedDataSize(row["size"].toVariant().toLongLong()),row["seeders"].toVariant().toInt(),
                    QDateTime::fromSecsSinceEpoch(row["added"].toVariant().toLongLong()).date().toString(Qt::ISODate),{},type,row["imdb"].toString());
            }
        }else if(kind=="yts"&&doc.object()["status"]=="ok"){
            for(auto value:doc.object()["data"].toObject()["movies"].toArray()){
                auto movie=value.toObject();
                for(auto release:movie["torrents"].toArray()){
                    auto t=release.toObject();auto link=btih(t["hash"].toString());
                    if(link.isEmpty())continue;
                    auto title=movie["title"].toString()+" ("+QString::number(movie["year"].toInt())+") "+t["quality"].toString()+" "+t["type"].toString()+" "+t["video_codec"].toString();
                    add(title,safeUrl(movie["url"].toString(),domain).toString(),link,t["size"].toString(),
                        t["seeds"].toInt(-1),t["date_uploaded"].toString(),"YTS","电影",movie["imdb_code"].toString());
                }
            }
        }else error="返回格式异常";
        return items;
    }
    QXmlStreamReader xml(data);
    bool rss=false;
    while(!xml.atEnd()&&items.size()<100){
        xml.readNext();
        if(xml.isDTD()){error="不支持的订阅格式";return {};}
        if(!xml.isStartElement())continue;
        if(xml.name()==u"rss")rss=true;
        if(xml.name()!=u"item")continue;
        QString title,page,date,url,author,guid,hash,size,magnet;int seeds=-1;qint64 bytes=0;
        while(xml.readNextStartElement()){
            auto key=xml.name().toString().toLower();
            if(key=="attr"){
                const auto name=xml.attributes().value("name").toString().toLower();
                const auto value=xml.attributes().value("value").toString();
                if(name=="seeders")seeds=value.toInt();
                else if(name=="infohash")hash=value;
                else if(name=="magneturl")magnet=download::magnet(magnet,value);
                else if(name=="size")bytes=value.toLongLong();
                xml.skipCurrentElement();
            }else if(key=="enclosure"){
                auto value=xml.attributes().value("url").toString().trimmed();
                if(value.startsWith("magnet:",Qt::CaseInsensitive))magnet=download::magnet(magnet,value);
                else if(url.isEmpty()||value.endsWith(".torrent",Qt::CaseInsensitive))url=value;
                bytes=xml.attributes().value("length").toLongLong();xml.skipCurrentElement();
            }else if(key=="title")title=xml.readElementText();
            else if(key=="comments"&&guid.isEmpty())guid=xml.readElementText().trimmed();
            else if(key=="link")page=xml.readElementText().trimmed();
            else if(key=="guid")guid=xml.readElementText().trimmed();
            else if(key=="infohash")hash=xml.readElementText().trimmed();
            else if(key=="magneturi"||key=="magnet")magnet=download::magnet(magnet,xml.readElementText().trimmed());
            else if(key=="seeders")seeds=xml.readElementText().toInt();
            else if(key=="size")size=xml.readElementText();
            else if(key=="contentlength")bytes=xml.readElementText().toLongLong();
            else if(key=="author")author=xml.readElementText();
            else if(key=="pubdate")date=QDateTime::fromString(xml.readElementText(),Qt::RFC2822Date).date().toString(Qt::ISODate);
            else if(key=="torrent"){
                while(xml.readNextStartElement()){
                    if(xml.name()==u"pubDate")date=xml.readElementText().left(10);
                    else if(xml.name()==u"infoHash")hash=xml.readElementText().trimmed();
                    else xml.skipCurrentElement();
                }
            }else xml.skipCurrentElement();
        }
        if(kind=="nyaa"||page.endsWith(".torrent",Qt::CaseInsensitive)||page.startsWith("magnet:")){
            if(page.startsWith("magnet:",Qt::CaseInsensitive))magnet=download::magnet(magnet,page);
            else if(url.isEmpty())url=page;
            page=guid;
        }
        auto detail=safeUrl(page,domain);
        auto torrent=safeUrl(url,domain);
        const bool attachment=torrent.path().endsWith(".torrent",Qt::CaseInsensitive)
            &&(kind!="mikan"||torrent.path().startsWith("/Download/"));
        auto source=download::magnet(hash,magnet);
        if(source.isEmpty()&&kind=="mikan"&&attachment)source=btih(torrent.fileName().section('.',0,0));
        if(source.isEmpty()&&attachment)source=torrent.toString();
        if(kind!="rss"&&detail.isEmpty())continue;
        if(bytes>1)size=QLocale().formattedDataSize(bytes);
        const auto before=items.size();
        add(title,detail.toString(),source,size,seeds,date,author,kind=="rss"?site["category"].toString():"动画");
        if(attachment&&items.size()!=before){
            auto row=items.last().toMap();
            row["attachments"]=QStringList{torrent.toString()};
            items.last()=row;
        }
    }
    if(xml.hasError()||!rss){error="未返回有效 RSS";return {};}
    return items;
}
QVariantList parseFeed(const QByteArray &data,bool mikan,QString &error){
    return parseSearch(data,{{"kind",mikan?"mikan":"dmhy"},{"name",mikan?"蜜柑计划":"动漫花园"},
        {"url",mikan?"https://mikanani.me/":"https://share.dmhy.org/"}},error);
}
QNetworkReply *Library::fetch(const QUrl &url,int limit,std::function<void(QByteArray,QString)> done,QByteArray payload){
    QNetworkRequest request(url);
    request.setTransferTimeout(16000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    if(url.host()=="images.metahub.space")
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    request.setRawHeader("User-Agent","CineSync/1.0 (desktop media library)");
    if(url.host()=="www.wikidata.org"||url.host()=="zh.wikipedia.org"||url.host()=="api.bgm.tv"||url.host()=="v3-cinemeta.strem.io"||
       url.host()=="v3.sg.media-imdb.com"||url.host()=="graphql.anilist.co"){
        request.setRawHeader("User-Agent","CineSync/" LIBRARY_VERSION " (https://github.com/9nmlip-ryu/CineSync)");
        request.setTransferTimeout(4500);
    }
    if(url.host()=="api.themoviedb.org")request.setRawHeader("Authorization","Bearer "+apiToken.toUtf8());
    if(!payload.isEmpty())request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply=payload.isEmpty()?network->get(request):network->post(request,payload);reply->setReadBufferSize(256*1024);
    auto data=std::make_shared<QByteArray>();
    connect(reply,&QNetworkReply::readyRead,this,[=]{
        *data+=reply->readAll();if(data->size()>limit)reply->abort();
    });
    connect(reply,&QNetworkReply::finished,this,[=,this]{
        reply->deleteLater();
        if(url.host()=="images.metahub.space"&&payload.isEmpty()){
            auto target=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if(target.scheme()=="https"&&target.host()=="live.metahub.space"&&target.port(443)==443&&target.userInfo().isEmpty()){
                fetch(target,limit,done);return;
            }
        }
        auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString error;
        if(data->size()>limit)error="响应过大";
        else if(reply->error()||code!=200)error=code?"HTTP "+QString::number(code):reply->errorString().left(60);
        done(error.isEmpty()?*data:QByteArray{},error);
    });
    return reply;
}
void Library::cancelSearch(){
    ++generation;
    ++torrentTicket; // invalidate first: abort() can synchronously emit finished()
    const bool fetching=!fetchingTorrents.isEmpty();
    fetchingTorrents.clear();
    searchRefresh.stop();
    if(awaiting||fetching){awaiting=0;emit railActivityChanged();}
    focusedArt.clear();
    artQueue.removeIf([](auto it){return it.key().startsWith("search/");});
    const auto requests=network->findChildren<QNetworkReply*>();
    for(auto request:requests)
        if((request->property("resourceSearch").toBool()||request->property("torrentAttachment").toBool())&&request->isRunning())request->abort();
}
struct Library::SearchBatch {
    MovieSearch::Query query;
    QVariantList sites;
    QStringList local,international;
    QMap<QString,QSet<QString>> seen,sent,hits;
    QMap<QString,QString> errors;
    QString lookupStatus;
    QMap<QString,int> inFlight;
    QSet<QString> wanted;
    bool expanding=false;
    void prepareTerms(const auto &titleRecords){
        local=query.terms(false);
        international=query.terms(true);
        // Keep the existing episode / partial-name fallback only when a film
        // plan has no alternative. Never query with manual or local-only names.
        if(query.episodic||(query.aliases.size()==1&&query.editionTitles.isEmpty())){
            QVariantList publicNames;
            for(const auto &v:titleRecords){
                const auto record=v.toMap();
                if(!record.contains("custom"))publicNames.append(record.value("names"));
            }
            for(bool global:{false,true}){
                auto &terms=global?international:local;
                for(const auto &term:Titles::queries(query.input,global,publicNames))
                    if(!terms.contains(term,Qt::CaseInsensitive))terms<<term;
            }
        }
        wanted.clear();
        for(const auto &name:query.aliases){
            const auto key=Titles::key(name);
            if(key.size()>=2)wanted.insert(key);
        }
    }
};

QVariantList Library::resolveSearchTitles(const QVariantList &titles,const QString &query)const{
    const auto q=searchBatch&&searchBatch->query.input==query.simplified()?searchBatch->query:MovieSearch::plan(query);
    return MovieSearch::rank(q,titles,titleRecords.values());
}

void Library::findResources(const QString &text){
    if(!installed("search")||text.trimmed().isEmpty())return;
    cancelSearch();
    sourceRows.clear();sources.clear();notices.clear();
    if(text.contains(QRegularExpression(R"((?:[a-zA-Z]:[\\/]|\\\\|://|^/|[\r\n]))"))){
        emit resultsReady({},"请只输入片名，不要粘贴文件路径或链接",false);return;
    }
    lastSearch=text.trimmed().left(80);
    searchBatch=std::make_shared<SearchBatch>();
    auto &batch=*searchBatch;
    batch.query=MovieSearch::plan(lastSearch,titleRecords.values());
    bool international=false;
    for(const auto &entry:searchSites()){
        const auto site=entry.toMap();
        const auto kind=site["kind"].toString();
        if(!site["enabled"].toBool()||kind=="web")continue;
        if(batch.query.episodic&&site["category"]=="电影")continue;
        batch.sites<<site;
        international|=kind=="rss"||kind=="yts"||kind=="bay";
    }
    if(batch.sites.isEmpty()){
        emit resultsReady({},"请前往设置 → 影视库 → 管理网站，启用聚合站点",false);return;
    }
    if(international&&prefs.value("search/translate",true).toBool()&&batch.query.needsLookup()){
        auto cached=movieTranslations.value(batch.query.cacheKey());
        if(!cached.isEmpty())batch.query.applyTranslation(cached);
        else{
            ++awaiting;
            const auto serial=generation;
            batch.lookupStatus="正在匹配英文名";
            auto reply=fetch(batch.query.lookupUrl(),256*1024,[this,serial](QByteArray body,QString error){
                if(serial!=generation||draining)return;
                auto &batch=*searchBatch;
                QVariantMap verified;
                const auto aliases=MovieSearch::identify(body,batch.query,&verified);
                if(!verified.isEmpty())rememberTitle(verified);
                if(!aliases.isEmpty()){
                    if(movieTranslations.size()>=128)movieTranslations.erase(movieTranslations.begin());
                    movieTranslations.insert(batch.query.cacheKey(),aliases);
                    batch.query.applyTranslation(aliases);
                    batch.prepareTerms(titleRecords);
                    batch.lookupStatus.clear();
                    sendTerms(true);
                }else batch.lookupStatus=error.isEmpty()?"未匹配唯一英文名":"英文名查询暂不可用";
                finishSearchRequest();
            });
            reply->setProperty("resourceSearch",true);
        }
    }
    batch.prepareTerms(titleRecords);
    sendTerms();
    emit railActivityChanged();
}

void Library::sendTerms(bool translated,QString only){
    auto &batch=*searchBatch;
    const auto serial=generation;
    for(const auto &entry:std::as_const(batch.sites)){
        const auto site=entry.toMap();
        const auto kind=site["kind"].toString();
        const bool global=kind=="rss"||kind=="bay"||kind=="yts"||kind=="nyaa";
        if(translated&&!global)continue;
        const auto provider=site["name"].toString();
        if(!only.isEmpty()&&only!=provider)continue;
        auto &sent=batch.sent[provider];
        if(batch.hits.value(provider).size()>=2)continue;
        const bool byId=site["builtin"].toBool()&&kind=="yts"&&sent.isEmpty()&&!batch.query.imdb.isEmpty();
        const auto terms=byId?QStringList{batch.query.imdb}:(global?batch.international:batch.local);
        // Per-site budget includes ID lookup and any text fallback.
        const int limit=batch.query.editionTitles.size()>1?4:8;
        const int capacity=global&&batch.lookupStatus=="正在匹配英文名"?1:2;
        for(const auto &term:terms){
            if(sent.size()>=limit||batch.inFlight.value(provider)>=capacity)break;
            if(!batch.query.suggestion.isEmpty()&&!sent.isEmpty()&&batch.inFlight.value(provider)>0)break;
            const auto key=term.simplified().toCaseFolded();
            if(sent.contains(key))continue;
            if(sent.size()>=2||(!sent.isEmpty()&&!batch.query.suggestion.isEmpty()))batch.expanding=true;
            sent.insert(key);++batch.inFlight[provider];
            const auto encoded=QUrl::toPercentEncoding(term,{},".");
            const auto url=QUrl::fromEncoded(site["url"].toString().replace("{q}",encoded).toUtf8(),QUrl::StrictMode);
            ++awaiting;
            auto request=fetch(url,4*1024*1024,[this,serial,site,provider,byId](QByteArray data,QString error){
                if(generation!=serial||draining)return;
                auto &batch=*searchBatch;
                auto items=error.isEmpty()?parseSearch(data,site,error):QVariantList{};
                if(byId)items.removeIf([&](const auto &v){
                    return v.toMap().value("providerId").toString()!="imdb:"+batch.query.imdb;
                });
                if(!error.isEmpty())batch.errors.insert(provider,error);
                else batch.errors.remove(provider);
                --batch.inFlight[provider];
                batch.seen[provider];
                mergeResults(items);
                if((error.isEmpty()||byId)&&!batch.inFlight.value(provider)&&(!byId||batch.hits.value(provider).isEmpty()))
                    sendTerms(false,provider);
                finishSearchRequest();
            });
            request->setProperty("resourceSearch",true);
        }
    }
}

void Library::mergeResults(const QVariantList &items){
    for(const auto &item:items){
        auto row=item.toMap();
        const auto source=row["source"].toString();
        const auto hash=download::identity(source);
        const auto key=hash.isEmpty()?(source.isEmpty()?row["detail"].toString():source):hash;
        auto &batch=*searchBatch;
        const auto provider=row.value("provider").toString();
        auto &seen=batch.seen[provider];
        const bool fresh=!seen.contains(key);
        seen.insert(key);
        // Count usable, distinct releases, not distinct spellings of a title.
        // Reuse the same parser as the visible results, only for likely hits.
        auto &hits=batch.hits[provider];
        if(fresh&&!source.isEmpty()&&hits.size()<2&&batch.query.editionTitles.size()<=1){
            const auto name=row.value("title").toString();
            const auto folded=Titles::key(name);
            if(std::any_of(batch.wanted.cbegin(),batch.wanted.cend(),[&](const auto &t){return folded.contains(t);})){
                const auto parsed=tracker->decode(name,row.value("author").toString(),row.value("category").toString());
                if(batch.query.exactRelease(parsed,batch.wanted))hits.insert(key);
            }
        }
        if(!key.isEmpty()&&sourceRows.contains(key)){
            int n=sourceRows.value(key);
            auto existing=sources[n].toMap();
            auto names=existing["provider"].toString().split(" · ");
            if(!names.contains(row["provider"].toString()))names<<row["provider"].toString();
            names.sort();
            existing["provider"]=names.join(" · ");
            if(!hash.isEmpty())existing["source"]=download::magnet(existing["source"].toString(),source);
            auto urls=existing.value("attachments").toStringList()+row.value("attachments").toStringList();
            urls.removeDuplicates();
            if(!urls.isEmpty())existing["attachments"]=urls.mid(0,3);
            existing["seeds"]=qMax(existing["seeds"].toInt(),row["seeds"].toInt());
            for(const auto &field:{"detail","size","category","date"})
                if(existing.value(field).toString().isEmpty()&&!row[field].toString().isEmpty())existing[field]=row[field];
            sources[n]=existing;
            continue;
        }
        if(!key.isEmpty())sourceRows.insert(key,sources.size());
        row["index"]=int(sources.size());
        row["identity"]=hash;
        sources.append(row);
    }
}

void Library::finishSearchRequest(){
    // Coalesce simultaneous language responses before rebuilding the QML view.
    if(!--awaiting){
        searchRefresh.stop();
        emit railActivityChanged();
        publishSearch();
    }else if(!searchRefresh.isActive())searchRefresh.start(140);
}

void Library::publishSearch(){
    const auto &batch=*searchBatch;
    notices.clear();
    const auto english=batch.query.english();
    if(batch.expanding&&awaiting)notices<<"正在尝试其他片名";
    if(!batch.query.suggestion.isEmpty())notices<<"可能是 "+batch.query.suggestion;
    if(!awaiting&&sources.isEmpty())notices<<(batch.errors.size()==batch.sites.size()?"站点请求失败":"未找到相关资源");
    if(!batch.lookupStatus.isEmpty())notices<<batch.lookupStatus;
    else if(!english.isEmpty()&&Titles::key(english)!=Titles::key(batch.query.title))notices<<"英文名 "+english;
    for(auto it=batch.seen.cbegin();it!=batch.seen.cend();++it){
        const auto error=batch.errors.value(it.key());
        notices<<it.key()+" "+(it->isEmpty()&&!error.isEmpty()?error:QString::number(it->size()));
    }
    emit resultsReady(sources,notices.join("   ·   ")+(awaiting?"    搜索中…":""),awaiting>0);
}
QVariantMap Library::searchState()const{
    QStringList asked;QVariantMap faults;
    if(searchBatch){
        for(const auto &site:std::as_const(searchBatch->sites))asked<<site.toMap()["name"].toString();
        // A source that answered to one spelling did answer.
        for(auto it=searchBatch->errors.cbegin();it!=searchBatch->errors.cend();++it)
            if(!searchBatch->inFlight.value(it.key())&&searchBatch->seen.value(it.key()).isEmpty())faults[it.key()]=it.value();
    }
    return {{"asked",asked},{"failed",faults}};
}
void Library::request(const QString &op,const QString &value,int index){
    if(draining)return;
    if(op=="manage"||op=="work"||op=="version"){
        if(index<0){if(value=="web/"+QString::number(-index))linkAction(index,op);}
        else filmMenu(index,op,value);
        return;
    }
    if(op=="art"){artMenu(value,index);return;}
    if(!installed("search"))return;
    if(op=="lookup"){findResources(value);return;}
    if(op=="cancel"){cancelSearch();return;}
    if(op=="searchArt"){searchArtwork(value);return;}
    if(index<0||index>=sources.size())return;
    auto row=sources[index].toMap();
    if(op=="detail"){if(!row["detail"].toString().isEmpty())QDesktopServices::openUrl(row["detail"].toUrl());return;}
    auto source=row["source"].toString();
    if(op!="get"||source.isEmpty()||!enabled())return;
    const auto title=row["title"].toString();
    auto urls=row.value("attachments").toStringList();
    auto id=download::identity(source);
    if(id.isEmpty())id=source;
    if(fetchingTorrents.contains(id)){emit toast("正在获取种子文件",false);return;}
    const int ticket=torrentTicket;
    fetchingTorrents.insert(id);emit railActivityChanged();
    if(siteOf.size()>200)siteOf.clear();
    siteOf[id]=row["provider"].toString();
    if(ticket!=torrentTicket)return;
    if(urls.isEmpty()&&source.startsWith("magnet:?")){
        QTimer::singleShot(0,this,[this,id,source,title,ticket]{
            if(ticket!=torrentTicket)return;
            addJob(true,source,title,{},{},ticket);
            if(ticket==torrentTicket){fetchingTorrents.remove(id);emit railActivityChanged();}
        });
        return;
    }
    if(urls.isEmpty())urls<<source;
    emit toast("正在获取种子文件",true);
    if(ticket==torrentTicket)tryTorrent(urls,source,title);
}

void Library::tryTorrent(QStringList urls,QString source,QString title){
    const auto expected=download::identity(source);
    urls.removeDuplicates();
    urls=urls.mid(0,expected.isEmpty()?1:3);
    struct Race{int pending;QList<QPointer<QNetworkReply>> requests;};
    auto race=std::make_shared<Race>(Race{int(urls.size()),{}});
    const int ticket=torrentTicket;
    for(const auto &address:urls){
        auto reply=fetch(QUrl(address),16*1024*1024,[this,title,source,expected,ticket,race](QByteArray body,QString error){
            if(quitting||draining||ticket!=torrentTicket||!race->pending)return;
            const auto actual=download::torrentId(body);
            const bool valid=error.isEmpty()&&!actual.isEmpty()&&(expected.isEmpty()||actual==expected);
            if(--race->pending&&!valid)return;
            race->pending=0;
            const auto cleanup=qScopeGuard([&]{
                if(ticket!=torrentTicket)return;
                fetchingTorrents.remove(expected.isEmpty()?source:expected);
                emit railActivityChanged();
            });
            for(const auto &other:std::as_const(race->requests))
                if(other&&other->isRunning())other->abort();
            if(ticket!=torrentTicket)return;
            if(!expected.isEmpty()&&!valid){
                emit toast("种子附件不可用或校验不符，已改用原磁力链接",false);
                addJob(true,source,title,{},{},ticket);return;
            }
            QTemporaryDir tmp;QFile file(tmp.filePath("CineSync.torrent"));
            if(!valid||!tmp.isValid()||!file.open(QFile::WriteOnly|QFile::NewOnly)||file.write(body)!=body.size()){
                QMessageBox::warning(nullptr,"下载管理","无法获取有效种子 "+error);return;
            }
            if(expected.isEmpty())siteOf[actual]=siteOf.take(source);
            file.close();addJob(false,file.fileName(),title,{},source,ticket);
        });
        race->requests.append(reply);
        reply->setProperty("torrentAttachment",true);
        QTimer::singleShot(5000,reply,[reply]{if(reply->isRunning())reply->abort();});
    }
}
