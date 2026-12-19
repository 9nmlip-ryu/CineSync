#include "desktop.h"
#ifdef Q_OS_WIN
#include <windows.h>
#endif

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
    for(auto a:catalog){
        present<<a.key;
        if(!prefs.value("disabled/"+a.key).toBool())active<<a.key;
    }
}
QVariantList Desktop::modules()const{
    QVariantList rows;
    for(const auto &a:catalog){
        const bool removable=false;
        const bool want=true;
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
    for(const auto &a:catalog)if(key==a.key)return QUrl("qrc:/"+a.files.first());
    return {};
}
void Desktop::toggleModule(const QString &){}
void Desktop::setModuleEnabled(const QString &key,bool enabled){
    for(const auto &a:catalog)if(a.key==key&&present.contains(key)&&prefs.value("module/"+key,true).toBool()){
        prefs.setValue("disabled/"+key,!enabled);
        prefs.sync();emit modulesChanged();return;
    }
}

bool Desktop::reduceMotion() const{
#ifdef Q_OS_WIN
    BOOL animate=TRUE;
    if(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0))return !animate;
#endif
    return false;
}
