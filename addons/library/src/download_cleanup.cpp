#include "library.h"
#include "download_source.h"
#include "platform_paths.h"
#include <QtConcurrent>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QHeaderView>
#include <QProgressDialog>
#include <QPlainTextEdit>
#include <QTreeWidget>
#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
QString configPath(const QString &home,int id){return home+"/tasks/"+QString::number(id);}
bool linked(const QFileInfo &info){
    if(info.isSymLink()||info.isJunction())return true;
#ifdef Q_OS_WIN
    const auto path=QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
    auto attrs=GetFileAttributesW(path.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return true;
#endif
    return false;
}
bool physicalDir(QString path){
    auto info=QFileInfo(path);
    if(!info.isAbsolute()||!info.isDir()||info.isRoot()||path!=QDir::cleanPath(path)||
       info.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0)return false;
    while(!info.isRoot()){
        if(linked(info))return false;
        auto parent=info.absolutePath();
        if(parent==info.absoluteFilePath())return false;
        info=QFileInfo(parent);
    }
    return true;
}
bool containsPath(const QString &parent,const QString &file){
    if(parent.isEmpty()||file.isEmpty())return false;
    return !parent.compare(file,Qt::CaseInsensitive)||file.startsWith(parent+"/",Qt::CaseInsensitive);
}
bool authorizedPath(const QJsonObject &j,const QString &root){
    const QString path=j["path"].toString();
    const auto dir=QFileInfo(path).absolutePath();
    if(path.isEmpty()||root.isEmpty()||!QDir::isAbsolutePath(root)||path!=QDir::cleanPath(path))return false;
    auto expected=QDir(root).filePath(j["staged"].toBool()?".CineSync-Downloads":"待整理");
    if(dir.compare(expected,Qt::CaseInsensitive)!=0)return false;
    return physicalDir(dir)&&!linked(QFileInfo(path))&&(!QFileInfo::exists(path)||physicalDir(path));
}
QString recycle(const QJsonObject &job,const QString &root,const QString &cfg,const QString &worker){
    const auto path=job["path"].toString();
    if(!physicalDir(cfg)||!QFileInfo(cfg).isWritable()||!QFileInfo::exists(cfg+"/job.json")||QFileInfo::exists(cfg+"/removed.json")||!authorizedPath(job,root))return "目录校验失败，未清理";
    if(!QFileInfo::exists(path))return {};
    auto owner=job["owner"].toString();
    if(!owner.isEmpty()){
        if(download::readFile(path+"/.cinesync-owner",128)!=owner.toUtf8())return "下载目录的归属标记不匹配，文件已保留";
    }else if(!QFileInfo::exists(path+"/.cinesync-incomplete")&&!QFileInfo::exists(path+"/.cinesync-skip")){
        return "无法确认旧任务的下载目录，文件已保留";
    }
    // Older clients did not store the file list. Only read local torrent data.
    auto raw=download::readFile(cfg+"/payload.json",32*1024*1024);
    if(raw.isEmpty()&&(QFileInfo::exists(cfg+"/resume.bin")||QFileInfo::exists(cfg+"/meta.torrent"))){
        QProcess reader;
        reader.start(worker,QStringList{});
        reader.write(QJsonDocument(QJsonObject{{"inspect",cfg}}).toJson(QJsonDocument::Compact)+"\n");
        reader.closeWriteChannel();
        if(reader.waitForFinished(5000)&&reader.exitCode()==0)raw=reader.readAllStandardOutput();
        else if(reader.state()!=QProcess::NotRunning){reader.kill();reader.waitForFinished(1000);}
    }
    QSet<QString> known{".cinesync-incomplete",".cinesync-skip",".cinesync-skip.tmp"};
    if(!owner.isEmpty())known.insert(".cinesync-owner");
    auto hash=job["identity"].toString();
    if(!hash.isEmpty())known.insert("."+hash+".parts");
    QSet<QString> subdirs;
    const auto files=QJsonDocument::fromJson(raw).array();
    for(const auto &value:files){
        QString name=value.toArray().at(1).toString();
        if(name.isEmpty()||QDir::isAbsolutePath(name)||name!=QDir::cleanPath(name)||name.startsWith("../"))return "任务清单异常，文件已保留";
        known.insert(name);
        for(auto slash=name.indexOf('/');slash>=0;slash=name.indexOf('/',slash+1))
            subdirs.insert(name.left(slash));
    }
    // There can be unrelated subtitles or user files inside a task. Never
    // discard the directory if it differs from the torrent inventory.
    QDirIterator it(path,QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDirIterator::Subdirectories);
    while(it.hasNext()){
        it.next();const auto info=it.fileInfo();
        const auto rel=info.filePath().mid(path.size()+1);
        if(linked(info)||!info.isReadable()||(info.isDir()?!subdirs.contains(rel):!info.isFile()||!known.contains(rel)))
            return "目录含任务清单之外的文件或链接，未清理。请先核对保存目录";
    }
    if(!owner.isEmpty()&&download::readFile(path+"/.cinesync-owner",128)!=owner.toUtf8())return "下载目录已更换，已取消清理";
    if(!authorizedPath(job,root)||!QFile::moveToTrash(path))return "无法移至回收站，请关闭占用文件的程序或检查磁盘权限";
    return {};
}
}

