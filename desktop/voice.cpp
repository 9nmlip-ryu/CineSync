#ifdef __APPLE__
#include <QCoreApplication>
#include <QPermission>
#endif
#include "voice.h"
#include <QSysInfo>
#include <QCryptographicHash>
#include <QTextDocumentFragment>
#include <QtEndian>
#include <QSslCertificate>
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
QByteArray vint(quint64 n){
    QByteArray b(8,0);
    qToBigEndian(n,b.data());
    for(int i=1;i<=4;++i) if(n<(quint64(1)<<(7*i))){
        auto v=b.right(i);v[0]=char(uchar(v[0])|(256-(256>>(i-1))));return v;
    }
    return n<=0xffffffffu?QByteArray(1,char(240))+b.right(4):QByteArray(1,char(244))+b;
}
bool take(const QByteArray &b,int &i,quint64 &n){
    if(i>=b.size())return false;
    uchar c=b[i++];
    int more=c<128?0:c<192?1:c<224?2:c<240?3:c<244?4:c<248?8:-1;
    if(more<0||i+more>b.size())return false;
    n=more<4?c&(127>>more):0;
    while(more--)n=(n<<8)|uchar(b[i++]);
    return true;
}
}
Voice::Voice(const QString &path,bool simulation):sound(simulation),config(path,QSettings::IniFormat),simulated(simulation) {
    elapsed.start();loadSettings();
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
    connect(&udp,&Datagram::voice,this,[this](QByteArray data){dispatch(1,data);});
    connect(&udp,&Datagram::changed,this,&Voice::changed);
    // Room sync over Mumble: plugin data only goes to sessions in our channel.
    connect(&pluginBus,&MumbleBus::outgoing,this,[this](QList<int> to,QByteArray data){
        QList<quint32> receivers;
        for(int s:to)if(s!=session&&users.contains(s)&&users.value(s).channel==current())receivers<<quint32(s);
        if(!online()||previewing||receivers.isEmpty())return;
        send(mumble::pluginDataType,mumble::pluginData(receivers,MumbleBus::dataId(),data));
    });
    host=config.value("server").toString();port=config.value("port",64738).toInt();nick=config.value("name","观众").toString();
    connect(&sound,&VoiceAudio::encoded,this,[this](const QByteArray &b,quint64 stamp){
        if(mic&&stamp==ticket&&!blocked()){talking=elapsed.elapsed();transmit(b);}
    },Qt::QueuedConnection);
    connect(&sound,&VoiceAudio::warning,this,[this](const QString &s){
        if(online()){setMic(false);notice=s;emit changed();}
    },Qt::QueuedConnection);
    connect(&clock,&QTimer::timeout,this,[this]{
        auto now=elapsed.elapsed();
        if(!dataOnly){udp.tick(mic);duck();if(online())sampleNetwork();}
        QSet<int> active;
        for(auto i=activity.cbegin();i!=activity.cend();++i)if(now-i.value()<380)active.insert(i.key());
        if(mic&&now-talking<380)active.insert(session);
        if(active!=speaking){speaking=active;emit changed();}
        if(now-heardAt>22000 && pending.isEmpty()){lost("连接超时");return;}
        if(authenticated && now-pingAt>=2000){pingAt=now;send(3,num(1,now*1000)+num(2,udp.cipher.good)+num(3,udp.cipher.late)+num(4,udp.cipher.lost)+num(6,udp.udpCount)+num(7,udp.tcpCount));}
    });
}
Voice::~Voice(){
    stop({});
    if(audioThread.isRunning()){
        auto target=thread();
        QMetaObject::invokeMethod(&sound,[this,target]{sound.moveToThread(target);},Qt::BlockingQueuedConnection);
        audioThread.quit();audioThread.wait();
    }
}
int Voice::current()const{return users.value(session).channel;}
bool Voice::blocked()const{
    auto u=users.value(session);
    return dataOnly||!online()||deaf||u.deaf||u.mute||u.suppressed;
}
QVariantMap Voice::info()const{
    QVariantList people,rooms,all;
    int badge=0;for(int count:unread)badge+=count;
    for(auto it=channels.cbegin();it!=channels.cend();++it)
        rooms<<QVariantMap{{"id",it.key()},{"name",it.value()},{"parent",parents.value(it.key(),-1)}};
    for(auto it=users.cbegin();it!=users.cend();++it){
        QVariantMap person{{"id",it.key()},{"badge",unread.value(it.key())},{"name",it->name},{"mute",it->selfMute||it->mute||it->suppressed},
            {"channel",it->channel},{"talking",speaking.contains(it.key())},{"deaf",it->deaf||it->selfDeaf}};
        all<<person;
        if(it->channel==current())people<<person;
    }
    const auto title=config.value("profiles/"+endpoint+"/title").toString();
    return {{"unread",badge},{"channelBadge",unread.value(-1)},{"html",html},{"trial",bool(trial)},
            {"tcpOnly",!settings.value("udp",true).toBool()||config.value("profiles/"+endpoint+"/tcp").toBool()},
            {"online",online()&&!dataOnly},{"connected",online()},{"syncOnly",dataOnly},
            {"demo",previewing},{"title",title.isEmpty()?host:title},{"all",all},{"passwordNeeded",passwordNeeded},{"identityRejected",identityRejected},{"retrying",retry.isActive()},{"busy",bool(socket)||retry.isActive()},{"host",host},{"port",port},{"nick",nick},
            {"guard",guard},{"udp",udp.active},{"rtt",udp.active?udp.udpPing:udp.tcpPing},
            {"gain",settings.value("gain",100)},{"volume",settings.value("volume",100)},{"peer",peerId},{"session",session},
            {"recipient",peerId<0?"频道 · "+channels.value(current()):"私信 · "+users.value(peerId).name},
            {"pending",pending},{"notice",notice},{"mic",mic},{"deaf",deaf},{"blocked",blocked()},
            {"channel",current()},{"members",people},{"channels",rooms},{"room",channels.value(current())}};
}
void Voice::preview(){
    if(socket||online()||retry.isActive())return;
    previewing=true;session=1;host="CineSync 演示";nick="我";mic=true;html=true;
    channels[0]="大厅";users[1].name=nick;users[2].name="小林";users[3].name="阿哲";speaking.insert(2);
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
    if(!retry.isActive())return;
    retry.start(0);
}
void Voice::enter(const QString &server,int p,const QString &name,const QString &password){
    dataOnly=false;
    joint.clear();target=-1;targetName.clear();failures=0;fromRetry=false;restoreMic=false;
    dial(server,p,name,password);
}
void Voice::enterSync(const QString &server,int p,const QString &name,const QString &password){
    if(online()||socket||retry.isActive())return;
    dataOnly=true;
    joint.clear();target=-1;targetName.clear();failures=0;fromRetry=false;restoreMic=false;
    dial(server,p,name,password);
}
void Voice::dial(QString server,int p,QString name,QString password){
    stop({});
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
    connect(s,&QSslSocket::readyRead,this,&Voice::read);
    connect(s,&QSslSocket::errorOccurred,this,[this,s](auto){if(s==socket)lost(s->errorString());});
    connect(s,&QSslSocket::disconnected,this,[this,s]{if(s==socket)lost("服务器已断开");});
    notice="连接中…";heardAt=elapsed.elapsed();clock.start(250);
    s->connectToHostEncrypted(host,port);emit changed();
}
void Voice::trust(const QString &fingerprint){
    if(!socket||!socket->isEncrypted()||pending.isEmpty()||pending!=fingerprint)return;
    expected=pending;pending.clear();
    config.setValue("pin/"+QString::fromLatin1(QCryptographicHash::hash((host.toLower()+":"+QString::number(port)).toUtf8(),QCryptographicHash::Sha256).toHex()),expected);
    authorize();
}
void Voice::authorize(){
    authenticated=true;heardAt=elapsed.elapsed();
    send(0,num(1,0x010400)+str(2,"CineSync")+str(3,QSysInfo::kernelType()=="darwin"?"macOS":"Windows"));
    send(2,str(1,nick)+(pass.isEmpty()?QByteArray():str(2,pass))+num(5,1));
    pass.clear();notice="验证中…";emit changed();read();
}
void Voice::stop(const QString &s){
    if(attenuation.state()!=QProcess::NotRunning){attenuation.closeWriteChannel();attenuation.waitForFinished(1300);}
    if(trial)testInput(false);
    duckPreview.stop();duckUntil=0;unread.clear();samples.clear();sent=sentUdp=upLate=0;lastNetwork=-2000;
    identityRejected=passwordNeeded=false;retry.stop();udp.reset();clock.stop();++ticket;++generation;
    level=0;emit meter();peerId=-1;guard=false;html=false;imageBytes=131072;messageBytes=5000;
    if(socket){auto old=socket.data();socket.clear();old->disconnect(this);old->abort();old->deleteLater();}
    if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,&VoiceAudio::close,Qt::BlockingQueuedConnection);
    previewing=false;activity.clear();speaking.clear();parents.clear();talking=hearing=-3000;
    notice=s;users.clear();channels.clear();chat.clear();pass.clear();pending.clear();buffer.clear();
    session=-1;sequence=0;authenticated=mic=deaf=false;
    publishSync();
    emit changed();emit textChanged();
}
void Voice::lost(QString why){
    bool again=!dataOnly&&(online()||fromRetry)&&settings.value("reconnect",true).toBool()&&failures<6;
    if(online())restoreMic=mic&&!deaf&&!guard;
    stop(why);
    if(again){
        int ms=qMin(30000,1000<<++failures);
        retry.start(ms);notice=QString("语音连接中断，%1 秒后重试（%2/6）").arg(ms/1000).arg(failures);emit changed();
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
    lastNetwork=now;
    if(!samples.isEmpty()){
        const auto prior=samples.last().toMap();
        if(udp.active!=prior["udp"].toBool())emit event(udp.active?"语音改用 UDP":"语音改用 TLS");
        if(udp.upLost>prior["upLost"].toULongLong()||udp.cipher.lost>prior["downLost"].toULongLong()+udp.cipher.late)
            emit event("检测到语音丢包，请在网络诊断查看上下行统计");
    }
    samples.append(QVariantMap{{"time",now},{"udp",udp.active},{"tcpMs",udp.tcpPing},{"udpMs",udp.udpPing},
        {"upLate",upLate},{"downLate",udp.cipher.late},{"sent",sent},{"received",udp.tcpCount+udp.udpCount},{"upGood",udp.upGood},{"upLost",udp.upLost},
        {"downGood",udp.cipher.good},{"downLost",udp.cipher.lost>udp.cipher.late?udp.cipher.lost-udp.cipher.late:0},
        {"switches",udp.switches}});
    while(!samples.isEmpty()&&now-samples.first().toMap()["time"].toLongLong()>60000)samples.removeFirst();
}
QString Voice::summary()const{
    const auto first=samples.value(0).toMap(),last=samples.value(samples.size()-1).toMap();
    auto count=[&](QString key){return qMax<qint64>(0,last.value(key).toLongLong()-first.value(key).toLongLong());};
    auto line=[&](QString prefix){
        auto lost=count(prefix+"Lost"),total=lost+count(prefix+"Good");
        return QString("%1（%2 包，迟到 %3）").arg(total?QString::number(100.*lost/total,'f',1)+"%":"—").arg(total).arg(count(prefix+"Late"));
    };
    auto ms=[](int t){return t<0?QString("—"):QString::number(t)+" ms";};
    return QString("CineSync v1.0.0 · 语音诊断 · %1\n线路 %2 · TCP %3 · UDP %4\n最近 60 秒 · 上行丢包 %5 · 下行丢包 %6\n累计发送 UDP %7 / TCP %8 · 接收 UDP %9 / TCP %10 · 切换 %11 次\n%12")
        .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm"),udp.active?"UDP":"TCP",ms(udp.tcpPing),ms(udp.udpPing),line("up"),line("down"))
        .arg(sentUdp).arg(sent-sentUdp).arg(udp.udpCount).arg(udp.tcpCount).arg(udp.switches).arg(networkEvents().mid(0,20).join("\n"));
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
        if(type==1)++udp.tcpCount;
        dispatch(type,data);
    }
}
void Voice::startAudio(){
    if(!audioThread.isRunning()){sound.moveToThread(&audioThread);audioThread.start();}
    QMetaObject::invokeMethod(&sound,&VoiceAudio::start,Qt::QueuedConnection);
    for(auto it=users.cbegin();it!=users.cend();++it)userConfig(it.key());
}
void Voice::setAudioEnabled(bool enabled){
    if(!online()||previewing||enabled!=dataOnly)return;
    if(enabled){
        if(!sound.codecReady()){notice="Opus 不可用，已保留同步连接";emit changed();return;}
        dataOnly=false;deaf=false;mic=false;restoreMic=false;
        startAudio();
        if(socket&&settings.value("udp",true).toBool()&&!config.value("profiles/"+endpoint+"/tcp").toBool()){
            if(udp.cipher.key.size()==16)
                udp.setup(socket->peerAddress(),socket->peerPort(),udp.cipher.key,udp.cipher.tx,udp.cipher.rx);
            send(15,{});
        }
        notice="已加入语音，当前闭麦";
    }else{
        setMic(false);restoreMic=false;deaf=true;dataOnly=true;
        ++ticket;
        auto sessionCipher=udp.cipher;
        udp.reset();udp.cipher=std::move(sessionCipher);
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
void Voice::setMic(bool on){
    if(dataOnly||!online()||mic==on||(on&&blocked()))return;
    if(previewing){mic=on;emit changed();return;}
#ifdef Q_OS_MACOS
    if(on){
        QMicrophonePermission permission;
        const auto state=qApp->checkPermission(permission);
        if(state==Qt::PermissionStatus::Undetermined){
            qApp->requestPermission(permission,this,[this,now=generation](const QPermission &granted){
                if(now!=generation)return;
                if(granted.status()==Qt::PermissionStatus::Granted)setMic(true);
                else{notice="未授权麦克风，已保持闭麦";emit changed();}
            });
            return;
        }
        if(state!=Qt::PermissionStatus::Granted){
            notice="请在系统设置的隐私与安全性中允许 CineSync 访问麦克风";emit changed();return;
        }
    }
#endif
    if(on&&guard){target=current();targetName=channels.value(target);guard=false;}
    ++ticket;bool ok=false;
    QMetaObject::invokeMethod(&sound,[&]{ok=sound.microphone(on,ticket);},Qt::BlockingQueuedConnection);
    if(!on){level=0;emit meter();transmit({},true);}
    mic=on&&ok;config.setValue("lastMic",mic);notice=ok?QString():"所选麦克风不可用，已保持闭麦";selfUpdate();
}
void Voice::setDeaf(bool on){
    if(!online()||dataOnly)return;
    if(on)setMic(false);
    if(previewing){deaf=on;emit changed();return;}
    deaf=on;QMetaObject::invokeMethod(&sound,[this,on]{sound.silence(on);},Qt::QueuedConnection);
    selfUpdate();
}
void Voice::changeChannel(int id){
    if(!online()||!channels.contains(id)||id==current())return;
    if(!guard)restoreMic=mic;setMic(false);target=id;targetName=channels.value(id);guard=true;
    send(9,num(1,session)+num(5,id));
}
void Voice::transmit(const QByteArray &payload,bool end){
    auto frame=QByteArray(1,char(128))+vint(sequence)+vint(payload.size()|(end?8192:0))+payload;
    if(!udp.deliver(frame))send(1,frame);else ++sentUdp;
    ++sent;
    sequence+=2;
}
void Voice::sendTestAudio(){if(simulated&&online()&&mic)transmit(VoiceAudio::testTone());}
QString Voice::destination()const{return QString("%1/%2/%3").arg(generation).arg(current()).arg(peerId);}
QVariantList Voice::messages()const{
    QVariantList out;
    for(auto &v:chat)if(v.toMap()["peer"].toInt()==peerId)out<<v;
    return out;
}
void Voice::privateChat(int id){
    if(id!=-1&&(!users.contains(id)||id==session))return;
    peerId=id;if(chatVisible)unread.remove(id);
    emit textChanged();emit changed();
}
void Voice::reading(bool visible){
    chatVisible=visible;
    if(chatVisible&&unread.remove(peerId))emit changed();
}
void Voice::post(const QString &name,const QString &text,int peer,QString image,bool mine){
    chat<<QVariantMap{{"stamp",QTime::currentTime().toString("HH:mm")},{"mine",mine},{"name",name},{"body",text.left(4096)},{"peer",peer},{"image",image}};
    int bytes=0;for(auto &r:chat)bytes+=r.toMap()["image"].toString().size();
    while(chat.size()>250||bytes>13000000){bytes-=chat.first().toMap()["image"].toString().size();chat.removeFirst();}
    if(!mine&&(!chatVisible||peer!=peerId)){
        unread[peer]=qMin(999,unread.value(peer)+1);
        emit changed();
    }
    emit textChanged();
}
bool Voice::submit(QString text){
    if(dataOnly)return false;
    text=text.trimmed();
    if(text.isEmpty()||!online()||(peerId>=0&&!users.contains(peerId)))return false;
    if(guard&&peerId<0){notice="频道已变化，请先确认频道";emit changed();return false;}
    if(text.size()>1000||(html?text.toHtmlEscaped():text).toUtf8().size()>messageBytes){
        notice="消息超过服务器限制";emit changed();return false;
    }
    transmitText(text);return true;
}
void Voice::say(const QString &text){submit(text);}
void Voice::sendImage(QString image){transmitText({},image);}
void Voice::transmitText(QString msg,QString image){
    if(dataOnly)return;
    if(!online()||(msg.isEmpty()&&image.isEmpty())||(peerId>=0&&!users.contains(peerId)))return;
    if(guard&&peerId<0){notice="频道已变化，请先确认频道";emit changed();return;}
    auto raw=image.isEmpty()?(html?msg.toHtmlEscaped():msg):"<img src=\"data:image/jpeg;base64,"+image+"\" />";
    if(raw.toUtf8().size()>(image.isEmpty()?messageBytes:imageLimit())){notice="消息超过服务器限制";emit changed();return;}
    send(11,(peerId>=0?num(2,peerId):num(3,current()))+str(5,raw));post(nick,msg,peerId,image,true);
}
void Voice::dispatch(int type,const QByteArray &data){
    if(dataOnly&&(type==1||type==11))return;
    if(type==1){
        if(!online()||deaf||data.isEmpty()||(uchar(data[0])>>5)!=4)return;
        quint64 from,seq,size;int i=1;
        if(!take(data,i,from)||!take(data,i,seq)||!take(data,i,size))return;
        size&=8191;
        if(!size||size>1275||i+size>quint64(data.size())||!users.contains(int(from)))return;
        auto frame=data.mid(i,size);hearing=elapsed.elapsed();activity[int(from)]=hearing;
        QMetaObject::invokeMethod(&sound,[this,from,frame]{sound.receive(from,frame);},Qt::QueuedConnection);return;
    }
    if(type==10||type<3||(type>12&&type!=15&&type!=24&&type!=mumble::pluginDataType))return;
    Packet p;if(!p.parse(data))return;
    int id=int(p.n.value(1));
    switch(type){
        case 3:
            udp.tcpPing=int(elapsed.elapsed()-p.n.value(1)/1000);upLate=p.n.value(3);udp.upGood=p.n.value(2);udp.upLost=p.n.value(4);emit changed();return;
        case 15:
            if(dataOnly){
                // Hold the negotiated session in memory, without starting UDP.
                // Never reset the send nonce when toggling audio on the same TLS session.
                if(p.t[1].size()==16&&p.t[2].size()==16&&p.t[3].size()==16){
                    udp.cipher.key=p.t[1];udp.cipher.tx=p.t[2];udp.cipher.rx=p.t[3];
                }else if(p.t[1].isEmpty()&&p.t[3].size()==16)udp.cipher.rx=p.t[3];
                return;
            }
            if(!settings.value("udp",true).toBool()||config.value("profiles/"+endpoint+"/tcp").toBool())return;
            if(p.t.isEmpty()&&udp.cipher.tx.size()==16)send(15,varint(18)+varint(16)+udp.cipher.tx);
            else udp.setup(socket->peerAddress(),socket->peerPort(),p.t[1],p.t[2],p.t[3]);
            return;
        case mumble::pluginDataType:{
            // PluginDataTransmission: murmur fills senderSession itself, so it cannot be spoofed.
            const int from=p.n.contains(1)?int(p.n.value(1)):-1;
            if(online()&&from!=session&&users.contains(from)&&users.value(from).channel==current()&&p.t.value(4)==MumbleBus::dataId())
                pluginBus.deliver(from,p.t.value(3));
            return;
        }
        case 24:
            html=p.n.value(3,html);
            imageBytes=qBound(0,int(p.n.value(5,imageBytes)),524000);messageBytes=qBound(0,int(p.n.value(4,messageBytes)),12000);
            return;
        case 4:
            protectedPass.clear();
            if(id==3||id==4){
                stop(id==3?"该昵称已注册，客户端证书或用户密码不匹配。请恢复原身份或输入用户密码。":"服务器密码错误，请重新输入");
                identityRejected=id==3;passwordNeeded=true;emit changed();
            }else stop("服务器拒绝连接 · "+p.text(2).left(120));
            return;
        case 5:{
            if(!p.n.contains(1)||online())return;
            session=id;notice.clear();emit event(dataOnly?"Mumble 同步连接成功":fromRetry?"语音已重新连接":"语音认证成功");
            config.setValue("server",host);config.setValue("port",port);config.setValue("name",nick);
            if(dataOnly){mic=false;deaf=true;restoreMic=false;}
            else startAudio();
            failures=0;
            QVariantList cached;
            for(auto it=channels.cbegin();it!=channels.cend()&&cached.size()<256;++it)
                cached<<QVariantMap{{"id",it.key()},{"name",it.value()}};
            config.setValue("profiles/"+endpoint+"/channels",cached);
            config.setValue("profiles/"+endpoint+"/server",host);config.setValue("profiles/"+endpoint+"/port",port);config.setValue("profiles/"+endpoint+"/name",nick);emit profilesChanged();
            if(!fromRetry&&!dataOnly){
                auto policy=settings.value("startup",0).toInt();
                restoreMic=policy==1||(policy==2&&config.value("lastMic",false).toBool());
            }
            fromRetry=false;
            if(target<0)target=current();
            arrival();selfUpdate();publishSync();return;
        }
        case 6:channels.remove(id);parents.remove(id);if(id==target){guard=true;restoreMic=false;setMic(false);notice="原频道已删除，请确认当前频道";}break;
        case 7:
            if(p.t.contains(3)&&channels.size()<4096)channels[id]=p.text(3).left(100);
            if(p.n.contains(2)&&channels.contains(id))parents[id]=int(p.n.value(2));
            break;
        case 8:if(id==session){stop("已离开服务器 "+p.text(3));return;}users.remove(id);activity.remove(id);unread.remove(id);
            if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,[this,id]{sound.forgetUser(id);},Qt::QueuedConnection);
            if(id==peerId)privateChat(-1);
            chat.removeIf([id](auto v){return v.toMap()["peer"].toInt()==id;});break;
        case 9:{
            if(!p.n.contains(1)||users.size()>16384)return;
            auto &u=users[id];
            if(p.t.contains(15))u.hash=p.text(15).left(128);
            if(p.t.contains(3)){
                u.name=p.text(3).left(100);
                if(online())userConfig(id);
            }
            if(p.n.contains(5)&&u.channel!=int(p.n[5])){
                if(id==session){setMic(false);unread.remove(-1);chat.removeIf([](auto v){return v.toMap()["peer"].toInt()<0;});privateChat(-1);}
                u.channel=int(p.n[5]);
                if(id==session){if(u.channel!=target){guard=true;restoreMic=false;notice="频道已变，重新开麦即确认当前频道";}else arrival();}
            }
            u.mute=p.n.value(6,u.mute);u.deaf=p.n.value(7,u.deaf);u.suppressed=p.n.value(8,u.suppressed);
            u.selfMute=p.n.value(9,u.selfMute);u.selfDeaf=p.n.value(10,u.selfDeaf);
            if(id==session&&blocked()){restoreMic=false;setMic(false);}
            break;
        }
        case 11:{
            if(!online()||data.size()>524800)return;
            auto body=p.text(5);QString image;
            if(html&&body.contains("data:image/",Qt::CaseInsensitive)){
                static QRegularExpression src(R"(data:image/(?:png|jpe?g|bmp|gif|webp);base64,([A-Za-z0-9+/=]+))",QRegularExpression::CaseInsensitiveOption);
                auto m=src.match(body);
                if(m.hasMatch())image=checkedImage(m.captured(1));
                body=image.isEmpty()?"[图片不可用]":"";
            }
            if(html)body=QTextDocumentFragment::fromHtml(body.left(12000)).toPlainText();
            int peer=p.n.contains(2)&&!p.n.contains(3)&&users.contains(id)?id:-1;
            post(users.value(id).name,body,peer,image);return;
        }
        case 12:notice=p.text(4).left(200);break;
    }
    if(type>=6&&type<=9)publishSync();
    if(online())emit changed();
}
void Voice::publishSync(){
    if(!online()||previewing){pluginBus.update(-1,-1,{},{});return;}
    QMap<int,QString> peers;
    const int here=current();
    for(auto it=users.cbegin();it!=users.cend();++it)if(it.key()!=session&&it->channel==here)peers[it.key()]=it->name;
    pluginBus.update(session,here,users.value(session).name.isEmpty()?nick:users.value(session).name,peers,host+" / "+channels.value(here));
}
