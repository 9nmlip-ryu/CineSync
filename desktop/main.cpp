#include "platform_paths.h"
#include "desktop.h"
#include "backdrop.h"
#include "frozenframe.h"
#include "dotglobe.h"
#include "voiceline.h"
#include "fx/layer.h"
#include "vault.h"
#include <QSystemTrayIcon>
#include <QApplication>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtConcurrentRun>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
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
QObject *Desktop::backdropObject()const{return backdrop;}
Desktop::Desktop(const QString &base):
    voice(base+"/voice.ini"),home(base), prefs(base+"/native.ini",QSettings::IniFormat) {
    trayReady=[]{return QSystemTrayIcon::isSystemTrayAvailable();};
    // This was the name of everybody who had not chosen one.
    if(prefs.value("nickname").toString()=="我")prefs.remove("nickname");
    backdrop=new Backdrop(this);
    backdrop->companion=[this]{return snap.window;};
    room.setChatRoot(base);
    room.saveChat=voice.saveChat=prefs.value("chat/save",true).toBool();
    auto prune=new QTimer(this);
    auto expiry=[this]{expireHistory(prefs.value("chat/retention",0).toInt());};
    connect(prune,&QTimer::timeout,this,expiry);
    prune->start(24*60*60*1000);
    if(prefs.value("chat/retention").toInt()>0)QTimer::singleShot(0,this,expiry);
    connect(qApp,&QCoreApplication::aboutToQuit,this,&Desktop::finishDeletes);
    static const int animationType=qmlRegisterType<FrozenFrame>("CineSync.Frames",1,0,"FrozenFrame");
    static const int globeType=qmlRegisterType<DotGlobe>("CineSync.Frames",1,0,"DotGlobe");
    static const int lineType=qmlRegisterType<VoiceLine>("CineSync.Frames",1,0,"VoiceLine");
    static const int signType=qmlRegisterType<VoiceSign>("CineSync.Frames",1,0,"VoiceSign");
    static const int effectType=qmlRegisterType<FxLayer>("CineSync.Frames",1,0,"FxLayer");
    Q_UNUSED(animationType);Q_UNUSED(globeType);Q_UNUSED(lineType);Q_UNUSED(signType);Q_UNUSED(effectType);
    // Capture the previous release hint before refreshing the bundled extension.
    QSettings registry(base+"/addon-host.ini",QSettings::IniFormat);
    if(!registry.contains("profile/origin")){
        QFile old(extensionPath()+"/manifest.json");
        auto prior=old.open(QFile::ReadOnly)?QJsonDocument::fromJson(old.read(65536)).object()["version"].toString():QString();
        auto source=prefs.value("profile/version",prior).toString();
        if(source.isEmpty()&&QFileInfo::exists(base+"/modules")&&qApp->platformName()=="windows"){
            const auto answer=QMessageBox::question(nullptr,"确认旧配置版本",
                "找到了没有版本标记的本机配置。是否确认它来自 CineSync v1.2.0？选择否会保留旧目录并使用全新模组数据。",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer==QMessageBox::Yes)source="1.2.0";
        }
        registry.setValue("profile/origin",source.isEmpty()?"unknown":source);
        registry.sync();
    }
    prepareModules();
    syncExtension();
    room.discoverPlayers=qApp->platformName()=="windows"&&prefs.value("sync/discover",true).toBool();
    room.configureAudio(prefs.value("sync/loopback").toBool(),prefs.value("sync/autoFile",true).toBool());
    connect(&room,&Room::speakerFrame,&voice,&Voice::speakerReference);
    room.useMumble(&voice.syncBus());
    room.askFirst=[this]{return askAboutFilm();};
    connect(&room,&Room::changed,this,&Desktop::followFilm);
    for(auto news:{&Desktop::soloChanged,&Desktop::embeddingChanged,&Desktop::updated})connect(this,news,this,&Desktop::tellFilm);
    connect(&room,&Room::changed,this,&Desktop::tellFilm);
    connect(this,&Desktop::serviceEvent,this,&Desktop::tellFilm);
    connect(&room,&Room::changed,this,[this,wasMumble=false,wasSynced=false,wasOnline=false]()mutable{
        const bool active=room.overMumble();
        const bool synced=active&&room.online();
        if(synced&&!wasSynced){
            voice.saveSyncPreference();
            navigation("roomMethod","mumble");
        }
        if(room.online()&&!wasOnline&&!active&&!room.info()["demo"].toBool()){
            const auto meta=room.info();
            const auto method=meta["cloud"].toBool()?QString("web"):room.property("requestMethod").toString();
            // A room joined by its invitation says nothing about the way to open one.
            if(!method.isEmpty()&&method!="auto")navigation("roomMethod",method);
            if(method=="interface")navigation("roomAddress",room.property("requestAddress").toString());
        }
        wasOnline=room.online();
        wasSynced=synced;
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
        if(!installed("sync")||room.connected())return "请先退出当前影厅";
        if(name.isEmpty())name=prefs.value("nickname").toString().simplified();
        const bool unnamed=name.isEmpty();
        if(unnamed)name="朋友";
        static const QRegularExpression phone(R"(^\+?(?:[\s().-]*\d){10,15}[\s().-]*$)");
        if(phone.match(name.normalized(QString::NormalizationForm_KC)).hasMatch())
            return "影厅昵称疑似手机号，请改用其他昵称";
        room.setProperty("requestMethod","auto");
        if(!create&&link.startsWith("cinesync://"))room.join(name,link);
        else{
            const QString builtin="https://cinesync.9nmlip.workers.dev";
            auto url=create?prefs.value("sync/default",builtin).toString():Room::origin(link);
            if(url.isEmpty()||(url!=builtin&&!prefs.value("sync/trust").toStringList().contains(url)))
                return "请先在桌面版确认该同步服务器";
            auto code=create?QString::fromUtf8(vault(prefs.value("codes/"+sessionKey(url)).toByteArray(),true)):QString();
            room.cloud(name,url,link,code);
        }
        if(!room.connected())return room.info()["status"].toString();
        if(!unnamed)saveName(name);
        emit showRoom();return {};
    };
    room.setThreshold(prefs.value("sync/threshold",.30).toDouble());
    connect(&room,&Room::changed,this,[this]{voice.seats(room.info()["members"].toList(),room.myId(),room.overMumble());});
    connect(&voice,&Voice::changed,this,[this]{voice.seats(room.info()["members"].toList(),room.myId(),room.overMumble());});
    connect(&room,&Room::resource,this,&Desktop::receiveResource);
    connect(&room,&Room::changed,this,[this]{if(!room.connected())attachments.clear();});
    trackPosition();
    connect(&room,&Room::timeChanged,this,[this]{rememberPlayback();});
    connect(&room,&Room::changed,this,[this]{if(!lastSource.isEmpty()&&lastSource!=room.historySource())rememberPlayback();});
    connect(&manual,&QFutureWatcher<QVariantMap>::finished,this,[this]{
        auto row=manual.result();
        if(row.isEmpty()){notify("无法打开所选视频");return;}
        if(row.contains("_soloTicket")){
            const auto generation=row.take("_soloTicket").toULongLong();
            if(room.connected()||room.online()||generation!=room.mediaGeneration()){
                notify("影厅已变化，请重新选择视频");return;
            }
        }
        if(row.contains("_roomTicket")){
            const auto stamp=row.take("_roomTicket").toULongLong();
            if(!room.online()||stamp!=room.mediaGeneration()){
                notify("影厅或片源已变化，请重新选择视频");return;
            }
        }
        if(row.contains("_homeTicket")){
            const auto stamp=row.take("_homeTicket").toULongLong();
            const auto leader=row.take("_homeLeader").toString();
            if(!room.online()||stamp!=room.mediaGeneration()||leader!=room.info()["leader"].toString()){
                notify("影厅或主控已变化，请重新选择视频");return;
            }
        }
        if(provider)publish("media.manual",row);else play(row,room.leading());
    });
    connect(&player,&QFutureWatcher<LaunchResult>::finished,this,[this]{
        auto result=player.result();
        if(ticket&&ticket!=room.mediaGeneration()){
            ticket=0;opening.clear();publish("media.failed",{{"message","选片请求已失效"}});return;
        }
        opening["_landing"]=result.position;
        opening["_length"]=result.duration;
        if (result.window) {
            if(!result.replaced.isEmpty()){
                // The player stores its window on closing. Give an embedded one its own frame
                // back first, unseen.
                const auto hidden=result.replaced.contains(snap.window)?snap.window:0;
                if(hidden)freePlayer(true);
#ifdef Q_OS_WIN
                extern void closePlayers(const QList<quintptr> &,quintptr);
                closing=QtConcurrent::run(closePlayers,result.replaced,hidden);
#endif
            }
            playingPath=opening["path"].toString();
            watching={result.window,playingPath};
            playbackIdentity.clear();
            for(const auto &key:{"_playId","ident","sample","_discardHistory"})
                if(opening.contains(key))playbackIdentity.insert(key,opening.value(key));
            ++*playbackEpoch;
            failures=0;
            remember.start(5000);
            if(opening["resume"].toDouble()>0&&!room.online()&&!progress.isRunning()){
                progressEpoch=playbackEpoch->load();progressHistoryEpoch=historyEpoch;
                progress.setFuture(QtConcurrent::run(exchangePlayer,watching,Command{true,true,opening["resume"].toDouble()},playbackEpoch,playbackEpoch->load()));
            }

            publish("media.opened",opening);
        }else publish("media.failed",{{"message",result.message}});
        notify(result.message);
        if (ticket) {
            if (result.window) room.opened(ticket,opening,result.window,announcing);
            else room.failed(ticket,result.message);
        }
        ticket=0;
        opening.clear();
    });
    connect(&room,&Room::openLocal,this,[this](int id,bool automatic){

        publish("media.open",{{"id",id},{"automatic",automatic}});
    });
    auto sessionChange=[this]{publish("session.changed");};
    connect(&room,&Room::changed,this,sessionChange);
    connect(&voice,&Voice::changed,this,sessionChange);
}
Desktop::~Desktop() {
    finishDeletes();
    releasePlayer();
    stop->store(true);sampling.waitForFinished();
    rememberPlayback(true);
    disconnect(&room,nullptr,this,nullptr);
    disconnect(&voice,nullptr,this,nullptr);
    ++*playbackEpoch;
    progress.waitForFinished();manual.waitForFinished();
    player.waitForFinished();following.waitForFinished();closing.waitForFinished();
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
        historyKey=sessionKey(source+"|"+QString::number(qRound64(duration)));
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
bool Desktop::filmOpen()const{
    for(auto window:{watching.window,roomFilm.window,snap.window}){
#ifdef Q_OS_WIN
        if(window&&IsWindow(reinterpret_cast<HWND>(window)))return true;
#else
        if(window)return true;
#endif
    }
    return false;
}
void Desktop::followFilm(){
    const bool seated=room.online()||room.rejoining();
    if(seated&&!wasSeated){
        roomFilm={};
        joinedWith=!room.leading()&&holdsPicture(watching.window)?watching:PotTarget{};
    }
    if(!seated||room.leading())joinedWith={};
    if(asked.window&&(!seated||room.leading()||!room.onHold()||room.info()["film"].toString().isEmpty())){
        asked={};emit filmQuestionChanged();room.release();
    }
    if(const auto now=room.activePlayer();now.window)roomFilm=now;
    // A film that stands in the page goes on there, whoever had opened it.
    if(!seated&&wasSeated&&roomFilm.window&&holdsPicture(roomFilm.window)&&watching.window!=roomFilm.window){
        ++*playbackEpoch;
        watching=roomFilm;playbackIdentity.clear();playingPath=roomFilm.path;failures=0;
        remember.start(5000);
    }
    wasSeated=seated;
}
bool Desktop::askAboutFilm(){
    // The film can be known in the same step in which the room is entered.
    if(!wasSeated)followFilm();
    if(asked.window){
        if(!room.sameFilm(asked.path)){emit filmQuestionChanged();return true;}
        asked={};emit filmQuestionChanged();room.release();return false;
    }
    const auto own=joinedWith;
    joinedWith={};
    if(!own.window||room.leading()||!holdsPicture(own.window))return false;
    const auto path=roomFilm.window==own.window?roomFilm.path:own.path;
    if(room.sameFilm(path))return false;
    asked={own.window,path};room.hold();
    emit filmQuestionChanged();
    return true;
}
QVariantMap Desktop::filmQuestion()const{
    if(!asked.window)return {};
    const auto now=room.info();
    return {{"own",QFileInfo(asked.path).completeBaseName()},{"room",QString(now["film"].toString()+" "+now["ep"].toString()).trimmed()}};
}
void Desktop::answerFilm(bool close){
    if(!asked.window)return;
    if(close){
        closeEmbeddedPlayer();
        if(watching.window==asked.window)watching={};
    }
    asked={};emit filmQuestionChanged();
    // Nobody takes over a player that is on its way out.
    if(close)QTimer::singleShot(1500,this,[this]{if(!asked.window)room.release();});
    else room.release();
}
void Desktop::trackPosition(){
    connect(&remember,&QTimer::timeout,this,[this]{
        if(progress.isRunning()||!watching.window||!opening.isEmpty())return;
        progressEpoch=playbackEpoch->load();progressHistoryEpoch=historyEpoch;
        progress.setFuture(QtConcurrent::run(exchangePlayer,watching,Command{},playbackEpoch,playbackEpoch->load()));
    });
    connect(&progress,&QFutureWatcher<Transport>::finished,this,[this]{
        auto p=progress.result();
        if(progressEpoch!=playbackEpoch->load()||progressHistoryEpoch!=historyEpoch)return;
        if(!p.valid){

            if(++failures>=3){
                // Still in the page: it stays there, stopped, until its window closes.
                if(!holdsPicture(watching.window))watching={};
                playbackIdentity.clear();playingPath.clear();remember.stop();publish("media.closed");
            }
            return;
        }
        failures=0;
        auto sample=playbackIdentity;
        sample.insert("path",watching.path);
        sample.insert("position",p.position);
        sample.insert("duration",p.duration);
        publish("media.position",sample);
    });
}
void Desktop::preference(const QString &key,bool value) {
    if(key=="updates/auto"){prefs.setValue(key,value);emit updateOptionsChanged();return;}
    if(key=="extensionAuto"){
        prefs.setValue(key,value);
        syncExtension();
    }
    if(QStringList{"interaction/danmaku","interaction/emoji","interaction/right","interaction/avoid",
                   "interaction/subtitles","interaction/names"}.contains(key)){
        configureInteraction(key.mid(12),value);
        return;
    }
    if (QStringList{"light","tray","theater","roomFold","voiceFold","miniFloat","notify/voice","notify/movie","notify/popup","hallPlayerFold","hallMembersFold","hallTimerFold","hallAlign","hallMessagesFold","hallNoMembers","hallNoTimer","hallNoAlign","hallNoPlayer","hallFlip","hallNoScreen","hallNoNames","hallDusk","noBubbles","movieBothChat","movieSoloChat","voiceCards","embedPlayer","embedIdle","ui/opened","hallIdleOpen","homeSetupHidden","simpleHome","cardFoldVoice","cardFoldRoom","cardFoldJoint","cardJoined",
                   "miniCardFoldVoice","miniCardFoldRoom","miniCardFoldJoint","miniCardJoined","miniCardsReady",
                   "cardTalkOffVoice","cardTalkOffRoom","cardTalkOffJoint","cardJointVoice",
                   "miniCardTalkOffVoice","miniCardTalkOffRoom","miniCardTalkOffJoint","miniCardJointVoice"}.contains(key)) prefs.setValue(key,value);
    if(key=="webBridge"&&installed("sync")){prefs.setValue(key,value);web.enable(value);}
    if(key=="sync/discover"){prefs.setValue(key,value);room.discoverPlayers=value&&qApp->platformName()=="windows";}
    if(key=="sync/loopback"||key=="sync/autoFile"){
        prefs.setValue(key,value);
        room.configureAudio(prefs.value("sync/loopback").toBool(),prefs.value("sync/autoFile",true).toBool());
    }
    if(key=="sync/correct"){prefs.setValue(key,value);room.correct=value;}
    if(key=="sync/wait"){prefs.setValue(key,value);room.bufferWait=value;if(!value)room.webHold({});}
    if(key=="skipHistory"){
        const bool changed=setting(key)!=value;
        prefs.setValue(key,value);
        if(value)rememberPlayback();
        if(changed){
            ++historyEpoch;
            if(!opening.isEmpty())opening["_discardHistory"]=true;
            publish("history.policy",{{"skip",value}});
        }
    }
    if (key=="light") { prefs.remove("theme/personal"); emit themeChanged(); }
    emit updated();
}
static QVariantMap prepareManualSource(const QString &path,bool solo,quint64 generation){
    auto row=manualMedia(path);
    if(!row.isEmpty())row[solo?"_soloTicket":"_roomTicket"]=generation;
    return row;
}
bool Desktop::dropSource(const QList<QUrl> &urls){
    if(manual.isRunning()||urls.size()!=1||!urls.first().isLocalFile()){notify("请拖入一个本地视频或目录");return false;}
    const QString filter="视频 (*.mkv *.mp4 *.avi *.ts *.m2ts *.mov *.webm *.wmv *.flv *.m4v *.mpg *.mpeg)";
    const bool solo=!room.online();
    const auto generation=room.mediaGeneration();
    QFileInfo fi(urls.first().toLocalFile());
    if(fi.isDir()){
        auto name=QFileDialog::getOpenFileName(nullptr,"选择片源",fi.absoluteFilePath(),filter);
        if(name.isEmpty())return false;
        fi.setFile(name);
    }
    if(!fi.isFile()||!fi.isReadable()||!QDir::match(filter.mid(filter.indexOf('(')+1).chopped(1).split(' '),fi.fileName())){
        notify("请选择支持的本地视频");return false;
    }
    if(manual.isRunning())return false;
    manual.setFuture(QtConcurrent::run(prepareManualSource,fi.absoluteFilePath(),solo,generation));
    return true;
}
void Desktop::action(const QString &key,int id) {

    Q_UNUSED(id)
    if(key=="homeManual"){
        if(manual.isRunning()||!room.online())return;
        const auto stamp=room.mediaGeneration();
        const auto leader=room.info()["leader"].toString();
        auto path=QFileDialog::getOpenFileName(nullptr,"选择本地视频",{},"视频 (*.mkv *.mp4 *.avi *.ts *.m2ts *.mov *.webm *.wmv *.flv *.m4v *.mpg *.mpeg)");
        if(path.isEmpty())return;
        if(!room.online()||manual.isRunning()||stamp!=room.mediaGeneration()||leader!=room.info()["leader"].toString()){
            notify("影厅或主控已变化，请重新选择视频");return;
        }
        manual.setFuture(QtConcurrent::run([path,stamp,leader]{
            auto item=manualMedia(path);
            if(!item.isEmpty()){item["_homeTicket"]=stamp;item["_homeLeader"]=leader;}
            return item;
        }));
    }else if(key=="manual"){
        if(manual.isRunning())return;
        const bool solo=!room.online();
        const auto generation=room.mediaGeneration();
        auto path=QFileDialog::getOpenFileName(nullptr,"选择本地视频",{},"视频 (*.mkv *.mp4 *.avi *.ts *.m2ts *.mov *.webm *.wmv *.flv *.m4v *.mpg *.mpeg)");
        if(!path.isEmpty()&&!manual.isRunning())manual.setFuture(QtConcurrent::run(prepareManualSource,path,solo,generation));
    } else if (key=="player") {
        auto file=QFileDialog::getOpenFileName(nullptr,QString("选择 %1").arg(platform::player),{},"PotPlayer (PotPlayerMini64.exe PotPlayerMini.exe)");
        if (!file.isEmpty()) prefs.setValue("player",file);

    }
}
void Desktop::play(QVariantMap row,bool announce,bool automatic){
    if (player.isRunning() || !opening.isEmpty()) {notify("请等待上一次选片结束");return;}
    const auto before=room.info();
    const auto request=room.mediaGeneration();
#ifdef Q_OS_WIN
    if(room.online()&&room.leading()&&!automatic&&!before.value("utc").toDouble())announce=true;
#endif
    const auto oldPath=before.value("mediaPath").toString();
    const auto oldName=before.value("local").toString().isEmpty()?before.value("film").toString():before.value("local").toString();
    if(!automatic&&announce&&room.online()&&room.leading()&&before.value("members").toList().size()>1&&
       (!oldPath.isEmpty()||!oldName.isEmpty())&&(oldPath.isEmpty()||row.value("path").toString()!=oldPath)){
        QString title=row.value("homeTitle").toString();
        if(title.isEmpty())title=row.value("title").toString();
        if(title.isEmpty())title=QFileInfo(row.value("path").toString()).fileName();
        QMessageBox question(QMessageBox::Question,"全厅换片",{},QMessageBox::Yes|QMessageBox::No);
        question.setDefaultButton(QMessageBox::No);
        question.setTextFormat(Qt::PlainText);
        question.setText(QString("将《%1》换为《%2》？\n全厅将收到新片源信息，当前播放会暂停。")
            .arg(oldName.isEmpty()?QFileInfo(oldPath).fileName():oldName,title));
        if(question.exec()!=QMessageBox::Yes)return;
    }
    auto exe=locatePlayer(prefs.value("player").toString());
    if (exe.isEmpty()) {
        if (automatic) return;
        action("player");
        exe=locatePlayer(prefs.value("player").toString());
        if (exe.isEmpty()) return;
    }
    if(request!=room.mediaGeneration()||!opening.isEmpty()||player.isRunning()||
       before.value("me")!=room.info().value("me")||before.value("leading")!=room.info().value("leading")||
       before.value("online")!=room.online()||oldPath!=room.historySource()){
        notify("影厅或片源已变化，请重新选片");return;
    }
    ++*playbackEpoch;
#ifdef Q_OS_WIN
    row["_manualPause"]=room.online()&&!automatic&&!room.info()["utc"].toDouble();
    if(row["_manualPause"].toBool()&&room.leading())announce=true;
#endif
    row["_playId"]=QString::number(++playSerial);
    if(setting("skipHistory"))row["_discardHistory"]=true;
    opening=row;

    publish("media.opening",row);
    announcing=announce;
    // Discovery alone does not give us ownership of an unrelated player.
    auto prior=watching;
    ticket=room.online()?room.beginOpen():0;
    notify(QString("正在等待 %1 确认当前文件…").arg(platform::player));
    player.setFuture(QtConcurrent::run([exe,row,prior,owner=home,guard=ticket?room.openEpoch():playbackEpoch,stamp=ticket?ticket:playbackEpoch->load()]() mutable {

        const auto warning=row["captionWarning"].toString();
#ifdef Q_OS_WIN
        row["_owner"]=owner;
        auto result=launchAndVerify(exe,row,prior,guard,stamp);
#else
        auto result=launchAndVerify(exe,row,prior);
#endif
        if(result.window&&!warning.isEmpty())result.message="已播放  ·  "+warning;
        return result;
    }));
}

bool Desktop::bindWorkspace(QObject *service){
    // The stand-in of a library that is not loaded yet gives way to it.
    if(service&&provider&&!provider->property("resting").toBool())return false;
    if(provider)disconnect(provider,nullptr,this,nullptr);
    provider=service;
    if(service){
        connect(service,SIGNAL(toast(QString,bool)),this,SIGNAL(toast(QString,bool)));
        connect(service,SIGNAL(openDownloads()),this,SIGNAL(openDownloads()));
        connect(service,SIGNAL(showRoom()),this,SIGNAL(showRoom()));
    }else room.catalogue({},false);
    syncExtension();emit modulesChanged();return true;
}
void Desktop::publish(QString topic,QVariantMap data){
    if(provider)QMetaObject::invokeMethod(provider,"eventFromHost",Qt::DirectConnection,Q_ARG(QString,topic),Q_ARG(QVariantMap,data));
    emit serviceEvent(topic,data);
}
QVariant Desktop::invokeService(QString op,QVariantMap a){
    auto target=room.activePlayer();if(!target.window)target=watching;
    if(op=="state"&&a.value("companions").toBool()){
        // Names of the other people in the room, for the library's watch log.
        QStringList names;
        if(room.online()){
            const auto info=room.info();
            for(const auto &m:info["members"].toList())
                if(m.toMap()["uid"]!=info["me"])names<<m.toMap()["name"].toString().left(20);
        }
        return names.mid(0,8);
    }
    if(op=="state")return QVariantMap{{"skipHistory",setting("skipHistory")},{"online",room.online()},{"leading",room.leading()},{"busy",room.online()||voice.online()},
        {"voice",voice.online()},{"sync",installed("sync")},{"path",target.path},{"window",qulonglong(target.window)},{"opening",!opening.isEmpty()}};
    if(op=="media.catalogue"){room.catalogue(a["rows"].toList(),a["automatic"].toBool());return true;}
    if(op=="media.generation")return QVariant::fromValue(room.mediaGeneration());
    if(op=="media.play"){
        if(a.value("generation").toULongLong()!=room.mediaGeneration()||!opening.isEmpty())return false;
        play(a["record"].toMap(),a["announce"].toBool(),a["automatic"].toBool());
        if(!opening.isEmpty()&&(room.online()||setting("embedIdle"))&&!a["automatic"].toBool())emit showPlayback();
        return !opening.isEmpty();
    }
    if(op=="media.subtitle"){
        auto exe=locatePlayer(prefs.value("player").toString()),file=a["file"].toString();
        if(!target.window||exe.isEmpty()||a["window"].toULongLong()!=target.window||player.isRunning()||
           target.path.compare(a["path"].toString(),Qt::CaseInsensitive)||!QFileInfo(file).isFile())return false;
        const auto current=openPlayers();
        return current.size()==1&&current[0].window==target.window&&!current[0].path.compare(target.path,Qt::CaseInsensitive)&&
            QProcess::startDetached(exe,{"/current","/sub="+QDir::toNativeSeparators(file)},QFileInfo(exe).absolutePath());
    }
    if(op=="player.configure"){action("player");return true;}
    if(op=="history.policy"){preference("skipHistory",a["skip"].toBool());return true;}
    if(op=="room.show"){emit showRoom();return true;}
    if(op=="room.state")return room.info();
    if(op=="player.state")return room.timeline();
    if(op=="ui.theme")return themeColors();
    if(op=="ui.notify"){emit toast(a["text"].toString(),a["ok"].toBool());return true;}
    if(op=="browser.status")return extensionInfo();
    if(op=="event"){emit serviceEvent("addon."+a["topic"].toString(),a);return true;}
    return {};
}
QString sessionKey(const QString &path){
    return QString::fromLatin1(QCryptographicHash::hash(path.toCaseFolded().toUtf8(),QCryptographicHash::Sha256).toHex());
}
QString safeFileName(QString name){
    name.replace(QRegularExpression(R"([<>:"/\\|?*\x00-\x1F])"),"_");
    name=name.trimmed().remove(QRegularExpression("[. ]+$"));
    if(name.contains(QRegularExpression("(?i)^(CON|NUL|AUX|PRN|COM[1-9]|LPT[1-9])(\\.|$)")))return {};
    return name;
}
QVariantMap manualMedia(const QString &path){
    QFileInfo fi(path);
    if(!fi.isFile()||fi.isSymLink()||!fi.size())return {};
    bool quick=false;
    QFile fp(fi.absoluteFilePath());
    if (!fp.open(QIODevice::ReadOnly)) return {};
    const qint64 size=fi.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(size));
    qint64 previous=-1;
    for (auto pos : {qint64(0),qMax<qint64>(0,size/2-32768),qMax<qint64>(0,size-65536)}) {
        if (pos==previous) continue;
        if (!fp.seek(pos)) return {};
        hash.addData(fp.read(65536));
        previous=pos;
    }
    QString resolution,duration,tracks,report;
    const auto ffmpeg=QCoreApplication::applicationDirPath()+platform::ffmpeg;
    if (!quick && QFileInfo::exists(ffmpeg)) {
        QProcess probe;
        probe.start(ffmpeg,{"-nostdin","-hide_banner","-protocol_whitelist","file","-i",fi.absoluteFilePath()});
        if (!probe.waitForFinished(6000)) { probe.kill(); probe.waitForFinished(1000); }
        const QString text=QString::fromUtf8(probe.readAllStandardError());report=text;
        duration=QRegularExpression(R"(Duration: (\d+:\d+:\d+))").match(text).captured(1);
        auto pixels=QRegularExpression(R"(Video:[^\n]*?\b\d{2,5}x(\d{2,5})\b)").match(text);
        if (pixels.hasMatch()) resolution=pixels.captured(1)+"P";
        tracks=QString("%1 音轨  ·  %2 字幕").arg(text.count("Audio:")).arg(text.count("Subtitle:"));
    }
    const auto time=duration.split(':');
    const auto seconds=time.size()==3?time.at(0).toInt()*3600+time.at(1).toInt()*60+time.at(2).toInt():0;
    QVariantMap row{{"duration",seconds},{"bytes",size},{"modified",fi.lastModified().toMSecsSinceEpoch()},
            {"sample",QString::fromLatin1(hash.result().toHex())},{"tracks",tracks}};

    row["title"]=fi.completeBaseName();row["path"]=fi.canonicalFilePath();row["ident"]=0;
    return row;
}
