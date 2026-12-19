#include "library.h"
#include "tracker.h"
#include "captions.h"
#include <QMenu>
#include <QProcess>

// This is a projection of live jobs only. A remembered queue, a passive
// bookmark listener, or a cached view does not count as work.
QVariantMap Library::railActivity()const{
    if(!started||draining||quitting)return {};
    QStringList details;
    bool running=false;
    if(!transferAlerts.isEmpty())
        details<<QString("%1 项下载异常，需检查").arg(transferAlerts.size());
    if(!queuePaused&&!transfersHeld()){
        int downloading=0,seeding=0,metadata=0,checking=0,starting=0;
        for(auto it=workers.cbegin();it!=workers.cend();++it){
            if(it.value()->property("stopping").toBool())continue;
            const auto state=tasks.value(it.key()).value("state").toString();
            if(state=="下载中"||state=="等待可用分块")++downloading;
            else if(state=="做种中")++seeding;
            else if(state=="获取元数据")++metadata;
            else if(state=="校验中")++checking;
            else if(state!="已暂停"&&state!="联机暂停"&&state!="已完成")++starting;
        }
        running=downloading||seeding;
        if(running){
            const auto speed=transferStatus();
            if(downloading)details<<QString("下载 %1 项 ↓ %2").arg(downloading).arg(speed["down"].toString());
            if(seeding)details<<QString("做种 %1 项 ↑ %2").arg(seeding).arg(speed["up"].toString());
        }
        if(metadata)details<<QString("获取元数据 %1 项").arg(metadata);
        if(checking)details<<QString("校验 %1 项").arg(checking);
        if(starting)details<<QString("准备下载 %1 项").arg(starting);
    }
    if(watcher.isRunning())details<<"扫描媒体";
    if(filing.isRunning())details<<"整理文件";
    if(!cleaning.isEmpty())details<<"清理缓存";
    if(preparing.isRunning())details<<"准备播放";
    if(awaiting>0)details<<"搜索资源";
    if(tracker&&tracker->working())details<<"检查自动下载";
    if(!fetchingTorrents.isEmpty())details<<"获取种子";
    if(subs->processing())details<<"处理字幕";
    if(details.isEmpty())return {};
    return {{"state",!transferAlerts.isEmpty()?"error":running?"running":"busy"},
            {"detail",details.join(" · ")}};
}

void Library::popupMenu(){
    if(draining||quitting)return;
    auto *menu=new QMenu;
    menu->setObjectName("libraryQuickMenu");
    connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
    connect(this,&QObject::destroyed,menu,&QObject::deleteLater);
    if(enabled()){
        menu->addAction("下载管理",this,&Library::openDownloads);
        if(!transferOrder.isEmpty()){
            const bool pause=!queuePaused;
            menu->addAction(pause?"暂停下载队列":"恢复下载队列",this,[this,pause]{pauseQueue(pause);});
        }
        if(!transferAlerts.isEmpty())menu->addAction("清除异常提示",this,[this]{
            transferAlerts.clear();
            emit railActivityChanged();
        });
        menu->addSeparator();
    }
    menu->addAction("重新扫描媒体",this,[this]{if(!draining&&!quitting)scan();});
    if(enabled())menu->addAction("下载设置",this,[this]{if(!draining&&!quitting)downloadSettings();});
    menu->popup(QCursor::pos());
}
