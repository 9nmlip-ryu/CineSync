#pragma once
#include <QVariant>

namespace Titles {
QVariantMap identityQuery(const QVariantMap &row);
QVariantMap wikiRecord(const QVariantMap &query,const QJsonObject &entities);
void groupFilms(QVariantList &rows);
void matchKeys(QVariantMap &record);
bool validId(const QString &id);
QString stripIds(QString name,QStringList &ids);
void reconcile(QVariantList &rows,QVariantList &refs);
QString convert(const QString &text,bool traditional=false);
// The same characters in the simplified script. Punctuation and widths stay.
QString simplified(QString text);
QString key(const QString &text);
QString caption(const QString &display,const QString &original);
QVariantList aliases();
QString cleanTitle(QString title);
QStringList suggestion(const QString &title);
QStringList names(const QString &title);
struct FilmEdition {
    QString label;
    QStringList years,names;
};
QList<FilmEdition> editions(const QString &title,const QString &year={});
QString numberedFilmYear(const QString &title);
QStringList filmNames(const QString &title,const QString &year={});
bool animated(const QString &title);
QVariantList resolve(const QVariantList &entries,const QVariantList &references={});
bool matchesFolded(const QString &text,const QString &query,const QStringList &titles);
bool matches(const QString &text,const QString &query,const QStringList &titles={});
QStringList queries(const QString &query,bool international,const QVariantList &publicNames={});
}
