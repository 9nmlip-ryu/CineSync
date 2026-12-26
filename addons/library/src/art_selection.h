#pragma once
#include <QVariantList>
#include <QJsonArray>
#include <QString>

void selectLocalArt(QVariantList &movies,const QStringList &roots);
QString preferredImage(const QJsonArray &candidates,const QString &kind);
QString chineseTitle(QString title);
QString builtinLocalizedName(const QString &title);
QString localizedName(QString title,const QVariantList &aliases);
class QImage;
int stillScore(QImage &image);
QByteArray thumbnail(QString file);
// One picture out of a film, the first one that shows something.
QImage episodeStill(QString file);
QVariantMap matchArtwork(QJsonArray items,QString title,QString year,bool animation,bool series,QVariantMap *metadata=nullptr);
