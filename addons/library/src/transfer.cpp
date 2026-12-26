#include "titles.h"
#include "extras.h"
#include "platform_paths.h"
#include "library.h"
#include "tracker.h"
#include "download_source.h"
#include "../transfer/policy.h"
#include <QUuid>
#include <QDateTime>
#include <QFileDialog>
#include <QLineEdit>
#include <QUrlQuery>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QInputDialog>
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
#include <QStorageInfo>
#include <QMenu>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QTimer>
#include <QRandomGenerator>
#include <QPointer>
#include <QFormLayout>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QTabWidget>
#include <QLabel>
#include <QCryptographicHash>

namespace {
QByteArray line(const QJsonObject &obj) {
    return QJsonDocument(obj).toJson(QJsonDocument::Compact)+"\n";
}
QString taskPath(const QString &base,int id) {
    return base+"/tasks/"+QString::number(id);
}
bool storeBytes(const QString &file,const QByteArray &data){
    QSaveFile out(file);
    return out.open(QIODevice::WriteOnly)&&out.write(data)==data.size()&&out.commit();
}
QString formatted(qint64 n) { return QLocale().formattedDataSize(n); }
}

void Library::loadJobs() {
    QDir root(home+"/tasks");
    for (auto dir:root.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)) {
        auto id=dir.toInt();
        if (id<=0 || QString::number(id)!=dir) continue;
        const bool removed=!QFileInfo::exists(root.filePath(dir+"/job.json"));
        QFile fp(root.filePath(dir+(removed?"/removed.json":"/job.json")));
        if(QFileInfo(fp).isSymLink()||!fp.open(QIODevice::ReadOnly)||fp.size()>32*1024*1024)continue;
        auto job=QJsonDocument::fromJson(fp.readAll()).object();
        if (job["id"].toInt()!=id || !QDir::isAbsolutePath(job["path"].toString())) continue;
        if(removed){
            if(visibleStaged(job))retainedDownloads.insert(id,job);
            continue;
        }
        if(job["complete"].toBool()&&!job["completedAt"].toInteger()){
            const auto marker=QFileInfo(job["path"].toString()+"/.cinesync-skip");
            if(marker.isFile())job["completedAt"]=marker.lastModified().toMSecsSinceEpoch();
        }
        job["state"]=job["complete"].toBool()?"已完成":"已暂停";
        job["speed"]=0;
        job["upload"]=0;
        if(job["identity"].toString().isEmpty()){
            const auto config=root.filePath(dir);
            auto identity=download::identity(QString::fromUtf8(download::readFile(config+"/magnet.txt",8192)));
            if(identity.isEmpty())identity=download::torrentId(download::readFile(config+"/meta.torrent"));
            job["identity"]=identity;
        }
        tasks[id]=job;
    }
}

