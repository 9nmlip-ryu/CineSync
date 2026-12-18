#include "titles.h"
#include "library.h"
#include "download_source.h"
#include <QXmlStreamReader>
#include <QNetworkReply>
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
    auto add=[&](QString title,QString detail,QString source,QString size,int seeds,QString date,QString author,QString category){
        title=title.simplified().left(350);
        if(title.isEmpty()||(detail.isEmpty()&&source.isEmpty())||items.size()>=100)return;
        items<<QVariantMap{{"title",title},{"provider",name},{"category",category},{"author",author.simplified().left(42)},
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
                    QDateTime::fromSecsSinceEpoch(row["added"].toVariant().toLongLong()).date().toString(Qt::ISODate),{},type);
            }
        }else if(kind=="yts"&&doc.object()["status"]=="ok"){
            for(auto value:doc.object()["data"].toObject()["movies"].toArray()){
                auto movie=value.toObject();
                for(auto release:movie["torrents"].toArray()){
                    auto t=release.toObject();auto link=btih(t["hash"].toString());
                    if(link.isEmpty())continue;
                    auto title=movie["title"].toString()+" ("+QString::number(movie["year"].toInt())+") "+t["quality"].toString()+" "+t["type"].toString()+" "+t["video_codec"].toString();
                    add(title,safeUrl(movie["url"].toString(),domain).toString(),link,t["size"].toString(),
                        t["seeds"].toInt(-1),t["date_uploaded"].toString(),"YTS","电影");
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
            if(key=="enclosure"){
                auto value=xml.attributes().value("url").toString().trimmed();
                if(value.startsWith("magnet:",Qt::CaseInsensitive))magnet=download::magnet(magnet,value);
                else if(url.isEmpty()||value.endsWith(".torrent",Qt::CaseInsensitive))url=value;
                bytes=xml.attributes().value("length").toLongLong();xml.skipCurrentElement();
            }else if(key=="title")title=xml.readElementText();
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
        add(title,detail.toString(),source,size,seeds,date,author,kind=="rss"?"":"动画");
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
    if(url.host()=="api.themoviedb.org")request.setRawHeader("Authorization","Bearer "+apiToken.toUtf8());
    if(!payload.isEmpty())request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply=payload.isEmpty()?network.get(request):network.post(request,payload);reply->setReadBufferSize(256*1024);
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
    if(awaiting){awaiting=0;emit railActivityChanged();}
    focusedArt.clear();
    artQueue.removeIf([](auto it){return it.key().startsWith("search/");});
    const auto requests=network.findChildren<QNetworkReply*>();
    for(auto request:requests)
        if(request->property("resourceSearch").toBool()&&request->isRunning())request->abort();
}
void Library::findResources(const QString &text){
    if(!installed("search")||text.trimmed().isEmpty())return;
    auto all=searchSites();QVariantList chosen;
    lastSearch=text.trimmed().left(80);
    QVariantList publicNames;
    for(const auto &v:titleRecords){
        auto record=v.toMap();
        if(!record.contains("custom"))publicNames.append(record.value("names"));
    }
    const auto localTerms=Titles::queries(lastSearch,false,publicNames);
    const auto internationalTerms=Titles::queries(lastSearch,true,publicNames);
    for(int i=0;i<all.size();++i){
        auto site=all[i].toMap();
        if(!site["enabled"].toBool()||site["kind"]=="web")continue;
        const auto kind=site["kind"].toString();
        // At most one additional spelling per enabled source. Never send
        // filenames, NFO titles or user corrections from the local library.
        const auto &terms=kind=="nyaa"||kind=="bay"||kind=="yts"?internationalTerms:localTerms;
        for(const auto &q:terms){
            site["term"]=q;
            chosen.append(site);
        }
    }
    cancelSearch();
    const auto serial=generation;
    sourceRows.clear();sources.clear();notices.clear();awaiting=chosen.size();
    emit railActivityChanged();
    if(!awaiting){emit resultsReady({},"请前往设置 → 影视库 → 管理网站，启用聚合站点",false);return;}
    auto seen=std::make_shared<QMap<QString,QSet<QString>>>();
    auto failures=std::make_shared<QMap<QString,QString>>();
    for(const auto &entry:std::as_const(chosen)){
        auto site=entry.toMap();
        const auto query=QUrl::toPercentEncoding(site["term"].toString(),{},".");
        auto url=QUrl::fromEncoded(site["url"].toString().replace("{q}",query).toUtf8(),QUrl::StrictMode);
        auto request=fetch(url,4*1024*1024,[this,serial,site,seen,failures](QByteArray data,QString error){
            if(generation!=serial)return;
            auto items=error.isEmpty()?parseSearch(data,site,error):QVariantList{};
            const auto provider=site["name"].toString();
            auto &seenHere=(*seen)[provider];
            if(!error.isEmpty())failures->insert(provider,error);
            for(auto &item:items){
                auto row=item.toMap();
                auto source=row["source"].toString();
                const auto hash=download::identity(source);
                const auto key=hash.isEmpty()?(source.isEmpty()?row.value("detail").toString():source):hash;
                seenHere.insert(key);
                if(!key.isEmpty()&&sourceRows.contains(key)){
                    int n=sourceRows.value(key);
                    auto existing=sources[n].toMap();
                    auto names=existing["provider"].toString().split(" · ");
                    if(!names.contains(row["provider"].toString()))names<<row["provider"].toString();
                    existing["provider"]=names.join(" · ");
                    if(!hash.isEmpty())existing["source"]=download::magnet(existing["source"].toString(),source);
                    auto urls=existing.value("attachments").toStringList()+row.value("attachments").toStringList();
                    urls.removeDuplicates();
                    if(!urls.isEmpty())existing["attachments"]=urls.mid(0,3);
                    existing["seeds"]=qMax(existing["seeds"].toInt(),row["seeds"].toInt());
                    sources[n]=existing;continue;
                }
                if(!key.isEmpty())sourceRows.insert(key,sources.size());
                row["index"]=int(sources.size());
                sources.append(row);
            }
            notices.clear();
            for(auto it=seen->cbegin();it!=seen->cend();++it){
                const auto error=failures->value(it.key());
                notices<<it.key()+" "+(it->isEmpty()&&!error.isEmpty()?error:QString::number(it->size()));
            }
            if(!--awaiting)emit railActivityChanged();
            emit resultsReady(sources,notices.join("   ·   ")+(awaiting?"    搜索中…":""),awaiting>0);
        });
        request->setProperty("resourceSearch",true);
    }
}
void Library::request(const QString &op,const QString &value,int index){
    if(draining)return;
    if(op=="manage"){if(index<0)linkAction(index,op);else filmMenu(index);return;}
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
    if(urls.isEmpty()&&source.startsWith("magnet:?")){
        // A new provider response can replace the clicked search delegate
        // while the initial media directory picker is open.
        QTimer::singleShot(0,this,[this,source,title]{if(!quitting)addJob(true,source,title);});
        return;
    }
    if(urls.isEmpty())urls<<source;
    auto id=download::identity(source);
    if(id.isEmpty())id=source;
    if(fetchingTorrents.contains(id)){emit toast("正在获取种子文件",false);return;}
    fetchingTorrents.insert(id);emit railActivityChanged();
    emit toast("正在获取种子文件",true);
    tryTorrent(urls,source,title);
}

void Library::tryTorrent(QStringList urls,QString source,QString title){
    const auto url=QUrl(urls.takeFirst());
    auto reply=fetch(url,16*1024*1024,[this,title,source,urls](QByteArray body,QString error){
        if(quitting)return;
        const auto expected=download::identity(source);
        auto actual=download::torrentId(body);
        if(!urls.isEmpty()&&(!error.isEmpty()||actual.isEmpty()||actual!=expected)){
            tryTorrent(urls,source,title);return;
        }
        fetchingTorrents.remove(expected.isEmpty()?source:expected);emit railActivityChanged();
        if(!expected.isEmpty()&&(!error.isEmpty()||actual!=expected)){
            emit toast("种子附件不可用或校验不符，已改用原磁力链接",false);
            addJob(true,source,title);return;
        }
        QTemporaryDir tmp;QFile file(tmp.filePath("CineSync.torrent"));
        if(!error.isEmpty()||actual.isEmpty()||!tmp.isValid()||
           !file.open(QFile::WriteOnly|QFile::NewOnly)||file.write(body)!=body.size()){
            QMessageBox::warning(nullptr,"下载管理","无法获取有效种子 "+error);return;
        }
        file.close();addJob(false,file.fileName(),title);
    });
    // An unresponsive mirror must not stall the fallback to the next one.
    QTimer::singleShot(5000,reply,[reply]{if(reply->isRunning())reply->abort();});
}