namespace {
// The number of links is deliberately not part of the persistent identity.
// Adding a third hard link must neither invalidate a pair nor select that link.
QString identityOf(const FileStamp &f){
    if(!f.links||!f.inode)return {};
    return QString("%1/%2/%3/%4").arg(f.volume).arg(f.inode).arg(f.bytes).arg(f.modified);
}
bool managedSource(const QJsonObject &job,const QString &root,const QString &file){
    const auto dir=job["path"].toString();
    if(!job["complete"].toBool()||!job["staged"].toBool()||!file.startsWith(dir+"/")||
       QDir::cleanPath(file)!=file||!authorizedPath(job,root)||!physicalDir(QFileInfo(file).absolutePath()))return false;
    const QFileInfo marker(dir+"/.cinesync-skip"),owner(dir+"/.cinesync-owner");
    if(!marker.isFile()||linked(marker)||QFileInfo::exists(dir+"/.cinesync-incomplete"))return false;
    const auto token=job["owner"].toString();
    return token.isEmpty()||(!linked(owner)&&download::readFile(owner.filePath(),128)==token.toUtf8());
}
}

void Library::recordCacheLinks(const Filing &plan){
    for(auto it=tasks.begin();it!=tasks.end();++it){
        auto &job=it.value();
        const auto root=job["root"].toString(prefs.value("sort/default").toString());
        const auto dir=job["path"].toString();
        if(plan.mode=="move"){
            // Follow a verified move of the filed path only. A new copy or
            // extra hard link created from the library remains independent.
            auto pairs=job["filePairs"].toObject(),videos=job["videoPaths"].toObject();
            bool changed=false;
            for(auto p=pairs.begin();p!=pairs.end();++p){
                auto pair=p.value().toObject();
                const auto i=plan.from.indexOf(pair["target"].toString());
                if(i<0||pair["filed"]!=identityOf(plan.stamps[i])||!managedSource(job,root,p.key())||
                   pair["original"]!=identityOf(fileStamp(p.key())))continue;
                const auto moved=fileStamp(plan.to[i]);
                if(moved.bytes!=plan.stamps[i].bytes||identityOf(moved).isEmpty())continue;
                pair["filed"]=identityOf(moved);pair["target"]=plan.to[i];p.value()=pair;
                if(videos.contains(p.key()))videos[p.key()]=plan.to[i];
                changed=true;
            }
            if(changed){job["filePairs"]=pairs;job["videoPaths"]=videos;saveJob(it.key());}
            continue;
        }
        if(!managedSource(job,root,plan.source))continue;
        auto pairs=job["filePairs"].toObject();
        auto videos=job["videoPaths"].toObject();
        videos[plan.source]=plan.target;
        job["videoPaths"]=videos;
        // A user may have put other files in the staging directory. Only
        // snapshot paths actually included in the torrent, including subtitles.
        QHash<QString,qint64> inventory;
        const auto payload=download::readFile(configPath(home,it.key())+"/payload.json",32*1024*1024);
        const auto selected=job["selected"].toArray();
        for(const auto &v:QJsonDocument::fromJson(payload).array()){
            const auto item=v.toArray();
            if(item.size()!=3||(!selected.isEmpty()&&!selected.contains(item.at(0))))continue;
            inventory[dir+"/"+QDir::fromNativeSeparators(item.at(1).toString())]=item.at(2).toInteger(-1);
        }
        for(int i=0;i<plan.from.size();++i){
            const auto &source=plan.from[i],&target=plan.to[i];
            const auto a=fileStamp(source),b=fileStamp(target);
            if(inventory.value(source,-1)!=a.bytes||identityOf(a).isEmpty()||identityOf(b).isEmpty()||
               identityOf(a)!=identityOf(plan.stamps[i])||a.bytes!=b.bytes)continue;
            pairs[source]=QJsonObject{{"target",target},{"original",identityOf(a)},{"filed",identityOf(b)}};
        }
        job["filePairs"]=pairs;
        saveJob(it.key());
    }
}

