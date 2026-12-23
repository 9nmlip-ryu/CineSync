#include "host.h"
#include "titles.h"
#include "art_selection.h"
#include <QPlainTextEdit>
#include "library.h"
#include "download_source.h"
#include "../transfer/discovery.h"
#include "platform_paths.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QJsonArray>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QMessageBox>
#include <QAbstractButton>
#include <QApplication>
#include <QFontDatabase>
#include <QFile>
#include <QCryptographicHash>
#include <QInputDialog>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QDirIterator>
#include <QImage>
#include <QJsonDocument>
#include <QMenu>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStyleHints>
#include <QTest>
#include <QTimer>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QTabWidget>

#define CHECK(expr) do { if (!(expr)) { qCritical()<<"Failed"<<__LINE__<<#expr; return 1; } } while (0)

static bool writeFile(const QString &file, const QByteArray &data) {
    QFile out(file);
    return out.open(QFile::WriteOnly | QFile::NewOnly) && out.write(data) == data.size();
}

static bool showing(QQuickItem *item, const QString &file) {
    if (!item->isVisible()) return false;
    if (item->property("source").toUrl().toLocalFile() == file && item->property("status").toInt() == 1)
        return true; // QML Image.Ready
    for (auto child : item->childItems()) if (showing(child, file)) return true;
    return false;
}

static int titleHoverTest(QQuickWindow *win,QQuickItem *library){
    auto find=[](QQuickItem *root,const QString &name)->QQuickItem*{
        QList<QQuickItem*> stack{root};
        while(!stack.isEmpty()){
            auto item=stack.takeLast();
            if(item->objectName()==name)return item;
            stack+=item->childItems();
        }
        return nullptr;
    };
    auto row=[](int id,QString title){
        return QVariantMap{{"ident",id},{"title",title},{"filename",title+".mkv"},{"groupId",QString::number(id)}};
    };
    library->setProperty("online",false);library->setProperty("home",true);
    library->setProperty("chosen","");library->setProperty("posters",true);
    library->setProperty("rows",QVariantList{row(2,QString("非常长的片名 Long Film Title ").repeated(9)),row(1,"短片")});
    QTest::qWait(250);
    auto tile=find(library,"tileTitle0"),other=find(library,"tileTitle1");
    CHECK(tile&&other&&tile->isVisible()&&tile->property("truncated").toBool()&&!other->property("truncated").toBool());
    auto center=[](QQuickItem *item){return item->mapToScene(item->boundingRect().center()).toPoint();};
    auto hover=[&](QQuickItem *item){QTest::mouseMove(win,center(item),20);};
    auto scrolls=[&](QQuickItem *item){
        return QTest::qWaitFor([&]{
            auto text=find(item,"scrollingTitle");
            return text&&item->clip()&&text->x() < -3;
        },1600);
    };
    hover(tile);QTest::qWait(90);CHECK(!tile->clip());
    CHECK(scrolls(tile));
    hover(other);QTest::qWait(460);
    CHECK(!tile->clip()&&!other->clip()&&!find(tile,"scrollingTitle"));
    hover(tile);CHECK(scrolls(tile));
    QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,center(tile));
    CHECK(QTest::qWaitFor([&]{return library->property("selectedId").toInt()==2;},900));
    auto detail=find(library,"detailTitle");CHECK(detail&&detail->isVisible());
    QTest::qWait(220);
    hover(detail);
    if(!scrolls(detail)){
        auto moving=find(detail,"scrollingTitle");
        qInfo()<<"detail"<<detail->property("truncated")<<detail->property("wanted")<<detail->size()<<center(detail)<<detail->property("text").toString().size();
        if(moving)qInfo()<<"moving"<<moving->property("contentWidth")<<moving->x();
        return 1;
    }
    qInfo()<<"Long title hover, short title, reset, click-through and fitted detail title passed";
    return 0;
}

static int titleTest(Library &desk,QQuickItem *library,const QString &root){
    CHECK(Titles::key("龍與鳳的傳說！")==Titles::key("龙与凤的传说"));
    CHECK(Titles::key("Ｆｏｏｌ　ＮＩＧＨＴ")==Titles::key("Fool.Night"));
    CHECK(Titles::queries("腦洞學生會 09",true).contains("Seitokai ni mo Ana wa Aru! 09"));
    CHECK(Titles::queries("學生會洞",false).contains("脑洞学生会"));
    CHECK(Titles::queries("龍與鳳的傳說",false).contains("龙与凤的传说"));
    CHECK(Titles::queries("星际",true).size()<=2);
    const auto titles=desk.resolveTitles({
        QVariantMap{{"title","海风信箱 (Sea Mail)"},{"series",true}},
        QVariantMap{{"title","Sea Mail"},{"series",true}},
        QVariantMap{{"title","海風信箱"},{"series",false}},
        QVariantMap{{"title","Another Story"},{"nfoName","山谷的春天"},{"series",true}},
        QVariantMap{{"title","山谷的春天"},{"series",true}}});
    CHECK(titles[0]==titles[1]&&titles[0]!=titles[2]&&titles[3]==titles[4]);
    auto groups=desk.resolveTitles({
        QVariantMap{{"title","云中银河"},{"series",true},{"providerId","tmdb:71"}},
        QVariantMap{{"title","Below the Sky"},{"series",true},{"providerId","tmdb:71"}},
        QVariantMap{{"title","云中银河"},{"series",true},{"providerId","tmdb:72"}},
        QVariantMap{{"title","云中银河"},{"series",true}}});
    CHECK(groups[0]==groups[1]&&groups[0]!=groups[2]&&groups[3].toMap()["providerId"].toString().isEmpty());
    QStringList files{
        "海風信箱.S01E01.mkv","[甲组][海风信箱 ／ 海边邮局 ／ Sea Mail][02][1080p].mkv",
        "Sea.Mail.S02E03.mkv","海邊郵局.S01E04.mkv","海边邮局外传.S01E01.mkv",
        "龍與鳳的傳說.S01E01.mkv","龙与凤的传说.S01E02.mkv",
        "星際效應.2014.mkv","Interstellar.2014.mkv","星际穿越.1985.mkv",
        "學生會也有洞！.S01E09.mkv","腦洞學生會.S01E09.mkv",
        "[Prejudice-Studio] 学生会也有洞！ Seitokai ni mo Ana wa Aru! - 09 [B-Intl WEB-DL 1080P AVC 8Bit AAC MKV][简繁内封].mkv",
        "[Sakurato] Seitokai ni mo Ana wa Aru！ [10][HEVC-10bit 1080P AAC][CHS&CHT].mkv",
        "[ANi] 穹廬下的魔女 - 03 [1080P][Baha][WEB-DL][AAC AVC][CHT].mp4",
        "[Studio GreenTea&LoliHouse] Tenmaku no Jaadugar - 11 [WebRip 1080p HEVC-10bit AAC ASSx2].mkv"
    };
    for(int n=4;n<=10;++n)files<<QString("[ANi] 穹廬下的魔女 - %1 [1080P][Baha][WEB-DL][AAC AVC][CHT].mp4").arg(n,2,10,QChar('0'));
    files<<"[Studio GreenTea&LoliHouse] Tenmaku no Jaadugar - 12 [WebRip 1080p HEVC-10bit AAC ASSx2].mkv";
    for(const auto &name:files)CHECK(writeFile(root+"/"+name,name.toUtf8()));
    QSignalSpy scans(&desk,&Library::scanned);
    desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},7000));
    const auto rows=desk.movies();
    CHECK(rows.size()==files.size());
    QMap<QString,int> ids;
    for(auto r:rows)++ids[r.toMap()["groupId"].toString()];
    if(ids.size()!=7)qInfo()<<ids;
    CHECK(ids.size()==7&&ids["series/tenmakunojaadugar"]==10&&ids["series/seitokainimoanawaaru"]==4);
    CHECK(ids["film/interstellar/2014"]==2&&ids["film/interstellar/1985"]==1);
    CHECK(ids["series/龙与凤的传说"]==2);
    QSettings previous(QFileInfo(root).absolutePath()+"/native.ini",QSettings::IniFormat);
    for(auto v:rows){
        const auto row=v.toMap();
        if(row["filename"].toString().contains("Prejudice-Studio"))
            previous.setValue("items/"+row["ident"].toString()+"/seriesName","学生会也有洞！ Seitokai ni mo Ana wa Aru!");
    }
    previous.sync();
    desk.search("脑洞学生会",false);CHECK(desk.movies().size()==4);
    for(auto v:desk.movies())CHECK(v.toMap()["groupId"]=="series/seitokainimoanawaaru");
    desk.search("Sea Mail",false);CHECK(desk.movies().size()==4);desk.search("",false);
    library->setProperty("online",false);
    auto field=library->findChild<QQuickItem*>("libraryQuery");CHECK(field);
    for(QString query:{"海風 信箱","海風箱","Ｓｅａ Ｍａｉｌ S02E03","學生會有洞","学生会也有洞","龙凤传说","穹庐魔女","Tenmaku","穹廬下的魔女"}){
        field->setProperty("text",query);
        if(library->property("workCount").toInt()!=1)qInfo()<<query<<library->property("workCount");
        CHECK(library->property("workCount").toInt()==1);
    }
    field->setProperty("text","穹庐下的魔女");
    CHECK(QTest::qWaitFor([&]{return library->property("episodeCount").toInt()==10;},1500));
    field->setProperty("text","脑洞学生会");library->setProperty("chosen","series/seitokainimoanawaaru");
    CHECK(library->property("episodeCount").toInt()==2&&library->property("versionCount").toInt()==3);
    field->setProperty("text","星际穿越");CHECK(library->property("workCount").toInt()==2);
    field->setProperty("text","");
    library->setProperty("online",true);
    QVariantList results;
    for(QString title:{"[甲] 海風信箱 - 01 [1080p]","[乙] Sea Mail - 02 [720p]","[丙] 海邊郵局 - 03 [1080p]",
                       "[甲][海风信箱 / 海边邮局 / Sea Mail][04][简中]","[丙] 海边邮局外传 - 01 [1080p]",
                       "星際效應.2014.1080p","Interstellar.2014.720p","星际穿越.1985.1080p",
                       "[甲] 龍與鳳的傳說 - 01 [720p]","[乙] 龙与凤的传说 - 02 [1080p]"})
        results<<QVariantMap{{"title",title},{"index",results.size()}};
    auto view=library->findChild<QQuickItem*>("resourceSearch");CHECK(view);
    for(int pass=0;pass<2;++pass){
        emit desk.resultsReady(results,"离线测试",false);
        CHECK(view->property("workCount").toInt()==5);
        CHECK(view->property("matches").toInt()==4);
        std::reverse(results.begin(),results.end());
    }
    view->setProperty("submittedQuery","龙凤传说");
    CHECK(view->property("matches").toInt()==2);
    view->setProperty("submittedQuery","星际穿越 1985");
    CHECK(view->property("matches").toInt()==1);
    results.clear();
    for(QString title:{"[甲] 學生會也有洞！ Seitokai ni mo Ana wa Aru! - 09 [1080p]","[乙] 脑洞学生会 - 09 [720p]",
                       "[甲] 穹廬下的魔女 - 03 [1080p]","[乙] Tenmaku no Jaadugar - 11 [1080p]"})
        results<<QVariantMap{{"title",title},{"index",results.size()}};
    view->setProperty("submittedQuery","");
    emit desk.resultsReady(results,"离线测试",false);
    CHECK(view->property("workCount").toInt()==2);
    qInfo()<<"Library, RSS, fuzzy and alternate title identification passed";
    return 0;
}

