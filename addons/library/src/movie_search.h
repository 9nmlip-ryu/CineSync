#pragma once
#include <QVariant>
#include <QUrl>

namespace MovieSearch {
struct Query {
    QString input, title, year, quality, kind, suggestion;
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
};
Query plan(const QString &input,const QVariantList &publicRecords={});
// First element is the unambiguous English title. Remaining elements are
// the release years for which this association was actually observed.
QStringList identify(const QByteArray &json,const Query &query,QVariantMap *verified=nullptr);
QVariantList rank(const Query &query,const QVariantList &entries,const QVariantList &references);
}
