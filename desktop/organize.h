#pragma once
#include <QVariant>
#include <QSet>
#include <QSettings>
#include <atomic>
#include <memory>

inline const QStringList categories{"电影","动画","电视剧","纪录片"};
struct FileStamp {
    quint64 volume=0,inode=0;
    qint64 bytes=0,modified=0;
    quint32 links=0;
    bool operator==(const FileStamp &)const=default;
};
FileStamp fileStamp(const QString &path);
inline const QSet<QString> videoExtensions{"mkv","mp4","webm","m4v","ts","m2ts","mov","avi","flv","mpg","mpeg","wmv","ogm","vob"};
QHash<QString,QStringList> companionIndex(const QString &directory);
QStringList relatedFiles(const QString &path);
struct Filing {
    int id=0;
    QString source,target,mode,error;
    qint64 bytes=0,mtime=0;
    bool allowCopy=false;
    qint64 reserve=0;
    QStringList from,to;
    QList<FileStamp> stamps;
    bool sameVolume=false;
    QVariantMap migration;
};
QString workKey(const QString &title,bool series,const QString &year={});
QString pathKey(const QString &path);
QString cleanName(QString value);
QString destination(QSettings &prefs,const QVariantMap &row,const QString &task={});
Filing planFiling(const QVariantMap &row,QString root,QString folder,QString name,QString mode,bool extras=true);
QString executeFiling(const Filing &job,const std::shared_ptr<std::atomic_bool> &stop);