static int searchArt(Library &desk, QQuickItem *library, const QString &home, bool online) {
    const QString key = "search/#脑洞学生会/s";
    if (!online) {
        const auto dir = home + "/art/" + pathKey(key);
        CHECK(QDir().mkpath(dir));
        for (auto kind : {"poster", "banner"}) {
            QImage image(400, QString(kind)=="poster"?600:100, QImage::Format_RGB32);
            image.fill(Qt::blue);
            CHECK(image.save(dir + "/" + kind + "-auto.png"));
        }
    }
    library->setProperty("downloading", false);
    library->setProperty("online", true);
    QSignalSpy requests(library, SIGNAL(request(QString,QString,int)));
    QVariantList results;
    for (auto title : {"[字幕组][脑洞学生会 / 学生会也有洞 / Seitokai ni mo Ana wa Aru][01][1080p]",
                       "[字幕组] 學生會也有洞！ - 02 [720p]", "[Test] GNOSIA S01E01 [1080p]"}) {
        results << QVariantMap{{"title", title}, {"category", "动画"}, {"index", int(results.size())}};
    }
    emit desk.resultsReady(results, "测试", false);
    auto view = library->findChild<QQuickItem *>("resourceSearch");
    CHECK(view && view->property("workCount").toInt() == 2);
    CHECK(QTest::qWaitFor([&]{ return requests.size() >= 2; }, 3000));
    auto first = QJsonDocument::fromJson(requests.first().at(1).toString().toUtf8()).object();
    CHECK(first["priority"].toBool() && first["title"] == "Seitokai ni mo Ana wa Aru!");
    CHECK(QTest::qWaitFor([&]{
        auto art = desk.artwork().value(key).toMap();
        return art.contains("poster") && art.contains("banner");
    }, online ? 48000 : 1000));
    auto art = desk.artwork().value(key).toMap();
    for (auto part : {"poster", "banner"}) {
        auto file=art.value(part).toUrl().toLocalFile();
        QImage image(file);
        CHECK(!image.isNull());
        CHECK(QTest::qWaitFor([&]{return showing(view,file);}, 3000));
        qInfo()<<part<<image.size();
    }
    return 0;
}

static int eraseLocal(Library &desk,int id,const QString &dest,int steps,int expected=3);

// With a packaged worker, exercise resume, single-file selection, verification
// and filing end-to-end. The test torrent has no trackers and only uses loopback.
static int verifiedDownload(const QString &worker,const QString &mode="auto") {
    const bool recycle=mode=="trash",seeding=mode=="seed",replaced=mode=="replaced";
    QTemporaryDir home;
    CHECK(home.isValid());
    const auto root = home.filePath("媒体库");
    const auto stage = root + "/.CineSync-Downloads/GNOSIA";
    const auto config = home.filePath("tasks/19");
    CHECK(QDir().mkpath(stage) && QDir().mkpath(config));
    const QByteArray name = "GNOSIA.S01E01.mkv", data = "CineSync";
    const auto hash = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
    const auto meta = "d4:infod6:lengthi8e4:name" + QByteArray::number(name.size()) + ":" + name
                    + "12:piece lengthi16384e6:pieces20:" + hash + "ee";
    CHECK(download::torrentId(meta)==QString::fromLatin1(QCryptographicHash::hash(meta.mid(7,meta.size()-8),QCryptographicHash::Sha1).toHex()));
    CHECK(download::torrentId("d4:infod3:bad").isEmpty());
    CHECK(writeFile(config + "/meta.torrent", meta));
    CHECK(writeFile(stage + "/" + name, data));
    CHECK(writeFile(stage + "/GNOSIA.S01E01.sc.ass", "subtitle"));
    CHECK(writeFile(stage+"/.cinesync-owner","qa-owner"));
    QJsonObject job{{"id",19},{"root",root},{"owner","qa-owner"},{"seed",seeding},{"path",stage},{"staged",true},{"offline",true},{"name","GNOSIA"}};
    CHECK(writeFile(config + "/job.json", QJsonDocument(job).toJson()));
    QSettings prefs(home.filePath("native.ini"), QSettings::IniFormat);
    prefs.setValue("sort/default", root);
    prefs.setValue("sort/mode",mode=="copy"||replaced?"copy":mode=="link"?"link":"auto");
    if(seeding||mode=="link")prefs.setValue("bt/diskThreads",seeding?4:1);
    prefs.setValue("sort/name","不要改名");
    prefs.setValue("roots", QStringList{root});
    prefs.sync();
    Library desk(home.path(), worker);
    desk.activate(true);
    QTimer select;
    QObject::connect(&select, &QTimer::timeout, [&] {
        auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu) return;
        select.stop();
        menu->setActiveAction(menu->actions().first());
        QTest::keyClick(menu, Qt::Key_Return);
    });
    select.start(25);
    desk.action("bt-item",19);
    const auto folder = root + "/动画/古诺希亚/Season 01";
    const auto video = folder + "/" + name;
    bool filed=QTest::qWaitFor([&]{
        return desk.movies().size() == 1 && desk.movies().first().toMap()["path"] == video;
    }, 9000);
    if(!filed){
        qInfo()<<desk.status()<<desk.jobs()<<QDir(config).entryList();
        for (auto item:desk.movies())qInfo()<<item.toMap()["path"]<<item.toMap()["displayTitle"]<<item.toMap()["category"];
        QFile log(home.filePath("filing.log"));if(log.open(QFile::ReadOnly))qInfo().noquote()<<log.readAll();
    }
    CHECK(filed);
    if(seeding)CHECK(QTest::qWaitFor([&]{return desk.railActivity()["state"]=="running"&&desk.railActivity()["detail"].toString().contains("做种");},4500));
    CHECK(QFileInfo::exists(folder + "/GNOSIA.S01E01.sc.ass"));
    CHECK(QFileInfo::exists(stage + "/" + name) && (seeding||QFileInfo::exists(config + "/resume.bin")));
    CHECK(!QFileInfo::exists(stage + "/.cinesync-incomplete"));
    prefs.sync();
    CHECK(prefs.value("roots").toStringList() == QStringList{root});
    CHECK(prefs.value("sort/pending").toStringList().isEmpty());
    QFile state(config + "/job.json");
    CHECK(state.open(QFile::ReadOnly));
    auto saved = QJsonDocument::fromJson(state.readAll()).object();
    CHECK(saved["organized"].toBool() && saved["libraryDir"] == folder);
    state.close();
    CHECK(saved["filePairs"].toObject().size()==1);
    CHECK(saved["filePairs"].toObject().value(stage+"/"+name).toObject()["target"]==video);
    if(mode=="copy")CHECK(fileStamp(stage+"/"+name).inode!=fileStamp(video).inode);
    if(mode=="link"){
        CHECK(fileStamp(stage+"/"+name).inode==fileStamp(video).inode);
        const auto extra=planFiling(oneMovie(video),root,"独立链接","{原名}","link",false);
        CHECK(executeFiling(extra,std::make_shared<std::atomic_bool>(false)).isEmpty());
        CHECK(fileStamp(stage+"/"+name).links==3);
    }
    const auto independent=root+"/Independent.S01E01.mkv";
    CHECK(writeFile(independent,data));
    if(replaced){
        CHECK(QFile::rename(stage+"/"+name,stage+"/backup"));
        CHECK(writeFile(stage+"/"+name,data)); // same content, path and size, new identity
    }
    const auto history=desk.jobs().first().toMap();
    CHECK(history["completed"].toBool()&&history["completedAt"].toLongLong()>0);
    QSignalSpy scans(&desk,&Library::scanned);
    int ident=desk.movies().first().toMap()["ident"].toInt();
    if(seeding){
        CHECK(eraseLocal(desk,ident,video,1,2)==2);
        CHECK(QFileInfo::exists(video)&&QFileInfo::exists(stage+"/"+name));
        CHECK(desk.jobs().first().toMap()["detail"].toString().contains("↑"));
    }
    CHECK(eraseLocal(desk,ident,video,recycle?-1:2,2)==(recycle?1:2));
    CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},7000));
    CHECK(!QFileInfo::exists(video));
    CHECK(download::readFile(independent)==data);
    if(replaced){
        CHECK(download::readFile(stage+"/"+name)==data&&download::readFile(stage+"/backup")==data);
        CHECK(desk.jobs().first().toMap()["detail"].toString().contains("下载原件仍保留"));
        return 0;
    }
    CHECK(!QFileInfo::exists(stage+"/"+name));
    CHECK(QFileInfo::exists(stage+"/GNOSIA.S01E01.sc.ass")); // external subtitle outside torrent
    CHECK(QFileInfo::exists(folder+"/GNOSIA.S01E01.sc.ass")==recycle);
    const auto removed=desk.jobs().first().toMap();
    CHECK(removed["deleted"].toBool()&&removed["detail"]=="本地文件已删除");
    CHECK(removed["sub"]==history["sub"]&&removed["title"]==history["title"]);
    CHECK(desk.movies().size()==(mode=="link"?2:1));
    if(mode=="link")CHECK(download::readFile(root+"/独立链接/"+name)==data);
    CHECK(state.open(QFile::ReadOnly));
    const auto persisted=QJsonDocument::fromJson(state.readAll()).object();
    CHECK(persisted["complete"].toBool()&&persisted["sourceMissing"].toBool()&&!persisted["seed"].toBool());
    qInfo()<<mode<<"Verified offline transfer, subtitle, exact path removal and persistent completed history";
    return 0;
}

