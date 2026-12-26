#pragma once
#include "movie_search.h"
#include "extras.h"
#include <QDialogButtonBox>
#include <QListWidget>
#include <QPushButton>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QUrlQuery>
#include <cstring>

static QVariantMap currentWork(QQuickItem *item){
    auto w=item->property("work");
    return w.metaType()==QMetaType::fromType<QJSValue>()?w.value<QJSValue>().toVariant().toMap():w.toMap();
}

// No worker, user settings, media downloads, or voice host. Public requests
// are confined to an explicit smoke test outside CTest.
static int publicMovie(Library &desk,QQuickItem *library,const QString &q){
    library->setProperty("online",true);
    auto view=library->findChild<QQuickItem*>("resourceSearch");CHECK(view);
    view->setProperty("submittedQuery",q);
    QSignalSpy ready(&desk,&Library::resultsReady);
    desk.request("lookup",q,0);
    CHECK(QTest::qWaitFor([&]{return !ready.isEmpty()&&!ready.last()[2].toBool();},45000));
    const auto w=currentWork(view);
    qInfo().noquote()<<q<<ready.last()[1].toString()<<"raw"<<ready.last()[0].toList().size()
                     <<"works"<<view->property("workCount").toInt()<<"top"<<w["caption"].toString()
                     <<w["year"].toString()<<"releases"<<view->property("matches").toInt();
    for(const auto &v:view->property("works").value<QJSValue>().toVariant().toList()){
        auto group=v.toMap();
        qInfo().noquote()<<"GROUP"<<QString::fromLatin1(group["caption"].toString().toUtf8().toPercentEncoding())
                         <<group["year"].toString()<<group["relevant"].toInt()<<group["rows"].toList().size();
    }
    if(q=="茶馆1982")CHECK(w["caption"]=="茶馆（Teahouse）"&&w["year"]=="1982");
    if(q=="少年派的奇幻漂流")CHECK(w.isEmpty()||w["caption"]=="少年派的奇幻漂流（Life of Pi）");
    return 0;
}

