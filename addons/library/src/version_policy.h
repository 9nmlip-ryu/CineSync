#pragma once
#include <QVariantMap>
#include <QRegularExpression>
#include <QSet>

namespace VersionPolicy {
inline const QStringList fields{"team","quality","sub","codec"};
inline QString target(const QVariantMap &rule,QString field){
    auto explicitValue=rule["target_"+field].toString();
    if(!explicitValue.isEmpty())return explicitValue;
    return rule.value("stable_"+field,rule["global_"+field]).toString();
}
inline bool matches(const QVariantMap &rule,const QVariantMap &tag,bool required){
    bool specified=false;
    for(auto k:fields){
        auto want=required?rule[k].toString():target(rule,k);
        if(want.isEmpty())continue;
        specified=true;
        const auto got=tag[k].toString();
        if(!want.compare(got,Qt::CaseInsensitive))continue;
        if(k=="sub"&&want=="中文"&&got.contains("中"))continue;
        if(k=="team"&&!required&&rule["teamAliases"].toStringList().contains(got,Qt::CaseInsensitive))continue;
        return false;
    }
    return required||specified;
}
inline bool mayFetch(int strategy,bool preferred,bool only,int hours,qint64 first,qint64 now){
    return strategy!=2||preferred||(!only&&now-first>=3600LL*hours);
}
inline qint64 interval(qint64 first,qint64 now){
    const auto age=now-first;
    return age<86400?3600:age<7*86400?21600:age<30*86400?86400:0;
}
inline bool regular(const QVariantMap &r){
    return !r.isEmpty()&&!r.contains("extraKind")&&!r["manualGroup"].toBool()&&!r["customEpisode"].toBool()&&
           !r["omitted"].toBool()&&!r["downloadSource"].toBool()&&r["ep"].toString().contains('E');
}
inline bool comparable(const QVariantMap &before,const QVariantMap &after,QString sub){
    if(before["sample"].toString().isEmpty()||after["sample"].toString().isEmpty()||before["groupId"].toString().isEmpty()||
       !regular(before)||!regular(after)||before["ep"]!=after["ep"]||before["groupId"]!=after["groupId"]||
       before["edition"]!=after["edition"]||before["sample"]==after["sample"]||
       !before["subtitleProbed"].toBool()||!after["subtitleProbed"].toBool())return false;
    const auto ms=before["durationMs"].toLongLong();
    if(ms<=0||qAbs(ms-after["durationMs"].toLongLong())>1000)return false;
    static const QRegularExpression cut(R"((?i)director.?s.cut|extended|uncut|remaster|删减|剧场|加长|特別版|特别版|修复版)");
    if(cut.match(before["path"].toString()).hasMatch()||cut.match(after["path"].toString()).hasMatch())return false;
    auto audio=before["audioTracks"].toStringList(),next=after["audioTracks"].toStringList();
    if(audio.isEmpty()||audio.contains("und"))return false;
    for(auto track:audio)if(!next.removeOne(track))return false;
    auto captions=[](const QVariantMap &r){
        QStringList list;for(auto v:r["embedded"].toList())list<<v.toMap()["lang"].toString();return list;
    };
    const auto old=captions(before),fresh=captions(after);
    for(const auto &lang:old)if(lang.isEmpty()||lang=="und"||!fresh.contains(lang))return false;
    if(sub.isEmpty()||sub=="无字幕")return true;
    if(sub=="简中")return fresh.contains("zh-Hans");
    if(sub=="繁中")return fresh.contains("zh-Hant");
    if(sub=="中文")return !fresh.filter("zh").isEmpty();
    return false;
}
inline bool canCopyResume(const QVariantMap &before,const QVariantMap &after,double position,bool exists,bool confirmed){
    return confirmed&&!exists&&position>0&&comparable(before,after,{})&&
           position*1000<qMin(before["durationMs"].toLongLong(),after["durationMs"].toLongLong());
}
}
