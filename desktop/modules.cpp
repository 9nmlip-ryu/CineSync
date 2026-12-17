#include "desktop.h"
#include "library_update.h"
#include <QFile>
#include <QSaveFile>
#include <QDir>
#include <QMessageBox>
#include <QUrl>

namespace {
struct Addon {QString key,label;QStringList files;};
const QList<Addon> catalog={
    {"voice","语音聊天",{"VoicePage.qml"}},
    {"sync","同步观影",{"Screening.qml"}},
    {"library","影视库",{"Library.qml","Search.qml","Releases.js","Series.js","series-aliases.json","DragBar.qml","Art.qml",
                        "Collection.qml","feeds.json","images.json","organize.json"}}
};
// Existing service identifiers now resolve inside the single library install.
const QMap<QString,QString> components{
    {"search","feeds.json"},{"download","Collection.qml"},{"art","images.json"},{"organize","organize.json"}
};
bool linked(const QString &path){
    QFileInfo f(path);return f.isSymLink()||f.isJunction();
}
}
void Desktop::prepareModules(){
    for(const QString id:{"voice","sync"}){
        if(!prefs.value("module/"+id,true).toBool()){
            prefs.setValue("module/"+id,true);
            prefs.setValue("disabled/"+id,true);
        }
    }
    if(!prefs.contains("libraryUnified")){
        for(const QString id:{"art","organize"})
            if(!prefs.value("module/"+id,true).toBool())prefs.setValue("disabled/"+id,true);
        for(const QString id:{"search","download"}){
            prefs.remove("module/"+id);
            prefs.remove("disabled/"+id);
        }
        prefs.remove("librarySearchBeforeRemoval");
        prefs.setValue("libraryUnified",true);
        prefs.sync();
    }
    const bool enableLibrary=prefs.value("module/library",true).toBool()&&!prefs.value("disabled/library",false).toBool();
    auto updater=new LibraryUpdate(home,enableLibrary,this);
    libraryUpdate=updater;
    for(const auto &a:catalog){
        const bool library=a.key=="library";
        const bool want=!library||prefs.value("module/library",true).toBool();
        const QString dir=home+"/modules/"+a.key;
        bool ok=!linked(home+"/modules")&&!linked(dir)&&(!want||QDir().mkpath(dir));
        auto names=a.files;
        if(library&&(updater->assets().contains("LibraryCaptions.qml")||QFile::exists(":/LibraryCaptions.qml")||!want))
            names<<"LibraryCaptions.qml";
        for(const auto &file:names){
            if(!ok)break;
            QFile packaged(":/"+file),local(dir+"/"+file);
            if(linked(local.fileName())){ok=false;break;}
            if(!want){
                if(local.exists()&&!local.remove())ok=false;
                continue;
            }
            QByteArray content;
            if(library&&updater->assets().contains(file))content=updater->assets().value(file);
            else if(packaged.open(QFile::ReadOnly))content=packaged.readAll();
            else {ok=false;break;}
            if(local.open(QFile::ReadOnly)&&local.size()==content.size()&&local.readAll()==content)continue;
            local.close();
            QSaveFile out(local.fileName());
            if(!out.open(QFile::WriteOnly)||out.write(content)!=content.size()||!out.commit())ok=false;
        }
        if(want&&ok){
            present<<a.key;
            if(!prefs.value("disabled/"+a.key,false).toBool()){
                active<<a.key;
                if(library){
                    for(const auto &id:components.keys()){
                        const auto option=id=="download"?QString("search"):id;
                        if(!prefs.value("disabled/"+option,false).toBool())active<<id;
                    }
                }
            }
        }
        if(!want&&ok)QDir().rmdir(dir);
        if(!ok&&library)updater->failed();
        if(!ok)QMessageBox::warning(nullptr,"模组管理",a.label+"未能更新，请检查模组目录");
    }
}
QVariantList Desktop::modules()const{
    QVariantList rows;
    for(const auto &a:catalog){
        const bool removable=a.key=="library";
        const bool want=!removable||prefs.value("module/library",true).toBool();
        const bool ready=present.contains(a.key);
        const bool enabled=!prefs.value("disabled/"+a.key,false).toBool();
        const bool pending=want!=ready||(want&&installed(a.key)!=enabled);
        QString status=pending?(want!=ready?(want?"重启后安装":"重启后卸载"):
            (enabled?"重启后启用":"重启后停用")):!ready?"未安装":enabled?"已启用":"已停用";
        rows<<QVariantMap{{"key",a.key},{"label",a.label},{"installed",ready},{"wanted",want},
            {"enabled",enabled},{"available",true},{"blocked",false},{"pending",pending},{"status",status},{"removable",removable}};
    }
    return rows;
}
QUrl Desktop::modulePage(const QString &key)const{
    if(!installed(key))return {};
    if(components.contains(key))return QUrl::fromLocalFile(home+"/modules/library/"+components.value(key));
    for(auto &a:catalog)if(key==a.key)
        return QUrl::fromLocalFile(home+"/modules/"+key+"/"+a.files.first());
    return {};
}
void Desktop::toggleModule(const QString &key){
    if(key!="library")return;
    const bool want=!prefs.value("module/library",true).toBool();
    if(!want&&QMessageBox::question(nullptr,"卸载影视库","将一并卸载资源搜索和下载管理。重启后生效，保留设置、媒体文件和任务记录。")!=QMessageBox::Yes)return;
    prefs.setValue("module/library",want);
    if(want&&!present.contains(key))prefs.setValue("disabled/library",false);
    prefs.sync();emit modulesChanged();
}
void Desktop::setModuleEnabled(const QString &key,bool enabled){
    for(const auto &a:catalog)if(a.key==key&&present.contains(key)&&prefs.value("module/"+key,true).toBool()){
        prefs.setValue("disabled/"+key,!enabled);
        prefs.sync();emit modulesChanged();return;
    }
}
