#include "downloads.h"
#include "library.h"
#include "download_source.h"
#include "../transfer/policy.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QProcess>
#include <QStorageInfo>
#include <QUrl>

namespace {
const QString endedKey="bt/ended";
const int seconds=60,averaged=5;
qint64 secondsLeft(qint64 bytes,qint64 speed){return speed>0?(bytes+speed-1)/speed:-1;}
}

Downloads::Downloads(Library *library):QObject(library),lib(library){
    for(int i=0;i<seconds;++i)speeds<<0;
    second.setInterval(1000);connect(&second,&QTimer::timeout,this,&Downloads::tick);
    hour.setInterval(3600*1000);connect(&hour,&QTimer::timeout,this,[this]{expire();});hour.start();
    grace.setSingleShot(true);grace.setInterval(6000);connect(&grace,&QTimer::timeout,this,&Downloads::settle);
    connect(lib,&Library::downloadsChanged,this,&Downloads::note);
}
int Downloads::keptDays(const QVariant &value){
    const int days=value.isValid()?value.toInt():30;
    return days<=0?0:days<=7?7:days<=30?30:90;
}
// Runs only while something is transferred, one short sum a second.
void Downloads::note(){
    if(!lib->workers.isEmpty()){if(!second.isActive())second.start();}
    emit changed();
}
void Downloads::tick(){
    qint64 sum=0;
    for(auto it=lib->workers.cbegin();it!=lib->workers.cend();++it){
        const auto speed=qMax<qint64>(0,lib->tasks.value(it.key())["speed"].toInteger());
        sum+=speed;
        auto &list=recent[it.key()];
        list<<speed;while(list.size()>averaged)list.removeFirst();
    }
    for(auto it=recent.begin();it!=recent.end();)if(lib->workers.contains(it.key()))++it;else it=recent.erase(it);
    speeds.removeFirst();speeds<<sum;
    peak=qMax(peak,sum);
    if(watched)emit ticked();
    if(lib->workers.isEmpty()){
        second.stop();
        // The last run is over: the next one begins with an empty picture.
        speeds.fill(0);
        if(watched)emit ticked();
    }
}
void Downloads::watch(bool on){
    if(watched==on)return;
    watched=on;
    if(on){emit changed();emit ticked();}
}
QVariantList Downloads::curve()const{
    QVariantList list;for(const auto n:speeds)list<<n;
    return list;
}
qint64 Downloads::mean(int id)const{
    const auto list=recent.value(id);
    if(list.isEmpty())return lib->tasks.value(id)["speed"].toInteger();
    qint64 sum=0;for(const auto n:list)sum+=n;
    return sum/list.size();
}
QVariantList Downloads::stopped()const{return lib->prefs.value(endedKey).toList();}
QVariantList Downloads::rows()const{
    QVariantList list;
    QHash<int,int> places;
    QList<int> queue;
    for(int id:lib->transferOrder)if(!lib->workers.contains(id)){places.insert(id,int(queue.size()));queue<<id;}
    const bool held=lib->state("busy").toBool()&&lib->prefs.value("bt/policy").toInt()==2;
    for(auto it=lib->tasks.cbegin();it!=lib->tasks.cend();++it){
        const int id=it.key();
        const auto &job=it.value();
        if(leaving.contains(id)||(lib->removals.contains(id)&&!lib->cleaning.contains(id)&&!lib->workers.contains(id)))continue;
        const bool active=lib->workers.contains(id),complete=job["complete"].toBool(),queued=places.contains(id);
        const auto files=job["videoPaths"].toObject();
        const auto size=job["size"].toInteger(),received=job["received"].toInteger();
        const auto text=job["state"].toString();
        const int missing=job["missingCount"].toInt();
        const bool gone=complete&&missing>0&&missing>=files.size();
        const bool stopping=active&&lib->workers.value(id)->property("stopping").toBool();
        QString name=job["name"].toString(),state,note,warn;
        if(complete&&files.size()==1)name=QFileInfo(files.constBegin().key()).fileName();
        if(gone)state="gone";
        else if(complete){
            state="done";
            if(active)note="正在做种";
            else if(missing)warn=QString("部分文件已删除（%1/%2）").arg(missing).arg(files.size());
            if(job["replaced"].toBool())note="已换版";
        }else if(active&&!lib->queuePaused){
            state="run";
            if(stopping)note=lib->removals.contains(id)?"正在取消":"正在暂停";
            else if(text=="获取元数据"){
                note=job["peers"].toInt()?"正在读取资源信息":job["candidates"].toInt()?"正在连接":"正在寻找来源";
                if(job["metadataWait"].toInt()>=60)warn=QString("已等待 %1 分钟，还没有找到来源").arg(job["metadataWait"].toInt()/60);
            }else if(text!="下载中"&&!text.startsWith("错误"))note=text;
            if(warn.isEmpty()&&job["idleSeconds"].toInt()>=30)warn="暂时没有收到数据";
        }else if(queued||active){
            state=lib->queuePaused?"pause":"queue";
            if(lib->queuePaused)note="全部暂停";
            else if(held)warn="通话或观影结束后继续";
            else if(lib->transfersHeld())warn="打开影视库后继续";
            else if(lib->probeAfter.value(id)>QDateTime::currentMSecsSinceEpoch())warn="暂时没有来源，稍后再试";
            if(job["verify"].toBool()&&note.isEmpty())note="等待校验";
        }else if(text.startsWith("错误")||text=="下载进程异常退出，可重试"||text=="下载进程未响应，已暂停，可重试"){
            state="fail";warn=text.startsWith("错误")?text.section("· ",1):text.section("，",0,0);
        }else{
            state="pause";
            const auto reason=text.section(" · ",1);
            if(!reason.isEmpty())warn=reason;
            else if(text!="已暂停"&&text!="启动中")warn=text;
        }
        const auto speed=active?mean(id):0;
        list<<QVariantMap{{"id",id},{"name",name},{"state",state},{"note",note},{"warn",warn},{"speed",speed},{"up",active?job["upload"].toInteger():0},
            {"left",state=="run"&&size>received?secondsLeft(size-received,speed):-1},{"size",size},{"received",received},
            {"fraction",size>0?qBound(0.,double(received)/size,1.):0.},{"peers",job["peers"].toInt()},{"identity",job["identity"].toString()},{"site",job["site"].toString()},
            {"seeding",complete&&active},{"bare",!complete&&!size&&!job["identity"].toString().isEmpty()},{"at",complete?job["completedAt"].toInteger():job["endedAt"].toInteger()},{"place",places.value(id,-1)},{"last",int(queue.size())-1}};
    }
    for(const auto &v:stopped()){
        auto row=v.toMap();
        // Still being taken away, or that failed: then the task itself says so.
        if(leaving.contains(row["id"].toInt())||lib->tasks.contains(row["id"].toInt()))continue;
        row["state"]="stop";row["left"]=-1;row["place"]=-1;row["speed"]=0;list<<row;
    }
    static const QStringList order{"run","queue","pause"};
    std::stable_sort(list.begin(),list.end(),[](const QVariant &a,const QVariant &b){
        const auto x=a.toMap(),y=b.toMap();
        const int i=order.indexOf(x["state"].toString()),j=order.indexOf(y["state"].toString());
        const int p=i<0?3:i,q=j<0?3:j;
        if(p!=q)return p<q;
        if(p==1)return x["place"].toInt()<y["place"].toInt();
        return p==3&&x["at"].toLongLong()>y["at"].toLongLong();
    });
    return list;
}
QVariantMap Downloads::totals()const{
    qint64 speed=0,up=0,rest=0;
    bool open=false,running=false;
    for(int id:lib->transferOrder){
        const auto job=lib->tasks.value(id);
        if(job["complete"].toBool())continue;
        open=true;
        rest+=qMax<qint64>(0,job["size"].toInteger()-job["received"].toInteger());
        running=running||lib->workers.contains(id);
    }
    for(int id:lib->workers.keys()){speed+=mean(id);up+=lib->tasks.value(id)["upload"].toInteger();}
    const auto root=lib->prefs.value("sort/default").toString();
    const QStorageInfo disk(watched?root:QString());
    return {{"speed",speed},{"up",up},{"peak",peak},{"left",running?secondsLeft(rest,speed):-1},{"open",open},{"running",running},
        {"paused",lib->queuePaused},{"free",root.isEmpty()||!disk.isValid()?-1:disk.bytesAvailable()},{"limit",lib->activeLimit()}};
}

