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

static void labelMovie(QVariantMap &row,const QFileInfo &fi,const QJSValue &parse,QString duration){
    static const QRegularExpression year(R"((?<!\d)((?:19|20)\d\d)(?!\d))");
    static const QRegularExpression ep(R"((?i)S(\d{1,2})[._ -]*E(\d{1,4})|第\s*(\d{1,4})\s*[集话話])");
    static const QRegularExpression quality(R"((?i)(2160p|1080[pi]|720p|480p|4k|8k))");
    const auto name=fi.completeBaseName();
    const auto y=year.match(name), e=ep.match(name), q=quality.match(name);
    auto end=name.size();
    for (const auto &m : {y,e,q}) if (m.hasMatch() && m.capturedStart()>0) end=qMin(end,m.capturedStart());
    auto title=name.left(end).replace(QRegularExpression(R"([._]+)")," ").trimmed();
    if (title.isEmpty()) title=name;
    QString episode, resolution=row["quality"].toString();
    if(resolution.isEmpty())resolution=q.captured().toUpper();
    auto desc=parse.call({fi.fileName(),fi.dir().dirName(),QFileInfo(fi.dir().absolutePath()).dir().dirName(),title});
    if (!desc.isError()) {
        title=desc.property("title").toString();
        episode=desc.property("ep").toString();
    }
    QStringList sub;
    for(const auto &s : {y.captured(1),episode,resolution,duration})if(!s.isEmpty())sub<<s;
    row["title"]=title;row["year"]=y.captured(1);row["ep"]=episode;
    row["quality"]=resolution;row["badge"]=episode.isEmpty()?"电影":"电视剧";
    row["sub"]=sub.join("  ·  ");row["labelVersion"]=3;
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
        hash.addData(fp.read(65536));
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
    if(!quick){CaptionIO::inspect(row,report);row["movieHash"]=CaptionIO::movieHash(fp);row["captionVersion"]=1;}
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
                                    const std::shared_ptr<std::atomic_bool> &stop,bool importing=false,bool recursive=true) {
    QJSEngine engine;
    QFile script(":/Series.js");
    if (!script.open(QIODevice::ReadOnly)) return {{},"无法加载命名规则"};
    auto parse=engine.evaluate(QString::fromUtf8(script.readAll())+"\nparse","Series.js");
    if (!parse.isCallable()) return {{},parse.toString()};
    if (!db.open()) return {{},db.lastError().text()};
    QSqlQuery q(db);
    if (!q.exec("CREATE TABLE IF NOT EXISTS media (id INTEGER PRIMARY KEY, path TEXT UNIQUE, "
                "bytes INTEGER, modified INTEGER, record TEXT)")) return {{},q.lastError().text()};
    QSet<QString> seen;
    QVariantList rows;

    for (const auto &root : roots) {
        const QFileInfo base(root);
        if (!base.isDir() || base.canonicalFilePath().compare(root,Qt::CaseInsensitive)!=0) continue;
        QDirIterator it(root,QDir::Files|QDir::NoSymLinks|QDir::Readable,recursive?QDirIterator::Subdirectories:QDirIterator::NoIteratorFlags);
        while (it.hasNext()) {
            if (stop->load()) return {};
            const auto path=it.next();
            auto fi=it.fileInfo();
            if (!videoExtensions.contains(fi.suffix().toLower()) || fi.size()<=0 || seen.contains(path)) continue;
            if (fi.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0) continue;
            if(importing && (path.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive)
                 ||QFileInfo::exists(path+".aria2")||QFileInfo::exists(path+".xltd")||QFileInfo::exists(path+".!qB")))continue;
            bool pending=false;
            auto parent=fi.dir();
            do {
                if (parent.exists(".cinesync-incomplete")) { pending=true; break; }
                if (parent.exists(".cinesync-skip")) {
                    QFile file(parent.filePath(".cinesync-skip"));
                    if (!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { pending=true; break; }
                    auto skip=QJsonDocument::fromJson(file.readAll());
                    if (!skip.isArray() || skip.array().contains(parent.relativeFilePath(path))) { pending=true; break; }
                }
            } while (parent.cdUp());
            if (pending) continue;
            seen.insert(path);
            const qint64 mtime=fi.lastModified().toMSecsSinceEpoch();
            q.prepare("SELECT id,bytes,modified,record FROM media WHERE path=?");
            q.bindValue(0,path);
            if (!q.exec()) return {{},q.lastError().text()};
            int id=0;
            QVariantMap row;
            if (q.next()) {
                id=q.value(0).toInt();
                if (q.value(1).toLongLong()==fi.size() && q.value(2).toLongLong()==mtime)
                    row=QJsonDocument::fromJson(q.value(3).toByteArray()).object().toVariantMap();
            }
            q.finish();
            if (row["labelVersion"].toInt()!=3||(!importing&&row["captionVersion"].toInt()!=1)) {
                if(!row.contains("quality")||(!importing&&row["captionVersion"].toInt()!=1)){
                    row=inspect(fi,parse,importing);
                    if(row.isEmpty())continue;
                }else{
                    // Refresh cached labels without reopening videos or changing media IDs.
                    const auto time=QRegularExpression(R"((\d+:\d+:\d+)$)").match(row["sub"].toString()).captured(1);
                    labelMovie(row,fi,parse,time);
                }
                q.prepare("INSERT INTO media(path,bytes,modified,record) VALUES(?,?,?,?) ON CONFLICT(path) DO UPDATE SET "
                          "bytes=excluded.bytes,modified=excluded.modified,record=excluded.record");
                q.addBindValue(path);
                q.addBindValue(fi.size());
                q.addBindValue(mtime);
                q.addBindValue(QJsonDocument::fromVariant(row).toJson(QJsonDocument::Compact));
                if (!q.exec()) return {{},q.lastError().text()};
                if (!id) id=q.lastInsertId().toInt();
            }
            // Keep the selected file's identity in the scan snapshot only.
            const auto identity=fileStamp(path);
            row["scanVolume"]=identity.volume;row["scanInode"]=identity.inode;
            row["ident"]=id;
            row["modified"]=mtime;
            row["path"]=path;
            rows<<row;
        }
    }
    std::sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){
        return a.toMap()["ident"].toInt()>b.toMap()["ident"].toInt();
    });
    classifyFiles(rows);
    if(!importing)selectLocalArt(rows,roots);
    return {rows,{}};
}

ScanResult indexMovies(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop) {
    auto name=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",name);
    db.setDatabaseName(database);
    auto result=indexOnConnection(db,roots,stop);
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
