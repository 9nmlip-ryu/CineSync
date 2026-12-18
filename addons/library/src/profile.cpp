#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>

namespace {
bool store(const QString &file,const QByteArray &bytes){
    QSaveFile output(file);
    return output.open(QFile::WriteOnly)&&output.write(bytes)==bytes.size()&&output.commit();
}
QByteArray digest(QString path){
    QFile f(path);QCryptographicHash h(QCryptographicHash::Sha256);
    return f.open(QFile::ReadOnly)&&h.addData(&f)?h.result().toHex():QByteArray();
}
bool copyTree(const QString &src,const QString &dest,const QString &rel,QJsonObject &manifest){
    QFileInfo info(src+"/"+rel);
    if(info.isSymLink()||info.isJunction()||info.canonicalFilePath().compare(info.absoluteFilePath(),Qt::CaseInsensitive))return false;
    if(info.isDir()){
        if(!info.isReadable()||!QDir().mkpath(dest+"/"+rel))return false;
        for(const auto &name:QDir(info.absoluteFilePath()).entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot))
            if(!copyTree(src,dest,rel+"/"+name,manifest))return false;
        return true;
    }
    if(!info.isFile()||!QFile::copy(info.absoluteFilePath(),dest+"/"+rel))return false;
    auto hash=digest(info.absoluteFilePath());
    if(hash.isEmpty()||hash!=digest(dest+"/"+rel))return false;
    manifest[rel]=QString::fromLatin1(hash);
    return true;
}
bool healthy(const QString &dir){
    const auto dbFile=dir+"/catalog.sqlite";
    if(!QFileInfo::exists(dbFile))return true;
    bool ok=false;
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE","profile-check");
        db.setDatabaseName(dbFile);
        if(db.open()){
            QSqlQuery query("PRAGMA quick_check",db);
            ok=query.next()&&query.value(0).toString()=="ok";
        }
    }
    QSqlDatabase::removeDatabase("profile-check");
    return ok;
}
bool relevant(const QString &k){
    static const QSet<QString> groups{"roots","items","work","sort","bt","saveDir","down","up","filed",
        "filedTarget","undo","images","subtitles","search","webItems","nextLink","skipHistory","grid","autoMatch","downloads"};
    return groups.contains(k.section('/',0,0))||k=="layout/libraryList"||k=="disabled/organize"||k=="disabled/art"||k=="disabled/search";
}
}

// The host already holds the per-profile desktop lock. No old modules or executable files are imported.
bool prepareProfile(QString dir){
    if(QFileInfo::exists(dir))return QFileInfo(dir+"/profile-v2.json").isFile();
    auto parent=QFileInfo(dir).absolutePath(),src=QFileInfo(parent).absolutePath();
    QSettings source(src+"/native.ini",QSettings::IniFormat);
    QSettings registry(src+"/addon-host.ini",QSettings::IniFormat);
    const bool legacy=registry.value("profile/origin").toString()=="1.2.0";
    QTemporaryDir stage(parent+"/incoming-data-XXXXXX");
    if(!stage.isValid()||source.status()!=QSettings::NoError)return false;
    QJsonObject record{{"schema",2},{"source",legacy?"1.2.0":"clean"}};
    if(legacy){
        QTemporaryDir backup(parent+"/backup-1.2.0-XXXXXX");
        if(!backup.isValid())return false;
        QJsonObject hashes;
        {
            QSettings out(backup.filePath("native.ini"),QSettings::IniFormat);
            for(const auto &k:source.allKeys())if(relevant(k))out.setValue(k,source.value(k));
            out.setValue("profile/source","1.2.0");out.sync();
            if(out.status()!=QSettings::NoError||source.status()!=QSettings::NoError)return false;
        }
        hashes["native.ini"]=QString::fromLatin1(digest(backup.filePath("native.ini")));
        for(const QString name:{"catalog.sqlite","catalog.sqlite-wal","catalog.sqlite-journal","titles.ini",
                "filing.log","art","subtitle-cache","tasks"}){
            if(QFileInfo::exists(src+"/"+name)&&!copyTree(src,backup.path(),name,hashes))return false;
        }
        if(!store(backup.filePath("hashes.json"),QJsonDocument(hashes).toJson()))return false;
        backup.setAutoRemove(false);
        record["backup"]=QFileInfo(backup.path()).fileName();
        QJsonObject verified;
        for(const auto &name:QDir(backup.path()).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden)){
            if(name!="hashes.json"&&!copyTree(backup.path(),stage.path(),name,verified))return false;
        }
        if(hashes!=verified||!healthy(stage.path()))return false;
    }
    if(!store(stage.filePath("profile-v2.json"),QJsonDocument(record).toJson())||!QDir().rename(stage.path(),dir))return false;
    stage.setAutoRemove(false);
    return true;
}
