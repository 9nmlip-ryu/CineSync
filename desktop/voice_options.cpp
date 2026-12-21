#include "vault.h"
#include "voice.h"
#include <QApplication>
#include <QRandomGenerator>
#include <cmath>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QClipboard>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QSlider>
#include <QScrollArea>
#include <QScreen>
#include <QVBoxLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QDateTime>
#include <QCryptographicHash>

static void finish(QDialog &d,QFormLayout &l){
    auto b=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);l.addRow(b);
    QObject::connect(b,&QDialogButtonBox::accepted,&d,&QDialog::accept);QObject::connect(b,&QDialogButtonBox::rejected,&d,&QDialog::reject);
}
void Voice::arrival(){
    if(target!=current()||(!targetName.isEmpty()&&channels.value(target)!=targetName)){
        guard=true;notice="频道已变，确认后才能发声";
        if(target>=0&&channels.contains(target)&&(targetName.isEmpty()||targetName==channels.value(target)))requestChannel(target);
        else restoreMic=false;
        return;
    }
    if(pendingChannel==current()&&!pendingToken.isEmpty()){
        const auto k=credentialKey(current());
        if(!k.isEmpty()){
            config.setValue(k,pendingToken);
            config.setValue("profiles/"+endpoint+"/tokenNames/"+k.section('/',-1),vault(channelPath(current()).toUtf8()));
            config.sync();
        }
    }
    pendingToken.clear();
    pendingChannel=-1;guard=false;targetName=channels.value(target);confirmedChannel=targetName;
    confirmedId=target;confirmedPath=channelPath(target);
    if(joint.value("server").toString()==endpoint&&joint.value("channel",-1).toInt()==-1)
        config.setValue("joint",joint);
    else if(joint.value("server").toString()==endpoint&&joint.value("channel").toInt()==target&&joint.value("title")==targetName)
        config.setValue("joint",joint);
    joint.clear();
    if(restoreMic){
        restoreMic=false;
        auto now=generation,stamp=ticket;
        QTimer::singleShot(240,this,[this,now,stamp]{if(generation==now&&ticket==stamp&&!voiceTarget&&!guard&&current()==target)setMic(true);});
    }
}
void Voice::editSyncServer(QString id,QString fallback,QObject *owner){
    dialog.open(this,[this,id,fallback,who=QPointer<QObject>(owner),bound=bool(owner),stamp=generation]{
        if((bound&&!who)||generation!=stamp||online()||socket||retry.isActive())return;
        if(id.isEmpty()){
            connectionDialog("",64738,-1,fallback,true,who.data());
            return;
        }
        const auto prefix="profiles/"+id+"/";
        const auto address=config.value(prefix+"server").toString();
        const int p=config.value(prefix+"port",64738).toInt();
        if(address.isEmpty()||id!=profileKey(address,p))return;
        const auto user=config.value(prefix+"name").toString();
        connectionDialog(address,p,-1,user.isEmpty()?fallback:user,true,who.data());
    });
}
void Voice::connectionDialog(QString address,int p,int channel,QString name,bool sync,QObject *owner){
    const QPointer<QObject> who(owner);
    const auto stamp=generation;
    auto canSync=[&]{return (!owner||who)&&generation==stamp&&!online()&&!socket&&!retry.isActive();};
    QDialog box;
    if(sync)box.setWindowTitle(address.isEmpty()?"添加 Mumble 服务器":"Mumble 服务器");
    else box.setWindowTitle(address.isEmpty()?"添加语音服务器":"语音服务器");
    box.setMinimumWidth(448);QFormLayout l(&box);
    l.setContentsMargins(20,20,20,20);l.setVerticalSpacing(12);l.setHorizontalSpacing(8);
    auto hostField=new QLineEdit(address);auto nickField=new QLineEdit(name);
    auto secret=new QLineEdit;secret->setEchoMode(QLineEdit::Password);auto portField=new QSpinBox;
    portField->setRange(1,65535);portField->setValue(p);
    secret->setPlaceholderText("可选，仅本次连接使用");
    hostField->setMaxLength(255);nickField->setMaxLength(64);secret->setMaxLength(255);
    const auto oldKey=profileKey(address,p);
    auto key="profiles/"+oldKey+"/";
    auto title=new QLineEdit(config.value(key+"title").toString());title->setMaxLength(80);
    auto privateBox=new QCheckBox("私人观影服务器");privateBox->setChecked(config.value(key+"private").toBool());
    auto tcp=new QCheckBox("强制使用 TCP 语音");tcp->setChecked(config.value(key+"tcp").toBool());
    auto channelField=new QSpinBox;channelField->setRange(-1,2147483647);channelField->setSpecialValueText("默认");channelField->setValue(channel);
    l.addRow("名称",title);l.addRow("地址",hostField);l.addRow("端口",portField);
    l.addRow("昵称",nickField);l.addRow("密码",secret);
    auto remember=new QCheckBox("在此设备记住密码（连接成功后）");
    l.addRow(remember);
    bool original=sync&&!address.isEmpty();
    auto detach=[&]{
        original=false;
        secret->clear();remember->setChecked(false);
        secret->setPlaceholderText("可选，仅本次连接使用");
    };
    if(sync){
        if(original&&syncPreference(oldKey).value("hasPassword").toBool()){
            connect(remember,&QCheckBox::toggled,&box,[&](bool checked){
                secret->setPlaceholderText(checked&&original?"密码已保存，留空使用":"可选，仅本次连接使用");
            });
            remember->setChecked(true);
        }
        connect(hostField,&QLineEdit::textEdited,&box,detach);
        connect(nickField,&QLineEdit::textEdited,&box,detach);
        connect(portField,&QSpinBox::valueChanged,&box,detach);
    }
    l.addRow(privateBox);l.addRow(tcp);
    l.addRow("频道 ID",channelField);l.setRowVisible(channelField,channel>=0);
    auto identities=new QHBoxLayout;identities->setSpacing(9);
    for(const auto &text:QStringList{"导入身份","导出身份"}){
        auto button=new QPushButton(text);button->setAutoDefault(false);identities->addWidget(button);
        connect(button,&QPushButton::clicked,&box,[&,text]{
            auto hostname=hostField->text().trimmed();
            if(hostname.isEmpty()){hostField->setFocus();return;}
            auto id=profileKey(hostname,portField->value());
            if(text=="导出身份"&&!config.contains("identity/"+id)){
                QMessageBox::information(&box,"语音身份","请先连接该服务器或导入已有身份。");return;
            }
            const auto before=sync?config.value("identity/"+id).toByteArray():QByteArray{};
            manageIdentity(id,text);
            if(sync&&before!=config.value("identity/"+id).toByteArray())detach();
        });
    }
    l.addRow(identities);
    if(!address.isEmpty()){
        auto fp=config.value("pin/"+profileKey(address,p)).toString();
        if(!fp.isEmpty()){
            auto show=new QPushButton("服务端指纹");
            l.addRow(show);
            connect(show,&QPushButton::clicked,&box,[&,fp]{
                QMessageBox message(QMessageBox::Information,"服务端指纹",{},QMessageBox::Ok,&box);
                message.setTextFormat(Qt::PlainText);message.setTextInteractionFlags(Qt::TextSelectableByMouse);
                message.setText(address+":"+QString::number(p)+"\nSHA-256\n"+fp);message.exec();
            });
        }
    }
    auto actions=new QHBoxLayout;auto save=new QPushButton("保存");auto join=new QPushButton("连接");
    actions->setSpacing(8);actions->addStretch();actions->addWidget(save);actions->addWidget(join);
    l.addRow(actions);join->setObjectName("brand");join->setDefault(true);save->setAutoDefault(false);
    bool saveOnly=false;
    auto submit=[&](bool only){
        if(hostField->text().trimmed().isEmpty()){hostField->setFocus();return;}
        if(sync&&hostField->text().contains("://")){
            QMessageBox::information(&box,"Mumble 服务器","请填写服务器地址。频道链接请使用临时连接。");
            hostField->setFocus();return;
        }
        if(nickField->text().trimmed().isEmpty()){nickField->setFocus();return;}
        saveOnly=only;box.accept();
    };
    connect(save,&QPushButton::clicked,&box,[&]{submit(true);});
    connect(join,&QPushButton::clicked,&box,[&]{submit(false);});
    if(!box.exec())return;
    if(sync&&!canSync())return;
    if(!saveOnly&&socket&&QMessageBox::question(nullptr,"切换连接","断开当前语音并连接所选入口？")!=QMessageBox::Yes)return;
    auto newKey=profileKey(hostField->text().trimmed(),portField->value());
    // Match against the profile BEFORE saving new fields. A changed endpoint
    // or nickname must not silently select another account's credentials.
    const auto profile=original&&matchesProfile(oldKey,hostField->text().trimmed(),portField->value(),nickField->text().trimmed())
        ?oldKey:QString();
    if(!address.isEmpty()&&newKey!=oldKey&&config.contains("identity/"+oldKey)&&!config.contains("identity/"+newKey)&&
        QMessageBox::question(nullptr,"服务器身份","这个地址是原服务器的另一个入口吗？确认沿用身份，选择否使用独立身份。",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
        config.setValue("identity/"+newKey,config.value("identity/"+oldKey));
    if(hostField->text().trimmed().isEmpty()||nickField->text().trimmed().isEmpty())return;
    auto prefix="profiles/"+newKey+"/";
    config.setValue(prefix+"tcp",tcp->isChecked());config.setValue(prefix+"private",privateBox->isChecked());
    config.setValue(prefix+"title",title->text().trimmed());config.setValue(prefix+"server",hostField->text().trimmed());
    config.setValue(prefix+"port",portField->value());config.setValue(prefix+"name",nickField->text().trimmed());
    emit profilesChanged();
    if(saveOnly)return;
    if(sync){
        if(!canSync())return;
        const auto choice=profile.isEmpty()?QVariantMap{}:config.value(prefix+"syncChannel").toMap();
        const auto dest=hostField->text().trimmed(),user=nickField->text().trimmed();
        emit syncServerRequested(profile,dest,portField->value(),user,choice,who.data());
        if(canSync())enterSync(dest,portField->value(),user,secret->text(),profile,remember->isChecked(),choice);
        return;
    }
    enter(hostField->text(),portField->value(),nickField->text(),secret->text());
    credentialChoice(!address.isEmpty()&&oldKey==newKey?oldKey:QString(),remember->isChecked());
    target=channelField->value();
}
void Voice::loadSettings(){
    config.beginGroup("audio");
    for(auto k:config.childKeys())settings[k]=config.value(k);
    config.endGroup();applyAudio();
}
void Voice::applyAudio(){
    if(!audioThread.isRunning())sound.configure(settings);
    else QMetaObject::invokeMethod(&sound,[this,s=settings]{sound.configure(s);},Qt::QueuedConnection);
}
void Voice::volume(bool input,int percent){
    QString k=input?"gain":"volume";settings[k]=qBound(0,percent,200);
    config.setValue("audio/"+k,settings[k]);applyAudio();emit audioChanged();emit changed();
}
void Voice::seats(QVariantList members,QString self,bool sharedMumble){
    inRoom=!members.isEmpty();
    if(!online()||previewing||dataOnly){assignedSeats.clear();assignedPositions.clear();voiceSlots.clear();return;}
    Seats angles;Positions positions;
    if(!inRoom){
        // Assign only newcomers, in stable key order. Equal nicknames can still
        // have different sessions. Never rotate existing speakers on a roster change.
        QMap<QString,int> present;
        for(auto it=users.cbegin();it!=users.cend();++it){
            if(it.key()==session)continue;
            if(it->channel!=current()&&!users.value(session).listening.contains(it->channel)
                &&!metadata.value(current()).links.contains(it->channel))continue;
            auto key=userKey(it.key());
            if(present.contains(key))key+="/"+QString::number(it.key());
            present[key]=it.key();
        }
        voiceSlots.removeIf([&](auto i){return !present.contains(i.key());});
        QSet<int> taken;
        for(int slot:voiceSlots)taken.insert(slot);
        for(auto it=present.cbegin();it!=present.cend();++it){
            int slot=voiceSlots.value(it.key(),-1);
            if(slot<0){
                slot=int(qHash(it.key(),0)%121);
                for(int i=0;i<121&&taken.contains(slot);++i)slot=(slot+47)%121;
                taken.insert(slot);voiceSlots.insert(it.key(),slot);
            }
            const double angle=(slot-60)*3.141592653589793/180.;
            angles[it.value()]={angle,1};
            positions[it.value()]={{4,5},{4-.7*std::sin(angle),5+.7*std::cos(angle)}};
        }
    }else{
        auto coords=[](QString seat){return QPointF(4.+(seat.mid(1).toDouble()-3.5)*.55,6.5-QString("ABCD").indexOf(seat.left(1)));};
        QPointF center(4,5);
        for(auto &v:members)if(v.toMap()["uid"]==self)center=coords(v.toMap()["seat"].toString());
        for(auto it=users.cbegin();it!=users.cend();++it){
            if(it.key()==session)continue;
            const auto mapped=config.value("seatMap/"+userKey(it.key())).toString();
            for(const auto &v:members){
                const auto m=v.toMap();const auto seat=m["seat"].toString();
                const bool same=sharedMumble?m["uid"].toString()=="s"+QString::number(it.key()):
                    !m["name"].toString().compare(it->name,Qt::CaseInsensitive);
                if(seat.isEmpty()||!(mapped.isEmpty()?same:seat==mapped))continue;
                const auto source=coords(seat),delta=source-center;
                angles[it.key()]={std::atan2(-delta.x(),delta.y()),qMin(1.,.7/qMax(.35,std::hypot(delta.x(),delta.y())))};
                positions[it.key()]={center,source};break;
            }
        }
    }
    if(angles==assignedSeats&&positions==assignedPositions)return;
    assignedSeats=angles;assignedPositions=positions;
    QMetaObject::invokeMethod(&sound,[this,angles,positions]{sound.seating(angles,positions);},Qt::QueuedConnection);
}
QString Voice::userKey(int id)const{
    const auto u=users.value(id);
    const auto stable=u.registration>=0?"uid-"+QString::number(u.registration):u.hash;
    return endpoint+"/"+profileKey(stable.isEmpty()?u.name:stable,0);
}
void Voice::refreshVolumes(){
    for(auto it=users.cbegin();it!=users.cend();++it)userConfig(it.key());
}
QVariant Voice::memberPreference(const QString &key,int id,QVariant fallback) const{
    const auto path=key+"/"+userKey(id);
    if(config.contains(path))return config.value(path);
    const auto hash=users.value(id).hash;
    if(hash.isEmpty()||!config.value("profiles/"+endpoint+"/mumbleMembers").toBool())return fallback;
    return config.value("mumbleMembers/"+profileKey(hash,0)+"/"+key,fallback);
}
void Voice::userConfig(int id){
    if(!users.contains(id))return;
    auto &user=users[id];
    const auto suffix=userKey(id);
    if(!user.hash.isEmpty()||user.registration>=0){
        const auto oldName=endpoint+"/"+profileKey(user.name,0);
        const auto oldCert=endpoint+"/"+profileKey(user.hash,0);
        bool migrate=!config.contains("claimed/"+oldName)&&!user.name.isEmpty();
        for(QString k:{"people/","reduce/","seatMap/","mute/","ignore/","friend/","note/"}){
            if(config.contains(k+suffix))continue;
            if(!user.hash.isEmpty()&&config.contains(k+oldCert))config.setValue(k+suffix,config.value(k+oldCert));
            else if(migrate&&config.contains(k+oldName))config.setValue(k+suffix,config.value(k+oldName));
        }
        if(migrate)config.setValue("claimed/"+oldName,true);
    }
    user.muted=memberPreference("mute",id).toBool();
    user.ignored=memberPreference("ignore",id).toBool();
    user.friendMark=memberPreference("friend",id).toBool();
    user.note=memberPreference("note",id).toString();
    user.preferredVolume=memberPreference("people",id,100).toInt();
    int volume=user.muted?0:user.preferredVolume;
    const auto me=users.value(session);
    if(user.channel!=current()&&me.listening.contains(user.channel))
        volume=qRound(volume*me.factors.value(user.channel,1));
    user.percent=volume;
    if(!volume){
        utterance.remove(id);
        activity.remove(id);speaking.remove(id);hearing=-3000;
        for(auto v:activity)hearing=qMax(v,hearing);
    }
    if(!audioThread.isRunning())return;
    int reduction=config.value("reduce/"+suffix,-1).toInt();
    QMetaObject::invokeMethod(&sound,[this,id,volume,reduction,prio=user.priority]{sound.userVolume(id,volume,reduction,prio);},Qt::QueuedConnection);
}
void Voice::memberVolume(int id){
    detail("volume",id);
}
void Voice::showMemberVolume(int id){
    if(id==session||!users.contains(id))return;
    const auto name=users[id].name,suffix=userKey(id);
    const auto serial=users[id].serial;
    const auto stamp=generation;
    QDialog box;box.setMinimumWidth(340);box.setWindowTitle("成员语音");QVBoxLayout layout(&box);
    layout.setContentsMargins(18,18,18,18);layout.setSpacing(10);
    auto title=new QLabel;title->setTextFormat(Qt::PlainText);title->setText(name);title->setStyleSheet("font-size:18px;font-weight:600;");
    layout.addWidget(title);
    auto caption=new QLabel;layout.addWidget(caption);
    auto bar=new QSlider(Qt::Horizontal);bar->setObjectName("memberGain");bar->setAccessibleName("成员音量");
    bar->setRange(0,200);bar->setValue(memberPreference("people",id,100).toInt());
    caption->setText(QString("音量   %1%").arg(bar->value()));layout.addWidget(bar);
    auto reduce=new QComboBox;reduce->addItems({"跟随全局","关闭","适中","强"});
    reduce->setCurrentIndex(config.value("reduce/"+suffix,-1).toInt()+1);
    reduce->setEnabled(VoiceAudio::noiseAvailable());
    layout.addWidget(new QLabel("接收端降噪"));layout.addWidget(reduce);
    auto seat=new QComboBox;seat->addItem("自动 · 同昵称",QString());
    for(auto row:QString("ABCD"))for(int i=1;i<=6;i++){auto s=QString(row)+QString::number(i);seat->addItem(s,s);}
    seat->setCurrentIndex(qMax(0,seat->findData(config.value("seatMap/"+suffix).toString())));
    layout.addWidget(new QLabel("关联影厅座位"));layout.addWidget(seat);
    auto done=new QPushButton("完成");done->setObjectName("brand");layout.addWidget(done);
    auto valid=[&]{return generation==stamp&&online()&&users.contains(id)&&users[id].name==name&&users[id].serial==serial&&userKey(id)==suffix;};
    connect(this,&Voice::changed,&box,[&]{if(!valid())box.reject();});
    connect(bar,&QSlider::valueChanged,&box,[&](int v){
        if(!valid())return;
        caption->setText(QString("音量   %1%").arg(v));
        config.setValue("people/"+suffix,v);userConfig(id);
    });
    connect(reduce,&QComboBox::activated,&box,[&](int i){
        if(valid()){config.setValue("reduce/"+suffix,i-1);userConfig(id);}
    });
    connect(seat,&QComboBox::activated,&box,[&]{
        if(valid()){config.setValue("seatMap/"+suffix,seat->currentData());emit changed();}
    });
    connect(done,&QPushButton::clicked,&box,&QDialog::accept);box.exec();
}
void Voice::setMemberVolume(int id,int percent){
    if(id==session||!users.contains(id))return;
    config.setValue("people/"+userKey(id),qBound(0,percent,200));
    userConfig(id);emit changed();
}
bool Voice::testInput(bool enabled){
    if(trial){trial->close();trial.reset();level=0;emit meter();emit changed();}
    if(!enabled||online()||socket||retry.isActive())return false;
    auto probe=std::make_unique<VoiceAudio>(false);
    probe->configure(settings);
    connect(probe.get(),&VoiceAudio::level,this,[this](int v){level=v;emit meter();});
    if(settings.value("monitor").toBool()){
        auto audio=probe.get();
        auto next=std::make_shared<quint64>(0);
        int delay=settings.value("testDelay").toInt(),loss=settings.value("testLoss").toInt();
        connect(audio,&VoiceAudio::encoded,audio,[audio,next,delay,loss,shortFrame=settings.value("quality")==2||(settings.value("quality")==5&&settings.value("shortFrames").toBool())](const QByteArray &frame,quint64){
            auto seq=*next;*next+=shortFrame?1:2;
            if(!frame.isEmpty()&&loss&&QRandomGenerator::global()->bounded(100)<loss)return;
            QTimer::singleShot(delay,audio,[audio,frame,seq]{audio->packet(1,seq,frame,frame.isEmpty(),1);});
        });
    }
    connect(probe.get(),&VoiceAudio::routeChanged,this,[this]{testInput(false);},Qt::QueuedConnection);
    probe->start();
    if(!probe->microphone(true)){probe->close();return false;}
    trial=std::move(probe);emit changed();return true;
}
void Voice::saveDuck(bool movie){
    const auto prefix=movie?QString("film/"):QString("game/");
    const QVariantMap defaults{{"level",45},{"down",150},{"wait",600},{"up",800}};
    for(auto it=defaults.cbegin();it!=defaults.cend();++it)
        config.setValue("presets/"+prefix+it.key(),settings.value(it.key(),it.value()));
}
void Voice::previewDuck(bool on){
    if(!on&&!duckUntil)return;
    duckUntil=on?elapsed.elapsed()+3000:0;
    if(on)duckPreview.start();else duckPreview.stop();
    duck();
}
void Voice::duck(){
#ifdef Q_OS_MACOS
    return;
#endif
    auto now=elapsed.elapsed();
    bool testing=now<duckUntil;
    if(!testing)duckUntil=0;
    if(dataOnly||(!testing&&(!online()||!settings.value("duck").toBool()))||previewing||simulated){
        if(attenuation.state()!=QProcess::NotRunning)attenuation.closeWriteChannel();
        return;
    }
    if(attenuation.state()==QProcess::NotRunning)attenuation.start(QCoreApplication::applicationFilePath(),{"--duck-worker"});
    if(attenuation.bytesToWrite()>4096)return;
    auto cfg=QJsonObject::fromVariantMap(settings);
    cfg["active"]=testing||(settings["self"].toBool()&&now-talking<320)||(settings.value("others",true).toBool()&&now-hearing<320);
    if(!testing&&settings["autoDuck"].toBool()){
        QString preset=inRoom?"presets/film/":"presets/game/";
        cfg["level"]=config.value(preset+"level",inRoom?45:65).toInt();
        cfg["down"]=config.value(preset+"down",inRoom?150:80).toInt();
        cfg["wait"]=config.value(preset+"wait",inRoom?600:350).toInt();
        cfg["up"]=config.value(preset+"up",inRoom?800:400).toInt();
    }
    attenuation.write(QJsonDocument(cfg).toJson(QJsonDocument::Compact)+"\n");
}
void Voice::options(QString op){
    if(op=="add"){connectionDialog("",64738,-1,nick);return;}
    if(op=="duck"){
        QDialog box;box.setWindowTitle("说话时降低其他应用音量");QFormLayout f(&box);
        QMap<QString,QCheckBox*> checks;
        auto check=[&](QString key,QString text,bool value=false){auto c=new QCheckBox(text);c->setChecked(settings.value(key,value).toBool());checks[key]=c;f.addRow(c);};
        check("duck","启用自动压低");check("self","我说话时");check("others","其他人说话时",true);check("autoDuck","自动切换游戏与观影参数");
        auto targets=new QComboBox;targets->addItems({"所有其他应用","仅下面的应用","排除下面的应用"});
        targets->setCurrentIndex(settings.value("target",1).toInt());
        auto apps=new QLineEdit(settings.value("apps","PotPlayerMini64.exe PotPlayerMini.exe").toString());apps->setMinimumWidth(290);apps->setMaxLength(512);
        f.addRow("范围",targets);f.addRow("进程名",apps);
        auto number=[&](QString key,QString text,int value,int max){
            auto spin=new QSpinBox;spin->setRange(0,max);spin->setValue(settings.value(key,value).toInt());spin->setObjectName(key);f.addRow(text,spin);
        };
        number("level","保留音量 %",45,100);number("down","降低耗时 ms",150,5000);number("wait","等待 ms",600,5000);number("up","恢复耗时 ms",800,5000);
        finish(box,f);if(!box.exec())return;
        for(auto it=checks.cbegin();it!=checks.cend();++it)settings[it.key()]=it.value()->isChecked();
        settings["target"]=targets->currentIndex();settings["apps"]=apps->text();
        for(auto n:box.findChildren<QSpinBox*>())settings[n->objectName()]=n->value();
        for(auto it=settings.cbegin();it!=settings.cend();++it)config.setValue("audio/"+it.key(),it.value());
        duck();emit audioChanged();return;
    }
    if(op=="stats"){
        extern void showVoiceDiag(Voice &);
        showVoiceDiag(*this);return;
    }
    if(op=="servers"){
        QMenu menu;
        auto add=menu.addAction("添加并连接…");
#ifdef Q_OS_WIN
        auto migrate=menu.addAction("从 Mumble 导入…");
#endif
        config.beginGroup("profiles");auto profiles=config.childGroups();config.endGroup();
        for(auto id:profiles){
            if(!config.contains("profiles/"+id+"/server"))continue;
            auto key="profiles/"+id+"/";auto label=config.value(key+"server").toString()+":"+config.value(key+"port").toString();
            auto title=config.value(key+"title").toString();
            if(!title.isEmpty())label=title+"  ·  "+label;
            if(config.value(key+"private").toBool())label="私人  ·  "+label;
            auto sub=menu.addMenu(label);
            for(QString action:{"连接或编辑","身份与证书","移除"})sub->addAction(action)->setData(id);
        }
        auto a=menu.exec(QCursor::pos());if(!a)return;
        if(a==add)return connectionDialog("",64738,-1,nick);
#ifdef Q_OS_WIN
        if(a==migrate)return importMumble();
#endif
        auto id=a->data().toString(),key="profiles/"+id+"/";
        if(a->text()=="身份与证书")return manageIdentity(id);
        if(a->text()=="移除"){
            if(QMessageBox::question(nullptr,"移除","移除此入口，保留身份备份？")==QMessageBox::Yes)config.remove(key.chopped(1));
            emit profilesChanged();
            return;
        }
        connectionDialog(config.value(key+"server").toString(),config.value(key+"port").toInt(),-1,config.value(key+"name").toString());return;
    }
}
QVariantMap Voice::offer(QString invite) const{
    int mark=invite.indexOf("~voice1.");
    if(mark<0||invite.size()>2800)return {};
    auto fields=QJsonDocument::fromJson(QByteArray::fromBase64(invite.mid(mark+8).toLatin1(),
            QByteArray::Base64UrlEncoding|QByteArray::AbortOnBase64DecodingErrors)).array();
    if(fields.size()!=4)return {};
    auto name=fields.at(0).toString().trimmed();int p=fields.at(1).toInt();
    if(name.isEmpty()||name.size()>253||p<1||p>65535||fields[2].toInt(-1)<0||
       !fields[3].isString()||fields[3].toString().size()>180)return {};
    return {{"address",name},{"port",p},{"title","邀请 · "+name+":"+QString::number(p)},{"invited",true},
        {"channels",QVariantList{QVariantMap{{"id",fields[2].toInt()},{"name",fields[3].toString()}}}}};
}
void Voice::joinChoice(QVariantMap profile,QVariantMap choice,QString fallback,QString password){
    auto address=profile["address"].toString().trimmed();int p=profile["port"].toInt();
    int channel=choice.value("id",-1).toInt();auto title=choice["name"].toString();
    if(address.isEmpty()||p<1||p>65535||channel< -1)return;
    const QVariantMap selection{{"server",profileKey(address,p)},{"channel",channel},{"title",title}};
    if(online()&&host.compare(address,Qt::CaseInsensitive)==0&&p==port){
        if(channel<0){config.setValue("joint",selection);return;}
        if(!channels.contains(channel)||channels.value(channel)!=title){
            notice="目标频道已变化，保留当前语音连接";emit changed();return;
        }
        if(channel!=current()){joint=selection;changeChannel(channel);}
        else config.setValue("joint",selection);
        return;
    }
    if(profile["invited"].toBool()||socket||retry.isActive()){
        QMessageBox question(QMessageBox::Question,"语音邀请",{},QMessageBox::Yes|QMessageBox::No);
        question.setTextFormat(Qt::PlainText);question.setDefaultButton(QMessageBox::No);
        question.setText(QString("同时连接 %1:%2 的 %3？").arg(address).arg(p).arg(channel<0?"默认频道":title)+
            (socket?"\n将断开当前语音连接。":""));
        if(question.exec()!=QMessageBox::Yes)return;
    }
    auto name=config.value("profiles/"+profileKey(address,p)+"/name").toString();
    enter(address,p,name.isEmpty()?fallback:name,password);joint=selection;target=channel;
    if(!profile.value("invited").toBool())credentialChoice(profile.value("id").toString(),false);
    if(channel>=0)targetName=title;
}
void Voice::saveSyncPreference(){
    if(!online()||previewing||!socket||guard||pendingChannel>=0||!channels.contains(current()))return;
    const auto prefix="profiles/"+endpoint+"/";
    if(!config.contains(prefix+"server"))return;
    config.setValue("syncServer",endpoint);
    const auto path=channelPath(current());
    if(!path.isEmpty()&&!metadata.value(current()).temporary){
        const QVariantMap choice{{"id",current()},{"name",channels.value(current())},{"path",path}};
        config.setValue(prefix+"syncChannel",choice);
    }
    config.sync();
    if(config.status()!=QSettings::NoError)emit event("未能保存同步频道，请检查配置目录");
    emit profilesChanged();
}
QVariantList Voice::profiles(){
    QVariantList list;
    const auto syncRecent=config.value("syncServer").toString();
    const auto recent=profileKey(config.value("server").toString(),config.value("port",64738).toInt());
    config.beginGroup("profiles");const auto ids=config.childGroups();config.endGroup();
    for(const auto &id:ids){
        const auto k="profiles/"+id+"/";
        auto address=config.value(k+"server").toString();
        auto title=config.value(k+"title").toString();
        if(!address.isEmpty())list<<QVariantMap{{"id",id},
            {"recent",id==recent},{"syncRecent",id==syncRecent},
            {"syncLastChannel",config.value(k+"syncChannel").toMap().value("name").toString()},
            {"lastChannel",config.value(k+"lastChannel").toString()},{"title",title.isEmpty()?address:title},
            {"address",address},{"nick",config.value(k+"name").toString()},{"channels",config.value(k+"channels").toList()},{"port",config.value(k+"port",64738)}};
    }
    return list;
}
void Voice::server(QString op,QString id){
    // A plain join must stay immediate. Editing, switching and removal open dialogs.
    if(op=="copy"||(op=="join"&&!socket)){serverAction(op,id);return;}
    dialog.open(this,[this,op,id,stamp=generation]{
        if(generation==stamp)serverAction(op,id);
    });
}
void Voice::serverAction(QString op,QString id){
    for(auto entry:profiles())if(entry.toMap()["id"]==id){
        auto k="profiles/"+id+"/";
        if(op=="identity"){manageIdentity(id);return;}
        if(op=="remove"){
            if(QMessageBox::question(nullptr,"移除","移除此入口并保留身份备份？")==QMessageBox::Yes){
                if(config.value("syncServer").toString()==id)config.remove("syncServer");
                config.remove(k.chopped(1));emit profilesChanged();
            }
            return;
        }
        auto h=config.value(k+"server").toString(),n=config.value(k+"name").toString();
        int p=config.value(k+"port",64738).toInt();
        if(op=="copy"){
            if(h.contains(':')&&!h.startsWith('['))h="["+h+"]";
            QGuiApplication::clipboard()->setText(h+":"+QString::number(p));return;
        }
        if(op=="join"&&online()&&dataOnly&&h.compare(host,Qt::CaseInsensitive)==0&&p==port)setAudioEnabled(true);
        else if(op=="join"&&!socket){
            enter(h,p,n,{});
            // Secrets are only eligible on the explicit saved-profile action.
            if(socket&&endpoint==id)socket->setProperty("savedProfile",true);
        }
        else connectionDialog(h,p,-1,n);
        return;
    }
}
QStringList Voice::devices(bool input){
    QStringList out{"系统默认"};
    for(auto name:VoiceAudio::devices(input))out<<name;
    auto saved=settings.value(input?"input":"output").toString();
    if(!saved.isEmpty()&&!out.contains(saved))out<<saved;
    return out;
}
bool Voice::hasInput(){
    const auto list=VoiceAudio::devices(true);
    const auto saved=settings.value("input").toString();
    return !list.isEmpty()&&(saved.isEmpty()||list.contains(saved));
}
void Voice::option(QString k,QVariant v){
    const bool device=k=="input"||k=="output";
    static const QMap<QString,int> upper{{"gain",200},{"volume",200},{"wet",100},{"level",100},{"startup",2},
        {"target",2},{"receiveFilter",2},{"down",5000},{"wait",5000},{"up",5000},{"gateDb",-10},{"pttKey",255},{"quality",5},{"kbps",96},{"bufferMs",100},{"release",1000},{"testDelay",500},{"testLoss",40}};
    static const QStringList flags{"speakersPanel","speakText","adaptive","deepPLC","balance","shortFrames","fec","monitor","holdMute","udp","reconnect","noise","echo","agc","gate","ptt","spatial","hrtf","reverb","duck","self","others","autoDuck"};
    if(device||k=="apps")v=v.toString().left(512);
    else if(upper.contains(k))v=qBound(k=="gateDb"?-80:k=="kbps"?12:k=="bufferMs"?10:k=="release"?100:0,v.toInt(),upper.value(k));
    else if(flags.contains(k))v=v.toBool();
    else return;
    if(k=="reverb"&&v.toBool())option("spatial",true);
    if(k=="spatial"&&!v.toBool())option("reverb",false);
    if(settings.value(k)==v)return;
    settings[k]=v;config.setValue("audio/"+k,v);
    if(trial)testInput(false);
    bool restart=device&&online()&&!previewing&&!dataOnly;
    if(restart){setMic(false);stopMonitor();}
    applyAudio();
    if(restart){
        QMetaObject::invokeMethod(&sound,[this,silent=deaf]{sound.start();sound.silence(silent);},Qt::QueuedConnection);
        refreshVolumes();updateNetwork();
    }
    if(k=="duck")duck();
    if(k=="speakText"&&!v.toBool())readAloud({});
    emit audioChanged();emit changed();
}
