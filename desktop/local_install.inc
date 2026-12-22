// The inbox only discovers signed panels. The regular importer owns validation,
// version policy and activation. Never scan managed copies as new installations.
namespace {
QString localIdentity(HANDLE h){
    BY_HANDLE_FILE_INFORMATION i{};
    if(h==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(h,&i)||i.nNumberOfLinks!=1||
       (i.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return {};
    return QString("%1:%2:%3:%4:%5").arg(i.dwVolumeSerialNumber).arg(i.nFileIndexHigh)
        .arg(i.nFileIndexLow).arg(i.ftCreationTime.dwHighDateTime).arg(i.ftCreationTime.dwLowDateTime);
}
bool cleanOriginal(const QString &path,const QString &identity,const QByteArray &expected){
    if(identity.isEmpty()||!path.endsWith(".csaddon",Qt::CaseInsensitive)||!local(path,false))return false;
    auto h=CreateFileW(QDir::toNativeSeparators(path).toStdWString().c_str(),GENERIC_READ|DELETE,
        FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    auto close=qScopeGuard([&]{CloseHandle(h);});
    if(localIdentity(h)!=identity)return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buf(256*1024,Qt::Uninitialized);
    for(qint64 read=0;;){
        DWORD count=0;
        if(!ReadFile(h,buf.data(),buf.size(),&count,nullptr))return false;
        if(!count)break;
        if((read+=count)>MaxArchive+MaxHeader+8)return false;
        hash.addData(QByteArrayView(buf.constData(),count));
    }
    if(hash.result()!=expected)return false;
    // Delete through the very same handle we verified, even on a later boot.
    FILE_DISPOSITION_INFO disposition{TRUE};
    return SetFileInformationByHandle(h,FileDispositionInfo,&disposition,sizeof disposition);
}
bool validLocalCopy(QString path,QByteArray expected){
    QFile f(path);QCryptographicHash h(QCryptographicHash::Sha256);
    return local(path,false)&&f.size()<=MaxArchive+MaxHeader+8&&f.open(QFile::ReadOnly)&&h.addData(&f)&&h.result()==expected;
}
}
void AddonManager::openInbox(){
    if(!inbox.isEmpty()&&QDir().mkpath(inbox)&&local(inbox,true))
        QDesktopServices::openUrl(QUrl::fromLocalFile(inbox));
    else say("无法创建投放文件夹，请检查安装目录权限。");
}
void AddonManager::openFile(){
    if(working||isolated||importingLocal)return;
    auto dir=settings.value("drop/last").toString();
    if(dir.isEmpty()||!QDir(dir).exists())dir=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    auto path=QFileDialog::getOpenFileName(nullptr,"加载本地模组",dir,"CineSync 模组 (*.csaddon)");
    if(path.isEmpty())return;
    settings.setValue("drop/last",QFileInfo(path).absolutePath());
    QFile f(path);auto header=headerFrom(f);f.close();
    auto doc=authenticate(header);auto id=doc["id"].toString();
    if(doc.isEmpty()||!workspaceKey(id).isEmpty()){importFile(path,header);return;}
    QMessageBox ask(QMessageBox::Question,"加载本地模组",
        QString("安装 %1（%2）？\n签名已验证。该模组可运行本机代码。\n%3")
            .arg(doc["label"].toString()).arg(doc["serial"].toInteger()).arg(QDir::toNativeSeparators(packageDir+"/"+id+".csaddon")),
        QMessageBox::Yes|QMessageBox::No,QApplication::activeWindow());
    ask.setDefaultButton(QMessageBox::No);ask.setTextFormat(Qt::PlainText);
    auto clean=new QCheckBox("安装成功后删除原安装包");
    ask.setCheckBox(clean);
    if(ask.exec()==QMessageBox::Yes)installLocal(path,header,clean->isChecked());
}
bool AddonManager::installLocal(QString path,const QByteArray &header,bool clean){
    if(importingLocal||working)return false;
    QScopedValueRollback<bool> guard(importingLocal,true);
    const auto doc=authenticate(header);
    const auto id=doc["id"].toString(),digest=sha(header);
    path=QFileInfo(path).absoluteFilePath();
    auto fail=[&](QString reason){say(reason);return false;};
    if(packageDir.isEmpty()||doc.isEmpty()||!workspaceKey(id).isEmpty()||
       !path.endsWith(".csaddon",Qt::CaseInsensitive)||!local(path,false))
        return fail("请选择有效的本地签名模组。");
    if(!QDir().mkpath(packageDir)||!local(packageDir,true))return fail("安装目录不可写，已保留原包。");
    const auto dest=packageDir+"/"+id+".csaddon";
    if(QFileInfo::exists(dest)){
        QFile prior(dest);
        if(!local(dest,false)||authenticate(headerFrom(prior))["id"]!=id)
            return fail("目标文件与模组身份不匹配，已保留原文件。");
    }
    if(path.startsWith(packageDir+"/",Qt::CaseInsensitive)||path.startsWith(profile+"/",Qt::CaseInsensitive))clean=false;
    // Freeze the exact bytes before handing them to the importer.
    QFile source(path);
    if(!source.open(QFile::ReadOnly)||source.size()>MaxArchive+MaxHeader+8)return fail("无法读取安装包。");
    const auto identity=localIdentity(reinterpret_cast<HANDLE>(_get_osfhandle(source.handle())));
    auto stage=std::make_unique<QTemporaryFile>(packageDir+"/.install-XXXXXX");
    auto &tmp=*stage;
    if(!tmp.open())return fail("安装目录不可写，已保留原包。");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while(!source.atEnd()){
        auto data=source.read(512*1024);
        if(data.isEmpty()||tmp.size()+data.size()>MaxArchive+MaxHeader+8||tmp.write(data)!=data.size())
            return fail("写入安装包失败，已保留原包。");
        hash.addData(data);
    }
    if(!tmp.flush())return fail("写入安装包失败，已保留原包。");
    tmp.close();source.close();
    if(!validLocalCopy(tmp.fileName(),hash.result()))return fail("安装副本校验失败。");
    const auto key=packageKey(id);
    const auto before=settings.value(key+"current");
    if(!importFile(tmp.fileName(),header,true)){
        if(settings.value(key+"current").toString()==digest){settings.setValue(key+"current",before);settings.sync();}
        return false;
    }
    const auto pending="drop/pending/"+id;
    const auto previous=settings.value(pending).toMap();
    QVariantMap job{{"digest",digest},{"file",tmp.fileName()},{"hash",hash.result()},
        {"original",clean?path:QString()},{"identity",identity},{"previous",before}};
    settings.setValue(pending,job);
    settings.setValue("drop/seen/"+digest,true);
    settings.sync();
    if(settings.status()!=QSettings::NoError)return fail("无法保存安装记录，已保留原包。");
    tmp.setAutoRemove(false);
    stage.reset(); // QTemporaryFile keeps its native handle until destruction.
    const auto unused=previous.value("file").toString();
    if(unused.startsWith(packageDir+"/.install-")&&QFileInfo(unused).absolutePath()==packageDir&&local(unused,false))QFile::remove(unused);
    finishLocal();
    return true;
}
void AddonManager::finishLocal(){
    settings.beginGroup("drop/pending");const auto ids=settings.childKeys();settings.endGroup();
    bool retry=false;
    for(const auto &id:ids){
        if(!validId(id)||!workspaceKey(id).isEmpty())continue;
        const auto pending="drop/pending/"+id,key=packageKey(id);
        auto job=settings.value(pending).toMap();
        auto digest=job.value("digest").toString(),file=job.value("file").toString();
        if(!hashId(digest)||!file.startsWith(packageDir+"/.install-")||QFileInfo(file).absolutePath()!=packageDir)continue;
        auto discard=[&]{settings.remove(pending);if(local(file,false))QFile::remove(file);};
        if(settings.value(key+"current")!=digest||forgotten.contains(id)){discard();continue;}
        const auto i=slotIndex(id);
        if(i<0||live[i].digest!=digest||!live[i].plugin)continue; // deferred until restart or first use
        auto *p=live[i].plugin;
        if(p->property("deploying").toBool()){retry=true;continue;}
        if(p->property("failed").toBool()){
            settings.setValue(key+"current",job["previous"]);discard();say("模组启动失败，已保留原包。");continue;
        }
        if(!p->property("installed").toBool())continue;
        const auto dest=packageDir+"/"+id+".csaddon";
        const auto hash=job["hash"].toByteArray();
        QFile old(dest);
        if((old.exists()&&(!local(dest,false)||authenticate(headerFrom(old))["id"]!=id))||!validLocalCopy(file,hash)){
            say("正式副本校验失败，已保留原包。");continue;
        }
        old.close();
        if(!MoveFileExW(QDir::toNativeSeparators(file).toStdWString().c_str(),QDir::toNativeSeparators(dest).toStdWString().c_str(),
                        MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
            say("无法保存正式副本，已保留原包，下次启动重试。");continue;
        }
        settings.remove(pending);settings.sync();
        auto src=job["original"].toString();
        if(!src.isEmpty()&&settings.status()==QSettings::NoError&&validLocalCopy(dest,hash)&&
           !src.startsWith(packageDir+"/",Qt::CaseInsensitive)&&!cleanOriginal(src,job["identity"].toString(),hash))
            say("模组已安装。原包已变化或被占用，未删除。");
    }
    if(retry)QTimer::singleShot(1500,this,&AddonManager::finishLocal);
}
void AddonManager::scanInbox(){
    if(working||inbox.isEmpty()||!QDir().mkpath(inbox)||!local(inbox,true))return;
    struct Candidate{QString path;QByteArray header;qint64 serial;};
    QMap<QString,Candidate> batch;QSet<QString> conflict;
    for(const auto &f:QDir(inbox).entryInfoList({"*.csaddon"},QDir::Files|QDir::NoSymLinks)){
        QFile file(f.absoluteFilePath());auto header=headerFrom(file);auto doc=authenticate(header);
        auto id=doc["id"].toString();
        if(doc.isEmpty()||!workspaceKey(id).isEmpty()||forgotten.contains(id))continue;
        qint64 bytes=8+header.size();
        for(auto part:doc["files"].toArray())bytes+=part.toObject()["bytes"].toInteger();
        if(bytes!=file.size()||settings.contains("drop/seen/"+sha(header)))continue;
        const auto serial=doc["serial"].toInteger();
        if(!batch.contains(id)||batch[id].serial<serial){batch[id]={file.fileName(),header,serial};conflict.remove(id);}
        else if(batch[id].serial==serial&&batch[id].header!=header)conflict.insert(id);
    }
    for(auto id:conflict)batch.remove(id);
    if(!conflict.isEmpty())say("同版本安装包内容冲突，已跳过 "+conflict.values().join("、"));
    if(batch.isEmpty())return;
    if(!inboxAuto()){
        QMessageBox ask(QMessageBox::Question,"发现本地模组","允许安装这些已签名模组并运行本机代码？\n"+batch.keys().join("、"),
            QMessageBox::Yes|QMessageBox::No,QApplication::activeWindow());
        ask.setDefaultButton(QMessageBox::No);
        auto options=new QWidget;auto layout=new QVBoxLayout(options);
        auto authorize=new QCheckBox("以后自动安装投放目录中通过签名验证的模组");
        auto clean=new QCheckBox("安装成功后删除投放的原包");clean->setChecked(cleanInbox());
        layout->addWidget(authorize);layout->addWidget(clean);
        auto grid=qobject_cast<QGridLayout*>(ask.layout());
        if(grid)grid->addWidget(options,grid->rowCount(),0,1,grid->columnCount());
        else {delete options;return;}
        if(ask.exec()!=QMessageBox::Yes){
            for(auto entry:batch)settings.setValue("drop/seen/"+sha(entry.header),true);
            return;
        }
        setInboxAuto(authorize->isChecked());setCleanInbox(clean->isChecked());
    }
    for(const auto &entry:std::as_const(batch))installLocal(entry.path,entry.header,cleanInbox());
}
