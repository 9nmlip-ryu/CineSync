#include "titles.h"
#include "platform_paths.h"
#include "library.h"
#include "tracker.h"
#include "diary.h"
#include "covers.h"
#include "frames.h"
#include "archive.h"
#include "downloads.h"
#include "captions.h"

#include "vault.h"
#include <QApplication>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlInfo>
#include <QtConcurrentRun>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QFontDatabase>
#include <QDesktopServices>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <cmath>

QVariantList Library::aliases() const {return Titles::aliases();}
QVariantList Library::resolveTitles(const QVariantList &titles)const{return Titles::resolve(titles,titleRecords.values());}
bool Library::matchesTitle(const QString &text,const QString &query,const QStringList &titles)const{
    return Titles::matches(text,query,titles);
}

QObject *Library::captionService() const {return subs;}

Library::Library(const QString &base,const QString &worker,QObject *services,std::unique_ptr<QNetworkAccessManager> transport):
    host(services),home(base),helper(worker),prefs(base+"/native.ini",QSettings::IniFormat),
    injectedNetwork(bool(transport)),network(transport?std::move(transport):std::make_unique<QNetworkAccessManager>()){
    active<<"library";
    for(auto id:{"search","organize","art"})if(!prefs.value("disabled/"+QString(id),false).toBool())active<<id;
    if(installed("search"))active<<"download";
    if(!host||state("sync").toBool())active<<"sync";
    QDir().mkpath(home+"/tasks");
    tracker=new Tracker(this);
    subs=new Captions(this);
    journal=new Diary(this);
    posterDesk=new Covers(this);
    frameDesk=new Frames(this);
    past=new Archive(this);
    downloadDesk=new Downloads(this);
    changeDelay.setSingleShot(true);
    connect(&directoryChanges,&QFileSystemWatcher::directoryChanged,this,[this](const QString &dir){
        changedFolders.insert(dir);
        if(!quitting&&!draining&&(foreground||runMode()=="resident"))changeDelay.start(1800);
        else scannedOnOpen=false;
    });
    connect(&changeDelay,&QTimer::timeout,this,[this]{
        if(!quitting&&!draining&&(foreground||runMode()=="resident"))scanFolders(changedFolders.values());
        else scannedOnOpen=false;
    });
    searchRefresh.setSingleShot(true);
    connect(&searchRefresh,&QTimer::timeout,this,&Library::publishSearch);
    connect(this,&Library::downloadsChanged,this,&Library::railActivityChanged);
    connect(subs,&Captions::changed,this,&Library::railActivityChanged);
    for(auto *job:{static_cast<QFutureWatcherBase*>(&watcher),static_cast<QFutureWatcherBase*>(&filing)}){
        connect(job,&QFutureWatcherBase::started,this,&Library::railActivityChanged);
        connect(job,&QFutureWatcherBase::finished,this,&Library::railActivityChanged);
    }
    QSettings index(home+"/titles.ini",QSettings::IniFormat);
    for(const auto &k:index.allKeys())if(!k.startsWith("lookup/"))titleRecords[k]=index.value(k).toMap();
    titleRefresh.setSingleShot(true);
    connect(&titleRefresh,&QTimer::timeout,this,[this]{
        if(quitting)return;
        if(filingActive||watcher.isRunning()){titleRefresh.start(800);return;}
        indexTitles(library);render();refreshPictures();++revision;emit titlesChanged();
    });
    readBookmarks();
    startHistory();
    connect(&watcher,&QFutureWatcher<ScanResult>::finished,this,[this]{
        auto result=watcher.result();
        progressTick.stop();
        tracker->indexed(result.error.isEmpty()&&!stop->load());
        if(stop->load()){emit scanned();emit railActivityChanged();return;}
        if (!result.error.isEmpty()){
            indexedRoots.clear(); // reconcile a missed or partial change on the next scan
            scannedOnOpen=false;
            notify("未能更新目录  ·  "+result.error);
        }
        else {
            if(!quitting&&!draining&&started)watchFolders(result.directories);
            indexedDirs=result.directories;
            if(result.unchanged&&offlineRoots==result.offline){
                // Unchanged files can become eligible after the stability delay.
                if(!refresh&&!draining)automaticFiling(result.nonVideoRoots,true);
            }else{
                offlineRoots=result.offline;
                indexedRows=std::move(result.raw);
                library=std::move(result.rows);
                indexTitles(library);
                lostRows=std::move(result.lost);
                indexTitles(lostRows);
                markDownloadSources();
                subs->index();
                note=filingNote.isEmpty()?"选中作品后，可播放、一起看或整理文件":filingNote;
                if(!result.offline.isEmpty())note=QString("%1 个目录不可用，保留上次扫描的条目，重新连接后自动核对").arg(result.offline.size());
                classifyWorks();
                // A transfer may have finished after this scan took its snapshot.
                if (!refresh&&!draining) automaticFiling(result.nonVideoRoots);
                refreshPictures();
                render(result.retained>0);
                if(result.offline.isEmpty())past->readLog();
            }
        }
        emit scanned();
        if (refresh) { refresh=false; scan(); }
        else if(!changedFolders.isEmpty()&&!quitting&&!draining&&(foreground||runMode()=="resident"))changeDelay.start(250);
        emit railActivityChanged();
    });
    if (enabled()) {
        loadJobs();
        QTimer::singleShot(0,downloadDesk,[this]{downloadDesk->expire();});
        if(installed("organize"))pendingRoots=prefs.value("sort/pending").toStringList();
    }
}

