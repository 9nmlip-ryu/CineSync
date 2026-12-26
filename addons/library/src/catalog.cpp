#include <QElapsedTimer>
#include "titles.h"
#include "caption_io.h"
#include "platform_paths.h"
#include "library.h"
#include "art_selection.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDirIterator>
#include <QDateTime>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCoreApplication>
#include <QUuid>
#include <QUrl>
#include <QLocale>
#include <QJSEngine>

// Raise it when a naming rule changes: the next scan then writes the labels again
// from the file names, without opening a video.
static constexpr int labelVersion=12;

static void labelMovie(QVariantMap &row,const QFileInfo &fi,const QJSValue &parse,QString duration){
    static const QRegularExpression year(R"((?<!\d)((?:18[89]|19\d|20[0-3])\d)(?!\d))");
    static const QRegularExpression ep(R"((?i)S(\d{1,2})[._ -]*E(\d{1,4})|第\s*(\d{1,4})\s*[集话話])");
    static const QRegularExpression quality(R"((?i)(2160p|1080[pi]|720p|480p|4k|8k))");
    QStringList ids;
    const auto name=Titles::stripIds(fi.completeBaseName(),ids);
    const auto folder=Titles::stripIds(fi.dir().dirName(),ids);
    if(!ids.isEmpty()){
        row["providerIds"]=ids;row["providerId"]=ids.first();
    }
    // The year or quality ends the title, but not where it stands in the tags in front of it.
    static const QRegularExpression onlyYear(R"([\[【]\s*((?:18[89]|19\d|20[0-3])\d)\s*[\]】])");
    const auto e=ep.match(name),q=quality.match(name);
    const auto start=qMin(qsizetype(qMax(0,parse.property("lead").call({name}).toInt())),name.size());
    auto y=year.match(name,start);
    // Numeric film names such as 1917 and 2001 precede their release year.
    if(y.hasMatch()&&y.capturedStart()==start)y=year.match(name,y.capturedEnd());
    auto end=name.size();
    for(const auto &m:{y,ep.match(name,start),quality.match(name,start)})if(m.hasMatch()&&m.capturedStart()>start)end=qMin(end,m.capturedStart());
    if(start&&!y.hasMatch())y=onlyYear.match(name.left(start));
    static const QRegularExpression dots("[._]+");
    auto title=name.left(end).replace(dots," ").trimmed();
    if (title.isEmpty()) title=name;
    QString episode, resolution=row["quality"].toString();
    if(resolution.isEmpty())resolution=q.captured().toUpper();
    const auto knownYear=!y.hasMatch()&&!title.isEmpty()&&title.back().isDigit()
        ?Titles::numberedFilmYear(title):QString();
    auto desc=parse.call({name+"."+fi.suffix(),folder,QFileInfo(fi.dir().absolutePath()).dir().dirName(),title,QString(),knownYear});
    row["numberedFilm"]=!desc.isError()&&desc.property("numberedFilm").toBool();
    if (!desc.isError()) {
        title=desc.property("title").toString();
        episode=desc.property("ep").toString();
    }
    QStringList sub;
    const auto releaseYear=row["numberedFilm"].toBool()?knownYear:y.captured(1);
    for(const auto &s : {releaseYear,episode,resolution,duration})if(!s.isEmpty())sub<<s;
    row["title"]=Titles::cleanTitle(title);row["year"]=releaseYear;row["ep"]=episode;
    row["quality"]=resolution;row["badge"]=episode.isEmpty()?"电影":"电视剧";
    row["sub"]=sub.join("  ·  ");row["labelVersion"]=labelVersion;
}

