#include "extras.h"
#include <QSqlDatabase>
#include <QSqlQuery>
// Non-feature videos: names alone, then linking within a scanned library.
static int extrasCases(){
    const QStringList content{
        "Movies/Inception (2010)/Inception.2010.1080p.BluRay.x264.mkv","Movies/The Interview (2014)/The.Interview.2014.1080p.mkv",
        "Movies/Interview.with.the.Vampire.1994.mkv","Movies/予告犯 (2015)/予告犯.2015.1080p.mkv","TV/Trailer Park Boys/Trailer.Park.Boys.S01E01.mkv",
        "TV/Extras/Season 1/Extras.S01E01.mkv","Movies/The.Making.of.a.Lady.2012.mkv","Anime/[VCB-Studio] Title [01][Ma10p_1080p][x265_flac].mkv",
        "Anime/SPs/[VCB-Studio] Title [SP01][Ma10p_1080p][x265_flac].mkv","电影/流浪地球2.2023.导演剪辑版.2160p.mkv","电影/满江红.2023.未删减版.mkv",
        "Movies/Free.Samples.2012.1080p.mkv","Movies/The.Menu.2022.2160p.mkv","Movies/The Menu.mkv","Movies/Menus-Plaisirs.Les.Troisgros.2023.mkv",
        "Movies/Promising.Young.Woman.2020.mkv","Movies/Clean.2004.mkv","Movies/Deleted.2020.mkv","Movies/Short.Term.12.2013.mkv",
        "Movies/The.Other.Guys.2010.mkv","Other/Some Movie (2015)/Some.Movie.2015.mkv","Movies/Inception.2010.1080p.BluRay.x264-OTHER.mkv",
        "Movies/Rocky.IV.1985.mkv","Movies/Rocky IV.mkv","TV/The.Office.S02E01.The.Dundies.mkv","TV/Show.S01E05.Trailer.Trash.mkv",
        "Anime/[SubsPlease] Title - 05 (1080p).mkv","Anime/[SubsPlease] Title - 07 - The Interview (1080p).mkv",
        "电影/幕后玩家.2018.mkv","电影/预告犯.2015.mkv","电影/死亡预告.mkv","电影/访谈录.2021.mkv","综艺/某综艺.春节特辑.mp4","电影/复活节彩蛋.mkv",
        "Movies/Behind.the.Candelabra.2013.mkv","Movies/Making.Waves.2019.mkv","Movies/Interview.2007.mkv","Movies/Extras/字幕.ass",
        // Generic Plex folders need their work, so the name alone says nothing.
        "Movies/Inception (2010)/Scenes/Hallway Fight.mkv","Movies/Inception (2010)/Other/Gallery.mkv"};
    for(const auto &path:content)if(!extraVideoKind(path).isEmpty()){qCritical()<<"Content taken as an extra"<<path<<extraVideoKind(path);return 1;}
    const QList<QPair<QString,QString>> extras{
        {"Movies/Inception.2010.1080p.BluRay.x264-SPARKS/Sample/sparks-inception-1080p-sample.mkv","样片"},
        {"Movies/Inception.2010.1080p.BluRay.x264-SPARKS/inception.2010.1080p.bluray.x264-sparks.sample.mkv","样片"},
        {"Movies/Inception (2010)/Inception (2010)-trailer.mkv","预告片"},{"Movies/Inception (2010)/Inception (2010)-behindthescenes.mkv","花絮"},
        {"Movies/Inception (2010)/Inception (2010)-deleted.mkv","删减片段"},{"Movies/Inception (2010)/Inception (2010)-scene.mkv","片段"},
        {"Movies/Inception (2010)/Inception (2010)-short.mkv","短片"},{"Movies/Inception (2010)/Inception (2010)-other.mkv","花絮"},
        {"Movies/Inception (2010)/Special Features/Dreams.mkv","花絮"},{"Movies/Inception (2010)/Deleted Scenes/Alternate Opening.mkv","删减片段"},
        {"Movies/Inception.2010.MakingOf.mkv","花絮"},{"Movies/Inception.2010.Gag.Reel.mkv","花絮"},{"Movies/Inception.2010.Bloopers.mkv","花絮"},
        {"Movies/Inception.2010.TV.Spot.mkv","宣传片"},{"Movies/Inception.2010.Promo.mkv","宣传片"},{"Movies/Inception.2010.Alternate.Ending.mkv","删减片段"},
        {"Movies/Inception.2010.Trailer.2.mp4","预告片"},{"Movies/The.Interview.2014.Trailer.mkv","预告片"},
        {"Anime/SPs/[VCB-Studio] Title [Menu01][Ma10p_1080p][x265_flac].mkv","菜单"},{"Anime/SPs/[VCB-Studio] Title [NCOP01][Ma10p_1080p][x265_flac].mkv","NCOP"},
        {"Anime/SPs/[VCB-Studio] Title [Preview01][Ma10p_1080p][x265_flac].mkv","预告片"},{"Anime/SPs/[VCB-Studio] Title [IV01][Ma10p_1080p][x265_flac].mkv","访谈"},
        {"Anime/SPs/[VCB-Studio] Title [NCED_EP12][Ma10p_1080p][x265_flac].mkv","NCED"},{"Anime/Title - Creditless Opening [1080p].mkv","NCOP"},
        {"Anime/Title - Clean ED [1080p].mkv","NCED"},{"Anime/Title - Textless OP [1080p].mkv","NCOP"},{"Anime/Title ノンクレジットOP.mkv","NCOP"},
        {"Anime/Title 次回予告 第1話.mkv","预告片"},
        {"电影/流浪地球2.2023.幕后特辑.mp4","花絮"},{"电影/流浪地球2.2023.终极预告.mp4","预告片"},{"电影/流浪地球2.2023.定档预告.mp4","预告片"},
        {"电影/流浪地球2.2023.片花.mp4","预告片"},{"电影/流浪地球2.2023.幕后.mp4","花絮"},{"电影/流浪地球2.2023.主题曲MV.mp4","MV"},
        {"电影/流浪地球2.2023.首映礼.mp4","活动"},{"电影/流浪地球2/特辑/工业化.mp4","花絮"},{"电影/流浪地球2终极预告.mp4","预告片"},
        {"电影/流浪地球2.终极预告.2023.mp4","预告片"},{"电影/【花絮】流浪地球2.mp4","花絮"},{"电影/流浪地球2幕后花絮.mp4","花絮"},{"电影/流浪地球2.彩蛋.mp4","彩蛋"},
        {"映画/Title 特報.mp4","预告片"},{"映画/Title 本予告.mp4","预告片"},{"映画/Title 番宣CM.mp4","宣传片"},{"映画/Title 舞台挨拶.mp4","活动"},
        {"영화/Title 예고편.mp4","预告片"},{"영화/Title 메이킹.mp4","花絮"}};
    for(const auto &[path,kind]:extras)if(extraVideoKind(path)!=kind){qCritical()<<"Extra not recognised"<<path<<extraVideoKind(path)<<kind;return 1;}

    auto stop=std::make_shared<std::atomic_bool>(false);
    QTemporaryDir profile;CHECK(profile.isValid());
    const auto root=profile.filePath("Media"),db=profile.filePath("catalog.sqlite");
    const QStringList files{
        "Films/Inception (2010)/Inception (2010).mkv","Films/Inception (2010)/Scenes/Hallway Fight.mkv",
        "Films/Inception (2010)/Inception (2010)-behindthescenes.mkv",
        "Films/Inception.2010.1080p.BluRay.x264-SPARKS/inception.2010.1080p.bluray.x264-sparks.mkv",
        "Films/Inception.2010.1080p.BluRay.x264-SPARKS/Sample/sparks-inception-1080p-sample.mkv",
        "Trailers/Inception.2010.Trailer.mkv","Trailers/Unknown.Film.2019.Trailer.mkv",
        "Downloads/Lonely.Film.2015.mkv","Downloads/Other/Some Movie.mkv",
        "Films/Dune (2021)/Dune.2021.2160p.mkv","Films/Dune (2021)/Dune.2021.1080p.mkv",
        "Films/Dune (2021)/Dune.2021.Vision.mkv","Films/Dune (2021)/Dune.2021.CD2.mkv"};
    for(const auto &name:files){
        CHECK(QDir().mkpath(QFileInfo(root+"/"+name).absolutePath()));
        CHECK(writeFile(root+"/"+name,name.toUtf8()));
    }
    CHECK(indexMovies(db,{root},stop).rows.size()==files.size());
    // The test media have no streams. Give the cached records durations.
    {
        const QMap<QString,int> seconds{{"Dune.2021.2160p.mkv",9300},{"Dune.2021.1080p.mkv",9290},{"Dune.2021.Vision.mkv",300},{"Dune.2021.CD2.mkv",600}};
        auto conn=QSqlDatabase::addDatabase("QSQLITE","extras-durations");
        conn.setDatabaseName(db);CHECK(conn.open());
        QMap<QString,QByteArray> updates;
        {
            QSqlQuery q(conn);CHECK(q.exec("SELECT path,record FROM media"));
            while(q.next()){
                const auto name=QFileInfo(q.value(0).toString()).fileName();
                if(!seconds.contains(name))continue;
                auto record=QJsonDocument::fromJson(q.value(1).toByteArray()).object();
                record["duration"]=seconds[name];
                updates[q.value(0).toString()]=QJsonDocument(record).toJson(QJsonDocument::Compact);
            }
        }
        for(auto it=updates.cbegin();it!=updates.cend();++it){
            QSqlQuery u(conn);u.prepare("UPDATE media SET record=? WHERE path=?");
            u.addBindValue(it.value());u.addBindValue(it.key());CHECK(u.exec());
        }
        CHECK(updates.size()==seconds.size());
        conn.close();
    }
    QSqlDatabase::removeDatabase("extras-durations");
    QSettings settings(profile.filePath("native.ini"),QSettings::IniFormat);
    settings.setValue("roots",QStringList{root});settings.sync();
    Library desk(profile.path(),profile.filePath("missing"));
    QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");
    CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},6000));
    const auto base=QDir(QFileInfo(root).canonicalFilePath());
    auto rows=[&]{
        QMap<QString,QVariantMap> out;
        for(const auto &v:desk.movies()){const auto r=v.toMap();out[base.relativeFilePath(r["path"].toString())]=r;}
        return out;
    };
    auto r=rows();
    CHECK(r.size()==files.size());
    const auto inception=r["Films/Inception (2010)/Inception (2010).mkv"]["groupId"].toString();
    CHECK(inception=="film/inception/2010"&&!r["Films/Inception (2010)/Inception (2010).mkv"].contains("extraKind"));
    auto extraOf=[&](const QString &path,const QString &kind,const QString &group){
        const auto row=r.value(path);
        return row["extraKind"]==kind&&row["groupId"]==group&&!row["extraOrphan"].toBool();
    };
    CHECK(extraOf("Films/Inception (2010)/Scenes/Hallway Fight.mkv","片段",inception));
    CHECK(extraOf("Films/Inception (2010)/Inception (2010)-behindthescenes.mkv","花絮",inception));
    CHECK(extraOf("Films/Inception.2010.1080p.BluRay.x264-SPARKS/Sample/sparks-inception-1080p-sample.mkv","样片",inception));
    // Elsewhere only the exact work key links an extra.
    CHECK(extraOf("Trailers/Inception.2010.Trailer.mkv","预告片",inception));
    const auto sparks=r["Films/Inception.2010.1080p.BluRay.x264-SPARKS/inception.2010.1080p.bluray.x264-sparks.mkv"];
    CHECK(sparks["groupId"]==inception&&!sparks.contains("extraKind"));
    const auto unknown=r["Trailers/Unknown.Film.2019.Trailer.mkv"];
    CHECK(unknown["extraKind"]=="预告片"&&unknown["extraOrphan"].toBool()&&unknown["groupId"]!=inception);
    // A generic folder outside a work folder is just a folder.
    CHECK(!r["Downloads/Other/Some Movie.mkv"].contains("extraKind")&&!r["Downloads/Lonely.Film.2015.mkv"].contains("extraKind"));
    // Far shorter than the other versions: listed with the extras of Dune.
    const auto dune=r["Films/Dune (2021)/Dune.2021.2160p.mkv"]["groupId"].toString();
    CHECK(!dune.isEmpty()&&r["Films/Dune (2021)/Dune.2021.1080p.mkv"]["groupId"]==dune);
    CHECK(extraOf("Films/Dune (2021)/Dune.2021.Vision.mkv","疑似附加",dune));
    CHECK(!r["Films/Dune (2021)/Dune.2021.CD2.mkv"].contains("extraKind")&&r["Films/Dune (2021)/Dune.2021.CD2.mkv"]["groupId"]==dune);
    for(const auto &path:{"Films/Dune (2021)/Dune.2021.2160p.mkv","Films/Dune (2021)/Dune.2021.1080p.mkv"})CHECK(!r[path].contains("extraKind"));

    // The item menu overrides either way and survives a rescan.
    auto toggle=[&](const QString &path){
        bool clicked=false;
        QTimer t;
        QObject::connect(&t,&QTimer::timeout,[&]{
            auto m=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m)return;
            for(auto a:m->actions())if(a->objectName()=="extraToggle"){
                clicked=true;m->setActiveAction(a);QTest::keyClick(m,Qt::Key_Return);return;
            }
            m->close();
        });
        t.start(15);desk.action("item",r[path]["ident"].toInt());
        return clicked;
    };
    CHECK(toggle("Films/Dune (2021)/Dune.2021.Vision.mkv")&&toggle("Downloads/Lonely.Film.2015.mkv")&&toggle("Trailers/Unknown.Film.2019.Trailer.mkv"));
    for(int pass=0;pass<2;++pass){
        r=rows();
        CHECK(!r["Films/Dune (2021)/Dune.2021.Vision.mkv"].contains("extraKind"));
        CHECK(!r["Trailers/Unknown.Film.2019.Trailer.mkv"].contains("extraKind")&&!r["Trailers/Unknown.Film.2019.Trailer.mkv"]["extraOrphan"].toBool());
        CHECK(r["Downloads/Lonely.Film.2015.mkv"]["extraKind"]=="花絮"&&r["Downloads/Lonely.Film.2015.mkv"]["extraOrphan"].toBool());
        scans.clear();desk.action("scan");CHECK(QTest::qWaitFor([&]{return !scans.isEmpty();},6000));
    }
    qInfo()<<"Extras by name, Plex folders, samples, orphans, duration and manual overrides passed";
    return 0;
}