class SearchFixtureReply final: public QNetworkReply {
    QByteArray content;
public:
    SearchFixtureReply(const QNetworkRequest &request,QByteArray data,QObject *parent,int delay=0):QNetworkReply(parent),content(std::move(data)){
        setRequest(request);setUrl(request.url());setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute,200);
        open(QIODevice::ReadOnly|QIODevice::Unbuffered);
        QTimer::singleShot(delay,this,[this]{
            if(isFinished())return;
            emit readyRead();setFinished(true);emit finished();
        });
    }
    void abort()override{
        if(isFinished())return;
        setError(OperationCanceledError,"cancel");setFinished(true);emit finished();
    }
    qint64 bytesAvailable()const override{return content.size()+QNetworkReply::bytesAvailable();}
    qint64 readData(char *out,qint64 size)override{
        if(content.isEmpty())return -1;
        const auto n=qMin(size,qint64(content.size()));
        std::memcpy(out,content.constData(),n);content.remove(0,n);return n;
    }
};
class SearchFixtureNetwork final: public QNetworkAccessManager {
public:
    QList<QUrl> requests;
    int lookupDelay=0;
    int obsoleteReplies=0;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        const auto url=request.url();requests<<url;
        QByteArray data=R"(<rss><channel/></rss>)";
        if(url.host()=="www.wikidata.org")
            data=R"({"search":[{"id":"Q100","label":"Example Movie","description":"2020 film","match":{"language":"zh","text":"测试影片"}}]})";
        else if(url.host()=="therarbg.com"||url.host()=="rss.knaben.org")
            data=R"(<rss xmlns:torznab="http://torznab.com/schemas/2015/feed"><channel><item><title>Example.Movie.2020.1080p</title><torznab:attr name="seeders" value="17"/><torznab:attr name="infohash" value="0011223344556677889900112233445566778899"/></item></channel></rss>)";
        if(url.toEncoded().toLower().contains("obsolete")&&data.contains("Example.Movie")){
            ++obsoleteReplies;
            data.replace("Example.Movie.2020","Obsolete.Movie.2019");
            data.replace("00112233","aabbccdd");
            return new SearchFixtureReply(request,data,this,30);
        }
        return new SearchFixtureReply(request,data,this,url.host()=="www.wikidata.org"?lookupDelay:0);
    }
};
static int searchTransportTest(int delay=0){
    QTemporaryDir dir;CHECK(dir.isValid());
    auto fake=std::make_unique<SearchFixtureNetwork>();
    auto *network=fake.get();
    network->lookupDelay=delay;
    Library service(dir.path(),dir.filePath("no-worker"),nullptr,std::move(fake));
    QSignalSpy ready(&service,&Library::resultsReady);
    service.request("lookup","Obsolete Movie 2019",0);
    CHECK(network->obsoleteReplies>0);
    service.request("lookup","测试影片 2020",0);
    CHECK(QTest::qWaitFor([&]{return !ready.isEmpty()&&!ready.last()[2].toBool();},2000));
    // Watch for late emissions beyond two refresh intervals.
    QTest::qWait(300);
    // Slow providers can cross the 140 ms progress timer. There must be
    // exactly one final result and no publication from the cancelled lookup.
    int finals=0;
    for(const auto &batch:ready){
        if(!batch[2].toBool())++finals;
        for(const auto &row:batch[0].toList())
            CHECK(row.toMap().value("title").toString().startsWith("Example.Movie.2020"));
        CHECK(batch[0].toList().size()<=1);
    }
    qInfo()<<"Search snapshots"<<ready.size()<<"final"<<finals<<"lookup delay"<<delay;
    CHECK(finals==1&&!ready.last()[2].toBool()&&ready.last()[0].toList().size()==1);
    auto hit=ready.last()[0].toList()[0].toMap();
    CHECK(hit["seeds"].toInt()==17&&hit["provider"].toString().contains("Knaben")&&hit["provider"].toString().contains("RarBg"));
    QSet<QString> hosts;
    for(const auto &url:network->requests)
        if(url.toEncoded().contains("Example%20Movie%202020"))hosts.insert(url.host());
    CHECK(hosts.contains("rss.knaben.org")&&hosts.contains("therarbg.com")&&hosts.contains("apibay.org"));
    auto linked=service.resolveTitles({QVariantMap{{"title","Example Movie"},{"year","2020"}},QVariantMap{{"title","测试影片"},{"year","2020"}}});
    // The search hit identifies an alias, but contains no original-title claim.
    CHECK(linked[0]==linked[1]&&linked[0].toMap()["caption"]=="测试影片");
    CHECK(linked[0].toMap()["original"].toString().isEmpty()&&linked[0].toMap()["lookup"]=="Example Movie");
    return 0;
}
class SearchRounds final:public QNetworkAccessManager {
public:
    QStringList terms;
    QString mode;
    int active=0,peak=0;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice*)override{
        const auto url=request.url();
        const auto term=QUrlQuery(url).queryItemValue("q",QUrl::FullyDecoded);
        QStringList rows;
        if(url.query().contains("query_term=")){
            const auto value=QUrlQuery(url).queryItemValue("query_term",QUrl::FullyDecoded);
            terms<<value;
            QByteArray json=R"({"status":"ok","data":{"movies":[]}})";
            if(mode=="byId"||mode=="wrongId"||value=="Example Movie 2020"){
                json=R"({"status":"ok","data":{"movies":[{"title":"Example Movie","year":2020,"imdb_code":"tt1234567","torrents":[{"quality":"1080p","hash":"1111223344556677889900112233445566778899"}]}]}})";
                if(mode=="wrongId"&&value=="tt1234567")json.replace("tt1234567","tt7654321");
            }
            if(mode=="badResponse"&&value=="tt1234567")json="not JSON";
            return new SearchFixtureReply(request,json,this);
        }
        if(url.host()=="fixture.invalid"){
            terms<<term;
            if(mode=="year"){
                if(term=="茶馆 1982")rows<<"The.Teahouse.1974.1080p"<<"The.Teahouse.1974.720p";
                if(term=="Cha Guan 1982")rows<<"Cha.Guan.1982.1080p"<<"Cha.Guan.1982.720p";
            }else if(mode=="quality"){
                if(term.contains("4K"))rows<<"Spider.Man.Brand.New.Day.2026.720p"<<"Spider.Man.Brand.New.Day.2026.1080p";
                if(term=="蜘蛛侠：崭新之日")rows<<"Spider.Man.Brand.New.Day.2026.2160p"<<"Spider.Man.Brand.New.Day.2026.UHD";
            }else if(mode=="copies"){
                rows<<"Spider.Man.Brand.New.Day.2026.1080p"<<"Spider.Man.Brand.New.Day.2026.1080p";
            }else if(mode=="duplicate"){
                if(terms.size()<=2)rows<<"Spider.Man.Brand.New.Day.2026.1080p";
                else if(term=="蜘蛛侠：崭新之日")rows<<"Spider.Man.Brand.New.Day.2026.720p";
            }
        }
        QByteArray data=R"(<rss xmlns:torznab="http://torznab.com/schemas/2015/feed"><channel>)";
        int i=0;
        for(const auto &title:rows){
            const auto hash=QCryptographicHash::hash(title.toUtf8()+QByteArray::number(++i),QCryptographicHash::Sha1).toHex();
            data+="<item><title>"+title.toUtf8()+"</title><torznab:attr name=\"infohash\" value=\""+hash+"\"/></item>";
        }
        data+="</channel></rss>";
        peak=qMax(peak,++active);
        auto *reply=new SearchFixtureReply(request,data,this);
        connect(reply,&QNetworkReply::finished,this,[this]{--active;});
        return reply;
    }
};

