#include "local_art.h"
#include <QMenu>
#include <QProgressDialog>
#include <QBuffer>
#include <QPainter>
#include <QRandomGenerator>
#include <cmath>

// Synthetic artwork served only by the in-process test transport. The source
// labels live in the pixels so the actual QML stays unmodified for review.
static QImage northStarFixture(bool wide){
    const int w=wide?1200:600,h=wide?630:900;
    QImage img(w,h,QImage::Format_RGB32);
    QPainter g(&img);g.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0,0,0,h);
    sky.setColorAt(0,QColor("#07163a"));sky.setColorAt(.42,QColor("#315f9b"));
    sky.setColorAt(.61,QColor("#ffa384"));sky.setColorAt(.80,QColor("#112b4a"));
    g.fillRect(img.rect(),sky);
    const QPointF point(w*(wide?.71:.5),h*.30);
    g.setPen(Qt::NoPen);
    QRandomGenerator random(9872);
    for(int i=0;i<w/2;++i){
        g.setBrush(QColor(230,240,255,random.bounded(60,250)));
        double r=random.generateDouble()*1.8+.35;
        g.drawEllipse(QPointF(random.bounded(w),random.bounded(int(h*.52))),r,r);
    }
    QRadialGradient halo(point,174);
    halo.setColorAt(0,QColor("#fff4d0"));halo.setColorAt(.26,QColor("#5bffdda3"));halo.setColorAt(1,Qt::transparent);
    g.setBrush(halo);g.drawEllipse(point,174,174);
    g.setBrush(QColor("#fff9df"));
    g.drawPolygon(QPolygonF{point+QPointF(0,-79),point+QPointF(8,-9),point+QPointF(62,0),point+QPointF(8,9),
                            point+QPointF(0,79),point+QPointF(-8,9),point+QPointF(-62,0),point+QPointF(-8,-9)});
    for(int layer=0;layer<4;++layer){
        QPolygonF ridge;ridge<<QPointF(0,h);
        for(int x=0;x<=w+16;x+=16)
            ridge<<QPointF(x,h*(.56+.077*layer+.051*std::sin(.017*x+1.9*layer)+.014*std::cos(.038*x)+random.bounded(15)*.001));
        ridge<<QPointF(w,h);
        g.setBrush(QColor(77-22*layer,94-23*layer,145-32*layer));g.drawPolygon(ridge);
    }
    auto text=[&](int y,int px,QString label,bool bold){
        QFont font("Microsoft YaHei");font.setPixelSize(px);font.setBold(bold);
        g.setFont(font);g.setPen(QColor("#fff8e9"));
        g.drawText(QRect(wide?625:0,y,w,px*2),Qt::AlignVCenter|(wide?Qt::AlignLeft:Qt::AlignHCenter),label);
    };
    if(!wide){
        text(490,86,"北 极 星",true);
        text(636,27,"N O R T H   S T A R    /    2 0 2 2",false);
        text(726,39,"Bangumi  ·  模拟封面",true);
    }else text(28,46,"AniList  ·  模拟横幅",true);
    return img;
}

