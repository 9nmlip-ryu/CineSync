#include "season.h"
#include "covers.h"
#include "diary.h"
// 追番日历: parsers for every metadata source, then a scanned library that logs
// a finished episode and reads air dates from a mocked Bangumi.
class DiaryFailure final:public QNetworkReply {
public:
    DiaryFailure(const QNetworkRequest &request,QObject *parent):QNetworkReply(parent){
        setRequest(request);setUrl(request.url());open(QIODevice::ReadOnly);
        QTimer::singleShot(0,this,[this]{
            setError(HostNotFoundError,"offline");setFinished(true);emit errorOccurred(HostNotFoundError);emit finished();
        });
    }
    void abort()override{}
    qint64 readData(char *,qint64)override{return -1;}
};
class DiaryTransport final:public QNetworkAccessManager {
public:
    QStringList paths;
    bool agent=false;
    bool offline=false;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        const auto url=request.url();
        paths<<url.host()+url.path();
        if(url.host()=="api.bgm.tv"||url.host()=="v3-cinemeta.strem.io")agent=request.rawHeader("User-Agent").contains("github.com/9nmlip-ryu/CineSync");
        if(offline)return new DiaryFailure(request,this);
        const auto day=[](int offset){return QDate::currentDate().addDays(offset).toString(Qt::ISODate).toUtf8();};
        QByteArray data="{}";
        if(url.host()=="api.bgm.tv"&&url.path()=="/v0/search/subjects")
            data=R"({"data":[{"id":10,"name":"North Star","name_cn":"北极星"},{"id":11,"name":"North Star Movie","name_cn":""}]})";
        else if(url.host()=="api.bgm.tv"&&url.path()=="/v0/episodes")
            data="{\"data\":[{\"type\":0,\"ep\":1,\"sort\":1,\"airdate\":\""+day(-7)+"\"},"
                 "{\"type\":0,\"ep\":2,\"sort\":2,\"airdate\":\""+day(0)+"\"},"
                 "{\"type\":0,\"ep\":3,\"sort\":3,\"airdate\":\""+day(7)+"\"}]}";
        else if(url.host()=="v3-cinemeta.strem.io"&&url.path().startsWith("/catalog/"))
            data=R"({"metas":[{"id":"tt1234567","type":"series","name":"North Star"}]})";
        else if(url.host()=="v3-cinemeta.strem.io")
            data="{\"meta\":{\"videos\":[{\"season\":1,\"episode\":1,\"released\":\""+day(-7)+"T00:00:00.000Z\"},"
                 "{\"season\":1,\"episode\":2,\"released\":\""+day(0)+"T00:00:00.000Z\"},"
                 "{\"season\":1,\"episode\":3,\"released\":\""+day(7)+"T00:00:00.000Z\"}]}}";
        return new SearchFixtureReply(request,data,this);
    }
};
static int diaryCases(){
    // Parsers
    auto bgm=Diary::episodes("bangumi",R"({"data":[{"type":0,"ep":1,"sort":1,"airdate":"2026-12-05"},
        {"type":1,"ep":1,"sort":1,"airdate":"2026-12-06"},{"type":0,"ep":0,"sort":2,"airdate":"2026-12-12"},
        {"type":0,"ep":3,"sort":3,"airdate":""}]})",1);
    CHECK(bgm.size()==2&&bgm[0].toMap()["date"]=="2026-12-05"&&bgm[1].toMap()["n"]==2);
    auto ani=Diary::episodes("anilist",R"({"data":{"Media":{"airingSchedule":{"nodes":[{"episode":4,"airingAt":1797000000}]}}}})",1);
    CHECK(ani.size()==1&&ani[0].toMap()["at"].toLongLong()==1797000000&&
          ani[0].toMap()["date"]==QDateTime::fromSecsSinceEpoch(1797000000).date().toString(Qt::ISODate));
    auto meta=Diary::episodes("cinemeta",R"({"meta":{"videos":[{"season":0,"episode":1,"released":"2026-01-01T00:00:00.000Z"},
        {"season":2,"episode":1,"released":"2026-12-19T00:00:00.000Z"},{"season":1,"episode":9,"released":"2026-02-01T00:00:00.000Z"}]}})",2);
    CHECK(meta.size()==1&&meta[0].toMap()["date"]=="2026-12-19");
    auto tmdb=Diary::episodes("tmdb",R"({"episodes":[{"episode_number":1,"air_date":"2026-10-03"},{"episode_number":2,"air_date":null}]})",1);
    CHECK(tmdb.size()==1&&tmdb[0].toMap()["n"]==1);
    CHECK(Diary::episodes("bangumi","not json",1).isEmpty());
    CHECK(Diary::episodes("bangumi",R"({"data":[{"type":0,"ep":1,"airdate":"2026-12-05","duration":"00:23:40"}]})",1)[0].toMap()["len"]==1420);
    // Minimal public episode fields sampled from the live providers.
    auto sample=Diary::episodes("bangumi",R"({"data":[{"ep":1,"sort":1,"type":0,"duration_seconds":1483,"duration":"00:24:43","airdate":"1998-10-23"}]})",1);
    CHECK(sample.size()==1&&sample.first().toMap()["len"]==1483);
    sample=Diary::episodes("anilist",R"({"data":{"Media":{"duration":24,"airingSchedule":{"nodes":[{"episode":1123,"airingAt":1743854400}]}}}})",1);
    CHECK(sample.size()==1&&sample.first().toMap()["len"]==1440);
    sample=Diary::episodes("cinemeta",R"({"meta":{"runtime":"49 min","videos":[{"episode":1,"season":1,"released":"2008-01-21T05:00:00.000Z"}]}})",1);
    CHECK(sample.size()==1&&sample.first().toMap()["len"]==2940);
    // The new shows of a season: names from Bangumi, the hour from AniList.
    const auto named=Season::bangumi(R"({"data":[
        {"id":21,"name":"Hoshi no Umi","name_cn":"星之海","date":"2026-10-04","eps":12,"tags":[{"name":"漫画改"}],"images":{"common":"https://lain.bgm.tv/a.jpg"},"collection":{"doing":4000}},
        {"id":22,"name":"Clip","date":"2026-10-05","collection":{"doing":2}},
        {"id":23,"name":"Hidden","date":"2026-10-05","nsfw":true},{"id":24,"name":"No date","date":""}]})");
    CHECK(named.size()==2&&named[0].toMap()["title"]=="星之海"&&named[0].toMap()["day"]==7&&named[0].toMap()["source"]=="漫画改");
    bool further=false;
    // The third episode goes out at a known time, so the first one was two weeks before.
    const auto third=QDateTime(QDate(2026,10,18),QTime(23,30)).toSecsSinceEpoch();
    const auto timed=Season::anilist(QString(R"({"data":{"Page":{"pageInfo":{"hasNextPage":true},"media":[
        {"id":31,"title":{"native":"Hoshi no Umi","romaji":"Hoshi no Umi"},"startDate":{"year":2026,"month":10,"day":4},"source":"MANGA","airingSchedule":{"nodes":[{"episode":3,"airingAt":%1}]}},
        {"id":32,"title":{"romaji":"Only Here"},"startDate":{"year":2026,"month":10,"day":9},"source":"ORIGINAL"},
        {"id":33,"title":{"romaji":"Some Day"},"startDate":{"year":2026}}]}}})").arg(third).toUtf8(),&further);
    CHECK(further&&timed.size()==2&&timed[0].toMap()["time"]=="23:30"&&timed[0].toMap()["date"]=="2026-10-04"&&timed[1].toMap()["source"]=="原创");
    const auto season=Season::merge(named,timed);
    CHECK(season.size()==2&&season[0].toMap()["id"]=="bangumi:21"&&season[0].toMap()["time"]=="23:30"&&season[1].toMap()["title"]=="Only Here");
    CHECK(Season::merge(named,{}).size()==2&&Season::merge({},timed).size()==2&&Season::bangumi("no").isEmpty());
    // The poster of a work that is not here belongs to the same name only.
    const QByteArray found=R"({"data":[{"id":40,"name":"Star Movie","name_cn":"星"},{"id":41,"name":"Hoshi","name_cn":"星空","date":"2024-04-01","platform":"TV","images":{"common":"https://lain.bgm.tv/b.jpg"}}]})";
    CHECK(Covers::pick("bangumi",found,{"星空"})["id"]=="bangumi:41"&&Covers::pick("bangumi",found,{"星空"})["year"]=="2024"&&Covers::pick("bangumi",found,{"星空 剧场版"}).isEmpty());
    CHECK(Covers::pick("cinemeta",R"({"metas":[{"id":"tt1234567","type":"movie","name":"Demo","poster":"https://images.metahub.space/p.jpg","releaseInfo":"2020-"}]})",{"demo"})["kind"]=="movie");
    // Watched rule: credits skipped locally, padded web videos capped by the online runtime.
    CHECK(Diary::finished(1300,1440,0,false)&&!Diary::finished(1000,1440,0,false));
    CHECK(Diary::finished(6600,7200,0,false)&&!Diary::finished(6000,7200,0,false));
    CHECK(!Diary::finished(1150,1800,0,true)&&!Diary::finished(1150,1800,1420,true));
    // Matching takes only a single exact name.
    const QByteArray hits=R"({"data":[{"id":10,"name":"North Star","name_cn":"北极星"},{"id":11,"name":"North Star Movie"}]})";
    CHECK(Diary::pick("bangumi",hits,{"北极星"},true)=="bangumi:10");
    CHECK(Diary::pick("bangumi",hits,{"South Star"},true).isEmpty());
    CHECK(Diary::pick("bangumi",R"({"data":[{"id":1,"name":"Twin"},{"id":2,"name":"Twin"}]})",{"Twin"},true).isEmpty());
    CHECK(Diary::pick("anilist",R"({"data":{"Page":{"media":[{"id":5,"format":"MOVIE","title":{"romaji":"Hoshi"}},
        {"id":6,"format":"TV","title":{"romaji":"Hoshi"},"synonyms":["Star"]}]}}})",{"Star"},true)=="anilist:6");
    CHECK(Diary::pick("cinemeta",R"({"metas":[{"id":"tt7654321","type":"movie","name":"North Star"},
        {"id":"tt1234567","type":"series","name":"North Star"}]})",{"North Star"},true)=="imdb:tt1234567");

    CHECK(Diary::catalogQuery("北极星",{"北极星","North Star"})=="North Star");
    CHECK(Diary::catalogQuery("北极星",{"2025","D:/video","x.mkv","https://example.org"})=="北极星");
    CHECK(Diary::catalogQuery("North Star",{"Another"})=="North Star");
    // Library: finish an episode, then read the month.
    QTemporaryDir home,media;CHECK(home.isValid()&&media.isValid());
    const auto first=media.filePath("[Bird] North Star S01E01 1080p HEVC CHS.mkv");
    CHECK(writeFile(first,"one")&&writeFile(media.filePath("[Bird] North Star S01E02 1080p HEVC CHS.mkv"),"two"));
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("roots",QStringList{media.path()});prefs.sync();
    auto mock=std::make_unique<DiaryTransport>();auto network=mock.get();
    Library desk(home.path(),home.filePath("no-worker"),nullptr,std::move(mock));
    QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");
    CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},5000));
    auto diary=qobject_cast<Diary*>(desk.diary());CHECK(diary);
    const auto rowForLog=desk.property("homeRows").toList().first().toMap();
    auto record=[&](QDate day){return diary->backdate(day.toString(Qt::ISODate),
        rowForLog["ident"].toInt(),rowForLog["ep"].toString(),{});};
    const QDate leap(2024,2,29);
    CHECK(record(leap).isEmpty()&&!record(leap).isEmpty());
    CHECK(!record(QDate::currentDate().addDays(1)).isEmpty());
    CHECK(diary->month(2024,2)["days"].toMap()["29"].toMap()["watched"].toList().size()==1);
    CHECK(desk.property("homeRows").toList().first().toMap()["position"].toDouble()==0);
    CHECK(diary->removeWatch(leap.toString(Qt::ISODate),rowForLog["ident"].toInt(),rowForLog["ep"].toString()));
    CHECK(diary->month(2024,2)["days"].toMap()["29"].toMap()["watched"].toList().isEmpty());
    auto progressEvent=QVariantMap{{"path",first},{"position",600.},{"duration",1440.},{"_playId",1}};
    desk.eventFromHost("media.opened",progressEvent);
    desk.eventFromHost("media.opened",{{"path",first},{"_playId",2}});
    desk.eventFromHost("media.position",progressEvent);
    desk.eventFromHost("media.position",{{"path",first},{"_playId",2},{"sample","obsolete"},{"position",560.},{"duration",1440.}});
    desk.eventFromHost("history.policy",{{"skip",true}});
    desk.eventFromHost("media.position",{{"path",first},{"_playId",2},{"position",550.},{"duration",1440.}});
    desk.eventFromHost("history.policy",{{"skip",false}});
    desk.eventFromHost("media.position",{{"path",first},{"_playId",2},{"position",550.},{"duration",1440.}});
    desk.eventFromHost("media.opened",{{"path",first},{"_playId","3"},{"_discardHistory",true}});
    desk.eventFromHost("media.position",{{"path",first},{"_playId","3"},{"position",550.},{"duration",1440.}});
    desk.eventFromHost("media.opened",{{"path",first}});
    desk.eventFromHost("media.position",{{"path",first},{"position",30.},{"duration",1440.}});
    const auto today=QDate::currentDate();
    auto month=diary->month(today.year(),today.month());
    CHECK(month["days"].toMap().isEmpty()&&month["today"].toInt()==today.day());
    desk.eventFromHost("media.position",{{"path",first},{"position",600.},{"duration",1440.}});
    desk.eventFromHost("media.position",{{"path",first},{"position",1430.},{"duration",1440.}});
    month=diary->month(today.year(),today.month());
    auto watched=month["days"].toMap()[QString::number(today.day())].toMap()["watched"].toList();
    CHECK(watched.size()==1&&watched[0].toMap()["done"].toBool()&&watched[0].toMap()["note"].toString().contains("月"));
    CHECK(watched[0].toMap()["title"].toString().endsWith("第 1 集"));
    // Watching something never follows it. The owner has to say so.
    CHECK(month["follows"].toList().isEmpty()&&diary->followed().isEmpty());
    const auto group=watched[0].toMap()["group"].toString();CHECK(!group.isEmpty());
    desk.setWatchState(group,"watching");
    CHECK(diary->month(today.year(),today.month())["follows"].toList().isEmpty());
    desk.setWatchState(group,"following");month=diary->month(today.year(),today.month());
    auto follows=month["follows"].toList();
    CHECK(follows.size()==1&&follows[0].toMap()["note"]=="正在获取更新日期");

    // Offline: no dates, a failure flag and no update marks.
    network->offline=true;
    // DiaryTransport intercepts all requests on this Library. Enable only its fake replies.
    QCoreApplication::instance()->setProperty("offlineArtwork",false);
    diary->start();diary->refresh(true);
    CHECK(QTest::qWaitFor([&]{return !diary->status()["loading"].toBool();},5000));
    CHECK(diary->status()["failed"].toBool());
    if(network->paths.contains("api.bgm.tv/v0/search/subjects"))
        CHECK(network->paths.join(",").contains("graphql.anilist.co"));
    month=diary->month(today.year(),today.month());
    CHECK(month["follows"].toList()[0].toMap()["note"]=="更新日期暂不可用");
    for(const auto &d:month["days"].toMap())CHECK(d.toMap()["updates"].toList().isEmpty());

    // Online: matched once, dates cached, today's episode is in the library.
    network->offline=false;network->paths.clear();
    diary->refresh(true);
    CHECK(QTest::qWaitFor([&]{return !diary->status()["loading"].toBool();},8000));
    CHECK(!diary->status()["failed"].toBool());
    month=diary->month(today.year(),today.month());
    const auto todays=month["days"].toMap()[QString::number(today.day())].toMap()["updates"].toList();
    CHECK(todays.size()==1&&todays[0].toMap()["act"]=="play"&&todays[0].toMap()["state"]=="已入库 · 还没看");
    CHECK(month["follows"].toList()[0].toMap()["note"].toString().contains("下次更新"));
    // Cached dates survive a later outage.
    network->offline=true;
    diary->refresh(true);
    CHECK(QTest::qWaitFor([&]{return !diary->status()["loading"].toBool();},8000));
    CHECK(!diary->status()["failed"].toBool());
    month=diary->month(today.year(),today.month());
    CHECK(month["days"].toMap()[QString::number(today.day())].toMap()["updates"].toList().size()==1);
    CHECK(network->agent);
    const auto followed=month["follows"].toList().first().toMap()["key"].toString();
    auto dayFor=[&](QDate d){
        return diary->month(d.year(),d.month())["days"].toMap()[QString::number(d.day())].toMap();
    };
    const auto original=todays.first().toMap()["edit"].toMap();
    auto plan=original;
    const auto future=today.addMonths(2);
    plan["title"]="星";plan["date"]=future.toString(Qt::ISODate);plan["time"]="20:20";
    plan["episode"]=1;plan["end"]=3;plan["interval"]=7;
    CHECK(diary->editPlan(original,plan,false).isEmpty());
    CHECK(!diary->editPlan(original,plan,false).isEmpty());
    diary->refresh(true);
    CHECK(QTest::qWaitFor([&]{return !diary->status()["loading"].toBool();},8000));
    CHECK(dayFor(today)["updates"].toList().isEmpty());
    const auto edited=dayFor(future.addDays(14))["updates"].toList();
    CHECK(edited.size()==1&&edited.first().toMap()["episode"].toInt()==3);
    CHECK(edited.first().toMap()["edit"].toMap()["time"]=="20:20");
    CHECK(diary->editPlan(edited.first().toMap()["edit"].toMap(),{},true).isEmpty());
    CHECK(dayFor(today)["updates"].toList().first().toMap()["act"]=="play");
    const auto watch=watched.first().toMap();
    const auto date=watch["date"].toString(),episode=watch["episode"].toString();
    const int id=watch["id"].toInt();
    CHECK(!diary->setWatchDone(date,id,"S01E99",false));
    CHECK(diary->setWatchDone(date,id,episode,false));
    CHECK(!dayFor(today)["watched"].toList().first().toMap()["done"].toBool());
    desk.eventFromHost("media.position",{{"path",first},{"position",1430.},{"duration",1440.}});
    CHECK(!dayFor(today)["watched"].toList().first().toMap()["done"].toBool());
    CHECK(diary->setWatchDone(date,id,episode,true));
    CHECK(dayFor(today)["watched"].toList().first().toMap()["done"].toBool());
    CHECK(diary->progress()[QString::number(id)].toDouble()>.99);
    diary->hide(followed);
    CHECK(!desk.undoText().isEmpty()&&diary->month(today.year(),today.month())["follows"].toList().isEmpty());
    desk.undoRemoval();
    CHECK(desk.undoText().isEmpty()&&!diary->month(today.year(),today.month())["follows"].toList().isEmpty());
    const QString rule(64,'a'),rulePath="tracking/rules/"+rule;
    prefs.setValue(rulePath,QVariantMap{{"id",rule},{"title","North Star"},{"group",followed.section('#',0,-2)},
                                       {"season",1},{"enabled",true}});
    prefs.sync();
    CHECK(diary->month(today.year(),today.month())["follows"].toList().first().toMap()["rule"]==rule);
    diary->hide(followed);
    CHECK(prefs.contains(rulePath)&&!prefs.value(rulePath).toMap()["enabled"].toBool());
    CHECK(diary->month(today.year(),today.month())["follows"].toList().isEmpty());
    desk.undoRemoval();
    CHECK(prefs.value(rulePath).toMap()["enabled"].toBool());
    prefs.remove(rulePath);prefs.sync();
    QTemporaryDir individual;CHECK(individual.isValid());
    const auto one=individual.filePath("one.mp4");
    CHECK(writeFile(one,"one")&&writeFile(individual.filePath("two.mp4"),"two"));
    auto indexed=indexMovies(":memory:",{one},std::make_shared<std::atomic_bool>(false));
    CHECK(indexed.rows.size()==1&&indexed.rows[0].toMap()["path"]==one);
    CHECK(!desk.importDrop({QUrl("https://example.invalid/video.mp4")}));
    desk.eventFromHost("media.opened",{{"path",media.filePath("[Bird] North Star S01E02 1080p HEVC CHS.mkv")}});
    desk.eventFromHost("media.position",{{"path",media.filePath("[Bird] North Star S01E02 1080p HEVC CHS.mkv")},{"position",600.},{"duration",1440.}});
    const auto pair=dayFor(today)["watched"].toList();
    CHECK(pair.size()==2&&pair.last().toMap()["note"]=="看到 00:10:00 / 00:24:00");
    // The same days as one row of keys, for the week and the season.
    const auto span=diary->span(date,1);
    CHECK(span.size()==1&&span.contains(date)&&span[date].toMap()["watched"].toList()==pair);
    CHECK(diary->span("nonsense",7).isEmpty()&&diary->span(today.addDays(-3).toString(Qt::ISODate),7).contains(date));
    diary->startAt("series/x#1",4);CHECK(diary->startOf("series/x#1")==4);
    diary->startAt("series/x#1",1);CHECK(diary->startOf("series/x#1")<=1);
    CHECK(!diary->removeWatch(date,id,"S01E99"));
    diary->deferRemoval(date,id,episode);
    const auto ticket=dayFor(today)["watched"].toList().first().toMap()["ticket"].toInt();
    CHECK(ticket>0);
    diary->undoWatch(ticket);
    CHECK(dayFor(today)["watched"].toList()==pair);
    CHECK(diary->removeWatch(date,id,episode));
    CHECK(dayFor(today)["watched"].toList()==QVariantList{pair.last()});
    CHECK(QFile::exists(first));
    // Clearing the play history also clears the diary log.
    desk.eventFromHost("history.clear",{});
    desk.eventFromHost("media.position",{{"path",media.filePath("[Bird] North Star S01E02 1080p HEVC CHS.mkv")},{"position",600.},{"duration",1440.}});
    month=diary->month(today.year(),today.month());
    CHECK(month["days"].toMap()[QString::number(today.day())].toMap()["watched"].toList().isEmpty());
    return 0;
}
