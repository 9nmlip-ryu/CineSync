void Room::startArchive(){
    if(chatRoot.isEmpty()||!chatFile.isEmpty())return;
    // Never infer a continuing room from a display name, invite or recycled code.
    // Only offer earlier sessions under the same local identity and service.
    QString scope;
    if(viaMumble)scope=bus?bus->historyScope:QString();
    else if(!nickname.isEmpty()){
        const auto service=originUrl.isEmpty()?activeAddress:QUrl(originUrl).host();
        if(!service.isEmpty())scope=ChatLog::digest({originUrl.isEmpty()?"direct":"cloud",nickname,
            service.toLower(),QString::number(originUrl.isEmpty()?port:QUrl(originUrl).port(-1))});
    }
    if(scope.size()!=64)scope=ChatLog::digest({ChatLog::token()});
    chatFile=ChatLog::file(chatRoot+"/screenings/"+scope,{"screening",ChatLog::token()});
}
QVariantList Room::chatArchives()const{
    QVariantList list;
    if(!online()||chatFile.isEmpty())return list;
    const auto dir=QFileInfo(chatFile).absoluteDir();
    for(const auto &f:dir.entryInfoList({"*.jsonl"},QDir::Files|QDir::NoSymLinks,QDir::Time)){
        if(f.absoluteFilePath()==chatFile||f.size()==0||f.baseName().size()!=64)continue;
        list<<QVariantMap{{"id",f.baseName()},{"label",f.lastModified().toString("yyyy-MM-dd HH:mm:ss")}};
    }
    return list;
}
QVariantList Room::searchArchive(QString id,QString query)const{
    if(!online()||chatFile.isEmpty()||query.trimmed().isEmpty()||id.size()!=64||
       !ChatLog::valid(id.left(32))||!ChatLog::valid(id.mid(32)))return {};
    const QFileInfo file(QFileInfo(chatFile).absoluteDir(),id+".jsonl");
    if(file.isSymLink()||!file.isFile())return {};
    return ChatLog::read(file.absoluteFilePath(),query.trimmed());
}
void Room::sendChat(const QString &text){sendLine(text);}
QVariantList Room::searchMessages(QString query)const{
    if(!online()||query.trimmed().isEmpty())return {};
    return ChatLog::read(chatFile,query.trimmed());
}
bool Room::sendLine(QString text,QString reference,QString quote,bool overlay){
    text=text.trimmed();
    if(text.isEmpty()||text.size()>500)return false;
    QJsonObject meta;
    if(!reference.isEmpty()){
        if(!ChatLog::has(chat,reference))return false;
        quote=quote.simplified().left(140);
        if(chatCapable){meta["ref"]=reference;meta["quote"]=quote;}
        else text="↪ "+quote+"\n"+text;
    }
    return sendEvent(text,meta,overlay);
}
bool Room::react(QString line,QString mark,bool add){
    if(!chatCapable||!ChatLog::emoji(mark)||!ChatLog::has(chat,line))return false;
    return sendEvent({},{{"op","reaction"},{"ref",line},{"emoji",mark},{"add",add}});
}
// Allow a short run of taps while keeping the sustained rate unchanged.
static bool allowEmoji(qint64 &next,qint64 now,int interval,int burst){
    if(next>now+interval*(burst-1))return false;
    next=qMax(next,now)+interval;
    return true;
}
bool Room::interact(QString mark){
    if(!interactionReady()||!ChatLog::emoji(mark)||!ready||!state.valid)return false;
    if(!allowEmoji(nextEmoji["local"],clock.elapsed(),280,4))return false;
    return sendEvent({},{{"op","emoji"},{"emoji",mark}});
}
int Room::messageBudget(QString text,QString reference,QString quote,bool overlay)const{
    if(!viaMumble)return 1000;
    QJsonObject meta;
    text=text.trimmed();
    if(!reference.isEmpty()){
        quote=quote.simplified().left(140);
        if(chatCapable){meta["ref"]=reference;meta["quote"]=quote;}
        else text="↪ "+quote+"\n"+text;
    }
    return 1000-int(QJsonDocument(chatPacket(text,meta,overlay)).toJson(QJsonDocument::Compact).size());
}
QJsonObject Room::chatPacket(const QString &text,QJsonObject meta,bool overlay)const{
    QJsonObject packet{{"t","chat"},{"text",text}};
    if(chatCapable){
        meta["id"]=ChatLog::token();
        if(!browser&&ready&&state.valid&&meta["op"]!="reaction"){
            meta["film"]=QFileInfo(local.value("title",QFileInfo(target.path).completeBaseName()).toString()).fileName().left(90);
            meta["ep"]=local.value("ep").toString().left(16);
            meta["at"]=state.position;
            auto source=leading()?ownId:remoteId;
            if(source.isEmpty())source=ChatLog::digest({local.value("sample").toString(),QFileInfo(target.path).fileName(),QString::number(qRound(state.duration))}).left(24);
            meta["source"]=source;
            // Overlay messages use wall time, even while the film is paused.
            meta["live"]=overlay;
            const qint64 sent=QDateTime::currentMSecsSinceEpoch();
            meta["sent"]=sent; // v1.5.0 receivers
            if(clockSynced)meta["roomSent"]=sent+qRound64(1000*deltaUtc);
            const auto sample=local.value("sample").toString();
            if((leading()?ownId:remoteId).isEmpty()&&!sample.isEmpty())
                meta["content"]=ChatLog::digest({sample,QString::number(qRound(state.duration))}).left(24);
        }
        packet["cine"]=meta;
    }
    return packet;
}
bool Room::sendEvent(QString text,QJsonObject meta,bool overlay){
    if(!online()||text.size()>500)return false;
    const auto packet=chatPacket(text,meta,overlay);
    if(viaMumble){
        const auto size=QJsonDocument(packet).toJson(QJsonDocument::Compact).size();
        if(size>1000){dialogMessage(QString("超过 Mumble 消息上限 %1 字节，请缩短后重试。").arg(size-1000));return false;}
        if(outbox.size()>=47){dialogMessage("发送队列繁忙，请稍后重试。");return false;}
    }
    if(!viaMumble&&!ws&&(!socket||socket->state()!=QAbstractSocket::ConnectedState||socket->bytesToWrite()>=512000))return false;
    write(packet);return true;
}
void Room::chatReceived(const QJsonObject &o){
    const auto sender=o["from"].toString();
    QString name;
    bool member=false;
    for(const auto &v:members)if(v.toMap()["uid"]==sender){name=v.toMap()["name"].toString();member=true;break;}
    if(!member)return;
    const auto meta=o["cine"].toObject();
    const auto id=meta["id"].toString(),op=meta["op"].toString(),mark=meta["emoji"].toString();
    const bool shared=ChatLog::valid(id);
    if(shared&&(ChatLog::has(chat,id)||recentEffects.contains(id)))return;
    if(!op.isEmpty()){
        if(!shared||!ChatLog::emoji(mark))return;
        recentEffects<<id;
        if(recentEffects.size()>120)recentEffects.removeFirst();
        if(op=="reaction"){
            if(ChatLog::react(chat,saveChat?chatFile:QString{},meta["ref"].toString(),mark,sender,name,sender==uid,meta["add"].toBool()))
                emit chatChanged();
            return;
        }
        if(op!="emoji")return;
    }
    const auto pos=meta["at"].toDouble(-1);
    const bool aligned=clockSynced&&meta["roomSent"].toInteger()>0;
    const auto sent=aligned?meta["roomSent"].toInteger():meta["sent"].toInteger();
    const auto now=QDateTime::currentMSecsSinceEpoch()+(aligned?qRound64(deltaUtc*1000):0);
    auto source=leading()?ownId:remoteId;
    bool same=!source.isEmpty()&&meta["source"]==source;
    if(source.isEmpty()){
        const auto sample=local.value("sample").toString();
        const auto duration=QString::number(qRound(state.duration));
        same=meta.contains("content")?
            !sample.isEmpty()&&meta["content"]==ChatLog::digest({sample,duration}).left(24):
            meta["source"]==ChatLog::digest({sample,QFileInfo(target.path).fileName(),duration}).left(24);
    }
    const bool live=ready&&!browser&&state.valid&&meta["live"].toBool()&&
        same&&pos>=0&&qAbs(state.position-pos)<6&&sent>now-5000&&sent<now+5000;
    if(op=="emoji"){
        // A Mumble batch can deliver several separate clicks in one tick.
        if(live&&allowEmoji(nextEmoji["@"+sender],clock.elapsed(),220,6)){
            emit videoEffect(mark,name,true);
            emit playbackMessage(mark,name,true,sender,sender==uid);
        }
        return;
    }
    auto text=o["text"].toString().left(500);
    auto image=o["img"].toString();
    if(!image.isEmpty())image=checkedImage(image);
    if(text.isEmpty()&&image.isEmpty())return;
    QVariantMap row{{"lineId",shared?id:ChatLog::token()},{"shared",shared},{"sender",sender},{"actor",sender},
        {"name",name},{"text",text},{"image",image},{"mine",sender==uid},
        {"reference",meta["ref"].toString().left(32)},{"quote",meta["quote"].toString().left(140)}};
    ChatLog::stamp(row);
    if(pos>=0&&pos<1e7){
        const auto film=QFileInfo(meta["film"].toString()).fileName().left(90);
        row["movie"]=(film+" "+meta["ep"].toString().left(16)).trimmed();
        row["at"]=int(pos);row["overlay"]=meta["live"].toBool();
        if(sent>now-60000&&sent<now+5000)row["sentAt"]=sent-(aligned?qRound64(deltaUtc*1000):0);
    }
    if(!saveChat)row["sessionOnly"]=true;
    chat.append(row);ChatLog::store(chatFile,row);
    int total=0;
    for(auto &v:chat)total+=v.toMap()["image"].toString().size();
    while(chat.size()>150||total>18000000){total-=chat.first().toMap()["image"].toString().size();chat.removeFirst();}
    emit chatChanged();
    row["live"]=live;
    emit liveLine(row);
    if(live&&!text.isEmpty()&&image.isEmpty()){
        emit videoEffect(text,name,false);emit playbackMessage(text,name,false,sender,sender==uid);
    }
}
