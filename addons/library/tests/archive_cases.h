#pragma once
#include "archive.h"
// 归档: works that were seen stay when their files are deleted, on mock files in a directory
// of this test. Then the pages that show them.
static int archiveTest(Library &desk,QQuickWindow *win,QQuickItem *library,const QString &home,const QString &root){
    const auto write=[](const QString &path,int size){QDir().mkpath(QFileInfo(path).path());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(QByteArray(size,'x'))==size;};
    const auto film=[&](const QString &name,int size=5000){return write(root+"/"+name+"/"+name+" 1080p.mkv",size);};
    const auto episode=[&](const QString &show,int n,int size,const QString &tail="1080p"){return write(QString("%1/%2/Season 1/%2 S01E%3 %4.mkv").arg(root,show).arg(n,2,10,QChar('0')).arg(tail),size);};
    QSettings prefs(home+"/native.ini",QSettings::IniFormat);
    // Seen and deleted long ago: only the calendar knows it.
    prefs.setValue("diary/log/2025-03",QVariantList{
        QVariantMap{{"day",3},{"id",9001},{"work","旧港"},{"group","film/旧港/2011"},{"ep",""},{"anime",false},{"names",QStringList{"旧港"}},{"done",true},{"at",1741000000}},
        QVariantMap{{"day",4},{"id",9002},{"work","没看完的"},{"group","film/没看完的/2012"},{"ep",""},{"anime",false},{"names",QStringList{"没看完的"}},{"done",false},{"at",1741000000}},
        QVariantMap{{"day",5},{"id",9003},{"work","缺集"},{"group","series/缺集"},{"ep","S01E01"},{"anime",true},{"names",QStringList{"缺集"}},{"done",true},{"at",1741000000}}});
    prefs.sync();
    const auto tell=[&](const QString &key,int episodes){QDir().mkpath(home+"/art/"+pathKey(key));QFile f(home+"/art/"+pathKey(key)+"/about.json");return f.open(QIODevice::WriteOnly)&&f.write(QJsonDocument(QJsonObject{{"episodes",episodes},{"at",QDateTime::currentSecsSinceEpoch()},{"text","模拟简介"},{"searched",true}}).toJson())>0;};
    CHECK(tell("series/缺集",12)&&tell("series/山路",12));
    CHECK(film("北极星 (2020)")&&film("南风 (2019)",5100)&&film("晨雾 (2018)",5200)&&film("夜航 (2017)",5300)&&film("空港 (2016)",5400));
    {QImage image(200,300,QImage::Format_RGB32);image.fill(QColor(40,90,160));CHECK(image.save(root+"/北极星 (2020)/poster.jpg"));}
    for(int n=1;n<=3;++n)CHECK(episode("海岸",n,6000+n)&&episode("山路",n,7000+n));
    // Nobody outside is asked for anything.
    desk.preference("search/translate",false);
    for(const auto &site:desk.searchSites())desk.useSite(site.toMap()["name"].toString(),false);
    QSignalSpy scans(&desk,&Library::scanned);
    const auto scan=[&]{scans.clear();desk.action("scan");return QTest::qWaitFor([&]{return !scans.isEmpty()&&!desk.working();},8000);};
    const auto rows=[&](const QString &title){QVariantList out;for(const auto &v:desk.movies())if(v.toMap()["displayTitle"].toString().contains(title))out<<v;return out;};
    const auto keyOf=[&](const QString &title){const auto list=rows(title);return list.isEmpty()?QString():list.first().toMap()["groupId"].toString();};
    auto archive=qobject_cast<Archive*>(desk.archive());CHECK(archive);
    const auto held=[&](const QString &key){return archive->works().value(key).toMap();};
    CHECK(scan());
    // ---- the calendar: a film that was seen is there, one that was not and half a show are not
    CHECK(rows("旧港").size()==1&&rows("旧港").first().toMap()["absent"].toBool()&&rows("旧港").first().toMap()["seen"].toBool());
    CHECK(rows("没看完的").isEmpty()&&rows("缺集").isEmpty());
    const auto star=keyOf("北极星"),wind=keyOf("南风"),coast=keyOf("海岸"),road=keyOf("山路"),mist=keyOf("晨雾"),air=keyOf("空港");
    CHECK(!star.isEmpty()&&!wind.isEmpty()&&coast.startsWith("series/")&&road=="series/山路"&&!mist.isEmpty());
    // ---- seen to the end: filed, and nothing looks different
    CHECK(archive->works().size()==1);
    for(const auto &key:{star,coast,road,mist})desk.markWork(key,true);
    CHECK(held(star)["by"]=="seen"&&!held(star)["gone"].toBool()&&held(coast)["by"]=="seen"&&!held(mist).isEmpty());
    CHECK(held(road).isEmpty()&&held(wind).isEmpty());             // three of twelve episodes; not seen
    CHECK(!rows("北极星").first().toMap()["absent"].toBool());
    // Not seen after all: out again. By hand: in, whatever was seen.
    desk.markWork(mist,false);CHECK(held(mist).isEmpty());
    desk.markWork(mist,true);CHECK(!held(mist).isEmpty());
    archive->set(air,true);CHECK(held(air)["by"]=="hand");
    archive->set(air,false);CHECK(held(air).isEmpty());
    QTest::qWait(150);
    // ---- the files are deleted
    for(const QString dir:{"北极星 (2020)","南风 (2019)","海岸"})CHECK(QDir(root+"/"+dir).removeRecursively());
    CHECK(scan());
    CHECK(rows("北极星").size()==1&&rows("海岸").size()==3&&held(star)["gone"].toBool()&&held(coast)["gone"].toBool());
    for(const auto &v:rows("北极星")+rows("海岸"))CHECK(v.toMap()["absent"].toBool()&&v.toMap()["seen"].toBool());
    const QFileInfo poster(QUrl(desk.artwork()[star].toMap()["poster"].toString()).toLocalFile());
    CHECK(poster.isFile()&&poster.absolutePath().startsWith(QFileInfo(home).absoluteFilePath())&&QImage(poster.filePath()).height()==300);
    // Neither seen nor filed: it goes, with one word about it and a way to keep it.
    CHECK(rows("南风").isEmpty()&&desk.undoKey()=="保留到归档"&&desk.undoText().contains("南风"));
    desk.undoRemoval();
    CHECK(rows("南风").size()==1&&held(wind)["by"]=="hand"&&!rows("南风").first().toMap()["seen"].toBool());
    // Nothing of that reaches the home page.
    for(const auto &v:desk.property("homeRows").toList())CHECK(!v.toMap()["absent"].toBool());
    // ---- the pages
    const auto evaluate=[&](const QString &code){QQmlExpression e(qmlContext(library),library,code);const auto v=e.evaluate();if(e.hasError())qWarning()<<e.error();return v;};
    const auto part=[&](const char *name){return itemNamed(win->contentItem(),name);};
    win->resize(1150,750);evaluate("switchPage(1)");
    CHECK(QTest::qWaitFor([&]{return part("wallKeptCount")&&part("wallKeptCount")->property("text")=="4";},3000));
    CHECK(evaluate("items.every(w=>!w.absent)").toBool()&&evaluate("kept.length").toInt()==4&&evaluate("items.length").toInt()==4);
    QTest::qWait(300);
    auto tile=part("kept0");CHECK(tile&&tile->isVisible()&&tile->property("grey").toBool());
    CHECK(tile->mapToScene({0,0}).y()>part("tile0")->mapToScene({0,0}).y());
    evaluate("shelf.query='北极星'");QTest::qWait(60);CHECK(evaluate("kept.length").toInt()==1&&evaluate("items.length").toInt()==0);
    evaluate("shelf.query=''");QTest::qWait(60);
    const auto open=[&](const QString &key){evaluate("activate(shelf.byId['"+key+"'])");return QTest::qWaitFor([&]{return part("playSelection")!=nullptr;},2000);};
    CHECK(open(star));QTest::qWait(420);
    CHECK(part("localQuality")->property("text")=="没有本地文件"&&part("localFile")->property("text").toString().startsWith("归档于 20"));
    CHECK(part("playSelection")->property("text")=="搜索资源"&&!part("subtitleEntry")->isVisible());
    CHECK(part("workState")->property("text")=="已看完"&&part("archiveWork")->isVisible());
    const auto searched=[&]{for(auto *item:win->findChildren<QQuickItem*>())if(item->property("submittedQuery").isValid()&&item->property("workCount").isValid())return item->property("submittedQuery").toString();return QString();};
    // The key goes to the search, for this work: name and number of the catalogue.
    CHECK(QMetaObject::invokeMethod(part("playSelection"),"click"));QTest::qWait(60);
    CHECK(evaluate("pageIndex").toInt()==0&&searched()=="北极星");
    evaluate("switchPage(1)");QTest::qWait(60);
    CHECK(open(coast));QTest::qWait(420);
    CHECK(evaluate("work.episodes").toInt()==3&&evaluate("work.seasons[0].entries.every(e=>e.seen)").toBool());
    evaluate("leaveWork()");QTest::qWait(420);
    // ---- loaded once more, under another name of the file and with other contents
    CHECK(episode("海岸",1,9100,"2160p HEVC"));
    CHECK(scan());
    CHECK(rows("海岸").size()==1&&!rows("海岸").first().toMap()["absent"].toBool()&&rows("海岸").first().toMap()["seen"].toBool());
    CHECK(!held(coast)["gone"].toBool()&&evaluate("works.filter(w=>w.title.indexOf('海岸')>=0).length").toInt()==1);
    // Gone again: all three are remembered.
    CHECK(QDir(root+"/海岸").removeRecursively()&&scan()&&rows("海岸").size()==3);
    // ---- the record is deleted, and brought back
    archive->set(wind,false);CHECK(rows("南风").isEmpty()&&desk.undoKey()=="撤销");
    desk.undoRemoval();CHECK(rows("南风").size()==1);
    archive->set(wind,false);CHECK(rows("南风").isEmpty());
    // ---- a directory that is taken out has its films still
    prefs.setValue("roots",QStringList{});prefs.sync();desk.action("scan");QTest::qWait(400);
    CHECK(rows("晨雾").isEmpty()&&rows("夜航").isEmpty()&&rows("北极星").size()==1);
    prefs.setValue("roots",QStringList{root});prefs.sync();CHECK(scan());
    CHECK(rows("晨雾").size()==1&&!rows("晨雾").first().toMap()["absent"].toBool());
    // Taken out by hand: the record goes too, and comes back with the work.
    desk.hideWork(mist);CHECK(held(mist).isEmpty()&&rows("晨雾").isEmpty());
    desk.undoRemoval();CHECK(!held(mist).isEmpty()&&rows("晨雾").size()==1);
    // ---- the next start reads all of it. What was deleted meanwhile is told once.
    CHECK(QDir(root+"/夜航 (2017)").removeRecursively());
    {
        Library next(home,home+"/no-worker");
        QSignalSpy done(&next,&Library::scanned);next.action("scan");CHECK(QTest::qWaitFor([&]{return !done.isEmpty();},8000));
        QStringList titles;for(const auto &v:next.movies())if(v.toMap()["absent"].toBool())titles<<v.toMap()["displayTitle"].toString();
        titles.removeDuplicates();titles.sort();
        CHECK(titles.size()==3&&titles.join("").contains("北极星")&&titles.join("").contains("海岸")&&titles.join("").contains("旧港"));
        CHECK(next.undoKey()=="保留到归档"&&next.undoText().contains("夜航"));
    }
    qInfo()<<"Archive: seen works stay without their files, pages, search, second download, delete with undo and restart passed";
    return 0;
}