// Two real workers on 127.0.0.1. The receiver is given only a BTIH, never
// the file list, the .torrent or a pre-loaded copy of the payload.
static int magnetLoopback(const QString &worker){
    QTemporaryDir temp;CHECK(temp.isValid());
    const auto src=temp.filePath("seed"),dst=temp.filePath("recv");
    const auto sc=temp.filePath("configA"),dc=temp.filePath("configB");
    for(auto &dir:{src,dst,sc,dc})CHECK(QDir().mkpath(dir));
    const QByteArray content(16384,'x');
    const auto hash=QCryptographicHash::hash(content,QCryptographicHash::Sha1);
    QByteArray info="d6:lengthi16384e4:name8:clip.mkv12:piece lengthi16384e6:pieces20:"+hash+"e";
    const auto digest=QCryptographicHash::hash(info,QCryptographicHash::Sha1).toHex();
    CHECK(writeFile(src+"/.cinesync-incomplete",{})&&writeFile(dst+"/.cinesync-incomplete",{}));
    CHECK(writeFile(src+"/clip.mkv",content));
    CHECK(writeFile(sc+"/meta.torrent","d4:info"+info+"e"));
    CHECK(writeFile(dc+"/magnet.txt","magnet:?xt=urn:btih:"+digest));
    QProcess sender,receiver;
    const auto exe=worker+platform::worker;
    auto send=[](QProcess &p,const QJsonObject &data){p.write(QJsonDocument(data).toJson(QJsonDocument::Compact)+"\n");};
    int port=0;bool seeded=false,metadata=false,complete=false,selected=false,premature=false;
    QJsonObject last;
    QObject::connect(&sender,&QProcess::readyReadStandardOutput,[&]{
        while(sender.canReadLine()){
            auto data=QJsonDocument::fromJson(sender.readLine()).object();
            if(data["port"].toInt())port=data["port"].toInt();
            if(data["verified"].toBool())seeded=true;
            if(data.contains("error"))qWarning()<<data;
        }
    });
    QObject::connect(&receiver,&QProcess::readyReadStandardOutput,[&]{
        while(receiver.canReadLine()){
            auto data=QJsonDocument::fromJson(receiver.readLine()).object();
            last=data;
            if(data.contains("files")&&data["files"].toArray().first().toArray().at(1)=="clip.mkv"){
                metadata=true;
                QTimer::singleShot(1500,&receiver,[&]{
                    premature|=QFileInfo(dst+"/clip.mkv").size()>0;
                    selected=true;send(receiver,{{"selected",QJsonArray{0}}});
                });
            }
            if(!selected&&data["received"].toInteger()>0)premature=true;
            if(data.contains("stopped"))complete=data["complete"].toBool();
        }
    });
    sender.start(exe,QStringList{});
    send(sender,{{"config",sc},{"path",src},{"offline",true},{"seed",true},{"report_port",true},{"selected",QJsonArray{0}}});
    CHECK(QTest::qWaitFor([&]{return seeded&&port;},7000));
    receiver.start(exe,QStringList{});
    send(receiver,{{"config",dc},{"path",dst},{"offline",true},{"loopback_port",port}});
    const bool finished=QTest::qWaitFor([&]{return receiver.state()==QProcess::NotRunning;},15000);
    send(sender,{{"stop",true}});
    if(!finished){send(receiver,{{"stop",true}});receiver.waitForFinished(4500);}
    sender.waitForFinished(4500);
    if(!complete)qCritical()<<"Transfer failed"<<last;
    CHECK(finished&&metadata&&selected&&!premature&&complete&&download::readFile(dst+"/clip.mkv")==content);
    CHECK(!QFileInfo::exists(temp.filePath("dht-nodes-v1.json")));
    qInfo()<<"Loopback magnet retrieved metadata and verified 16384 bytes";return 0;
}

static bool command(Library &desk,int id,const QString &text,bool approve=false){
    bool picked=false,confirmed=false;
    QTimer poll;poll.setInterval(15);
    QObject::connect(&poll,&QTimer::timeout,[&]{
        if(auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
            for(auto button:box->buttons())if(box->buttonRole(button)==(approve?QMessageBox::DestructiveRole:QMessageBox::RejectRole)){
                confirmed=true;button->click();return;
            }
            box->reject();return;
        }
        if(auto menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
            for(auto action:menu->actions())if(action->text().startsWith(text)&&action->isEnabled()){
                menu->setActiveAction(action);picked=true;QTest::keyClick(menu,Qt::Key_Return);return;
            }
            menu->close();
        }
    });
    poll.start();desk.action("bt-item",id);
    QTimer::singleShot(2500,&poll,[]{
        if(auto w=QApplication::activePopupWidget())w->close();
        if(auto w=QApplication::activeModalWidget())w->close();
    });
    QTest::qWait(80);
    return picked&&(!text.contains("清理")||confirmed);
}

#include "queue_cases.h"

// Explicit opt-in integration test. Only newly created disposable directories
// under this temporary root can reach the platform recycle bin.
static int removal(const QString &worker){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=home.filePath("媒体库");
    auto stage=[&](int id){return root+"/.CineSync-Downloads/CineSync-QA-"+QString::number(id);};
    auto cfg=[&](int id){return home.filePath("tasks/"+QString::number(id));};
    for(int id:{41,42,43,44,45}){
        CHECK(QDir().mkpath(cfg(id))&&QDir().mkpath(stage(id)));
        QJsonObject job{{"id",id},{"name","离线模拟"},{"path",stage(id)},{"staged",true},{"offline",true},{"testTimeout",id==43?1:120}};
        CHECK(writeFile(cfg(id)+"/job.json",QJsonDocument(job).toJson()));
        const QByteArray digest=id==42?"AERUKZ4JAERUKZ4JAERUKZ4JAERUKZ4J":"0123456789012345678901234567890123456789";
        CHECK(writeFile(cfg(id)+"/magnet.txt","magnet:?xt=urn:btih:"+digest));
        CHECK(writeFile(stage(id)+"/.cinesync-incomplete",{}));
    }
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("sort/default",root);prefs.setValue("roots",QStringList{root});prefs.sync();
    const auto library=root+"/keep.mkv";CHECK(writeFile(library,"kept"));
    {
        Library desk(home.path(),worker);
        auto state=[&](int id){
            for(const auto &row:desk.jobs())if(row.toMap()["ident"]==id)return row.toMap()["sub"].toString();
            return QString();
        };
        CHECK(command(desk,41,"继续下载")&&command(desk,42,"继续下载"));
        CHECK(QTest::qWaitFor([&]{return state(41).contains("已等待")&&state(42).contains("已等待");},5000));
        CHECK(command(desk,41,"移除任务，保留"));
        CHECK(QTest::qWaitFor([&]{return state(41).isEmpty();},7000));
        CHECK(QFileInfo::exists(stage(41)+"/.cinesync-incomplete"));
        CHECK(command(desk,42,"移除任务并清理",false));
        CHECK(state(42).contains("已等待")&&QFileInfo::exists(stage(42)));
        CHECK(command(desk,42,"移除任务并清理",true));
        if(!QTest::qWaitFor([&]{return state(42).isEmpty();},8500)){
            qCritical()<<"Clean failed"<<state(42);return 1;
        }
        CHECK(!QFileInfo::exists(stage(42))&&QFileInfo::exists(stage(41)));
        CHECK(command(desk,43,"继续下载"));
        CHECK(QTest::qWaitFor([&]{return state(43).contains("超时");},8000));
        CHECK(command(desk,43,"移除任务，保留"));
        CHECK(writeFile(stage(44)+"/sidecar.srt","unrelated"));
        CHECK(command(desk,44,"移除任务并清理",true));
        CHECK(QTest::qWaitFor([&]{return state(44).contains("清单之外");},3000));
        CHECK(QFileInfo::exists(stage(44)+"/sidecar.srt")&&QFileInfo::exists(cfg(44)+"/job.json"));
        CHECK(writeFile(stage(45)+"/episode.mkv","partial"));
        CHECK(writeFile(cfg(45)+"/payload.json",R"([[0,"episode.mkv",12345]])"));
        CHECK(command(desk,45,"移除任务并清理",true));
        CHECK(QTest::qWaitFor([&]{return state(45).isEmpty();},5000));
        CHECK(!QFileInfo::exists(stage(45))&&QFileInfo::exists(library));
    }
    Library restored(home.path(),worker);
    CHECK(restored.jobs().size()==1&&restored.jobs().first().toMap()["ident"]==44);
    qInfo()<<"Offline active removal, cancellation, timeout, trash, unrelated files and restart passed";
    return 0;
}

static int eraseLocal(Library &desk,int id,const QString &dest,int steps,int expected){
        int shown=0;QTimer t;t.setInterval(20);
        QObject::connect(&t,&QTimer::timeout,[&]{
            if(auto m=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                for(auto a:m->actions())if(a->text().contains(steps==-1?"移至回收站":"彻底删除")){
                    m->setActiveAction(a);QTest::keyClick(m,Qt::Key_Return);return;
                }
                m->close();return;
            }
            auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
            if(auto msg=qobject_cast<QMessageBox*>(d)){
                ++shown;
                if(steps==-1&&!msg->text().contains("下载缓存  ")){msg->reject();return;}
                if(steps>=2||steps==-1)for(auto b:msg->buttons())if(msg->buttonRole(b)==QMessageBox::DestructiveRole){
                    if(steps==3){QFile f(dest);if(f.open(QFile::Append))f.write("changed");}
                    b->click();return;
                }
                msg->reject();return;
            }
            if(auto list=d->findChild<QTreeWidget*>()){
                ++shown;
                if(steps==0||list->topLevelItemCount()!=expected){d->reject();return;}
                for(int i=1;i<list->topLevelItemCount();++i)if(list->topLevelItem(i)->text(0).endsWith(".ass"))
                    list->topLevelItem(i)->setCheckState(0,Qt::Checked);
                auto b=d->findChild<QDialogButtonBox*>();
                for(auto button:b->buttons())if(b->buttonRole(button)==QDialogButtonBox::DestructiveRole){button->click();return;}
            }
        });
        t.start();desk.action("item",id);t.stop();
        return shown;
}

