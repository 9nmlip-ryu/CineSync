#pragma once
#include <QVariant>

namespace Titles {
QString convert(const QString &text,bool traditional=false);
QString key(const QString &text);
QVariantList aliases();
QStringList names(const QString &title);
bool animated(const QString &title);
QVariantList resolve(const QVariantList &entries,const QVariantList &references={});
bool matches(const QString &text,const QString &query,const QStringList &titles={});
QStringList queries(const QString &query,bool international,const QVariantList &publicNames={});
}