// ---- what the keys do
void Downloads::pause(int id){
    if(!lib->tasks.contains(id)||lib->removals.contains(id))return;
    if(lib->workers.contains(id)){lib->stopJob(id);return;}
    if(!lib->transferOrder.removeOne(id))return;
    lib->probeAfter.remove(id);lib->deferredCounters.remove(id);
    auto &job=lib->tasks[id];
    job["verify"]=false;job["state"]=job["complete"].toBool()?"已完成":"已暂停";
    lib->saveJob(id);lib->dispatchTransfers();
}
void Downloads::resume(int id){
    if(!lib->tasks.contains(id)||lib->removals.contains(id)||lib->workers.contains(id))return;
    if(lib->queuePaused&&lib->transferOrder.contains(id)){
        // One of the paused ones goes on alone, the others stay with the reason of their own.
        const auto others=lib->transferOrder;
        lib->queuePaused=false;
        for(int other:others)if(other!=id&&!lib->workers.contains(other)){lib->transferOrder.removeOne(other);lib->tasks[other]["state"]="已暂停";lib->saveJob(other);}
        lib->dispatchTransfers();return;
    }
    auto &job=lib->tasks[id];
    if(!job["complete"].toBool()&&!job.value("pendingRecheck").toBool()&&lib->installed("organize")&&lib->prefs.value("sort/auto",true).toBool()
       &&job["target"].toString().isEmpty()&&lib->requireMediaRoot().isEmpty())return;
    job["seed"]=job["complete"].toBool()||job["seed"].toBool();
    job["verify"]=job["complete"].toBool()||job["verify"].toBool();
    lib->startJob(id);
}
void Downloads::pauseAll(bool on){lib->pauseQueue(on);}
void Downloads::move(int id,int direction){lib->moveQueued(id,direction);}
void Downloads::cancel(int id,bool keep){
    if(!lib->tasks.contains(id)||lib->removals.contains(id)||lib->quitting)return;
    const auto job=lib->tasks.value(id);
    if(job["complete"].toBool())return;
    const auto source=job["identity"].toString().isEmpty()?QString():download::magnet(job["identity"].toString());
    auto saved=QString::fromUtf8(download::readFile(lib->home+"/tasks/"+QString::number(id)+"/magnet.txt",8192)).trimmed();
    if(!saved.startsWith("magnet:?"))saved=source;
    // The folder of this one task only, and only when nothing else lives in it.
    const bool clean=!keep&&lib->cleanupBlock(id).isEmpty();
    auto list=stopped();
    list.removeIf([id](const QVariant &v){return v.toMap()["id"].toInt()==id;});
    list.prepend(QVariantMap{{"id",id},{"name",job["name"].toString()},{"size",job["size"].toInteger()},{"received",job["received"].toInteger()},
        {"fraction",job["size"].toInteger()>0?double(job["received"].toInteger())/job["size"].toInteger():0.},{"identity",job["identity"].toString()},
        {"site",job["site"].toString()},{"magnet",saved},{"at",QDateTime::currentMSecsSinceEpoch()}});
    while(list.size()>200)list.removeLast();
    lib->prefs.setValue(endedKey,list);
    lib->dismiss(id,clean);
}
void Downloads::again(int id){
    for(const auto &v:stopped()){
        const auto row=v.toMap();
        if(row["id"].toInt()!=id)continue;
        if(row["magnet"].toString().isEmpty()){emit lib->toast("没有保存来源，请重新搜索",false);return;}
        // The folder of the cancelled one may still be on its way to the recycle bin.
        if(lib->tasks.contains(id)){emit lib->toast("正在取消，请稍后再试",false);return;}
        const auto before=lib->tasks.keys();
        lib->addJob(true,row["magnet"].toString(),row["name"].toString());
        if(lib->tasks.keys()!=before)drop({id});
        return;
    }
    if(!lib->tasks.contains(id)||lib->workers.contains(id))return;
    auto &job=lib->tasks[id];
    if(job["complete"].toBool()){
        if(!job["sourceMissing"].toBool())return;
        job["seed"]=false;job["verify"]=true;
    }
    lib->startJob(id);
}
void Downloads::run(int id,QString what){
    if(!lib->tasks.contains(id)||lib->removals.contains(id)||lib->quitting)return;
    auto worker=lib->workers.value(id);
    auto &job=lib->tasks[id];
    if(what=="open")lib->action("bt-open",id);
    else if(what=="folder"){
        auto dir=job["libraryDir"].toString();
        if(!QFileInfo(dir).isDir())dir=job["path"].toString();
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }else if(what=="verify"&&!worker&&!lib->transferOrder.contains(id)&&!job["sourceMissing"].toBool()){
        job["seed"]=false;job["verify"]=true;lib->startJob(id);
    }else if(what=="announce"&&worker)worker->write("{\"announce\":true}\n");
    else if(what=="torrent")QTimer::singleShot(0,lib,[lib=lib,id]{
        const auto file=QFileDialog::getOpenFileName(nullptr,"补充同一资源的种子文件",{},"种子文件 (*.torrent)");
        if(!file.isEmpty()&&!lib->quitting&&lib->tasks.contains(id))lib->attachTorrent(id,download::readFile(file));
    });
    else if(what=="limits")QTimer::singleShot(0,lib,[lib=lib,id]{lib->downloadSettings(id);});
    else if(what=="erase")QTimer::singleShot(0,lib,[lib=lib,id]{lib->removeJob(id,true);});
    else if(what=="magnet"&&!job["identity"].toString().isEmpty())
        QApplication::clipboard()->setText(download::magnet(job["identity"].toString()));
}