static int duplicateTest(){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=home.filePath("影视");
    const auto first=root+"/.CineSync-Downloads/原件",second=first+" (2)";
    const QString title="/Test.S01E09.mkv";
    const auto a=first+title,b=second+title;
    for(const auto &dir:{root,first,second})CHECK(QDir().mkpath(dir));
    for(const auto &dir:{first,second}){
        CHECK(writeFile(dir+title,"same episode"));
        CHECK(writeFile(dir+"/.cinesync-skip","[]"));
    }
    CHECK(fileStamp(a).inode!=fileStamp(b).inode);
    CHECK(writeFile(second+"/Test.S01E10.mkv","sibling"));
    auto row=oneMovie(a);
    auto filed=planFiling(row,root,"动画/测试/Season 01","{原名}","copy"); // no recorded identity on legacy copies
    auto stop=std::make_shared<std::atomic_bool>(false);
    CHECK(executeFiling(filed,stop).isEmpty());
    for(int id:{31,32}){
        auto cfg=home.filePath("tasks/"+QString::number(id));CHECK(QDir().mkpath(cfg));
        QJsonObject j{{"id",id},{"name","Test S01E09"},{"staged",true},{"complete",true},{"path",id==31?first:second}};
        if(id==31){j["organized"]=true;j["libraryDir"]=QFileInfo(filed.target).absolutePath();}
        CHECK(writeFile(cfg+"/job.json",QJsonDocument(j).toJson()));
    }
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("sort/default",root);prefs.setValue("roots",QStringList{root});
    prefs.setValue("filed/"+pathKey(a+"|"+row["sample"].toString()),true);prefs.sync();
    auto idOf=[](Library &desk,const QString &path){
        for(auto v:desk.movies())if(v.toMap()["path"]==path)return v.toMap()["ident"].toInt();
        return 0;
    };
    auto waitForScan=[](QSignalSpy &signalsSeen){
        return QTest::qWaitFor([&]{return !signalsSeen.isEmpty();},5500);
    };
    {
        Library desk(home.path(),home.filePath("no-worker"));
        QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");CHECK(waitForScan(scans));
        CHECK(!idOf(desk,a)&&idOf(desk,b)&&idOf(desk,filed.target));
        CHECK(desk.jobs().size()==2&&desk.jobs().first().toMap()["completed"].toBool());
        // Match the two old "keep files" operations, then remove only the filed path.
        for(int id:{32,31}){
            scans.clear();CHECK(command(desk,id,"移除任务，保留"));CHECK(waitForScan(scans));
        }
        CHECK(desk.jobs().isEmpty()&&idOf(desk,b)&&!idOf(desk,a));
        scans.clear();CHECK(eraseLocal(desk,idOf(desk,filed.target),filed.target,2,1)==2);
        CHECK(waitForScan(scans)&&!QFileInfo::exists(filed.target));
        CHECK(idOf(desk,a)&&idOf(desk,b)&&download::readFile(a)==download::readFile(b));
    }
    {
        Library desk(home.path(),home.filePath("no-worker"));
        QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");CHECK(waitForScan(scans));
        CHECK(desk.jobs().isEmpty()&&idOf(desk,a)&&idOf(desk,b));
        scans.clear();CHECK(eraseLocal(desk,idOf(desk,a),a,2,1)==2);CHECK(waitForScan(scans));
        CHECK(!QFileInfo::exists(a)&&idOf(desk,b)&&download::readFile(b)=="same episode");
    }
    // Restore one mock *record* to model an idle completed task with multiple files.
    CHECK(QFile::rename(home.filePath("tasks/32/removed.json"),home.filePath("tasks/32/job.json")));
    {
        Library desk(home.path(),home.filePath("no-worker"));
        QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");CHECK(waitForScan(scans));
        CHECK(idOf(desk,b));scans.clear();
        CHECK(eraseLocal(desk,idOf(desk,b),b,2,1)==2&&waitForScan(scans));
        CHECK(desk.jobs().size()==1&&desk.jobs().first().toMap()["completed"].toBool());
        CHECK(desk.jobs().first().toMap()["partial"].toBool()&&!desk.jobs().first().toMap()["deleted"].toBool());
        CHECK(desk.jobs().first().toMap()["detail"].toString().contains("部分文件已删除"));
        CHECK(!QFileInfo::exists(b)&&download::readFile(second+"/Test.S01E10.mkv")=="sibling");
        auto next=second+"/Test.S01E10.mkv";scans.clear();
        CHECK(eraseLocal(desk,idOf(desk,next),next,2,1)==2&&waitForScan(scans));
        CHECK(desk.jobs().first().toMap()["detail"]=="本地文件已删除"&&desk.jobs().first().toMap()["deleted"].toBool());
    }
    {
        Library desk(home.path(),home.filePath("no-worker"));
        CHECK(desk.jobs().size()==1&&desk.jobs().first().toMap()["deleted"].toBool());
        CHECK(desk.jobs().first().toMap()["completedAt"].toLongLong()>0);
        desk.action("bt-forget",32);CHECK(QTest::qWaitFor([&]{return desk.jobs().isEmpty();},2000));
        CHECK(QFileInfo::exists(second+"/.cinesync-skip"));
    }
    qInfo()<<"Kept downloads, legacy filing, restart, exact-path deletion, completed history and sibling retention passed";
    return 0;
}

static int migrationTest(){
    QTemporaryDir home;CHECK(home.isValid());
    const auto input=home.filePath("来源"),output=home.filePath("影视");
    CHECK(QDir().mkpath(input+"/子目录")&&QDir().mkpath(output));
    const QString stem="[Test] GNOSIA S01E01 [1080p] v2";
    auto src=input+"/子目录/"+stem;
    CHECK(writeFile(src+".mkv","video")&&writeFile(src+".zh.ass","sub")&&writeFile(src+".mka","audio"));
    CHECK(writeFile(input+"/保留.mkv","other"));
    CHECK(writeFile(input+"/未完成.mkv","some")&&writeFile(input+"/未完成.mkv.aria2","partial"));
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("sort/default",output);prefs.setValue("sort/name","覆盖旧名");
    prefs.setValue("roots",QStringList{output});prefs.sync();
    auto stop=std::make_shared<std::atomic_bool>(false);
    const auto variants=home.filePath("versions");
    CHECK(QDir().mkpath(variants));
    for(const auto &name:{"film.mkv","film.mp4","film.zh.srt","film.1080p.mkv","film.1080p.en.ass"})
        CHECK(writeFile(variants+"/"+name,"sample"));
    CHECK(relatedFiles(variants+"/film.mkv").isEmpty()&&relatedFiles(variants+"/film.mp4").isEmpty());
    CHECK(relatedFiles(variants+"/film.1080p.mkv")==QStringList{variants+"/film.1080p.en.ass"});
    CHECK(scanForImport(input,false,stop).rows.size()==1);
    auto result=scanForImport(input,true,stop);CHECK(result.rows.size()==2);
    for(const auto &v:result.rows){
        const auto r=v.toMap();if(r["path"].toString()!=src+".mkv")continue;
        auto j=planFiling(r,output,"test","{原名}","copy");
        CHECK(j.error.isEmpty()&&j.to.size()==3&&j.target.endsWith(stem+".mkv"));
        CHECK(writeFile(src+".backup","keep"));
        QFile subtitle(src+".zh.ass");CHECK(subtitle.open(QFile::Append));subtitle.write("change");subtitle.close();
        CHECK(!executeFiling(j,stop).isEmpty()&&!QFileInfo::exists(j.target));
        CHECK(planFiling(r,output,"test","{原名}","copy",false).from.size()==1);
        CHECK(QDir().mkpath(output+"/test")&&writeFile(j.target,"old"));
        CHECK(!planFiling(r,output,"test","{原名}","move").error.isEmpty());
        CHECK(download::readFile(j.target)=="old"&&QFile::remove(j.target));
    }
    Library desk(home.path(),home.filePath("empty-worker"));
    CHECK(desk.installed("organize")&&desk.installed("library"));
    auto wizard=[&](bool commit){
        bool opened=false,preview=false,chosen=false,failed=false;
        QTimer t;t.setInterval(25);
        QObject::connect(&t,&QTimer::timeout,[&]{
            auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
            if(auto msg=qobject_cast<QMessageBox*>(d)){qWarning()<<msg->text();failed=true;msg->reject();return;}
            if(auto edit=d->findChild<QLineEdit*>("migrationSource")){
                if(opened||failed){d->reject();return;}
                opened=true;edit->setText(input);
                auto b=d->findChild<QDialogButtonBox*>();
                for(auto button:b->buttons())if(b->buttonRole(button)==QDialogButtonBox::AcceptRole){button->click();return;}
            }
            if(auto tree=d->findChild<QTreeWidget*>("migrationPlan")){
                preview=true;
                for(int g=0;g<tree->topLevelItemCount();++g){
                    auto group=tree->topLevelItem(g);
                    for(int k=0;k<group->childCount();++k){
                        auto item=group->child(k);bool select=item->text(0)==stem+".mkv";
                        if(select)chosen=true;
                        item->setCheckState(0,select?Qt::Checked:Qt::Unchecked);
                    }
                }
                auto button=d->findChild<QPushButton*>("commitMigration");
                if(commit&&button&&button->isEnabled()&&!failed)button->click();
                else d->reject();
            }
        });
        t.start();desk.action("migrate");t.stop();
        return opened&&preview&&chosen&&!failed;
    };
    CHECK(wizard(false));CHECK(QFileInfo::exists(src+".mkv")&&desk.movies().isEmpty());
    CHECK(!prefs.value("roots").toStringList().contains(input));
    QSignalSpy scans(&desk,&Library::scanned);
    CHECK(wizard(true));
    CHECK(QTest::qWaitFor([&]{return !scans.isEmpty()&&!desk.movies().isEmpty();},9000));
    auto row=desk.movies().first().toMap();const int id=row["ident"].toInt();
    const auto dest=row["path"].toString();
    CHECK(id>0&&dest.startsWith(output+"/")&&dest.endsWith("/"+stem+".mkv")&&download::readFile(dest)=="video");
    const auto sub=dest.chopped(4)+".zh.ass",audio=dest.chopped(4)+".mka";
    CHECK(download::readFile(sub)=="subchange"&&download::readFile(audio)=="audio");
    CHECK(!QFileInfo::exists(src+".mkv")&&QFileInfo::exists(src+".backup")&&QFileInfo::exists(input+"/保留.mkv"));
    auto erase=[&](int steps){return eraseLocal(desk,id,dest,steps);};
    CHECK(erase(0)==1&&QFileInfo::exists(dest));
    CHECK(erase(1)==2&&QFileInfo::exists(dest)&&QFileInfo::exists(sub));
    CHECK(erase(3)==2&&download::readFile(dest)=="videochanged"&&QFileInfo::exists(sub));
    scans.clear();desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},8000));
    // The intervening write changed the sample. A stale selection must not
    // authorize erasure of the replacement even after an explicit rescan.
    CHECK(desk.movies().size()==1);
    const auto fresh=desk.movies().first().toMap();
    const int replacement=fresh["ident"].toInt();
    CHECK(fresh["path"]==dest&&replacement>0&&replacement!=id&&fresh["sample"]!=row["sample"]);
    CHECK(eraseLocal(desk,replacement,dest,2)==2&&!QFileInfo::exists(dest)&&!QFileInfo::exists(sub)&&QFileInfo::exists(audio));
    qInfo()<<"Verified isolated preview, cancel, selective migration, unchanged names, sidecars, conflict, double confirmation and changed-file refusal";
    return 0;
}



