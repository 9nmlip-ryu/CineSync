#pragma once
#include "about.h"
#include "diary.h"
#include "frames.h"
#include <QQmlComponent>
#include <QQmlExpression>
#include <QTemporaryDir>
#include <atomic>
#include <cmath>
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
// The page of the library rests after a minute. What it shares with the side bar goes on working.
static int shelfOutlivesViewTest(QQmlEngine *engine){
    QTemporaryDir dir;CHECK(dir.isValid());
    Library service(dir.path(),dir.filePath("no-worker"));
    const auto view=[&]{
        QQmlComponent part(engine,QUrl("qrc:/SideList.qml"));
        std::unique_ptr<QObject> made(part.createWithInitialProperties({{"provider",QVariant::fromValue<QObject*>(&service)},{"width",240},{"height",400}},engine->rootContext()));
        if(!made)qWarning()<<part.errors();
        return made;
    };
    QPointer<QObject> shelf;
    {auto first=view();CHECK(first);shelf=service.property("shelf").value<QObject*>();CHECK(shelf);}
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    CHECK(shelf&&service.property("shelf").value<QObject*>()==shelf);
    QVariant group;
    CHECK(QMetaObject::invokeMethod(shelf,"groupOf",Q_RETURN_ARG(QVariant,group),Q_ARG(QVariant,QVariantMap({{"series",true},{"category","动画"}})))&&group.toString()=="番剧");
    auto second=view();CHECK(second&&service.property("shelf").value<QObject*>()==shelf);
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
    // 正在追 stands at the same place in the week and in the month.
    const auto foot=[&](const char *span){
        QMetaObject::invokeMethod(page,"show",Q_ARG(QVariant,span),Q_ARG(QVariant,QVariant()));QTest::qWait(260);
        auto item=itemNamed(page,"calendarFollows");
        return item&&item->isVisible()?item->mapRectToScene(QRectF(0,0,item->width(),item->height())):QRectF();
    };
    const auto inMonth=foot("month"),inWeek=foot("week");
    CHECK(!inMonth.isEmpty()&&inMonth==inWeek&&inMonth.bottom()<=win->height()&&inMonth.top()>win->height()/2);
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
    // The poster comes out beside the row under the pointer, not from the middle of the list.
    const auto beside=[&](int row){
        auto flying=side->findChild<QQuickItem*>("librarySidePoster");
        if(!flying)return false;
        QTest::qWait(700);
        const auto place=flying->mapRectToScene(QRectF(0,0,flying->width(),flying->height()));
        const double at=side->mapFromScene(QPointF(spot(row))).y()+side->mapToScene({0,0}).y();
        if(place.top()>at||place.bottom()<at||place.left()<side->width()){qWarning()<<"poster away from its row"<<row<<at<<place;return false;}
        return true;
    };
    CHECK(beside(1));
    QTest::mouseMove(win,spot(9),20);CHECK(QTest::qWaitFor([&]{return shown()=="w8";},1500));
    CHECK(beside(9));
    // While dragging nothing is found under the pointer, and what was there goes.
    QTest::mousePress(win,Qt::LeftButton,Qt::NoModifier,spot(9));
    for(int y=0;y<=80;y+=16){QTest::mouseMove(win,spot(9)-QPoint(0,y),20);}
    CHECK(shown().isEmpty());QTest::qWait(300);CHECK(shown().isEmpty());
    QTest::mouseRelease(win,Qt::LeftButton,Qt::NoModifier,spot(9)-QPoint(0,80));
    QTest::mouseMove(win,QPoint(900,20));QTest::qWait(80);
    QTest::mouseMove(win,spot(2),20);CHECK(QTest::qWaitFor([&]{return !shown().isEmpty();},1500));
    return 0;
}
static QByteArray flatPicture(QColor color){
    QImage image(640,360,QImage::Format_RGB32);image.fill(color);
    QByteArray data;QBuffer out(&data);out.open(QIODevice::WriteOnly);image.save(&out,"JPG",95);return data;
}
static double contrastOf(QColor a,QColor b){
    const auto light=[](QColor c){const auto f=[](double v){return v<=.03928?v/12.92:std::pow((v+.055)/1.055,2.4);};return .2126*f(c.redF())+.7152*f(c.greenF())+.0722*f(c.blueF());};
    const double x=light(a),y=light(b);return (std::max(x,y)+.05)/(std::min(x,y)+.05);
}
// Both detail pages: nothing overlaps, everything can be read over any picture, the way
// back stays, bare places leave, and the episodes come in one line or all at once.
static int workPagesTest(Library &desk,QQuickWindow *win,QQuickItem *library,const QString &root){
    QTemporaryDir pictures;CHECK(pictures.isValid());
    const auto film=[&](const QString &name){QDir().mkpath(QFileInfo(root+"/"+name).path());QFile f(root+"/"+name);if(f.open(QIODevice::WriteOnly))f.write(QByteArray(4000+int(qHash(name)%9000),'x'));};
    for(int n=1;n<=40;++n)film(QString("北境列车/Season 1/北境列车 S01E%1 1080p.mkv").arg(n,2,10,QChar('0')));
    film("一个特别特别长的名字 关于旅人在雾中寻找灯塔的故事 剧场版 导演剪辑加长收藏版 (2021)/一个特别特别长的名字 关于旅人在雾中寻找灯塔的故事 剧场版 导演剪辑加长收藏版 (2021) 1080p.mkv");
    desk.action("scan");
    CHECK(QTest::qWaitFor([&]{return desk.property("movies").toList().size()>=41;},15000));
    desk.eventFromHost("media.opened",{{"path","somewhere else.mkv"}});      // no pictures out of films yet
    const auto evaluate=[&](const QString &code){QQmlExpression e(qmlContext(library),library,code);const auto v=e.evaluate();if(e.hasError())qWarning()<<e.error();return v;};
    const auto part=[&](const char *name){return itemNamed(win->contentItem(),name);};
    const auto box=[&](QQuickItem *item){return item->mapRectToScene(QRectF(0,0,item->width(),item->height()));};
    const auto open=[&](const QString &word){
        evaluate("switchPage(1)");
        CHECK(evaluate(QString("(function(){const w=works.find(x=>x.caption.indexOf('%1')>=0);if(w)activate(w);return !!w})()").arg(word)).toBool());
        CHECK(QTest::qWaitFor([&]{return part("detailTitle")!=nullptr;},2000));
        return 0;
    };
    const auto closed=[&]{return !evaluate("!!work").toBool();};
    win->resize(1150,750);QTest::qWait(60);
    QStringList keys;for(const auto &row:desk.property("movies").toList())if(!keys.contains(row.toMap()["groupId"].toString()))keys<<row.toMap()["groupId"].toString();
    // ---- a long name, two rows of labels, big and small
    for(const QSize size:{QSize(1150,750),QSize(700,450)}){
        win->resize(size);if(const int n=open("一个特别"))return n;
        auto tags=part("detailTags");CHECK(tags);
        tags->setProperty("tags",QStringList{"2021","日本","剧场版","114 分钟","动画","奇幻","冒险","动作","喜剧","导演剪辑加长收藏版","8.1 分"});
        QTest::qWait(120);
        const auto title=box(part("detailTitle")),back=box(part("detailBack")),labels=box(tags),poster=box(part("detailPoster"));
        CHECK(title.right()<=back.left());
        CHECK(labels.top()>=title.bottom()&&labels.top()>=back.bottom());
        CHECK(labels.left()>=poster.right());
        CHECK(labels.top()>poster.top()&&poster.top()>=title.bottom());
        // On a label the page stays, beside everything it leaves.
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,QPointF(labels.left()+12,labels.top()+8).toPoint());CHECK(!closed());
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,QPointF(back.center().x(),(back.bottom()+labels.top())/2).toPoint());
        CHECK(QTest::qWaitFor(closed,1000));QTest::qWait(420);
    }
    // ---- text over a white and over a black picture
    win->resize(1150,750);
    for(const QColor color:{QColor(Qt::white),QColor(Qt::black)}){
        const QString file=pictures.filePath(color.name().mid(1)+".jpg");{QFile out(file);CHECK(out.open(QIODevice::WriteOnly));out.write(flatPicture(color));}
        QVariantMap art;for(const auto &key:keys)art[key]=QVariantMap{{"banner",QUrl::fromLocalFile(file).toString()}};
        library->setProperty("artwork",art);
        if(const int n=open("北境列车"))return n;
        auto banner=part("detailBanner");CHECK(banner);
        CHECK(QTest::qWaitFor([&]{return banner->property("ready").toBool()&&banner->opacity()>.999;},4000));
        QTest::qWait(80);
        const auto shot=win->grabWindow();const double by=shot.devicePixelRatio();
        const auto page=part("detailPoster");const auto poster=box(page);
        const auto soft=[&]{QQmlExpression e(qmlContext(page),page,"detail.soft");return e.evaluate().value<QColor>();}();CHECK(soft.isValid());
        const auto labels=box(part("detailTags"));
        for(double x=poster.right()+4;x<poster.right()+640;x+=40)for(double y:{poster.top()+6,poster.center().y(),labels.top()-6,poster.bottom()-3,poster.bottom()+8}){
            const auto ground=shot.pixelColor(int(x*by),int(y*by));
            if(contrastOf(soft,ground)<4.5){qWarning()<<"too little contrast"<<color<<ground<<soft<<x<<y<<contrastOf(soft,ground);CHECK(false);}
        }
        evaluate("leaveWork()");QTest::qWait(420);
    }
    // ---- episodes
    if(const int n=open("北境列车"))return n;
    auto line=part("episodeLine"),turn=part("unfoldEpisodes"),scroll=part("detailScroll");CHECK(line&&turn&&scroll);
    CHECK(QTest::qWaitFor([&]{return line->property("contentWidth").toDouble()>line->width()&&turn->isVisible();},2000));QTest::qWait(420);
    const double before=scroll->property("contentY").toDouble();
    const auto wheel=[&](QPointF at,int angle){
        QWheelEvent turnEvent(at,win->mapToGlobal(at),QPoint(),QPoint(0,angle),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QCoreApplication::sendEvent(win,&turnEvent);
    };
    const auto middle=box(line).center();
    const double from=line->property("contentX").toDouble();
    wheel(middle,-120);CHECK(QTest::qWaitFor([&]{return line->property("contentX").toDouble()>from+100;},1500));
    CHECK(scroll->property("contentY").toDouble()==before);
    for(int n=0;n<60;++n){wheel(middle,-120);QTest::qWait(4);}
    CHECK(QTest::qWaitFor([&]{return line->property("atXEnd").toBool();},2000));
    CHECK(scroll->property("contentY").toDouble()==before);
    CHECK(QMetaObject::invokeMethod(turn,"click"));
    auto all=part("allEpisodes");CHECK(all);
    CHECK(QTest::qWaitFor([&]{return scroll->property("contentHeight").toDouble()>all->height();},1500));
    const auto cards=[&]{QMap<int,QQuickItem*> out;for(auto *child:all->childItems())if(child->isVisible()&&child->objectName().startsWith("episode"))out[child->property("index").toInt()]=child;return out;};
    CHECK(cards().contains(0)&&cards().size()<40);
    QTest::qWait(300);
    scroll->setProperty("contentY",scroll->property("contentHeight").toDouble()-scroll->height());QTest::qWait(60);
    CHECK(cards().contains(39)&&!cards().contains(0));
    for(auto *card:cards())CHECK(!card->property("entry").toMap()["files"].toList().isEmpty()||card->property("entry").isValid());
    // The way back stands where it stood and works, and so does a bare place.
    CHECK(box(part("detailBack")).top()<80);
    auto last=cards().value(39);const auto spot=box(last);
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,QPointF(spot.center().x(),spot.top()+20).toPoint());QTest::qWait(60);
    CHECK(!closed());CHECK(evaluate("picked.episode.num").toInt()==40);
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,box(part("detailPoster")).isEmpty()?QPoint(60,600):QPoint(60,640));
    CHECK(QTest::qWaitFor(closed,1000));QTest::qWait(420);
    // ---- every episode gets a picture out of its own film: only what is on the screen, one
    // film at a time, none while a film plays, and each film once
    auto frames=qobject_cast<Frames*>(desk.frames());CHECK(frames);
    static std::atomic_int running=0,most=0,taken=0;
    frames->take=[](const QString &path){
        most=std::max(most.load(),++running);QThread::msleep(15);--running;++taken;
        if(path.contains("E03"))return QImage();
        QImage image(960,540,QImage::Format_RGB32);image.fill(QColor(200,60,40));return image;
    };
    if(const int n=open("北境列车"))return n;
    CHECK(QTest::qWaitFor([&]{return part("episodeLine")->property("contentWidth").toDouble()>2000;},2000));QTest::qWait(420);
    const auto front=[&]{auto line=part("episodeLine");line->setProperty("contentX",line->property("originX"));return QTest::qWaitFor([&]{return part("episode0")!=nullptr;},1000);};
    CHECK(front());QTest::qWait(500);CHECK(taken==0);
    desk.eventFromHost("media.closed",{});
    const auto sight=[&]{int n=0;for(auto *card:part("episodeLine")->property("contentItem").value<QQuickItem*>()->childItems())n+=card->property("sighted").toBool();return n;};
    CHECK(QTest::qWaitFor([&]{return !part("episode0")->property("frame").toString().isEmpty()&&!part("episode3")->property("frame").toString().isEmpty();},6000));
    QTest::qWait(500);
    CHECK(sight()>=3&&sight()<8&&taken==sight()&&most==1);
    CHECK(part("episode2")->property("frame").toString().isEmpty());
    const QFileInfo kept(QUrl(part("episode0")->property("frame").toString()).toLocalFile());
    CHECK(kept.size()>200&&kept.size()<120*1024&&QImage(kept.filePath()).width()==Frames::side);
    evaluate("leaveWork()");QTest::qWait(420);
    if(const int n=open("北境列车"))return n;
    QTest::qWait(420);CHECK(front());
    CHECK(QTest::qWaitFor([&]{return !part("episode0")->property("frame").toString().isEmpty();},1000));
    // Those at the end of the line, where it opens, were never asked for before.
    const int once=taken;QTest::qWait(500);CHECK(taken==once);
    evaluate("leaveWork()");QTest::qWait(420);
    // ---- the page of a search result has the same frame
    evaluate("switchPage(0)");QTest::qWait(120);
    QVariantList rows;
    for(int n=1;n<=24;++n)rows<<QVariantMap{{"title",QString("[Sub] 北境列车 S01E%1 [1080p][简体]").arg(n,2,10,QChar('0'))},{"index",n-1},{"category","动画"},{"provider","Nyaa"},{"seeds",43},{"size","631 MiB"},{"available",true},{"identity",QString::number(n)}};
    emit desk.resultsReady(rows,"Nyaa 24",false);QTest::qWait(200);
    QQuickItem *search=nullptr;
    for(auto *item:win->findChildren<QQuickItem*>())if(item->property("workCount").isValid()&&item->property("submittedQuery").isValid())search=item;
    CHECK(search);
    const auto result=[&]{QQmlExpression e(qmlContext(search),search,"library.openResult(works[0],null)");e.evaluate();QTest::qWait(350);return !e.hasError()&&part("resultBack");};
    const auto gone=[&]{return !evaluate("results_").toBool();};
    for(int way=0;way<3;++way){
        CHECK(result());auto view=part("resultScroll");CHECK(view);
        CHECK(box(part("resultTitle")).right()<=box(part("resultBack")).left());
        CHECK(view->property("contentHeight").toDouble()>view->height()+200);
        view->setProperty("contentY",view->property("contentHeight").toDouble()-view->height());QTest::qWait(60);
        const auto back=box(part("resultBack"));CHECK(back.top()>=0&&back.bottom()<120);
        if(way==0)QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,back.center().toPoint());
        else if(way==1)QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,QPoint(60,680));
        else QTest::keyClick(win,Qt::Key_Escape);
        CHECK(QTest::qWaitFor(gone,1000));QTest::qWait(420);
    }
    // ---- the wall: an empty poster to add something, the search and the filter beside the title
    evaluate("switchPage(1)");
    {
        QQmlExpression e(qmlContext(library),library,"shelf.query='';shelf.widen();switchPage(1)");e.evaluate();CHECK(!e.hasError());
        CHECK(QTest::qWaitFor([&]{auto tile=part("addTile");return tile&&tile->isVisible();},2000));QTest::qWait(300);
        const auto add=box(part("addTile")),first=box(part("tile1")),find=box(part("libraryFind")),title=box(part("wallTitle"));
        CHECK(add.right()<=first.left()&&qAbs(add.top()-first.top())<1&&qAbs(add.width()-first.width())<1);
        CHECK(find.left()>title.right()&&find.top()<title.bottom()&&find.bottom()>title.top());
        const int all=evaluate("items.length").toInt();CHECK(all>=2);
        // One kind together with what is not seen to the end.
        evaluate("shelf.kind='电影'");const int films=evaluate("items.length").toInt();CHECK(films>=1&&films<all);
        evaluate("shelf.open=true");CHECK(evaluate("items.length").toInt()<films||films==0);
        CHECK(evaluate("shelf.narrowed").toBool());evaluate("shelf.widen()");CHECK(evaluate("items.length").toInt()==all);
        // Whoever searches finds works only. With the list beside the page all of it is in there.
        evaluate("shelf.query='北境'");QTest::qWait(120);CHECK(!part("addTile")||!part("addTile")->isVisible());
        evaluate("shelf.query=''");evaluate("shelf.listed=true");QTest::qWait(120);
        CHECK(!part("addTile")&&!part("libraryFind")->isVisible());
        evaluate("shelf.listed=false");QTest::qWait(120);CHECK(part("addTile"));
        // The menu in the order it is meant to have.
        auto order=part("libraryOrder");CHECK(order);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,centre(order));QTest::qWait(300);
        double y=-1;for(const char *name:{"order0","order3","kind0","kind3","onlyOpen"}){
            QQuickItem *row=nullptr;for(auto *item:win->findChildren<QQuickItem*>(name))if(item->isVisible())row=item;
            CHECK(row);const double at=row->mapToScene({0,0}).y();CHECK(at>y);y=at;
        }
        QTest::keyClick(win,Qt::Key_Escape);QTest::qWait(200);
    }
    return 0;
}
// The settings of the library: what is changed often first, the rest one level deeper.
static int settingsTest(Library &desk,QQuickWindow *win,QQmlEngine *engine,const QString &root){
    {const int bad=shelfOutlivesViewTest(engine);if(bad)return bad;}
    QQmlComponent part(engine,desk.settingsPage());
    std::unique_ptr<QObject> made(part.create(engine->rootContext()));
    auto page=qobject_cast<QQuickItem*>(made.get());
    if(!page)qWarning()<<part.errors();
    CHECK(page);
    page->setParentItem(win->contentItem());page->setZ(100);page->setWidth(700);QTest::qWait(60);
    const std::function<QQuickItem*(QQuickItem*,const QString&)> find=[&](QQuickItem *in,const QString &name)->QQuickItem*{
        for(auto c:in->childItems()){
            if(!c->isVisible())continue;
            if(c->objectName()==name||c->property("label")==name||c->property("title")==name)return c;
            if(auto f=find(c,name))return f;
        }
        return nullptr;
    };
    auto sees=[&](const QString &name){return !!find(page,name);};
    CHECK(sees("后台下载与做种")&&sees("启动时扫描目录")&&sees("资源搜索与下载（重启生效）")&&sees("记住本机播放进度"));
    CHECK(find(page,"libraryDoor-目录与整理")->property("state")=="1 个目录");
    const QList<QPair<QString,QStringList>> deeper{{"目录与整理",{"只显示别处的影片，不移动文件"}},{"搜索与下载",{"已删除视频留下的缓存和空目录"}},{"字幕与海报",{"字幕来源与语言"}}};
    for(const auto &[name,rows]:deeper){
        const auto door=find(page,"libraryDoor-"+name);CHECK(door);
        page->setY(page->y()+200-door->mapToScene({}).y());
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,door->mapToScene(door->boundingRect().center()).toPoint());
        CHECK(page->property("deeper")==name);QTest::qWait(20);
        for(const auto &r:rows)CHECK(sees(r));
        CHECK(!sees("后台下载与做种")&&!sees("libraryDoor-"+name));
        page->setProperty("deeper","");QTest::qWait(20);
    }
    // Every row can be searched, and a search opens the page the row is on.
    const auto entries=page->property("searchEntries").toList().isEmpty()?qvariant_cast<QJSValue>(page->property("searchEntries")).toVariant().toList():page->property("searchEntries").toList();
    CHECK(entries.size()>=12);
    for(const auto &e:entries){
        const auto row=e.toMap();QVariant line;
        CHECK(QMetaObject::invokeMethod(page,"revealSetting",Q_RETURN_ARG(QVariant,line),Q_ARG(QVariant,row["title"])));
        const auto item=line.value<QQuickItem*>();QTest::qWait(10);
        CHECK(item&&item->isVisible()&&(page->property("deeper").toString().isEmpty()?QString("常用"):page->property("deeper").toString())==row["group"].toString());
    }
    page->setVisible(false);CHECK(page->property("deeper").toString().isEmpty());
    QSettings same(QFileInfo(root).path()+"/native.ini",QSettings::IniFormat);
    same.setValue("roots",QStringList{});emit desk.updated();page->setVisible(true);QTest::qWait(20);
    CHECK(find(page,"libraryDoor-目录与整理")->property("state")=="还没有目录");
    same.setValue("roots",QStringList{root});emit desk.updated();
    return 0;
}
static int pagesTest(Library &desk,QQuickWindow *win,QQuickItem *library,QQmlEngine *engine,const QString &root){
    if(const int n=chineseWordsTest())return n;
    if(const int n=creditTest(engine))return n;
    if(const int n=calendarStepsTest(desk,win,engine))return n;
    if(const int n=sideListTest(win,engine))return n;
    if(const int n=workPagesTest(desk,win,library,root))return n;
    qInfo()<<"Chinese words, calendar in two steps, twelve months, the poster beside the list and both detail pages passed";
    return 0;
}