static int idTest(const QStringList &disabled){
    QTemporaryDir dir;CHECK(dir.isValid());
    auto except=disabled;except.removeAll("YTS");
    QSettings(dir.filePath("native.ini"),QSettings::IniFormat).setValue("search/disabled",except);
    const QVariantMap record{{"names",QStringList{"模拟影片","Example Movie"}},{"year","2020"},{"providerId","imdb:tt1234567"}};
    QSettings(dir.filePath("titles.ini"),QSettings::IniFormat).setValue("public",record);
    const QString query="模拟影片 2020";
    auto conflict=record;conflict["providerId"]="imdb:tt7654321";
    CHECK(MovieSearch::plan(query,{record,conflict}).imdb.isEmpty());
    CHECK(MovieSearch::plan("模拟影片",{record}).imdb.isEmpty());
    CHECK(MovieSearch::plan("模拟影片 2021",{record}).imdb.isEmpty());
    auto manual=record;manual["custom"]=true;
    CHECK(MovieSearch::plan(query,{manual}).imdb.isEmpty());
    auto fake=std::make_unique<SearchRounds>();auto network=fake.get();
    Library service(dir.path(),dir.filePath("no-worker"),nullptr,std::move(fake));
    QSignalSpy ready(&service,&Library::resultsReady);
    for(QString mode:{"byId","miss","wrongId","badResponse"}){
        network->mode=mode;network->terms.clear();ready.clear();
        service.request("lookup",query,0);
        CHECK(QTest::qWaitFor([&]{return !ready.isEmpty()&&!ready.last()[2].toBool();},2000));
        const auto rows=ready.last()[0].toList();
        qInfo()<<"search-id"<<mode<<"requests"<<network->terms.size()<<"results"<<rows.size();
        CHECK(network->terms.value(0)=="tt1234567"&&network->terms.size()<=8);
        CHECK(mode=="byId"?network->terms.size()==1:network->terms.contains("Example Movie 2020"));
        CHECK(rows.size()==1&&rows.first().toMap()["providerId"]=="imdb:tt1234567");
    }
    return 0;
}

