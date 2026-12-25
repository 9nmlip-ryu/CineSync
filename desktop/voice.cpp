#include "version.h"
#ifdef __APPLE__
#include <QCoreApplication>
#include <QPermission>
#endif
#include "voice.h"
#include "chatlog.h"
#include "avatar_letters.h"
#include <QUuid>
#include <opus.h>
#include <QUrl>
#include <QSysInfo>
#include <QCryptographicHash>
#include <QTextDocumentFragment>
#include <QtEndian>
#include <QSslCertificate>
#include <QSslKey>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include "vault.h"
#include "mumble_wire.h"
QString checkedImage(QString);

namespace {
using mumble::varint;
using mumble::num;
using mumble::str;
using mumble::Packet;
}
Voice::Voice(const QString &path,bool simulation):sound(simulation),config(path,QSettings::IniFormat),simulated(simulation) {
    connect(this,&Voice::textChanged,this,&Voice::feedChanged);
    // One lazy snapshot per notification for all QML consumers, even if the
    // dashboard, sidebar and voice page are visible together.
    connect(this,&Voice::changed,this,[this]{viewSnapshot.clear();emit viewChanged();});
    elapsed.start();loadSettings();
    cacheTimer.setSingleShot(true);cacheTimer.setInterval(180);
    connect(&cacheTimer,&QTimer::timeout,this,&Voice::cacheChannels);
    connect(&sound,&VoiceAudio::audible,this,[this](int id,quint64 serial,int strength){
        auto it=users.find(id);
        if(!online()||dataOnly||deaf||it==users.cend()||it->serial!=serial||it->muted||!it->percent||id==session)return;
        auto now=elapsed.elapsed();
        if(!activity.contains(id)||now-activity[id]>260)utterance[id]=now;
        activity[id]=now;
        it->amplitude=strength;
        emit speakerLevel(id,strength);
        if(now-utterance[id]>=80)hearing=now;
    },Qt::QueuedConnection);
    connect(&sound,&VoiceAudio::quality,this,[this](int rate,int ms,int delay,int fec,int plc,int dropped,int variation){
        if(!online()||dataOnly)return;
        audioJitter=variation;audioJitterAt=elapsed.elapsed();
        qualitySummary=QString("Opus %1 kb/s · %2 ms/包 · 起播缓冲 %3 ms · 冗余恢复 %4 · 丢帧补偿 %5 · 丢弃 %6")
            .arg(rate/1000).arg(ms).arg(delay).arg(fec).arg(plc).arg(dropped);
    },Qt::QueuedConnection);
    duckPreview.setInterval(150);
    connect(&duckPreview,&QTimer::timeout,this,[this]{
        if(elapsed.elapsed()>=duckUntil)duckPreview.stop();
        duck();
    });
    connect(&sound,&VoiceAudio::level,this,[this](int value){if(mic&&level!=value){level=value;emit meter();}},Qt::QueuedConnection);
    retry.setSingleShot(true);
    connect(&retry,&QTimer::timeout,this,[this]{
        auto secret=QString::fromUtf8(vault(protectedPass,true));
        fromRetry=true;dial(host,port,nick,secret);
    });
    // UDP voice skips the UI thread both ways: the link thread hands heard
    // frames to the audio thread and sends what the encoder produces.
    link.moveToThread(&netThread);
    netThread.setObjectName("CineSync voice network");
    netThread.start(QThread::HighestPriority);
    link.begin();
    routeTimer.setSingleShot(true);routeTimer.setInterval(0);
    connect(&routeTimer,&QTimer::timeout,this,&Voice::publishRoute);
    connect(this,&Voice::changed,this,[this]{if(!routeTimer.isActive())routeTimer.start();});
    connect(&link,&VoiceLink::packet,&sound,&VoiceAudio::packet,Qt::QueuedConnection);
    connect(&sound,&VoiceAudio::encoded,&link,&VoiceLink::encoded,Qt::QueuedConnection);
    // Also carries the end-of-speech frame queued just before voice is turned off.
    connect(&link,&VoiceLink::tunnel,this,[this](const QByteArray &frame,quint64 stamp){
        // A queued TLS fallback may arrive after mute, reconnect or a whisper target change.
        if(online()&&!guard&&((stamp==ticket&&mic&&!blocked())||(stamp==VoiceLink::closed&&!mic)))send(1,frame);
    });
    connect(&link,&VoiceLink::talking,this,[this](bool on){if(mic)talking=on?elapsed.elapsed():-3000;});
    connect(&link,&VoiceLink::whispered,this,[this](int id){if(auto it=users.find(id);it!=users.end())it->directed=elapsed.elapsed();});
    connect(&link,&VoiceLink::silentFrame,this,&Voice::silentFrame);
    connect(&link,&VoiceLink::changed,this,&Voice::changed);
    // An empty CryptSetup asks the server for its current nonce; the reply only
    // replaces our receive nonce (see case 15).
    connect(&link,&VoiceLink::resync,this,[this]{if(online()&&!dataOnly&&socket)send(15,{});});
    connect(&link,&VoiceLink::nonce,this,[this](const QByteArray &tx){if(online()&&!dataOnly&&socket)send(15,varint(18)+varint(16)+tx);});
    // Room sync over Mumble: plugin data only goes to sessions in our channel.
    connect(&pluginBus,&MumbleBus::outgoing,this,[this](QList<int> to,QByteArray data){
        QList<quint32> receivers;
        for(int s:to)if(s!=session&&users.contains(s)&&users.value(s).channel==current())receivers<<quint32(s);
        if(!online()||guard||previewing||receivers.isEmpty())return;
        send(mumble::pluginDataType,mumble::pluginData(receivers,MumbleBus::dataId(),data));
    });
    host=config.value("server").toString();port=config.value("port",64738).toInt();nick=config.value("name","观众").toString();
    connect(&sound,&VoiceAudio::routeChanged,this,[this]{
        if(!online()||dataOnly||previewing)return;
        switchMic(false);stopMonitor();restoreMic=false;
        QMetaObject::invokeMethod(&sound,[this,silent=deaf]{sound.start();sound.silence(silent);},Qt::QueuedConnection);
        refreshVolumes();updateNetwork();
        notice="系统音频设备已变化，已刷新设备并闭麦";emit changed();
    },Qt::QueuedConnection);
    connect(&sound,&VoiceAudio::warning,this,[this](const QString &s){
        if(online()){switchMic(false);notice=s;emit changed();}
    },Qt::QueuedConnection);
    connect(&clock,&QTimer::timeout,this,[this]{
        auto now=elapsed.elapsed();
        if(!dataOnly){duck();if(online())sampleNetwork();}
        QSet<int> active;
        for(auto i=activity.cbegin();i!=activity.cend();++i)if(now-i.value()<380)active.insert(i.key());
        if(mic&&now-talking<380)active.insert(session);
        if(active!=speaking){speaking=active;emit changed();}
        if(now-heardAt>22000 && pending.isEmpty()){lost("连接超时");return;}
        if(authenticated && now-pingAt>=2000){
            pingAt=now;const auto net=link.stats();
            send(3,num(1,now*1000)+num(2,net.good)+num(3,net.late)+num(4,net.lost)+num(6,net.received)+num(7,tunnelCount));
        }
        // Also refresh the link's copy when a change emitted nothing.
        publishRoute();
    });
}
Voice::~Voice(){
    stop({});
    if(audioThread.isRunning()){
        auto target=thread();
        QMetaObject::invokeMethod(&sound,[this,target]{sound.leaveThread();sound.moveToThread(target);},Qt::BlockingQueuedConnection);
        audioThread.quit();audioThread.wait();
    }
    if(netThread.isRunning()){
        auto target=thread();
        QMetaObject::invokeMethod(&link,[this,target]{link.finish();link.moveToThread(target);},Qt::BlockingQueuedConnection);
        netThread.quit();netThread.wait();
    }
}
int Voice::current()const{return users.value(session).channel;}
bool Voice::blocked()const{
    auto u=users.value(session);
    return dataOnly||!online()||deaf||u.deaf||u.mute||u.suppressed;
}
QVariantMap Voice::viewInfo()const{
    if(viewSnapshot.isEmpty())viewSnapshot=info();
    return viewSnapshot;
}
bool Voice::canReturnChannel()const{
    return online()&&!dataOnly&&guard&&pendingChannel<0&&confirmedId>=0&&confirmedId!=current()&&
        !confirmedPath.isEmpty()&&channels.value(confirmedId)==confirmedChannel&&
        channelPath(confirmedId)==confirmedPath&&metadata.value(confirmedId).allowed&&
        (permissions.value(confirmedId)&0x04); // Mumble Enter
}
QVariantMap Voice::info()const{
    QVariantList people,rooms,all;
    int badge=0;for(int count:unread)badge+=count;
    QMap<int,QVariantList> listeners;
    QMap<int,int> counts;
    // Everybody in a channel gets one letter, the same one in every view.
    QHash<int,QHash<int,QString>> named;
    for(auto it=users.cbegin();it!=users.cend();++it){
        ++counts[it->channel];
        named[it->channel].insert(it.key(),it->note.isEmpty()?it->name:it->note);
        for(int room:it->listening)listeners[room]<<QVariantMap{{"id",it.key()},{"name",it->name}};
    }
    QHash<int,QString> avatarText;
    for(const auto &group:std::as_const(named))avatarText.insert(Avatar::letters(group));
    const auto me=users.value(session);
    // Speaker changes and network stats don't affect the channel ordering.
    if(sortedChannels.size()!=channels.size()){
        sortedChannels=channels.keys();
        std::stable_sort(sortedChannels.begin(),sortedChannels.end(),[this](int a,int b){
            const auto x=metadata.value(a),y=metadata.value(b);
            if(x.pinned!=y.pinned)return x.pinned;
            if(x.order!=y.order)return x.order<y.order;
            return channels.value(a).localeAwareCompare(channels.value(b))<0;
        });
    }
    const int here=current();
    for(int id:std::as_const(sortedChannels)){
        const auto it=channels.constFind(id);
        const auto c=metadata.value(id);
        rooms<<QVariantMap{{"id",id},{"name",it.value()},{"parent",parents.value(id,-1)},{"order",c.order},{"max",c.capacity},
            {"count",counts.value(id)},{"temporary",c.temporary},{"restricted",c.restricted},{"allowed",c.allowed},
            {"hidden",c.hidden},{"pinned",c.pinned},{"linked",!c.links.isEmpty()},{"listeners",listeners.value(id)},{"listening",me.listening.contains(id)},
            {"factor",qRound(100*me.factors.value(id,1))},{"permissions",permissions.value(id)}};
    }
    for(auto it=users.cbegin();it!=users.cend();++it){
        QVariantMap person{{"id",it.key()},{"badge",unread.value(it.key())},{"name",it->name},{"mute",it->selfMute||it->mute||it->suppressed},
            {"channel",it->channel},{"talking",speaking.contains(it.key())},{"deaf",it->deaf||it->selfDeaf}};
        person["serial"]=it->serial;person["muted"]=it->muted;person["volume"]=it->preferredVolume;person["ignored"]=it->ignored;
        person["friendMark"]=it->friendMark;person["note"]=it->note;person["avatar"]=it->avatar;
        person["avatarText"]=avatarText.value(it.key());
        person["priority"]=it->priority;person["recording"]=it->recording;person["registered"]=it->registration>=0;
        person["directed"]=speaking.contains(it.key())&&elapsed.elapsed()-it->directed<600;
        // The first level can arrive before the sidebar creates a speaking row.
        if(speaking.contains(it.key())&&elapsed.elapsed()-activity.value(it.key(),-1000)<160)
            person["amplitude"]=it->amplitude;
        all<<person;
        if(it->channel==here)people<<person;
    }
    const auto title=config.value("profiles/"+endpoint+"/title").toString();
    const auto net=link.stats();
    return {{"focus",focus},{"monitoring",monitoring},{"offlineBadge",unread.value(-2)},
            {"offlineDM",std::any_of(chat.cbegin(),chat.cend(),[](auto &m){return m.toMap().value("peer").toInt()==-2;})},{"destination",destination()},{"beside",besidePeer},{"besideTarget",besideTarget()},{"channelTarget",channelTarget()},{"moving",pendingChannel>=0},{"canListen",serverVersion>=0x010400||!listeners.isEmpty()},
            {"listenCount",me.listening.size()},{"listeners",listeners.value(current())},{"unread",badge},{"channelBadge",unread.value(-1)},{"html",html},{"trial",bool(trial)},
            {"tcpOnly",!settings.value("udp",true).toBool()||config.value("profiles/"+endpoint+"/tcp").toBool()},
            {"online",online()&&!dataOnly},{"connected",online()},{"syncOnly",dataOnly},
            {"demo",previewing},{"title",title.isEmpty()?host:title},{"all",all},{"passwordNeeded",passwordNeeded},{"identityRejected",identityRejected},{"exhausted",exhausted},{"retrying",retry.isActive()},{"busy",bool(socket)||retry.isActive()},{"host",host},{"port",port},{"nick",nick},
            {"guard",guard},{"confirmedChannel",confirmedChannel},{"canReturnChannel",canReturnChannel()},
            {"udp",net.active},{"rtt",net.active?net.ping:tunnelPing.ms},{"jitter",jitterMs(net)},
            {"gain",settings.value("gain",100)},{"volume",settings.value("volume",100)},{"peer",peerId},{"session",session},
            {"recipient",peerId==-2?"离线私信 · 只读":peerId<0?"频道 · "+channels.value(current()):"私信 · "+users.value(peerId).name},
            {"pending",pending},{"notice",notice},{"mic",mic},{"deaf",deaf},{"blocked",blocked()},
            {"channel",current()},{"members",people},{"channels",rooms},{"room",channels.value(current())}};
}
void Voice::preview(){
    if(socket||online()||retry.isActive())return;
    previewing=true;session=1;host="M&C 演示";nick="我";mic=true;html=true;
    channels[0]="大厅";users[1].name=nick;users[2].name="小林";users[3].name="阿哲";speaking.insert(2);
    serverVersion=0x010500;
    for(auto &u:users)u.serial=++nextSerial;
    emit changed();
}
void Voice::speakerReference(QByteArray pcm){
    if(mic&&online()&&!deaf&&audioThread.isRunning())
        QMetaObject::invokeMethod(&sound,[this,pcm]{sound.renderSystem(pcm);},Qt::QueuedConnection);
}
void Voice::retryPassword(QString password){
    if(!passwordNeeded||socket||online())return;
    failures=0;fromRetry=false;restoreMic=false;
    dial(host,port,nick,password);
}
void Voice::retryNow(){
    if(exhausted&&!socket&&!online()){
        failures=0;exhausted=false;restoreMic=false;
    }else if(!retry.isActive())return;
    retry.start(0);emit changed();
}
void Voice::enter(const QString &server,int p,const QString &name,const QString &password){
    dataOnly=false;
    joint.clear();target=-1;targetName.clear();failures=0;fromRetry=false;restoreMic=false;
    dialAddress(server,p,name,password);
}
void Voice::dialAddress(const QString &server,int p,const QString &name,const QString &password){
    if(server.trimmed().startsWith("mumble://",Qt::CaseInsensitive)){
        QUrl url(server.trimmed(),QUrl::StrictMode);
        if(!url.isValid()||url.host().isEmpty()||!url.password().isEmpty()||url.hasQuery()||url.hasFragment()){
            notice="请使用不含密码和参数的 mumble:// 频道链接";emit changed();return;
        }
        dial(url.host(),url.port(64738),name,password);
        if(socket)invitePath=url.path(QUrl::FullyEncoded);
    }else dial(server,p,name,password);
}
void Voice::enterSync(const QString &server,int p,const QString &name,const QString &password,
                      QString profile,bool remember,QVariantMap channel){
    if(online()||socket||retry.isActive())return;
    dataOnly=true;
    joint.clear();target=-1;targetName.clear();failures=0;fromRetry=false;restoreMic=false;
    // A channel link is a manual destination, never authority to use a
    // stored password, access token or a different saved channel.
    if(server.trimmed().startsWith("mumble://",Qt::CaseInsensitive))profile.clear();
    if(!profile.isEmpty()&&!matchesProfile(profile,server.trimmed(),p,name.trimmed())){
        stop("服务器资料已变更，请重新选择");return;
    }
    dialAddress(server,p,name,password);
    if(!socket)return;
    credentialChoice(profile,remember);
    if(socket->property("savedProfile").toBool()){
        socket->setProperty("skipPassword",!remember);
        if(channel.value("id",-1).toInt()>=0)socket->setProperty("syncChannel",channel);
    }
}
void Voice::dial(QString server,int p,QString name,QString password){
    stop({});
    if(!fromRetry){retryGuard=false;confirmedChannel.clear();}
    host=server.trimmed();port=p;nick=name.trimmed().left(64);
    if(host.isEmpty()||nick.isEmpty()||p<1||p>65535){stop("请填写地址、端口和昵称");return;}
#ifdef Q_OS_WIN
    if(QSslSocket::activeBackend()!="openssl"||!QSslSocket::supportsSsl()){
        stop("缺少 OpenSSL 连接组件，请重新解压完整安装包");return;
    }
#endif
    if(!dataOnly&&!sound.codecReady()){stop("Opus 不可用，请检查语音模块");return;}
    expected=config.value("pin/"+QString::fromLatin1(QCryptographicHash::hash((host.toLower()+":"+QString::number(p)).toUtf8(),QCryptographicHash::Sha256).toHex())).toString();
    endpoint=profileKey(host,port);
    pass=password;protectedPass=vault(password.toUtf8());
    auto *s=new QSslSocket(this);socket=s;
    if(!identity(s)){stop("语音身份无法解密，请恢复身份备份");return;}
    s->setReadBufferSize(4*1024*1024);
    s->setProtocol(QSsl::TlsV1_2OrLater);
    // Mumble also supports self-signed server certificates. No authentication data
    // or commands are sent until the certificate has been explicitly pinned.
    s->setPeerVerifyMode(QSslSocket::QueryPeer);
    connect(s,&QSslSocket::encrypted,this,[this,s]{
        if(s!=socket)return;
        auto cert=s->peerCertificate();
        if(cert.isNull() || cert.expiryDate()<QDateTime::currentDateTimeUtc()){stop("证书缺失或过期");return;}
        auto digest=QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex(':').toUpper());
        if(!expected.isEmpty()&&expected!=digest){stop("服务器证书已更换，连接已中止。请重新核实服务器。");return;}
        if(expected.isEmpty()){pending=digest;notice="请与管理员核对证书指纹";emit changed();}
        else authorize();
    });
    // Voice falls back to this TLS stream when UDP is blocked. Small frames
    // must not wait for Nagle and delayed ACKs.
    connect(s,&QSslSocket::connected,this,[s]{s->setSocketOption(QAbstractSocket::LowDelayOption,1);});
    connect(s,&QSslSocket::readyRead,this,&Voice::read);
    connect(s,&QSslSocket::errorOccurred,this,[this,s](auto){if(s==socket)lost(s->errorString());});
    connect(s,&QSslSocket::disconnected,this,[this,s]{if(s==socket)lost("服务器已断开");});
    notice="连接中…";heardAt=elapsed.elapsed();clock.start(250);
    s->connectToHostEncrypted(host,port);emit changed();
}
void Voice::trust(const QString &fingerprint){
    if(!socket||!socket->isEncrypted()||pending.isEmpty()||pending!=fingerprint)return;
    if(socket->peerCertificate().expiryDate()<QDateTime::currentDateTimeUtc()){
        stop("证书已过期，请重新连接并核对证书");return;
    }
    expected=pending;pending.clear();
    config.setValue("pin/"+QString::fromLatin1(QCryptographicHash::hash((host.toLower()+":"+QString::number(port)).toUtf8(),QCryptographicHash::Sha256).toHex()),expected);
    authorize();
}
bool Voice::matchesProfile(const QString &id,const QString &address,int p,const QString &name) const{
    const auto k="profiles/"+id+"/";
    return !id.isEmpty()&&id==profileKey(address,p)&&config.value(k+"server").toString().compare(address,Qt::CaseInsensitive)==0&&
           config.value(k+"port",64738).toInt()==p&&config.value(k+"name").toString()==name;
}
void Voice::credentialChoice(QString id,bool remember){
    if(!socket||authenticated)return;
    socket->setProperty("savedProfile",matchesProfile(id,host,port,nick));
    socket->setProperty("rememberPassword",remember&&!pass.isEmpty());
}
QString Voice::credentialKey(int channel){
    if(!socket||expected.isEmpty()||!socket->isEncrypted()||socket->localCertificate().isNull()||
       expected!=QString::fromLatin1(socket->peerCertificate().digest(QCryptographicHash::Sha256).toHex(':').toUpper()))return {};
    return credentialPath(endpoint,nick,expected,socket->localCertificate(),channel,channel<0?QString():channelPath(channel));
}
QString Voice::credentialPath(QString endpoint,QString nick,QString pin,const QSslCertificate &identity,int channel,QString path){
    auto scope=QJsonArray{endpoint,nick,pin,QString::fromLatin1(identity.digest(QCryptographicHash::Sha256).toHex())};
    if(channel>=0){scope.append(channel);scope.append(path);}
    return "profiles/"+endpoint+(channel<0?"/password/":"/channelToken/")+QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(scope).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
}
void Voice::authorize(){
    authenticated=true;heardAt=elapsed.elapsed();
    send(0,num(1,0x010400)+str(2,"CineSync")+str(3,QSysInfo::kernelType()=="darwin"?"macOS":"Windows"));
    QByteArray access;
    if(socket&&socket->property("savedProfile").toBool()&&!expected.isEmpty()){
        const auto prefix="profiles/"+endpoint+"/";
        const auto savedKey=credentialKey();
        const bool usePassword=!socket->property("skipPassword").toBool();
        if(usePassword&&pass.isEmpty()&&!savedKey.isEmpty()&&config.contains(savedKey)){
            protectedPass=config.value(savedKey).toByteArray();
            pass=QString::fromUtf8(vault(protectedPass,true));
        }
        if(usePassword&&pass.isEmpty()&&config.value(prefix+"mumbleNick").toString()==nick){
            protectedPass=config.value(prefix+"mumblePassword").toByteArray();
            pass=QString::fromUtf8(vault(protectedPass,true));
        }
        const auto key=socket->peerCertificate().publicKey().toDer();
        if(!key.isEmpty()&&config.contains(prefix+"mumbleTokens")){
            // Mumble's lookup key only. TLS trust still requires the SHA-256 certificate pin.
            const auto digest=QCryptographicHash::hash(key,QCryptographicHash::Sha1).toHex();
            auto saved=QJsonDocument::fromJson(vault(config.value(prefix+"mumbleTokens").toByteArray(),true)).object();
            auto tokens=saved.value(QString::fromLatin1(digest)).toArray();
            for(const auto &value:tokens)access+=str(3,value.toString());
        }
    }
    send(2,str(1,nick)+(pass.isEmpty()?QByteArray():str(2,pass))+access+num(5,1));
    pass.clear();notice="验证中…";emit changed();read();
}
void Voice::rememberVoiceChannel(){
    // leave() or the next connection may already have reset dataOnly.
    if(!audioSession)return;
    audioSession=false;
    const auto key="profiles/"+endpoint+"/";
    if(online()&&!previewing&&!dataOnly&&!guard&&config.contains(key+"server")&&channels.contains(current())){
        config.setValue(key+"lastChannel",channels.value(current()));
        emit profilesChanged();
    }
}
void Voice::stop(const QString &s){
    confirmedId=-1;confirmedPath.clear();
    pendingToken.clear();pendingPath.clear();
    rememberVoiceChannel();
    link.setGate(VoiceLink::closed);link.setRoute({});
    if(cacheTimer.isActive()){cacheTimer.stop();cacheChannels();}
    serverVersion=maxBandwidth=maxUsers=0;pendingChannel=-1;permissions.clear();metadata.clear();
    monitoring=false;stoppedListening.clear();utterance.clear();
    release.clear();welcome.clear();suggested.clear();qualitySummary.clear();audioJitter=-1;invitePath.clear();resetFocus();
    readAloud({});
    if(attenuation.state()!=QProcess::NotRunning){attenuation.closeWriteChannel();attenuation.waitForFinished(1300);}
    if(trial)testInput(false);
    duckPreview.stop();duckUntil=0;unread.clear();samples.clear();upLate=0;lastNetwork=-2000;
    link.setGate(VoiceLink::closed);link.reset(false);tunnelPing={};tunnelCount=upGood=upLost=0;
    exhausted=identityRejected=passwordNeeded=false;retry.stop();clock.stop();++ticket;++generation;
    level=0;emit meter();peerId=besidePeer=-1;besideVisible=false;guard=false;html=false;imageBytes=131072;messageBytes=5000;
    if(socket){auto old=socket.data();socket.clear();old->disconnect(this);old->abort();old->deleteLater();}
    if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,&VoiceAudio::close,Qt::BlockingQueuedConnection);
    previewing=false;activity.clear();speaking.clear();parents.clear();talking=hearing=-3000;
    notice=s;users.clear();channels.clear();sortedChannels.clear();chat.clear();channelActivity.clear();restoredChats.clear();pass.clear();pending.clear();buffer.clear();
    session=-1;authenticated=mic=deaf=false;
    publishSync();
    emit changed();emit textChanged();
}
void Voice::lost(QString why){
    const bool dropped=!dataOnly&&(online()||fromRetry);
    bool again=dropped&&settings.value("reconnect",true).toBool()&&failures<6;
    if(online()){retryGuard=guard;restoreMic=mic&&!deaf&&!guard&&!voiceTarget;}
    stop(why);
    if(again){
        int ms=qMin(30000,1000<<++failures);
        retry.start(ms);notice=QString("语音连接中断，%1 秒后重试（%2/6）").arg(ms/1000).arg(failures);emit changed();
    }else if(dropped){
        exhausted=true;restoreMic=false;
        notice=failures>=6?"语音重连未成功，请检查网络后重试":"语音连接已断开";
        emit changed();
    }
}
void Voice::leave(){protectedPass.clear();restoreMic=false;fromRetry=false;dataOnly=false;stop("已断开");}
void Voice::send(int type,const QByteArray &data){
    if(!socket||!authenticated||!socket->isEncrypted())return;
    if(type==1&&socket->bytesToWrite()>32000)return;
    QByteArray b(6,0);qToBigEndian(quint16(type),b.data());qToBigEndian(quint32(data.size()),b.data()+2);
    socket->write(b+data);
}
void Voice::sampleNetwork(){
    auto now=elapsed.elapsed();
    if(now-lastNetwork<1000)return;
    lastNetwork=now;updateNetwork();
    const auto net=link.stats();
    if(!samples.isEmpty()){
        const auto prior=samples.last().toMap();
        if(net.active!=prior["udp"].toBool())emit event(net.active?"语音改用 UDP":"语音改用 TLS");
        if(upLost>prior["upLost"].toULongLong()||net.lost>prior["downLost"].toULongLong()+net.late)
            emit event("检测到语音丢包，请在网络诊断查看上下行统计");
    }
    samples.append(QVariantMap{{"audioJitter",elapsed.elapsed()-audioJitterAt<=2200?audioJitter:-1},{"time",now},{"udp",net.active},{"jitter",jitterMs(net)},{"tcpMs",tunnelPing.ms},{"udpMs",net.ping},
        {"upLate",upLate},{"downLate",net.late},{"sent",net.sent},{"received",tunnelCount+net.received},{"upGood",upGood},{"upLost",upLost},
        {"downGood",net.good},{"downLost",net.lost>net.late?net.lost-net.late:0},
        {"switches",net.switches}});
    while(!samples.isEmpty()&&now-samples.first().toMap()["time"].toLongLong()>60000)samples.removeFirst();
}
void Voice::updateNetwork(){
    if(!audioThread.isRunning()||dataOnly)return;
    auto recent=samples.value(qMax(0,int(samples.size())-12)).toMap();
    auto good=qMax<qint64>(0,qint64(upGood)-recent["upGood"].toLongLong());
    auto lost=qMax<qint64>(0,qint64(upLost)-recent["upLost"].toLongLong());
    int loss=(good+lost>=10)?int(100.*lost/(good+lost)):0;
    QMetaObject::invokeMethod(&sound,[this,limit=maxBandwidth,loss,tcp=!link.stats().active]{sound.network(limit,loss,tcp);},Qt::QueuedConnection);
}
QString Voice::summary()const{
    const auto first=samples.value(0).toMap(),last=samples.value(samples.size()-1).toMap();
    auto count=[&](QString key){return qMax<qint64>(0,last.value(key).toLongLong()-first.value(key).toLongLong());};
    auto line=[&](QString prefix){
        auto lost=count(prefix+"Lost"),total=lost+count(prefix+"Good");
        return QString("%1（%2 包，迟到 %3）").arg(total?QString::number(100.*lost/total,'f',1)+"%":"—").arg(total).arg(count(prefix+"Late"));
    };
    auto ms=[](int t){return t<0?QString("—"):QString::number(t)+" ms";};
    const auto net=link.stats();
    return QString("M&C v" CINESYNC_VERSION " · 语音诊断 · %1\n线路 %2 · TCP %3 · UDP %4\n最近 60 秒 · 上行丢包 %5 · 下行丢包 %6\n累计发送 UDP %7 / TCP %8 · 接收 UDP %9 / TCP %10 · 切换 %11 次\n%12")
        .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm"),net.active?"UDP":"TCP",ms(tunnelPing.ms),ms(net.ping),line("up"),line("down"))
        .arg(net.sentUdp).arg(net.sent-net.sentUdp).arg(net.received).arg(tunnelCount).arg(net.switches).arg(net.history.mid(0,20).join("\n"))+"\n"+qualitySummary+"\n当前线路往返抖动 "+ms(jitterMs(net))+" · 语音包抖动 "+ms(elapsed.elapsed()-audioJitterAt<=2200?audioJitter:-1);
}
void Voice::read(){
    if(!authenticated||!socket)return;
    buffer+=socket->readAll();
    while(buffer.size()>=6){
        int type=qFromBigEndian<quint16>(buffer.constData());
        auto size=qFromBigEndian<quint32>(buffer.constData()+2);
        if(size>2*1024*1024){stop("服务器消息过大");return;}
        if(buffer.size()<6+size)return;
        auto data=buffer.mid(6,size);buffer.remove(0,6+size);heardAt=elapsed.elapsed();
        if(type==1)++tunnelCount;
        dispatch(type,data);
    }
}
void Voice::startAudio(){
    audioSession=true;
    if(!audioThread.isRunning()){sound.moveToThread(&audioThread);audioThread.start(QThread::TimeCriticalPriority);}
    QMetaObject::invokeMethod(&sound,&VoiceAudio::start,Qt::QueuedConnection);
    refreshVolumes();updateNetwork();
}
void Voice::setAudioEnabled(bool enabled){
    if(!online()||previewing||enabled!=dataOnly)return;
    if(enabled){
        if(!sound.codecReady()){notice="Opus 不可用，已保留同步连接";emit changed();return;}
        dataOnly=false;deaf=false;mic=false;restoreMic=false;
        startAudio();
        if(socket&&settings.value("udp",true).toBool()&&!config.value("profiles/"+endpoint+"/tcp").toBool()){
            link.resume(socket->peerAddress(),socket->peerPort());
            send(15,{});
        }
        loadChat(-1);addActivity(current(),session,"enter","加入频道");emit textChanged();
        notice="已加入语音，当前闭麦";
    }else{
        rememberVoiceChannel();
        switchMic(false);stopMonitor();readAloud({});resetFocus();restoreMic=false;deaf=true;dataOnly=true;
        channelActivity.clear();emit feedChanged();
        ++ticket;link.setGate(VoiceLink::closed);
        link.reset(true);tunnelPing={};tunnelCount=upGood=upLost=0;
        activity.clear();speaking.clear();
        if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,&VoiceAudio::close,Qt::BlockingQueuedConnection);
        duckPreview.stop();duckUntil=0;duck();
        notice="仅同步，语音已关闭";
    }
    selfUpdate();
}
void Voice::selfUpdate(){
    if(online())send(9,num(1,session)+num(9,!mic)+num(10,deaf));
    emit changed();
}
// What somebody asks for themselves is remembered for the next time. What the program does
// on its own, a change of channel or of the device, is not.
void Voice::setMic(bool on){
    const bool before=mic;
    switchMic(on);
    if(mic!=before&&!previewing)config.setValue("lastMic",mic);
}
void Voice::switchMic(bool on){
    if(dataOnly||!online()||mic==on||(on&&(guard||blocked()||pendingChannel>=0)))return;
    const bool previousMic=mic;
    if(previewing){mic=on;localActivity(previousMic,deaf);emit changed();return;}
#ifdef Q_OS_MACOS
    if(on&&!simulated){
        QMicrophonePermission permission;
        const auto state=qApp->checkPermission(permission);
        if(state==Qt::PermissionStatus::Undetermined){
            qApp->requestPermission(permission,this,[this,now=generation,stamp=ticket,room=current(),recipient=focus](const QPermission &granted){
                if(now!=generation||stamp!=ticket||room!=current()||recipient!=focus||guard)return;
                if(granted.status()==Qt::PermissionStatus::Granted)setMic(true);
                else{notice="未授权麦克风，已保持闭麦";emit changed();}
            });
            return;
        }
        if(state!=Qt::PermissionStatus::Granted){
            notice="请在系统设置的隐私与安全性中允许 M&C 访问麦克风";emit changed();return;
        }
    }
#endif
    if(on)readAloud({});
    ++ticket;bool ok=false;
    // Open the gate before the encoder starts so the first frames get through.
    link.setTarget(voiceTarget);
    link.setGate(on&&!blocked()?ticket:VoiceLink::closed);
    QMetaObject::invokeMethod(&sound,[&]{ok=sound.microphone(on,ticket);},Qt::BlockingQueuedConnection);
    if(!on){level=0;emit meter();link.post({},true,voiceTarget);}
    mic=on&&ok;
    localActivity(previousMic,deaf);
    if(!mic)link.setGate(VoiceLink::closed);notice=ok?QString():"所选麦克风不可用，已保持闭麦";selfUpdate();
}
void Voice::setDeaf(bool on){
    if(!online()||dataOnly)return;
    const bool previousDeaf=deaf;
    if(on){setMic(false);stopMonitor();readAloud({});activity.clear();utterance.clear();hearing=-3000;}
    if(previewing){deaf=on;localActivity(mic,previousDeaf);emit changed();return;}
    deaf=on;localActivity(mic,previousDeaf);publishRoute();QMetaObject::invokeMethod(&sound,[this,on]{sound.silence(on);},Qt::QueuedConnection);
    selfUpdate();
}
void Voice::changeChannel(int id){
    if(guard)return;
    requestChannel(id);
}
void Voice::requestChannel(int id){
    QString token;
    if(socket&&socket->property("savedProfile").toBool()){
        const auto key=credentialKey(id);
        if(!key.isEmpty()&&config.contains(key))token=QString::fromUtf8(vault(config.value(key).toByteArray(),true));
    }
    changeChannelWithToken(id,token);
}
void Voice::changeChannelWithToken(int id,QString token){
    if(!online()||!channels.contains(id)||id==current())return;
    if(pendingChannel>=0)return;
    pendingToken.clear();
    if(!guard)restoreMic=mic&&voiceTarget==0;
    ++ticket;
    switchMic(false);resetFocus();target=id;pendingChannel=id;targetName=channels.value(id);pendingPath=channelPath(id);guard=true;
    pluginBus.unconfirmedMove=true;
    send(9,num(1,session)+num(5,id)+(token.isEmpty()?QByteArray():str(20,token)));
    notice="正在切换频道，已闭麦";emit changed();
    QTimer::singleShot(7000,this,[this,id,g=generation,request=++moveRequest]{
        if(g==generation&&request==moveRequest&&pendingChannel==id){
            pendingToken.clear();pendingChannel=-1;restoreMic=false;notice="未收到切换确认，请核对当前频道";emit changed();
        }
    });
}
void Voice::sendTestAudio(){if(simulated&&online()&&mic)link.post(VoiceAudio::testTone(),false,voiceTarget);}
void Voice::publishRoute(){
    auto next=std::make_shared<VoiceRoute>();
    next->me={online()&&!dataOnly&&!deaf,session,voiceTarget,current()};
    next->quiet=stoppedListening;
    next->quiet.subtract(metadata.value(current()).links);
    next->users.reserve(users.size());
    for(auto it=users.cbegin();it!=users.cend();++it)next->users.insert(it.key(),{it->channel,it->serial,!it->muted&&it->percent!=0});
    link.setRoute(std::move(next));
    link.setTarget(voiceTarget);
    link.setGate(mic&&!guard&&!blocked()?ticket:VoiceLink::closed);
}
QString Voice::targetOf(int peer)const{return QString("%1/%2/%3/%4/%5").arg(generation).arg(peer<0?current():-1).arg(peer).arg(users.value(peer).serial).arg(peer<0?channelEpoch:0);}
QString Voice::destination()const{return targetOf(peerId);}
QVariantList Voice::messagesOf(int peer)const{
    QVariantList out;
    for(auto &v:chat)if(v.toMap()["peer"].toInt()==peer)out<<v;
    return out;
}
QVariantList Voice::messages()const{return messagesOf(peerId);}
QVariantList Voice::besideMessages()const{return besidePeer<0?QVariantList{}:messagesOf(besidePeer);}
QString Voice::besideTarget()const{return besidePeer<0?QString{}:targetOf(besidePeer);}
void Voice::openBeside(int id){
    if(id<0||!users.contains(id)||id==session)id=-1;
    if(besidePeer==id)return;
    besidePeer=id;besideVisible=false;
    if(id>=0)loadChat(id);
    emit textChanged();emit changed();
}
void Voice::readingBeside(bool active){
    besideVisible=active&&besidePeer>=0;
    if(besideVisible&&unread.remove(besidePeer))emit changed();
}
bool Voice::submitBeside(QString text,QString line,QString excerpt){
    if(besidePeer<0)return false;
    if(line.isEmpty())return submitTo(besidePeer,text);
    if(text.trimmed().isEmpty()||excerpt.isEmpty()||!ChatLog::has(besideMessages(),line))return false;
    replyLine=line;replyExcerpt=excerpt.simplified().left(140);
    const bool ok=submitTo(besidePeer,"↪ "+replyExcerpt+"\n"+text.trimmed());
    replyLine.clear();replyExcerpt.clear();
    return ok;
}
QString Voice::channelTarget()const{return QString("channel/%1/%2/%3").arg(generation).arg(current()).arg(channelEpoch);}
QVariantList Voice::channelMessages()const{
    return messagesOf(-1);
}
void Voice::readingChannel(bool active){
    channelVisible=active;
    if(active&&unread.remove(-1))emit changed();
}
void Voice::privateChat(int id){
    if(id!=-1&&id!=-2&&(!users.contains(id)||id==session))return;
    peerId=id;loadChat(id);if(chatVisible)unread.remove(id);
    emit textChanged();emit changed();
}
void Voice::reading(bool visible){
    chatVisible=visible;
    if(chatVisible&&unread.remove(peerId))emit changed();
}
#include "voice_chat.inc"
void Voice::post(const QString &name,const QString &text,int peer,QString image,bool mine,QString line,QString actor,QString reference,QString quote){
    loadChat(peer);
    const bool shared=ChatLog::valid(line);
    if(shared&&ChatLog::has(chat,line))return;
    QVariantMap row{{"lineId",shared?line:ChatLog::token()},{"shared",shared},{"mine",mine},{"name",name},
        {"actor",mine?chatActor(session):actor},{"body",text.left(4096)},{"peer",peer},{"image",image},
        {"reference",reference},{"quote",quote.left(140)}};
    if(!saveChat)row["sessionOnly"]=true;
    ChatLog::stamp(row);chat<<row;
    ChatLog::store(chatPath(peer),row);
    int bytes=0;for(auto &r:chat)bytes+=r.toMap()["image"].toString().size();
    while(chat.size()>250||bytes>13000000){bytes-=chat.first().toMap()["image"].toString().size();chat.removeFirst();}
    if(!mine&&(!chatVisible||peer!=peerId)&&!(peer==-1&&channelVisible)&&!(besideVisible&&peer==besidePeer)){
        unread[peer]=qMin(999,unread.value(peer)+1);
        emit changed();
        if(peer>=0)emit privateArrived(peer,row);
    }
    emit textChanged();
}
bool Voice::submit(QString text,bool channelOnly){return submitTo(channelOnly?-1:peerId,text);}
bool Voice::submitTo(int recipient,QString text){
    if(dataOnly||recipient==-2)return false;
    text=text.trimmed();
    if(text.isEmpty()||!online()||(recipient>=0&&!users.contains(recipient)))return false;
    if(guard&&recipient<0){notice="频道已变化，请先确认频道";emit changed();return false;}
    if(text.size()>1000||(html?text.toHtmlEscaped().replace("\n","<br/>"):text).toUtf8().size()>messageBytes){
        notice="消息超过服务器限制";emit changed();return false;
    }
    deliver(text,{},recipient);return true;
}
void Voice::say(const QString &text){submit(text);}
void Voice::sendImage(QString image,bool channelOnly){transmitText({},image,channelOnly);}
void Voice::transmitText(QString msg,QString image,bool channelOnly){deliver(msg,image,channelOnly?-1:peerId);}
void Voice::deliver(QString msg,QString image,int recipient){
    if(dataOnly||recipient==-2)return;
    if(!online()||(msg.isEmpty()&&image.isEmpty())||(recipient>=0&&!users.contains(recipient)))return;
    if(guard&&recipient<0){notice="频道已变化，请先确认频道";emit changed();return;}
    auto raw=image.isEmpty()?(html?msg.toHtmlEscaped().replace("\n","<br/>"):msg):"<img src=\"data:image/jpeg;base64,"+image+"\" />";
    if(raw.toUtf8().size()>(image.isEmpty()?messageBytes:imageLimit())){notice="消息超过服务器限制";emit changed();return;}
    QString line;
    if(image.isEmpty()&&html){
        auto id=ChatLog::token();
        const auto tagged="<!--cs1:"+id+":"+replyLine+"-->"+raw;
        if(tagged.toUtf8().size()<=messageBytes){line=id;raw=tagged;}
    }
    send(11,(recipient>=0?num(2,recipient):num(3,current()))+str(5,raw));
    const bool reply=!replyExcerpt.isEmpty()&&msg.startsWith("↪ ");
    post(nick,reply?msg.section('\n',1):msg,recipient,image,true,line,{},replyLine,replyExcerpt);
}
void Voice::silentFrame(int id,quint64 serial){
    const auto user=users.constFind(id);
    if(online()&&!dataOnly&&!deaf&&user!=users.cend()&&user->serial==serial&&user->muted)
        emit mutedActivity(id);
}
void Voice::dispatch(int type,const QByteArray &data){
    if(dataOnly&&(type==1||type==11))return;
    if(type==1){
        // Voice tunnelled over TLS. UDP voice takes the same decision on the link thread.
        mumble::Heard heard;
        if(!mumble::hear(data,{online()&&!deaf,session,voiceTarget,current()},
            [this](int id,mumble::Speaker &u){
                auto it=users.constFind(id);
                if(it==users.cend())return false;
                u={it->channel,it->serial,!it->muted&&it->percent!=0};return true;
            },
            [this](int channel){return stoppedListening.contains(channel)&&!metadata.value(current()).links.contains(channel);},
            [this](int id,quint64 serial){silentFrame(id,serial);},heard))return;
        if(heard.directed)users[int(heard.from)].directed=elapsed.elapsed();
        QMetaObject::invokeMethod(&sound,[this,heard]{sound.packet(heard.from,heard.seq,heard.payload,heard.end,heard.serial);},Qt::QueuedConnection);return;
    }
    if(type<0||type>26||type==2)return;
    Packet p;if(!p.parse(data))return;
    int id=int(p.n.value(1));
    switch(type){
        case 10:case 13:case 18:
            if(online()&&!dataOnly)emit administrativeReply(type,data);
            return;
        case 0:
            serverVersion=int(p.n.value(1));release=p.text(2).left(100);break;
        case 20:
            if(p.n.value(3))permissions.clear();
            if(p.n.contains(2))permissions[id]=p.n[2];
            break;
        case 22:
            if(users.contains(id))users[id].stats=QString("在线 %1 秒 · UDP %2 包 · TCP %3 包 · 带宽 %4 B/s")
                .arg(p.n[16]).arg(p.n[6]).arg(p.n[7]).arg(p.n[15]);
            break;
        case 25:
            suggested=(p.n.value(2)?QString("空间音效  "):QString())+(p.n.value(3)?QString("按键说话"):QString());
            break;
        case 3:
            tunnelPing.record(int(elapsed.elapsed()-p.n.value(1)/1000));upLate=p.n.value(3);upGood=p.n.value(2);upLost=p.n.value(4);emit changed();return;
        case 15:
            if(dataOnly){
                // Hold the negotiated session in memory, without starting UDP.
                // Never reset the send nonce when toggling audio on the same TLS session.
                link.store(p.t.value(1),p.t.value(2),p.t.value(3));
                return;
            }
            if(!settings.value("udp",true).toBool()||config.value("profiles/"+endpoint+"/tcp").toBool())return;
            // An empty CryptSetup asks for our encrypt nonce (VoiceLink::nonce replies).
            if(p.t.isEmpty())link.requestNonce();
            else link.setup(socket->peerAddress(),socket->peerPort(),p.t.value(1),p.t.value(2),p.t.value(3));
            return;
        case mumble::pluginDataType:{
            // PluginDataTransmission: murmur fills senderSession itself, so it cannot be spoofed.
            const int from=p.n.contains(1)?int(p.n.value(1)):-1;
            if(p.t.value(4)=="CineSync.Chat.1"){receiveReaction(from,p.t.value(3));return;}
            if(online()&&from!=session&&users.contains(from)&&users.value(from).channel==current()&&p.t.value(4)==MumbleBus::dataId())
                pluginBus.deliver(from,p.t.value(3));
            return;
        }
        case 24:
            html=p.n.value(3,html);
            if(p.n.contains(1)){maxBandwidth=int(p.n[1]);updateNetwork();}
            if(p.t.contains(2))welcome=p.text(2).left(2048);
            maxUsers=int(p.n.value(6,maxUsers));
            if(p.n.contains(5))imageBytes=int(qMin<quint64>(524000,p.n[5]?p.n[5]:524000));
            if(p.n.contains(4))messageBytes=int(qMin<quint64>(12000,p.n[4]?p.n[4]:12000));
            break;
        case 4:
            protectedPass.clear();
            if(id==3||id==4){
                stop(id==3?"该昵称已注册，客户端证书或用户密码不匹配。请恢复原身份或输入用户密码。":"服务器密码错误，请重新输入");
                identityRejected=id==3;passwordNeeded=true;emit changed();
            }else stop("服务器拒绝连接 · "+p.text(2).left(120));
            return;
        case 5:{
            if(!p.n.contains(1)||online())return;
            if(p.n.contains(2))maxBandwidth=int(p.n[2]);
            if(p.t.contains(3))welcome=p.text(3).left(2048);
            if(p.n.contains(4))permissions[0]=p.n[4];
            if(socket&&socket->property("rememberPassword").toBool()){
                const auto k=credentialKey();
                if(!k.isEmpty()&&!protectedPass.isEmpty()){config.setValue(k,protectedPass);config.sync();}
                if(k.isEmpty()||protectedPass.isEmpty()||config.status()!=QSettings::NoError)
                    emit event("服务器密码未能保存，请检查本机凭据和配置目录");
            }
            session=id;notice.clear();emit event(dataOnly?"Mumble 同步连接成功":fromRetry?"语音已重新连接":"语音认证成功");
            config.setValue("server",host);config.setValue("port",port);config.setValue("name",nick);
            if(dataOnly){mic=false;deaf=true;restoreMic=false;}
            else startAudio();
            failures=0;
            cacheChannels();
            if(!dataOnly){loadChat(-1);addActivity(current(),session,"enter","加入频道");emit textChanged();}
            if(!dataOnly)send(20,num(1,current()));
            config.setValue("profiles/"+endpoint+"/server",host);config.setValue("profiles/"+endpoint+"/port",port);config.setValue("profiles/"+endpoint+"/name",nick);
            // Seconds, only to sort the saved servers by their last use.
            config.setValue("profiles/"+endpoint+(dataOnly?"/syncUsedAt":"/usedAt"),QDateTime::currentSecsSinceEpoch());emit profilesChanged();
            if(!fromRetry&&!dataOnly){
                auto policy=settings.value("startup",2).toInt();
                restoreMic=policy==1||(policy==2&&config.value("lastMic",false).toBool());
            }
            const bool verifyAgain=fromRetry&&(retryGuard||target!=current()||(!targetName.isEmpty()&&channels.value(current())!=targetName));
            fromRetry=false;
            if(verifyAgain){
                guard=true;restoreMic=false;notice="重新连接后的频道尚未确认，保持闭麦";
                selfUpdate();publishSync();return;
            }
            if(!invitePath.isEmpty()){
                target=-1;restoreMic=false;
                for(int room:channels.keys())if(channelPath(room)==invitePath){target=room;break;}
                invitePath.clear();
                if(target<0){guard=true;notice="链接中的频道不存在，请确认当前频道";selfUpdate();publishSync();return;}
            }
            // ServerSync follows the live channel roster. Never join the default
            // room when the requested channel no longer has the same identity.
            const auto channel=socket?socket->property("syncChannel").toMap():QVariantMap{};
            if(dataOnly&&!channel.isEmpty()){
                target=channel.value("id",-1).toInt();
                targetName=channel.value("name").toString();
                const auto path=channel.value("path").toString();
                if(!channels.contains(target)||channels.value(target)!=targetName||
                   (!path.isEmpty()&&channelPath(target)!=path)||metadata.value(target).temporary){
                    guard=true;notice="所选频道已变化或不存在，请重新选择频道";
                    selfUpdate();publishSync();return;
                }
            }
            if(target<0)target=current();
            arrival();selfUpdate();publishSync();return;
        }
        case 6:channelActivity.removeIf([id](const QVariant &v){return v.toMap()["channel"].toInt()==id;});
            if(online()&&current()==id)emit feedChanged();
            if(online()&&!previewing&&!endpoint.isEmpty())
                config.remove("hiddenChannels/"+endpoint+"/"+QString::number(id));
            channels.remove(id);sortedChannels.clear();parents.remove(id);metadata.remove(id);permissions.remove(id);
            if(confirmedId==id)confirmedId=-1;
            for(auto &u:users){u.listening.remove(id);u.factors.remove(id);}
            for(auto &c:metadata)c.links.remove(id);
            stoppedListening.remove(id);
            if(whisperChannel==id){switchMic(false);resetFocus();}
            if(online()){cacheTimer.start();refreshVolumes();}
            if(online()&&(id==target||id==current())){
                ++ticket;++channelEpoch;pendingChannel=-1;pendingToken.clear();guard=true;restoreMic=false;
                switchMic(false);notice="原频道已删除，请确认当前频道";
            }break;
        case 7:channelUpdate(id,p);break;
        case 8:if(whisperPeer==id){switchMic(false);resetFocus();notice="密语对象已离开，已闭麦";}
            if(id==session){stop("已离开服务器 "+p.text(3));return;}
            if(users.contains(id))addActivity(users.value(id).channel,id,"leave","离开频道");
            users.remove(id);utterance.remove(id);activity.remove(id);unread.remove(id);
            if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,[this,id]{sound.forgetUser(id);},Qt::QueuedConnection);
            if(id==peerId)privateChat(-1);
            if(id==besidePeer)openBeside(-1);
            restoredChats.remove(id);
            chat.removeIf([id](auto v){return v.toMap()["peer"].toInt()==id;});break;
        case 9:{
            if(!p.n.contains(1)||users.size()>16384)return;
            const bool existed=online()&&!dataOnly&&users.contains(id);
            const User before=existed?users.value(id):User{};
            userUpdate(id,p);
            auto &u=users[id];
            if(p.n.contains(5)&&u.channel!=int(p.n[5])){
                if(id==session){
                    // Invalidate delayed unmute, draft and permission callbacks even
                    // when the microphone was already off or the user is moved back.
                    ++ticket;++channelEpoch;guard=true;pluginBus.unconfirmedMove=true;
                    switchMic(false);resetFocus();unread.remove(-1);
                    addActivity(u.channel,session,"leave","离开频道");
                    chat.removeIf([](auto v){return v.toMap()["peer"].toInt()==-1;});restoredChats.remove(-1);
                }
                u.channel=int(p.n[5]);if(online()&&id!=session)userConfig(id);
                if(online()&&id==session&&!dataOnly)privateChat(-1);
                if(id==session){
                    refreshVolumes();
                    if(!dataOnly)send(20,num(1,current()));
                    // Keep the pending ID until arrival() commits the scoped token.
                    if(pendingChannel!=u.channel||u.channel!=target||
                       channels.value(target)!=targetName||pendingPath!=channelPath(target)){
                        pendingChannel=-1;pendingToken.clear();guard=true;restoreMic=false;
                        notice="频道已变化，请先确认当前频道";
                        if(!dataOnly&&confirmedId>=0&&confirmedId!=current()&&channels.contains(confirmedId)){
                            permissions.remove(confirmedId);
                            send(20,num(1,confirmedId));
                        }
                    }else arrival();
                }
            }
            u.mute=p.n.value(6,u.mute);u.deaf=p.n.value(7,u.deaf);u.suppressed=p.n.value(8,u.suppressed);
            u.selfMute=p.n.value(9,u.selfMute);u.selfDeaf=p.n.value(10,u.selfDeaf);
            if(id==session&&blocked()){restoreMic=false;switchMic(false);}
            memberActivity(id,before,existed);
            break;
        }
        case 11:if(online()&&data.size()<=524800)receiveText(id,p);return;
        case 12:denied(p);break;
    }
    if(type>=6&&type<=9)publishSync();
    if(online())emit changed();
}
void Voice::publishSync(){
    pluginBus.unconfirmedMove=guard;
    if(!online()||previewing){pluginBus.historyScope.clear();pluginBus.update(-1,-1,{},{});return;}
    QMap<int,QString> peers;
    const int here=current();
    for(auto it=users.cbegin();it!=users.cend();++it)if(it.key()!=session&&it->channel==here)peers[it.key()]=it->name;
    const auto actor=chatActor(session);
    pluginBus.historyScope=actor.isEmpty()?QString():ChatLog::digest({"mumble",host.toLower(),QString::number(port),
        expected,actor,QString::number(here),channelPath(here)});
    pluginBus.update(session,here,users.value(session).name.isEmpty()?nick:users.value(session).name,peers,host+" / "+channels.value(here));
}
