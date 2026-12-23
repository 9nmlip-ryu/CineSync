QVariantList Voice::conversationFeed()const{
    auto words=messages();
    if(peerId!=-1||!online()||dataOnly||channelActivity.isEmpty())return words;
    // Anchor notices to the preceding real line. The fallback covers evicted lines.
    QHash<QString,int> index;
    for(int i=0;i<words.size();++i)index.insert(words[i].toMap()["lineId"].toString(),i);
    const auto channel=current();
    QVariantList out;
    int pos=0;
    for(const auto &entry:channelActivity){
        const auto row=entry.toMap();
        if(row["channel"].toInt()!=channel)continue;
        const auto after=row["after"].toString();
        int end=index.value(after,-1)+1;
        if(!end){
            end=pos;
            while(end<words.size()&&words[end].toMap()["sentAt"].toLongLong()<row["sentAt"].toLongLong())++end;
        }
        while(pos<end)out<<words[pos++];
        out<<entry;
    }
    while(pos<words.size())out<<words[pos++];
    return out;
}

void Voice::addActivity(int channel,int who,QString icon,QString action){
    if(!online()||dataOnly||channel!=current()||!users.contains(who))return;
    const auto &u=users.constFind(who).value();
    const auto name=who==session?QStringLiteral("你"):u.name.simplified();
    if(name.isEmpty())return;
    QVariantMap row{{"lineId","notice-"+ChatLog::token()},{"channel",channel},{"who",name},
                    {"icon",icon},{"action",action},{"system",true},{"serial",u.serial},{"userId",who}};
    ChatLog::stamp(row);
    for(auto it=chat.crbegin();it!=chat.crend();++it){
        const auto msg=it->toMap();
        if(msg["peer"].toInt()==-1){row["after"]=msg["lineId"];break;}
    }
    // Mumble can report one deafen click as self-mute followed by self-deaf.
    if(icon=="speakerOff"&&!channelActivity.isEmpty()){
        const auto last=channelActivity.last().toMap();
        const auto dt=row["sentAt"].toLongLong()-last["sentAt"].toLongLong();
        if(last["icon"]=="mute"&&last["action"]=="闭麦"&&last["channel"]==channel&&
           last["userId"]==who&&last["serial"]==row["serial"]&&last["after"]==row["after"]&&dt>=0&&dt<300){
            row["action"]="关闭扬声器并闭麦";
            row["lineId"]=last["lineId"];
            channelActivity.removeLast();
        }
    }
    channelActivity<<row;
    if(channelActivity.size()>512)channelActivity.removeFirst();
    emit feedChanged();
}

void Voice::localActivity(bool previousMic,bool previousDeaf){
    if(deaf!=previousDeaf)addActivity(current(),session,deaf?"speakerOff":"speaker",deaf?"关闭扬声器":"开启扬声器");
    else if(mic!=previousMic&&!blocked())addActivity(current(),session,mic?"mic":"mute",mic?"开麦":"闭麦");
}

void Voice::memberActivity(int who,const User &before,bool existed){
    if(!online()||dataOnly||!users.contains(who))return;
    const auto &now=users.constFind(who).value();
    if(!existed||before.channel!=now.channel||before.name.isEmpty()){
        if(existed&&before.channel!=now.channel&&who!=session)addActivity(before.channel,who,"leave","离开频道");
        addActivity(now.channel,who,"enter","加入频道");
        return;
    }
    if(now.channel!=current())return;
    // Local toggles are logged after success, never a second time on server echo.
    const bool own=who==session;
    const bool wasMuted=before.mute||before.suppressed||(!own&&before.selfMute);
    const bool muted=now.mute||now.suppressed||(!own&&now.selfMute);
    const bool wasDeaf=before.deaf||(!own&&before.selfDeaf);
    const bool isDeaf=now.deaf||(!own&&now.selfDeaf);
    if(wasDeaf!=isDeaf){
        QString action=isDeaf?"关闭扬声器":"开启扬声器";
        if(now.deaf!=before.deaf)action=now.deaf?"被服务器关闭收听":"恢复收听权限";
        else if(muted!=wasMuted)action+=muted?"并闭麦":"并开麦";
        addActivity(now.channel,who,isDeaf?"speakerOff":"speaker",action);
    }else if(muted!=wasMuted){
        QString action=muted?"闭麦":"开麦";
        if(now.mute!=before.mute||now.suppressed!=before.suppressed)
            action=muted?"被限制发言":"解除发言限制";
        addActivity(now.channel,who,muted?"mute":"mic",action);
    }
}