static QVariantMap inspect(const QFileInfo &fi,const QJSValue &parse,bool quick=false) {
    QFile fp(fi.absoluteFilePath());
    if (!fp.open(QIODevice::ReadOnly)) return {};
    const qint64 size=fi.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(size));
    qint64 previous=-1;
    for (auto pos : {qint64(0),qMax<qint64>(0,size/2-32768),qMax<qint64>(0,size-65536)}) {
        if (pos==previous) continue;
        if (!fp.seek(pos)) return {};
        const auto block=fp.read(65536);
        if(block.size()!=qMin<qint64>(65536,size-pos))return {};
        hash.addData(block);
        previous=pos;
    }
    QString resolution,duration,tracks,report;
    const auto ffmpeg=QCoreApplication::applicationDirPath()+platform::ffmpeg;
    if (!quick && QFileInfo::exists(ffmpeg)) {
        QProcess probe;
        probe.start(ffmpeg,{"-nostdin","-hide_banner","-protocol_whitelist","file","-i",fi.absoluteFilePath()});
        if (!probe.waitForFinished(6000)) { probe.kill(); probe.waitForFinished(1000); }
        const QString text=QString::fromUtf8(probe.readAllStandardError());report=text;
        duration=QRegularExpression(R"(Duration: (\d+:\d+:\d+))").match(text).captured(1);
        auto pixels=QRegularExpression(R"(Video:[^\n]*?\b\d{2,5}x(\d{2,5})\b)").match(text);
        if (pixels.hasMatch()) resolution=pixels.captured(1)+"P";
        tracks=QString("%1 音轨  ·  %2 字幕").arg(text.count("Audio:")).arg(text.count("Subtitle:"));
    }
    const auto time=duration.split(':');
    const auto seconds=time.size()==3?time.at(0).toInt()*3600+time.at(1).toInt()*60+time.at(2).toInt():0;
    QVariantMap row{{"duration",seconds},{"bytes",size},
            {"sample",QString::fromLatin1(hash.result().toHex())},{"tracks",tracks},
            {"fraction",0.0},{"detail",fi.fileName()+"    ·    "+QLocale().formattedDataSize(size)}};
    if(!quick){
        QStringList audio;
        static const QRegularExpression track(R"(Stream #0:\d+(?:\[[^\]]*\])?(?:\(([^)]+)\))?:\s*Audio:\s*([^,\r\n]+),\s*([^,\r\n]+),\s*([^,\r\n]+))");
        auto it=track.globalMatch(report);
        while(it.hasNext()){
            const auto m=it.next();
            audio<<((m.captured(1).isEmpty()||m.captured(1)=="und")?QString("und"):m.captured(1)+"/"+m.captured(4));
        }
        row["audioTracks"]=audio;
        CaptionIO::inspect(row,report);row["movieHash"]=CaptionIO::movieHash(fp);row["captionVersion"]=1;}
    labelMovie(row,fi,parse,duration);
    return row;
}

