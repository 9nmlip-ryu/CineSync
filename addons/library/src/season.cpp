#include "season.h"
#include "library.h"
#include "titles.h"
#include <QCoreApplication>
#include <QSaveFile>
#include <algorithm>

namespace {
QString nameOf(int year,int quarter){return QString::number(year)+"-"+QString::number(quarter+1);}
// Broadcast hours are Japanese ones; shown here in the time of this computer.
QString origin(const QStringList &tags){
    for(const auto &tag:tags){
        if(tag.contains("原创"))return "原创";
        if(tag.contains("小说改")||tag.contains("轻小说改"))return "小说改";
        if(tag.contains("漫画改")||tag.contains("漫改"))return "漫画改";
        if(tag.contains("游戏改"))return "其他";
    }
    return {};
}
}
Season::Season(Library *owner,QObject *parent):QObject(parent),lib(owner){}
QString Season::file(const QString &key)const{
    return QFileInfo(lib->prefs.fileName()).absolutePath()+"/seasons/"+key+".json";
}
QVariantMap Season::list(int year,int quarter){
    if(year<1960||year>2100||quarter<0||quarter>3)return {};
    const auto key=nameOf(year,quarter);
    auto &shelf=shelves[key];
    const auto now=QDateTime::currentSecsSinceEpoch();
    if(!shelf.asked&&shelf.rows.isEmpty()){
        QFile saved(file(key));
        if(saved.open(QIODevice::ReadOnly)){
            const auto root=QJsonDocument::fromJson(saved.read(4*1024*1024)).object();
            shelf.rows=root["rows"].toArray().toVariantList();shelf.at=root["at"].toInteger();
        }
    }
    const auto today=QDate::currentDate();
    const bool past=QDate(year,quarter*3+1,1).addMonths(4)<today;
    const qint64 fresh=past?90*24*3600:24*3600;
    if(!shelf.asked&&now-shelf.at>fresh){
        shelf.asked=true;
        QMetaObject::invokeMethod(this,[this,year,quarter]{ask(year,quarter);},Qt::QueuedConnection);
    }
    return {{"rows",shelf.rows},{"loading",shelf.open>0||(shelf.asked&&!shelf.failed&&!shelf.at)},{"failed",shelf.failed&&shelf.rows.isEmpty()}};
}
void Season::retry(int year,int quarter){
    auto &shelf=shelves[nameOf(year,quarter)];
    if(shelf.open)return;
    shelf.asked=true;shelf.failed=false;++serial;emit changed();
    ask(year,quarter);
}
void Season::ask(int year,int quarter){
    const auto key=nameOf(year,quarter);
    auto &shelf=shelves[key];
    if(QCoreApplication::instance()->property("offlineArtwork").toBool()){shelf.failed=true;++serial;emit changed();return;}
    shelf.named.clear();shelf.timed.clear();shelf.failed=false;
    for(int m=1;m<=3;++m){
        ++shelf.open;
        const QUrl url(QString("https://api.bgm.tv/v0/subjects?type=2&cat=1&year=%1&month=%2&sort=date&limit=50").arg(year).arg(quarter*3+m));
        lib->fetch(url,4*1024*1024,[this,key](QByteArray data,QString error){
            if(error.isEmpty())shelves[key].named+=bangumi(data);
            arrived(key,error.isEmpty());
        });
    }
    hours(year,quarter,1);
    ++serial;emit changed();
}
void Season::hours(int year,int quarter,int page){
    static const QStringList names{"WINTER","SPRING","SUMMER","FALL"};
    const auto key=nameOf(year,quarter);
    ++shelves[key].open;
    const auto body=QJsonDocument(QJsonObject{{"query","query($s:MediaSeason,$y:Int,$p:Int){Page(page:$p,perPage:50){pageInfo{hasNextPage} media(season:$s,seasonYear:$y,type:ANIME,format_in:[TV,TV_SHORT,ONA],isAdult:false,sort:POPULARITY_DESC){id source episodes countryOfOrigin title{native romaji} startDate{year month day} coverImage{large} airingSchedule(perPage:1){nodes{episode airingAt}} nextAiringEpisode{episode airingAt}}}}"},
        {"variables",QJsonObject{{"s",names[quarter]},{"y",year},{"p",page}}}}).toJson(QJsonDocument::Compact);
    lib->fetch(QUrl("https://graphql.anilist.co"),4*1024*1024,[this,key,year,quarter,page](QByteArray data,QString error){
        bool more=false;
        if(error.isEmpty())shelves[key].timed+=anilist(data,&more);
        if(more&&page<2)hours(year,quarter,page+1);
        arrived(key,error.isEmpty());
    },body);
}
void Season::arrived(const QString &key,bool ok){
    auto &shelf=shelves[key];
    --shelf.open;
    if(!ok)shelf.failed=true;
    if(shelf.open>0)return;
    const auto rows=merge(shelf.named,shelf.timed);
    if(!rows.isEmpty()){
        shelf.rows=rows;
        // A season that only half arrived is asked for again at the next start.
        shelf.at=shelf.failed?1:QDateTime::currentSecsSinceEpoch();
        if(!shelf.failed){
            const auto path=file(key);
            QDir().mkpath(QFileInfo(path).absolutePath());
            QSaveFile out(path);
            if(out.open(QIODevice::WriteOnly)){
                out.write(QJsonDocument(QJsonObject{{"at",shelf.at},{"rows",QJsonArray::fromVariantList(rows)}}).toJson(QJsonDocument::Compact));
                out.commit();
            }
        }
    }else if(!shelf.failed)shelf.at=QDateTime::currentSecsSinceEpoch();
    shelf.named.clear();shelf.timed.clear();
    ++serial;emit changed();
}
QVariantList Season::bangumi(const QByteArray &json){
    QVariantList out;
    for(const auto &v:QJsonDocument::fromJson(json).object()["data"].toArray()){
        const auto e=v.toObject();
        const auto id=e["id"].toInteger();
        const auto native=e["name"].toString().trimmed(),name=e["name_cn"].toString().trimmed();
        const auto date=QDate::fromString(e["date"].toString(),Qt::ISODate);
        if(id<=0||(native.isEmpty()&&name.isEmpty())||!date.isValid()||e["nsfw"].toBool())continue;
        QStringList tags;
        for(const auto &t:e["tags"].toArray())tags<<t.toObject()["name"].toString();
        for(const auto &t:e["meta_tags"].toArray())tags<<t.toString();
        const auto images=e["images"].toObject();
        out<<QVariantMap{{"id","bangumi:"+QString::number(id)},{"title",name.isEmpty()?native:name},{"native",native},
            {"cover",images["common"].toString(images["large"].toString())},{"date",date.toString(Qt::ISODate)},{"day",date.dayOfWeek()},{"time",QString()},
            {"episodes",qMax(e["eps"].toInt(),e["total_episodes"].toInt())},{"source",origin(tags)},{"marks",e["collection"].toObject()["doing"].toInt()+e["rating"].toObject()["total"].toInt()}};
    }
    return out;
}
QVariantList Season::anilist(const QByteArray &json,bool *more){
    const auto page=QJsonDocument::fromJson(json).object()["data"].toObject()["Page"].toObject();
    if(more)*more=page["pageInfo"].toObject()["hasNextPage"].toBool();
    QVariantList out;
    for(const auto &v:page["media"].toArray()){
        const auto e=v.toObject();
        const auto id=e["id"].toInteger();
        const auto title=e["title"].toObject();
        const auto native=title["native"].toString().trimmed(),roman=title["romaji"].toString().trimmed();
        if(id<=0||(native.isEmpty()&&roman.isEmpty()))continue;
        const auto start=e["startDate"].toObject();
        auto date=QDate(start["year"].toInt(),start["month"].toInt(),start["day"].toInt());
        // One known hour is enough, the others follow a week apart.
        auto known=e["airingSchedule"].toObject()["nodes"].toArray().first().toObject();
        if(known["airingAt"].toInteger()<=0)known=e["nextAiringEpisode"].toObject();
        QString time;int day=date.isValid()?date.dayOfWeek():0;
        if(const auto at=known["airingAt"].toInteger();at>0){
            const auto when=QDateTime::fromSecsSinceEpoch(at);
            time=when.toString("HH:mm");day=when.date().dayOfWeek();
            date=when.date().addDays(-7*(qMax(1,known["episode"].toInt())-1));
        }
        if(!date.isValid())continue;
        const auto from=e["source"].toString();
        out<<QVariantMap{{"id","anilist:"+QString::number(id)},{"title",native.isEmpty()?roman:native},{"native",native},{"roman",roman},
            {"cover",e["coverImage"].toObject()["large"].toString()},{"date",date.toString(Qt::ISODate)},{"day",day},{"time",time},{"episodes",e["episodes"].toInt()},
            {"source",from=="ORIGINAL"?"原创":from=="MANGA"||from=="WEB_MANGA"?"漫画改":from.contains("NOVEL")&&from!="VISUAL_NOVEL"?"小说改":from.isEmpty()?"":"其他"}};
    }
    return out;
}
QVariantList Season::merge(const QVariantList &named,const QVariantList &timed){
    QHash<QString,QVariantMap> hours;
    for(const auto &v:timed){const auto e=v.toMap();hours.insert(Titles::key(e["title"].toString()),e);}
    QVariantList out;QSet<QString> met,ids;
    for(const auto &v:named){
        auto e=v.toMap();
        if(ids.contains(e["id"].toString()))continue;
        ids.insert(e["id"].toString());
        const auto key=Titles::key(e["native"].toString());
        const auto other=hours.value(key);
        // Nobody follows it and nobody lists its hour: reruns, clips and advertisements.
        if(other.isEmpty()&&!timed.isEmpty()&&e["marks"].toInt()<20)continue;
        if(!other.isEmpty()){
            met.insert(key);
            for(const auto &field:{"day","time","date","roman"})if(!other[field].toString().isEmpty())e[field]=other[field];
            if(e["source"].toString().isEmpty())e["source"]=other["source"];
            if(e["cover"].toString().isEmpty())e["cover"]=other["cover"];
            if(!e["episodes"].toInt())e["episodes"]=other["episodes"];
        }
        e.remove("marks");
        out<<e;
    }
    for(const auto &v:timed){
        const auto e=v.toMap();
        if(!met.contains(Titles::key(e["title"].toString())))out<<e;
    }
    std::stable_sort(out.begin(),out.end(),[](const QVariant &a,const QVariant &b){
        const auto x=a.toMap(),y=b.toMap();
        const auto p=x["time"].toString(),q=y["time"].toString();
        return p.isEmpty()!=q.isEmpty()?q.isEmpty():p<q;
    });
    return out;
}
