#pragma once
#include <QVariantMap>
#include <QJsonObject>
#include <QJsonArray>

namespace LocalArt {
QJsonObject unique(const QVariantMap &query,QString source,QJsonArray candidates);
enum class Review { Missing, Conflict, Confirmed };
Review imdbReview(const QVariantMap &query,const QJsonObject &work,const QJsonArray &records);
bool sameDetails(const QVariantMap &query,const QJsonObject &catalog,const QJsonObject &detail);
QVariantMap select(const QVariantMap &query,const QJsonObject &primary,const QJsonObject &other);
}
