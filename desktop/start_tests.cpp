// The start of the program: how long the sign is written, how the main window takes over,
// and a library that is only loaded once it is needed. Everything here is made up.
#include "desktop.h"
#include "opening.h"
#include "resting.h"
#include <QApplication>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>
#include <iostream>

#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<std::endl;return 1;}}while(false)

class Notes final:public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE QVariantList recent(int)const{return {QVariantMap{{"title","海边的信"},{"group","g1"},{"ident",7},{"resume",true},{"progress",.4},{"note","第 3 集"}}};}
};
class Library final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(QVariantList homeRows MEMBER rows CONSTANT)
    Q_PROPERTY(QVariantMap artwork MEMBER art CONSTANT)
    Q_PROPERTY(QVariantList jobs MEMBER jobs CONSTANT)
    Q_PROPERTY(bool hasDirectories READ yes CONSTANT)
    Q_PROPERTY(QObject *diary READ diary CONSTANT)
    Q_PROPERTY(QUrl page READ page CONSTANT)
    Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)
public:
    QVariantList rows,jobs;QVariantMap art;QStringList heard;Notes notes;
    QString label()const{return "影视库";}
    bool yes()const{return true;}
    QObject *diary(){return &notes;}
    QUrl page()const{return QUrl("qrc:/ui/Txt.qml");}
    QUrl homeCard()const{return QUrl("qrc:/addons/library/rest/LibraryCard.qml");}
    Q_INVOKABLE void action(const QString &key,int id=0){heard<<key+QString::number(id);}
    Q_INVOKABLE void eventFromHost(QString topic,QVariantMap data){heard<<topic+data["url"].toString();}
    Q_INVOKABLE QByteArray sanitizeShare(QString){return "d4:info";}
signals:
    void toast(QString text,bool good);
    void openDownloads();
    void showRoom();
};
static QQuickItem *find(QQuickItem *from,const QString &name){
    if(from->objectName()==name)return from;
    for(auto child:from->childItems())if(auto hit=find(child,name))return hit;
    return nullptr;
}