// The detail card beside the works: its close button, and a second click on the same work.
static int detailTest(Library &desk,QQuickWindow *win,QQuickItem *library,const QString &root){
    for(int i=0;i<40;++i)CHECK(writeFile(root+QString("/Film %1 (2001).mkv").arg(QChar('A'+i%26)+QString::number(i)),QByteArray::number(i)));
    QSignalSpy scans(&desk,&Library::scanned);
    desk.action("scan");CHECK(scans.wait(10000));
    CHECK(QMetaObject::invokeMethod(library,"switchPage",Q_ARG(QVariant,QVariant(1))));
    library->setProperty("sortMode",1);
    auto item=[&](const QString &name)->QQuickItem*{
        for(QList<QQuickItem*> stack{library};!stack.isEmpty();){
            auto v=stack.takeLast();
            if(v->objectName()==name&&v->isVisible())return v;
            stack+=v->childItems();
        }
        return nullptr;
    };
    auto click=[&](QQuickItem *v,Qt::MouseButton button=Qt::LeftButton){
        // Apart from the click before, or the two make a double click.
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval()+60);
        QTest::mouseClick(win,button,Qt::NoModifier,v->mapToScene({v->width()/2,qMin(30.,v->height()/2)}).toPoint());QTest::qWait(120);
    };
    auto chosen=[&]{return library->property("chosen").toString();};
    for(bool posters:{true,false}){
        library->setProperty("posters",posters);
        win->resize(1240,740);QTest::qWait(250);
        if(!item("workDetail"))click(item("tile0"));
        CHECK(item("workDetail")&&!chosen().isEmpty());
        // The close button.
        CHECK(item("closeDetail"));click(item("closeDetail"));
        CHECK(!item("workDetail")&&chosen().isEmpty());
        // It stays closed when the list changes and through a search.
        library->setProperty("rows",desk.movies());QTest::qWait(80);CHECK(!item("workDetail"));
        item("libraryQuery")->setProperty("text","Film B");QTest::qWait(250);
        CHECK(!item("workDetail")&&library->property("workCount").toInt()<40);
        item("libraryQuery")->setProperty("text","");QTest::qWait(250);CHECK(!item("workDetail"));
        // Open one, switch to another, close it with a second click.
        click(item("tile1"));const auto first=chosen();
        CHECK(item("workDetail")&&!first.isEmpty());
        click(item("tile2"));CHECK(item("workDetail")&&chosen()!=first);
        const auto second=chosen();
        click(item("tile2"));CHECK(!item("workDetail")&&chosen().isEmpty());
        // A double click opens and leaves it open. A right click never closes.
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval()+60);
        const auto at=item("tile2")->mapToScene({40,30}).toPoint();
        QTest::mouseDClick(win,Qt::LeftButton,Qt::NoModifier,at);QTest::qWait(120);
        CHECK(chosen()==second);
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval()+60);
        const auto other=item("tile1")->mapToScene({40,30}).toPoint();
        QTest::mouseDClick(win,Qt::LeftButton,Qt::NoModifier,other);QTest::qWait(120);
        CHECK(item("workDetail")&&chosen()==first);
        click(item("tile2"));CHECK(chosen()==second);
        // The keyboard does the same.
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval()+60);CHECK(!item("workDetail"));
        QTest::keyClick(win,Qt::Key_Return);QTest::qWait(120);CHECK(item("workDetail")&&chosen()==second);
        // Further down, the work stays in sight while the columns change.
        auto view=item("libraryBar")->property("view").value<QQuickItem*>();CHECK(view);
        click(item("closeDetail"));
        QMetaObject::invokeMethod(view,"positionViewAtEnd");QTest::qWait(150);
        const int last=view->property("count").toInt()-1;
        const auto inView=[&]{
            const auto t=item(QString("tile%1").arg(last));if(!t)return false;
            const auto y=t->mapToItem(view,QPointF()).y();
            return y>-1&&y+t->height()<view->height()+1;
        };
        CHECK(inView());click(item(QString("tile%1").arg(last)));QTest::qWait(150);
        CHECK(item("workDetail")&&inView());
        click(item(QString("tile%1").arg(last)));QTest::qWait(150);CHECK(!item("workDetail")&&inView());
        // The closed card survives the page being rebuilt.
        QVariant state;CHECK(QMetaObject::invokeMethod(library,"saveView",Q_RETURN_ARG(QVariant,state)));
        CHECK(QMetaObject::invokeMethod(library,"restoreView",Q_ARG(QVariant,state)));
        QTest::qWait(150);CHECK(!item("workDetail"));
        QMetaObject::invokeMethod(view,"positionViewAtBeginning");
        if(posters&&qEnvironmentVariableIsSet("CINESYNC_FILM_SHOT")){
            click(item("tile1"));CHECK(win->grabWindow().save(qEnvironmentVariable("CINESYNC_FILM_SHOT")));
        }
    }
    // A narrow window shows the card as a page with a way back instead.
    win->resize(700,560);QTest::qWait(200);click(item("tile0"));
    CHECK(item("workDetail")&&!item("closeDetail")&&!item("tile0"));
    QVariant back;CHECK(QMetaObject::invokeMethod(library,"goBack",Q_RETURN_ARG(QVariant,back))&&back.toBool());
    QTest::qWait(100);CHECK(!item("workDetail")&&item("tile0"));
    return 0;
}
static int filmSeriesTest(Library &desk,QQuickWindow *win,QQuickItem *library,const QString &root){
    const QStringList files{
        "The.Naked.Gun.From.the.Files.of.Police.Squad.1988.1080p.BluRay.HEVC.x265.5.1.mkv",
        "The Naked Gun From the Files of Police Squad (1988).720p.mp4",
        "The Naked Gun 2.1.2.The.Smell.of.Fear.1991.1080p.mkv",
        "The Naked Gun 33.1.3.The.Final.Insult.1994.1080p.mkv",
        "The.Naked.Gun.2025.1080p.mkv",
        "The.Sheep.Detectives.2026.1080p.mkv"
    };
    for(const auto &f:files)CHECK(writeFile(root+"/"+f,f.toUtf8()));
    QSignalSpy scans(&desk,&Library::scanned);
    desk.action("scan");CHECK(scans.wait(10000)&&desk.movies().size()==files.size());
    CHECK(QMetaObject::invokeMethod(library,"switchPage",Q_ARG(QVariant,QVariant(1))));
    library->setProperty("posters",false);
    library->setProperty("sortMode",1);
    win->resize(1360,740);
    QSet<QString> keys;
    QString original;
    for(const auto &v:desk.movies()){
        auto r=v.toMap();
        qInfo()<<r["filename"].toString()<<r["bilingualTitle"].toString()<<r["groupId"].toString()<<r["ep"].toString();
        keys.insert(r["groupId"].toString());
        if(r["year"]=="1988"&&r["ep"].toString().isEmpty())original=r["groupId"].toString();
    }
    CHECK(!original.isEmpty());
    CHECK(QMetaObject::invokeMethod(library,"choose",Q_ARG(QVariant,QVariant(original))));
    QTest::qWait(420);
    if(qEnvironmentVariableIsSet("CINESYNC_FILM_SHOT"))
        CHECK(win->grabWindow().save(qEnvironmentVariable("CINESYNC_FILM_SHOT")));
    CHECK(keys.size()==5&&library->property("workCount").toInt()==5&&library->property("versionCount").toInt()==2);
    for(const auto &v:desk.movies()){
        auto r=v.toMap();CHECK(r["category"]=="电影"&&r["ep"].toString().isEmpty());
        if(r["year"]=="1988")CHECK(r["groupId"]==original&&r["displayTitle"]=="白头神探");
        if(r["year"]=="1991")CHECK(r["displayTitle"]=="白头神探2");
        if(r["year"]=="1994")CHECK(r["displayTitle"]=="白头神探3");
    }
    QTemporaryDir shortNames;
    CHECK(shortNames.isValid()&&QDir(shortNames.path()).mkdir("Season 2"));
    auto inspectName=[&](QString filename){
        const auto p=shortNames.filePath(filename);
        return writeFile(p,filename.toUtf8())?oneMovie(p):QVariantMap();
    };
    CHECK(inspectName("[Sub] Virgin Punk - Clockwork Girl [1080p].mkv")["title"]=="Virgin Punk - Clockwork Girl");
    CHECK(inspectName("[VCB] BanG Dream! Ave Mujica prima aurora [1080p].mkv")["title"]=="BanG Dream! Ave Mujica prima aurora");
    CHECK(inspectName("[Sub] Suzume (2022).mkv")["title"]=="Suzume");
    CHECK(inspectName("[Sub][Suzume][1080p].mkv")["title"]=="Suzume");
    CHECK(inspectName("[Rec] 2 (2009) [1080p].mkv")["title"]=="[Rec] 2");
    CHECK(inspectName("[Rec] 3 (2012) [1080p].mkv")["title"]=="[Rec] 3");
    auto sequel=inspectName("The.Naked.Gun.33.mkv");
    CHECK(sequel["year"]=="1994"&&sequel["ep"].toString().isEmpty()&&sequel["numberedFilm"].toBool());
    CHECK(inspectName("The Naked Gun 2.mp4")["year"]=="1991");
    CHECK(inspectName("Season 2/The.Naked.Gun.33.mkv")["ep"]=="S02E33");
    CHECK(inspectName("The.Naked.Gun.33.S01E02.mkv")["ep"]=="S01E02");
    CHECK(inspectName("The.Naked.Gun.mp4")["year"].toString().isEmpty());
    qInfo()<<"PASS short sequel aliases, season folder, explicit episode, ambiguous year";
    qInfo()<<"PASS movie sequels, fractional titles, audio suffixes, same film in two versions";
    return 0;
}

