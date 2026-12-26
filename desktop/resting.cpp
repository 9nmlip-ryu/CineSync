#include "resting.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {
constexpr int most=4000;
QJsonObject kept(const QString &file){
    QFile f(file);
    if(!f.open(QFile::ReadOnly)||f.size()>8*1024*1024)return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
QVariantMap only(const QVariantMap &all,const QStringList &keys){
    QVariantMap out;
    for(const auto &k:keys)if(const auto v=all.value(k);v.isValid()&&v.toString()!=""&&v!=QVariant(0)&&v!=QVariant(false))out.insert(k,v);
    return out;
}
}

RestingLibrary::RestingLibrary(const QString &label,const QString &file,std::function<QObject*()> start,QObject *parent):
    QObject(parent),name(label),load(std::move(start)){
    const auto doc=kept(file);
    rows=doc["rows"].toArray().toVariantList();last=doc["recent"].toArray().toVariantList();
    art=doc["art"].toObject().toVariantMap();folders=doc["folders"].toBool();
}
bool RestingLibrary::unfinished(const QString &file){return kept(file)["unfinished"].toBool();}
bool RestingLibrary::remember(QObject *library,const QString &file){
    if(!library)return true;
    // Only what the card and the tiles of the home page use.
    const QStringList row{"ident","groupId","title","homeTitle","displayTitle","work","ep","path","sample","url","web","duration","position"};
    QJsonArray rows;QSet<QString> groups;
    for(const auto &v:library->property("homeRows").toList()){
        if(rows.size()>=most)break;
        const auto all=v.toMap();auto r=only(all,row);
        QVariantList parts;
        for(const auto &p:all.value("parts").toList())parts<<only(p.toMap(),{"episode","url"});
        if(!parts.isEmpty())r["parts"]=parts;
        groups.insert(all.value("groupId").toString());
        rows.append(QJsonObject::fromVariantMap(r));
    }
    QJsonObject art;
    const auto pictures=library->property("artwork").toMap();
    for(auto it=pictures.cbegin();it!=pictures.cend();++it){
        const auto poster=it.value().toMap().value("poster").toString();
        if(groups.contains(it.key())&&!poster.isEmpty())art[it.key()]=QJsonObject{{"poster",poster}};
    }
    QVariantList recent;
    if(const auto diary=library->property("diary").value<QObject*>())
        QMetaObject::invokeMethod(diary,"recent",Qt::DirectConnection,Q_RETURN_ARG(QVariantList,recent),Q_ARG(int,8));
    bool unfinished=false;
    for(const auto &v:library->property("jobs").toList()){
        const auto j=v.toMap();
        // Running, or waiting for its turn. One that was stopped by hand can wait.
        unfinished|=!j.value("completed").toBool()&&(j.value("active").toBool()||j.value("queuePosition").toInt()>0);
    }
    QSaveFile f(file);
    if(f.open(QFile::WriteOnly)){
        f.write(QJsonDocument(QJsonObject{{"rows",rows},{"art",art},{"recent",QJsonArray::fromVariantList(recent)},
            {"folders",library->property("hasDirectories").toBool()},{"unfinished",unfinished}}).toJson(QJsonDocument::Compact));
        f.commit();
    }
    return !unfinished;
}
QObject *RestingLibrary::real(){
    if(!loaded&&!loading&&load){
        loading=true;loaded=load();loading=false;
        if(!loaded)emit toast("影视库没有加载，请到“模组管理”查看原因",false);
    }
    return loaded;
}
bool RestingLibrary::wake(){return real();}
void RestingLibrary::action(const QString &key,int id){
    if(const auto to=real())QMetaObject::invokeMethod(to,"action",Q_ARG(QString,key),Q_ARG(int,id));
}
void RestingLibrary::webPart(int id,QString url,QString what){
    if(const auto to=real())QMetaObject::invokeMethod(to,"webPart",Q_ARG(int,id),Q_ARG(QString,url),Q_ARG(QString,what));
}
void RestingLibrary::popupMenu(){if(const auto to=real())QMetaObject::invokeMethod(to,"popupMenu");}
void RestingLibrary::eventFromHost(QString topic,QVariantMap data){
    // What only reports a state is of no use to a library that is not there.
    if(topic!="link.receive"&&topic!="media.manual"&&topic!="media.open")return;
    if(const auto to=real())QMetaObject::invokeMethod(to,"eventFromHost",Q_ARG(QString,topic),Q_ARG(QVariantMap,data));
}
QByteArray RestingLibrary::sanitizeShare(QString path){
    QByteArray out;
    if(const auto to=real())QMetaObject::invokeMethod(to,"sanitizeShare",Q_RETURN_ARG(QByteArray,out),Q_ARG(QString,path));
    return out;
}
