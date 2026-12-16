#include "desktop.h"
#include <QXmlStreamReader>
#include <QNetworkReply>
#include <QJsonDocument>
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
QVariantList parseFeed(const QByteArray &data,bool mikan,QString &error){
    QXmlStreamReader xml(data);
    QVariantList items;bool rss=false;
    auto domain=mikan?"mikanani.me":"share.dmhy.org";
    while(!xml.atEnd()&&items.size()<100){
        xml.readNext();
        if(xml.isDTD()){error="不支持的订阅格式";return {};}
        if(!xml.isStartElement())continue;
        if(xml.name()==u"rss")rss=true;
        if(xml.name()!=u"item")continue;
        QString title,page,date,url,author;qint64 bytes=0;
        while(xml.readNextStartElement()){
            auto name=xml.name().toString();
            if(name=="enclosure"){
                url=xml.attributes().value("url").toString();
                bytes=xml.attributes().value("length").toLongLong();xml.skipCurrentElement();
            }else if(name=="title")title=xml.readElementText().simplified().left(350);
            else if(name=="link")page=xml.readElementText();
            else if(name=="author")author=xml.readElementText().left(45);
            else if(name=="pubDate")date=QDateTime::fromString(xml.readElementText(),Qt::RFC2822Date).date().toString(Qt::ISODate);
            else if(name=="torrent"){
                while(xml.readNextStartElement()){
                    if(xml.name()==u"pubDate")date=xml.readElementText().left(10);
                    else xml.skipCurrentElement();
                }
            }else xml.skipCurrentElement();
        }
        auto detail=safeUrl(page,domain);
        if(title.isEmpty()||detail.isEmpty())continue;
        QString source;
        if(mikan){
            auto torrent=safeUrl(url,domain);
            if(torrent.path().startsWith("/Download/")&&torrent.path().endsWith(".torrent"))source=torrent.toString();
        }else if(url.startsWith("magnet:?")){
            auto hash=QUrlQuery(QUrl(url)).queryItemValue("xt",QUrl::FullyDecoded);
            static const QRegularExpression pattern("(?i)^urn:btih:([0-9a-f]{40}|[a-z2-7]{32})$");
            if(pattern.match(hash).hasMatch())source="magnet:?xt=urn:btih:"+hash.mid(9);
        }
        QStringList meta{mikan?"蜜柑计划":"动漫花园"};
        if(!author.isEmpty())meta<<author;
        if(bytes>1)meta<<QLocale().formattedDataSize(bytes);
        if(!date.isEmpty())meta<<date;
        items<<QVariantMap{{"title",title},{"meta",meta.join("   ·   ")},{"detail",detail.toString()},
                            {"source",source},{"available",!source.isEmpty()}};
    }
    if(xml.hasError()||!rss){error="站点未返回有效 RSS";return {};}
    return items;
}
void Desktop::fetch(const QUrl &url,int limit,std::function<void(QByteArray,QString)> done,QByteArray payload){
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
}
void Desktop::findResources(const QString &text){
    if(!installed("search")||text.trimmed().isEmpty())return;
    QFile f(modulePage("search").toLocalFile());f.open(QFile::ReadOnly);
    auto endpoints=QJsonDocument::fromJson(f.readAll()).object();
    sources.clear();notices.clear();awaiting=2;
    auto serial=++generation;
    for(bool mikan:{true,false}){
        auto name=QString(mikan?"蜜柑":"花园");
        auto url=QUrl::fromEncoded(endpoints[mikan?"mikan":"dmhy"].toString().toUtf8()+QUrl::toPercentEncoding(text.left(80)));
        fetch(url,12*1024*1024,[this,serial,mikan,name](QByteArray data,QString error){
            if(generation!=serial)return;
            auto items=error.isEmpty()?parseFeed(data,mikan,error):QVariantList{};
            notices<<name+" "+(error.isEmpty()?QString::number(items.size())+" 条":error);
            sources.append(items);
            --awaiting;
            emit resultsReady(sources,notices.join("   ·   ")+(awaiting?"    搜索中…":""),awaiting>0);
        });
    }
}
void Desktop::request(const QString &op,const QString &value,int index){
    if(op=="manage"){if(index<0)linkAction(index,op);else filmMenu(index);return;}
    if(op=="art"){artMenu(value,index);return;}
    if(!installed("search"))return;
    if(op=="lookup"){findResources(value);return;}
    if(op=="cancel"){++generation;return;}
    if(op=="site"){
        if(QMessageBox::question(nullptr,"SidHub","复制搜索词并打开 SidHub 首页？请在浏览器中完成验证并粘贴搜索。")==QMessageBox::Yes){
            QApplication::clipboard()->setText(value);QDesktopServices::openUrl(QUrl("https://sidhub.cc/"));
        }return;
    }
    if(index<0||index>=sources.size())return;
    auto row=sources[index].toMap();
    if(op=="detail"){QDesktopServices::openUrl(row["detail"].toUrl());return;}
    auto source=row["source"].toString();
    if(op!="get"||source.isEmpty()||!enabled())return;
    QMessageBox box(QMessageBox::Question,"添加下载","",QMessageBox::Ok|QMessageBox::Cancel);
    box.setTextFormat(Qt::PlainText);box.setText(row["title"].toString()+"\n\n确认有权下载并添加到下载管理？");
    if(box.exec()!=QMessageBox::Ok)return;
    if(source.startsWith("magnet:?")){addJob(true,source);return;}
    fetch(QUrl(source),16*1024*1024,[this](QByteArray body,QString error){
        QTemporaryDir tmp;QFile file(tmp.filePath("Mikan.torrent"));
        if(!error.isEmpty()||!body.startsWith('d')||!body.contains("4:info")||!tmp.isValid()||
           !file.open(QFile::WriteOnly|QFile::NewOnly)||file.write(body)!=body.size()){
            QMessageBox::warning(nullptr,"下载管理","无法获取有效种子 "+error);return;
        }
        file.close();addJob(false,file.fileName());
    });
}