// Tags, groups and site addresses around a film name go; brackets that belong to it stay.
static int releaseNameTest(){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=QFileInfo(home.path()).canonicalFilePath()+"/片库";
    struct Name {QString file,title,year,episode;};
    const QList<Name> names{
        {"【4K】流浪地球2.2023.mkv","流浪地球2","2023",""},
        {"【字幕组】 铃芽之旅 【1080p】.mkv","铃芽之旅","",""},
        {"【高清影视之家】流浪地球2[国语音轨].2023.2160p.WEB-DL.mkv","流浪地球2","2023",""},
        {"阳光电影www.ygdy8.com.让子弹飞.2010.BD.720p.国语中字.mkv","让子弹飞","2010",""},
        {"[阳光电影www.ygdy8.com]你好，李焕英.HD.1080p.国语中字.mkv","你好，李焕英","",""},
        {"[电影天堂www.dy2018.com]误杀BD国语中字.mkv","误杀","",""},
        {"[Sub]Suzume[1080p].mkv","Suzume","",""},
        {"[Sub] [Suzume] [1080p].mkv","Suzume","",""},
        {"[1080p][HEVC] Suzume.mkv","Suzume","",""},
        {"[2022] Suzume [1080p].mkv","Suzume","2022",""},
        {"流浪地球2【2023】【4K】.mkv","流浪地球2","2023",""},
        {"【4K】1917.2019.mkv","1917","2019",""},
        {"【4K】2012.mkv","2012","",""},
        {"【动漫国字幕组】★剧场版[名侦探柯南 黑铁的鱼影][1080P][简体][MP4].mp4","名侦探柯南 黑铁的鱼影","",""},
        {"【喵萌奶茶】★07月新番★[葬送的芙莉莲][01][1080p].mkv","葬送的芙莉莲","","S01E01"},
        {"【幻樱字幕组】【4月新番】【鬼灭之刃 柱训练篇】【01】【BIG5_MP4】.mp4","鬼灭之刃 柱训练篇","","S01E01"},
        // Part of the name.
        {"[REC] (2007).mkv","[REC]","2007",""},
        {"[Rec]².2009.1080p.mkv","[Rec]²","2009",""},
        {"[Rec] 4 Apocalypse (2014).mkv","[Rec] 4 Apocalypse","2014",""},
        {"【我推的孩子】 最终幕 2024 1080p.mkv","【我推的孩子】 最终幕","2024",""},
        {"[Sub] 【我推的孩子】 [01][1080p].mkv","我推的孩子","","S01E01"},
        {"【英雄】.2002.1080p.mkv","【英雄】","2002",""},
        {"【中国】机长.2019.1080p.mkv","【中国】机长","2019",""},
        {"《流浪地球2》.2023.1080p.mkv","《流浪地球2》","2023",""},
        {"【1080p】《流浪地球2》.2023.mkv","《流浪地球2》","2023",""},
        {"（500）日与夏天.2009.1080p.mkv","（500）日与夏天","2009",""},
        {"花（香港版）.2001.1080p.mkv","花（香港版）","2001",""},
        // Earlier fixes.
        {"白头神探2½.1991.1080p.mkv","白头神探2½","1991",""},
        {"【字幕组】白头神探33⅓.1994.mkv","白头神探33⅓","1994",""},
        {"The.Naked.Gun.2.1.2.The.Smell.of.Fear.1991.1080p.mkv","The Naked Gun 2 1 2 The Smell of Fear","1991",""},
        {"[VCB-Studio] Virgin Punk Clockwork Girl [Ma10p_1080p][x265_flac].mkv","Virgin Punk Clockwork Girl","",""},
        {"[VCB] BanG Dream! Ave Mujica prima aurora [1080p].mkv","BanG Dream! Ave Mujica prima aurora","",""},
        {"[Sub][BanG Dream! Ave Mujica][05][1080p].mkv","BanG Dream! Ave Mujica","","S01E05"},
        {"[北宇治字幕组] 剧场版 吹响吧！上低音号 誓言的终章 (2019) [1080p].mkv","剧场版 吹响吧！上低音号 誓言的终章","2019",""},
    };
    for(int i=0;i<names.size();++i){
        const auto folder=root+"/"+QString::number(i);
        CHECK(QDir().mkpath(folder)&&writeFile(folder+"/"+names[i].file,QByteArray(200+i,char(i))));
    }
    const auto cache=home.filePath("names.sqlite");
    auto stop=std::make_shared<std::atomic_bool>(false);
    auto compare=[&](const ScanResult &found){
        int good=0;
        for(const auto &v:found.rows){
            const auto r=v.toMap();
            const auto &want=names[QFileInfo(r["path"].toString()).dir().dirName().toInt()];
            if(r["title"]==want.title&&r["year"].toString()==want.year&&r["ep"].toString()==want.episode)++good;
            else qWarning()<<want.file<<r["title"].toString()<<r["year"].toString()<<r["ep"].toString();
        }
        return good==names.size();
    };
    const auto first=indexMovies(cache,{root},stop);
    CHECK(first.error.isEmpty()&&first.inspected==names.size()&&compare(first));
    QHash<QString,int> ids;
    for(const auto &v:first.rows)ids[v.toMap()["path"].toString()]=v.toMap()["ident"].toInt();
    // A cache of an earlier version: the names are read again from the file names. The
    // videos stay closed (the marks below would be gone) and the numbers stay the same.
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE","old-labels");db.setDatabaseName(cache);CHECK(db.open());
        QSqlQuery rows(db),write(db);CHECK(rows.exec("SELECT id,record FROM media"));
        QList<QPair<int,QJsonObject>> old;
        while(rows.next())old<<qMakePair(rows.value(0).toInt(),QJsonDocument::fromJson(rows.value(1).toByteArray()).object());
        for(auto &[id,record]:old){
            record["labelVersion"]=11;record["title"]="【";record["tracks"]="未重读";
            write.prepare("UPDATE media SET record=? WHERE id=?");
            write.addBindValue(QJsonDocument(record).toJson(QJsonDocument::Compact));write.addBindValue(id);CHECK(write.exec());
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("old-labels");
    const auto second=indexMovies(cache,{root},stop);
    CHECK(second.error.isEmpty()&&second.inspected==0&&second.reused==names.size()&&compare(second));
    for(const auto &v:second.rows){
        const auto r=v.toMap();
        CHECK(r["tracks"]=="未重读"&&ids.value(r["path"].toString())==r["ident"].toInt());
    }
    qInfo()<<"PASS release tags and site names, brackets that belong to a title, old labels without reading videos";
    return 0;
}

static int titleMetadataTest(){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=home.filePath("媒体库");
    for(QString name:{"第一组","第二组","第三组"})CHECK(QDir().mkpath(root+"/"+name));
    CHECK(writeFile(root+"/第一组/Blue.Port.S01E01.mkv","first"));
    CHECK(writeFile(root+"/第二组/海港来信.S01E02.mkv","second"));
    CHECK(writeFile(root+"/第三组/海港来信.S01E03.mkv","different"));
    CHECK(writeFile(root+"/第一组/tvshow.nfo",R"(<tvshow><title>蓝色海港</title><uniqueid type="tmdb">45</uniqueid></tvshow>)"));
    CHECK(writeFile(root+"/第二组/tvshow.nfo","<tvshow><title>海港来信</title><tmdbid>45</tmdbid></tvshow>"));
    CHECK(writeFile(root+"/第三组/tvshow.nfo","<tvshow><title>海港来信</title><tmdbid>46</tmdbid></tvshow>"));
    CHECK(writeFile(root+"/Summer.Post.S01E01.mkv","fourth"));
    CHECK(writeFile(root+"/夏日便笺.S01E02.mkv","fifth"));
    CHECK(writeFile(root+"/白色信封.S01E03.mkv","sixth"));
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("sort/default",root);prefs.setValue("roots",QStringList{root});prefs.sync();
    QJsonObject result{{"id",333},{"format","TV"},{"title",QJsonObject{{"romaji","Summer Post"}}},
                       {"synonyms",QJsonArray{"夏日便笺"}}};
    QVariantMap metadata;
    matchArtwork({result},"Summer Post",{},true,true,&metadata);
    CHECK(metadata["providerId"]=="anilist:333");
    result["id"]=444;
    auto other=result;other["id"]=555;
    QVariantMap uncertain;
    matchArtwork({result,other},"Summer Post",{},true,true,&uncertain);CHECK(uncertain.isEmpty());
    QSettings index(home.filePath("titles.ini"),QSettings::IniFormat);
    index.setValue("sample",metadata);index.sync();
    for(int pass=0;pass<2;++pass){
        Library desk(home.path(),home.filePath("no-worker"));
        QSignalSpy scanned(&desk,&Library::scanned);
        desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scanned.isEmpty();},5000));QTest::qWait(150);
        QMap<QString,int> groups;
        int fileId=0;
        for(const auto &v:desk.movies()){
            const auto r=v.toMap();++groups[r["groupId"].toString()];
            if(r["filename"]=="Summer.Post.S01E01.mkv")fileId=r["ident"].toInt();
        }
        CHECK(groups["series/@tmdb45"]==2&&groups["series/@tmdb46"]==1);
        CHECK(groups["series/@anilist333"]==(pass?3:2)&&fileId>0);
        if(!pass){
            QTimer click;
            QObject::connect(&click,&QTimer::timeout,[&]{
                if(auto m=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                    for(auto a:m->actions())if(a->text().contains("编辑作品别名")){
                        m->setActiveAction(a);QTest::keyClick(m,Qt::Key_Return);return;
                    }
                    m->close();return;
                }
                if(auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget())){
                    if(auto edit=d->findChild<QPlainTextEdit*>("titleAliases")){
                        edit->setPlainText("白色信封");d->accept();
                    }
                }
            });
            click.start(30);desk.action("item",fileId);click.stop();
            CHECK(QTest::qWaitFor([&]{return desk.titleRevision()>0;},2000));
        }
        desk.search("夏日便箋",false);CHECK(desk.movies().size()==3);
    }
    qInfo()<<"Provider metadata, NFO ID collisions, explicit aliases and restart passed";
    return 0;
}

