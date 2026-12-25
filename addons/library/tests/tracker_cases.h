#include "tracker.h"
#include "version_policy.h"
class EpisodeTransport final:public QNetworkAccessManager {
public:
    int hits=0;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        ++hits;
        QByteArray data="<rss><channel>";
        if(request.url().host()=="nyaa.si"){
            int next=1;
            for(const auto *tag:{"[Alt] North Star S01E02 720p AVC CHT","[Bird] North Star S01E02 1080p HEVC CHS",
                                 "[Bird] North Star S01E01 1080p HEVC CHS","[Bird] North Star S02E05 1080p HEVC CHS",
                                 "[Bird] North Star S01E04 1080p HEVC CHS","[Bird] North Star S01E05-08 1080p HEVC CHS",
                                 "[Bird] North Star S01E06 PV 1080p HEVC CHS","[Bird] North Star Movie S01E07 1080p HEVC CHS",
                                 "[Bird] North Star S01E09 1080p HEVC CHS","[Other] North Star S01E08 720p AVC CHT"}){
                const auto id=QByteArray::number(next++);
                data+=QByteArray("<item><title>")+tag+"</title><guid>https://nyaa.si/view/"+id+
                      "</guid><link>magnet:?xt=urn:btih:"+id.rightJustified(40,'f')+"</link></item>";
            }
        }
        return new SearchFixtureReply(request,data+"</channel></rss>",this);
    }
};
static int trackingCases(){
    using namespace VersionPolicy;
    const qint64 start=2100000000;
    CHECK(mayFetch(0,false,false,12,start,start)&&mayFetch(1,false,false,12,start,start));
    CHECK(!mayFetch(2,false,false,12,start,start+21600)&&mayFetch(2,true,false,12,start,start+21600));
    CHECK(mayFetch(2,false,false,12,start,start+43200)&&!mayFetch(2,false,true,12,start,start+86400));
    CHECK(interval(start,start+43200)==3600&&interval(start,start+86400)==21600&&
          interval(start,start+7*86400)==86400&&!interval(start,start+30*86400));
    QVariantMap requirements{{"sub","中文"},{"target_team","Bird"},{"teamAliases",QStringList{"A"}}};
    CHECK(!matches(requirements,{{"sub","字幕未知"}},true)&&!matches(requirements,{{"sub","无字幕"}},true));
    CHECK(matches(requirements,{{"sub","简中"}},true)&&matches(requirements,{{"team","A"}},false));
    QVariantMap prior{{"ep","S01E09"},{"groupId","test"},{"durationMs",1200000},{"subtitleProbed",true},{"sample","old"},{"audioTracks",QStringList{"ja/stereo"}}};
    auto improved=prior;improved["sample"]="new";
    CHECK(comparable(prior,improved,"")&&!comparable(prior,improved,"简中"));
    CHECK(!canCopyResume(prior,improved,30,false,false)&&canCopyResume(prior,improved,30,false,true));
    CHECK(!canCopyResume(prior,improved,30,true,true)&&!canCopyResume(prior,improved,1200,false,true));
    improved["episodeOrigin"]="organized";CHECK(comparable(prior,improved,""));
    improved["customEpisode"]=true;CHECK(!comparable(prior,improved,""));
    improved.remove("customEpisode");
    improved["ep"]="S02E09";CHECK(!comparable(prior,improved,""));
    improved["ep"]="S01E09";improved["durationMs"]=1250000;CHECK(!comparable(prior,improved,""));
    CHECK(!canCopyResume(prior,improved,30,false,true));
    QVariantList files{QVariantList{0,"Episode.S01E02.mkv",500},QVariantList{1,"Episode.S01E02.zh.srt",23},
        QVariantList{2,"not-media.exe",33},QVariantList{3,"Other.zh.srt",50}};
    auto selection=Tracker::safeSelection(files,2);
    CHECK(selection.size()==2&&selection[0]==0&&selection[1]==1);
    CHECK(Tracker::safeSelection(files,3).isEmpty());
    files<<QVariant(QVariantList{4,"Other.mkv",200});
    CHECK(Tracker::safeSelection(files,2).isEmpty());
    QTemporaryDir home,media;CHECK(home.isValid()&&media.isValid());
    const auto a=media.filePath("one"),b=media.filePath("two");
    CHECK(QDir().mkpath(a)&&QDir().mkpath(b));
    const auto file=a+"/[Bird] North Star S01E01 1080p HEVC CHS.mkv";
    CHECK(writeFile(file,"one")&&writeFile(a+"/[Bird] North Star S01E03 1080p HEVC CHS.mkv","three")&&
          writeFile(b+"/Other.2nd.Season.E02.mkv","other"));
    const auto db=home.filePath("scan.sqlite");
    auto stop=std::make_shared<std::atomic_bool>(false);
    auto full=indexMovies(db,{media.path()},stop);
    CHECK(full.inspected==3&&full.raw.size()==3);
    bool second=false;
    for(auto row:full.rows)if(row.toMap()["ep"]=="S02E02")second=true;
    CHECK(second);
    auto extra=b+"/New.S03E01.mkv";
    CHECK(writeFile(extra,"added"));
    auto delta=indexChanged(db,{media.path()},stop,{b},full.raw,full.directories);
    CHECK(delta.inspected==1&&delta.retained==2&&delta.reused==1&&delta.rows.size()==4);
    CHECK(QFile::remove(extra));
    delta=indexChanged(db,{media.path()},stop,{b},delta.raw,delta.directories);
    CHECK(delta.inspected==0&&delta.retained==2&&delta.rows.size()==3);
    auto series=[](int n,QString id,QString title)->QVariantMap{
        return {{"title",title},{"series",true},{"season",n},{"providerId",id}};
    };
    auto first=series(1,"bangumi:10","North Star"),next=series(2,"bangumi:20","North Star Season 2");
    auto both=Titles::resolve({first,next});
    CHECK(both[1].toMap()["groupRef"]=="bangumi:10"&&both[1].toMap()["providerId"]=="bangumi:20");
    CHECK(!Titles::resolve({first,next,series(1,"bangumi:30","North Star")})[1].toMap().contains("groupRef"));
    auto local=Titles::resolve({series(1,"","North Star"),series(2,"","North Star 第二季")});
    CHECK(local[0].toMap()["canonical"]==local[1].toMap()["canonical"]);
    QFile source(":/Releases.js");CHECK(source.open(QIODevice::ReadOnly));
    QJSEngine js;
    auto recommendation=js.evaluate(QString::fromUtf8(source.readAll())+QString::fromUtf8(R"JS(
        const groupA = parse({title:"[Bird] North Star S01E04 1080p HEVC CHS",available:true,index:17})
        const groupB = parse({title:"[Alt] North Star S01E04 720p AVC CHT",available:true,index:18})
        groupA.score=groupB.score=100
        const history={names:["North Star"],series:true,seasonMap:{1:{entries:[{num:1,files:[{filename:"[Bird] North Star S01E01 1080p HEVC CHS.mkv"}]}]}}}
        const result=recommendations([groupB,groupA],{title:"North Star",series:true},1,[history])
        result[1].hint.startsWith("推荐") && result[1].score>result[0].score && result[1].raw.index===17 && !groupA.hint
    )JS"));
    CHECK(recommendation.isBool()&&recommendation.toBool());
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("roots",QStringList{media.path()});prefs.setValue("sort/default",media.path());prefs.sync();
    auto mock=std::make_unique<EpisodeTransport>();auto network=mock.get();
    Library desk(home.path(),home.filePath("no-worker"),nullptr,std::move(mock));
    QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");
    CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},5000));
    int fileId=0;
    for(auto v:desk.movies())if(v.toMap()["path"]==file)fileId=v.toMap()["ident"].toInt();
    auto tracker=qobject_cast<Tracker*>(desk.tracking());CHECK(tracker&&fileId);
    TestShell shell(&desk);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("desk",&shell);
    engine.load(QUrl("qrc:/test.qml"));
    CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);win->show();
    auto page=win->findChild<QQuickItem*>("library");CHECK(page);
    CHECK(QMetaObject::invokeMethod(page,"switchPage",Q_ARG(QVariant,QVariant(1))));
    page->setProperty("home",false);
    CHECK(QMetaObject::invokeMethod(page,"choose",Q_ARG(QVariant,QVariant("series/northstar"))));
    auto entry=win->findChild<QQuickItem*>("trackSeason");
    CHECK(entry&&entry->isVisible());
    auto popup=win->findChild<QObject*>("trackingPanel");
    // The key opens the short settings. What is left out there is one click further.
    CHECK(popup&&QMetaObject::invokeMethod(entry,"clicked"));
    auto brief=win->findChild<QObject*>("trackBox");
    CHECK(brief&&QTest::qWaitFor([&]{return brief->property("visible").toBool();},1000));
    brief->setProperty("loads",true);
    auto more=win->findChild<QObject*>("trackOptions");CHECK(more&&QMetaObject::invokeMethod(more,"clicked"));
    CHECK(QTest::qWaitFor([&]{return popup->property("visible").toBool();},1000));
    auto current=tracker->state()["current"].toMap();
    CHECK(current["from"].toInt()==4&&current["gaps"]=="2"&&!current["enabled"].toBool());
    const auto key=current["id"].toString();
    CHECK(current["prefer_team"]=="Bird");
    auto find=win->findChild<QObject*>("findEpisodes");
    CHECK(find&&QMetaObject::invokeMethod(find,"clicked"));
    auto done=[&]{return QTest::qWaitFor([&]{return !tracker->working();},5000);};
    CHECK(done()&&network->hits>0);
    auto options=tracker->state()["rows"].toList();
    auto list=win->findChild<QObject*>("trackingList");
    CHECK(list&&list->property("count").toInt()==4);
    if(qApp->arguments().contains("--snapshot")){
        QTest::qWait(360);
        CHECK(win->grabWindow().save("tracking-preview.png"));
        auto policy=win->findChild<QObject*>("versionPolicy");CHECK(policy);
        policy->setProperty("currentIndex",2);QTest::qWait(220);
        CHECK(win->grabWindow().save("tracking-policy.png"));
        policy->setProperty("currentIndex",0);
    }
    CHECK(options.size()==4&&options.first().toMap()["episode"].toInt()==2);
    current["until"]=8;
    CHECK(options.first().toMap()["summary"].toString().contains("Bird")&&desk.jobs().isEmpty());
    current["team"]="Bird";current["codec"]="HEVC";current["sub"]="简中";current["quality"]="1080p";
    tracker->lookup(current);CHECK(done()&&tracker->state()["rows"].toList().size()==2);
    tracker->queue({0,0,5});CHECK(done()&&desk.jobs().size()==1);
    tracker->save(current);CHECK(!tracker->state()["current"].toMap()["enabled"].toBool());
    auto activate=current;activate["startTracking"]=true;
    tracker->save(activate);CHECK(tracker->state()["current"].toMap()["enabled"].toBool());
    CHECK(QMetaObject::invokeMethod(popup,"close"));
    QTest::qWait(350);
    tracker->poll();CHECK(done()&&desk.jobs().size()==2);
    auto rule=tracker->state()["current"].toMap();
    CHECK(rule["queued"].toList()==QVariantList{4});
    prefs.sync();CHECK(prefs.value("tracking/rules/"+key).toMap()["queued"].toList()==QVariantList{4});
    auto count=network->hits;tracker->poll();CHECK(count==network->hits);
    tracker->enable(key,true);prefs.setValue("roots",QStringList{media.path(),media.filePath("missing")});prefs.sync();
    tracker->poll();CHECK(network->hits==count);
    prefs.setValue("roots",QStringList{media.path()});prefs.sync();
    tracker->enable(key,false);tracker->poll();CHECK(count==network->hits);
    CHECK(tracker->select(key)&&!tracker->state()["current"].toMap()["enabled"].toBool());
    tracker->save(current);
    CHECK(!tracker->state()["current"].toMap()["enabled"].toBool());
    tracker->poll();CHECK(count==network->hits);
    tracker->enable(key,true);tracker->close();tracker->poll();CHECK(done()&&desk.jobs().size()==2);
    // After sleep the persisted first-seen time, not the most recent poll, drives the wait.
    CHECK(tracker->select(key));
    auto wait=tracker->state()["current"].toMap();
    wait["from"]=8;wait["until"]=8;wait["strategy"]=2;wait["hours"]=12;
    for(auto field:VersionPolicy::fields)wait[field]="";
    wait["target_team"]="Bird";wait["only"]=false;
    const auto due=wait["next"];
    tracker->save(wait);CHECK(tracker->state()["current"].toMap()["next"]==due);
    tracker->enable(key,true);tracker->close();tracker->poll();
    CHECK(done()&&desk.jobs().size()==2);
    auto path="tracking/rules/"+key;prefs.sync();
    auto waiting=prefs.value(path).toMap();auto times=waiting["timeline"].toMap();
    auto early=times["8"].toMap();CHECK(early["first"].toLongLong()>0);
    early["first"]=QDateTime::currentSecsSinceEpoch()-13*3600;times["8"]=early;
    waiting["timeline"]=times;waiting["next"]=0;waiting["only"]=true;
    prefs.setValue(path,waiting);prefs.sync();tracker->poll();CHECK(done()&&desk.jobs().size()==2);
    waiting["only"]=false;waiting["sub"]="简中";
    prefs.setValue(path,waiting);prefs.sync();tracker->poll();CHECK(done()&&desk.jobs().size()==2);
    waiting["sub"]="";prefs.setValue(path,waiting);prefs.sync();tracker->poll();
    CHECK(done()&&desk.jobs().size()==3);
    tracker->enable(key,true);tracker->poll();CHECK(done()&&desk.jobs().size()==3);
    prefs.sync();CHECK(prefs.value(path).toMap()["timeline"].toMap()["8"].toMap()["early"].toBool());
    tracker->remove(key);CHECK(tracker->state()["rules"].toList().isEmpty()&&desk.jobs().size()==3);
    qInfo()<<"Offline season tracking, ranking, queue, incremental indexing and identity checks passed";
    return 0;
}
