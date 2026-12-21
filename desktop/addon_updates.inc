// Included after workspace.inc. All update decisions are bound to a signed header.
void AddonManager::checkBackground(){
    if(isolated||working)return;
    if(QApplication::activeModalWidget()){
        QTimer::singleShot(5000,this,&AddonManager::checkBackground);
        return;
    }
    queue.clear();
    for(auto it=sources.cbegin();it!=sources.cend();++it)
        if(!updates.contains(it.key())&&!forgotten.contains(it.key()))queue<<it.key();
    background=true;
    next();
}
void AddonManager::refreshOffers(){
    for(const auto &path:settings.allKeys()){
        if(!path.startsWith("packages/")||!path.endsWith("/staged"))continue;
        const auto id=path.section('/',1,1);
        auto raw=settings.value(path).toByteArray();
        if(!workspaceKey(id).isEmpty()&&authenticate(raw)["id"]==id){
            offers[id]=raw;
            if(!updates.contains(id))updates<<id;
        }
    }
}
void AddonManager::finishUpdates(){
    for(const auto &path:settings.allKeys()){
        if(!path.startsWith("packages/")||!path.endsWith("/staged"))continue;
        const auto id=path.section('/',1,1),key=packageKey(id);
        const auto raw=settings.value(path).toByteArray();
        const auto current=settings.value(key+"current").toString(),digest=sha(raw);
        const auto previous=hashId(current)?headerAt(base+"/"+current):QByteArray{};
        const auto doc=authenticate(raw),old=authenticate(previous);
        settings.remove(path);
        if(workspaceKey(id).isEmpty()||settings.value(key+"removed").toBool())continue;
        QList<void*> locks;
        const auto release=qScopeGuard([&]{for(auto pin:locks)CloseHandle(pin);});
        if(old["id"]!=id||doc["id"]!=id||sha(previous)!=current||
           doc["serial"].toInteger()<=old["serial"].toInteger()||
           !local(base,true)||headerAt(base+"/"+digest)!=raw||!verifiedTree(base+"/"+digest,doc,locks)){
            settings.setValue(key+"warning","暂存更新校验失败，已保留原版本。");
            continue;
        }
        retirePrevious(settings,key);
        settings.setValue(key+"previous",current);
        settings.setValue(key+"current",digest);
        settings.setValue(key+"index",raw);
        settings.remove(key+"loading");settings.remove(key+"warning");
    }
    settings.sync();
}

// A signed provider-only update may reuse the exact same runtime. Reconstruct the
// full CSA1 stream; the normal installer still checks every single entry.
bool AddonManager::tryPart(QUrl url,const QByteArray &header,bool silent,const QString &id){
    const auto doc=authenticate(header);
    if(!doc["providerPart"].toBool()||workspaceKey(id).isEmpty())return false;
    const auto current=settings.value(packageKey(id)+"current").toString();
    if(!hashId(current)||!local(base,true))return false;
    const auto dir=base+"/"+current;
    const auto old=headerAt(dir);
    auto previous=authenticate(old)["files"].toArray(),files=doc["files"].toArray();
    if(sha(old)!=current||previous.isEmpty()||files.isEmpty())return false;
    previous.removeFirst();
    const auto provider=files.takeAt(0).toObject();
    if(previous!=files||provider["bytes"].toInteger()>64*1024*1024)return false;
    auto part=std::make_shared<QTemporaryFile>();
    if(!part->open())return false;
    QByteArray prefix("CSA1....",8);
    qToBigEndian<quint32>(header.size(),prefix.data()+4);
    if(part->write(prefix+header)!=header.size()+8)return false;
    auto address=url;address.setPath(url.path().chopped(5)+".provider");
    QNetworkRequest req(address);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(20000);
    say("正在下载模组差异文件…",true);
    auto *reply=network->get(req);
    reply->setReadBufferSize(512*1024);
    QTimer::singleShot(120000,reply,&QNetworkReply::abort);
    auto hash=std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    auto flush=[part,reply,hash,end=provider["bytes"].toInteger()+header.size()+8](){
        auto data=reply->readAll();hash->addData(data);
        return part->size()+data.size()<=end&&part->write(data)==data.size();
    };
    connect(reply,&QNetworkReply::readyRead,this,[flush,reply]{if(!flush())reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[=,this]{
        reply->deleteLater();
        auto full=[&]{request(url,header,silent,id);};
        if(reply->error()!=QNetworkReply::NoError||reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200||
           !flush()||hash->result().toHex()!=provider["sha256"].toString().toLatin1()){full();return;}
        for(const auto &item:files){
            const auto row=item.toObject();
            QFile input(dir+"/"+row["name"].toString());
            QCryptographicHash actual(QCryptographicHash::Sha256);
            if(!local(input.fileName(),false)||!input.open(QFile::ReadOnly)||input.size()!=row["bytes"].toInteger()){full();return;}
            qint64 left=input.size();
            while(left){
                auto chunk=input.read(qMin<qint64>(left,512*1024));
                if(chunk.isEmpty()||part->write(chunk)!=chunk.size()){full();return;}
                left-=chunk.size();actual.addData(chunk);
            }
            if(actual.result().toHex()!=row["sha256"].toString().toLatin1()){full();return;}
        }
        part->close();
        importFile(part->fileName(),header,true);
    });
    return true;
}
