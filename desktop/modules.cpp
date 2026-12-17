#include "desktop.h"
#include <QFile>
#include <QSaveFile>
#include <QDir>
#include <QMessageBox>
#include <QUrl>

namespace {
struct Addon {QString key,label;QStringList files; bool needsLibrary=false;};
const QList<Addon> catalog={
    {"voice","语音聊天",{"VoicePage.qml"}},
    {"sync","同步观影",{"Screening.qml"}},
    {"library","影视库",{"Library.qml","Search.qml","Releases.js","Series.js","series-aliases.json","DragBar.qml","Art.qml"}},
    {"search","资源搜索与下载",{"feeds.json"},true},
    {"download","下载管理",{"Collection.qml","DragBar.qml"},true},
    {"art","在线海报",{"images.json"},true},
    {"organize","自动整理",{"organize.json"},true}
};
}
void Desktop::prepareModules(){
    // Preserve legacy opt-outs when merging search and the downloader.
    if(!prefs.contains("modulesJoined")){
        bool search=prefs.value("module/search",true).toBool();
        bool download=prefs.value("module/download",true).toBool();
        if(download!=search){
            prefs.setValue("module/search",true);
            prefs.setValue("disabled/search",true);
        }
        for(auto key:{"art","organize"})
            if(!prefs.value(QString("module/")+key,true).toBool())prefs.setValue(QString("disabled/")+key,true);
        prefs.setValue("modulesJoined",true);
        prefs.sync();
    }
    for(const auto &a:catalog){
        QString group=a.key=="download"?"search":a.key;
        if(group=="art"||group=="organize")group="library";
        bool want=prefs.value("module/"+group,true).toBool()&&(!a.needsLibrary||present.contains("library"));
        QString dir=home+"/modules/"+a.key;
        if(QFileInfo(dir).isSymLink()||QFileInfo(dir).isJunction())continue;
        if(want && !QDir().mkpath(dir))continue;
        bool ok=true;
        for(auto &file:a.files){
            QFile packaged(":/"+file),local(dir+"/"+file);
            if(!packaged.open(QFile::ReadOnly)){ok=false;continue;}
            auto content=packaged.readAll();
            if(QFileInfo(local).isSymLink()){ok=false;continue;}
            if(!want){
                if(local.exists()&&!local.remove())ok=false;
                continue;
            }
            if(local.open(QFile::ReadOnly)&&local.size()==content.size()&&local.readAll()==content)continue;
            local.close();
            QSaveFile out(local.fileName());
            if(!out.open(QFile::WriteOnly)||out.write(content)!=content.size()||!out.commit())ok=false;
        }
        if(want&&ok){
            present<<a.key;
            if(!prefs.value("disabled/"+group,false).toBool()&&(!a.needsLibrary||installed("library"))
                &&(group!="library"||!prefs.value("disabled/"+a.key,false).toBool()))active<<a.key;
        }
        if(!want)QDir().rmdir(dir);
        if(!ok)QMessageBox::warning(nullptr,"模组管理",a.label+"未能更新，请检查模组目录");
    }
    if(!installed("search")||!installed("download")){
        active.removeAll("search");active.removeAll("download");
    }
}
QVariantList Desktop::modules()const{
    QVariantList rows;
    const bool library=prefs.value("module/library",true).toBool();
    for(const auto &a:catalog){
        if(a.key=="download"||a.key=="art"||a.key=="organize")continue;
        bool want=prefs.value("module/"+a.key,true).toBool();
        bool available=!a.needsLibrary||library;
        bool ready=present.contains(a.key)&&(a.key!="search"||present.contains("download"));
        bool enabled=!prefs.value("disabled/"+a.key,false).toBool();
        bool blocked=a.needsLibrary&&(!library||prefs.value("disabled/library",false).toBool());
        bool pending=want!=ready||(want&&installed(a.key)!=(enabled&&!blocked));
        QString status=pending?(want!=ready?(want?"重启后安装":"重启后卸载"):
            (enabled&&!blocked?"重启后启用":"重启后停用")):
            !available?"需先安装影视库":!ready?"未安装":blocked?"需启用影视库":enabled?"已启用":"已停用";
        rows<<QVariantMap{{"key",a.key},{"label",a.label},{"installed",ready},{"wanted",want},
             {"enabled",enabled},{"available",available},{"blocked",blocked},{"pending",pending},{"status",status}};
    }
    return rows;
}
QUrl Desktop::modulePage(const QString &key)const{
    for(auto &a:catalog)if(key==a.key&&installed(key))
        return QUrl::fromLocalFile(home+"/modules/"+key+"/"+a.files.first());
    return {};
}
void Desktop::toggleModule(const QString &name){
    const QString key=name=="download"?"search":name;
    if(key!="voice"&&key!="sync"&&key!="library"&&key!="search")return;
    bool want=!prefs.value("module/"+key,true).toBool();
    if(key=="search"&&want&&!prefs.value("module/library",true).toBool())return;
    if(key=="library"){
        if(!want){
            if(QMessageBox::question(nullptr,"卸载影视库","同时卸载资源搜索与下载？重启后生效，配置、媒体文件和任务保留。")!=QMessageBox::Yes)return;
            prefs.setValue("librarySearchBeforeRemoval",prefs.value("module/search",true));
            prefs.setValue("module/search",false);
        }else prefs.setValue("module/search",prefs.value("librarySearchBeforeRemoval",true));
    }
    prefs.setValue("module/"+key,want);
    if(want&&!present.contains(key))prefs.setValue("disabled/"+key,false);
    prefs.sync();emit modulesChanged();
}
void Desktop::setModuleEnabled(const QString &key,bool enabled){
    for(const auto &a:catalog)if(a.key==key&&key!="download"&&present.contains(key)&&(key=="art"||key=="organize"||prefs.value("module/"+key,true).toBool())){
        prefs.setValue("disabled/"+key,!enabled);
        prefs.sync();emit modulesChanged();return;
    }
}
