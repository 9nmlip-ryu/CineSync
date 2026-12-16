#pragma once
#include <QVariant>
#include <QSettings>
#include <atomic>
#include <memory>

inline const QStringList categories{"电影","动画","电视剧","纪录片"};
struct Filing {
    int id=0;
    QString source,target,mode,error;
    qint64 bytes=0,mtime=0;
    QStringList from,to;
};
QString workKey(const QString &title,bool series,const QString &year={});
QString pathKey(const QString &path);
QString cleanName(QString value);
QString destination(QSettings &prefs,const QVariantMap &row,const QString &task={});
Filing planFiling(const QVariantMap &row,QString root,QString folder,QString name,QString mode);
QString executeFiling(const Filing &job,const std::shared_ptr<std::atomic_bool> &stop);