bool Library::smokeTransfer() {
    const QString dest=home+"/接收";
    const QString config=taskPath(home,7);
    if (!QDir().mkdir(config) || !QDir().mkdir(dest)) return false;
    QByteArray content="CineSync";
    auto hash=QCryptographicHash::hash(content,QCryptographicHash::Sha1);
    const QByteArray meta="d4:infod6:lengthi8e4:name8:test.mkv12:piece lengthi16384e6:pieces20:"+hash+"ee";
    auto write=[](const QString &path,const QByteArray &data) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(data)==data.size();
    };
    if (!write(config+"/meta.torrent",meta) || !write(dest+"/test.mkv",content)) return false;
    tasks[7]={{"id",7},{"name","loopback"},{"path",dest},{"offline",true},{"selected",QJsonArray{0}}};
    startJob(7);
    return true;
}
QVariantList Library::jobs() const {
    QVariantList rows;
    QHash<int,int> position;
    for(int id:transferOrder)if(!workers.contains(id))position.insert(id,int(position.size()+1));
    const bool held=state("busy").toBool()&&prefs.value("bt/policy").toInt()==2;
    QHash<QString,int> counts;
    for(const auto &job:tasks)++counts[job["identity"].toString()];
    for (auto id:tasks.keys()) {
        const auto j=tasks.value(id);
        QString name=j["name"].toString();
        const bool complete=j["complete"].toBool();
        const auto media=j["videoPaths"].toObject();
        const auto fileName=complete&&media.size()==1?QFileInfo(media.constBegin().key()).fileName():QString();
        if(!taskQuery.trimmed().isEmpty()){
            QStringList candidates{name};
            for(auto it=media.constBegin();it!=media.constEnd();++it)candidates<<QFileInfo(it.key()).fileName();
            auto selected=candidates.join(" ");
            const auto normalized=Titles::key(selected);
            for(const auto &family:Titles::aliases()){
                const auto group=family.toStringList();
                if(std::any_of(group.cbegin(),group.cend(),[&](const auto &alias){return normalized.contains(Titles::key(alias));}))
                    candidates.append(group);
            }
            if(!Titles::matches(selected,taskQuery,candidates))continue;
        }
        if(!fileName.isEmpty())name=fileName;
        const qint64 size=j["size"].toInteger(),received=j["received"].toInteger();
        const bool metadata=j["state"].toString()=="获取元数据";
        double fraction=size?qBound(0.,double(received)/size,1.):0.;
        QString sub=j["state"].toString()+"   ·   "+QString::number(fraction*100,'f',1)+"%   ·   "+formatted(received)+" / "+formatted(size);
        QString rates="↓ "+formatted(j["speed"].toInteger())+"/s     ↑ "+formatted(j["upload"].toInteger())+"/s";
        if(metadata){
            const int seconds=j["metadataWait"].toInt();
            const auto elapsed=seconds<60?QString("%1 秒").arg(seconds):QString("%1 分 %2 秒").arg(seconds/60).arg(seconds%60);
            sub=QString("获取元数据 · 已等待 %1 · 已重试 %2 次").arg(elapsed).arg(j["retries"].toInt());
            const int peers=j["peers"].toInt(),routes=j["routes"].toInt(),known=j["candidates"].toInt();
            QString reason;
            if(j["metadataErrors"].toInt())reason="收到无效元数据，正在重试";
            else if(peers)reason="已连接，等待对方发送元数据";
            else if(known)reason="已找到来源，正在尝试连接";
            else if(!routes)reason=seconds<10?"正在寻找网络节点":"尚未连上 DHT，可补充种子文件";
            else reason="尚未找到提供此资源的用户";
            const QString tracker=!j["trackers"].toInt()?"无 Tracker":
                j["trackerReplies"].toInt()?"Tracker 已响应":j["trackerErrors"].toInt()?"Tracker 请求失败":"等待 Tracker";
            rates=QString("%1 · DHT %2 · %3 · 已连接 %4 / %5").arg(reason).arg(routes).arg(tracker).arg(peers).arg(qMax(known,peers));
        }else if(workers.contains(id)&&!removals.contains(id)&&j["state"]!="正在暂停"){
            rates+=QString("     节点 %1 · 做种 %2").arg(j["peers"].toInt()).arg(j["seeds"].toInt());
            if(j["idleSeconds"].toInt()>=30)
                rates+=QString(" · 已有 %1 秒未收到分块 · 重试 %2 次").arg(j["idleSeconds"].toInt()).arg(j["retries"].toInt());
        }
        if(!workers.contains(id)){
            if(!size)sub=j["state"].toString();
            rates.clear();
        }
        const auto stamp=j["completedAt"].toInteger();
        const int missing=j["missingCount"].toInt();
        const bool deleted=complete&&missing>0&&missing>=media.size();
        if(complete){
            const auto time=stamp?QDateTime::fromMSecsSinceEpoch(stamp).toString("yyyy-MM-dd HH:mm"):QString("已完成");
            sub=time+"    "+formatted(size);
            rates=deleted?QString("本地文件已删除"):missing?QString("部分文件已删除（%1/%2）").arg(missing).arg(media.size()):QString();
            if(j["replaced"].toBool())rates.prepend("已换版 · ");
            if(missing&&!j["sourceMissing"].toBool())rates+=" · 下载原件仍保留";
            if(workers.contains(id))rates+=(rates.isEmpty()?"":" · ")+j["state"].toString()+" ↑ "+formatted(j["upload"].toInteger())+"/s";
        }
        const int rank=position.value(id);
        if(rank){
            const QString state=queuePaused?"队列已暂停":transfersHeld()?"等待打开影视库":held?"联机暂停":
                probeAfter.value(id)>QDateTime::currentMSecsSinceEpoch()?"暂无进度，稍后重试":"排队中";
            sub=QString("%1 · 第 %2 位").arg(state).arg(rank)+(size?QString("    %1 / %2").arg(formatted(received),formatted(size)):"");
            rates=j["seed"].toBool()?"等待做种":j["verify"].toBool()?"等待校验":"等待下载";
        }else if(workers.contains(id)&&!complete&&!metadata&&j["speed"].toInteger()>0&&size>received){
            const qint64 seconds=(size-received)/j["speed"].toInteger();
            rates+=seconds>=3600?QString("    剩余约 %1 小时 %2 分").arg(seconds/3600).arg(seconds%3600/60)
                  :seconds>=60?QString("    剩余约 %1 分").arg(seconds/60):"    剩余不到 1 分钟";
        }
        if(workers.contains(id)&&(prefs.value("bt/upnp").toBool()||prefs.value("bt/natpmp").toBool())&&!j["offline"].toBool()){
            if(j["mapping"].toInt()>0)rates+="    已映射端口";
            else if(j["mapping"].toInt()<0)rates+="    端口映射失败";
        }
        if(!j["identity"].toString().isEmpty()&&counts.value(j["identity"].toString())>1)rates+=(rates.isEmpty()?"重复任务":"    · 重复任务");
        rows<<QVariantMap{{"ident",id},{"title",name},{"sub",sub},{"detail",rates},
                          {"queuePosition",rank},{"active",workers.contains(id)},{"speed",j["speed"].toInteger()},
                          {"fraction",fraction},{"completed",complete},{"deleted",deleted},{"partial",missing>0&&!deleted},
                          {"completedAt",stamp},{"identity",j["identity"].toString()},{"badge","BT"},{"poster",""}};
    }
    std::stable_sort(rows.begin(),rows.end(),[](const QVariant &a,const QVariant &b){
        const auto x=a.toMap(),y=b.toMap();
        if(x["completed"].toBool()!=y["completed"].toBool())return !x["completed"].toBool();
        if(x["active"]!=y["active"])return x["active"].toBool();
        const int left=x["queuePosition"].toInt(),right=y["queuePosition"].toInt();
        if(left!=right)return left&&(!right||left<right);
        return x["completed"].toBool()&&x["completedAt"].toLongLong()>y["completedAt"].toLongLong();
    });
    return rows;
}
void Library::saveJob(int id) {
    QSaveFile fp(taskPath(home,id)+"/job.json");
    auto bytes=line(tasks.value(id));
    if (!fp.open(QIODevice::WriteOnly) || fp.write(bytes)!=bytes.size() || !fp.commit())
        {checkpointFailed=true;notify("未能保存任务状态，请检查磁盘空间");}
}
bool Library::attachTorrent(int id,const QByteArray &data){
    auto key=download::torrentId(data);
    if(key.isEmpty()||!tasks.contains(id)||removals.contains(id)||tasks[id]["identity"]!=key){
        emit toast("种子文件无效或与当前下载不匹配，原任务未更改",false);return false;
    }
    if(!storeBytes(taskPath(home,id)+"/meta.torrent",data)){
        emit toast("无法保存种子文件，请检查磁盘权限",false);return false;
    }
    if(workers.contains(id))stopWorker(id,true);
    else startJob(id);
    return true;
}
void Library::addJob(bool magnet,QString source,QString title,QString episodeKey,QString fallbackMagnet,int searchTicket) {
    const bool tracked=!episodeKey.isEmpty();
    if(tracked&&source.isEmpty())return;
    auto cancelled=[&]{return quitting||draining||!enabled()||(searchTicket!=-1&&searchTicket!=torrentTicket);};
    if(cancelled())return;
    QByteArray meta;
    QString key;
    if (magnet) {
        if(source.isEmpty())source=QInputDialog::getText(nullptr,"添加磁力链接","magnet:?xt=urn:…").trimmed();
        if (source.isEmpty()) return;
        key=download::identity(source);
        if (!source.startsWith("magnet:?",Qt::CaseInsensitive) || key.isEmpty() || source.size()>8192) {
            if(!tracked)QMessageBox::warning(nullptr,"下载管理","磁力链接无效");
            return;
        }
    } else {
        if(source.isEmpty())source=QFileDialog::getOpenFileName(nullptr,"添加种子",{},"种子文件 (*.torrent)");
        if (source.isEmpty()) return;
        if (QFileInfo(source).size()>16*1024*1024) {
            if(!tracked)QMessageBox::warning(nullptr,"下载管理","请选择小于 16 MiB 的种子");
            return;
        }
        meta=download::readFile(source);
        QString fileTitle;
        key=download::torrentId(meta,&fileTitle);
        if(title.isEmpty()&&!fileTitle.isEmpty())title=fileTitle;
        if(key.isEmpty()){emit toast("无法读取有效的种子文件",false);return;}
    }
    if(tracked)for(const auto &task:std::as_const(tasks))
        if(task["identity"]==key||task["episodeKey"]==episodeKey||
           (task["episodeKey"].toString().section('/',0,1)==episodeKey.section('/',0,1)&&
            (!episodeKey.endsWith("/upgrade")||!task["complete"].toBool())))return;
    // Asked for on the search page: its key turns into the progress there.
    const bool found=siteOf.contains(key);
    // The same BTIH may arrive as base32, hexadecimal, or a .torrent.
    auto duplicate=[&]{
        for(int id:tasks.keys()){
            const auto job=tasks.value(id);
            if(job["identity"]!=key)continue;
            if(removals.contains(id)){emit toast("相同任务正在移除，请稍后再试",false);return true;}
            const auto cfg=taskPath(home,id);
            const bool waiting=!job["complete"].toBool()&&!job["size"].toInteger()&&!QFileInfo::exists(cfg+"/meta.torrent");
            if(waiting&&!magnet){
                if(attachTorrent(id,meta))emit toast("已为已有任务补充种子文件",true);
            }else if(waiting&&magnet){
                auto old=QString::fromUtf8(download::readFile(cfg+"/magnet.txt",8192));
                auto merged=download::magnet(old,source);
                if(merged.count("&tr=")>old.count("&tr=")&&key.size()==40&&storeBytes(cfg+"/magnet.txt",merged.toUtf8())){
                    if(workers.contains(id))stopWorker(id,true);else startJob(id);
                    emit toast("已为原任务补充 Tracker",true);
                }else emit toast("已在下载列表中，未重复添加",false);
            }else emit toast("已在下载列表中，未重复添加",false);
            if(!found)emit openDownloads();
            return true;
        }
        return false;
    };
    if(duplicate())return;
    if(title.isEmpty())title=magnet?QUrlQuery(QUrl(source)).queryItemValue("dn",QUrl::FullyDecoded):QFileInfo(source).completeBaseName();
    if(title.trimmed().isEmpty())title="磁力任务";
    else if((!tracked&&!confirmVersion(title))||cancelled())return;
    const auto root=tracked?prefs.value("sort/default").toString():requireMediaRoot();
    if(tracked&&(!QFileInfo(root).isDir()||!QFileInfo(root).isWritable()||QFileInfo(root).isSymLink()))return;
    if(root.isEmpty()||cancelled()||duplicate())return;
    const bool staged=installed("organize")&&prefs.value("sort/auto",true).toBool()&&prefs.value("sort/mode")!="index";
    const auto parent=QDir(root).filePath(staged?".CineSync-Downloads":"待整理");
    const bool create=!QFileInfo::exists(parent);
    if((create&&!QDir().mkdir(parent))||QFileInfo(parent).canonicalFilePath().compare(parent,Qt::CaseInsensitive)!=0){
        if(!tracked)QMessageBox::warning(nullptr,"下载管理","无法在媒体库目录中创建下载缓存，请检查权限或更改目录。");
        return;
    }
#ifdef Q_OS_WIN
    if(staged&&create){
        auto path=QDir::toNativeSeparators(parent).toStdWString();
        SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_HIDDEN);
    }