QObject *Library::tracking()const{return tracker;}
QObject *Library::diary()const{return journal;}
QObject *Library::covers()const{return posterDesk;}
QObject *Library::frames()const{return frameDesk;}
QObject *Library::archive()const{return past;}
QObject *Library::downloads()const{return downloadDesk;}
void Library::activate(bool offline){
    if(state("skipHistory").toBool())prefs.setValue("skipHistory",true);
    if(setting("skipHistory"))call("history.policy",{{"skip",true}});
    if(started||quitting)return;
    started=true;
    if(!offline&&runMode()!="demand"){listenBookmarks();listening=true;}
    offlineTransfers=offline;
    if(!offline){tracker->start();journal->start();}
    if(enabled()){
        // Older releases understand bt/resume. Park a suspended queue separately
        // so rollback cannot turn a group pause into a request to reconnect.
        auto resume=prefs.value("bt/resume").toStringList();
        if(resume.isEmpty()){
            resume=prefs.value("bt/pausedQueue").toStringList();
            queuePaused=!resume.isEmpty();
        }
        QSet<int> seen;
        for(auto &id:resume){
            const int key=id.toInt();
            const auto job=tasks.value(key);
            if(!job.isEmpty()&&!seen.contains(key)&&(!offline||job["offline"].toBool())&&
               (!job["complete"].toBool()||job["seed"].toBool()||job["verify"].toBool())){
                transferOrder.append(key);
                seen.insert(key);
            }
        }
        if(transferOrder.isEmpty())queuePaused=false;
        dispatchTransfers();
    }
    if(runMode()!="demand"&&scanOnStartup()){
        scannedOnOpen=true;
        scan();
    }
}
void Library::applyActivity(){
    if(!started||quitting||draining)return;
    if(!listening&&!offlineTransfers&&(foreground||runMode()!="demand")){
        listenBookmarks();listening=true;
    }
    if(foreground){
        opened=true;
        if(!scannedOnOpen){scannedOnOpen=true;scan();}
    }
    if(!enabled())return;
    // A visibility hold never modifies the user's explicit queue pause.
    if(transfersHeld()){
        for(int id:workers.keys())
            if(!workers.value(id)->property("stopping").toBool())stopWorker(id,false,true);
    }
    dispatchTransfers();
}
void Library::setForeground(bool visible){
    if(foreground==visible)return;
    foreground=visible;
    applyActivity();
}
void Library::setRunMode(QString mode){
    if(draining||mode==runMode()||!QStringList{"tasks","resident","demand"}.contains(mode))return;
    prefs.setValue("policy/runMode",mode);
    emit policyChanged();
    applyActivity();
}
QUrl Library::modulePage(const QString &key)const{
    static const QMap<QString,QString> pages{{"library","Library.qml"},{"download","Collection.qml"},{"search","feeds.json"},{"organize","organize.json"},{"art","images.json"}};
    return !installed(key)||!pages.contains(key)?QUrl():QUrl("qrc:/"+pages.value(key));
}
QVariant Library::call(QString op,QVariantMap args)const{
    QVariant out;
    if(host)QMetaObject::invokeMethod(host,"invokeService",Qt::DirectConnection,Q_RETURN_ARG(QVariant,out),
        Q_ARG(QString,op),Q_ARG(QVariantMap,args));
    return out;
}
namespace {
bool samePlayback(const QVariantMap &source,const QVariantMap &row){
    if(source["path"]!=row["path"]||source["path"].toString().isEmpty())return false;
    const auto id=source["ident"].toInt();
    const auto sample=source["sample"].toString();
    return (!id||id==row["ident"].toInt())&&(sample.isEmpty()||sample==row["sample"]);
}
}
void Library::updatePlaybackRows(const QString &path){
    // Membership or a watched transition may change filtered views.
    if(category=="继续观看"||category=="已看"){render();return;}
    const auto changed=++rowRevision;
    for(auto *list:{&visible,&homeCatalogue}){
        for(qsizetype i=0;i<list->size();++i){
            auto r=list->at(i).toMap();
            if(r.value("path").toString()!=path)continue;
            const auto key="items/"+r["ident"].toString()+"/";
            const int pos=prefs.value(key+"position",0).toInt();
            r["position"]=pos;
            if(list==&visible){
                r["played"]=prefs.value(key+"played",0);
                r["seen"]=prefs.value(key+"seen").toBool();
                r["badge"]=r["seen"].toBool()?QVariant("已看"):r.value("_baseBadge");
                if(pos>0)r["badge"]=QString("%1:%2").arg(pos/60).arg(pos%60,2,10,QChar('0'));
            }
            auto found=viewRows.find(r["ident"].toInt());
            if(found!=viewRows.end()){
                if(list==&visible)found->view=r;
                else{
                    found->home=r;
                    auto &v=found->view;
                    v["position"]=pos;v["played"]=prefs.value(key+"played",0);
                    v["seen"]=prefs.value(key+"seen").toBool();
                    v["badge"]=v["seen"].toBool()?QVariant("已看"):v.value("_baseBadge");
                    if(pos>0)v["badge"]=QString("%1:%2").arg(pos/60).arg(pos%60,2,10,QChar('0'));
                }
            }
            if(found!=viewRows.end()){
                found->view["_revision"]=changed;
                if(list==&visible)r=found->view;
            }
            (*list)[i]=r;break;
        }
    }
    emit moviesChanged();emit homeRowsChanged();emit updated();
}
void Library::eventFromHost(QString topic,QVariantMap data){
    if(topic=="history.policy"){
        const bool skip=data.value("skip").toBool();
        prefs.setValue("skipHistory",skip);
        if(skip)recording.clear();
        emit updated();return;
    }
    if(quitting||draining)return;
    if(topic=="media.open"){
        for(const auto &v:library)if(v.toMap()["ident"].toInt()==data["id"].toInt()){play(v.toMap(),false,data["automatic"].toBool());break;}
    }else if(topic=="media.opening")opening=data;
    else if(topic=="media.opened"){
        playingPath=data["path"].toString();opening.clear();recording.clear();
        for(const auto &r:library)if(samePlayback(data,r.toMap())){
            if(setting("skipHistory")||data.value("_discardHistory").toBool())break;
            recording=r.toMap();
            recording["_playId"]=data.value("_playId");
            prefs.setValue("items/"+r.toMap()["ident"].toString()+"/played",QDateTime::currentSecsSinceEpoch());
            const auto row=decorate(r.toMap());
            if(journal->opened(row)){render();return;}
            break;
        }
        updatePlaybackRows(playingPath);
    }else if(topic=="media.closed"){
        auto path=playingPath;playingPath.clear();opening.clear();recording.clear();
        if(!path.isEmpty()){updatePlaybackRows(path);past->review();}else emit updated();
        frameDesk->resume();
    }
    else if(topic=="media.failed"){opening.clear();frameDesk->resume();notify(data["message"].toString());}
    else if(topic=="media.position"&&!setting("skipHistory")){
        if(recording.isEmpty()||data.value("_playId")!=recording.value("_playId")||
           !samePlayback(data,recording)||!opening.isEmpty()||data.value("_discardHistory").toBool())return;
        for(const auto &v:library)if(samePlayback(recording,v.toMap())){
            const auto key="items/"+v.toMap()["ident"].toString()+"/";
            double pos=data["position"].toDouble(),duration=data["duration"].toDouble();
            if(!qIsFinite(pos)||!qIsFinite(duration)||pos<0||duration<=0||pos>duration+1.)return;
            // Credits are often skipped: the last 15% (at most 10 minutes) counts as
            // watched. The resume point is kept until the very end.
            const bool end=duration>0&&pos>=duration*.96;
            const bool done=Diary::finished(pos,duration,0,false);
            prefs.setValue(key+"position",end?0.:pos);
            journal->record(decorate(v.toMap()),pos,duration,done);
            prefs.sync();break;
        }
    }else if(topic=="history.clear"){
        recording.clear();
        prefs.remove("resumeTarget");
        for(const auto &k:prefs.allKeys())if(k.startsWith("items/")&&k.endsWith("/position"))prefs.remove(k);
        journal->clearLog();
        render();
    }else if(topic=="session.changed"){
        const bool busy=state("busy").toBool();
        if(property("bandwidthBusy").toBool()!=busy){setProperty("bandwidthBusy",busy);dispatchTransfers();}
    }else if(topic=="link.receive"&&enabled())addJob(true,data["url"].toString());
    else if(topic=="media.manual")play(data,state("leading").toBool());
}
QObject *Library::needShelf(QObject *view){
    auto engine=qmlEngine(view);
    if(!sharedShelf&&engine){
        QQmlComponent maker(engine,QUrl("qrc:/Shelf.qml"),QQmlComponent::PreferSynchronous);
        sharedShelf=maker.createWithInitialProperties({{"provider",QVariant::fromValue<QObject*>(this)}},engine->rootContext());
        if(!sharedShelf){qWarning()<<maker.errors();return nullptr;}
        sharedShelf->setParent(this);QQmlEngine::setObjectOwnership(sharedShelf,QQmlEngine::CppOwnership);
        emit shelfChanged();
    }
    return sharedShelf;
}
bool Library::quiesce(){
    if(draining)return workers.isEmpty()&&!checkpointFailed;
    if(filingActive||preparing.isRunning()||!cleaning.isEmpty()||!removals.isEmpty())return false;
    draining=true;checkpointFailed=false;
    tracker->cancel();
    journal->stop();
    cancelSearch();
    emit railActivityChanged();
    saveTransferOrder();
    prefs.sync();
    if(prefs.status()!=QSettings::NoError){draining=false;emit railActivityChanged();return false;}
    auto failedStop=[&]{
        // Keep every pending job visible and recoverable, but don't retry
        // automatically while its checkpoint destination may still be full.
        draining=false;
        queuePaused=!transferOrder.isEmpty();
        saveTransferOrder();
        prefs.sync();
        emit downloadsChanged();
        notify("任务进度未能全部保存，已暂停队列。请检查保存目录后再继续。");
        return false;
    };
    for(int id:workers.keys())stopWorker(id,false,true);
    for(auto p:workers.values())if(p->state()!=QProcess::NotRunning&&!p->waitForFinished(12000)){
        return failedStop();
    }
    prefs.sync();
    if(!workers.isEmpty()||checkpointFailed||prefs.status()!=QSettings::NoError)return failedStop();
    return true;
}
Library::~Library(){
    tracker->cancel();
    cancelSearch();
    frameDesk->stop();past->stop();
    preparing.waitForFinished();
    quitting=true;
    stop->store(true);
    abortFile->store(true);
    filing.waitForFinished();
    for (auto id:workers.keys()) stopJob(id);
    for (auto p:workers.values()) {
        if (!p->waitForFinished(4800)) { p->kill(); p->waitForFinished(1200); }
    }
    // File cleanup may still be checking a large multi-file torrent.
    for(auto id:cleaning.keys()){
        auto cleanup=cleaning.take(id);
        cleanup->waitForFinished();retired(id,cleanup->result());
    }
    watcher.waitForFinished();

    verifier.waitForFinished();
}
void Library::offerUndo(QString text,std::function<bool()> restore,int timeout,QString key){
    if(undoStack.size()>=16)undoStack.removeFirst();
    const int id=++undoId;
    undoStack.append(UndoEntry{id,text,std::move(restore),std::move(key)});
    QTimer::singleShot(timeout,Qt::PreciseTimer,this,[this,id]{
        if(undoStack.removeIf([id](const UndoEntry &entry){return entry.id==id;}))emit undoChanged();
    });
    emit undoChanged();
}
void Library::undoRemoval(){
    if(undoStack.isEmpty()||quitting||draining)return;
    auto restore=undoStack.takeLast().restore;
    if(!restore())notify("该条目已经更改，未覆盖新内容");
    emit undoChanged();
}
bool Library::importDrop(const QList<QUrl> &urls){
    if(quitting||draining||urls.isEmpty()||urls.size()>256)return false;
    auto roots=prefs.value("roots").toStringList();
    int count=0;
    for(const auto &url:urls){
        if(!url.isLocalFile())continue;
        QFileInfo fi(url.toLocalFile());
        if(fi.isSymLink()||!fi.isReadable()||(!fi.isDir()&&(!fi.isFile()||!videoExtensions.contains(fi.suffix().toLower()))))continue;
        const auto path=fi.canonicalFilePath();
        if(path.isEmpty()||path.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive))continue;
        if(!roots.contains(path,Qt::CaseInsensitive))roots<<path;
        ++count;
    }
    if(!count){notify("请拖入本地视频或目录");return false;}
    prefs.setValue("roots",roots);scan();return true;
}
void Library::saveRoot(const QString &path) {
    auto roots=prefs.value("roots").toStringList();
    const auto resolved=QFileInfo(path).canonicalFilePath();
    if (resolved.isEmpty()) return;
    if (!roots.contains(resolved,Qt::CaseInsensitive)) roots.append(resolved);
    prefs.setValue("roots",roots);
    scan();
}
void Library::watchFolders(const QStringList &dirs){
    const auto prior=directoryChanges.directories();
    QSet<QString> before(prior.cbegin(),prior.cend()),after;
    for(const auto &dir:dirs){
        if(dir.compare(home,Qt::CaseInsensitive)==0||dir.startsWith(home+"/",Qt::CaseInsensitive)||
           dir.startsWith("//")||dir.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive))continue;
        after.insert(dir);
    }
    if(auto removed=before-after;!removed.isEmpty())directoryChanges.removePaths(removed.values());
    if(auto added=after-before;!added.isEmpty())directoryChanges.addPaths(added.values());
}
// Probe roots only. Never enumerate an unrelated disk for a reconnect.
bool Library::refreshAvailability(){
    if(watcher.isRunning()||filingActive||quitting||draining)return false;
    QStringList changed;
    for(const auto &root:std::as_const(indexedRoots)){
        const QFileInfo f(root);
        const bool available=f.isReadable()&&(f.isDir()||f.isFile())&&
            f.canonicalFilePath().compare(root,Qt::CaseInsensitive)==0;
        if(available==offlineRoots.contains(root))changed<<root;
    }
    if(changed.isEmpty())return false;
    scanFolders(changed);
    return true;
}
void Library::scan(){scanFolders({});}
void Library::scanFolders(QStringList dirs,bool periodic) {
    if (!installed("library")) return;
    if (watcher.isRunning()||filingActive) {
        if(dirs.isEmpty())refresh=true;
        else for(const auto &dir:std::as_const(dirs))changedFolders.insert(dir);
        return;
    }
    auto roots=prefs.value("roots").toStringList();
    includeDownloadRoots(roots);
    const bool poll=periodic&&roots==indexedRoots&&changedFolders.isEmpty();
    if(!dirs.isEmpty()){
        dirs.append(changedFolders.values());
        for(const auto &root:std::as_const(offlineRoots))if(QFileInfo(root).isReadable())dirs.append(root);
        // Sibling seasons share parent artwork and tvshow.nfo evidence.
        static const QRegularExpression season(R"(^\s*(?:s(?:eason)?[\s._-]*\d{1,3}|第[一二三四五六七八九十\d]+季|specials|sp|特典)\s*$)",QRegularExpression::CaseInsensitiveOption);
        for(auto &dir:dirs){
            const QFileInfo f(dir);
            if(season.match(f.fileName()).hasMatch()&&indexedDirs.contains(f.absolutePath()))dir=f.absolutePath();
        }
        dirs.removeDuplicates();
    }
    changeDelay.stop();changedFolders.clear();
    if(roots!=indexedRoots||dirs.size()>32||indexedRows.isEmpty())dirs.clear();
    indexedRoots=roots;
    for(const auto &dir:std::as_const(dirs)){
        if(!indexedDirs.contains(dir)&&!roots.contains(dir)){dirs.clear();break;}
    }
    if (roots.isEmpty()) {
        indexedRows.clear();indexedDirs.clear();offlineRoots.clear();
        tracker->indexed(false);
        watchFolders({});library.clear();subs->index();
        // The empty page already offers 添加目录; no hint in the footer.
        note.clear();
        render();
        return;
    }
    quietScan=poll;
    if(!poll)notify("正在后台更新影视库…");
    auto progress=std::make_shared<std::atomic_int>(0);
    progressTick.disconnect(this);
    connect(&progressTick,&QTimer::timeout,this,[this,progress]{
        if(watcher.isRunning()&&progress->load())notify(QString("正在后台更新影视库 · 已处理 %1 个文件").arg(progress->load()));
    });
    if(!poll)progressTick.start(600);
    watcher.setFuture(QtConcurrent::run([db=home+"/catalog.sqlite",roots,stop=stop,dirs,raw=indexedRows,
                                         known=indexedDirs,progress,poll]{
        auto result=scanProgress(db,roots,stop,dirs,raw,known,progress);
        // Compare the original rows on the worker, including local art, NFO
        // and file identity. User-initiated refresh always rebuilds the view.
        result.unchanged=poll&&result.raw==raw;
        return result;
    }));
    emit railActivityChanged();
}
void Library::render(bool incremental) {
    QHash<int,QVariantMap> prepared;
    if(!incremental)classifyWorks(&prepared);
    visible.clear();
    auto prior=std::move(viewRows);
    viewRows.clear();
    viewOrder.clear();
    viewRows.reserve(library.size());
    viewOrder.reserve(library.size());
    QSet<QPair<QString,QString>> preferredEpisodes;
    homeCatalogue.clear();
    for(const auto &v:std::as_const(library)){
        const auto r=v.toMap();
        if(r["sample"].toString().isEmpty()||prefs.value("preferred/"+r["ident"].toString())!=r["sample"])continue;
        if(QFileInfo::exists(r["path"].toString()))
        {
            const auto target=decorate(r);
            if(!target["omitted"].toBool()&&!prefs.value("items/"+target["ident"].toString()+"/hidden").toBool())
                preferredEpisodes.insert({target["groupId"].toString(),target["ep"].toString()});
        }
    }
    journal->invalidateIndex();
    QVariantList matchedCatalogue;
    auto append=[&](int id,ViewRow &&item){
        if(!item.match.isEmpty())matchedCatalogue.append(item.match);
        if(!item.home.isEmpty())homeCatalogue.append(item.home);
        viewOrder.append(id);
        viewRows.insert(id,std::move(item));
    };
    for (const auto &entry:std::as_const(library)) {
        auto source=entry.toMap();
        const int ident=source.value("ident").toInt();
        auto old=prior.take(ident);
        if(incremental&&!old.view.isEmpty()&&old.source==source&&!source.contains("extraParent")
           &&!prefs.contains("preferred/"+QString::number(ident))&&!prefs.contains("retired/"+QString::number(ident))){
            const auto group=old.view.value("groupId").toString();
            const auto inferredKind=inferred.value(group).first;
            if(inferredKind==old.view.value("category")&&!old.view.value("downloadSource").toBool()){
                append(ident,std::move(old));
                continue;
            }
        }
        ViewRow item;
        item.source=source;
        // Reuse the evidence pass, applying its group vote with the same
        // precedence as decorate(). Extras depend on a separately resolved parent.
        auto row=prepared.take(ident);
        if(row.isEmpty())row=decorate(source);
        else if(row.value("typeRank").toInt()<100){
            const auto vote=inferred.value(row.value("groupId").toString());
            if(categories.contains(vote.first)){
                row["category"]=vote.first;row["typeWhy"]=vote.second;row["typeRank"]=100;
            }
        }
        auto id=row["ident"].toString();
        QString key="items/"+id+"/";
        if (prefs.value(key+"hidden").toBool()||row["omitted"].toBool()) continue;
        const bool canMatch=!row.value("offline").toBool()&&!row.contains("extraKind");
        if(canMatch){
            row["title"]=prefs.value(key+"name",row.value("title"));
            Titles::matchKeys(row);
        }
        if(!row["sample"].toString().isEmpty()){
            row["preferred"]=prefs.value("preferred/"+id)==row["sample"];
            if(prefs.value("retired/"+id)==row["sample"]&&preferredEpisodes.contains({row["groupId"].toString(),row["ep"].toString()})){
                if(canMatch)matchedCatalogue.append(row);
                continue;
            }
        }
        row["position"]=prefs.value(key+"position",0);
        if(row["homeTitle"].toString().isEmpty())row["homeTitle"]=row.value("displayTitle",row["work"]);
        if(!row.value("offline").toBool())item.home=row;
        if(canMatch)item.match=item.home;
        item.later=prefs.value(key+"later").toBool();
        bool fav=prefs.value(key+"favorite").toBool();
        auto title=prefs.value(key+"name",row["title"]).toString();
        auto info=title+" "+row["displayTitle"].toString()+" "+row["year"].toString()+" "+row["detail"].toString()+" "+row["sub"].toString()+" "+row["badge"].toString();
        if(!old.text.isEmpty()&&old.source==source&&old.view.value("title")==title&&old.view.value("displayTitle")==row["displayTitle"]){
            item.text=old.text;item.aliases=old.aliases;
        }else{
            item.text=Titles::key(info);
            for(const auto &alias:row["aliases"].toStringList()+QStringList{title,row["displayTitle"].toString()})
                item.aliases<<Titles::key(alias);
        }
        QFileInfo fi(row["path"].toString());
        row["title"]=title;
        row["filename"]=fi.fileName();
        row["folder"]=fi.dir().dirName();
        row["location"]=QDir::toNativeSeparators(fi.absolutePath());
        row["ancestor"]=QFileInfo(fi.dir().absolutePath()).dir().dirName();
        row["size"]=QLocale().formattedDataSize(row["bytes"].toLongLong());
        row["customTitle"]=prefs.contains(key+"name");
        row["seriesName"]=row["work"];
        row["played"]=prefs.value(key+"played",0);
        auto seconds=prefs.value(key+"position",0).toInt();
        row["position"]=seconds;
        row["_baseBadge"]=row.value("badge");
        row["favorite"]=fav;
        row["seen"]=prefs.value(key+"seen").toBool();
        if (prefs.value(key+"seen").toBool()) row["badge"]="已看";
        if(seconds>0) row["badge"]=QString("%1:%2").arg(seconds/60).arg(seconds%60,2,10,QChar('0'));
        if(row.value("offline").toBool())row["badge"]="目录离线";
        row["_revision"]=++rowRevision;
        item.view=std::move(row);
        append(ident,std::move(item));
    }
    // What is left of the last view are files that are not there any more.
    QList<QVariantMap> lost;
    for(auto &old:prior)lost<<std::move(old.view);
    for(const auto &row:std::exchange(lostRows,{})){
        auto item=decorate(row.toMap());
        item["title"]=prefs.value("items/"+item["ident"].toString()+"/name",item["title"]);
        item["customTitle"]=prefs.contains("items/"+item["ident"].toString()+"/name");
        item["seriesName"]=item["work"];
        const QFileInfo fi(item["path"].toString());
        item["filename"]=fi.fileName();item["folder"]=fi.dir().dirName();
        lost<<item;
    }
    past->review(lost);
    filterRows();
    addWebRows();
    call("media.catalogue",{{"rows",matchedCatalogue},{"automatic",autoMatch()}});
    emit moviesChanged();emit homeRowsChanged();emit updated();
}
void Library::filterRows(){
    visible.clear();
    const bool kind=categories.contains(category);
    const auto term=query.simplified();
    for(int id:std::as_const(viewOrder)){
        const auto &item=viewRows.constFind(id).value();
        const auto &row=item.view;
        if(category=="最近添加"&&visible.size()>=40)break;
        if(category=="重复文件"&&!duplicates.contains(id))continue;
        if(category=="继续观看"&&row.value("position").toDouble()<=0)continue;
        if(category=="收藏"&&!row.value("favorite").toBool())continue;
        if(kind&&row.value("category").toString()!=category)continue;
        if(category=="已看"&&!row.value("seen").toBool())continue;
        if(category=="想看"&&!item.later)continue;
        if(!term.isEmpty()&&!Titles::matchesFolded(item.text,term,item.aliases))continue;
        visible.append(row);
    }
    for(qsizetype i=homeCatalogue.size()-links.size();i>=0&&i<homeCatalogue.size();++i){
        const auto row=homeCatalogue.at(i).toMap();
        if(!row.value("web").toBool())continue;
        if((kind&&row.value("category")!=category)||category=="重复文件"||category=="已看"||category=="想看")continue;
        if(Titles::matches(row.value("title").toString()+" "+row.value("sub").toString()+" "+row.value("displayTitle").toString(),
                            term,row.value("aliases").toStringList()+QStringList{row.value("title").toString(),row.value("displayTitle").toString()}))
            visible.append(row);
    }
    if(!kind&&category!="全部影片"&&category!="已看")return;
    for(const auto &v:past->rows()){
        const auto row=v.toMap();
        if((kind&&row.value("category")!=category)||(category=="已看"&&!row.value("seen").toBool()))continue;
        if(term.isEmpty()||Titles::matches(row.value("title").toString()+" "+row.value("displayTitle").toString()+" "+row.value("year").toString(),
                                           term,row.value("aliases").toStringList()+QStringList{row.value("title").toString(),row.value("displayTitle").toString()}))
            visible.append(row);
    }
}
void Library::search(const QString &words,bool download) {
    if (download) { taskQuery=words; emit downloadsChanged(); }
    else if(query!=words){query=words;filterRows();emit moviesChanged();emit updated();}
}
void Library::preference(const QString &key,bool value) {
    if(key=="policy/backgroundTransfers"||key=="policy/scanOnStartup"){
        prefs.setValue(key,value);
        emit policyChanged();
        if(key=="policy/backgroundTransfers")applyActivity();
        return;
    }

    if(key=="search/translate"){
        prefs.setValue(key,value);
        if(value)queueIdentities();else{movieTranslations.clear();identityQueue.clear();}
        emit updated();return;
    }
    if(QStringList{"disabled/search","disabled/art","disabled/organize","grid","downloads","autoMatch","skipHistory"}.contains(key))prefs.setValue(key,value);
    if(key=="skipHistory"){
        if(value)recording.clear();
        call("history.policy",{{"skip",value}});
    }
    if(key=="autoMatch"){render();return;}
    emit updated();
}
void Library::action(const QString &key,int id) {
    if(draining){notify("模组已停止，请重启客户端");return;}
    if(id<0||key=="bookmark"){linkAction(id,key);return;}
    if (key=="scan") scan();
    else if(key=="artSettings"&&installed("art"))imageSettings();
    else if(key=="organize"&&installed("organize"))organizeSettings();
    else if(key=="filingHistory"&&installed("organize"))filingHistory();
    else if(key=="bt-cache"&&installed("library"))cacheCleanup();
    else if(key=="migrate"&&installed("organize")&&installed("library"))migrationWizard();
    else if(key=="folder"){
        for(const auto &v:library)if(v.toMap()["ident"].toInt()==id)
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(v.toMap()["path"].toString()).absolutePath()));
    }
    else if (key=="view") preference("grid",!posters());
    else if (key=="add") {
        QString path=QFileDialog::getExistingDirectory(nullptr,"添加媒体目录");
        if (!path.isEmpty()) saveRoot(path);
    } else if (key=="add-file") {
        QStringList kinds;for(const auto &kind:videoExtensions)kinds<<"*."+kind;
        kinds.sort();
        const auto files=QFileDialog::getOpenFileUrls(nullptr,"添加影片文件",{},"影片 ("+kinds.join(' ')+")");
        if(!files.isEmpty())importDrop(files);
    } else if(key=="player"){call("player.configure");
    } else if (key=="filter") {
        QMenu menu;
        for(const auto &name:categories){
            auto a=menu.addAction(name);a->setCheckable(true);a->setChecked(category==name);
        }
        if(auto item=menu.exec(QCursor::pos())){
            category=item->isChecked()?item->text():QString("全部影片");filterRows();emit moviesChanged();emit updated();
        }
    } else if (key=="clearFilter") {
        category="全部影片";filterRows();emit moviesChanged();emit updated();
    } else if (key=="item") filmMenu(id);
    else if (key=="play" || key=="resume" || key=="together") {
        for (const auto &entry:library) {
            auto row=entry.toMap();
            if (row["ident"].toInt()!=id) continue;
            if (key=="together") {
                emit showRoom();
                if (!state("online").toBool()) return;
            }
            if(key=="resume")row["resume"]=prefs.value("items/"+QString::number(id)+"/position");
            play(row,key=="together" && state("leading").toBool());
            return;
        }
    }
    else if (key=="manage") {
        QMenu menu;
        auto add=menu.addAction("添加媒体目录…");
        auto web=menu.addAction("添加网页链接…");
        auto refreshNow=menu.addAction("重新扫描");
        auto identify=menu.addMenu("重新识别");
        identify->menuAction()->setVisible(installed("art"));
        identify->setEnabled(!recognizing);
        auto missing=identify->addAction("仅未匹配作品");
        auto names=identify->addAction("仅补中文名");
        auto art=identify->addAction("仅补缺失海报和横幅");
        auto old=menu.addAction("导入兼容版媒体目录…");
        auto sort=menu.addAction("自动整理与迁移目录…");
        sort->setVisible(installed("organize"));
        auto pause=menu.addAction(paused?"继续整理":"暂停整理");
        pause->setVisible(filingActive||paused);
        auto undo=menu.addAction("撤销最近一次移动或改名…");
        undo->setEnabled(prefs.contains("undo/target")&&!filingActive);
        auto logs=menu.addAction("查看整理记录…");
        logs->setEnabled(QFileInfo::exists(home+"/filing.log"));
        auto restore=menu.addAction("恢复隐藏的影片");
        auto views=menu.addMenu("观看记录与收藏");
        for(QString v:{"最近添加","继续观看","收藏","想看","已看","重复文件"})views->addAction(v);
        auto dirs=menu.addMenu("移除媒体目录，保留文件");
        auto roots=prefs.value("roots").toStringList();
        for (auto path:roots) dirs->addAction(path)->setData(path);
        auto a=menu.exec(QCursor::pos());
        if(a==web)action("bookmark");
        else if(a==add)action("add");
        else if(a==old)importRoots();
        else if(a==missing||a==names||a==art)recognize(a==missing?"missing":a==names?"names":"art");
        else if(a==refreshNow){filingAttempts.clear();scan();}
        else if(a==sort)organizeSettings();
        else if(a==undo)undoMove();
        else if(a==logs)filingHistory();
        else if(a==pause){paused=!paused;if(!paused)nextFiling();else notify("完成当前文件后暂停整理");}
        else if (a && views->actions().contains(a)) {
            category=a->text();if(category=="重复文件")verifyDuplicates();else {filterRows();emit moviesChanged();emit updated();}
        } else if (a==restore) {
            for (auto &r:library) prefs.remove("items/"+r.toMap()["ident"].toString()+"/hidden");
            prefs.remove("filed");
            render();
        } else if (a && a->data().isValid()) {
            roots.removeAll(a->data().toString());
            prefs.setValue("roots",roots);
            scan();
        }
    } else if (key=="bt-magnet" || key=="bt-add") addJob(key=="bt-magnet");
    else if (key=="bt-open"||key=="bt-forget") {
        QTimer::singleShot(0,this,[this,key,id]{
            if(quitting||!tasks.contains(id)||removals.contains(id))return;
            const auto j=tasks.value(id);
            if(!j["complete"].toBool())return;
            const auto files=j["videoPaths"].toObject();
            if(key=="bt-forget"){
                if(!files.isEmpty()&&j["missingCount"].toInt()>=files.size()&&!workers.contains(id))removeJob(id,false);
                else if(workers.contains(id))jobMenu(id);
                return;
            }
            QStringList names;
            QHash<QString,QVariantMap> choices;
            for(auto it=files.constBegin();it!=files.constEnd();++it){
                const auto path=it.value().toString().isEmpty()?it.key():it.value().toString();
                for(auto entry:library){
                    auto movie=entry.toMap();
                    if(movie["path"]!=path||!QFileInfo(path).isFile())continue;
                    auto label=QDir::toNativeSeparators(path);
                    names<<label;choices.insert(label,movie);break;
                }
            }
            if(names.isEmpty()){emit toast("没有可播放的本地文件，请核对保存目录",false);return;}
            auto title=names.size()==1?names.first():QInputDialog::getItem(nullptr,"选择文件","播放本地文件",names,0,false);
            if(!title.isEmpty()&&!quitting&&choices.contains(title))play(choices.value(title),false);
        });
    }
    else if (key=="bt-item") {
        // Let the delegate's click handler return before the menu starts its event loop.
        // A worker report or a search can remove that delegate while the menu is open.
        QTimer::singleShot(0, this, [this, id] {
            if (!quitting) jobMenu(id);
        });
    }
    else if(key=="limits"&&enabled())downloadSettings();
    else if(key=="bt-queue"&&enabled())pauseQueue(!queuePaused);
}
void Library::filmMenu(int id,QString scope,QString expectedGroup) {
    for (auto &entry:library) {
        auto r=entry.toMap();
        if (r["ident"].toInt()!=id) continue;
        QString key="items/"+QString::number(id)+"/";
        QMenu menu;
        auto open=menu.addAction(QString("用 %1 打开").arg(platform::player));
        auto watch=menu.addAction(state("online").toBool()?(state("leading").toBool()?"一起看 · 分享影片信息":"选择为本机同步片源"):"进入同步观影…");
        auto detail=menu.addAction("文件信息");
        auto art=menu.addAction("封面、横幅与标题…");
        watch->setVisible(installed("sync"));
        auto row=decorate(r);
        if(prefs.value(key+"position").toDouble()>0)open->setText("从头播放");
        auto types=menu.addMenu("作品分类    ·    "+row["category"].toString());
        for(auto name:categories){auto opt=types->addAction(name);opt->setCheckable(true);opt->setChecked(row["category"]==name);}
        auto organize=menu.addAction("分类、迁移与整理…");
        auto recycle=menu.addAction("将选中文件移至回收站…");
        auto rename=menu.addAction("修正片名…");
        auto group=menu.addAction("归入作品…");
        auto match=menu.addAction("修正识别、合并或拆分…");
        match->setObjectName("correctWork");
        auto aliasesAction=menu.addAction("编辑作品别名…");
        auto extraAction=menu.addAction(row.contains("extraKind")?"不是附加内容，按正片处理":"标为附加内容");
        extraAction->setObjectName("extraToggle");
        menu.addSeparator();
        QMap<QAction*,QString> flags;
        QList<QAction*> orderedFlags;
        for (auto pair : {std::pair{"favorite","收藏"},std::pair{"seen","已看"},std::pair{"later","想看"}}) {
            auto a=menu.addAction((prefs.value(key+pair.first).toBool()?QString("取消"):QString("标为"))+pair.second);
            flags[a]=pair.first;orderedFlags<<a;
        }
        menu.addSeparator();
        auto folder=menu.addAction("打开所在文件夹");
        auto hide=menu.addAction("仅从影视库移除");
        auto erase=menu.addAction("彻底删除选中文件…");
        auto valid=[&]{
            if(draining||quitting||(!expectedGroup.isEmpty()&&row["groupId"]!=expectedGroup))return false;
            for(const auto &v:std::as_const(visible)){
                auto current=v.toMap();
                if(current["ident"].toInt()==id&&current["path"]==r["path"]&&current["groupId"]==row["groupId"]&&current["sample"]==r["sample"])return true;
            }
            return false;
        };
        if(!valid())return;
        if(scope!="version"){
            for(auto a:menu.actions())menu.removeAction(a);
            if(scope=="manage")menu.addAction(detail);
            auto info=menu.addMenu("作品资料");
            info->addActions({rename,aliasesAction,art,types->menuAction()});
            auto identify=menu.addMenu("识别与归属");
            if(scope=="work"){
                identify->addAction(match);
            }else{
                identify->addActions({group,match,extraAction});
                auto tags=menu.addMenu("文件标记");
                tags->addActions(orderedFlags);
                menu.addAction(organize);organize->setText("迁移与整理…");
                menu.addSeparator();
                auto remove=menu.addMenu("移除与删除");
                remove->addActions({hide,recycle});remove->addSeparator();remove->addAction(erase);
            }
        }
        auto a=menu.exec(QCursor::pos());
        if(!a||!valid())return;
        if(a==erase||a==recycle){deleteLocal(r,a==erase);return;}
        if(types->actions().contains(a)){
            prefs.setValue("work/"+pathKey(row["groupId"].toString())+"/category",a->text());render();return;
        }
        if (a==open) {
            r["fromStart"]=true;
            if (state("online").toBool()) play(r,false);
            else play(r);
        } else if (a==watch) {
            emit showRoom();
            if (state("online").toBool()) play(r,state("leading").toBool());
        }
        else if(a==art){artMenu(decorate(r)["groupId"].toString(),id);return;}
        else if(a==organize){fileMenu(decorate(r));return;}
        else if (a==folder) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(r["path"].toString()).absolutePath()));
        else if (a==hide) prefs.setValue(key+"hidden",true);
        else if(a==match){correctWork(row);return;}
        else if(a==aliasesAction){editAliases(row);return;}
        else if(a==extraAction){
            prefs.setValue(key+"extra",row.contains("extraKind")?"no":"yes");
            indexTitles(library);
        }
        else if (a==group) {
            bool ok=false;
            auto title=QInputDialog::getText(nullptr,"归入作品","同名剧集合并，留空自动识别",QLineEdit::Normal,
                prefs.value(key+"seriesName").toString(),&ok);
            if(ok&&valid()){
                prefs.remove(key+"match");
                prefs.setValue(key+"seriesName",title.trimmed());
                prefs.setValue(key+"groupPinned",!title.trimmed().isEmpty());
            }
        }
        else if (flags.contains(a)) prefs.setValue(key+flags[a],!prefs.value(key+flags[a]).toBool());
        else if (a==rename) {
            bool ok=false;
            auto row=decorate(r);
            auto display="work/"+pathKey(row["groupId"].toString())+"/displayName";
            auto title=QInputDialog::getText(nullptr,"修正片名","仅修改这部作品的显示名称，留空恢复自动识别",QLineEdit::Normal,
                row["displayTitle"].toString(),&ok);
            if(ok&&valid()){if(title.trimmed().isEmpty())prefs.remove(display);else prefs.setValue(display,title.trimmed().left(140));}
        } else if (a==detail) {
            QMessageBox box;
            box.setTextFormat(Qt::PlainText);
            box.setText(r["path"].toString()+"\n"+r["sub"].toString()+"\n"+r["tracks"].toString());
            box.exec();
        }
        render();
        break;
    }
}
void Library::play(QVariantMap row,bool announce,bool automatic) {
    if(row.value("offline").toBool()){notify("目录离线，请重新连接后重扫");return;}
    if(filingActive){notify("正在整理文件，完成后再播放");return;}
    if(row["ident"].toInt()>0)row=decorate(row);
    if (!opening.isEmpty()) {notify("请等待上一次选片结束");return;}

    if(draining||preparing.isRunning()||state("opening").toBool()){notify("请等待上一次选片结束");return;}
    const auto key="items/"+row["ident"].toString()+"/";
    if(prefs.value(key+"hidden").toBool())return;
    row["title"]=prefs.value(key+"name",row["title"]);
    Titles::matchKeys(row);
    opening=row;
    subs->prepare(row);
    const auto request=call("media.generation");
    preparing.disconnect(this);
    connect(&preparing,&QFutureWatcherBase::started,this,&Library::railActivityChanged);
    connect(&preparing,&QFutureWatcherBase::finished,this,&Library::railActivityChanged);
    connect(&preparing,&QFutureWatcher<QVariantMap>::finished,this,[this,announce,automatic,request]{
        if(quitting)return;
        auto result=preparing.result();
        if(!call("media.play",{{"record",result},{"announce",announce},{"automatic",automatic},{"generation",request}}).toBool()){
            opening.clear();notify("播放器不可用或影厅已变化");
        }
    });
    preparing.setFuture(QtConcurrent::run([row]()mutable{
        QString warning;
        row["subtitleFile"]=CaptionIO::materialize(row,row.value("captionTrack").toMap(),row.value("captionShift").toInt(),row.value("captionCache").toString(),warning);
        row["captionWarning"]=warning;
        return row;
    }));
}
bool Library::smoke(const QString &path) {
    QDir().mkpath(path+"/partial");
    for (QString file:{"/春日.S01E03.2026.1080p.mkv","/远行.2025.2160p.mkv","/夏夜.2024.720p.mp4",
                      "/回声.S02E06.2026.1080p.mkv","/山海.2020.4K.mkv","/白昼.2023.1080p.mp4",
                      "/partial/not-ready.mp4","/partial/.cinesync-incomplete"}) {
        QFile fp(path+file);
        if (!fp.open(QIODevice::WriteOnly|QIODevice::NewOnly) || fp.write("test")!=4) return false;
    }
    saveRoot(path);
    return true;
}