static int rounds(){
    using Brand::roundEnd;
    const auto near=[](double a,double b){return qAbs(a-b)<1e-9;};
    // Never before the first round is over, and only ever at the end of one.
    CHECK(near(roundEnd(0),1.1)&&near(roundEnd(1.09),1.1)&&near(roundEnd(1.1),1.1));
    CHECK(near(roundEnd(1.11),2.75)&&near(roundEnd(2.75),2.75)&&near(roundEnd(2.76),4.4));
    // The end of a round shows the whole sign, so nothing jumps.
    const auto picture=[](double t){
        QImage image(120,120,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
        QPainter p(&image);Brand::sign(p,{120,120},80,{Qt::green,Qt::blue,Qt::cyan,Qt::white},t);p.end();return image;
    };
    const auto whole=picture(-1),half=picture(.55);
    int apart=0,open=0;const auto end=picture(2.75-1e-7);
    for(int y=0;y<120;++y)for(int x=0;x<120;++x){
        apart+=qAbs(qAlpha(end.pixel(x,y))-qAlpha(whole.pixel(x,y)))>90;
        open+=qAbs(qAlpha(half.pixel(x,y))-qAlpha(whole.pixel(x,y)))>90;
    }
    CHECK(apart<12&&open>150);
    // The first start ends with the logo as it always looks.
    CHECK(Opening::letters({1240,810})==92&&Opening::letters({315,520})==42);
    return 0;
}
static int resting(const QString &dir){
    const QString file=dir+"/rest.json";
    Library library;
    library.rows={QVariantMap{{"ident",7},{"groupId","g1"},{"title","海边的信"},{"path","C:/a.mkv"},{"position",61.5},{"secret","不该留下"}},
        QVariantMap{{"ident",8},{"groupId","g2"},{"title","星图"},{"web",true},{"parts",QVariantList{QVariantMap{{"episode","S01E01"},{"url","https://example.invalid/1"}}}}}};
    library.art={{"g1",QVariantMap{{"poster","file:///C:/p.jpg"},{"banner","file:///C:/b.jpg"}}},{"other",QVariantMap{{"poster","file:///x.jpg"}}}};
    library.jobs={QVariantMap{{"completed",true},{"active",true}},QVariantMap{{"completed",false},{"active",false},{"queuePosition",0}}};
    // A download that was stopped by hand does not load the library again.
    CHECK(RestingLibrary::remember(&library,file)&&!RestingLibrary::unfinished(file));
    library.jobs<<QVariantMap{{"completed",false},{"queuePosition",1}};
    CHECK(!RestingLibrary::remember(&library,file)&&RestingLibrary::unfinished(file));
    int loads=0;
    RestingLibrary rest("影视库",file,[&]{++loads;return &library;});
    CHECK(rest.homeRows().size()==2&&rest.homeRows()[0].toMap()["title"]=="海边的信"&&!rest.homeRows()[0].toMap().contains("secret"));
    CHECK(rest.homeRows()[0].toMap()["position"].toDouble()==61.5&&rest.homeRows()[1].toMap()["parts"].toList().size()==1);
    CHECK(rest.artwork().size()==1&&rest.artwork()["g1"].toMap()["poster"]=="file:///C:/p.jpg"&&rest.hasDirectories());
    CHECK(rest.recent(8).size()==1&&rest.recent(8)[0].toMap()["ident"].toInt()==7);
    // Reports of the host load nothing. A link and a play do, once.
    rest.eventFromHost("media.closed",{});rest.eventFromHost("history.policy",{});CHECK(loads==0);
    rest.eventFromHost("link.receive",{{"url","magnet:?x"}});CHECK(loads==1&&library.heard.last()=="link.receivemagnet:?x");
    rest.action("resume",7);CHECK(loads==1&&library.heard.last()=="resume7"&&rest.sanitizeShare("a")=="d4:info");
    // Nothing usable on the disk, or a library that does not start.
    QFile broken(file);CHECK(broken.open(QFile::WriteOnly)&&broken.write("{oops")>0);broken.close();
    RestingLibrary none("影视库",file,[]{return nullptr;});QSignalSpy said(&none,&RestingLibrary::toast);
    CHECK(none.homeRows().isEmpty()&&!none.wake()&&said.size()==1&&!RestingLibrary::unfinished(file));
    return 0;
}
static int window(const QString &dir){
    const QString file=dir+"/rest2.json";
    Library library;
    library.rows={QVariantMap{{"ident",7},{"groupId","g1"},{"title","海边的信"},{"path","C:/a.mkv"}}};
    RestingLibrary::remember(&library,file);
    Desktop desk(dir);desk.preference("homeSetupHidden",true);
    int loads=0;
    auto rest=new RestingLibrary("影视库",file,[&]()->QObject*{++loads;return desk.bindWorkspace(&library)?&library:nullptr;},&desk);
    CHECK(desk.bindWorkspace(rest)&&desk.workspace()==rest);
    QQmlApplicationEngine engine;QStringList warnings;
    QObject::connect(&engine,&QQmlEngine::warnings,[&](const QList<QQmlError> &list){for(const auto &e:list)warnings<<e.toString();});
    auto root=engine.rootContext();
    root->setContextProperty("desk",&desk);root->setContextProperty("voice",&desk.voice);
    root->setContextProperty("screening",&desk.room);root->setContextProperty("webPlayer",&desk.web);
    engine.load(QUrl("qrc:/Main.qml"));
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));CHECK(win);
    win->setGeometry(20,20,1240,810);
    // ---- the take-over of the start
    const auto look=desk.openingLook();CHECK(look.first&&look.colours.green.isValid());
    auto content=win->property("contentItem").value<QQuickItem*>();
    for(const bool still:{false,true})for(const bool first:{true,false}){
        CHECK(QMetaObject::invokeMethod(win,"greet",Q_ARG(QVariant,QVariant(QVariantMap{{"first",first},{"still",still},{"green",look.colours.green},{"blue",look.colours.blue},{"blend",look.colours.blend},{"ink",look.colours.ink}}))));
        win->show();CHECK(QTest::qWaitForWindowExposed(win));
        CHECK(content->opacity()<.01&&win->property("cover").toDouble()==1&&win->property("calm").toDouble()==0);
        CHECK(QMetaObject::invokeMethod(win,"welcome"));
        const auto avatar=find(win->contentItem(),"railAvatar");CHECK(avatar&&avatar->isVisible());
        CHECK(QTest::qWaitFor([&]{return content->opacity()==1&&win->property("unfold").toDouble()==1&&avatar->opacity()==1&&avatar->property("arrival").toDouble()==1&&
            !win->property("starting").toBool();},4000));
    }
    // ---- loaded in the middle of a round: both windows go on writing it to its end, only
    // then the interface comes. Never the finished sign before.
    {
        auto wanted=look;wanted.first=false;wanted.still=false;
        QElapsedTimer clock;clock.start();
        auto opening=std::make_unique<Opening>(win->geometry(),wanted);
        opening->adopt(win);win->show();
        const auto running=find(win->contentItem(),"openingRunning"),sign=find(win->contentItem(),"openingSign");
        CHECK(running&&sign&&running->property("live").toBool()&&running->isVisible()&&!sign->isVisible());
        const auto ink=[&]{const auto shot=win->grabWindow();const auto base=shot.pixelColor(shot.width()/2,shot.height()/4);int n=0;
            for(int y=shot.height()/2-70;y<shot.height()/2+70;++y)for(int x=shot.width()/2-70;x<shot.width()/2+70;++x){const auto c=shot.pixelColor(x,y);n+=qAbs(c.red()-base.red())+qAbs(c.green()-base.green())+qAbs(c.blue()-base.blue())>90;}return n;};
        QTest::qWait(250);
        bool left=false;QObject::connect(opening.get(),&Opening::finished,win,[&]{left=true;});
        opening->loaded([]{return false;});
        const int half=ink();const bool early=clock.elapsed()<800;
        CHECK(QTest::qWaitFor([&]{return sign->isVisible();},8000));
        const auto took=clock.elapsed();
        CHECK(took>=qint64(Brand::firstRound*1000));
        const double over=std::fmod(took/1000.-Brand::firstRound,Brand::laterRound);
        std::cout<<"opening left after "<<took<<" ms, "<<over<<" s after a round"<<std::endl;
        const int whole=ink();
        CHECK(whole>200&&(!early||half<whole*.9));
        CHECK(QTest::qWaitFor([&]{return left&&!win->property("starting").toBool()&&content->opacity()==1;},4000));
    }
    // ---- the home page shows the last works without the library
    CHECK(win->property("hasLibrary").toBool()&&win->property("libraryRests").toBool());
    QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,4));
    QQuickItem *title=nullptr;
    CHECK(QTest::qWaitFor([&]{title=find(win->contentItem(),"homeLibraryTitle");return title&&title->property("text")=="海边的信";},3000));
    CHECK(loads==0);
    QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,2));QTest::qWait(400);CHECK(loads==0);
    // ---- opening its page says what happens and loads it
    QMetaObject::invokeMethod(win,"openPage",Q_ARG(QVariant,0));
    const auto waking=find(win->contentItem(),"libraryWaking");CHECK(waking&&waking->property("active").toBool()&&loads==0);
    CHECK(QTest::qWaitFor([&]{return loads==1&&!waking->property("active").toBool();},3000));
    CHECK(desk.workspace()==&library&&!win->property("libraryRests").toBool()&&win->property("mode").toInt()==0);
    const auto page=find(win->contentItem(),"workspaceView");CHECK(page&&page->property("item").value<QQuickItem*>());
    for(const auto &w:warnings)std::cerr<<w.toStdString()<<std::endl;
    CHECK(warnings.isEmpty());
    delete win;desk.bindWorkspace(nullptr);
    return 0;
}
int main(int argc,char **argv){
    qputenv("QT_QPA_PLATFORM","offscreen");qputenv("QT_QUICK_BACKEND","software");
    QQuickStyle::setStyle("Basic");QApplication app(argc,argv);app.setProperty("offlineArtwork",true);
    QTemporaryDir dir;if(!dir.isValid())return 2;
    if(const int failed=rounds()+resting(dir.path())+window(dir.path()))return failed;
    std::cout<<"PASS start"<<std::endl;return 0;
}
#include "start_tests.moc"
