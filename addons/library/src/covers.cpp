#include "covers.h"
#include "about.h"
#include "diary.h"
#include "library.h"
#include "titles.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QImageReader>
#include <QSaveFile>

namespace {
constexpr int patience=8000,atOnce=4;
}
Covers::Covers(Library *owner):QObject(owner),lib(owner){}
QString Covers::file(const QString &url)const{
    return lib->home+"/covers/"+QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(),QCryptographicHash::Sha1).toHex())+".img";
}
QVariantMap Covers::get(QString title,QString url,bool series){
    const auto key=Titles::key(title);
    if(key.isEmpty())return {{"state","none"}};
    if(!works.contains(key)){
        Work w;w.title=title;w.url=url;w.series=series;
        if(!url.isEmpty()&&QFile::exists(file(url))){w.cover=QUrl::fromLocalFile(file(url)).toString();w.state="ready";}
        else if(QCoreApplication::instance()->property("offlineArtwork").toBool()||!lib->autoArtwork())w.state="none";
        works.insert(key,w);
        if(w.state=="wait"){queue<<key;QMetaObject::invokeMethod(this,&Covers::next,Qt::QueuedConnection);}
    }else if(works[key].state=="wait"&&!works[key].asked&&!queue.contains(key)){
        queue<<key;QMetaObject::invokeMethod(this,&Covers::next,Qt::QueuedConnection);
    }
    const auto &w=works[key];
    return {{"state",w.state},{"cover",w.cover},{"id",w.id},{"year",w.year},{"kind",w.kind},{"name",w.name}};
}
void Covers::forget(){queue.clear();}
void Covers::next(){
    while(running<atOnce&&!queue.isEmpty()){
        const auto key=queue.takeFirst();
        auto &w=works[key];
        if(w.state!="wait"||w.asked)continue;
        w.asked=true;++running;
        // Slow is as good as missing: the place shows the name and the queue goes on.
        QTimer::singleShot(patience,this,[this,key]{done(key,"none");});
        if(!w.url.isEmpty())load(key,w.url);
        else search(key,{"bangumi",w.series?"series":"movie",w.series?"movie":"series"});
    }
}
void Covers::done(const QString &key,const QString &state){
    auto &w=works[key];
    if(w.state!="wait")return;
    w.state=state;--running;
    emit told(w.title);
    next();
}
void Covers::search(const QString &key,QStringList order){
    if(works[key].state!="wait")return;
    if(order.isEmpty()){done(key,"none");return;}
    const auto provider=order.takeFirst();
    const auto title=works[key].title;
    QStringList names=Titles::names(title)<<title;
    QUrl url;QByteArray body;
    if(provider=="bangumi"){
        url=QUrl("https://api.bgm.tv/v0/search/subjects?limit=10");
        body=QJsonDocument(QJsonObject{{"keyword",title},{"filter",QJsonObject{{"type",QJsonArray{2,6}}}}}).toJson(QJsonDocument::Compact);
    }else url=QUrl::fromEncoded("https://v3-cinemeta.strem.io/catalog/"+provider.toUtf8()+"/top/search="+QUrl::toPercentEncoding(Diary::catalogQuery(title,names))+".json");
    lib->fetch(url,2*1024*1024,[=,this](QByteArray data,QString error){
        const auto hit=error.isEmpty()?pick(provider=="bangumi"?provider:"cinemeta",data,names):QVariantMap();
        if(hit.isEmpty()){search(key,order);return;}
        auto &w=works[key];
        w.id=hit["id"].toString();w.year=hit["year"].toString();w.kind=hit["kind"].toString();w.name=hit["name"].toString();
        const auto cover=hit["cover"].toString();
        if(cover.isEmpty())done(key,"none");else load(key,cover);
    },body);
}
void Covers::load(const QString &key,QString address){
    const auto place=file(address);
    auto ready=[this,key,place]{works[key].cover=QUrl::fromLocalFile(place).toString();if(works[key].state=="none"){works[key].state="ready";emit told(works[key].title);}else done(key,"ready");};
    if(QFile::exists(place)){ready();return;}
    QUrl url(address);
    if(url.scheme()=="http")url.setScheme("https");
    if(url.scheme()!="https"){done(key,"none");return;}
    lib->fetch(url,6*1024*1024,[=,this](QByteArray bytes,QString error){
        QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);
        const auto size=error.isEmpty()?QImageReader(&buffer).size():QSize();
        if(size.height()<100||size.width()<60||size.width()>size.height()*1.3||!QDir().mkpath(QFileInfo(place).absolutePath())){done(key,"none");return;}
        QSaveFile out(place);
        if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit()){done(key,"none");return;}
        ready();
    });
}
QVariantMap Covers::about(QString title){
    const auto key=Titles::key(title);
    if(!works.contains(key))return {};
    auto &w=works[key];
    if(w.id.isEmpty()||w.words.contains("asked"))return w.words;
    w.words["asked"]=true;
    const bool series=w.kind!="movie";
    QByteArray body;
    const auto url=About::address(w.id,series,&body);
    lib->fetch(url,4*1024*1024,[this,key,series,id=w.id](QByteArray data,QString error){
        if(!error.isEmpty())return;
        const auto found=About::read(id.section(':',0,0),data);
        lib->chineseWords({id},series,found["text"].toString(),[this,key,found](QString text,bool,QString article){
            auto words=found;
            if(!text.isEmpty())words["text"]=text;
            if(!article.isEmpty())words["article"]=article;
            words["asked"]=true;works[key].words=words;
            emit told(works[key].title);
        });
    },body);
    return w.words;
}
QVariantMap Covers::pick(const QString &provider,const QByteArray &json,const QStringList &names){
    QSet<QString> wanted;
    for(const auto &name:names)if(const auto key=Titles::key(name);key.size()>=2)wanted<<key;
    const auto root=QJsonDocument::fromJson(json).object();
    if(provider=="bangumi"){
        for(const auto &v:root["data"].toArray()){
            const auto e=v.toObject();
            const auto id=e["id"].toInteger();
            if(id<=0||(!wanted.contains(Titles::key(e["name"].toString()))&&!wanted.contains(Titles::key(e["name_cn"].toString()))))continue;
            const auto images=e["images"].toObject();
            const auto name=e["name_cn"].toString().isEmpty()?e["name"].toString():e["name_cn"].toString();
            const auto place=e["platform"].toString();
            return {{"id","bangumi:"+QString::number(id)},{"cover",images["common"].toString(images["large"].toString(e["image"].toString()))},
                {"year",e["date"].toString().left(4)},{"kind",place.contains("剧场版")||place.contains("电影")?"movie":"series"},{"name",name}};
        }
    }else{
        static const QRegularExpression imdb("^tt[0-9]{6,12}$");
        for(const auto &v:root["metas"].toArray()){
            const auto e=v.toObject();
            if(!imdb.match(e["id"].toString()).hasMatch()||!wanted.contains(Titles::key(e["name"].toString())))continue;
            return {{"id","imdb:"+e["id"].toString()},{"cover",e["poster"].toString()},{"year",e["releaseInfo"].toString().left(4)},
                {"kind",e["type"].toString()=="movie"?"movie":"series"},{"name",e["name"].toString()}};
        }
    }
    return {};
}