// Keeping files after interrupting a recheck must survive a fresh load.
// A never-completed or explicitly incomplete download is not a movie.
static int retainedRecheckTest(){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=home.filePath("library");
    for(int id:{61,62,63}){
        const auto cfg=home.filePath("tasks/"+QString::number(id));
        const auto dir=root+"/.CineSync-Downloads/"+QString::number(id);
        CHECK(QDir().mkpath(dir)&&QDir().mkpath(cfg));
        CHECK(writeFile(dir+"/.cinesync-skip","[]"));
        CHECK(writeFile(dir+"/Film"+QString::number(id)+".mkv","sample"));
        if(id==63)CHECK(writeFile(dir+"/.cinesync-incomplete","1"));
        QJsonObject job{{"id",id},{"path",dir},{"staged",true},{"offline",true},
                        {"complete",false},{"pendingRecheck",id!=62}};
        CHECK(writeFile(cfg+"/removed.json",QJsonDocument(job).toJson()));
    }
#ifdef Q_OS_WIN
    // Match transfer.cpp: an ordinary scan of the parent must not pick up
    // the control files independently of the retained download records.
    const auto cache=(root+"/.CineSync-Downloads").toStdWString();
    CHECK(SetFileAttributesW(cache.c_str(),FILE_ATTRIBUTE_HIDDEN));
#endif
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("roots",QStringList{root});prefs.sync();
    Library desk(home.path(),home.filePath("no-worker"));
    QSignalSpy scans(&desk,&Library::scanned);
    desk.action("scan");CHECK(scans.wait(8000));
    CHECK(desk.jobs().isEmpty()&&desk.movies().size()==1);
    CHECK(desk.movies().first().toMap()["path"]==root+"/.CineSync-Downloads/61/Film61.mkv");
    return 0;
}
static int residualCacheTest(bool recycle=false){
    QTemporaryDir home;CHECK(home.isValid());
    const auto root=home.filePath("影视"),cache=root+"/.CineSync-Downloads",dir=cache+"/模拟任务";
    const auto retired=cache+"/已移除",archive=cache+"/保留原件";
    const auto missing=dir+"/E09.mkv",live=dir+"/E10.mkv",target=root+"/E09.mkv";
    const auto cfg=home.filePath("tasks/51");
    for(auto path:{dir,retired,archive,cfg,home.filePath("tasks/52"),home.filePath("tasks/53")})CHECK(QDir().mkpath(path));
    for(auto path:{dir,retired,archive})CHECK(writeFile(path+"/.cinesync-skip","[]"));
    CHECK(writeFile(archive+"/unknown.mkv","keep"));
    CHECK(writeFile(dir+"/.cinesync-owner","temporary"));
    CHECK(writeFile(missing,"nine")&&writeFile(live,"ten")&&writeFile(root+"/E10.mkv","ten"));
    CHECK(writeFile(dir+"/unrelated.ass","keep"));
    QJsonObject job{{"id",51},{"path",dir},{"root",root},{"staged",true},{"complete",true},{"organized",true},
                    {"owner","temporary"},{"name","测试"},{"videoPaths",QJsonObject{{missing,target},{live,root+"/E10.mkv"}}}};
    CHECK(writeFile(cfg+"/job.json",QJsonDocument(job).toJson()));
    CHECK(writeFile(cfg+"/payload.json",R"([[0,"E09.mkv",4],[1,"E10.mkv",3]])"));
    for(int id:{52,53}){
        QJsonObject j{{"id",id},{"path",id==52?retired:archive},{"staged",true},{"complete",true}};
        CHECK(writeFile(home.filePath("tasks/"+QString::number(id)+"/removed.json"),QJsonDocument(j).toJson()));
    }
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("sort/default",root);prefs.setValue("roots",QStringList{root});prefs.sync();
    Library desk(home.path(),home.filePath("no-worker"));
    QSignalSpy scanned(&desk,&Library::scanned);
    desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scanned.isEmpty();},6000));
    auto plan=[&](int step){
        QTimer click;int previews=0,confirmations=0,warnings=0;
        bool good=true;
        QObject::connect(&click,&QTimer::timeout,[&]{
            auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
            if(auto msg=qobject_cast<QMessageBox*>(d)){
                if(msg->windowTitle()=="计划已变化"){++warnings;msg->accept();return;}
                ++confirmations;
                if(step==1){msg->reject();return;}
                if(step==2)good&=writeFile(target,"restored");
                for(auto b:msg->buttons())if(msg->buttonRole(b)==QMessageBox::DestructiveRole){b->click();return;}
                msg->reject();return;
            }
            auto tree=d->findChild<QTreeWidget*>();if(!tree)return;
            ++previews;
            int enabled=0;
            for(int i=0;i<tree->topLevelItemCount();++i){
                auto item=tree->topLevelItem(i);
                if(!(item->flags()&Qt::ItemIsUserCheckable))continue;
                ++enabled;
                good&=item->checkState(0)==Qt::Unchecked;
                good&=item->text(0)=="已移除"||item->text(0)=="E09.mkv";
                item->setCheckState(0,Qt::Checked);
            }
            if(enabled!=2)for(int i=0;i<tree->topLevelItemCount();++i)qInfo()<<tree->topLevelItem(i)->text(0)<<tree->topLevelItem(i)->text(1);
            good&=enabled==2;
            if(!step||!good){d->reject();return;}
            auto buttons=d->findChild<QDialogButtonBox*>();
            for(auto b:buttons->buttons())if(buttons->buttonRole(b)==(recycle?QDialogButtonBox::ActionRole:QDialogButtonBox::DestructiveRole)){b->click();return;}
            d->reject();
        });
        click.start(25);desk.action("bt-cache",0);click.stop();
        return good&&previews==1&&confirmations==(step?1:0)&&warnings==(step==2?1:0);
    };
    CHECK(plan(0)&&plan(1)&&QFileInfo::exists(missing)&&QFileInfo::exists(retired));
    CHECK(plan(2)&&QFileInfo::exists(missing)&&QFileInfo::exists(retired));
    CHECK(QFile::rename(target,root+"/separate-copy.mkv"));
    scanned.clear();CHECK(plan(3));
    CHECK(QTest::qWaitFor([&]{return !scanned.isEmpty();},6000));
    CHECK(!QFileInfo::exists(missing)&&!QFileInfo::exists(retired));
    CHECK(download::readFile(live)=="ten"&&download::readFile(archive+"/unknown.mkv")=="keep");
    CHECK(download::readFile(dir+"/unrelated.ass")=="keep"&&download::readFile(root+"/separate-copy.mkv")=="restored");
    CHECK(desk.jobs().size()==1&&desk.jobs().first().toMap()["partial"].toBool());
    qInfo()<<"Cache inspection, opt-in only, cancel, restored target veto, retained files, history and marker cleanup passed";
    return 0;
}

#include "search_cases.h"
#include "download_safety.h"
#include "film_art_cases.h"
#include "public_art.h"
#include "identity_cases.h"
#include "extras_cases.h"
#include "tracker_cases.h"
#include "diary_cases.h"
static int caseTitleTest(){
    QQmlEngine engine;
    TestShell shell(nullptr);shell.colors["ink"]="#07192e";
    engine.rootContext()->setContextProperty("desk",&shell);
    engine.rootContext()->setContextProperty("screening",QVariantMap{{"info",QVariantMap{}}});
    QQmlComponent component(&engine,QUrl("qrc:/addons/library/home/LibraryCard.qml"));
    if(component.isError())qWarning()<<component.errors();
    CHECK(component.isReady());
    QQuickWindow win;win.setColor(QColor("#161a22"));win.resize(440,260);
    const auto name=QStringLiteral("风过赤砂");
    const auto sample=[&](const QString &title,const QString &url){
        return QVariantMap{{"homeRows",QVariantList{QVariantMap{{"ident",2},{"homeTitle",title},{"title","Other"},{"poster",url}}}}};
    };
    std::unique_ptr<QObject> card(component.createWithInitialProperties({{"provider",sample(name,{})},{"simple",false},{"awake",false}}));
    auto item=qobject_cast<QQuickItem*>(card.get());CHECK(item);
    item->setParentItem(win.contentItem());item->setSize(win.size());win.show();QTest::qWait(220);
    std::function<QQuickItem*(QQuickItem*)> label=[&](QQuickItem *node)->QQuickItem*{
        if(node->isVisible()&&node->objectName()=="homeCaseTitle")return node;
        for(auto child:node->childItems())if(auto found=label(child))return found;
        return nullptr;
    };
    auto text=label(item);CHECK(text&&text->property("text")==name);
    if(qEnvironmentVariableIsSet("CINESYNC_CASE_IMAGE"))CHECK(win.grabWindow().save(qEnvironmentVariable("CINESYNC_CASE_IMAGE")));
    item->setWidth(276);item->setProperty("provider",sample(name.repeated(8),{}));QTest::qWait(80);
    CHECK(label(item)&&label(item)->property("paintedHeight").toReal()<=label(item)->height()+1);
    QTemporaryDir temp;CHECK(temp.isValid());
    auto png=temp.filePath("custom.png");QImage local(100,150,QImage::Format_RGB32);local.fill(Qt::green);CHECK(local.save(png));
    item->setProperty("provider",sample(name,QUrl::fromLocalFile(png).toString()));
    CHECK(QTest::qWaitFor([&]{return !label(item);},1500));
    item->setProperty("provider",QVariantMap{{"homeRows",QVariantList{}}});QTest::qWait(60);
    CHECK(!label(item));
    return 0;
}
static int inventoryTest(){
    QTemporaryDir dir;CHECK(dir.isValid());
    const QString root=dir.filePath("drive"),db=dir.filePath("db.sqlite");
    CHECK(QDir().mkpath(root));
    const auto first=root+"/Film 1.mp4",second=root+"/Film 2.mp4";
    CHECK(writeFile(first,"one")&&writeFile(second,"two"));
    auto stop=std::make_shared<std::atomic_bool>(false);
    auto progress=std::make_shared<std::atomic_int>(0);
    auto initial=scanProgress(db,{root},stop,{},{},{},progress);
    CHECK(initial.error.isEmpty()&&initial.rows.size()==2&&progress->load()==2);
    CHECK(initial.nonVideoRoots.isEmpty());
    const auto docs=dir.filePath("text");
    CHECK(QDir().mkpath(docs)&&writeFile(docs+"/info.txt","example"));
    const auto textDb=dir.filePath("text.db");
    CHECK(indexMovies(textDb,{docs},stop).nonVideoRoots.contains(docs));
    CHECK(writeFile(docs+"/.cinesync-incomplete","pending"));
    CHECK(indexMovies(textDb,{docs},stop).nonVideoRoots.isEmpty());
    QJSEngine js;
    QFile script(":/Series.js");CHECK(script.open(QIODevice::ReadOnly));
    const auto mixed=js.evaluate(QString::fromUtf8(script.readAll())+R"JS(
        ;(function(){
            var local={groupId:"m/film",ident:7,_revision:1,title:"Local",filename:"Local.mkv"},
                web={groupId:"web/2",ident:-2,web:true,title:"Online",filename:"",displayTitle:"Online"},
                cache=new Map(),rows=[local,web],first=refresh(rows,[],cache);
            web.displayTitle="Updated";
            var second=refresh(rows,[],cache);
            return first.length===2&&second.length===2&&first[0]===second[0]&&second[1].title==="Updated";
        })()
    )JS");
    CHECK(!mixed.isError()&&mixed.toBool());
    CHECK(QFile::remove(second));
    auto next=indexMovies(db,{root},stop);
    CHECK(next.rows.size()==1&&next.reused==1);
    const auto id=next.rows.first().toMap()["ident"];
    CHECK(QDir().rename(root,root+"-offline"));
    auto offline=indexMovies(db,{root},stop);
    CHECK(offline.rows.size()==1&&offline.rows.first().toMap()["offline"].toBool());
    CHECK(offline.rows.first().toMap()["ident"]==id&&offline.offline.contains(root));
    CHECK(QDir().rename(root+"-offline",root));
    auto restored=indexMovies(db,{root},stop);
    CHECK(restored.rows.size()==1&&!restored.rows.first().toMap()["offline"].toBool()&&restored.reused==1);
    CHECK(QFile::remove(first));
    CHECK(indexMovies(db,{root},stop).rows.isEmpty());
    CHECK(QDir().rename(root,root+"-offline")&&indexMovies(db,{root},stop).rows.isEmpty());
    return 0;
}
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if(app.arguments().contains("--case-title")){
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
        return caseTitleTest();
    }
    if(app.arguments().contains("--inventory"))return inventoryTest();
    const bool online = app.arguments().contains("--online-search");
#ifdef Q_OS_WIN
    if(app.arguments().contains("--public-art")||app.arguments().contains("--film-art")||app.arguments().contains("--films")||app.arguments().contains("--history-preview")||app.arguments().contains("--queue")||app.arguments().contains("--tracking")){
        for(const auto &face:{"msyh.ttc","msyhbd.ttc","segoeui.ttf"}){
            auto file=qEnvironmentVariable("WINDIR")+"/Fonts/"+face;
            if(QFileInfo::exists(file))QFontDatabase::addApplicationFont(file);
        }
    }
