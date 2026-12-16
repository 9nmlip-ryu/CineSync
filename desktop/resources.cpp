#include "desktop.h"
#include <QXmlStreamReader>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTemporaryDir>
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
static QString btih(QString hash){
    static const QRegularExpression valid("(?i)^(?:[a-f0-9]{40}|[a-z2-7]{32})$");
    if(hash.startsWith("magnet:?",Qt::CaseInsensitive)){
        const auto xt=QUrlQuery(QUrl(hash)).allQueryItemValues("xt",QUrl::FullyDecoded);
        for(const auto &id:xt)if(id.startsWith("urn:btih:",Qt::CaseInsensitive)){hash=id.mid(9);break;}
    }
    return valid.match(hash).hasMatch()&&!hash.contains('\n')&&hash!=QString(40,'0')
        ?"magnet:?xt=urn:btih:"+(hash.size()==40?hash.toLower():hash.toUpper()):QString();
}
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
        QString title,page,date,url,author,guid,hash,size;int seeds=-1;qint64 bytes=0;
        while(xml.readNextStartElement()){
            auto key=xml.name().toString().toLower();
            if(key=="enclosure"){
                url=xml.attributes().value("url").toString();
                bytes=xml.attributes().value("length").toLongLong();xml.skipCurrentElement();
            }else if(key=="title")title=xml.readElementText();
            else if(key=="link")page=xml.readElementText().trimmed();
            else if(key=="guid")guid=xml.readElementText().trimmed();
            else if(key=="infohash")hash=xml.readElementText().trimmed();
            else if(key=="magneturi"||key=="magnet")hash=xml.readElementText().trimmed();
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
            if(url.isEmpty())url=page;page=guid;
        }
        auto detail=safeUrl(page,domain);
        QString source=btih(hash);
        if(source.isEmpty())source=btih(url);
        auto torrent=safeUrl(url,domain);
        if(source.isEmpty()&&torrent.path().endsWith(".torrent",Qt::CaseInsensitive)
           &&(kind!="mikan"||torrent.path().startsWith("/Download/")))source=torrent.toString();
        if(kind!="rss"&&detail.isEmpty())continue;
        if(bytes>1)size=QLocale().formattedDataSize(bytes);
        add(title,detail.toString(),source,size,seeds,date,author,kind=="rss"?"":"动画");
    }
    if(xml.hasError()||!rss){error="未返回有效 RSS";return {};}
    return items;
}
QVariantList parseFeed(const QByteArray &data,bool mikan,QString &error){
    return parseSearch(data,{{"kind",mikan?"mikan":"dmhy"},{"name",mikan?"蜜柑计划":"动漫花园"},
        {"url",mikan?"https://mikanani.me/":"https://share.dmhy.org/"}},error);
}
QNetworkReply *Desktop::fetch(const QUrl &url,int limit,std::function<void(QByteArray,QString)> done,QByteArray payload){
    QNetworkRequest request(url);
    request.setTransferTimeout(16000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    if(url.host()=="images.metahub.space")
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    request.setRawHeader("User-Agent","CineSync/3.0 (Windows; personal media library)");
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
void Desktop::cancelSearch(){
    ++generation;
    const auto requests=network.findChildren<QNetworkReply*>();
    for(auto request:requests)
        if(request->property("resourceSearch").toBool()&&request->isRunning())request->abort();
}
void Desktop::findResources(const QString &text){
    if(!installed("search")||text.trimmed().isEmpty())return;
    auto all=searchSites();QVariantList chosen;
    lastSearch=text.trimmed().left(80);
    const auto query=QUrl::toPercentEncoding(text.trimmed().left(80),{},".");
    for(int i=0;i<all.size();++i){
        auto site=all[i].toMap();
        if(!site["enabled"].toBool()||site["kind"]=="web")continue;
        chosen.append(site);
    }
    cancelSearch();
    const auto serial=generation;
    sourceRows.clear();sources.clear();notices.clear();awaiting=chosen.size();
    if(!awaiting){emit resultsReady({},"请前往设置 → 功能模块 → 搜索来源，启用聚合站点",false);return;}
    for(const auto &entry:std::as_const(chosen)){
        auto site=entry.toMap();
        auto url=QUrl::fromEncoded(site["url"].toString().replace("{q}",query).toUtf8(),QUrl::StrictMode);
        auto request=fetch(url,4*1024*1024,[this,serial,site](QByteArray data,QString error){
            if(generation!=serial)return;
            auto items=error.isEmpty()?parseSearch(data,site,error):QVariantList{};
            notices<<site["name"].toString()+" "+(error.isEmpty()?QString::number(items.size()):error);
            for(auto &item:items){
                auto row=item.toMap();
                auto source=row["source"].toString();
                if(site["kind"]=="mikan"){
                    const auto digest=btih(QUrl(source).fileName().section('.',0,0));
                    if(!digest.isEmpty())source=digest;
                }
                if(!source.isEmpty()&&sourceRows.contains(source)){
                    int n=sourceRows.value(source);
                    auto existing=sources[n].toMap();
                    auto names=existing["provider"].toString().split(" · ");
                    if(!names.contains(row["provider"].toString()))names<<row["provider"].toString();
                    existing["provider"]=names.join(" · ");
                    if(row["source"].toString().startsWith("magnet:"))existing["source"]=row["source"];
                    existing["seeds"]=qMax(existing["seeds"].toInt(),row["seeds"].toInt());
                    sources[n]=existing;continue;
                }
                if(!source.isEmpty())sourceRows.insert(source,sources.size());
                row["index"]=int(sources.size());
                sources.append(row);
            }
            --awaiting;
            emit resultsReady(sources,notices.join("   ·   ")+(awaiting?"    搜索中…":""),awaiting>0);
        });
        request->setProperty("resourceSearch",true);
    }
}
void Desktop::request(const QString &op,const QString &value,int index){
    if(op=="manage"){if(index<0)linkAction(index,op);else filmMenu(index);return;}
    if(op=="art"){artMenu(value,index);return;}
    if(!installed("search"))return;
    if(op=="lookup"){findResources(value);return;}
    if(op=="cancel"){cancelSearch();return;}
    if(index<0||index>=sources.size())return;
    auto row=sources[index].toMap();
    if(op=="searchArt"){searchArtwork(value);return;}
    if(op=="detail"){if(!row["detail"].toString().isEmpty())QDesktopServices::openUrl(row["detail"].toUrl());return;}
    auto source=row["source"].toString();
    if(op!="get"||source.isEmpty()||!enabled())return;
    QMessageBox box(QMessageBox::Question,"添加下载","",QMessageBox::Ok|QMessageBox::Cancel);
    box.setTextFormat(Qt::PlainText);box.setText(row["title"].toString()+"\n\n确认有权下载并添加到下载管理？");
    if(box.exec()!=QMessageBox::Ok)return;
    if(source.startsWith("magnet:?")){addJob(true,source);return;}
    fetch(QUrl(source),16*1024*1024,[this](QByteArray body,QString error){
        QTemporaryDir tmp;QFile file(tmp.filePath("CineSync.torrent"));
        if(!error.isEmpty()||!body.startsWith('d')||!body.contains("4:info")||!tmp.isValid()||
           !file.open(QFile::WriteOnly|QFile::NewOnly)||file.write(body)!=body.size()){
            QMessageBox::warning(nullptr,"下载管理","无法获取有效种子 "+error);return;
        }
        file.close();addJob(false,file.fileName());
    });
}
