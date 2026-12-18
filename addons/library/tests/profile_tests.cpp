#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QJsonObject>
#include <QJsonDocument>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

bool prepareProfile(QString);
#define EXPECT(x) do{ if(!(x)){qCritical()<<"Failed at"<<__LINE__<<#x;return 1;} }while(false)
static bool save(const QString &path,QByteArray payload){
    QFile file(path);return QDir().mkpath(QFileInfo(path).absolutePath())&&file.open(QFile::WriteOnly)&&file.write(payload)==payload.size();
}
static QByteArray read(const QString &path){QFile file(path);return file.open(QFile::ReadOnly)?file.readAll():QByteArray();}
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    for(const auto version:QStringList{"1.1.1","1.2.0","1.2.1","unknown"}){
        QTemporaryDir root;EXPECT(root.isValid());
        auto old=root.path(),external=old+"/external",next=external+"/library";
        EXPECT(QDir().mkpath(external));
        QSettings registry(old+"/addon-host.ini",QSettings::IniFormat);
        registry.setValue("profile/origin",version);registry.sync();
        QSettings before(old+"/native.ini",QSettings::IniFormat);
        before.setValue("items/53/favorite",true);before.setValue("items/53/played",415);
        before.setValue("webItems/-1",QByteArray("\0binary\0bytes",13));
        before.setValue("work/fixture/category","动画");before.setValue("bt/metadataMinutes",19);
        before.setValue("sort/auto",false);before.setValue("disabled/search",true);
        before.setValue("subtitles/video/foo/track","foo");before.setValue("codes/secret","fixture");
        before.sync();
        auto ini=read(old+"/native.ini");
        EXPECT(save(old+"/tasks/1/resume.bin","resume-data")&&save(old+"/tasks/1/removed.json","{}"));
        EXPECT(save(old+"/art/poster-user.png","cover")&&save(old+"/titles.ini","[test]\r\ntitle=abc"));
        EXPECT(save(old+"/modules/library/Library.qml","not allowed"));
        EXPECT(save(old+"/catalog.sqlite","invalid catalog"));
        if(version!="1.2.0"){
            EXPECT(prepareProfile(next));
            EXPECT(!QFile::exists(next+"/native.ini")&&!QFile::exists(next+"/tasks/1/resume.bin"));
            continue;
        }
        EXPECT(!prepareProfile(next));EXPECT(!QFileInfo::exists(next));
        EXPECT(read(old+"/catalog.sqlite")=="invalid catalog"&&read(old+"/native.ini")==ini);
        EXPECT(QFile::remove(old+"/catalog.sqlite"));
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE","source");db.setDatabaseName(old+"/catalog.sqlite");
            EXPECT(db.open());QSqlQuery q(db);
            EXPECT(q.exec("create table media(id integer primary key,path text unique,bytes integer,modified integer,record text)"));
            EXPECT(q.exec("insert into media values(53,'test.mkv',512,1,'{}')"));db.close();
        }
        QSqlDatabase::removeDatabase("source");
        EXPECT(prepareProfile(next));
        auto backup=external+"/"+QJsonDocument::fromJson(read(next+"/profile-v2.json")).object()["backup"].toString();
        EXPECT(read(backup+"/catalog.sqlite")==read(old+"/catalog.sqlite")&&read(next+"/catalog.sqlite")==read(old+"/catalog.sqlite"));
        EXPECT(read(backup+"/tasks/1/resume.bin")=="resume-data"&&read(next+"/art/poster-user.png")=="cover");
        EXPECT(!QFile::exists(next+"/modules/library/Library.qml")&&!QFile::exists(backup+"/modules/library/Library.qml"));
        QSettings migrated(next+"/native.ini",QSettings::IniFormat);
        for(auto key:before.allKeys())if(!key.startsWith("codes/"))EXPECT(migrated.value(key)==before.value(key));
        EXPECT(!migrated.contains("codes/secret"));
        EXPECT(save(old+"/tasks/1/resume.bin","stale")&&prepareProfile(next));
        EXPECT(read(next+"/tasks/1/resume.bin")=="resume-data"&&read(old+"/native.ini")==ini);
    }
    qInfo()<<"Version gate, SQLite, backup, retry, protected settings & idempotence passed";
}