#endif
    // Separate payloads prevent overlapping torrent filenames. The public library
    // contains the organized media, while the stable originals support resume and seeding.
    auto stem=cleanName(title.left(64));
    if(stem.isEmpty())stem="下载";
    auto target=QDir(parent).filePath(stem);
    for(int i=2;QFileInfo::exists(target)&&i<=10000;++i)
        target=QDir(parent).filePath(stem+QString(" (%1)").arg(i));
    int id=QRandomGenerator::global()->bounded(1,2000000000);
    const auto config=taskPath(home,id);
    if (!QDir().mkdir(config)) {
        if(!tracked)QMessageBox::warning(nullptr,"下载管理","无法创建任务记录");return;
    }
    if (!QDir().mkdir(target) || !QFile(target+"/.cinesync-incomplete").open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
        QDir().rmdir(config);
        if(!tracked)QMessageBox::warning(nullptr,"下载管理","无法创建下载目录");
        return;
    }
    auto owner=QUuid::createUuid().toString(QUuid::WithoutBraces);
    if(!storeBytes(target+"/.cinesync-owner",owner.toUtf8())||
       (!magnet&&!fallbackMagnet.isEmpty()&&download::identity(fallbackMagnet)==key&&!storeBytes(config+"/magnet.txt",download::magnet(fallbackMagnet).toUtf8()))||
       !storeBytes(config+(magnet?"/magnet.txt":"/meta.torrent"),magnet?source.toUtf8():meta)){
        // Roll back only the marker files created in our brand-new folder.
        QFile::remove(target+"/.cinesync-incomplete");QFile::remove(target+"/.cinesync-owner");
        QDir().rmdir(target);QDir().rmdir(config);
        emit toast("无法写入任务文件，未开始下载",false);return;
    }
    tasks[id]={{"identity",key},{"root",root},{"owner",owner},{"name",title},{"path",target},{"staged",staged},{"state","已暂停"},
               {"id",id},{"seed",!tracked&&prefs.value("bt/seedAfter",false).toBool()},{"complete",false}};
    if(const auto site=siteOf.take(key);!site.isEmpty())tasks[id]["site"]=site;
    if(tracked)tasks[id]["episodeKey"]=episodeKey;
    saveJob(id);
    startJob(id);
    if(!tracked&&!found)emit openDownloads();
}
QJsonObject transferLimits(QSettings &prefs,QJsonObject job,int count,bool busy){
    QJsonObject out;
    int policy=busy?prefs.value("bt/policy",0).toInt():0;
    out["hold"]=policy==2;
    out["connections"]=transfer_policy::connections(prefs.value("bt/connections",transfer_policy::defaultConnections).toInt());
    out["cacheMiB"]=transfer_policy::cache(prefs.value("bt/cacheMiB",transfer_policy::defaultCacheMiB).toInt());
    for(QString key:{"upnp","natpmp"})out[key]=!job["offline"].toBool()&&prefs.value("bt/"+key,false).toBool();
    out["metadataMinutes"]=qBound(0,prefs.value("bt/metadataMinutes",30).toInt(),1440);
    auto smaller=[](int x,int y){return x&&y?qMin(x,y):qMax(x,y);};
    for(QString k:{"down","up"}){
        int global=qBound(0,prefs.value(k,0).toInt(),1000000);
        if(policy==1)global=smaller(global,qBound(1,prefs.value("bt/"+k,k=="down"?1024:128).toInt(),1000000));
        int allowed=smaller(global*1024/qMax(1,count),qBound(0,job[k+"Cap"].toInt(),1000000)*1024);
        out[k]=allowed;
    }
    return out;
}
// Redistribute shares unused by capped jobs. A verified seed only needs upload.
QMap<int,QJsonObject> transferBudgets(QSettings &prefs,const QMap<int,QJsonObject> &active,bool busy){
    const auto totals=transferLimits(prefs,{},1,busy);
    QMap<int,QJsonObject> limits;
    for(auto i=active.cbegin();i!=active.cend();++i)limits[i.key()]=transferLimits(prefs,i.value(),1,busy);
    for(QString key:{"down","up"}){
        int remaining=totals[key].toInt();
        if(!remaining)continue;
        auto ids=active.keys();
        if(key=="down")ids.removeIf([&](int id){return active.value(id)["complete"].toBool();});
        const auto measure=key=="down"?"windowDown":"windowUp";
        const auto recovery=key=="down"?"recoverDown":"recoverUp";
        const int fair=remaining/qMax(1,int(ids.size()));
        const int probe=qMax(1,fair/12);
        if(ids.size()>1&&std::any_of(ids.cbegin(),ids.cend(),[&](int id){
            const auto job=active.value(id);
            return job[measure].toDouble(job[key=="down"?"speed":"upload"].toDouble())>=probe/2.;
        })){
            for(int id:ids){
                const auto job=active.value(id);
                const int cap=limits[id][key].toInt();
                const bool dormant=job.contains(measure)?job[measure].toDouble()<qMin(probe,cap)/4.:
                    key=="down"&&job["idleSeconds"].toInt()>=12&&job["speed"].toDouble()<probe/4.;
                // Let a returning peer ramp up over three budget ticks. A
                // new transfer gets a full observation window before probing.
                const int level=dormant?0:job[recovery].toInt(3);
                if(level<3)limits[id][key]=qMin(cap,qMax(probe,level*fair/3));
            }
        }
        std::sort(ids.begin(),ids.end(),[&](int a,int b){return limits.value(a)[key].toInt()<limits.value(b)[key].toInt();});
        int count=ids.size();
        for(int id:ids){
            const int share=qMin(remaining/count--,limits[id][key].toInt());
            limits[id][key]=share;remaining-=share;
        }
    }
    return limits;
}
void Library::applyLimits(){
    QMap<int,QJsonObject> active;
    for(auto it=workers.cbegin();it!=workers.cend();++it){
        const auto p=it.value();
        if(p->property("stopping").toBool())continue;
        auto job=tasks.value(it.key());
        for(const auto key:{"windowDown","windowUp","recoverDown","recoverUp"})
            if(p->property(key).isValid())job[key]=QJsonValue::fromVariant(p->property(key));
        active.insert(it.key(),job);
    }
    const auto limits=transferBudgets(prefs,active,state("busy").toBool());
    for(auto it=limits.cbegin();it!=limits.cend();++it){
        auto p=workers.value(it.key());
        const auto msg=line(it.value());
        if(p&&p->property("lastLimits").toByteArray()!=msg){
            p->setProperty("lastLimits",msg);
            p->write(msg);
        }
    }
}
void Library::downloadSettings(int id){
    if(id&&!tasks.contains(id))return;
    QDialog d;d.setWindowTitle(id?"任务限速":"下载设置");d.setMinimumWidth(id?360:482);
    QVBoxLayout body(&d);
    auto basic=new QWidget(&d);
    auto advanced=new QWidget(&d);
    advanced->setVisible(false);
    if(id)body.addWidget(basic);
    else{
        auto tabs=new QTabWidget;
        tabs->addTab(basic,"目录与限速");tabs->addTab(advanced,"任务队列与连接");
        body.addWidget(tabs);
    }
    QFormLayout form(basic);
    QComboBox filesPolicy,similarPolicy;
    if(!id){
        filesPolicy.addItems({"每次询问","全部下载","排除疑似附加视频"});
        filesPolicy.setCurrentIndex(prefs.value("bt/fileChoice",0).toInt());
        similarPolicy.addItems({"每次询问","保留已有版本并下载"});
        similarPolicy.setCurrentIndex(prefs.value("bt/keepVersions",false).toBool()?1:0);
        form.addRow("多文件下载",&filesPolicy);
        form.addRow("已有相似资源",&similarPolicy);
    }
    auto root=id?nullptr:folderField(form,"媒体库目录",prefs.value("sort/default").toString());
    if(root){
        root->setPlaceholderText("首次下载时选择");
        form.addRow(new QLabel("下载完成后按作品整理。已有资源迁移也使用此目录。"));
    }
    form.addRow(new QLabel(id?"0 表示只遵守全局限速。":"0 表示不限速。任务限速后多出的带宽会分给其他任务。"));
    auto number=[&](QString label,int value,int min=0){
        auto field=new QSpinBox;field->setRange(min,1000000);field->setValue(value);field->setSuffix(" KiB/s");form.addRow(label,field);return field;
    };
    auto down=number("下载",id?tasks[id]["downCap"].toInt():prefs.value("down").toInt());
    auto up=number("上传",id?tasks[id]["upCap"].toInt():prefs.value("up").toInt());
    QComboBox *policy=nullptr;QSpinBox *quietDown=nullptr,*quietUp=nullptr,*metadataMinutes=nullptr;
    QSpinBox *activeJobs=nullptr,*peers=nullptr,*cache=nullptr;
    QComboBox *disk=nullptr;
    QCheckBox *upnp=nullptr,*natpmp=nullptr;
    if(!id){
        metadataMinutes=new QSpinBox;metadataMinutes->setRange(0,1440);metadataMinutes->setSuffix(" 分钟");
        metadataMinutes->setSpecialValueText("一直等待");
        metadataMinutes->setValue(prefs.value("bt/metadataMinutes",30).toInt());
        form.addRow("元数据等待上限",metadataMinutes);
        policy=new QComboBox;policy->addItems({"照常下载","限制带宽","暂停传输"});
        policy->setCurrentIndex(prefs.value("bt/policy",0).toInt());form.addRow("通话或观影时",policy);
        quietDown=number("联机下载上限",prefs.value("bt/down",1024).toInt(),1);
        quietUp=number("联机上传上限",prefs.value("bt/up",128).toInt(),1);
        auto sync=[=]{quietDown->setEnabled(policy->currentIndex()==1);quietUp->setEnabled(policy->currentIndex()==1);};
        connect(policy,&QComboBox::currentIndexChanged,&d,sync);sync();
        form.addRow(new QLabel("结束最后一个连接时恢复。手动暂停的任务保持暂停。"));
        auto options=new QFormLayout(advanced);
        auto note=[&](QString text){
            auto label=new QLabel(text);label->setWordWrap(true);options->addRow(label);
        };
        activeJobs=new QSpinBox;activeJobs->setObjectName("activeJobs");
        activeJobs->setRange(1,transfer_policy::maxActive);activeJobs->setValue(activeLimit());
        options->addRow("同时活动的任务数",activeJobs);
        peers=new QSpinBox;peers->setObjectName("connections");
        peers->setRange(transfer_policy::minConnections,transfer_policy::maxConnections);
        peers->setValue(prefs.value("bt/connections",transfer_policy::defaultConnections).toInt());
        options->addRow("每个任务的连接上限",peers);
        note("下载、校验和做种共用名额。降低上限时，已启动的任务会继续，等有空位再启动下一项。");
        disk=new QComboBox;disk->setObjectName("diskThreads");
        disk->addItem("单线程 · 兼容模式",1);disk->addItem("2 线程 · 并行读写",2);disk->addItem("4 线程 · 并行读写",4);
        disk->setCurrentIndex(disk->findData(transfer_policy::disk(prefs.value("bt/diskThreads",transfer_policy::defaultDiskThreads).toInt())));
        options->addRow("每个任务的磁盘读写",disk);
        cache=new QSpinBox;cache->setObjectName("cacheMiB");cache->setSuffix(" MiB");
        cache->setRange(transfer_policy::minCacheMiB,transfer_policy::maxCacheMiB);
        cache->setValue(prefs.value("bt/cacheMiB",transfer_policy::defaultCacheMiB).toInt());
        options->addRow("每个任务的读写缓存",cache);
        note("线程数在下次启动任务时生效。并行读写使用独立缓存，同时运行多个任务会增加内存占用。");
        auto mapping=[&](QString key,QString title){
            auto box=new QCheckBox(title);box->setObjectName(key);
            box->setChecked(prefs.value("bt/"+key,false).toBool());options->addRow(box);
            return box;
        };
        upnp=mapping("upnp","通过 UPnP 请求端口映射");
        natpmp=mapping("natpmp","通过 NAT-PMP 请求端口映射");
        note("开启后，下载器会请求路由器允许外部节点连接本机 BT 端口。仅在可信网络中按需开启。");
    }
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText("保存");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    if(!id){
        auto reset=buttons->addButton("恢复队列与连接默认值",QDialogButtonBox::ResetRole);
        connect(reset,&QPushButton::clicked,&d,[=]{
            activeJobs->setValue(transfer_policy::defaultActive);peers->setValue(transfer_policy::defaultConnections);
            cache->setValue(transfer_policy::defaultCacheMiB);
            disk->setCurrentIndex(disk->findData(transfer_policy::defaultDiskThreads));upnp->setChecked(false);natpmp->setChecked(false);
        });
    }
    body.addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&d,[&]{
        if(quitting||draining){d.reject();return;}
        if(id||setMediaRoot(root->text(),prefs.value("sort/watch").toString()))d.accept();
        else {root->setFocus();root->selectAll();}
    });
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec()||quitting||draining)return;
    if(!id){
        prefs.setValue("bt/fileChoice",filesPolicy.currentIndex());
        prefs.setValue("bt/keepVersions",similarPolicy.currentIndex()==1);
        prefs.setValue("down",down->value());prefs.setValue("up",up->value());
        prefs.setValue("bt/metadataMinutes",metadataMinutes->value());
        prefs.setValue("bt/policy",policy->currentIndex());
        prefs.setValue("bt/down",quietDown->value());prefs.setValue("bt/up",quietUp->value());
        prefs.setValue("bt/active",activeJobs->value());prefs.setValue("bt/connections",peers->value());
        prefs.setValue("bt/diskThreads",disk->currentData().toInt());
        prefs.setValue("bt/cacheMiB",cache->value());
        prefs.setValue("bt/upnp",upnp->isChecked());prefs.setValue("bt/natpmp",natpmp->isChecked());
    }else if(tasks.contains(id)){
        tasks[id]["downCap"]=down->value();tasks[id]["upCap"]=up->value();saveJob(id);
    }
    dispatchTransfers();
}
void Library::completeDownload(int id){
    auto &j=tasks[id];auto path=j["path"].toString();
    if(!j["completedAt"].toInteger()||j["sourceMissing"].toBool())j["completedAt"]=QDateTime::currentMSecsSinceEpoch();
    j.remove("sourceMissing");
    auto marker=path+"/.cinesync-incomplete";
    if(QFileInfo::exists(marker)&&!QFile::remove(marker)){j["state"]="无法解除未完成标记";transferAlerts.insert(id);return;}
    if(quitting)return;
    if(!j["organized"].toBool()&&installed("organize")){
        pendingRoots<<path;pendingRoots.removeDuplicates();prefs.setValue("sort/pending",pendingRoots);
    }
    if(j["staged"].toBool())scan();
    else saveRoot(path);
}
QListWidget *downloadChoices(QWidget *parent,const QVariantList &files,QDialogButtonBox *buttons){
    auto list=new QListWidget(parent);
    for(const auto &entry:files){
        const auto data=entry.toList();
        if(data.size()!=3)continue;
        const auto path=data[1].toString(),kind=extraVideoKind(path);
        const auto label=kind.isEmpty()?QString():"【"+kind+"】 ";
        auto item=new QListWidgetItem(label+path+"    ·    "+formatted(data[2].toLongLong()),list);
        item->setData(Qt::UserRole,data[0]);
        item->setData(Qt::UserRole+1,kind);
        item->setToolTip(path);
        item->setCheckState(Qt::Checked);
    }
    int count=0;
    for(int i=0;i<list->count();++i)if(!list->item(i)->data(Qt::UserRole+1).toString().isEmpty())++count;
    if(count>0&&count<list->count()){
        auto skip=buttons->addButton(QString("取消勾选疑似附加视频（%1）").arg(count),QDialogButtonBox::ActionRole);
        skip->setAutoDefault(false);
        QObject::connect(skip,&QPushButton::clicked,list,[list]{
            for(int i=0;i<list->count();++i){
                auto item=list->item(i);
                if(!item->data(Qt::UserRole+1).toString().isEmpty())item->setCheckState(Qt::Unchecked);
            }
        });
    }
    return list;
}
// Persist rules, never file indexes: two torrents can order the same episodes differently.
int downloadRule(const QListWidget *list){
    bool all=true,mainOnly=true;
    for(int i=0;i<list->count();++i){
        auto item=list->item(i);
        const bool selected=item->checkState()==Qt::Checked;
        all&=selected;
        mainOnly&=selected==item->data(Qt::UserRole+1).toString().isEmpty();
    }
    return all?1:mainOnly?2:0;
}
bool Library::hasDownloadSpace(int id,qint64 total,bool sameSelection)const{
    if(total<=0)return true; // metadata is still pending
    const auto current=tasks.value(id);
    QStorageInfo disk(current["path"].toString());
    auto free=disk.bytesAvailable();
    if(!disk.isValid()||!disk.isReady()||free<0)return false;
    free-=prefs.value("sort/reserve",0).toLongLong()*1024*1024*1024;
    for(int other:workers.keys()){
        if(other==id)continue;
        const auto job=tasks.value(other);
        if(QStorageInfo(job["path"].toString()).rootPath()!=disk.rootPath())continue;
        const auto reserved=workers.value(other)->property("spaceBudget").toLongLong();
        const auto remaining=qMax<qint64>(0,qMax(job["size"].toInteger(),reserved)-qMax<qint64>(0,job["received"].toInteger()));
        if(remaining>free)return false;
        free-=remaining;
    }
    // A different selection must not spend the bytes of the old one.
    const auto written=sameSelection?qBound<qint64>(0,current["received"].toInteger(),total):0;
    return total-written<=free;
}
void Library::chooseFiles(int id,QVariantList files,QProcess *owner) {
    if(quitting||workers.value(id)!=owner||!owner||owner->property("stopping").toBool())return;
    QPointer<QProcess> process=workers[id];
    auto start=[&](const QJsonArray &chosen){
        if(!process||workers.value(id)!=process||process->property("stopping").toBool())return false;
        qint64 total=0;
        QSet<int> picks;
        for(auto item:chosen)picks.insert(item.toInt());
        for(const auto &v:files){
            const auto f=v.toList();
            if(!picks.contains(f.value(0).toInt()))continue;
            const auto part=f.value(2).toLongLong();
            if(part<0||part>std::numeric_limits<qint64>::max()-total){total=-1;break;}
            total+=part;
        }
        const bool same=chosen==tasks.value(id)["selected"].toArray();
        if(total<0||!hasDownloadSpace(id,total,same)){
            process->setProperty("spaceBlocked",true);
            stopJob(id);notify("下载已暂停，请检查目标盘可用空间及预留容量后继续");return false;
        }
        if(!same)tasks[id]["received"]=0;
        process->setProperty("spaceBudget",total);
        tasks[id]["selected"]=chosen;saveJob(id);
        process->write(line({{"selected",chosen}}));return true;
    };
    if(tasks[id].contains("episodeKey")&&!tasks[id]["manualFiles"].toBool()){
        auto selected=Tracker::safeSelection(files,tasks[id]["episodeKey"].toString().section('/',1).toInt());
        if(tasks[id]["episodeKey"].toString().endsWith("/upgrade")){
            const auto free=QStorageInfo(tasks[id]["path"].toString()).bytesAvailable();
            const auto reserve=prefs.value("sort/reserve",0).toLongLong()*1024*1024*1024;
            const auto size=files.value(0).toList().value(2).toLongLong();
            if(files.size()!=1||size<=0||size>(free-reserve)/2)selected={};
        }
        if(selected.isEmpty()){
            tasks[id]["manualFiles"]=true;
            saveJob(id);stopJob(id);return;
        }
        start(selected);return;
    }
    if(!tasks[id]["manualFiles"].toBool()&&files.size()==1&&files.first().toList().size()==3){
        QJsonArray selected{files.first().toList().first().toInt()};
        start(selected);
        return;
    }
    const bool manual=tasks[id]["manualFiles"].toBool();
    const int policy=manual?0:prefs.value("bt/fileChoice",0).toInt();
    if(policy==1||policy==2){
        QJsonArray chosen;
        bool valid=true;
        for(const auto &v:files){
            const auto f=v.toList();
            if(f.size()!=3){valid=false;break;}
            if(policy==1||extraVideoKind(f[1].toString()).isEmpty())chosen.append(f[0].toInt());
        }
        if(valid&&!chosen.isEmpty()){
            start(chosen);return;
        }
    }
    QDialog dlg;
    dlg.setWindowTitle("选择下载文件");
    dlg.resize(560,420);
    auto layout=new QVBoxLayout(&dlg);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dlg);
    auto list=downloadChoices(&dlg,files,buttons);
    layout->addWidget(list);
    QCheckBox remember("记住我的选择，下次不再询问");
    if(!manual){
        layout->addWidget(&remember);
        auto refresh=[&]{
            const int rule=downloadRule(list);
            remember.setEnabled(rule!=0);
            if(!rule)remember.setChecked(false);
            remember.setToolTip(rule==1?"以后全部下载":rule==2?"以后排除疑似附加视频":"手动选集仅对本次有效");
        };
        connect(list,&QListWidget::itemChanged,&remember,refresh);
        refresh();
    }
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    QJsonArray selected;
    connect(process,&QProcess::finished,&dlg,&QDialog::reject);
    if (dlg.exec()==QDialog::Accepted) {
        for (int i=0;i<list->count();++i)
            if (list->item(i)->checkState()==Qt::Checked) selected.append(list->item(i)->data(Qt::UserRole).toInt());
    }
    if (!process || workers.value(id)!=process || process->property("stopping").toBool()) return;
    if (selected.isEmpty()) { stopJob(id); return; }
    if(!start(selected))return;
    if(!manual&&remember.isChecked()&&downloadRule(list))prefs.setValue("bt/fileChoice",downloadRule(list));

}
void Library::readJob(int id) {
    auto p=workers.value(id);
    while (p && p->canReadLine()) {
        auto m=QJsonDocument::fromJson(p->readLine()).object();
        if(!tasks.contains(id)||workers.value(id)!=p||m.isEmpty())continue;
        p->setProperty("beat",QDateTime::currentMSecsSinceEpoch());
        auto &j=tasks[id];
        if(p->property("stopping").toBool()&&!m.contains("stopped"))continue;
        if (m.contains("files")) {
            auto data=m["files"].toArray().toVariantList();
            QTimer::singleShot(0,p,[this,id,data,p]{chooseFiles(id,data,p);});
        } else if(m["spaceBlocked"].toBool())p->setProperty("spaceBlocked",true);
        else if (m.contains("error")) j["state"]="错误 · "+m["error"].toString();
        else if(m["verified"].toBool()){j.remove("pendingRecheck");j["complete"]=true;j["verify"]=false;completeDownload(id);saveJob(id);applyLimits();}
        else if (m.contains("stopped")){
            p->setProperty("checkpoint",m["stopped"].toBool());
            j["complete"]=m["complete"].toBool();
        }
        else for (QString key:{"state","speed","upload","received","size","name","peers","seeds","trackers","metadataWait","retries",
                               "idleSeconds","routes","candidates","trackerErrors","trackerReplies","metadataErrors","mapping"})
            if (m.contains(key) && (QLatin1String("name")!=key || !m[key].toString().trimmed().isEmpty())) j[key]=m[key];
        if(m.contains("speed")&&!p->property("stopping").toBool()&&!quitting&&!draining&&!queuePaused&&!transfersHeld()){
            const auto now=QDateTime::currentMSecsSinceEpoch();
            if(now-p->property("budgetAt").toLongLong()>=4000){
                p->setProperty("budgetAt",now);
                const auto rates=transferLimits(prefs,j,workers.size(),state("busy").toBool());
                for(const auto k:{"down","up"}){
                    const auto measure=QLatin1String(k)=="down"?"windowDown":"windowUp";
                    const auto recovery=QLatin1String(k)=="down"?"recoverDown":"recoverUp";
                    p->setProperty(measure,m.value(measure).toVariant());
                    const int fair=rates[k].toInt();
                    if(!fair||!m.contains(measure))p->setProperty(recovery,{});
                    else if(m[measure].toDouble()<fair/48.)p->setProperty(recovery,0);
                    else if(p->property(recovery).isValid())p->setProperty(recovery,qMin(3,p->property(recovery).toInt()+1));
                }
                applyLimits();
            }
            const auto status=j["state"].toString();
            const int delay=status=="获取元数据"?150:90;
            if((status=="等待可用分块"||status=="获取元数据")&&!j.value("verify").toBool()&&!j.value("complete").toBool()
               &&qMax(m["idleSeconds"].toInt(),status=="获取元数据"?m["metadataWait"].toInt()-p->property("priorWait").toInt():0)>=delay
               &&!(state("busy").toBool()&&prefs.value("bt/policy").toInt()==2)){
                // A slot already being released (or already free) accounts
                // for one candidate. Do not evict three workers for one job.
                int active=0;
                for(auto worker:std::as_const(workers))if(!worker->property("stopping").toBool())++active;
                if(active<activeLimit())continue;
                bool available=false;
                for(int next:std::as_const(transferOrder)){
                    if(!tasks.contains(next)||workers.contains(next)||removals.contains(next)||probeAfter.value(next)>now)continue;
                    const auto candidate=tasks.value(next);
                    if(offlineTransfers&&!candidate["offline"].toBool())continue;
                    const auto path=candidate["path"].toString();
                    const auto owner=candidate["owner"].toString();
                    const QFileInfo dir(path);
                    if(!dir.isDir()||!dir.isWritable()||dir.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0||
                       (!owner.isEmpty()&&download::readFile(path+"/.cinesync-owner",128)!=owner.toUtf8()))continue;
                    available=true;
                    break;
                }
                if(!available)continue;
                const qint64 until=now+120000;
                probeAfter[id]=until;
                QTimer::singleShot(120000,Qt::PreciseTimer,this,[this,id,until]{
                    if(probeAfter.value(id)!=until)return;
                    probeAfter.remove(id);
                    if(transferOrder.contains(id))dispatchTransfers();
                });
                deferredCounters[id]={j["metadataWait"].toInt(),j["retries"].toInt()};
                stopWorker(id,true);
                j["state"]="暂无进度，稍后重试";
            }
        }
    }
    emit downloadsChanged();
}
void Library::stopJob(int id){probeAfter.remove(id);deferredCounters.remove(id);stopWorker(id);}
void Library::stopWorker(int id,bool restart,bool retain){
    auto p=workers.value(id);
    if(!p||!tasks.contains(id))return;
    const bool removing=removals.contains(id);
    const bool keep=(restart||retain)&&!removing;
    if(!keep&&!quitting&&!draining&&transferOrder.removeOne(id))saveTransferOrder();
    p->setProperty("requeue",keep);
    tasks[id]["state"]=removing?"正在移除":restart?"正在重新连接":"正在暂停";
    if(!p->property("stopping").toBool()){
        p->setProperty("stopping",true);
        p->write(line({{"stop",true}}));
    }
    // Wait for the worker's disk and resume-data barrier. A non-responsive
    // child cannot block the UI or permanently lock a download slot.
    QTimer::singleShot(removing&&removals.value(id)?1800:4800,p,[this,id,p]{
        if(workers.value(id)==p&&p->state()!=QProcess::NotRunning)p->kill();
    });
    if(!quitting)emit downloadsChanged();
}
void Library::startJob(int id) {
    if (draining || workers.contains(id) || !tasks.contains(id) || removals.contains(id) || quitting) return;
    if(offlineTransfers&&!tasks.value(id)["offline"].toBool())return;
    if(!transferOrder.contains(id)){
        transferOrder.append(id);
        saveJob(id); // A queued seed or verification must retain its requested mode.
    }
    dispatchTransfers();
}