QString Library::pairedCache(const QString &target,bool *unverified)const{
    const auto dest=fileStamp(target);
    QString result;
    for(const auto *collection:{&tasks,&retainedDownloads})for(const auto &job:*collection){
        if(!job["staged"].toBool())continue;
        const auto pairs=job["filePairs"].toObject(),videos=job["videoPaths"].toObject();
        auto paths=videos;
        for(auto p=pairs.constBegin();p!=pairs.constEnd();++p)
            if(!paths.contains(p.key()))paths.insert(p.key(),p.value().toObject()["target"]);
        for(auto p=paths.constBegin();p!=paths.constEnd();++p){
            if(p.value()!=target||p.key()==target||!QFileInfo::exists(p.key()))continue;
            const auto source=p.key();
            const auto pair=pairs[source].toObject();
            const auto original=fileStamp(source);
            const auto root=job["root"].toString(prefs.value("sort/default").toString());
            // Legacy records have no snapshot. Only an exact path mapping
            // to the very same physical file proves ownership in that case.
            const bool matches=pairs.contains(source)?
                pair["target"]==target&&pair["original"]==identityOf(original)&&pair["filed"]==identityOf(dest):
                original.links>=2&&original==dest;
            if(!result.isEmpty()||!matches||!original.inode||!dest.inode||
               !managedSource(job,root,source)||removals.contains(job["id"].toInt())){
                if(unverified)*unverified=true;
                return {};
            }
            result=source;
        }
    }
    return result;
}

int Library::seedingJob(const QString &path)const{
    for(auto it=workers.cbegin();it!=workers.cend();++it){
        const auto job=tasks.value(it.key());
        if(job["complete"].toBool()&&!job["verify"].toBool()&&!removals.contains(it.key())&&
           !it.value()->property("stopping").toBool()&&containsPath(job["path"].toString(),path))return it.key();
    }
    return 0;
}

bool Library::downloadInUse(const QString &path)const{
    for(auto it=tasks.cbegin();it!=tasks.cend();++it){
        if(!containsPath(it.value()["path"].toString(),path))continue;
        if(!it.value()["complete"].toBool()||workers.contains(it.key())||transferOrder.contains(it.key())||
           removals.contains(it.key())||cleaning.contains(it.key()))return true;
    }
    return false;
}

void Library::localVideoDeleted(const QString &path){
    bool changed=false;
    for(auto it=tasks.begin();it!=tasks.end();++it){
        auto &j=it.value();
        if(!j["complete"].toBool()||!containsPath(j["path"].toString(),path))continue;
        // This is history. Do not drop the other files or start a repair on the next launch.
        j["sourceMissing"]=true;j["seed"]=false;
        saveJob(it.key());changed=true;
    }
    if(changed)emit downloadsChanged();
    if(category=="重复文件"){category="全部影片";duplicates.clear();}
    scan();
}

