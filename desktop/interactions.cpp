#include "platform_paths.h"
#include "desktop.h"
#include "routes.h"
#include <QApplication>
#include <QRegularExpression>
#include <QtConcurrentRun>
#include <QThread>
#include <QClipboard>
#include <QJsonDocument>
#include <QInputDialog>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QFileDialog>
#include <QMenu>
#include <QNetworkInterface>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QVBoxLayout>
#include "brand.h"
#include <QEventLoop>
#include <QDateTimeEdit>
#include <QDir>
#include <QTimeZone>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include "vault.h"

namespace {
const QString builtin="https://cinesync.9nmlip.workers.dev";
bool confirm(QString title,QString prompt){
    QMessageBox m(QMessageBox::Question,title,{},QMessageBox::Yes|QMessageBox::No);
    m.setDefaultButton(QMessageBox::No);m.setTextFormat(Qt::PlainText);m.setText(prompt);return m.exec()==QMessageBox::Yes;
}
void buttons(QDialog &d,QFormLayout &layout){
    auto b=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addRow(b);QObject::connect(b,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    QObject::connect(b,&QDialogButtonBox::rejected,&d,&QDialog::reject);
}
bool trust(QSettings &prefs,QString origin){
    auto known=prefs.value("sync/trust").toStringList();
    if(origin==builtin||known.contains(origin))return true;
    if(!confirm("信任同步服务器","将向以下服务器发送昵称、播放进度和影厅消息，确认信任？\n"+origin))return false;
    known<<origin;prefs.setValue("sync/trust",known);return true;
}
}
void Desktop::screeningConnect(QString nick,QString invite,QString address,int port,bool withVoice){
    if(!room.connected())switchRoom(nick,invite,address,port,withVoice);
}
QStringList Desktop::syncServers() const{
    return QStringList{builtin}+prefs.value("sync/trust").toStringList();
}
void Desktop::manageServer(QString address,bool remove){
    auto host=Room::origin(address);
    if(host.isEmpty()||address.contains('#')){QMessageBox::warning(nullptr,"同步服务器","请填写 HTTPS 服务器根地址");return;}
    auto key="codes/"+sessionKey(host);
    if(remove){
        if(!confirm("移除服务器",host==builtin?"清除默认服务器的建房码？":"移除信任并清除已保存的建房码？\n"+host))return;
        auto known=prefs.value("sync/trust").toStringList();known.removeAll(host);
        prefs.setValue("sync/trust",known);prefs.remove(key);
        if(prefs.value("sync/default")==host)prefs.remove("sync/default");
    }else{
        bool ok=false;
        auto code=QInputDialog::getText(nullptr,"同步服务器",host+"\n建房码（留空保留现有设置）",QLineEdit::Password,{},&ok);
        if(!ok||!trust(prefs,host))return;
        if(!code.trimmed().isEmpty())prefs.setValue(key,vault(code.trimmed().toUtf8()));
        prefs.setValue("sync/default",host);
    }
    emit updated();
}
QString Desktop::usualMethod()const{
    const auto last=prefs.value("layout/roomMethod").toString();
    if(QStringList{"tailscale","lan","interface","web","mumble"}.contains(last))return last;
    if(voice.online())return "mumble";
    return !room.hostingAddress(1).isEmpty()?"tailscale":!room.hostingAddress(2).isEmpty()?"lan":"web";
}
bool Desktop::switchRoom(QString nick,QString invite,QString address,int port,bool withVoice,QString method){
    if(nick.simplified().isEmpty()||!installed("sync"))return false;
    const auto original=room.invitation();
    invite=invite.trimmed();
    if(!original.isEmpty()&&invite.section("~voice1.",0,0)==original)return true;
    if(!invite.isEmpty()||!QStringList{"tailscale","lan","interface"}.contains(method))method="auto";
    Room candidate;
    Room &destination=original.isEmpty()?room:candidate;
    auto ready=[&]{
        if(!original.isEmpty()&&!confirm("切换影厅",room.info()["host"].toBool()?"切换会结束当前直连影厅，其他成员将断开。确定切换？":"确定离开当前影厅并连接新影厅？"))return false;
        if(original!=room.invitation()||!installed("sync"))return false;

        room.setProperty("requestMethod",method);
        room.setProperty("requestAddress",address);
        return true;
    };
    const auto offer=voice.offer(invite);
    int mark=invite.indexOf("~voice1.");
    if(mark>=0){
        if(offer.isEmpty()||mark==0){QMessageBox::warning(nullptr,"邀请","邀请中的语音信息无效");return false;}
        invite.truncate(mark);
    }
    if(invite.isEmpty()&&address=="Mumble 频道"){
        // Sync over Mumble plugin data: members in the same voice channel form the room.
        if(!voice.syncBus().online()){QMessageBox::warning(nullptr,"Mumble 同步","请先连接 Mumble 服务器并选择频道");return false;}
        const auto channel=voice.info()["channelTarget"];
        if(voice.syncBus().unconfirmedMove){notify("请先确认当前语音频道，再进入同步观影");return false;}
        if(!original.isEmpty()){
            if(!ready())return false;
            if(voice.syncBus().unconfirmedMove||!voice.syncBus().online()||channel!=voice.info()["channelTarget"])return false;
            room.leave();
        }
        room.mumble(nick);
        return room.connected();
    }
    if(!invite.isEmpty()&&invite.startsWith("cinesync://")){
        const auto u=QUrl::fromEncoded(invite.toUtf8(),QUrl::StrictMode);
        if(invitationAddresses(u).isEmpty()){
            QMessageBox::warning(nullptr,"邀请","请填写完整的直连邀请");return false;
        }
        if(!ready())return false;
        destination.join(nick,invite);
    }
    else if(invite.isEmpty()&&address!="网页影厅"){
        if(!room.validBinding(address)||port<0||port>65535||!ready())return false;
        destination.host(nick,address,port);
        if(!original.isEmpty()&&!destination.connected()&&room.info()["host"].toBool()&&port&&
           QUrl(original).port()==port&&confirm("端口占用","原影厅仍使用该端口。为新影厅自动分配可用端口？"))
            destination.host(nick,address,0);
    }
    else{
        QString server=Room::origin(invite),code;
        if(invite.isEmpty()){
            QDialog d;d.setWindowTitle("创建网页影厅");QFormLayout l(&d);
            auto servers=new QComboBox;servers->setEditable(true);servers->setMinimumWidth(350);
            servers->addItem(builtin);servers->addItems(prefs.value("sync/trust").toStringList());
            servers->setCurrentText(prefs.value("sync/default",builtin).toString());
            auto pass=new QLineEdit;pass->setEchoMode(QLineEdit::Password);pass->setPlaceholderText("可留空，使用已保存的建房码");
            auto save=new QCheckBox("用当前系统账户加密保存建房码");
            l.addRow("服务器",servers);l.addRow("建房码",pass);l.addRow(save);buttons(d,l);
            if(!d.exec())return false;
            server=Room::origin(servers->currentText());code=pass->text().trimmed();
            if(server.isEmpty()||servers->currentText().contains('#')){QMessageBox::warning(nullptr,"同步服务器","请填写 HTTPS 服务器根地址");return false;}
            if(!trust(prefs,server))return false;
            prefs.setValue("sync/default",server);
            auto key="codes/"+sessionKey(server);
            if(code.isEmpty())code=QString::fromUtf8(vault(prefs.value(key).toByteArray(),true));
            else if(save->isChecked())prefs.setValue(key,vault(code.toUtf8()));
        }else if(server.isEmpty()||!invite.contains('#')){
            QMessageBox::warning(nullptr,"邀请","请粘贴完整的 M&C 影厅邀请");return false;
        }
        if(!trust(prefs,server))return false;
        if(!ready())return false;
        destination.cloud(nick,server,invite,code);
    }
    if(!original.isEmpty()){
        QDialog pending;bool cancelled=false;
        pending.setWindowTitle("切换影厅");pending.setWindowModality(Qt::ApplicationModal);pending.setMinimumWidth(380);
        QVBoxLayout rows(&pending);rows.setSpacing(14);
        rows.addWidget(new WaitingLine("正在验证新影厅，原影厅保持连接…"));
        auto keys=new QDialogButtonBox(QDialogButtonBox::Cancel);rows.addWidget(keys);
        connect(keys,&QDialogButtonBox::rejected,&pending,&QDialog::reject);
        QEventLoop loop;QTimer timeout;timeout.setSingleShot(true);
        connect(&timeout,&QTimer::timeout,&loop,&QEventLoop::quit);
        connect(&pending,&QDialog::rejected,&loop,[&]{cancelled=true;loop.quit();});
        connect(&candidate,&Room::changed,&loop,[&]{if(candidate.online()||!candidate.connected())loop.quit();});
        if(candidate.connected()&&!candidate.online()){timeout.start(12000);pending.show();loop.exec();}
        pending.hide();
        if(cancelled||original!=room.invitation()||!installed("sync"))return false;
        if(!room.adopt(candidate)){
            emit toast("切换失败，已保留当前影厅 · "+(candidate.connected()?QString("连接超时"):candidate.info()["status"].toString()),false);
            return false;
        }
    }
    if(!room.connected()||!installed("voice")||!withVoice)return room.connected();
    if(!offer.isEmpty())voice.joinChoice(offer,offer["channels"].toList().first().toMap(),nick,{});
    else{
        const auto current=voice.info();
        voice.connectionDialog(current["host"].toString(),current["port"].toInt(),-1,nick);
    }
    return true;
}
void Desktop::diagnosePlayer(){
    if(sampling.isRunning())return;
    extern QList<PotTarget> openPlayers();
    auto players=openPlayers();QStringList names;
    for(auto p:players)names<<QString("窗口 %1   ").arg(names.size()+1)+QFileInfo(p.path).fileName();
    if(names.isEmpty()){playerReading=QString("未识别到播放本地文件的 %1 窗口").arg(platform::player);emit playbackChanged();return;}
    int index=names.size()==1?0:names.indexOf(QInputDialog::getItem(nullptr,"播放器诊断","选择保持播放的窗口",names,0,false));
    if(index<0)return;
    playerReading="正在采样，请保持播放 5 秒…";emit playbackChanged();
    connect(&sampling,&QFutureWatcher<QString>::finished,this,[this]{
        playerReading=sampling.result();emit playbackChanged();
    },Qt::SingleShotConnection);
    sampling.setFuture(QtConcurrent::run([target=players[index],cancel=stop]()->QString{
        auto epoch=std::make_shared<std::atomic_uint64_t>(1);
        QElapsedTimer clock;clock.start();
        double previous=0,prevAt=0,first=0,firstAt=0,error=0,peak=0;
        int count=0,changes=0;
        while(clock.elapsed()<5000&&!cancel->load()){
            auto sample=exchangePlayer(target,{},epoch,1);
            double now=clock.nsecsElapsed()*1e-9;
            if(!sample.valid)return "读取失败，请检查窗口和片源是否已变化";
            if(sample.playing){
                if(!count){first=sample.position;firstAt=now;}
                else{
                    changes+=sample.position!=previous;
                    auto diff=qAbs((sample.position-previous)-(now-prevAt));
                    error+=diff;peak=qMax(peak,diff);
                }
                ++count;previous=sample.position;prevAt=now;
            }
            QThread::msleep(50);
        }
        if(count<10)return "诊断时请让视频保持播放";
        return QString("采样 %1 次，读数变化 %2 次，速度 %3×，单次平均误差 %4 ms，最大 %5 ms")
            .arg(count).arg(changes).arg((previous-first)/(prevAt-firstAt),0,'f',3)
            .arg(qRound(1000*error/(count-1))).arg(qRound(1000*peak));
    }));
}
bool Desktop::validInvitation(QString text) const {
    text=text.trimmed();
    const int mark=text.indexOf("~voice1.");
    if(mark>=0){
        if(!voice.offer(text).value("invited").toBool())return false;
        text.truncate(mark);
    }
    if(text.startsWith("cinesync://"))
        return !invitationAddresses(QUrl::fromEncoded(text.toUtf8(),QUrl::StrictMode)).isEmpty();
    return text.contains('#')&&!Room::origin(text).isEmpty();
}
void Desktop::roomMenu(QString op){
    if(op=="tools"){
        dialog.open(this,[this,op,context=room.invitation(),online=room.online()]{
            if(room.online()==online&&context==room.invitation())openRoomMenu(op);
        });
        return;
    }
    openRoomMenu(op);
}
void Desktop::openRoomMenu(QString op){
    if(op=="diagnose"){diagnosePlayer();return;}
    if(op=="resume"){
        if(lastPosition>0&&lastSource==room.historySource()&&!lastSource.isEmpty()&&room.info()["canControl"].toBool()){
            room.offset(lastOffset);room.seek(lastPosition);
        }
        return;
    }
    if(op=="clearHistory"){
        if(!confirm("清空续播记录","清空已保存的续播位置和偏移？影片、收藏和已看标记都会保留。"))return;
        ++historyEpoch;
        if(!opening.isEmpty())opening["_discardHistory"]=true;
        prefs.remove("playback");prefs.remove("legacyPlayback");publish("history.clear");

        lastPosition=lastOffset=0;savedAt=QDateTime::currentMSecsSinceEpoch();emit playbackChanged();return;
    }
    if(op=="addSync"){
        auto url=QInputDialog::getText(nullptr,"添加同步服务器","HTTPS 根地址").trimmed();
        if(!url.isEmpty())manageServer(url,false);
        return;
    }
    if(op=="leave"||op=="leaveBoth"){
        const auto state=room.info();
        const auto others=state.value("members").toList().size()-1;
        const bool both=op=="leaveBoth";
        if(state.value("host").toBool()&&others>0){
            const auto context=room.invitation();
            const auto session=voice.info().value("session");
            const QString extra=both?"同时退出语音。":voice.info().value("online").toBool()?"语音会保留。":"";
            if(!confirm("结束影厅",QString("另外 %1 人的同步观影也将结束。\n%2确定结束影厅？").arg(others).arg(extra)))return;
            const auto current=room.info();
            if(!room.online()||!current.value("host").toBool()||current.value("me")!=state.value("me")||
               room.invitation()!=context||(both&&session!=voice.info().value("session")))return;
            if(current.value("members").toList().size()>others+1){notify("影厅人数已变化，请重新确认");return;}
        }
        room.leave();if(both)voice.leave();return;
    }
    if(op=="disconnect"){
        const bool audio=voice.online()&&!voice.syncOnly();
        if(!room.online()){if(voice.online())voice.leave();return;}
        if(!audio){roomMenu("leave");return;}
        QMenu menu;
        auto mic=menu.addAction("退出语音");
        auto film=menu.addAction(room.info()["host"].toBool()&&room.info()["members"].toList().size()>1?"结束影厅":"退出影厅");
        auto both=menu.addAction("同时退出语音和影厅");
        auto choice=menu.exec(QCursor::pos());if(!choice)return;
        if(choice==film||choice==both){roomMenu(choice==both?"leaveBoth":"leave");return;}
        if(choice==mic&&room.overMumble())voice.setAudioEnabled(false);
        else if(choice==mic)voice.leave();
        return;
    }
    if(op=="solo"){extern void soloSchedule(Desktop &);soloSchedule(*this);return;}
    if(op=="demo"){room.demo();return;}
    if(op=="tailscale"){
        QString ip=room.hostingAddress(1);
        if(ip.isEmpty()){QMessageBox::information(nullptr,"Tailscale","没有检测到在线的 Tailscale 接口，原有连接保持不变。");return;}
        auto n=room.info()["nickname"].toString();
        if(n.isEmpty())n=prefs.value("nickname").toString().simplified();
        if(n.isEmpty()){QMessageBox::information(nullptr,"Tailscale","请先填写昵称");return;}
        if(!switchRoom(n,{},ip,52520,false,"tailscale"))return;
        if(room.online()){room.copyInvite();emit toast("已重建 Tailscale 影厅并复制邀请",true);return;}
        auto connection=std::make_shared<QMetaObject::Connection>();
        auto link=room.invitation();
        *connection=connect(&room,&Room::changed,this,[this,connection,link]{
            if(room.invitation()==link&&!room.online())return;
            disconnect(*connection);
            if(room.invitation()==link&&room.online()){room.copyInvite();emit toast("已重建 Tailscale 影厅并复制邀请",true);}
        });
        return;
    }
    if(op=="invite"){
        auto v=voice.info();
        if(!voice.online()||v["guard"].toBool()||!confirm("复制邀请","在观影邀请里附带语音服务器地址和频道？\n选择否只复制观影邀请。")){room.copyInvite();return;}
        QJsonArray x{v["host"].toString(),v["port"].toInt(),v["channel"].toInt(),v["room"].toString()};
        QApplication::clipboard()->setText(room.invitation()+"~voice1."+QString::fromLatin1(QJsonDocument(x).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)));return;
    }
    if(op=="server"){
        QMenu m;auto server=m.addAction("添加私人服务器…");
        auto forget=m.addMenu("移除信任和建房码");
        auto saved=prefs.value("sync/trust").toStringList();
        for(auto &url:saved)forget->addAction(url);
        auto threshold=m.addAction("自动校正阈值…");
        auto a=m.exec(QCursor::pos());if(!a)return;
        if(a==server){
            auto s=QInputDialog::getText(nullptr,"同步服务器","HTTPS 根地址");
            if(s.isEmpty())return;
            auto url=Room::origin(s);
            if(url.isEmpty()||s.contains('#')){QMessageBox::warning(nullptr,"同步服务器","地址无效");return;}
            manageServer(url,false);
        }else if(a==threshold){
            bool accepted=false;auto n=QInputDialog::getDouble(nullptr,"同步设置","校正阈值（秒）",prefs.value("sync/threshold",.30).toDouble(),.05,3,2,&accepted);
            if(accepted&&n>0){room.setThreshold(n);prefs.setValue("sync/threshold",n);}
        }else if(saved.removeAll(a->text())){
            manageServer(a->text(),true);
        }
        return;
    }
    QMenu menu;
    auto info=room.info();
    auto bindPlayer=menu.addAction(QString("接管已打开的 %1…").arg(platform::player));
    auto rebuild=menu.addAction("用 Tailscale 重建并复制邀请");
    auto schedule=menu.addAction("定时播放…");schedule->setEnabled(info["canControl"].toBool());
    auto cancel=menu.addAction("取消定时");cancel->setEnabled(schedule->isEnabled()&&!info["schedule"].toString().isEmpty());
    auto code=menu.addAction("输入约定码…");code->setEnabled(schedule->isEnabled());
    auto source=menu.addAction("对齐音轨与声音来源…");
    auto effect=menu.addAction("影厅音效…");effect->setVisible(voice.online());
    auto calib=menu.addAction(info["calibrating"].toBool()?"取消手动对齐":"开始手动对齐");calib->setEnabled(room.leading());
    auto share=menu.addAction("分享字幕、种子或链接…");
    auto inbox=menu.addMenu(QString("收到的资源  ·  %1").arg(attachments.size()));
    auto received=attachments;
    for(auto pair:received)inbox->addAction(pair.first+"    "+pair.second["file"].toString("链接"));
    auto both=menu.addAction("断开全部连接");both->setVisible(voice.online());
    auto context=room.invitation();
    if(op=="copyTime"){
        auto when=info["utc"].toDouble();
        if(when>0)QApplication::clipboard()->setText(QDateTime::fromSecsSinceEpoch(qint64(when),QTimeZone::UTC).toString("'T-'yyyyMMdd-HHmmss'Z-'")+QString::number(qRound(info["at"].toDouble())));
        return;
    }
    auto a=op=="schedule"?schedule:op=="cancel"?cancel:op=="code"?code:op=="track"?source:
        op=="manualAlign"?calib:op=="bind"?bindPlayer:menu.exec(QCursor::pos());
    if(!a||!a->isEnabled()||room.invitation()!=context)return;
    if(a==rebuild){roomMenu("tailscale");return;}
    if(a==bindPlayer){
        extern QList<PotTarget> openPlayers();
        auto players=openPlayers();QStringList names;
        for(auto &p:players)names<<QString("窗口 %1    ·    ").arg(names.size()+1)+QDir::toNativeSeparators(p.path);
        if(names.isEmpty()){QMessageBox::information(nullptr,"接管播放器",QString("未识别到正在播放本地文件的 %1 实例").arg(platform::player));return;}
        auto selection=QInputDialog::getItem(nullptr,"接管播放器","仅控制选中的实例，保留当前播放进度",names,0,false);
        int i=names.indexOf(selection);if(i<0||room.invitation()!=context)return;
        takePlayer(players.at(i));
    }else if(a==both){roomMenu("leaveBoth");}
    else if(a==schedule){
        QDialog d;d.setWindowTitle("定时播放");QFormLayout form(&d);
        auto at=new QDateTimeEdit(QDateTime::currentDateTime().addSecs(120));at->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
        auto pos=new QDoubleSpinBox;pos->setRange(0,9999999);pos->setValue(room.timeline()["position"].toDouble());
        form.addRow("本机时间",at);form.addRow("起播秒数",pos);buttons(d,form);
        if(d.exec()&&room.invitation()==context&&at->dateTime()>QDateTime::currentDateTime()){
            room.scheduleAt(at->dateTime().toMSecsSinceEpoch()/1000.,pos->value());
            if(confirm("约定码","复制可发给朋友的播放约定码？"))
                QApplication::clipboard()->setText(at->dateTime().toUTC().toString("'T-'yyyyMMdd-HHmmss'Z-'")+QString::number(qRound(pos->value())));
        }
    }else if(a==effect)emit showPreferences(4);
    else if(a==code){
        auto text=QInputDialog::getText(nullptr,"定时播放","输入约定码").trimmed();
        auto time=QDateTime::fromString(text.section('-',0,2),"'T-'yyyyMMdd-HHmmss'Z'");time.setTimeZone(QTimeZone::UTC);
        bool ok=false;auto pos=text.section('-',3).toInt(&ok);
        if(ok&&pos>=0&&time.isValid()&&time>QDateTime::currentDateTimeUtc())room.scheduleAt(time.toMSecsSinceEpoch()/1000.,pos);
        else if(!text.isEmpty())QMessageBox::warning(nullptr,"约定码","约定码无效或时间已到");
    }else if(a==cancel)room.scheduleAt(0,0);
    else if(a==source){
        bool ok=false;
        auto stamp=room.mediaGeneration();
        QString file;
        auto choice=QInputDialog::getItem(nullptr,"声音来源","系统回环会读取扬声器输出，包括其他应用。手动选取仅对本片有效。",
            {"自动选择","当前影片音轨","手动选择本机文件","系统声音回环"},0,false,&ok);
        if(!ok||stamp!=room.mediaGeneration())return;
        if(choice.startsWith("系统"))return room.setAlignmentSource("loopback",-1);
        if(choice.startsWith("自动"))return room.setAlignmentSource({},-1);
        file=choice.startsWith("手动")?QFileDialog::getOpenFileName(nullptr,"对齐来源"):room.localPath();
        if(file.isEmpty()){
            if(choice.startsWith("当前"))emit toast("没有已接管的本地影片",false);
            return;
        }
        auto probe=new QFutureWatcher<QList<AudioTrack>>(this);
        connect(probe,&QFutureWatcherBase::finished,this,[this,file,stamp,probe]{
            probe->deleteLater();
            if(!room.online()||stamp!=room.mediaGeneration())return;
            QStringList options{"自动比对 · 优先默认音轨"};
            for(auto item:probe->result())options<<item.description;
            bool chosen=false;
            int index=-1;
            if(options.size()==1)index=QInputDialog::getInt(nullptr,"音轨","无法读取音轨描述，输入音轨编号，0 自动",0,0,64,1,&chosen)-1;
            else index=options.indexOf(QInputDialog::getItem(nullptr,"音轨",QFileInfo(file).fileName(),options,0,false,&chosen))-1;
            if(chosen&&index>=-1&&room.online()&&stamp==room.mediaGeneration())room.setAlignmentSource(file,index);
        });
        probe->setFuture(QtConcurrent::run(probeTracks,file));
    }else if(a==calib)room.calibrate(info["calibrating"].toBool()?"cancel":"start");
    else if(a==share)shareResource();
    else if(int i=inbox->actions().indexOf(a);i>=0&&i<received.size()){
        auto data=received[i].second;auto link=data["link"].toString();
        if(!link.isEmpty()){
            if(!confirm("接收链接","打开以下资源？\n"+link))return;
            if(link.startsWith("magnet:")){if(workspace())publish("link.receive",{{"url",link}});else emit toast("没有可接收此链接的模组",false);}
            else QDesktopServices::openUrl(QUrl(link));
        }else{
            auto path=QFileDialog::getSaveFileName(nullptr,"另存附件",data["file"].toString());
            if(path.isEmpty())return;
            auto bytes=QByteArray::fromBase64(data["body"].toString().toLatin1());
            QFile out(path);
            if(QFileInfo(path).suffix()!=QFileInfo(data["file"].toString()).suffix()||!out.open(QFile::NewOnly|QFile::WriteOnly)||out.write(bytes)!=bytes.size())
                QMessageBox::warning(nullptr,"保存失败","请选择新的同类型文件名");
        }
    }
}
void Desktop::takePlayer(const PotTarget &chosen){
    auto row=manualMedia(chosen.path);if(row.isEmpty())return;
    room.opened(room.beginOpen(chosen.window),row,chosen.window,false);
}
bool Desktop::playerInstalled()const{return !locatePlayer(prefs.value("player").toString()).isEmpty();}
// PotPlayer windows playing a local file, for the embedded picture's chooser.
void Desktop::refreshPlayers(){
    if(scanningPlayers||bindingPlayer||!room.online())return;
    extern QList<PotTarget> openPlayers();
    scanningPlayers=true;
    auto task=new QFutureWatcher<QList<PotTarget>>(this);
    connect(task,&QFutureWatcherBase::finished,this,[this,task,stamp=room.mediaGeneration()]{
        task->deleteLater();scanningPlayers=false;
        if(!room.online()||stamp!=room.mediaGeneration()||bindingPlayer)return;
        candidates=task->result();
        QVariantList rows;
        for(auto &p:candidates)rows.append(QVariantMap{{"window",QString::number(p.window)},{"name",QFileInfo(p.path).fileName()}});
        emit playersReady(rows);
    });
    task->setFuture(QtConcurrent::run(openPlayers));
}
void Desktop::bindPlayer(const QString &window){
    if(!room.online()||bindingPlayer)return;
    extern QList<PotTarget> openPlayers();
    for(const auto &chosen:candidates)if(QString::number(chosen.window)==window){
        bindingPlayer=true;
        auto task=new QFutureWatcher<QList<PotTarget>>(this);
        connect(task,&QFutureWatcherBase::finished,this,[this,task,chosen,stamp=room.mediaGeneration()]{
            task->deleteLater();bindingPlayer=false;
            if(!room.online()||stamp!=room.mediaGeneration())return;
            for(auto &p:task->result())if(p.window==chosen.window&&p.path==chosen.path){takePlayer(p);return;}
            refreshPlayers();
        });
        task->setFuture(QtConcurrent::run(openPlayers));return;
    }
}
// Counts open PotPlayer windows, also idle ones or ones playing a stream or a network path.
// "PotPlayer 已关闭" must only follow the process, not whether a local file can be read.
int Desktop::playerWindows()const{
#ifdef Q_OS_WIN
    int count=0;
    for(auto name:{L"PotPlayer64",L"PotPlayer",L"PotPlayerMini64",L"PotPlayerMini"}){
        HWND hwnd=nullptr;
        while((hwnd=FindWindowExW(nullptr,hwnd,name,nullptr))&&count<64)++count;
    }
    return count;
#else
    extern QList<PotTarget> openPlayers();
    return int(openPlayers().size());
#endif
}