int Library::activeLimit() const{
    return transfer_policy::active(prefs.value("bt/active",transfer_policy::defaultActive).toInt());
}
QVariantMap Library::transferStatus() const{
    qint64 down=0,up=0;
    int queued=0;
    for(int id:transferOrder)if(!workers.contains(id))++queued;
    for(int id:workers.keys()){
        const auto job=tasks.value(id);
        down+=job["speed"].toInteger();up+=job["upload"].toInteger();
    }
    return {{"active",workers.size()},{"limit",activeLimit()},{"queued",queued},{"paused",queuePaused},
            {"down",formatted(down)+"/s"},{"up",formatted(up)+"/s"}};
}
void Library::saveTransferOrder(){
    if(transferOrder.isEmpty())queuePaused=false;
    QStringList ids;
    for(int id:transferOrder)ids<<QString::number(id);
    const auto key=queuePaused?"bt/pausedQueue":"bt/resume";
    prefs.remove(queuePaused?"bt/resume":"bt/pausedQueue");
    if(ids.isEmpty())prefs.remove(key);
    else if(prefs.value(key).toStringList()!=ids)prefs.setValue(key,ids);
}
void Library::pauseQueue(bool pause){
    if(quitting||draining||pause==queuePaused||transferOrder.isEmpty())return;
    queuePaused=pause;
    saveTransferOrder();
    if(pause)for(int id:workers.keys()){
        if(transferOrder.contains(id)&&!workers[id]->property("stopping").toBool())
            stopWorker(id,false,true);
    }
    dispatchTransfers();
}
void Library::moveQueued(int id,int direction){
    if(quitting||draining||workers.contains(id)||!transferOrder.contains(id))return;
    int from=transferOrder.indexOf(id),to=from;
    for(int i=from+(direction<0?-1:1);i>=0&&i<transferOrder.size();i+=(direction<0?-1:1)){
        if(workers.contains(transferOrder[i]))continue;
        to=i;
        if(qAbs(direction)==1)break;
    }
    if(to!=from){
        transferOrder.move(from,to);
        saveTransferOrder();emit downloadsChanged();
    }
}
void Library::dispatchTransfers(){
    if(dispatching||quitting||draining||!enabled())return;
    dispatching=true;
    // Lowering the ceiling never interrupts disk checks or a pending file picker.
    const int ceiling=activeLimit();
    const bool busy=state("busy").toBool();
    setProperty("bandwidthBusy",busy);
    const bool held=busy&&prefs.value("bt/policy").toInt()==2;
    auto order=transferOrder;
    const auto now=QDateTime::currentMSecsSinceEpoch();
    for(int id:order){
        if(queuePaused||held||transfersHeld()||draining||quitting||workers.size()>=ceiling)break;
        if(workers.contains(id)||!transferOrder.contains(id)||probeAfter.value(id)>now)continue;
        if(tasks.contains(id)&&!removals.contains(id)&&(!offlineTransfers||tasks.value(id)["offline"].toBool()))
            launchJob(id);
        // Invalid/moved directories and failed starts must not block later jobs.
        if(!workers.contains(id)){transferOrder.removeOne(id);transferAlerts.insert(id);}
    }
    dispatching=false;
    saveTransferOrder();
    applyLimits();
    emit downloadsChanged();
}
void Library::launchJob(int id){
    transferAlerts.remove(id);
    auto &j=tasks[id];
    const auto path=j["path"].toString();
    if (!j["owner"].toString().isEmpty()&&download::readFile(path+"/.cinesync-owner",128)!=j["owner"].toString().toUtf8()){
        j["state"]="下载目录已更换，请核对原保存位置";emit downloadsChanged();return;
    }
    // An interrupted read-only check can be retried, but never authorizes
    // writing missing pieces or claiming that they were already verified.
    const bool wasComplete=(j["complete"].toBool()||j.value("pendingRecheck").toBool())
        &&!j["sourceMissing"].toBool()&&!j["selected"].toArray().isEmpty()&&!j["manualFiles"].toBool();
    // During verification received can drop to zero. A completed job must
    // be resumable even when a second full copy would not fit on disk.
    const bool shortOnSpace=j.contains("selected")&&!hasDownloadSpace(id,j["size"].toInteger(),!wasComplete);
    const bool checkOnly=wasComplete&&(shortOnSpace||j.value("pendingRecheck").toBool());
    if (!QFileInfo(path).isDir() || QFileInfo(path).canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0 ||
        (!checkOnly&&!QFile(path+"/.cinesync-incomplete").open(QIODevice::WriteOnly|QIODevice::Append))) {
        j["state"]="目录不可用";
        emit downloadsChanged();
        return;
    }
    j["state"]="启动中";
    j["mapping"]=0;
    for(const auto key:{"metadataWait","retries","peers","seeds","trackers","idleSeconds","routes","candidates","trackerReplies","trackerErrors","metadataErrors"})
        j[key]=0;
    if(checkOnly)j["pendingRecheck"]=true;
    else j.remove("pendingRecheck");
    j["complete"]=false;
    saveJob(id);
    auto p=new QProcess(this);
    workers[id]=p;
    p->setProperty("beat",QDateTime::currentMSecsSinceEpoch());
    auto watchdog=new QTimer(p);
    connect(watchdog,&QTimer::timeout,p,[this,p,id]{
        if(workers.value(id)!=p||p->property("stopping").toBool())return;
        if(QDateTime::currentMSecsSinceEpoch()-p->property("beat").toLongLong()>30000){
            p->setProperty("unresponsive",true);stopWorker(id);
        }
    });
    watchdog->start(2000);
    connect(p,&QProcess::readyReadStandardOutput,this,[this,id]{readJob(id);});
    auto finish=[this,id,p,path](int code){
        if (workers.value(id)!=p) return;
        readJob(id);
        if(!code&&!p->property("checkpoint").toBool())code=1;
        if(draining&&code!=0)checkpointFailed=true;
        workers.remove(id);
        p->deleteLater();
        const bool resume=p->property("requeue").toBool()&&(!code||queuePaused);
        if(!draining&&!quitting&&(!resume||!tasks.contains(id)))transferOrder.removeOne(id);
        if(!tasks.contains(id)){dispatchTransfers();return;}
        auto &j=tasks[id];
        j["speed"]=0;
        j["upload"]=0;
        // A magnet may have its only copy of the metadata in resume.bin.
        if(code&&!j["complete"].toBool()&&QFileInfo::exists(taskPath(home,id)+"/meta.torrent"))
            j["verify"]=true;
        if(removals.contains(id)){
            finishRemoval(id);dispatchTransfers();return;
        }
        if(p->property("unresponsive").toBool()||(code&&!p->property("stopping").toBool())||(draining&&code))
            transferAlerts.insert(id);
        if(j["complete"].toBool())j.remove("pendingRecheck");
        if(p->property("spaceBlocked").toBool()){
            j["state"]="已暂停 · 请检查磁盘空间和预留容量";
            if(j.take("pendingRecheck").toBool()){
                // The worker refused to fetch missing pieces. Do not reuse
                // pre-check byte counts when deciding if a retry can fit.
                j["received"]=0;
                if(hasDownloadSpace(id,j["size"].toInteger(),false))
                    j["state"]="已暂停 · 文件不完整，继续时将下载缺失部分";
                // Only a negative check result should hide a previously complete title.
                if(!QFile(path+"/.cinesync-incomplete").open(QIODevice::WriteOnly|QIODevice::Append)){
                    transferAlerts.insert(id);j["state"]="无法写入未完成标记";
                }
            }
        }
        else if(j["manualFiles"].toBool()&&!j.contains("selected"))j["state"]="已暂停 · 继续时请选择下载文件";
        else if(p->property("unresponsive").toBool())j["state"]="下载进程未响应，已暂停，可重试";
        else if(code&&p->property("stopping").toBool())j["state"]="已停止 · 继续时将校验进度";
        else if (!code && j["complete"].toBool()) {
            j["state"]="已完成";
            j["verify"]=false;
            if(QFileInfo::exists(path+"/.cinesync-incomplete"))completeDownload(id);
        } else if (!code) j["state"]="已暂停";
        else if (!j["state"].toString().startsWith("错误")) j["state"]="下载进程异常退出，可重试";
        if(!j["complete"].toBool())j["endedAt"]=QDateTime::currentMSecsSinceEpoch();
        saveJob(id);
        if(!draining&&!quitting&&j["complete"].toBool()&&!j["seed"].toBool())transferOrder.removeOne(id);
        dispatchTransfers();
    };
    connect(p,&QProcess::finished,this,[finish](int code,QProcess::ExitStatus result){
        finish(result==QProcess::NormalExit?code:1);
    });
    connect(p,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError err){
        if (err==QProcess::FailedToStart) finish(1);
    });
    if(shortOnSpace&&!checkOnly){
        p->setProperty("spaceBlocked",true);
        p->setProperty("stopping",true);
        finish(0);return;
    }
    auto config=j;
    // Force a real check while forbidding writes of missing pieces.
    if(checkOnly){config["checkOnly"]=true;config["verify"]=true;}
    // Older queues may have serialized missing optional fields as JSON null.
    // Let the worker use its own defaults for these fields on resume.
    for(const auto &key:config.keys())if(config.value(key).isNull())config.remove(key);
    probeAfter.remove(id);
    auto counters=deferredCounters.take(id);
    config["resumeWait"]=counters.first;
    config["resumeRetries"]=counters.second;
    p->setProperty("priorWait",counters.first);
    config["diskThreads"]=transfer_policy::disk(prefs.value("bt/diskThreads",transfer_policy::defaultDiskThreads).toInt());
    config["config"]=taskPath(home,id);
    const auto rates=transferLimits(prefs,j,workers.size(),state("busy").toBool());
    p->setProperty("lastLimits",line(rates));
    for(auto it=rates.begin();it!=rates.end();++it)config[it.key()]=it.value();
    p->start(helper+platform::worker,QStringList{});
    p->write(line(config));
}
void Library::jobMenu(int id) {
    if (draining||quitting||!tasks.contains(id)||removals.contains(id)) return;
    QMenu menu;
    QPointer<QProcess> owner=workers.value(id);
    const bool active=bool(owner);
    const bool stopping=active&&owner->property("stopping").toBool();
    const bool missing=tasks[id]["sourceMissing"].toBool();
    const bool queued=!active&&transferOrder.contains(id);
    auto resume=menu.addAction(active?"暂停 / 停止做种":queued?"移出队列并暂停":missing?"重新下载缺失文件…":tasks[id]["complete"].toBool()?"开始做种":"继续下载");
    resume->setEnabled(!stopping);
    QMap<QAction*,int> moves;
    if(queued){
        QList<int> pending;
        for(int key:transferOrder)if(!workers.contains(key))pending<<key;
        auto move=[&](QString label,int direction){
            auto action=menu.addAction(label);
            action->setEnabled((direction<0?pending.first():pending.last())!=id);
            moves[action]=direction;
        };
        move("队列置顶",-2);move("上移一位",-1);move("下移一位",1);move("队列置底",2);
        menu.addSeparator();
    }
    auto retry=active&&!stopping&&!tasks[id]["complete"].toBool()?menu.addAction("重新连接节点"):nullptr;
    auto attach=!tasks[id]["complete"].toBool()&&!tasks[id]["size"].toInteger()&&!tasks[id]["identity"].toString().isEmpty()&&
        QFileInfo::exists(taskPath(home,id)+"/magnet.txt")?menu.addAction("补充种子文件…"):nullptr;
    auto cap=menu.addAction("任务下载与上传限速…");
    auto verify=menu.addAction("重新校验");
    auto folder=menu.addAction("打开保存目录");
    menu.addSeparator();
    auto remove=menu.addAction("移除任务，保留文件");
    auto clean=menu.addAction("移除任务并清理文件…");
    verify->setEnabled(!active&&!queued&&!missing);
    auto item=menu.exec(QCursor::pos());
    if (!item || quitting || draining || !tasks.contains(id)||removals.contains(id)) return;
    if(moves.contains(item)){moveQueued(id,moves.value(item));return;}
    if(item==resume&&queued){
        if(!workers.contains(id)&&transferOrder.removeOne(id)){
            probeAfter.remove(id);
            deferredCounters.remove(id);
            tasks[id]["verify"]=false;
            tasks[id]["state"]=tasks[id]["complete"].toBool()?"已完成":"已暂停";
            saveJob(id);dispatchTransfers();
        }
        return;
    }
    if(item==remove||item==clean){removeJob(id,item==clean);return;}
    if(item==attach){
        const auto file=QFileDialog::getOpenFileName(nullptr,"补充同一资源的种子文件",{},"种子文件 (*.torrent)");
        if(!file.isEmpty()&&!quitting)attachTorrent(id,download::readFile(file));
        return;
    }
    if(item==retry){
        if(owner&&workers.value(id)==owner)owner->write(line({{"announce",true}}));
        else if(!workers.contains(id)&&!tasks[id]["complete"].toBool())startJob(id);
        return;
    }
    if(item!=folder&&item!=cap&&((active&&!owner)||workers.value(id)!=owner))return;
    if(item==cap)downloadSettings(id);
    else if (item==resume && active) stopJob(id);
    else if (item==folder) {
        auto dir=tasks[id]["libraryDir"].toString();
        if(!QFileInfo(dir).isDir())dir=tasks[id]["path"].toString();
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
    else if (item==verify || item==resume) {
        if(missing){
            if(QMessageBox::question(nullptr,"重新下载","将重新校验任务并下载缺失的文件，继续吗？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
            if(quitting||!tasks.contains(id)||workers.contains(id)||removals.contains(id))return;
        }
        if(!tasks[id]["complete"].toBool()&&!tasks[id].value("pendingRecheck").toBool()&&installed("organize")&&prefs.value("sort/auto",true).toBool()
           &&tasks[id]["target"].toString().isEmpty()&&requireMediaRoot().isEmpty())return;
        auto &j=tasks[id];
        j["seed"]=!missing && item==resume && (j["complete"].toBool() || j["seed"].toBool());
        j["verify"]=item==verify || j["complete"].toBool();
        startJob(id);
    }
}
