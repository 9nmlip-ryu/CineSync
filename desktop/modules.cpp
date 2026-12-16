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
    {"search","资源搜索",{"feeds.json"},true},
    {"download","下载管理",{"Collection.qml","DragBar.qml"},true},
    {"art","在线海报",{"images.json"},true},
    {"organize","自动整理",{"organize.json"},true}
};
}
void Desktop::prepareModules(){
    for(const auto &a:catalog){
        bool want=prefs.value("module/"+a.key,true).toBool()&&(!a.needsLibrary||installed("library"));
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
        if(want&&ok)active<<a.key;
        if(!want)QDir().rmdir(dir);
        if(!ok)QMessageBox::warning(nullptr,"模块管理",a.label+"未能更新，请检查模块目录");
    }
}
QVariantList Desktop::modules()const{
    QVariantList rows;
    for(auto &a:catalog){
        bool want=prefs.value("module/"+a.key,true).toBool();
        rows<<QVariantMap{{"key",a.key},{"label",a.label},{"installed",installed(a.key)},{"wanted",want},
                          {"available",!a.needsLibrary||prefs.value("module/library",true).toBool()}};
    }
    return rows;
}
QUrl Desktop::modulePage(const QString &key)const{
    for(auto &a:catalog)if(key==a.key&&installed(key))
        return QUrl::fromLocalFile(home+"/modules/"+key+"/"+a.files.first());
    return {};
}
void Desktop::toggleModule(const QString &key){
    for(auto &a:catalog)if(key==a.key){
        bool want=!prefs.value("module/"+key,true).toBool();
        if(a.needsLibrary&&want&&!prefs.value("module/library",true).toBool())return;
        if(key=="library"&&!want){
            if(QMessageBox::question(nullptr,"卸载影视库","同时停用资源搜索、下载、在线海报和自动整理？重启后生效，所有媒体文件和任务保留。")!=QMessageBox::Yes)return;
            for(auto &b:catalog)if(b.needsLibrary)prefs.setValue("module/"+b.key,false);
        }
        prefs.setValue("module/"+key,want);
        prefs.sync();emit modulesChanged();return;
    }
}