QVariantMap oneMovie(const QString &path){
    QJSEngine engine;
    QFile script(":/Series.js");
    if(!script.open(QIODevice::ReadOnly))return {};
    auto parse=engine.evaluate(QString::fromUtf8(script.readAll())+"\nparse");
    QFileInfo info(path);
    if(!info.isFile()||!info.size()||info.isSymLink()||!parse.isCallable())return {};
    auto item=inspect(info,parse);if(item.isEmpty())return {};
    item["modified"]=info.lastModified().toMSecsSinceEpoch();
    item["path"]=info.canonicalFilePath();item["ident"]=0;
    return item;
}
static ScanResult indexOnConnection(QSqlDatabase &db,const QStringList &roots,
                                    const std::shared_ptr<std::atomic_bool> &stop,bool importing=false,bool recursive=true,
                                    const QStringList &changes={},const QVariantList &previous={},const QStringList &priorDirs={},const std::shared_ptr<std::atomic_int> &progress={}) {
    QJSEngine engine;
    QFile script(":/Series.js");
    if (!script.open(QIODevice::ReadOnly)) return {{},"无法加载命名规则"};
    auto parse=engine.evaluate(QString::fromUtf8(script.readAll())+"\nparse","Series.js");
    if (!parse.isCallable()) return {{},parse.toString()};
    if (!db.open()) return {{},db.lastError().text()};
    QSqlQuery q(db);
    if (!q.exec("CREATE TABLE IF NOT EXISTS media (id INTEGER PRIMARY KEY, path TEXT UNIQUE, "
                "bytes INTEGER, modified INTEGER, record TEXT)")) return {{},q.lastError().text()};
    QSet<QString> seen,folders,blocked;
    QHash<QString,QSet<QString>> exclusions;
    ScanResult result;
    auto &rows=result.rows;
    QSqlQuery lookup(db);
    if(!lookup.prepare("SELECT id,bytes,modified,record FROM media WHERE path=?"))return {{},lookup.lastError().text()};
    if(!db.transaction())return {{},db.lastError().text()};

    // Checkpoint probes separately from the last complete inventory. A cancelled
    // scan may supply validated cache hits but must never imply removals.
    if(!importing&&!db.tables().contains("scan_inventory")){
        if(!q.exec("CREATE TABLE scan_inventory(id INTEGER PRIMARY KEY)")||
           !q.exec("INSERT INTO scan_inventory SELECT id FROM media WHERE path NOT LIKE 'retired://%'"))
            return {{},q.lastError().text()};
    }
    int pendingRows=0;
    QElapsedTimer checkpoint;checkpoint.start();
    auto unavailable=[](const QString &path){
        QFileInfo info(path);
        return !info.exists()||!info.isReadable()||info.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0;
    };
    for(const auto &root:roots)if(!importing&&unavailable(root))result.offline<<root;
    auto offlinePath=[&](const QString &path){
        for(const auto &dir:std::as_const(result.offline))
            if(!path.compare(dir,Qt::CaseInsensitive)||path.startsWith(dir.endsWith('/')?dir:dir+"/",Qt::CaseInsensitive))return true;
        return false;
    };
    if(!result.offline.isEmpty()){
        if(!q.exec("SELECT id,path,modified,record FROM media JOIN scan_inventory USING(id)"))return {{},q.lastError().text()};
        while(q.next()){
            const auto path=q.value(1).toString();
            if(!offlinePath(path))continue;
            auto row=QJsonDocument::fromJson(q.value(3).toByteArray()).object().toVariantMap();
            if(row.isEmpty())continue;
            row["offline"]=true;row["ident"]=q.value(0).toInt();row["path"]=path;row["modified"]=q.value(2);
            rows<<row;seen.insert(path);
        }
        q.finish();
    }
    // A change to a directory may affect sidecars, exclusion markers and
    // descendant folders. Do not enumerate or stat videos in unrelated roots.
    auto dirty=[&](const QString &path){
        for(const auto &dir:changes)
            if(path.compare(dir,Qt::CaseInsensitive)==0||path.startsWith(dir.endsWith('/')?dir:dir+"/",Qt::CaseInsensitive))return true;
        return false;
    };
    if(!changes.isEmpty()){
        for(const auto &v:previous){
            auto path=v.toMap()["path"].toString();
            if(!dirty(path)&&!offlinePath(path)){rows<<v;seen.insert(path);++result.retained;}
        }
        for(const auto &dir:priorDirs)if(!dirty(dir))folders.insert(dir);
    }
    const auto &targets=changes.isEmpty()?roots:changes;
    for (const auto &root : targets) {
        if(offlinePath(root))continue;
        const QFileInfo base(root);
        const bool single=!importing&&base.isFile()&&base.isReadable();
        if ((!single&&!base.isDir()) || base.canonicalFilePath().compare(root,Qt::CaseInsensitive)!=0) continue;
        bool sawFiles=false,mediaOrUnreadable=false;
        std::unique_ptr<QDirIterator> entries;
        if(!single){
            folders.insert(root);
            entries=std::make_unique<QDirIterator>(root,QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,recursive?QDirIterator::Subdirectories:QDirIterator::NoIteratorFlags);
        }
        for(bool one=single;one||(entries&&entries->hasNext());one=false) {
            if(stop->load()){
                if(!importing&&!db.commit())return {{},db.lastError().text()};
                return {};
            }
            const auto path=one?root:entries->next();
            auto fi=one?base:entries->fileInfo();
            if(!fi.isReadable()){mediaOrUnreadable=true;continue;}
            if(fi.isDir()){
                if(!importing&&folders.size()<2048&&!path.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive))
                    folders.insert(path);
                continue;
            }
            sawFiles=true;
            if(!videoExtensions.contains(fi.suffix().toLower()))continue;
            mediaOrUnreadable=true;
            if(fi.size()<=0||seen.contains(path))continue;
            if (fi.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0) continue;
            if(importing && (path.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive)
                 ||QFileInfo::exists(path+".aria2")||QFileInfo::exists(path+".xltd")||QFileInfo::exists(path+".!qB")))continue;
            bool pending=false;
            auto parent=fi.dir();
            do {
                const auto dir=parent.absolutePath();
                if(!exclusions.contains(dir)){
                    auto &skip=exclusions[dir];
                    if(parent.exists(".cinesync-incomplete"))blocked.insert(dir);
                    else if(parent.exists(".cinesync-skip")){
                        QFile file(parent.filePath(".cinesync-skip"));
                        if(!file.open(QIODevice::ReadOnly)||file.size()>16*1024*1024)blocked.insert(dir);
                        else{
                            auto data=QJsonDocument::fromJson(file.readAll());
                            if(!data.isArray())blocked.insert(dir);
                            for(const auto &v:data.array())skip.insert(v.toString());
                        }
                    }
                }
                const auto &skip=exclusions.constFind(dir).value();
                if(blocked.contains(dir)||(!skip.isEmpty()&&skip.contains(parent.relativeFilePath(path)))){
                    pending=true;break;
                }
            } while (parent.cdUp());
            if (pending) continue;
            seen.insert(path);
            const qint64 mtime=fi.lastModified().toMSecsSinceEpoch();
            lookup.bindValue(0,path);
            if (!lookup.exec()) return {{},lookup.lastError().text()};
            int id=0;
            QVariantMap row;QString previousSample;
            if (lookup.next()) {
                id=lookup.value(0).toInt();
                previousSample=QJsonDocument::fromJson(lookup.value(3).toByteArray()).object()["sample"].toString();
                if (lookup.value(1).toLongLong()==fi.size() && lookup.value(2).toLongLong()==mtime)
                    row=QJsonDocument::fromJson(lookup.value(3).toByteArray()).object().toVariantMap();
            }
            lookup.finish();
            const auto identity=fileStamp(path);
            const QString stamp=QString::number(identity.volume)+"/"+QString::number(identity.inode);
            if(row.contains("stamp")&&row["stamp"]!=stamp)row.clear();
            const auto changed=fi.metadataChangeTime().toMSecsSinceEpoch();
            if(changed&&row.value("changed").toLongLong()!=changed)row.clear();
            if(row.isEmpty())++result.inspected;else ++result.reused;
            if (row["labelVersion"].toInt()!=labelVersion||!row.contains("stamp")||(!importing&&row["captionVersion"].toInt()!=1)) {
                if(!row.contains("quality")||(!importing&&row["captionVersion"].toInt()!=1)){
                    row=inspect(fi,parse,importing);
                    if(row.isEmpty())continue;
                    const QFileInfo after(path);
                    if(after.size()!=fi.size()||after.lastModified().toMSecsSinceEpoch()!=mtime||
                       after.metadataChangeTime().toMSecsSinceEpoch()!=changed||fileStamp(path)!=identity)continue;
                }else{
                    // Refresh cached labels without reopening videos or changing media IDs.
                    static const QRegularExpression clock(R"((\d+:\d+:\d+)$)");
                    const auto time=clock.match(row["sub"].toString()).captured(1);
                    labelMovie(row,fi,parse,time);
                }
                if(id&&!previousSample.isEmpty()&&previousSample!=row["sample"].toString()){
                    // Retain the old record and its numeric identity for history and undo.
                    const QFileInfo after(path);
                    if(after.size()!=fi.size()||after.lastModified().toMSecsSinceEpoch()!=mtime||fileStamp(path)!=identity)continue;
                    q.prepare("UPDATE media SET path=? WHERE id=?");
                    q.addBindValue("retired://"+QString::number(id));
                    q.addBindValue(id);
                    if(!q.exec())return {{},q.lastError().text()};
                    id=0;
                }
                row["stamp"]=stamp;
                row["changed"]=changed;
                q.prepare("INSERT INTO media(path,bytes,modified,record) VALUES(?,?,?,?) ON CONFLICT(path) DO UPDATE SET "
                          "bytes=excluded.bytes,modified=excluded.modified,record=excluded.record");
                q.addBindValue(path);
                q.addBindValue(fi.size());
                q.addBindValue(mtime);
                q.addBindValue(QJsonDocument::fromVariant(row).toJson(QJsonDocument::Compact));
                if (!q.exec()) return {{},q.lastError().text()};
                if (!id) id=q.lastInsertId().toInt();
            }
            // JSON arrays come back as QVariantList. Keep cached and fresh
            // rows identical so an incremental pass can actually reuse them.
            if(row.contains("audioTracks"))row["audioTracks"]=row.value("audioTracks").toStringList();
            // Preserve numeric keys for the destructive-operation guards.
            row["scanVolume"]=identity.volume;row["scanInode"]=identity.inode;
            row["ident"]=id;
            row["modified"]=mtime;
            row["path"]=path;
            rows<<row;
            if(progress)progress->store(rows.size());
            if(!importing&&(++pendingRows>=24||checkpoint.elapsed()>=800)){
                if(!db.commit()||!db.transaction())return {{},db.lastError().text()};
                pendingRows=0;checkpoint.restart();
            }
        }
        // A missing, empty, offline or partially readable directory is not proof
        // that a finished download has no video to file.
        if(!importing&&!single&&sawFiles&&!mediaOrUnreadable&&!base.isSymLink()
           &&!QFileInfo::exists(root+"/.cinesync-incomplete"))result.nonVideoRoots<<root;
    }
    if(!importing&&!stop->load()){
        for(const auto &root:roots)if(!result.offline.contains(root)&&unavailable(root))
            return {{},"扫描期间目录已断开，保留上次的清单"};
        // Publish only the membership delta, in the final transaction.
        // The previous inventory is still authoritative if a scan was cancelled.
        const bool delta=!changes.isEmpty()&&!previous.isEmpty();
        QSet<int> removed,added;
        if(delta){
            for(const auto &entry:previous)removed.insert(entry.toMap().value("ident").toInt());
        }else if(previous.isEmpty()){
            // The first scan of a session: what was deleted while nobody looked.
            QHash<int,QString> before;
            if(!q.exec("SELECT id,path FROM media JOIN scan_inventory USING(id)"))return {{},q.lastError().text()};
            while(q.next())before[q.value(0).toInt()]=q.value(1).toString();
            for(const auto &entry:std::as_const(rows))before.remove(entry.toMap().value("ident").toInt());
            if(before.size()<=2000&&q.prepare("SELECT record FROM media WHERE id=?"))
                for(auto it=before.cbegin();it!=before.cend();++it){
                    if(it.value().startsWith("retired://"))continue;
                    q.bindValue(0,it.key());
                    if(!q.exec()||!q.next())continue;
                    auto row=QJsonDocument::fromJson(q.value(0).toByteArray()).object().toVariantMap();
                    if(row.isEmpty())continue;
                    row["ident"]=it.key();row["path"]=it.value();
                    result.lost<<row;
                }
        }
        if(!delta&&!q.exec("DELETE FROM scan_inventory"))return {{},q.lastError().text()};
        for(const auto &entry:std::as_const(rows)){
            const int id=entry.toMap().value("ident").toInt();
            if(!removed.remove(id))added.insert(id);
        }
        auto applyIds=[&](const QString &sql,const QSet<int> &ids){
            if(ids.isEmpty())return true;
            if(!q.prepare(sql))return false;
            for(int id:ids){
                q.bindValue(0,id);
                if(!q.exec())return false;
            }
            return true;
        };
        if(!applyIds("DELETE FROM scan_inventory WHERE id=?",removed)||
           !applyIds("INSERT OR IGNORE INTO scan_inventory VALUES(?)",added))return {{},q.lastError().text()};
    }
    if(!db.commit())return {{},db.lastError().text()};
    result.directories=folders.values();
    std::sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){
        return a.toMap().value("ident").toInt()>b.toMap().value("ident").toInt();
    });
    // Previous rows already carry sidecar and genre evidence. Only inspect
    // the refreshed subtrees. Retained entries must not touch another drive.
    if(result.retained){
        QVariantList updated;
        QList<qsizetype> positions;
        for(qsizetype i=0;i<rows.size();++i){
            const auto path=rows.at(i).toMap().value("path").toString();
            if(!dirty(path)||offlinePath(path))continue;
            updated<<rows.at(i);positions<<i;
        }
        classifyFiles(updated);selectLocalArt(updated,roots);
        for(qsizetype i=0;i<updated.size();++i)rows[positions[i]]=updated.at(i);
    }else{
        classifyFiles(rows);
        if(!importing)selectLocalArt(rows,roots);
    }
    if(!importing)result.raw=rows;
    return result;
}