void Library::includeDownloadRoots(QStringList &roots)const{
    // A removed download is no longer a task. Only a verified, retained
    // directory belonging to a configured library may contribute files.
    const auto configured=roots;
    for(const auto &job:retainedDownloads){
        const auto path=job["path"].toString();
        const auto root=QFileInfo(path).dir().absolutePath()+"/..";
        const auto base=QDir::cleanPath(root);
        if(!configured.contains(base,Qt::CaseInsensitive)||!authorizedPath(job,base))continue;
        const auto marker=QFileInfo(path+"/.cinesync-skip");
        if(!marker.isFile()||linked(marker)||QFileInfo::exists(path+"/.cinesync-incomplete"))continue;
        if(!job["owner"].toString().isEmpty()&&download::readFile(path+"/.cinesync-owner",128)!=job["owner"].toString().toUtf8())continue;
        if(!roots.contains(path,Qt::CaseInsensitive))roots.append(path);
    }
    for(const auto &job:tasks){
        const auto path=job["path"].toString();
        if(!removals.contains(job["id"].toInt())&&visibleStaged(job)&&
           !roots.contains(path,Qt::CaseInsensitive))roots.append(path);
    }
}

QString Library::cleanupBlock(int id)const{
    const auto job=tasks.value(id);
    const auto path=job["path"].toString();
    if(!authorizedPath(job,job["root"].toString(prefs.value("sort/default").toString())))
        return "该目录不是可确认的独立下载目录，只能移除任务并保留文件";
    for(auto it=tasks.cbegin();it!=tasks.cend();++it){
        const auto other=it.value()["path"].toString();
        if(it.key()!=id&&(containsPath(path,other)||containsPath(other,path)))return "其他任务正在使用此目录";
        if(containsPath(path,it.value()["libraryDir"].toString()))return "此目录包含已整理的媒体，未清理";
    }
    if(containsPath(path,playingPath)||containsPath(path,opening.value("path").toString()))return "请先关闭这个任务中正在播放的文件";
    auto involved=[&](const Filing &j){return containsPath(path,j.source)||containsPath(path,j.target);};
    if(involved(current)||std::any_of(waiting.cbegin(),waiting.cend(),involved))return "文件正在整理，请稍后重试";
    return {};
}
void Library::removeJob(int id,bool clean){
    if(quitting||!tasks.contains(id)||removals.contains(id))return;
    const auto job=tasks.value(id);
    if(clean){
        const auto reason=cleanupBlock(id);
        if(!reason.isEmpty()){emit toast(reason,false);return;}
        QMessageBox box(QMessageBox::Warning,"移除任务并清理文件",{},QMessageBox::Cancel);
        box.setTextFormat(Qt::PlainText);
        box.setText("停止并移除这项下载，将该任务的下载目录移到回收站？\n\n"+
            QDir::toNativeSeparators(job["path"].toString())+"\n\n已整理到影视库其他位置的文件会保留。");
        auto approve=box.addButton("移除并清理",QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if(box.clickedButton()!=approve||quitting||removals.contains(id)||tasks.value(id)["path"]!=job["path"])return;
    }
    removals[id]=clean;
    if(transferOrder.removeOne(id))saveTransferOrder();
    if(workers.contains(id))stopWorker(id);
    else finishRemoval(id);
}
void Library::dismiss(int id,bool clean){
    if(quitting||!tasks.contains(id)||removals.contains(id))return;
    quiet.insert(id);
    removals[id]=clean;
    if(transferOrder.removeOne(id))saveTransferOrder();
    if(workers.contains(id))stopWorker(id);
    else finishRemoval(id);
}
void Library::finishRemoval(int id){
    if(!removals.contains(id)||workers.contains(id)||cleaning.contains(id)||!tasks.contains(id))return;
    if(!removals.value(id)){retired(id,{});return;}
    auto error=cleanupBlock(id);
    if(!error.isEmpty()){retired(id,error);return;}
    const auto cfg=configPath(home,id);
    auto job=tasks.value(id);
    auto root=job["root"].toString(prefs.value("sort/default").toString());
    auto worker=helper+platform::worker;
    tasks[id]["state"]="正在清理文件";
    auto w=new QFutureWatcher<QString>(this);cleaning[id]=w;
    connect(w,&QFutureWatcher<QString>::finished,this,[this,w,id]{
        if(cleaning.take(id)!=w)return;
        const auto error=w->result();w->deleteLater();retired(id,error);
    });
    w->setFuture(QtConcurrent::run([job,root,cfg,worker]{return recycle(job,root,cfg,worker);}));
    emit downloadsChanged();
}
void Library::retired(int id,QString error){
    const bool clean=removals.take(id),silent=quiet.remove(id);
    const auto path=tasks.value(id)["path"].toString(),cfg=configPath(home,id);
    if(error.isEmpty()){
        if(!physicalDir(cfg)||!QFile::rename(cfg+"/job.json",cfg+"/removed.json"))
            error="未能移除任务记录，请检查任务目录的写入权限后重试";
    }
    if(!error.isEmpty()){
        tasks[id]["state"]=error;
        if(!quitting){emit downloadsChanged();emit toast(error,false);}
        return;
    }
    pendingRoots.removeAll(path);prefs.setValue("sort/pending",pendingRoots);
    transferAlerts.remove(id);
    const auto removed=tasks.take(id);
    if(!clean&&visibleStaged(removed))retainedDownloads.insert(id,removed);
    if(clean){
        auto roots=prefs.value("roots").toStringList();
        if(roots.removeAll(path))prefs.setValue("roots",roots);
        // Only this known set of application state files may be discarded.
        for(QString name:{"resume.bin","resume.bin.tmp","payload.json","payload.json.tmp","magnet.txt","meta.torrent","removed.json"}){
            auto file=QFileInfo(cfg+"/"+name);
            if(file.isFile()&&!linked(file))QFile::remove(file.absoluteFilePath());
        }
        QDir().rmdir(cfg); // succeeds only if empty
    }
    if(!quitting){
        if(clean||removed["complete"].toBool()||removed["pendingRecheck"].toBool())scan();
        emit downloadsChanged();
        if(!silent)emit toast(clean?"已移除任务并清理下载目录":"已移除任务，文件已保留",true);
    }
}

namespace {
struct CacheEntry {
    int id=0;
    QString path,target,reason;
    QMap<QString,FileStamp> files; // empty means protected
    bool directory=false;
    bool operator==(const CacheEntry &)const=default;
};
struct CacheScan {
    QString home,root;
    QMap<int,QJsonObject> jobs;
    QSet<int> retired,busy,recheck;
    QHash<QString,QString> filed;
    QSet<QString> playing;
    std::shared_ptr<std::atomic_bool> cancel=std::make_shared<std::atomic_bool>(false);
    QList<CacheEntry> run()const{
        QList<CacheEntry> out;
        QSet<QString> folders;
        QHash<QString,QList<int>> owners;
        if(!root.isEmpty())folders.insert(QDir(root).filePath(".CineSync-Downloads"));
        for(auto it=jobs.cbegin();it!=jobs.cend();++it){
            const auto &job=it.value();
            if(!job["staged"].toBool())continue;
            const auto dir=job["path"].toString();
            if(!authorizedPath(job,job["root"].toString(root)))continue;
            folders.insert(QFileInfo(dir).absolutePath());owners[dir].append(it.key());
        }
        const auto flags=QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot;
        for(const auto &folder:folders){
            if(!physicalDir(folder))continue;
            for(const auto &info:QDir(folder).entryInfoList(flags)){
                if(cancel->load())return {};
                const auto dir=info.absoluteFilePath();
                const auto ids=owners.value(dir);
                const auto id=ids.value(0);
                if(!recheck.isEmpty()&&!recheck.contains(id))continue;
                const auto job=jobs.value(id);
                auto keep=[&](const QString &why){out.append(CacheEntry{id,dir,{},why});};
                if(ids.size()!=1||!physicalDir(dir)){keep("归属不明确，保留");continue;}
                if(busy.contains(id)||!job["complete"].toBool()||QFileInfo::exists(dir+"/.cinesync-incomplete")){
                    keep("未完成或使用中，保留");continue;
                }
                const auto skip=dir+"/.cinesync-skip",owner=dir+"/.cinesync-owner";
                if(!managedSource(job,job["root"].toString(root),skip)||!fileStamp(skip).links){
                    keep("任务标记不匹配，保留");continue;
                }
                QMap<QString,FileStamp> markers{{skip,fileStamp(skip)}};
                if(!job["owner"].toString().isEmpty())markers[owner]=fileStamp(owner);
                const auto children=QDir(dir).entryList(flags);
                if(retired.contains(id)&&children.size()==markers.size()&&
                   std::all_of(children.cbegin(),children.cend(),[&](const auto &s){return markers.value(dir+"/"+s).links==1;})&&
                   QJsonDocument::fromJson(download::readFile(skip,16*1024*1024)).isArray()){
                    out.append(CacheEntry{id,dir,{},"已移除任务，仅剩标记",markers,true});continue;
                }
                auto paths=job["videoPaths"].toObject();
                const auto pairs=job["filePairs"].toObject();
                for(auto p=pairs.constBegin();p!=pairs.constEnd();++p)
                    if(!paths.contains(p.key()))paths[p.key()]=p.value().toObject()["target"];
                QHash<QString,qint64> payload;
                const auto data=download::readFile(configPath(home,id)+"/payload.json",32*1024*1024);
                const auto selected=job["selected"].toArray();
                for(auto v:QJsonDocument::fromJson(data).array()){
                    const auto item=v.toArray();
                    if(item.size()!=3||(!selected.isEmpty()&&!selected.contains(item.at(0))))continue;
                    payload[dir+"/"+QDir::fromNativeSeparators(item.at(1).toString())]=item.at(2).toInteger(-1);
                }
                int protectedCount=0,live=0;
                QDirIterator it(dir,flags,QDirIterator::Subdirectories);
                while(it.hasNext()){
                    if(cancel->load())return {};
                    const auto source=it.next();
                    if(markers.contains(source)||it.fileInfo().isDir())continue;
                    auto target=paths.value(source).toString();
                    if(target.isEmpty())target=filed.value(source);
                    if(target.isEmpty()||!QDir::isAbsolutePath(target)||target!=QDir::cleanPath(target)||
                       target.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive)){
                        ++protectedCount;continue;
                    }
                    if(QFileInfo::exists(target)||linked(QFileInfo(target))){++live;continue;}
                    const auto stamp=fileStamp(source);
                    const auto pair=pairs[source].toObject();
                    const bool recorded=pairs.contains(source)?
                        pair["original"]==identityOf(stamp)&&pair["target"]==target:
                        videoExtensions.contains(it.fileInfo().suffix().toLower())&&
                        (filed.value(source)==target||(!job["owner"].toString().isEmpty()&&payload.value(source,-1)==stamp.bytes));
                    if(!stamp.inode||stamp.links!=1||!recorded||playing.contains(source.toCaseFolded())||
                       !managedSource(job,job["root"].toString(root),source)||
                       !physicalDir(QFileInfo(target).absolutePath())){
                        ++protectedCount;continue;
                    }
                    out.append(CacheEntry{id,source,target,retired.contains(id)?"旧任务，入库文件缺失":"入库文件缺失",{{source,stamp}}});
                }
                if(live||protectedCount)keep(QString("入库文件仍在 %1，其他受保护文件 %2").arg(live).arg(protectedCount));
                else if(!retired.contains(id)&&children.size()==markers.size())keep("保留下载历史所需目录");
            }
        }
        return out;
    }
};
}