#endif
    app.setProperty("offlineArtwork", !online);
    if(app.arguments().contains("--public-art"))return publicArtTest();
    if(app.arguments().contains("--film-art"))return artworkCases();
    if(app.arguments().contains("--identity"))return identityCases();
    if(app.arguments().contains("--extras"))return extrasCases();
    if(app.arguments().contains("--tracking"))return trackingCases();
    if(app.arguments().contains("--diary"))return diaryCases();
    if(app.arguments().contains("--metadata"))return releaseNameTest()||titleMetadataTest();
    if(app.arguments().contains("--residual")){
        CHECK(retainedRecheckTest()==0);
        return residualCacheTest();
    }
    if(app.arguments().contains("--migration"))return migrationTest();
    if(app.arguments().contains("--duplicates"))return duplicateTest();
    if(argc==3&&app.arguments().at(1)=="--magnet")return magnetLoopback(app.arguments().last());
    if(argc==3&&app.arguments().at(1)=="--queue")return queueTest(app.arguments().last());
    if(argc==3&&app.arguments().at(1)=="--transfer-throughput")return queueHandoffTest(app.arguments().last(),true);
    if(argc==3&&app.arguments().at(1)=="--transfer-safety"){
        CHECK(attachmentRaceTest()==0);
        CHECK(redistributionTest()==0);
        return queueHandoffTest(app.arguments().last());
    }
    if(argc==3&&app.arguments().at(1)=="--removal"){
        CHECK(residualCacheTest(true)==0);
        CHECK(verifiedDownload(app.arguments().last(),"trash")==0);
        return removal(app.arguments().last());
    }
    if(argc==3&&app.arguments().at(1)=="--cache"){
        for(QString mode:{"link","copy","seed","replaced"})CHECK(verifiedDownload(app.arguments().last(),mode)==0);
        return 0;
    }
    if (argc == 3 && app.arguments().at(1) == "--worker")
        return verifiedDownload(app.arguments().last());
    QTemporaryDir home;
    CHECK(home.isValid());
    for (int id : {17, 18}) {
        const auto dir = home.filePath(QString("tasks/%1").arg(id));
        CHECK(QDir().mkpath(dir));
        QFile file(dir + "/job.json");
        CHECK(file.open(QFile::WriteOnly));
        QJsonObject job{{"id", id}, {"name", QString::number(id)}, {"complete", id==18}, {"size", 100}, {"path", home.path()}};
        CHECK(file.write(QJsonDocument(job).toJson()) > 0);
    }
    const auto root = home.filePath("媒体库");
    CHECK(QDir().mkpath(root));
    QSettings prefs(home.filePath("native.ini"), QSettings::IniFormat);
    prefs.setValue("sort/default",root);
    prefs.setValue("roots",QStringList{root});
    if(app.arguments().contains("--public-movie"))prefs.setValue("search/disabled",QStringList{"蜜柑计划","动漫花园","Nyaa","ACG.RIP"});
    prefs.sync();
    Library desk(home.path(), home.filePath("no-worker"));
    CHECK(desk.jobs().size() == 2);
    TestShell shell(&desk);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("desk",&shell);
    engine.load(QUrl("qrc:/test.qml"));
    CHECK(!engine.rootObjects().isEmpty());
    auto win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    CHECK(win);
    win->setProperty("mode", 0);
    win->show();
    auto library = win->findChild<QQuickItem *>("library");
    CHECK(library);
    if(app.arguments().contains("--detail"))return detailTest(desk,win,library,root);
    if(app.arguments().contains("--films"))return filmSeriesTest(desk,win,library,root);
    if(app.arguments().contains("--movie-search"))return movieSearchTest(desk,library,root);
    if(app.arguments().contains("--public-movie"))return publicMovie(desk,library,app.arguments().value(2,"茶馆1982"));
    if(app.arguments().contains("--hover"))return titleHoverTest(win,library);
    if(app.arguments().contains("--titles"))return titleTest(desk,library,root);
    if (online) return searchArt(desk, library, home.path(), true);
    library->setProperty("downloading", true);
    QTest::qWait(250);
    auto bar = win->findChild<QQuickItem *>("downloadBar");
    CHECK(bar);
    auto pane = bar->parentItem();
    while (pane && !pane->property("downloads").toBool()) pane = pane->parentItem();
    CHECK(pane);
    auto grid = bar->property("view").value<QQuickItem *>();
    CHECK(grid && grid->isVisible());
    auto rows = desk.jobs();
    CHECK(pane->property("completedCount").toInt()==1&&pane->property("activeCount").toInt()==1);
    if(argc==3&&app.arguments().at(1)=="--history-preview"){
        QVariantList samples;
        for(int i=0;i<3;++i){
            auto r=rows.last().toMap();
            r["title"]=QStringList{"[Test] GNOSIA [09][1080p HEVC][CHS&CHT].mkv",
                                    "[Test] 星海漫游 [01-12][1080p][CHS]",
                                    "[Test] 脑洞学生会 [09][1080p HEVC][CHS&CHT].mkv"}.at(i);
            r["detail"]=QStringList{"","部分文件已删除（1/12）","本地文件已删除"}.at(i);
            r["deleted"]=i==2;r["partial"]=i==1;r["ident"]=20+i;
            r["sub"]=QStringList{"2026-12-17 16:22    932.46 MiB","2026-12-17 16:18    5.60 GiB","2026-12-17 16:09    482.23 MiB"}.at(i);
            samples<<r;
        }
        pane->setProperty("rows",samples);pane->setProperty("completedTab",true);
        QTest::qWait(400);
        auto shot=win->grabWindow();
        CHECK(!shot.isNull()&&shot.save(app.arguments().last()));return 0;
    }
    for(const auto &tab:{"completedDownloads","activeDownloads"}){
        // The group switch builds its segments with a Repeater, so walk the item tree.
        QQuickItem *group=nullptr;
        for(QList<QQuickItem*> stack{pane};!stack.isEmpty()&&!group;){
            auto v=stack.takeLast();if(v->objectName()==tab)group=v;else stack+=v->childItems();
        }
        CHECK(group&&group->isVisible());
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,group->mapToScene({10,10}).toPoint());
        QTest::qWait(80);
        auto current=grid->property("currentItem").value<QQuickItem *>();
        CHECK(current&&grid->property("count").toInt()==1);
        CHECK(current->property("row").toMap()["ident"].toInt()==(QString(tab)=="completedDownloads"?18:17));
    }
    for (auto button : {Qt::LeftButton, Qt::RightButton}) {
        QPointer<QQuickItem> tile = grid->property("currentItem").value<QQuickItem *>();
        CHECK(tile);
        QSignalSpy actions(pane, SIGNAL(action(QString,int)));
        CHECK(actions.isValid());
        bool refreshed = false, stable = false, removed = false;
        QTimer progress;
        QObject::connect(&progress, &QTimer::timeout, [&] {
            auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu) return;
            progress.stop();
            auto row = rows.first().toMap();
            row["fraction"] = button == Qt::LeftButton ? .45 : .85;
            rows.first() = row;
            // Keep the menu open through a frame after a progress report and a list reset.
            // Qt defers deleting delegates, so closing the menu immediately hides the bug.
            pane->setProperty("rows", rows);
            QTimer::singleShot(100, menu, [&, menu] {
                stable = tile && tile == grid->property("currentItem").value<QQuickItem *>()
                      && tile->property("row").toMap().value("fraction") == rows.first().toMap().value("fraction");
                pane->setProperty("rows", QVariantList{});
                QTimer::singleShot(100, menu, [&, menu] {
                    removed = tile.isNull();
                    refreshed = true;
                    if(button==Qt::RightButton)for(auto a:menu->actions())if(a->text()=="移除任务，保留文件"){
                        menu->setActiveAction(a);QTest::keyClick(menu,Qt::Key_Return);return;
                    }
                    menu->close();
                });
            });
        });
        progress.start(25);
        QTest::mouseClick(win, button, Qt::NoModifier, tile->mapToScene({80, 40}).toPoint());
        CHECK(QTest::qWaitFor([&]{return refreshed;}, 2000));
        CHECK(stable);
        CHECK(removed);
        CHECK(actions.size() == 1 && actions.first().at(1).toInt() == 17);
        pane->setProperty("rows", rows);
        QTest::qWait(60);
    }
    CHECK(desk.jobs().size() == 1 && desk.jobs().first().toMap().value("ident").toInt() == 18);
    CHECK(QFile::exists(home.filePath("tasks/17/removed.json")));
    CHECK(searchArt(desk, library, home.path(), false) == 0);
    library->setProperty("online",false);
    QVariantList versions;
    for(int i:{1,9,10}){
        QString ep=i==1?"S01E01":"S01E09";
        versions<<QVariantMap{{"ident",i},{"filename","Test."+ep+".mkv"},{"folder","Season 01"},
                             {"title","Test"},{"ep",ep},{"groupId","series/test"},{"seriesName","Test"}};
    }
    library->setProperty("rows",versions);library->setProperty("chosen","series/test");library->setProperty("fileId",9);
    CHECK(library->property("selectedId").toInt()==9);
    library->setProperty("managedEpisode","S01E09");versions.removeAt(1);library->setProperty("rows",versions);
    CHECK(library->property("selectedId").toInt()==10);

    // Simulate late DHT readiness without a clock delay or a public lookup.
    using std::chrono::seconds;
    Discovery cold;
    CHECK(cold.poll(seconds(4),0,0)==Discovery::None);
    CHECK(cold.poll(seconds(7),8,0)==Discovery::Dht);
    CHECK(cold.poll(seconds(8),12,0)==Discovery::None);
    CHECK(cold.poll(seconds(30),12,0)==Discovery::All);
    CHECK(cold.poll(seconds(74),12,0)==Discovery::None);
    CHECK(cold.poll(seconds(75),12,0)==Discovery::All);
    CHECK(cold.poll(seconds(254),12,0)==Discovery::None);
    CHECK(cold.poll(seconds(255),12,0)==Discovery::All);
    Discovery slow;
    CHECK(slow.poll(seconds(30),0,0)==Discovery::All);
    CHECK(slow.poll(seconds(48),3,0)==Discovery::Dht);
    Discovery connected;
    CHECK(connected.poll(seconds(5),1,1)==Discovery::None);
    CHECK(connected.poll(seconds(30),1,1)==Discovery::All);

    // No real worker or network. Base32 and hex for the same hash must share
    // one task, while distinct content with the same name must stay separate.
    const QStringList digests{"0123456789012345678901234567890123456789","AERUKZ4JAERUKZ4JAERUKZ4JAERUKZ4J","1123456789012345678901234567890123456789"};
    CHECK(download::identity(digests[0])==download::identity(digests[1]));
    CHECK(download::identity(QString(32,'A')).isEmpty());
    CHECK(download::magnet("magnet:?xt=urn:btih:"+digests[1]+"&tr=udp%3A%2F%2Fexample.org%3A80").contains("&tr="));
    int warnings=0;
    for(int n=0;n<digests.size();++n){
        QTimer accept;
        QObject::connect(&accept,&QTimer::timeout,[&]{
            if(auto input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget())){
                input->setTextValue("magnet:?xt=urn:btih:"+digests[n]+"&dn=GNOSIA");input->accept();
            }else if(auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                if(box->objectName()=="versionConflict"){
                    ++warnings;
                    for(auto button:box->buttons())if(box->buttonRole(button)==QMessageBox::AcceptRole){button->click();return;}
                }
                box->reject();
            }
        });
        accept.start(20);desk.action("bt-magnet");
        CHECK(desk.jobs().size()==(n<2?2:3));
    }
    CHECK(warnings==1);
    const auto staged = root + "/.CineSync-Downloads/GNOSIA";
    CHECK(QFileInfo::exists(staged + "/.cinesync-incomplete"));
    CHECK(QFileInfo::exists(staged + " (2)/.cinesync-incomplete"));
    desk.search("古諾西亞",true);CHECK(desk.jobs().size()==2);
    CHECK(QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
    return 0;
}