ScanResult indexMovies(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop) {
    return indexChanged(database,roots,stop,{},{},{});
}
ScanResult indexChanged(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop,
                        const QStringList &changes,const QVariantList &raw,const QStringList &dirs){
    return scanProgress(database,roots,stop,changes,raw,dirs,{});
}
ScanResult scanProgress(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop,
                        const QStringList &changes,const QVariantList &raw,const QStringList &dirs,const std::shared_ptr<std::atomic_int> &progress){
    auto name=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",name);
    db.setDatabaseName(database);
    auto result=indexOnConnection(db,roots,stop,false,true,changes,raw,dirs,progress);
    db.close();
    db=QSqlDatabase();
    QSqlDatabase::removeDatabase(name);
    return result;
}
ScanResult scanForImport(const QString &source,bool recursive,const std::shared_ptr<std::atomic_bool> &stop){
    const auto name=QUuid::createUuid().toString();
    ScanResult result;
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE",name);
        db.setDatabaseName(":memory:");
        result=indexOnConnection(db,{source},stop,true,recursive);
        QSet<QString> visited;
        QHash<QString,QStringList> companions;
        for(auto &value:result.rows){
            if(stop->load())break;
            auto row=value.toMap();auto path=row["path"].toString();
            auto dir=QFileInfo(path).absolutePath();
            if(!visited.contains(dir)){
                visited.insert(dir);companions.insert(companionIndex(dir));
            }
            row["scannedCompanions"]=companions.take(path);value=row;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return result;
}
