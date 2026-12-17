#include "titles.h"
#include "platform_paths.h"
#include "desktop.h"
#include "captions.h"
#include "frozenframe.h"
#include "vault.h"
#include <QApplication>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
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

QVariantList Desktop::aliases() const {return Titles::aliases();}
QVariantList Desktop::resolveTitles(const QVariantList &titles)const{return Titles::resolve(titles,titleRecords.values());}
bool Desktop::matchesTitle(const QString &text,const QString &query,const QStringList &titles)const{
    return Titles::matches(text,query,titles);
}

QObject *Desktop::captionService() const {return subs;}
Desktop::Desktop(const QString &base,const QString &worker):
    voice(base+"/voice.ini"),home(base), helper(worker), prefs(base+"/native.ini",QSettings::IniFormat) {
    static const int animationType=qmlRegisterType<FrozenFrame>("CineSync.Frames",1,0,"FrozenFrame");
    Q_UNUSED(animationType);
    QDir().mkpath(home+"/tasks");
    subs=new Captions(this);
    QSettings index(home+"/titles.ini",QSettings::IniFormat);
    for(const auto &k:index.allKeys())titleRecords[k]=index.value(k).toMap();
    titleRefresh.setSingleShot(true);
    connect(&titleRefresh,&QTimer::timeout,this,[this]{
        if(quitting)return;
        if(filingActive||watcher.isRunning()){titleRefresh.start(800);return;}
        indexTitles(library);render();refreshPictures();++revision;emit titlesChanged();
    });
    prepareModules();
    syncExtension();
    readBookmarks();
    room.discoverPlayers=qApp->platformName()=="windows"&&prefs.value("sync/discover",true).toBool();
    room.configureAudio(prefs.value("sync/loopback").toBool(),prefs.value("sync/autoFile",true).toBool());
    connect(&room,&Room::speakerFrame,&voice,&Voice::speakerReference);
    room.useMumble(&voice.syncBus());
    connect(&room,&Room::changed,this,[this,wasMumble=false]()mutable{
        const bool active=room.overMumble();
        if(wasMumble&&!active&&voice.syncOnly()){
            // A channel change can replace the old room during the same event.
            QTimer::singleShot(0,this,[this]{
                if(!room.overMumble()&&voice.syncOnly()&&voice.online())voice.leave();
            });
        }
        wasMumble=active;
    });
    connect(&room,&Room::closingMedia,this,[this]{rememberPlayback(true);});
    room.correct=prefs.value("sync/correct",true).toBool();
    room.bufferWait=prefs.value("sync/wait",true).toBool();
    web.enterRoom=[this](QString name,QString link,bool create)->QString{
        if(!installed("sync")||room.connected())return "请先退出当前房间";
        if(name.isEmpty())name=prefs.value("nickname").toString().simplified();
        if(name.isEmpty())name="朋友";
        static const QRegularExpression phone(R"(^\+?(?:[\s().-]*\d){10,15}[\s().-]*$)");
        if(phone.match(name.normalized(QString::NormalizationForm_KC)).hasMatch())
            return "房间昵称疑似手机号，请改用其他昵称";
        if(!create&&link.startsWith("cinesync://"))room.join(name,link);
        else{
            const QString builtin="https://cinesync.9nmlip.workers.dev";
            auto url=create?prefs.value("sync/default",builtin).toString():Room::origin(link);
            if(url.isEmpty()||(url!=builtin&&!prefs.value("sync/trust").toStringList().contains(url)))
                return "请先在桌面版确认该同步服务器";
            auto code=create?QString::fromUtf8(vault(prefs.value("codes/"+pathKey(url)).toByteArray(),true)):QString();
            room.cloud(name,url,link,code);
        }
        if(!room.connected())return room.info()["status"].toString();
        saveName(name);emit showRoom();return {};
    };
    startHistory();
    room.setThreshold(prefs.value("sync/threshold",.30).toDouble());
    connect(&room,&Room::changed,this,[this]{voice.seats(room.info()["members"].toList(),room.myId());});
    connect(&voice,&Voice::changed,this,[this]{voice.seats(room.info()["members"].toList(),room.myId());});
    connect(&room,&Room::resource,this,&Desktop::receiveResource);
    connect(&room,&Room::changed,this,[this]{if(!room.connected())attachments.clear();});
    trackPosition();
    connect(&room,&Room::timeChanged,this,[this]{rememberPlayback();});
    connect(&room,&Room::changed,this,[this]{if(!lastSource.isEmpty()&&lastSource!=room.historySource())rememberPlayback();});
    connect(&manual,&QFutureWatcher<QVariantMap>::finished,this,[this]{
        auto row=manual.result();
        if(row.isEmpty()){notify("无法打开所选视频");return;}
        play(row,room.leading());
    });
    connect(&watcher,&QFutureWatcher<ScanResult>::finished,this,[this]{
        auto result=watcher.result();
        if (!result.error.isEmpty()) notify("未能更新目录  ·  "+result.error);
        else {
            library=std::move(result.rows);
            indexTitles(library);
            markDownloadSources();
            subs->index();
            note=filingNote.isEmpty()?"选中作品后，可播放、一起看或整理文件":filingNote;
            classifyWorks();
            // A transfer may have finished after this scan took its snapshot.
            if (!refresh) automaticFiling();
            refreshPictures();
            render();
        }
        emit scanned();
        if (refresh) { refresh=false; scan(); }
    });
    connect(&player,&QFutureWatcher<LaunchResult>::finished,this,[this]{
        auto result=player.result();
        if (result.window) {
            playingPath=opening["path"].toString();
            watching={result.window,playingPath};
            ++*playbackEpoch;
            failures=0;
            remember.start(5000);
            if(opening["resume"].toDouble()>0&&!room.online()&&!progress.isRunning()){
                progressKey="items/"+opening["ident"].toString()+"/";
                progress.setFuture(QtConcurrent::run(exchangePlayer,watching,Command{true,true,opening["resume"].toDouble()},playbackEpoch,playbackEpoch->load()));
            }
            if(!setting("skipHistory"))prefs.setValue("items/"+opening["ident"].toString()+"/played",QDateTime::currentSecsSinceEpoch());
            render();
        }
        notify(result.message);
        if (ticket) {
            if (result.window) room.opened(ticket,opening,result.window,announcing);
            else room.failed(ticket,result.message);
        }
        ticket=0;
        opening.clear();
    });
    connect(&room,&Room::openLocal,this,[this](int id,bool automatic){
        for (const auto &v:library) if (v.toMap()["ident"].toInt()==id) {
            play(v.toMap(),false,automatic);
            break;
        }
    });
    if (enabled()) {
        loadJobs();
        auto limitChange=[this]{
            bool active=room.online()||voice.online();
            if(property("bandwidthBusy").toBool()==active)return;
            setProperty("bandwidthBusy",active);applyLimits();
        };
        connect(&room,&Room::changed,this,limitChange);
        connect(&voice,&Voice::changed,this,limitChange);
        if(installed("organize"))pendingRoots=prefs.value("sort/pending").toStringList();
    }
}
Desktop::~Desktop() {
    // Room and Voice emit state changes on shutdown, after the library members
    // that their callbacks use have already been released.
    rememberPlayback(true);
    disconnect(&room,nullptr,this,nullptr);
    disconnect(&voice,nullptr,this,nullptr);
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
    ++*playbackEpoch;
    progress.waitForFinished();manual.waitForFinished();
    player.waitForFinished();
}
void Desktop::rememberPlayback(bool force){
    auto source=room.historySource();
    if(setting("skipHistory"))source.clear();
    if(source!=lastSource){
        lastSource=source;
        historyKey.clear();lastPosition=lastOffset=0;savedAt=0;emit playbackChanged();
    }
    if(source.isEmpty())return;
    auto state=room.timeline();
    double duration=state["duration"].toDouble(),pos=state["position"].toDouble();
    if(!state["ready"].toBool()||duration<60)return;
    if(historyKey.isEmpty()){
        historyKey=pathKey(source+"|"+QString::number(qRound64(duration)));
        auto prior=prefs.value("playback/"+historyKey).toList();
        if(prior.isEmpty()&&prefs.contains("legacyPlayback/imported")){
            QStringList titles{playerTitle(room.activePlayer().window),source,QFileInfo(source).fileName(),QFileInfo(source).completeBaseName()};
            for(const auto &title:titles){
                if(title.isEmpty())continue;
                auto legacy=title+"|"+QString::number(qint64(std::nearbyint(duration)));
                auto path="legacyPlayback/"+QString::fromLatin1(QCryptographicHash::hash(legacy.toUtf8(),QCryptographicHash::Sha256).toHex());
                prior=prefs.value(path).toList();
                if(prior.size()==2){prefs.setValue("playback/"+historyKey,prior);prefs.remove(path);break;}
            }
        }
        lastPosition=prior.value(0).toDouble();
        lastOffset=prior.value(1).toDouble();
        if(lastPosition<8||lastPosition>=duration-8)lastPosition=0;
        emit playbackChanged();
    }
    auto now=QDateTime::currentMSecsSinceEpoch();
    if(pos<8||(!force&&savedAt&&now-savedAt<15000))return;
    savedAt=now;
    auto order=prefs.value("playback/index").toStringList();order.removeAll(historyKey);
    if(pos<duration-8){
        prefs.setValue("playback/"+historyKey,QVariantList{pos,room.activeOffset()});order<<historyKey;
    }else prefs.remove("playback/"+historyKey);
    while(order.size()>100)prefs.remove("playback/"+order.takeFirst());
    prefs.setValue("playback/index",order);
}
void Desktop::trackPosition(){
    connect(&remember,&QTimer::timeout,this,[this]{
        if(progress.isRunning()||!watching.window)return;
        progressKey.clear();
        for(auto &v:library)if(v.toMap()["path"].toString()==watching.path)
            progressKey="items/"+v.toMap()["ident"].toString()+"/";
        progress.setFuture(QtConcurrent::run(exchangePlayer,watching,Command{},playbackEpoch,playbackEpoch->load()));
    });
    connect(&progress,&QFutureWatcher<Transport>::finished,this,[this]{
        auto p=progress.result();
        if(!p.valid){
            if(++failures>=3){watching={};playingPath.clear();remember.stop();render();}
            return;
        }
        failures=0;
        if(progressKey.isEmpty()||setting("skipHistory"))return;
        bool done=p.duration>0&&p.position>=p.duration*.96;
        prefs.setValue(progressKey+"position",done?0.:p.position);
        if(done)prefs.setValue(progressKey+"seen",true);
        prefs.sync();
    });
}
void Desktop::saveRoot(const QString &path) {
    auto roots=prefs.value("roots").toStringList();
    const auto resolved=QFileInfo(path).canonicalFilePath();
    if (resolved.isEmpty()) return;
    if (!roots.contains(resolved,Qt::CaseInsensitive)) roots.append(resolved);
    prefs.setValue("roots",roots);
    scan();
}
void Desktop::scan() {
    if (!installed("library")) return;
    if (watcher.isRunning()||filingActive) { refresh=true; return; }
    auto roots=prefs.value("roots").toStringList();
    includeDownloadRoots(roots);
    if (roots.isEmpty()) {
        library.clear();subs->index();
        note="添加目录后即可搜索本机影片";
        render();
        return;
    }
    notify("正在后台更新影视库…");
    watcher.setFuture(QtConcurrent::run(indexMovies,home+"/catalog.sqlite",roots,stop));
}
void Desktop::render() {
    classifyWorks();
    visible.clear();
    for (const auto &entry:library) {
        auto row=decorate(entry.toMap());
        auto id=row["ident"].toString();
        QString key="items/"+id+"/";
        if (prefs.value(key+"hidden").toBool()||row["omitted"].toBool()) continue;
        if (category=="重复文件" && !duplicates.contains(id.toInt()))continue;
        if (category=="继续观看" && prefs.value(key+"position").toDouble()<=0)continue;
        bool fav=prefs.value(key+"favorite").toBool();
        if (category=="收藏" && !fav) continue;
        if (categories.contains(category) && row["category"].toString()!=category) continue;
        if (category=="已看" && !prefs.value(key+"seen").toBool()) continue;
        if (category=="想看" && !prefs.value(key+"later").toBool()) continue;
        auto title=prefs.value(key+"name",row["title"]).toString();
        auto info=title+" "+row["displayTitle"].toString()+" "+row["detail"].toString()+" "+row["sub"].toString()+" "+row["badge"].toString();
        if(!Titles::matches(info,query,row["aliases"].toStringList()+QStringList{title,row["displayTitle"].toString()}))continue;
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
        row["favorite"]=fav;
        row["seen"]=prefs.value(key+"seen").toBool();
        if (prefs.value(key+"seen").toBool()) row["badge"]="已看";
        if(seconds>0) row["badge"]=QString("%1:%2").arg(seconds/60).arg(seconds%60,2,10,QChar('0'));
        visible.append(row);
        if (category=="最近添加" && visible.size()>=40) break;
    }
    addWebRows();
    publishCatalogue();
    emit updated();
}
void Desktop::publishCatalogue() {
    QVariantList rows;
    for (const auto &entry:library) {
        auto row=decorate(entry.toMap());
        auto key="items/"+row["ident"].toString()+"/";
        if (prefs.value(key+"hidden").toBool()||row["omitted"].toBool()) continue;
        row["title"]=prefs.value(key+"name",row["title"]);
        rows.append(row);
    }
    room.catalogue(rows,autoMatch());
}
void Desktop::search(const QString &words,bool download) {
    if (download) { taskQuery=words; emit downloadsChanged(); }
    else { query=words; render(); }
}
void Desktop::preference(const QString &key,bool value) {
    if(key=="extensionAuto"){
        prefs.setValue(key,value);
        syncExtension();
    }
    if (QStringList{"disabled/search","disabled/art","disabled/organize","grid","light","downloads","autoMatch","tray","theater","roomFold","voiceFold","miniFloat","notify/voice","notify/movie","notify/popup","hallPlayerFold","hallMembersFold","hallTimerFold","hallAlign","hallMessagesFold","hallNoMembers","hallNoTimer","hallNoAlign","hallNoPlayer","hallFlip","hallNoScreen","hallNoNames","noBubbles","movieBothChat","movieSoloChat"}.contains(key)) prefs.setValue(key,value);
    if(key=="webBridge"&&installed("sync")){prefs.setValue(key,value);web.enable(value);}
    if(key=="sync/discover"){prefs.setValue(key,value);room.discoverPlayers=value&&qApp->platformName()=="windows";}
    if(key=="sync/loopback"||key=="sync/autoFile"){
        prefs.setValue(key,value);
        room.configureAudio(prefs.value("sync/loopback").toBool(),prefs.value("sync/autoFile",true).toBool());
    }
    if(key=="sync/correct"){prefs.setValue(key,value);room.correct=value;}
    if(key=="sync/wait"){prefs.setValue(key,value);room.bufferWait=value;if(!value)room.webHold({});}
    if(key=="skipHistory"){prefs.setValue(key,value);if(value)rememberPlayback();}
    if (key=="autoMatch") publishCatalogue();
    if (key=="light") emit themeChanged();
    emit updated();
}
void Desktop::action(const QString &key,int id) {
    if(id<0||key=="bookmark"){linkAction(id,key);return;}
    if (key=="scan") scan();
    else if(key=="manual"){
        if(manual.isRunning())return;
        auto path=QFileDialog::getOpenFileName(nullptr,"选择本地视频",{},"视频 (*.mkv *.mp4 *.avi *.ts *.m2ts *.mov *.webm *.wmv *.flv *.m4v *.mpg *.mpeg)");
        if(!path.isEmpty())manual.setFuture(QtConcurrent::run(oneMovie,path));
    }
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
    } else if (key=="player") {
        auto file=QFileDialog::getOpenFileName(nullptr,QString("选择 %1").arg(platform::player),{},"PotPlayer (PotPlayerMini64.exe PotPlayerMini.exe)");
        if (!file.isEmpty()) prefs.setValue("player",file);
    } else if (key=="filter") {
        QMenu menu;
        for(const auto &name:categories){
            auto a=menu.addAction(name);a->setCheckable(true);a->setChecked(category==name);
        }
        if(auto item=menu.exec(QCursor::pos())){
            category=item->isChecked()?item->text():QString("全部影片");render();
        }
    } else if (key=="clearFilter") {
        category="全部影片";render();
    } else if (key=="item") filmMenu(id);
    else if (key=="play" || key=="resume" || key=="together") {
        for (const auto &entry:library) {
            auto row=entry.toMap();
            if (row["ident"].toInt()!=id) continue;
            if (key=="together") {
                emit showRoom();
                if (!room.online()) return;
            }
            if(key=="resume")row["resume"]=prefs.value("items/"+QString::number(id)+"/position");
            play(row,key=="together" && room.leading());
            return;
        }
    }
    else if (key=="manage") {
        QMenu menu;
        auto add=menu.addAction("添加媒体目录…");
        auto refreshNow=menu.addAction("重新扫描");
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
        if(a==add)action("add");
        else if(a==old)importRoots();
        else if(a==refreshNow){filingAttempts.clear();scan();}
        else if(a==sort)organizeSettings();
        else if(a==undo)undoMove();
        else if(a==logs)filingHistory();
        else if(a==pause){paused=!paused;if(!paused)nextFiling();else notify("完成当前文件后暂停整理");}
        else if (a && views->actions().contains(a)) {
            category=a->text();if(category=="重复文件")verifyDuplicates();else render();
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
}
void Desktop::filmMenu(int id) {
    for (auto &entry:library) {
        auto r=entry.toMap();
        if (r["ident"].toInt()!=id) continue;
        QString key="items/"+QString::number(id)+"/";
        QMenu menu;
        auto open=menu.addAction(QString("用 %1 打开").arg(platform::player));
        auto watch=menu.addAction(room.online()?(room.leading()?"一起看 · 分享影片信息":"选择为本机同步片源"):"进入同步观影…");
        auto detail=menu.addAction("文件信息");
        auto art=menu.addAction("封面、横幅与标题…");
        watch->setVisible(installed("sync"));
        auto row=decorate(r);
        auto types=menu.addMenu("作品分类    ·    "+row["category"].toString());
        for(auto name:categories){auto opt=types->addAction(name);opt->setCheckable(true);opt->setChecked(row["category"]==name);}
        auto organize=menu.addAction("分类、迁移与整理…");
        auto recycle=menu.addAction("将选中文件移至回收站…");
        auto rename=menu.addAction("修正片名…");
        auto group=menu.addAction("归入作品…");
        auto aliasesAction=menu.addAction("编辑作品别名…");
        menu.addSeparator();
        QMap<QAction*,QString> flags;
        for (auto pair : {std::pair{"favorite","收藏"},std::pair{"seen","已看"},std::pair{"later","想看"}}) {
            auto a=menu.addAction((prefs.value(key+pair.first).toBool()?QString("取消"):QString("标为"))+pair.second);
            flags[a]=pair.first;
        }
        menu.addSeparator();
        auto folder=menu.addAction("打开所在文件夹");
        auto hide=menu.addAction("仅从影视库移除");
        auto erase=menu.addAction("彻底删除选中文件…");
        auto a=menu.exec(QCursor::pos());
        if (!a) return;
        if(a==erase||a==recycle){deleteLocal(r,a==erase);return;}
        if(types->actions().contains(a)){
            prefs.setValue("work/"+pathKey(row["groupId"].toString())+"/category",a->text());render();return;
        }
        if (a==open) {
            if (room.online()) play(r,false);
            else play(r);
        } else if (a==watch) {
            emit showRoom();
            if (room.online()) play(r,room.leading());
        }
        else if(a==art){artMenu(decorate(r)["groupId"].toString(),id);return;}
        else if(a==organize){fileMenu(decorate(r));return;}
        else if (a==folder) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(r["path"].toString()).absolutePath()));
        else if (a==hide) prefs.setValue(key+"hidden",true);
        else if(a==aliasesAction){editAliases(row);return;}
        else if (a==group) {
            bool ok=false;
            auto title=QInputDialog::getText(nullptr,"归入作品","同名剧集合并，留空自动识别",QLineEdit::Normal,
                prefs.value(key+"seriesName").toString(),&ok);
            if(ok){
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
            if(ok){if(title.trimmed().isEmpty())prefs.remove(display);else prefs.setValue(display,title.trimmed().left(140));}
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
void Desktop::play(QVariantMap row,bool announce,bool automatic) {
    if(filingActive){notify("正在整理文件，完成后再播放");return;}
    if(row["ident"].toInt()>0)row=decorate(row);
    if (player.isRunning() || !opening.isEmpty()) {notify("请等待上一次选片结束");return;}
    const auto key="items/"+row["ident"].toString()+"/";
    if (prefs.value(key+"hidden").toBool()) return;
    row["title"]=prefs.value(key+"name",row["title"]);
    auto exe=locatePlayer(prefs.value("player").toString());
    if (exe.isEmpty()) {
        if (automatic) return;
        action("player");
        exe=locatePlayer(prefs.value("player").toString());
        if (exe.isEmpty()) return;
    }
    opening=row;
    subs->prepare(row);
    announcing=announce;
    auto prior=room.activePlayer();
    if(!prior.window)prior=watching;
    ticket=room.online()?room.beginOpen():0;
    notify(QString("正在等待 %1 确认当前文件…").arg(platform::player));
    player.setFuture(QtConcurrent::run([exe,row,prior]() mutable {
        QString warning;
        row["subtitleFile"]=CaptionIO::materialize(row,row.value("captionTrack").toMap(),row.value("captionShift").toInt(),row.value("captionCache").toString(),warning);
        auto result=launchAndVerify(exe,row,prior);
        if(result.window&&!warning.isEmpty())result.message="已播放  ·  "+warning;
        return result;
    }));
}
bool Desktop::smoke(const QString &path) {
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
