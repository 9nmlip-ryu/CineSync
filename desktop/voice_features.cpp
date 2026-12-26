#include "voice.h"
#include "vault.h"
#include <QMessageBox>
#include "mumble_wire.h"
#include <QApplication>
#include <QClipboard>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextDocumentFragment>
#include <QRegularExpression>
#include <QUrl>
#include <bit>
#include <cmath>
using namespace mumble;
QString checkedImage(QString);
namespace {
QString plain(const QString &s){
    return QTextDocumentFragment::fromHtml(s.left(12000)).toPlainText().trimmed();
}
}
QString Voice::channelPath(int id)const{
    QStringList pieces;
    QSet<int> visited;
    while(id!=0){
        if(!channels.contains(id)||visited.contains(id)||visited.size()>=64)return {};
        visited.insert(id);
        pieces.prepend(QString::fromLatin1(QUrl::toPercentEncoding(channels.value(id))));
        id=parents.value(id,0);
    }
    return "/"+pieces.join("/");
}
void Voice::cacheChannels(){
    if(!online()||previewing||endpoint.isEmpty())return;
    // Use the complete tree. Child packets may arrive before their parent.
    const auto prefix="hiddenChannels/"+endpoint+"/";
    config.beginGroup(prefix);
    for(const auto &key:config.childKeys()){
        const int id=key.toInt();
        if(channels.contains(id)&&!metadata.value(id).temporary){
            const auto path=channelPath(id);
            if(!path.isEmpty()&&config.value(key).toString()==path){
                metadata[id].hidden=true;
                continue;
            }
            metadata[id].hidden=false;
        }
        config.remove(key);
    }
    config.endGroup();
    QVariantList list;
    for(auto i=channels.cbegin();i!=channels.cend()&&list.size()<512;++i)
        list<<QVariantMap{{"id",i.key()},{"name",i.value()},{"path",channelPath(i.key())},
                           {"temporary",metadata.value(i.key()).temporary}};
    config.setValue("profiles/"+endpoint+"/channels",list);
    emit profilesChanged();
}
void Voice::channelUpdate(int id,const Packet &p){
    if(id<0||!p.n.contains(1))return;
    sortedChannels.clear();
    if(p.t.contains(3)&&(channels.size()<4096||channels.contains(id)))channels[id]=p.text(3).left(100);
    if(!channels.contains(id))return;
    if(p.n.contains(2))parents[id]=int(p.n[2]);
    auto &c=metadata[id];
    c.order=int(p.n.value(9,c.order));c.temporary=p.n.value(8,c.temporary);
    c.capacity=int(p.n.value(11,c.capacity));c.allowed=p.n.value(13,c.allowed);
    c.restricted=p.n.value(12,c.restricted);
    if(p.t.contains(10)){c.hasDescription=!p.t[10].isEmpty();c.description.clear();}
    if(p.t.contains(5))c.description=plain(p.text(5)).left(2048);
    c.pinned=config.value("pinned/"+endpoint+"/"+QString::number(id))==channels[id];
    if(p.n.contains(4))c.links.clear();
    for(int k:{4,6,7})for(auto other:p.numbers.value(k)){
        if(other>INT_MAX||id==int(other))continue;
        if(k==7){c.links.remove(int(other));if(metadata.contains(other))metadata[other].links.remove(id);}
        else if(c.links.size()<4096){c.links.insert(int(other));if(metadata.contains(other))metadata[other].links.insert(id);}
    }
    if(online()&&(p.t.contains(3)||p.n.contains(2)))cacheTimer.start();
}
void Voice::userUpdate(int id,const Packet &p){
    auto &u=users[id];
    if(!u.serial)u.serial=++nextSerial;
    if(p.t.contains(3))u.name=p.text(3).left(100);
    if(p.t.contains(15))u.hash=p.text(15).left(128);
    if(p.n.contains(4))u.registration=int(p.n[4]);
    if(p.t.contains(16)){u.hasComment=!p.t[16].isEmpty();u.comment.clear();}
    if(p.t.contains(17)){u.hasAvatar=!p.t[17].isEmpty();u.avatar.clear();}
    if(p.t.contains(14))u.comment=plain(p.text(14)).left(1600);
    if(p.t.contains(11)&&p.t[11].size()<=524000)u.avatar=checkedImage(QString::fromLatin1(p.t[11].toBase64()));
    u.priority=p.n.value(18,u.priority);u.recording=p.n.value(19,u.recording);
    for(auto ch:p.numbers.value(21))if(ch<=INT_MAX&&u.listening.size()<4096)u.listening.insert(ch);
    for(auto ch:p.numbers.value(22))u.listening.remove(ch);
    for(const auto &raw:p.fields.value(23)){
        Packet v;
        if(!v.parse(raw)||!v.n.contains(1)||!v.fixed.contains(2)||v.n[1]>INT_MAX)continue;
        double factor=std::bit_cast<float>(v.fixed[2]);
        if(std::isfinite(factor)&&u.factors.size()<4096)u.factors[int(v.n[1])]=qBound(0.,factor,2.);
    }
    if(!online())return;
    if(id==session&&(p.n.contains(21)||p.n.contains(22)||p.t.contains(23))){
        for(auto ch:p.numbers.value(21))stoppedListening.remove(ch);
        for(auto ch:p.numbers.value(22)){
            stoppedListening.insert(ch);
            for(auto i=users.cbegin();i!=users.cend();++i)if(i->channel==int(ch)){
                int who=i.key();
                activity.remove(who);utterance.remove(who);speaking.remove(who);
                if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,[this,who]{sound.forgetUser(who);},Qt::QueuedConnection);
            }
            hearing=-3000;
        }
        refreshVolumes();
        if(p.n.contains(21)||p.n.contains(22))notice="已更新监听频道";
    }else if(p.t.contains(3)||p.t.contains(15)||p.n.contains(4)||p.n.contains(5)||p.n.contains(18))userConfig(id);
}
void Voice::denied(const Packet &p){
    static const QStringList reasons{"请求被拒绝","权限不足，请核对频道权限或访问令牌","不能对管理员执行此操作","频道名无效",
        "消息发送失败，超过服务器长度限制","服务器拒绝了操作","临时频道不支持此操作","需要客户端证书","昵称不可用",
        "频道人数已满","频道嵌套层数已达上限","频道数量已达上限","频道听众已满","你的监听频道数已达上限"};
    int type=int(p.n.value(5));
    notice=reasons.value(type,"服务器拒绝了操作");
    if(!p.text(4).isEmpty())notice+=" · "+plain(p.text(4)).left(200);
    if(pendingChannel>=0&&(type==9||type==0||type==1||type==7)
        &&(!p.n.contains(2)||int(p.n[2])==pendingChannel)&&(!p.n.contains(1)||(p.n[1]&6))){
        pendingToken.clear();pendingChannel=-1;restoreMic=false;target=current();targetName=channels.value(target);
        guard=true;notice+=" · 仍在原频道，已闭麦";
    }
    if(voiceTarget&&(p.n.value(1)&(8|256))){switchMic(false);resetFocus();}
    emit event(notice);
}
void Voice::receiveText(int id,const Packet &p){
    if(!p.t.contains(5)||users.value(id).ignored)return;
    const bool direct=(p.n.contains(2)||p.t.contains(2))&&!p.n.contains(3)&&!p.t.contains(3)&&!p.n.contains(4)&&!p.t.contains(4);
    // Late private messages have no safe reply target. Never route them to the channel.
    bool unknown=direct&&(!p.n.contains(1)||!users.contains(id)||id==session);
    int peer=unknown?-2:direct?id:-1;
    QString from=unknown?QString("已离线 · 无法确认身份"):users.contains(id)?users[id].name:QString("服务器");
    if(unknown){notice="收到离线私信，可在会话列表中只读查看";emit changed();}
    if(!direct){
        QStringList tags;
        for(int k:{3,4})for(auto room:p.numbers.value(k)){
            if(k==3&&int(room)==current())continue;
            tags<<(k==4?"广播 · ":"频道 · ")+channels.value(room,"#"+QString::number(room));
        }
        if(!tags.isEmpty())from="["+tags.mid(0,4).join("、")+"] "+from;
    }
    auto body=p.text(5);
    const auto actor=chatActor(id);
    if(!p.n.contains(1)&&hideWelcome()){
        const auto shown=plain(body).trimmed();
        static const QRegularExpression greeting(QStringLiteral("^(welcome\\b|欢迎(?:来到|加入|进入|使用|你|您))"),QRegularExpression::CaseInsensitiveOption);
        if((!welcome.isEmpty()&&shown==plain(welcome).trimmed())||greeting.match(shown).hasMatch())return;
    }
    QString line,reference,quote;
    if(html&&users.contains(id)){
        static const QRegularExpression marker("^<!--cs1:([a-f0-9]{32}):([a-f0-9]{32})?-->");
        auto m=marker.match(body);
        if(m.hasMatch()){
            line=m.captured(1);reference=m.captured(2);body.remove(0,m.capturedLength());
            if(body.startsWith("↪ ")&&body.contains("<br/>")){
                quote=plain(body.section("<br/>",0,0).mid(2)).left(140);
                body=body.section("<br/>",1);
            }
        }
    }
    if(!direct&&id!=session&&p.n.value(3,quint64(-1))==quint64(current())&&!p.n.contains(4)
        &&!body.contains("<img",Qt::CaseInsensitive)&&settings.value("speakText").toBool()&&!mic&&!deaf&&!simulated&&!previewing)
        readAloud((html?plain(body):body).left(160));
    if(!html){post(from,body,peer,{},false,{},actor);return;}
    static const QRegularExpression tag(R"(<img\b[^>]*>)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression src(R"(\bsrc\s*=\s*['"]?data:image/(?:png|jpe?g|bmp|gif|webp);base64,([A-Za-z0-9+/=]+))",QRegularExpression::CaseInsensitiveOption);
    qsizetype pos=0;
    int count=0;
    auto textPart=[&](QString s){auto t=plain(s);if(!t.isEmpty()){post(from,t,peer,{},false,line,actor,reference,quote);line.clear();}};
    auto matches=tag.globalMatch(body);
    while(matches.hasNext()){
        auto m=matches.next();textPart(body.mid(pos,m.capturedStart()-pos));
        if(++count>6){post(from,"[已省略其余图片]",peer);return;}
        const auto image=checkedImage(src.match(m.captured()).captured(1));
        post(from,image.isEmpty()?"[图片不可用]":"",peer,image);
        pos=m.capturedEnd();
    }
    textPart(body.mid(pos));
}
void Voice::stopMonitor(){
    monitoring=false;
    if(audioThread.isRunning())QMetaObject::invokeMethod(&sound,[this]{sound.sidetone(false);},Qt::QueuedConnection);
}
void Voice::resetFocus(){
    if(voiceTarget>0&&voiceTarget<31)send(19,num(1,voiceTarget));
    voiceTarget=0;whisperPeer=whisperChannel=-1;focus.clear();
}
void Voice::targetVoice(int peer,int room,QString group){
    if(!online()||dataOnly||guard)return;
    if(peer>=0&&(!users.contains(peer)||peer==session))return;
    if(room>=0&&!channels.contains(room))return;
    switchMic(false);stopMonitor();resetFocus();restoreMic=false;
    if(peer<0&&room<0){
        voiceTarget=31;focus="服务器回环 · 仅自己听见";
    }else{
        whisperPeer=peer;whisperChannel=room;voiceTarget=1;
        auto target=peer>=0?num(1,peer):num(2,room)+(group.isEmpty()?QByteArray():str(3,group.left(64)));
        focus=peer>=0?"密语 · "+users[peer].name:"喊话 · "+channels[room]+(group.isEmpty()?"":" / "+group);
        send(19,num(1,voiceTarget)+bytes(2,target));
    }
    notice="已切换目标，确认后手动开麦";emit changed();
}
// A Mumble screening may own only a data connection. Sharing the current
// channel must work there without turning on voice or exposing credentials.
bool Voice::copyChannelInvite(int id){
    if(!online()||!channels.contains(id)||host.isEmpty()||
       (dataOnly&&(guard||pendingChannel>=0||current()!=id)))return false;
    QUrl url;url.setScheme("mumble");url.setHost(host);url.setPort(port);
    const auto path=channelPath(id);
    if(path.isEmpty()||!url.isValid()||url.host().isEmpty())return false;
    QApplication::clipboard()->setText(url.toString(QUrl::FullyEncoded)+path);
    return true;
}
void Voice::action(QString op,int id,QString value){
    if(!online()||(dataOnly&&op!="confirm"))return;
    const bool room=channels.contains(id),member=users.contains(id);
    auto &self=users[session];
    if(op=="monitor"&&!deaf&&voiceTarget!=31&&!previewing){
        monitoring=!monitoring;
        QMetaObject::invokeMethod(&sound,[this,on=monitoring]{sound.sidetone(on);},Qt::QueuedConnection);
    }else if(op=="confirm"&&guard&&pendingChannel<0&&channels.contains(current())&&
             (value.isEmpty()||value==channelTarget())){
        ++ticket;
        target=current();targetName=channels.value(target);confirmedChannel=targetName;
        confirmedId=target;confirmedPath=channelPath(target);
        guard=restoreMic=retryGuard=false;joint.clear();pendingToken.clear();publishSync();
        notice="已确认当前频道，保持闭麦";
    }else if(op=="returnChannel"&&value==channelTarget()&&canReturnChannel()){
        restoreMic=false;requestChannel(confirmedId);return;
    }else if(op=="permissions"&&room){
        if(!permissions.contains(id))send(20,num(1,id));
        return;
    }else if(op=="hide"&&room){
        if(id==current()||self.listening.contains(id))return;
        auto &c=metadata[id];
        c.hidden=!c.hidden;
        if(!previewing&&!endpoint.isEmpty()&&!c.temporary){
            const auto key="hiddenChannels/"+endpoint+"/"+QString::number(id);
            const auto path=channelPath(id);
            if(c.hidden&&!path.isEmpty())config.setValue(key,path);else config.remove(key);
        }
    }else if(op=="pin"&&room){
        auto &c=metadata[id];c.pinned=!c.pinned;sortedChannels.clear();
        auto key="pinned/"+endpoint+"/"+QString::number(id);
        if(c.pinned)config.setValue(key,channels[id]);else config.remove(key);
    }else if(op=="link"&&room){
        if(!copyChannelInvite(id))return;
        notice="已复制频道链接";
    }else if(op=="listen"&&room){
        bool remove=self.listening.contains(id);
        if(!remove&&id==current())return;
        if(!remove&&serverVersion<0x010400&&self.listening.isEmpty())notice="服务器未确认支持监听";
        else{
            send(9,num(1,session)+num(remove?22:21,id));
            notice=remove?"正在停止监听，等待服务器确认":"正在申请监听，等待服务器确认";
        }
    }else if(op=="factor"&&room&&self.listening.contains(id)){
        bool ok=false;int percent=value.toInt(&ok);if(!ok)return;
        float v=qBound(0,percent,200)/100.f;
        if(serverVersion>=0x010500){
            QByteArray raw(4,0);qToLittleEndian(std::bit_cast<quint32>(v),raw.data());
            send(9,num(1,session)+bytes(23,num(1,id)+varint(21)+raw));
        }else{
            self.factors[id]=v;refreshVolumes();
        }
    }else if(op=="follow"&&member)changeChannel(users[id].channel);
    else if(op=="whisper"&&member)targetVoice(id,-1);
    else if(op=="shout"&&room)targetVoice(-1,id,value);
    else if(op=="loop")targetVoice(-1,-1);
    else if(op=="normal"){switchMic(false);resetFocus();notice="已恢复频道发言，当前闭麦";}
    else if((op=="mute"||op=="ignore"||op=="friend"||op=="note")&&member&&id!=session){
        const auto key=op+"/"+userKey(id);
        if(op=="note")config.setValue(key,value.trimmed().left(60));
        else config.setValue(key,!memberPreference(op,id).toBool());
        userConfig(id);
    }else if(op=="channel"&&room)detail(op,id);
    else if(op=="person"&&member)detail(op,id);
    else if(op=="server")detail(op,session);
    else if((op=="token"||op=="temporary")&&!guard){
        bool ok=false;auto g=generation;const auto origin=channelTarget();
        auto token=QInputDialog::getText(nullptr,"频道访问",op=="token"?"本次连接的访问令牌（留空清除）":"进入此频道的访问令牌",QLineEdit::Password,{},&ok);
        if(!ok||g!=generation||!online()||dataOnly||guard||origin!=channelTarget())return;
        if(op=="token")send(2,token.isEmpty()?QByteArray():str(3,token.left(256)));
        else if(room&&channels.contains(id)&&id!=current()&&pendingChannel<0){
            bool remember=false;
            if(!token.isEmpty()){
                QMessageBox choice(QMessageBox::Question,"频道访问","仅为此频道记住令牌？一次性令牌请选择否。",QMessageBox::Yes|QMessageBox::No);
                choice.setDefaultButton(QMessageBox::No);remember=choice.exec()==QMessageBox::Yes;
            }
            if(g!=generation||pendingChannel>=0||!online()||guard||origin!=channelTarget())return;
            changeChannelWithToken(id,token.left(256));
            if(remember&&pendingChannel==id)pendingToken=vault(token.left(256).toUtf8());
        }
    }else if((op=="text"||op=="broadcast")&&room&&!guard){
        auto raw=html?value.toHtmlEscaped().replace("\n","<br/>"):value;
        if(value.trimmed().isEmpty()||value.size()>1000||raw.toUtf8().size()>messageBytes){notice="内容为空或超过服务器限制";}
        else{
            send(11,num(op=="text"?3:4,id)+str(5,raw));
            post((op=="text"?"发送至 ":"广播至 ")+channels[id],value,-1,{},true);
        }
    }else return;
    emit changed();
}
