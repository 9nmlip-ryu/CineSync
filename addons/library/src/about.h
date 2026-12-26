#pragma once
#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVariant>

// The words beside a poster: what a work is about, what kind it is, how long it runs
// and who made it. They come from the catalogue that also gave the poster.
namespace About {
// Reads the answer of one catalogue. Empty when it says nothing about the work.
QVariantMap read(const QString &provider,const QByteArray &json);
// The catalogue to ask, best first: Chinese words before English ones.
QString choose(const QStringList &ids,bool token);
// Where the words about a work are asked for. AniList takes a body.
QUrl address(const QString &id,bool series,QByteArray *body);
// Whether a description can be read by somebody who reads Chinese only.
bool chinese(const QString &text);
// An article of the Chinese Wikipedia, found through the number of the work in Wikidata:
// the entry with that number, the name of its article, and what the article says.
QUrl entry(const QString &id,bool series);
QUrl article(const QStringList &entries);
QUrl words(const QString &title);
QStringList entries(const QByteArray &json);
QString title(const QByteArray &json);
QString plot(const QByteArray &json);
}