// ---- the records
void Downloads::forget(int id){
    settle();
    leaving={id};grace.start();emit changed();emit undone(true);
}
void Downloads::forgetAll(){
    settle();
    for(const auto &v:rows()){
        const auto row=v.toMap();
        const auto is=row["state"].toString();
        if((is=="done"&&!row["seeding"].toBool())||is=="gone"||is=="fail"||is=="stop")leaving<<row["id"].toInt();
    }
    if(leaving.isEmpty())return;
    grace.start();emit changed();emit undone(true);
}
void Downloads::undo(){grace.stop();leaving.clear();emit changed();emit undone(false);}
void Downloads::settle(){
    grace.stop();
    const auto ids=leaving;leaving.clear();
    if(ids.isEmpty())return;
    drop(ids);emit undone(false);
}
void Downloads::drop(QList<int> ids){
    auto list=stopped();
    if(list.removeIf([&](const QVariant &v){return ids.contains(v.toMap()["id"].toInt());}))lib->prefs.setValue(endedKey,list);
    // Files stay where they are.
    for(int id:ids)if(lib->tasks.contains(id)&&!lib->workers.contains(id))lib->dismiss(id,false);
    emit changed();
}
void Downloads::expire(const QDateTime &now){
    const int days=keptDays(lib->prefs.value("bt/keepDays"));
    if(!days||lib->quitting)return;
    const auto limit=now.addDays(-days).toMSecsSinceEpoch();
    QList<int> old;
    for(const auto &v:rows()){
        const auto row=v.toMap();
        const auto is=row["state"].toString();
        const auto at=row["at"].toLongLong();
        if(at>0&&at<limit&&!row["seeding"].toBool()&&(is=="done"||is=="gone"||is=="fail"||is=="stop"))old<<row["id"].toInt();
    }
    if(!old.isEmpty())drop(old);
}