static int roundTest(Library &desk,QQuickItem *view){
    QTemporaryDir dir;CHECK(dir.isValid());
    QStringList disabled;
    for(const auto &v:desk.searchSites())disabled<<v.toMap()["name"].toString();
    QSettings p(dir.filePath("native.ini"),QSettings::IniFormat);
    p.setValue("search/disabled",disabled);
    p.setValue("search/translate",false);
    p.setValue("search/custom",QVariantList{QVariantMap{{"name","fixture"},{"enabled",true},{"kind","rss"},
        {"category","电影"},{"url","https://fixture.invalid/feed?q={q}"}}});
    p.sync();
    auto fake=std::make_unique<SearchRounds>();auto network=fake.get();
    Library service(dir.path(),dir.filePath("no-worker"),nullptr,std::move(fake));
    QSignalSpy ready(&service,&Library::resultsReady);
    for(QString mode:{"year","quality","copies","duplicate","empty"}){
        network->mode=mode;network->terms.clear();ready.clear();
        QString query=mode=="year"?"茶馆1982":mode=="quality"?"蜘蛛侠崭新之日 4K":"蜘蛛侠崭新之日";
        service.request("lookup",query,0);
        CHECK(QTest::qWaitFor([&]{return !ready.isEmpty()&&!ready.last()[2].toBool();},2000));
        const auto rows=ready.last()[0].toList();
        view->setProperty("submittedQuery",query);
        emit desk.resultsReady(rows,"模拟来源",false);
        auto count=view->property("matches").toInt();
        auto n=network->terms.size();
        qInfo()<<"search-round"<<mode<<"requests"<<n<<"visible"<<count<<"distinct"<<rows.size()<<"peak"<<network->peak;
        CHECK(n>0&&n<=8&&network->peak<=2&&network->active==0);
        CHECK(QSet<QString>(network->terms.begin(),network->terms.end()).size()==n);
        if(mode=="year")CHECK(count==2&&currentWork(view)["year"]=="1982");
        if(mode=="quality")CHECK(network->terms.contains("蜘蛛侠：崭新之日")&&count==4);
        if(mode=="copies")CHECK(n<=2&&rows.size()==2);
        if(mode=="duplicate")CHECK(n>2&&rows.size()==2);
        if(mode=="empty")CHECK(count==0);
    }
    CHECK(idTest(disabled)==0);
    return 0;
}

