#pragma once
#include "caption_io.h"
#include <memory>
#include <atomic>
namespace CaptionIO {
struct Source {QString name,key,token,adapter,script;};
QList<Source> publicSources(const QString &script);
bool permittedPublicUrl(const QString &adapter,const QUrl &url,bool file);
using Cancel=std::shared_ptr<std::atomic_bool>;
struct Hits {Rows rows;QString error;};
Hits lookup(Source s,Row video,QString title,bool season,Cancel stop);
Bundle download(Source s,Row item,Cancel stop);
Rows readResponse(QString source,QByteArray bytes,QString &error);
Rows ranked(Rows list,Row video,QStringList languages,bool season);
QStringList defaults();
}
