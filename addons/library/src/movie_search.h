#pragma once
#include <QVariant>
#include <QUrl>
#include <QSet>

namespace MovieSearch {
struct Query {
    QString input, title, year, quality, kind, suggestion, imdb;
    int season=0,episode=0;
    QStringList aliases;
    QStringList matchedYears,editionTitles;
    bool episodic=false;
    QString english() const;
    QString cacheKey() const;
    bool needsLookup() const;
    QUrl lookupUrl() const;
    void applyTranslation(const QStringList &translation);
    QStringList terms(bool international) const;
    bool acceptsYear(const QString &value) const;
    bool exactRelease(const QVariantMap &parsed,const QSet<QString> &wanted) const;
};
Query plan(const QString &input,const QVariantList &publicRecords={});
// First element is the unambiguous English title. Remaining elements are
// the release years for which this association was actually observed.
QStringList identify(const QByteArray &json,const Query &query,QVariantMap *verified=nullptr);
QVariantList rank(const Query &query,const QVariantList &entries,const QVariantList &references);
}