static int movieSearchTest(Library &desk,QQuickItem *library,const QString &root){
    using namespace MovieSearch;
    CHECK(searchTransportTest()==0&&searchTransportTest(260)==0);
    QDialogButtonBox buttons;
    const QStringList choices{"电影/电影.2011.mkv","电影/Extras/导演访谈.mp4","剧/新作 PV01.mkv","剧/NCED02.mkv",
        "剧/Extras/剧.SP01.mkv","电影/Extras/字幕.ass","电影/Interview.with.the.Vampire.mkv","电影/The.Interview.2014.mkv"};
    QVariantList inputs;
    for(const auto &name:choices)inputs.append(QVariant(QVariantList{int(inputs.size()),name,1500}));
    auto filesList=downloadChoices(&buttons,inputs,&buttons);
    CHECK(filesList->count()==choices.size()&&buttons.buttons().size()==1);
    for(int i=0;i<filesList->count();++i)CHECK(filesList->item(i)->checkState()==Qt::Checked);
    CHECK(downloadRule(filesList)==1);
    buttons.buttons().first()->click();
    CHECK(downloadRule(filesList)==2);
    filesList->item(0)->setCheckState(Qt::Unchecked);
    CHECK(downloadRule(filesList)==0);
    filesList->item(0)->setCheckState(Qt::Checked);
    for(int i=0;i<filesList->count();++i){
        CHECK(filesList->item(i)->data(Qt::UserRole).toInt()==i);
        CHECK(filesList->item(i)->checkState()==(i>=1&&i<=3?Qt::Unchecked:Qt::Checked));
    }
    CHECK(extraVideoKind("剧/Extras/导演访谈.mp4")=="访谈");
    for(const auto &sep:QStringList{"",":","："," ","-"}){
        const auto q=plan("蜘蛛侠"+sep+"崭新之日");
        CHECK(q.english()=="Spider-Man: Brand New Day");
        for(const auto &punct:QStringList{"",":","："," ","-"})
            CHECK(q.terms(false).contains("蜘蛛侠"+punct+"崭新之日"));
        const auto ranks=rank(q,{QVariantMap{{"title","Spider-Man Brand New Day"}},QVariantMap{{"title","The Naked Gun"}}},{});
        CHECK(ranks[0].toMap()["score"].toInt()>0&&!ranks[1].toMap()["score"].toInt());
    }
    CHECK(plan("蜘蛛侠").english()=="Spider-Man"&&plan("蜘蛛侠 动画").kind=="动画");
    CHECK(plan("蜘蛛侠 4K").quality=="4K"&&plan("蜘蛛侠 2026").year=="2026");
    for(auto term:QStringList{"蜘蛛侠崭新","崭新之日","蜘蛛侠暂新之日","魔法少女小园","进击巨人"})
        CHECK(!plan(term).suggestion.isEmpty()&&Titles::names(term).isEmpty());
    CHECK(plan("Spiderman Brand New Day").aliases.contains("蜘蛛侠：崭新之日"));
    for(const auto &input:QStringList{"白头神探2","白头神探2½","The Naked Gun 2½","The Naked Gun 2.5"}){
        const auto q=plan(input);
        CHECK(q.year.isEmpty()&&q.imdb.isEmpty()&&q.matchedYears==QStringList{"1991"});
        CHECK(q.english().contains("Smell of Fear")&&q.terms(true).size()<=8);
        const auto rows=rank(q,{QVariantMap{{"title","The Naked Gun 2.5"},{"year","1991"}},
            QVariantMap{{"title","The Naked Gun 2 5 The Smell of Fear"},{"year","1991"}},
            QVariantMap{{"title","The Naked Gun 25"}},QVariantMap{{"title","The Naked Gun 33"}}},{});
        CHECK(rows[0].toMap()["score"].toInt()&&rows[1].toMap()["score"].toInt());
        CHECK(!rows[2].toMap()["score"].toInt()&&!rows[3].toMap()["score"].toInt());
    }
    CHECK(plan("白头神探3").english().contains("Final Insult"));
    CHECK(plan("白头神探").matchedYears.isEmpty());
    CHECK(plan("白头神探2 2025").english().isEmpty());
    CHECK(Titles::filmNames("The Naked Gun 2 5 The Smell Of Fear","1991").contains("白头神探2"));
    CHECK(Titles::filmNames("The Naked Gun 33 5 The Final Insult","1994").contains("白头神探3"));
    CHECK(Titles::filmNames("The Naked Gun 33 5 The Final Insult","1991").isEmpty());
    CHECK(Titles::filmNames("The Naked Gun 33 5","1994").isEmpty());
    CHECK(Titles::animated(Titles::cleanTitle("剧场版「BanG Dream! Ave Mujica prima aurora」 劇場版「BANG DREAM! AVE MUJICA PRIMA AURORA」")));
    CHECK(Titles::animated("Virgin Punk Clockwork Girl")&&Titles::animated("Grow Up Show - Himawari no Circus-dan"));
    const auto versions=plan("触不可及").terms(true);
    CHECK(versions.contains("The Upside")&&versions.contains("Intouchables")&&versions.contains("One Step Away"));
    CHECK(plan("触不可及美版").english()=="The Upside");
    CHECK(plan("触不可及2011").english()=="Intouchables");
    auto split=Titles::resolve({QVariantMap{{"title","夜空 (Night Magic)"},{"year","2000"}},
                                QVariantMap{{"title","夜空 (Star Sky)"},{"year","2000"}},
                                QVariantMap{{"title","Night Magic"},{"year","2000"}}});
    CHECK(split[0]==split[2]&&split[0].toMap()["canonical"]!=split[1].toMap()["canonical"]);
    auto q=plan("茶馆1982");
    CHECK(q.title=="茶馆"&&q.year=="1982"&&q.terms(true).contains("Teahouse 1982")&&q.terms(true).contains("Cha Guan 1982"));
    CHECK(plan("茶館（1982）").english()=="Teahouse");
    CHECK(plan("银翼杀手2049").title=="银翼杀手2049");
    CHECK(plan("1917 2019").title=="1917");
    CHECK(plan("脑洞学生会 09").episode==9);
    CHECK(plan("测试影片 2020").needsLookup()&&!plan("D:\\影片\\测试影片.mkv").needsLookup());
    CHECK(!plan("测试影片 S01E02").needsLookup());
    const QByteArray answer=R"({"search":[{"label":"One Film","description":"2020 film","match":{"language":"zh","text":"测试影片"}},{"label":"Another","description":"2021 film","match":{"language":"zh","text":"测试影片"}}]})";
    CHECK(identify(answer,plan("测试影片 2020")).value(0)=="One Film");
    CHECK(identify(answer,plan("测试影片")).isEmpty());
    CHECK(identify(answer,plan("测试影片 2019")).isEmpty());
    CHECK(identify(answer,plan("测试电影")).isEmpty());
    library->setProperty("online",true);
    auto view=library->findChild<QQuickItem*>("resourceSearch");CHECK(view);
    CHECK(roundTest(desk,view)==0);
    auto submit=[&](QString query,QStringList titles){
        QVariantList rows;
        for(const auto &t:titles)rows<<QVariantMap{{"title",t},{"index",rows.size()}};
        view->setProperty("submittedQuery",query);
        emit desk.resultsReady(rows,"离线搜索",false);
    };
    QStringList batches;
    for(int i=0;i<36;++i)batches<<QString("Cinema.Demo.%1.1080p").arg(1980+i);
    submit("Cinema Demo",batches);
    auto list=view->findChild<QQuickItem*>("searchWorks");
    CHECK(list&&list->property("count").toInt()>20);
    QTest::qWait(80);
    list->setProperty("contentY",628.);
    QTest::qWait(65);
    const auto offset=list->property("contentY").toReal()-list->property("originY").toReal();
    batches<<"Cinema.Demo.2020.1080p";
    submit("Cinema Demo",batches);
    QTest::qWait(80);
    const auto nextOffset=list->property("contentY").toReal()-list->property("originY").toReal();
    qInfo()<<"Search scroll after next batch"<<offset<<nextOffset;
    CHECK(offset>300&&qAbs(offset-nextOffset)<1);
    // A poster that stays in sight stays the same item while the page scrolls: only the line
    // that has left is filled again, not every poster at every line.
    {
        for(int i=0;i<60;++i)batches<<QString("Another.Demo.%1.1080p").arg(1950+i);
        submit("Demo",batches);
        list->setProperty("contentY",0.);QTest::qWait(80);
        const auto posters=[&]{
            QHash<QQuickItem*,QString> out;
            const std::function<void(QQuickItem*)> look=[&](QQuickItem *item){
                for(auto child:item->childItems()){
                    if(child->objectName().startsWith("found")&&child->isVisible())out[child]=child->objectName();
                    else look(child);
                }
            };
            look(list);
            return out;
        };
        const auto before=posters();
        QSet<QString> names;for(const auto &name:before)names<<name;
        CHECK(before.size()>12&&names.size()==before.size()&&names.contains("found0"));
        const auto line=list->property("contentHeight").toReal()/8;
        for(int step=1;step<=8;++step){
            list->setProperty("contentY",qMin(line*step,list->property("contentHeight").toReal()-list->height()));QTest::qWait(20);
            const auto now=posters();
            // Whatever is in sight has a poster, and there is one for each work only.
            QSet<QString> seen;for(const auto &name:now)seen<<name;
            CHECK(seen.size()==now.size()&&now.size()<=before.size()+1);
            for(int y:{40,int(list->height())-60}){
                const auto hit=std::any_of(now.keyBegin(),now.keyEnd(),[&](QQuickItem *item){
                    const auto at=item->mapToItem(list,QPointF()).y();return at<=y+70&&at+item->height()>=y-70;});
                CHECK(hit);
            }
        }
        list->setProperty("contentY",0.);QTest::qWait(40);
        const auto high=posters().begin().key()->height();
        const auto start=posters();
        list->setProperty("contentY",high*2.6);QTest::qWait(40);
        const auto moved=posters();
        int same=0;for(auto it=moved.cbegin();it!=moved.cend();++it)same+=start.value(it.key())==it.value();
        CHECK(same*2>=moved.size());
        list->setProperty("contentY",0.);
    }
    QStringList hits{"The.Teahouse.1974.1080p","Cha.Guan.1982.BluRay","茶館 (1982) 720p","Teahouse.1982.1080p","Dexter.S02E04.1080p"};
    for(int n=0;n<2;++n){
        submit("茶馆1982",hits);
        CHECK(view->property("workCount").toInt()==1&&view->property("matches").toInt()==3);
        CHECK(currentWork(view)["caption"]=="茶馆（Teahouse）");
        std::reverse(hits.begin(),hits.end());
    }
    QStringList remakes{"Intouchables.2011.1080p","触不可及 法国版 2011 720p","The.Upside.2017.1080p",
                        "The.Upside.2019.720p","美版触不可及.2019.4K","触不可及.2014.720p","触不可及.1080p"};
    for(int pass=0;pass<2;++pass){
        submit("触不可及",remakes);
        auto items=view->property("works").value<QJSValue>().toVariant().toList();
        QMap<QString,int> counts;
        for(auto v:items){
            auto item=v.toMap();
            counts[item["edition"].toString()]=item["rows"].toList().size();
        }
        if(items.size()!=4)qInfo()<<counts;
        CHECK(items.size()==4&&counts["法国版"]==2&&counts["美国版"]==3&&counts["中国版"]==1&&counts["版本待确认"]==1);
        submit("触不可及 美国版",remakes);
        CHECK(view->property("workCount").toInt()==1&&currentWork(view)["caption"]=="触不可及（The Upside）");
        submit("触不可及2011",remakes);
        CHECK(view->property("workCount").toInt()==1&&currentWork(view)["caption"]=="触不可及（Intouchables）");
        std::reverse(remakes.begin(),remakes.end());
    }
    QStringList popular{"Dexter.Resurrection.S02E01.1080p","Rick.and.Morty.S09E02","The.Odyssey.2026.1080p","[少年派的奇幻漂流] VisionQuest.S01E01"};
    submit("少年派的奇幻漂流",popular);
    CHECK(!view->property("workCount").toInt()&&currentWork(view).isEmpty());
    auto empty=view->findChild<QQuickItem*>("searchEmptyMessage");
    CHECK(empty&&empty->isVisible()&&empty->property("text")=="没有找到资源");
    // The & appears only while sources still answer.
    auto sign=view->findChild<QQuickItem*>("searchWaiting");
    CHECK(sign&&!sign->isVisible());
    library->setProperty("waiting",true);
    CHECK(QTest::qWaitFor([&]{return sign->isVisible()&&sign->width()>=40;},2000));
    library->setProperty("waiting",false);
    CHECK(QTest::qWaitFor([&]{return !sign->isVisible();},2000));
    popular<<"Life.of.Pi.2012.1080p"<<"Life.Of.Pi.3D.2012.720p"<<"As Aventuras de Pi (Life of Pi 2012)"
           <<"Ratchet & Clank Life of Pie 2021"<<"Life of Pi - Hindi - DVDScr - XviD - 1CDRip";
    submit("Life of Pi",popular);
    CHECK(view->property("workCount").toInt()==1&&view->property("matches").toInt()==4);
    submit("少年派的奇幻漂流",popular);
    CHECK(view->property("workCount").toInt()==1&&currentWork(view)["caption"]=="少年派的奇幻漂流（Life of Pi）");
    submit("随机不存在的电影",popular);
    CHECK(!view->property("workCount").toInt());
    submit("Dune",{"Dune.Part.Two.2024","Dune.Part.Two.2024.720p","Dune.2021.1080p"});
    CHECK(currentWork(view)["title"]=="沙丘");
    library->setProperty("online",false);
    const QStringList files{
        "映画/茶馆.1982.mkv","映画/Cha.Guan.1982.mkv","映画/Teahouse.1982.Trailer.1080p.mkv",
        "映画/Extras/导演访谈.mp4","映画/Extras/幕后花絮.mp4","剧/海风.S01E01.mkv",
        "剧/海风.S01E02.mkv","剧/海风.PV01.mp4","剧/海风.NCOP01.mp4","剧/海风.SP01.mp4",
        "其他/The.Interview.2014.mkv","其他/Interview.with.the.Vampire.1994.mkv","其他/访谈录.2021.mkv",
        "同名/触不可及.法国版.2011.720p.mkv","同名/Intouchables.2011.mkv","同名/The.Upside.2019.mkv",
        "同名/触不可及.2017.mkv","同名/触不可及.mkv","同名/触不可及.2014.mkv",
        "其他/Extras/Bonus.mkv","其他/Blade.Runner.2049.2017.mkv","其他/1917.2019.1080p.mkv"
    };
    for(const auto &name:files){
        CHECK(QDir().mkpath(QFileInfo(root+"/"+name).absolutePath()));
        CHECK(writeFile(root+"/"+name,name.toUtf8()));
    }
    QSignalSpy scans(&desk,&Library::scanned);
    desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},10000));
    CHECK(desk.movies().size()==files.size());
    QTemporaryDir target;CHECK(target.isValid());
    int extras=0;
    QMap<QString,QSet<QString>> versionsByGroup;
    for(auto v:desk.movies()){
        auto r=v.toMap();
        if(r["folder"]=="同名")versionsByGroup[r["groupId"].toString()].insert(r["edition"].toString());
        if(r.contains("extraKind")||r["folder"]=="同名"){
            const auto job=planFiling(r,target.path(),"{类型}/{片名}/{季度}","{原名}","copy",false);
            CHECK(job.error.isEmpty()&&QFileInfo(job.target).fileName()==r["filename"]);
            if(r["folder"]=="同名")CHECK(job.target.contains("触不可及（"+r["edition"].toString()+"）/"));
            else CHECK(job.target.contains("/附加内容/"));
        }
        if(r.contains("extraKind")){
            ++extras;
            // An extra beside several works stays an extra of its own group.
            if(r["extraOrphan"].toBool())CHECK(r["filename"]=="Bonus.mkv"&&r["groupId"]=="film/bonus/");
            else CHECK(r["groupId"]=="film/teahouse/1982"||r["groupId"]=="series/海风");
        }
        if(r["filename"].toString().startsWith("Blade"))CHECK(r["year"]=="2017"&&r["bilingualTitle"]=="银翼杀手2049（Blade Runner 2049）");
        if(r["filename"].toString().startsWith("1917"))CHECK(r["year"]=="2019");
    }
    CHECK(extras==6);
    if(versionsByGroup.size()!=4)qInfo()<<versionsByGroup;
    CHECK(versionsByGroup.size()==4);
    CHECK(versionsByGroup["film/intouchables/2011"].contains("法国版")&&versionsByGroup["film/theupside/2017"].contains("美国版"));
    desk.search("茶馆1982",false);CHECK(desk.movies().size()==5);desk.search("",false);
    library->setProperty("chosen","film/teahouse/1982");
    auto film=currentWork(library);
    CHECK(film["caption"]=="茶馆（Teahouse）"&&film["extraCount"]==3&&film["episodes"]==1);
    CHECK(library->property("versionCount").toInt()==2);
    CHECK(film["seasons"].toList().last().toMap()["label"]=="附加内容");
    library->setProperty("chosen","series/海风");
    auto series=currentWork(library);
    CHECK(series["extraCount"]==2&&series["episodes"]==3);
    qInfo()<<"Multilingual search, no-match UI, local editions and extras passed";
    return 0;
}