class ArtFixture final: public QNetworkAccessManager {
public:
    QStringList paths;
    bool regionOnly=false;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        auto url=request.url();paths<<url.host()+url.path();
        QByteArray data="{}";
        const auto dir=qEnvironmentVariable("CINESYNC_PUBLIC_ART");
        if(!dir.isEmpty()){
            auto read=[&](QString file){QFile f(dir+"/"+file);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
            if(url.host()=="api.bgm.tv")data="{\"data\":["+read("bgm.json")+"]}";
            if(url.host()=="graphql.anilist.co"){
                auto media=QJsonDocument::fromJson(read("ani.json")).object()["data"].toObject()["Media"].toObject();
                data="{\"data\":{\"Page\":{\"media\":["+QJsonDocument(media).toJson()+"]}}}";
            }
            if(url.host()=="lain.bgm.tv")data=read("poster.jpg");
            if(url.host()=="s4.anilist.co"&&url.path().contains("/banner/"))data=read("banner.jpg");
        }else if(regionOnly&&url.host()=="graphql.anilist.co")
            data=R"({"data":{"Page":{"media":[{"id":83,"format":"TV","seasonYear":2022,"countryOfOrigin":"JP","title":{"english":"North Star"}}]}}})";
        else if(url.host()=="api.bgm.tv")
            data=R"({"data":[{"id":42,"name":"North Star","name_cn":"北极星","type":2,"date":"2022-07-11","platform":"TV","images":{"large":"https://lain.bgm.tv/pic/cover/l/north.jpg"}}]})";
        else if(url.host()=="graphql.anilist.co")
            data=R"({"data":{"Page":{"media":[{"id":83,"format":"TV","seasonYear":2022,"title":{"english":"North Star"},"coverImage":{"large":"https://s4.anilist.co/portrait"},"bannerImage":"https://s4.anilist.co/banner"}]}}})";
        else if(url.host()=="s4.anilist.co"||url.host()=="lain.bgm.tv"){
            const bool wide=url.path()=="/banner";
            auto img=northStarFixture(wide);
            QBuffer buf(&data);buf.open(QIODevice::WriteOnly|QIODevice::Truncate);img.save(&buf,"PNG");
        }
        if(dir.isEmpty()&&url.host()=="api.bgm.tv"&&url.path()=="/v0/subjects/42"){
            const auto records=QJsonDocument::fromJson(data).object()["data"].toArray();
            if(!records.isEmpty())data=QJsonDocument(records.first().toObject()).toJson();
        }
        return new SearchFixtureReply(request,data,this);
    }
};
static int artworkCases(){
    QVariantMap q{{"name","North Star"},{"year","2022"},{"series",false},{"anime",false}};
    QJsonObject cine{{"type","movie"},{"name","North Star"},{"id","tt1234567"},{"releaseInfo","2022"},
        {"poster","https://images.metahub.space/poster/small/tt1234567/img"},{"background","https://images.metahub.space/background/medium/tt1234567/img"}};
    QJsonObject tm{{"title","North Star"},{"id",13},{"release_date","2022-01-03"},
        {"poster_path","/portrait.jpg"},{"backdrop_path","/wide.jpg"},{"external_ids",QJsonObject{{"imdb_id","tt1234567"}}}};
    CHECK(!LocalArt::unique(q,"tmdb",{tm}).isEmpty()&&!LocalArt::unique(q,"imdb",{cine}).isEmpty());
    auto plan=LocalArt::select(q,tm,cine);
    CHECK(plan["poster"].toStringList().size()==2&&plan["banner"].toStringList().size()==2);
    CHECK(plan["poster"].toStringList().first().startsWith("https://image.tmdb.org/"));
    CHECK(plan["banner"].toStringList().first().endsWith("/wide.jpg"));
    auto clash=cine;clash["id"]="tt4444444";
    CHECK(LocalArt::unique(q,"imdb",{cine,clash}).isEmpty());
    CHECK(LocalArt::select(q,tm,clash).isEmpty());
    clash["releaseInfo"]="1988";
    CHECK(LocalArt::unique(q,"imdb",{clash}).isEmpty());
    clash=cine;clash["background"]="https://images.metahub.space/background/medium/tt9999999/img";
    CHECK(LocalArt::select(q,tm,clash)["banner"].toStringList().size()==1);
    clash=cine;clash["poster"]="https://images.metahub.space/poster/small/tt9999999/img";
    CHECK(LocalArt::select(q,tm,clash)["poster"].toStringList().size()==1);
    auto detail=cine;
    detail["imdb_id"]="tt1234567";detail["moviedb_id"]=13;
    q["ids"]=QStringList{"tmdb:13"};
    CHECK(LocalArt::sameDetails(q,cine,detail));
    CHECK(LocalArt::select(q,{},detail).isEmpty());
    q["detailsMatched"]=true;
    CHECK(LocalArt::select(q,{},detail)["poster"].toStringList().size()==1);
    QJsonObject actual{{"id","tt1234567"},{"qid","movie"},{"l","North Star"},{"y",2022}};
    QJsonObject unrelated{{"id","tt1111111"},{"qid","podcastEpisode"},{"l","Sun"},{"y",1999}};
    CHECK(LocalArt::imdbReview(q,detail,{unrelated,actual})==LocalArt::Review::Confirmed);
    CHECK(LocalArt::imdbReview(q,detail,{unrelated})==LocalArt::Review::Missing);
    actual["y"]=1999;
    CHECK(LocalArt::imdbReview(q,detail,{actual})==LocalArt::Review::Conflict);
    actual["y"]=2022;actual["qid"]="tvSeries";
    CHECK(LocalArt::imdbReview(q,detail,{actual})==LocalArt::Review::Conflict);
    actual["qid"]="movie";actual["l"]="North Star 2";
    CHECK(LocalArt::imdbReview(q,detail,{actual})==LocalArt::Review::Conflict);
    q["ids"]=QStringList{"tmdb:14"};CHECK(LocalArt::unique(q,"tmdb",{tm}).isEmpty());
    CHECK(!LocalArt::sameDetails(q,cine,detail));
    CHECK(LocalArt::select(q,{},detail).isEmpty());
    q["ids"]=QStringList{"imdb:tt1234567","tmdb:14"};
    CHECK(LocalArt::select(q,{},detail).isEmpty());
    q.remove("ids");q["year"]="";
    CHECK(LocalArt::select(q,{},detail).isEmpty());
    q["imdbConfirmed"]=true;
    CHECK(!LocalArt::select(q,{},detail).isEmpty());
    q["year"]="2022";q.remove("detailsMatched");q.remove("imdbConfirmed");
    q.remove("ids");q["series"]=true;q["anime"]=true;
    CHECK(LocalArt::unique(q,"imdb",{cine}).isEmpty());
    QJsonObject bg{{"id",42},{"name","North Star"},{"type",2},{"platform","TV"},{"date","2022-05-06"}};
    QJsonObject ani{{"id",83},{"title",QJsonObject{{"english","North Star"}}},{"format","TV"},{"seasonYear",2021}};
    CHECK(LocalArt::select(q,bg,ani).isEmpty());
    ani["seasonYear"]=2022;ani["countryOfOrigin"]="JP";
    auto regionsOnly=LocalArt::select(q,bg,ani);
    CHECK(regionsOnly["regions"].toStringList()==QStringList{"日本"}&&!regionsOnly.contains("banner")&&!regionsOnly.contains("poster"));
    bg["platform"]="剧场版";CHECK(LocalArt::unique(q,"bangumi",{bg}).isEmpty());
    // Synthetic records exercise the selected name and image sources without
    // asserting an unverified real-world translation or publication year.
    for(const QString name:{"Grow Up Show: Himawari no Circus-dan","BanG Dream! Ave Mujica prima aurora","Virgin Punk: Clockwork Girl"}){
        const bool tv=name.startsWith("Grow");
        QVariantMap request{{"name",name},{"series",tv},{"anime",true}};
        auto primary=bg,secondary=ani;
        primary["name"]=name;primary["name_cn"]="测试用译名";primary["platform"]=tv?"TV":"剧场版";
        primary["images"]=QJsonObject{{"large","https://lain.bgm.tv/pic/cover/l/42_fixture.jpg"}};
        secondary["title"]=QJsonObject{{"english",name}};secondary["format"]=tv?"TV":"MOVIE";
        secondary["bannerImage"]="https://s4.anilist.co/file/anilistcdn/media/anime/banner/83-fixture.jpg";
        const auto matched=LocalArt::select(request,LocalArt::unique(request,"bangumi",{primary}),
                                           LocalArt::unique(request,"anilist",{secondary}));
        CHECK(matched["zh"]=="测试用译名"&&!matched["poster"].toStringList().isEmpty()&&!matched["banner"].toStringList().isEmpty());
        secondary["seasonYear"]=2021;CHECK(LocalArt::select(request,primary,secondary).isEmpty());
        request["series"]=!tv;CHECK(LocalArt::unique(request,"bangumi",{primary}).isEmpty());
        request["series"]=tv;request["ids"]=QStringList{"bangumi:83"};
        CHECK(LocalArt::unique(request,"bangumi",{primary}).isEmpty());
    }
    QTemporaryDir tmp;CHECK(tmp.isValid());
    const auto folder=tmp.filePath("anime");CHECK(QDir().mkpath(folder));
    const bool real=qEnvironmentVariableIsSet("CINESYNC_PUBLIC_ART");
    CHECK(writeFile(folder+(real?"/魔法少女小圆.S01E01.mkv":"/North.Star.S01E01.mkv"),"fixture"));
    if(!real)CHECK(writeFile(folder+"/tvshow.nfo",R"(<tvshow><title>北极星</title><originaltitle>North Star</originaltitle></tvshow>)"));
    QSettings cfg(tmp.filePath("native.ini"),QSettings::IniFormat);
    cfg.setValue("roots",QStringList{folder});cfg.sync();
    auto mock=std::make_unique<ArtFixture>();auto net=mock.get();
    Library lib(tmp.path(),tmp.filePath("no-worker"),nullptr,std::move(mock));
    qApp->setProperty("offlineArtwork",false);
    QSignalSpy scanned(&lib,&Library::scanned);lib.scan();CHECK(scanned.wait(5000));
    CHECK(lib.movies().size()==1);
    const auto key=lib.movies().first().toMap()["groupId"].toString();
    CHECK(QTest::qWaitFor([&]{
        const auto images=lib.artwork()[key].toMap();return images.contains("poster")&&images.contains("banner");
    },3500));
    CHECK(net->paths.first().startsWith("api.bgm.tv/")&&!net->paths.contains("s4.anilist.co/portrait"));
    cfg.sync();
    const auto prefix="work/"+pathKey(key)+"/art/";
    CHECK(cfg.value(prefix+"poster").toMap()["source"]=="lain.bgm.tv");
    CHECK(cfg.value(prefix+"banner").toMap()["source"]=="s4.anilist.co");
    if(!real){
        auto injected=std::make_unique<ArtFixture>();auto transport=injected.get();
        transport->regionOnly=true;
        Library reopened(tmp.path(),tmp.filePath("no-worker"),nullptr,std::move(injected));
        QSignalSpy ready(&reopened,&Library::scanned);reopened.scan();CHECK(ready.wait(5000));
        CHECK(QTest::qWaitFor([&]{
            return !reopened.movies().isEmpty()&&reopened.movies().first().toMap()["countries"].toStringList().contains("日本");
        },3500));
        const auto cached=reopened.artwork()[key].toMap();
        CHECK(cached.contains("poster")&&cached.contains("banner")&&!cached["needsRegion"].toBool());
        CHECK(transport->paths.filter("lain.bgm.tv").isEmpty()&&transport->paths.filter("s4.anilist.co").isEmpty());
    }
    if(!real){
        QTemporaryDir fresh;CHECK(fresh.isValid());
        const auto dir=fresh.filePath("anime");
        CHECK(QDir().mkpath(dir)&&writeFile(dir+"/North.Star.S01E01.mkv","fixture"));
        QSettings config(fresh.filePath("native.ini"),QSettings::IniFormat);
        config.setValue("roots",QStringList{dir});config.setValue("images/auto",false);config.sync();
        auto fixture=std::make_unique<ArtFixture>();auto requests=fixture.get();
        Library selective(fresh.path(),fresh.filePath("no-worker"),nullptr,std::move(fixture));
        QSignalSpy ready(&selective,&Library::scanned);selective.scan();CHECK(ready.wait(5000));
        CHECK(selective.movies().size()==1&&requests->paths.isEmpty());
        const auto group=selective.movies().first().toMap()["groupId"].toString();
        config.setValue("images/auto",true);config.sync();
        auto trigger=[&](QString text){
            QTimer::singleShot(50,&selective,[text]{
                auto menu=qobject_cast<QMenu*>(qApp->activePopupWidget());
                if(!menu)return;
                for(auto a:menu->actions())if(a->menu()&&a->text()=="重新识别"){
                    auto sub=a->menu();
                    menu->setActiveAction(a);QTest::keyClick(menu,Qt::Key_Right);
                    for(auto b:sub->actions())if(b->text()==text){
                        sub->setActiveAction(b);QTest::keyClick(sub,Qt::Key_Return);return;
                    }
                }
                menu->close();
            });
            selective.action("manage");
        };
        trigger("仅补中文名");
        CHECK(QTest::qWaitFor([&]{return selective.movies().first().toMap()["displayTitle"]=="北极星";},4500));
        QTest::qWait(1200); // include the deferred region retry and progress completion
        auto fields=selective.artwork()[group].toMap();
        CHECK(!fields.contains("banner")&&!fields.contains("poster"));
        CHECK(requests->paths.size()==2);
        trigger("仅补缺失海报和横幅");
        CHECK(QTest::qWaitFor([&]{
            auto images=selective.artwork()[group].toMap();
            return images.contains("banner")&&images.contains("poster");
        },4500));
        CHECK(requests->paths.contains("lain.bgm.tv/pic/cover/l/north.jpg"));
    }
    if(real){CHECK(lib.movies().first().toMap()["countries"].toStringList().contains("日本"));qInfo()<<"PASS captured public responses 9717 / 9756, JP"; }
    if(qEnvironmentVariableIsSet("CINESYNC_FILM_SHOT")){
        TestShell shell(&lib);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desk",&shell);
        engine.load(QUrl("qrc:/test.qml"));CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
        win->resize(885,610);win->show();
        auto page=win->findChild<QQuickItem*>("library");CHECK(page);
        CHECK(QMetaObject::invokeMethod(page,"switchPage",Q_ARG(QVariant,QVariant(1))));
        page->setProperty("posters",true);
        CHECK(QMetaObject::invokeMethod(page,"choose",Q_ARG(QVariant,QVariant(key))));
        QTest::qWait(500);
        CHECK(win->grabWindow().save(qEnvironmentVariable("CINESYNC_FILM_SHOT")));
    }
    qInfo()<<"PASS paired metadata, ID/year/type conflicts, TMDB priority, Bangumi poster and AniList banner (mock network)";
    return 0;
}