QString Voice::chatActor(int id)const{
    if(!users.contains(id))return {};
    auto u=users.value(id);
    if(!u.hash.isEmpty())return ChatLog::digest({"cert",u.hash});
    if(u.registration>=0)return ChatLog::digest({"registered",QString::number(u.registration)});
    if(id==session&&socket&&!socket->localCertificate().isNull())
        return ChatLog::digest({"cert",QString::fromLatin1(socket->localCertificate().digest(QCryptographicHash::Sha256).toHex())});
    return {};
}
QString Voice::chatPath(int peer)const{
    if(previewing||dataOnly||!online()||peer==-2||host.isEmpty())return {};
    auto me=chatActor(session);
    if(me.isEmpty())return {};
    auto target=peer<0?QString::number(current())+"/"+channelPath(current()):chatActor(peer);
    if(target.isEmpty())return {};
    return ChatLog::file(QFileInfo(config.fileName()).absolutePath(),
        {"voice",host.toLower(),QString::number(port),expected,me,peer<0?"channel":"private",target});
}
void Voice::loadChat(int peer){
    auto path=chatPath(peer);
    if(path.isEmpty()||restoredChats.value(peer)==path)return;
    if(restoredChats.contains(peer))chat.removeIf([&](auto v){return v.toMap()["peer"].toInt()==peer;});
    restoredChats[peer]=path;
    auto history=ChatLog::read(path,{},120);
    for(auto &entry:history){
        auto row=entry.toMap();row["peer"]=peer;
        if(!ChatLog::has(chat,row["lineId"].toString()))chat<<row;
    }
    while(chat.size()>250)chat.removeFirst();
}
QVariantList Voice::searchMessages(QString query)const{
    auto path=chatPath(peerId);
    if(query.trimmed().isEmpty()||path.isEmpty())return {};
    return ChatLog::read(path,query.trimmed());
}
bool Voice::replyTo(QString text,QString line,QString excerpt,bool channelOnly){
    if(text.trimmed().isEmpty()||excerpt.isEmpty()||!ChatLog::has(channelOnly?channelMessages():messages(),line))return false;
    replyLine=line;replyExcerpt=excerpt.simplified().left(140);
    const bool ok=submit("↪ "+replyExcerpt+"\n"+text.trimmed(),channelOnly);
    replyLine.clear();replyExcerpt.clear();
    return ok;
}
bool Voice::react(QString line,QString mark,bool add){
    if(!online()||dataOnly||peerId==-2||(peerId<0&&guard)||!ChatLog::has(messages(),line))return false;
    QList<quint32> to;
    for(auto it=users.cbegin();it!=users.cend();++it)
        if(it.key()!=session&&(peerId<0?it->channel==current():it.key()==peerId))to<<quint32(it.key());
    if(!ChatLog::react(chat,saveChat?chatPath(peerId):QString{},line,mark,"self",nick,true,add,peerId))return false;
    if(!to.isEmpty()){
        const QJsonObject data{{"line",line},{"mark",mark},{"add",add},{"channel",peerId<0?current():-1}};
        send(mumble::pluginDataType,mumble::pluginData(to,"CineSync.Chat.1",QJsonDocument(data).toJson(QJsonDocument::Compact)));
    }
    emit textChanged();return true;
}
void Voice::receiveReaction(int from,const QByteArray &payload){
    if(!online()||dataOnly||from==session||payload.size()>400||!users.contains(from)||users.value(from).ignored)return;
    auto data=QJsonDocument::fromJson(payload).object();
    const int channel=data["channel"].toInt(-2);
    if(channel!=-1&&(channel!=current()||users.value(from).channel!=channel))return;
    int peer=channel==-1?from:-1;
    auto key=chatActor(from);
    if(key.isEmpty())key=QString("connection-%1-%2").arg(generation).arg(users.value(from).serial);
    if(ChatLog::react(chat,saveChat?chatPath(peer):QString{},data["line"].toString(),data["mark"].toString(),
        key,users.value(from).name,false,data["add"].toBool(),peer))emit textChanged();
}