// ---- the settings
void Downloads::pickFolder(QString from){
    // Out of the click first: the dialog runs a loop of its own.
    QTimer::singleShot(0,this,[this,from]{
        const auto path=QFileDialog::getExistingDirectory(nullptr,"保存位置",from);
        if(!path.isEmpty()&&!lib->quitting)emit folderPicked(QDir::cleanPath(path));
    });
}
QVariantMap Downloads::settings()const{
    auto get=[&](QString key,QVariant other){return lib->prefs.value(key,other);};
    return {{"root",get("sort/default","")},{"active",lib->activeLimit()},{"down",get("down",0).toInt()},{"up",get("up",0).toInt()},
        {"policy",get("bt/policy",0).toInt()},{"quietDown",get("bt/down",1024).toInt()},{"quietUp",get("bt/up",128).toInt()},
        {"background",lib->backgroundTransfers()},{"seed",get("bt/seedAfter",false).toBool()},{"keep",keptDays(lib->prefs.value("bt/keepDays"))},
        {"files",get("bt/fileChoice",0).toInt()},{"versions",get("bt/keepVersions",false).toBool()},{"wait",get("bt/metadataMinutes",30).toInt()},
        {"peers",get("bt/connections",transfer_policy::defaultConnections).toInt()},{"disk",transfer_policy::disk(get("bt/diskThreads",transfer_policy::defaultDiskThreads).toInt())},
        {"cache",get("bt/cacheMiB",transfer_policy::defaultCacheMiB).toInt()},{"upnp",get("bt/upnp",false).toBool()},{"natpmp",get("bt/natpmp",false).toBool()},
        {"maxActive",transfer_policy::maxActive}};
}
QString Downloads::save(QVariantMap to){
    if(lib->quitting||lib->draining)return "正在退出";
    if(to.contains("root")&&to["root"]!=lib->prefs.value("sort/default").toString()&&
       !lib->setMediaRoot(to["root"].toString(),lib->prefs.value("sort/watch").toString()))return "不能使用这个目录";
    auto put=[&](QString from,QString key,int low,int high){if(to.contains(from))lib->prefs.setValue(key,qBound(low,to[from].toInt(),high));};
    auto flag=[&](QString from,QString key){if(to.contains(from))lib->prefs.setValue(key,to[from].toBool());};
    put("active","bt/active",1,transfer_policy::maxActive);
    put("down","down",0,1000000);put("up","up",0,1000000);
    put("policy","bt/policy",0,2);put("quietDown","bt/down",1,1000000);put("quietUp","bt/up",1,1000000);
    flag("seed","bt/seedAfter");put("keep","bt/keepDays",0,90);
    put("files","bt/fileChoice",0,2);flag("versions","bt/keepVersions");put("wait","bt/metadataMinutes",0,1440);
    put("peers","bt/connections",transfer_policy::minConnections,transfer_policy::maxConnections);
    put("cache","bt/cacheMiB",transfer_policy::minCacheMiB,transfer_policy::maxCacheMiB);
    if(to.contains("disk"))lib->prefs.setValue("bt/diskThreads",transfer_policy::disk(to["disk"].toInt()));
    flag("upnp","bt/upnp");flag("natpmp","bt/natpmp");
    if(to.contains("background")&&to["background"].toBool()!=lib->backgroundTransfers())lib->preference("policy/backgroundTransfers",to["background"].toBool());
    lib->dispatchTransfers();
    if(to.contains("keep"))expire();
    return {};
}
