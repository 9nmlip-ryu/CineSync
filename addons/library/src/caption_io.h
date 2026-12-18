#pragma once
#include <QVariant>
#include <QMap>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSet>

namespace CaptionIO {
using Row=QVariantMap;
using Rows=QVariantList;
struct File {QString name; QByteArray body; QByteArray pair;};
struct Bundle { QList<File> files; QString error; };
QString movieHash(QFile &file);
void inspect(Row &video,const QString &output);
QString language(QString hint,const QByteArray &sample={});
bool chinese(const Row &track);
QPair<int,int> episode(const QString &name);
QHash<int,Rows> externalTracks(const Rows &videos);
bool validVideo(const Row &video);
QStringList subdirectories(const QString &folder);
bool subtitle(const QString &file);
QString label(const QString &code);
QString pathFor(const Row &video,const Row &track);
Bundle unpack(const QByteArray &bytes,const QString &suggested);
QString save(const Row &video,const File &file,const QString &lang,QString &error);
QString materialize(const Row &video,const Row &track,int shift,const QString &cache,QString &error);
QByteArray retime(const QByteArray &bytes,const QString &format,int offset);
inline QStringList arguments(const QString &video,const QString &sub){
    QStringList args;
    if(!video.isEmpty())args<<QDir::toNativeSeparators(video);
    if(!sub.isEmpty())args<<"/sub="+QDir::toNativeSeparators(sub);
    return args;
}
}