void Library::cacheCleanup(){
    auto snapshot=[&]{
        CacheScan s;s.home=home;s.root=prefs.value("sort/default").toString();
        s.jobs=retainedDownloads;
        for(auto id:retainedDownloads.keys())s.retired.insert(id);
        for(auto it=tasks.cbegin();it!=tasks.cend();++it){
            s.jobs[it.key()]=it.value();
            if(workers.contains(it.key())||transferOrder.contains(it.key())||removals.contains(it.key())||cleaning.contains(it.key()))s.busy.insert(it.key());
        }
        for(const auto &path:{playingPath,state("path").toString(),opening.value("path").toString()})s.playing.insert(path.toCaseFolded());
        for(const auto &v:library){
            const auto row=v.toMap();
            if(!row["downloadSource"].toBool())continue;
            auto path=row["path"].toString();
            const auto k=pathKey(path+"|"+row["sample"].toString());
            auto target=prefs.value("filedTarget/"+k).toString();
            if(!target.isEmpty())s.filed[path]=target;
        }
        return s;
    };
    auto busyNow=[&]{return quitting||filingActive||watcher.isRunning()||!waiting.isEmpty();};
    if(busyNow()){emit toast("正在整理或扫描，请完成后再清理缓存",false);return;}
    const auto start=snapshot();
    QProgressDialog busy("正在核对下载记录与入库文件…","取消",0,0);
    busy.setWindowTitle("扫描残留缓存");busy.setMinimumDuration(0);
    QFutureWatcher<QList<CacheEntry>> pending;
    connect(&pending,&QFutureWatcherBase::finished,&busy,&QDialog::accept);
    connect(&busy,&QProgressDialog::canceled,&busy,[&]{start.cancel->store(true);busy.reject();});
    pending.setFuture(QtConcurrent::run([start]{return start.run();}));
    if(!busy.exec()||start.cancel->load()||quitting){start.cancel->store(true);return;}
    const auto plan=pending.result();
    QDialog d;d.setWindowTitle("残留缓存清理计划");d.resize(870,500);
    QVBoxLayout layout(&d);
    auto intro=new QLabel("只扫描 M&C 下载缓存。入库文件也可能被移走，勾选前请核对路径。清理会保留下载历史。");
    intro->setWordWrap(true);layout.addWidget(intro);
    auto tree=new QTreeWidget;tree->setRootIsDecorated(false);
    tree->setHeaderLabels({"文件或目录","状态","大小"});tree->setTextElideMode(Qt::ElideMiddle);
    tree->header()->setStretchLastSection(false);tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    for(int col:{1,2})tree->header()->setSectionResizeMode(col,QHeaderView::ResizeToContents);
    layout.addWidget(tree);
    int eligible=0;
    for(int i=0;i<plan.size();++i){
        const auto &entry=plan[i];
        const auto name=QFileInfo(entry.path).fileName();
        const auto totals=entry.files.isEmpty()?QString("—"):entry.directory?QString("仅标记"):QLocale().formattedDataSize(entry.files.first().bytes);
        auto item=new QTreeWidgetItem(tree,{name,entry.reason,totals});
        item->setToolTip(0,QDir::toNativeSeparators(entry.path));
        if(!entry.files.isEmpty()){++eligible;item->setCheckState(0,Qt::Unchecked);}
        else item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);
    }
    auto detail=new QPlainTextEdit;detail->setReadOnly(true);detail->setMaximumHeight(94);layout.addWidget(detail);
    connect(tree,&QTreeWidget::currentItemChanged,&d,[&](QTreeWidgetItem *item){
        int i=tree->indexOfTopLevelItem(item);if(i<0)return;
        const auto &e=plan[i];
        detail->setPlainText("缓存位置  "+QDir::toNativeSeparators(e.path)+
            (e.target.isEmpty()?QString():"\n原入库位置  "+QDir::toNativeSeparators(e.target))+
            (e.directory?"\n只清理任务标记，随后尝试移除空目录。":""));
    });
    if(!plan.isEmpty())tree->setCurrentItem(tree->topLevelItem(0));
    else detail->setPlainText("未发现 M&C 下载缓存。");
    auto label=new QLabel;label->setWordWrap(true);layout.addWidget(label);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);layout.addWidget(buttons);
    auto trash=buttons->addButton("移至回收站…",QDialogButtonBox::ActionRole);
    auto erase=buttons->addButton("彻底清理…",QDialogButtonBox::DestructiveRole);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    QList<CacheEntry> chosen;
    auto update=[&]{
        chosen.clear();qint64 bytes=0;
        QMap<QPair<quint64,quint64>,int> counts;
        for(int i=0;i<plan.size();++i){
            if(plan[i].files.isEmpty()||tree->topLevelItem(i)->checkState(0)!=Qt::Checked)continue;
            chosen<<plan[i];
            for(const auto &stamp:plan[i].files)
                if(++counts[{stamp.volume,stamp.inode}]==stamp.links)bytes+=stamp.bytes;
        }
        label->setText(QString("可选 %1 项，保留 %2 项，已选 %3 项。彻底清理或清空回收站后预计释放 %4。")
                       .arg(eligible).arg(plan.size()-eligible).arg(chosen.size()).arg(QLocale().formattedDataSize(bytes)));
        trash->setEnabled(!chosen.isEmpty());erase->setEnabled(!chosen.isEmpty());
    };
    connect(tree,&QTreeWidget::itemChanged,&d,update);update();
    bool permanent=false;
    connect(trash,&QPushButton::clicked,&d,&QDialog::accept);
    connect(erase,&QPushButton::clicked,&d,[&]{permanent=true;d.accept();});
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec()||chosen.isEmpty()||quitting)return;
    QStringList files;
    for(const auto &e:chosen)for(auto it=e.files.cbegin();it!=e.files.cend();++it)files<<QDir::toNativeSeparators(it.key());
    QMessageBox box(QMessageBox::Warning,"确认清理下载缓存",{},QMessageBox::Cancel);
    box.setTextFormat(Qt::PlainText);
    box.setText((permanent?QString("彻底删除所选缓存？此操作无法撤销。"):QString("将所选缓存移至回收站？"))+"\n"+label->text()+"\n\n"+files.mid(0,5).join("\n"));
    if(files.size()>5)box.setDetailedText(files.join("\n"));
    auto yes=box.addButton(permanent?"确认彻底清理":"确认移至回收站",QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);box.exec();
    if(box.clickedButton()!=yes||quitting)return;
    // Re-check only the selected task directories. Never use a recursive
    // directory deletion, even when the original plan showed only markers.
    auto latest=snapshot();
    for(const auto &e:chosen)if(!latest.jobs.contains(e.id)||latest.jobs.value(e.id)["path"]!=start.jobs.value(e.id)["path"]||
        latest.jobs.value(e.id)["owner"]!=start.jobs.value(e.id)["owner"]){
        QMessageBox::warning(nullptr,"计划已变化","任务已变化，未执行清理。请重新扫描。");return;
    }
    for(const auto &e:chosen)latest.recheck.insert(e.id);
    const auto fresh=latest.run();
    for(const auto &e:chosen)if(busyNow()||!fresh.contains(e)||fileInUse(e.path)){
        QMessageBox::warning(nullptr,"计划已变化","任务、文件或目录已变化，未执行清理。请重新扫描。");return;
    }
    int done=0;QString failure;QSet<int> touched;
    for(const auto &entry:chosen){
        for(auto it=entry.files.cbegin();it!=entry.files.cend();++it){
            const auto &path=it.key();
            if(fileStamp(path)!=it.value()||fileInUse(path)||
               (!entry.target.isEmpty()&&(QFileInfo::exists(entry.target)||linked(QFileInfo(entry.target))))||
               !(permanent?QFile::remove(path):QFile::moveToTrash(path))){
                failure=path;break;
            }
            if(tasks.contains(entry.id))touched.insert(entry.id);
            ++done;
        }
        if(!failure.isEmpty())break;
        if(entry.directory)QDir().rmdir(entry.path); // never recurse, even if new files appeared
    }
    for(auto id:touched){tasks[id]["sourceMissing"]=true;tasks[id]["seed"]=false;saveJob(id);}
    if(done){emit downloadsChanged();scan();}
    const auto message=QString("已处理 %1 个缓存文件").arg(done)+(failure.isEmpty()?QString():"，已停止，未能处理 "+QDir::toNativeSeparators(failure));
    notify(message);emit toast(message,failure.isEmpty());
}
