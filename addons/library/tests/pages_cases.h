#pragma once
#include "about.h"
#include "diary.h"
#include <QQmlComponent>
// Chinese words about a work, the calendar and the poster beside the side list.
class WordsTransport final:public QNetworkAccessManager {
public:
    QStringList asked;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        const auto url=request.url();asked<<url.host();
        QByteArray data="{}";
        if(url.host()=="www.wikidata.org")data=url.query().contains("wbgetentities")?
            R"({"entities":{"Q42":{"sitelinks":{"zhwiki":{"title":"北極星"}}}}})":R"({"query":{"search":[{"title":"Q42"}]}})";
        else if(url.host()=="zh.wikipedia.org")
            data="{\"query\":{\"pages\":{\"7\":{\"extract\":\"《北极星》是一部电影，由虚构的导演拍摄。\\n\\n== 剧情 ==\\n一位年轻的航海员在海上迷失了方向，只能依靠北极星寻找回家的路，途中遇见了许多同样迷路的人。\\n== 评价 ==\\n观众的评价很好。\"}}}}";
        return new SearchFixtureReply(request,data,this);
    }
};
static int chineseWordsTest(){
    CHECK(About::chinese("一位年轻的航海员在海上迷失了方向")&&!About::chinese("A sailor loses the way")&&!About::chinese("ある日、少年は星を見つけた。"));
    const auto asks=[](const char *id,bool series){return QUrl::fromPercentEncoding(About::entry(id,series).toEncoded());};
    CHECK(asks("imdb:tt1234567",false).contains("haswbstatement:P345=tt1234567")&&asks("other:1",false).isEmpty());
    CHECK(asks("tmdb:9",true).contains("P4983=9")&&asks("tmdb:9",false).contains("P4947=9"));
    CHECK(About::entries(R"({"query":{"search":[{"title":"Q1"},{"title":"bad"},{"title":"Q2"}]}})")==QStringList({"Q1","Q2"}));
    CHECK(About::title(R"({"entities":{"Q1":{"sitelinks":{"zhwiki":{"title":"甲"}}},"Q2":{}}})")=="甲");
    // Two articles with one number: neither is taken.
    CHECK(About::title(R"({"entities":{"Q1":{"sitelinks":{"zhwiki":{"title":"甲"}}},"Q2":{"sitelinks":{"zhwiki":{"title":"乙"}}}}})").isEmpty());
    CHECK(About::plot("{}").isEmpty()&&About::plot(R"({"query":{"pages":{"1":{"extract":"Only English words here."}}}})").isEmpty());
    QTemporaryDir dir;CHECK(dir.isValid());
    auto fake=std::make_unique<WordsTransport>();auto network=fake.get();
    Library service(dir.path(),dir.filePath("no-worker"),nullptr,std::move(fake));
    // An English description is replaced by the story of the Chinese article, not by its first line.
    QString text,article;bool complete=false,done=false;
    service.chineseWords({"imdb:tt1234567"},false,"A sailor loses the way.",[&](QString t,bool all,QString from){text=t;complete=all;article=from;done=true;});
    CHECK(QTest::qWaitFor([&]{return done;},3000));
    CHECK(complete&&text.startsWith("一位年轻的航海员")&&!text.contains("观众")&&!text.contains("导演"));
    CHECK(article=="北極星");
    // A Chinese one stays, and nobody is asked.
    const auto before=network->asked.size();done=false;
    const QString own="这是一段本来就有的中文简介，不需要再去别处寻找。";
    service.chineseWords({"imdb:tt1234567"},false,own,[&](QString t,bool,QString from){text=t;article=from;done=true;});
    CHECK(QTest::qWaitFor([&]{return done;},1000)&&text==own&&article.isEmpty()&&network->asked.size()==before);
    return 0;
}
// The licence of the Wikipedia wants its name beside the words, and only beside its own.
static int creditTest(QQmlEngine *engine){
    QQmlComponent part(engine,QUrl("qrc:/Shelf.qml"));
    std::unique_ptr<QObject> shelf(part.create(engine->rootContext()));
    if(!shelf)qWarning()<<part.errors();
    CHECK(shelf);
    const auto call=[&](const char *name,const QVariantMap &said){QVariant out;QMetaObject::invokeMethod(shelf.get(),name,Q_RETURN_ARG(QVariant,out),Q_ARG(QVariant,said));return out.toString();};
    CHECK(call("creditOf",{})==""&&call("creditOf",{{"by","导演 甲"}})=="导演 甲"&&call("articleOf",{{"by","导演 甲"}}).isEmpty());
    const auto both=call("creditOf",{{"by","导演 甲"},{"article","北極星"}});
    CHECK(both.startsWith("导演 甲 · ")&&both.contains("维基百科")&&both.contains("CC BY-SA"));
    CHECK(QUrl(call("articleOf",{{"article","北極星"}})).path()=="/wiki/北極星");
    return 0;
}
static int calendarStepsTest(Library &desk,QQuickWindow *win,QQmlEngine *engine){
    QQmlComponent part(engine,QUrl("qrc:/Calendar.qml"));
    if(part.isError())qWarning()<<part.errors();
    std::unique_ptr<QObject> made(part.createWithInitialProperties({{"service",QVariant::fromValue(desk.diary())}},engine->rootContext()));
    auto page=qobject_cast<QQuickItem*>(made.get());CHECK(page&&desk.diary());
    page->setParentItem(win->contentItem());page->setSize(QSizeF(win->size()));page->setZ(50);QTest::qWait(300);
    const auto press=[&](const QString &name){
        auto item=itemNamed(page,name);
        if(!item||!item->isVisible())return false;
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,item->mapToScene({item->width()/2,item->height()-6}).toPoint());QTest::qWait(60);
        return true;
    };
    const auto picked=[&]{return page->property("picked").toString();};
    const auto month=QDate::currentDate().toString("yyyy-MM-");
    CHECK(picked().isEmpty()&&press("calendarDay10")&&picked()==month+"10");QTest::qWait(400);
    // The first click beside the opened day only closes it, the second one opens another.
    CHECK(press("calendarDay27")&&picked().isEmpty());
    CHECK(press("calendarDay27")&&picked()==month+"27");
    CHECK(press("closeDay")||press("calendarDay10"));QTest::qWait(60);CHECK(picked().isEmpty());
    // Every month stands in the year, also one without anything.
    CHECK(QMetaObject::invokeMethod(page,"show",Q_ARG(QVariant,"year"),Q_ARG(QVariant,QVariant())));QTest::qWait(200);
    for(int m=1;m<=12;++m){auto row=itemNamed(page,QString("yearMonth%1").arg(m));CHECK(row&&row->isVisible()&&row->height()>=40);}
    return 0;
}
static int sideListTest(QQuickWindow *win,QQmlEngine *engine){
    QQmlComponent part(engine);
    part.setData(R"QML(
import QtQuick
SideList {
    id:list
    width:300;height:700;onPage:true
    property QtObject made:QtObject {
        property bool working:false
        property QtObject shelf:QtObject {
            property var items:Array.from({length:12},(v,i)=>({id:"w"+i,title:"作品 "+i,files:[{ident:i}]}))
            property var works:items
            property int users:0
            property bool listed:false
            property bool atHome:true
            property bool onDownloads:false
            property string chosen:""
            property string query:""
            property string lit:""
            property string word:""
            property string kind:""
            property string sort:""
            property var kinds:[]
            property var sorts:[]
            property var fresh:({})
            property var folded:({})
            property var running:[]
            property var loads:[]
            property real loaded:0
            signal focusList()
            function groupOf(w){return "电影"}
            function nowOf(w){return null}
            function artOf(w){return ({})}
            function nameOf(w){return ({title:"",work:null})}
        }
    }
    provider:made
    readonly property string shown:hot?hot.id:""
})QML",QUrl("qrc:/side.qml"));
    if(part.isError())qWarning()<<part.errors();
    std::unique_ptr<QObject> made(part.create(engine->rootContext()));
    auto side=qobject_cast<QQuickItem*>(made.get());CHECK(side);
    side->setParentItem(win->contentItem());side->setZ(60);
    QTest::mouseMove(win,QPoint(900,20));QTest::qWait(300);
    const auto spot=[&](int row){auto item=itemNamed(side,QString("librarySideWork%1").arg(row));return item?item->mapToScene({120,item->height()/2}).toPoint():QPoint();};
    const auto shown=[&]{return side->property("shown").toString();};
    CHECK(!spot(1).isNull()&&!spot(9).isNull());
    QTest::mouseMove(win,spot(1),20);CHECK(QTest::qWaitFor([&]{return shown()=="w0";},1500));
    QTest::mouseMove(win,spot(9),20);CHECK(QTest::qWaitFor([&]{return shown()=="w8";},1500));
    // While dragging nothing is found under the pointer, and what was there goes.
    QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,spot(9));
    for(int y=0;y<=80;y+=16){QTest::mouseMove(win,spot(9)-QPoint(0,y),20);}
    CHECK(shown().isEmpty());QTest::qWait(300);CHECK(shown().isEmpty());
    QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,spot(9)-QPoint(0,80));
    QTest::mouseMove(win,QPoint(900,20));QTest::qWait(80);
    QTest::mouseMove(win,spot(2),20);CHECK(QTest::qWaitFor([&]{return !shown().isEmpty();},1500));
    return 0;
}
static int pagesTest(Library &desk,QQuickWindow *win,QQmlEngine *engine){
    if(const int n=chineseWordsTest())return n;
    if(const int n=creditTest(engine))return n;
    if(const int n=calendarStepsTest(desk,win,engine))return n;
    if(const int n=sideListTest(win,engine))return n;
    qInfo()<<"Chinese words, calendar in two steps, twelve months and the poster beside the list passed";
    return 0;
}
