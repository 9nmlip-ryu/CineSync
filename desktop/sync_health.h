#pragma once
#include <QCryptographicHash>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>
#include <cmath>

namespace SyncHealth {
inline double transit(double peer,double local,bool mumble){
    return qBound(0.,.5*(mumble?qMax(peer,local):peer+local),.75);
}
// Keep user control over the baseline. Relax only for noisy links, with
// a bounded extra tolerance. Sustained deviations still get corrected.
inline double tolerance(double base,double rtt,double jitter,double peerNoise){
    return base+qMin(.35,1.5*qMax(jitter,peerNoise)+.12*qMax(0.,rtt-.15));
}
inline QJsonObject source(const QVariantMap &local,const QString &salt,bool browser){
    QJsonObject out{{"kind",browser?"web":"file"}};
    if(browser)return out;
    auto sample=local["sample"].toString();
    if(sample.size()==64&&!salt.isEmpty())
        out["tag"]=QString::fromLatin1(QCryptographicHash::hash((salt+sample).toUtf8(),QCryptographicHash::Sha256).toHex().left(24));
    static const QRegularExpression ep(R"(\AS[0-9]{1,2}E[0-9]{1,4}\z)"),year(R"(\A[0-9]{4}\z)");
    if(ep.match(local["ep"].toString()).hasMatch())out["ep"]=local["ep"].toString();
    else if(year.match(local["year"].toString()).hasMatch())out["year"]=local["year"].toString();
    return out;
}
inline QJsonObject validated(QJsonObject in){
    if(in["kind"]=="web")return {{"kind","web"}};
    if(in["kind"]!="file")return {};
    static const QRegularExpression tag(R"(\A[a-f0-9]{24}\z)");
    auto copy=source(in.toVariantMap(),{},false);
    if(tag.match(in["tag"].toString()).hasMatch())copy["tag"]=in["tag"];
    return copy;
}
inline QString compare(const QJsonObject &a,const QJsonObject &b,double da,double db){
    QStringList warnings;
    if(!a.isEmpty()&&!b.isEmpty()){
        if(a["kind"]!=b["kind"])warnings<<"播放渠道不同";
        if(a.contains("ep")&&b.contains("ep")&&a["ep"]!=b["ep"])warnings<<"集数不同";
        if(a.contains("year")&&b.contains("year")&&a["year"]!=b["year"])warnings<<"年份不同";
    }
    if(da>0&&db>0&&qAbs(da-db)>5)warnings<<QString("时长差 %1 秒").arg(qRound(qAbs(da-db)));
    if(warnings.isEmpty()&&a.contains("tag")&&b.contains("tag")&&a["tag"]!=b["tag"])warnings<<"文件版本不同";
    return warnings.join(" · ");
}
}
