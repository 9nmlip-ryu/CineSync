// Included by the production manager and its isolated fixture build.
namespace {
QString packageKey(const QString &id){return "packages/"+id+"/";}
bool verifiedTree(const QString &dir,const QJsonObject &doc,QList<void*> &pins,bool partial=false);
// Only queue digests evicted from the signed workspace's rollback slot.
// Never scan unrelated package folders to discover cleanup candidates.
void retirePrevious(QSettings &settings,const QString &key){
    if(key!=packageKey("library"))return;
    const auto hash=settings.value(key+"previous").toString();
    if(hashId(hash))settings.setValue("retiredLibrary/"+hash,true);
}
void prunePrevious(QSettings &settings,const QString &base,const QString &mounted){
    const auto key=packageKey("library");
    if(settings.status()!=QSettings::NoError||!local(base,true)||!hashId(mounted)||
       settings.value(key+"current")!=mounted||settings.contains(key+"loading")||
       settings.contains(key+"fault")||settings.contains(key+"staged"))return;
    const auto old=settings.value(key+"previous").toString();
    if(!hashId(old))return;
    const auto previous=authenticate(headerAt(base+"/"+old));
    if(!hashId(old)||old==mounted||previous["id"]!="library")return;
    settings.beginGroup("retiredLibrary");const auto queue=settings.childKeys();settings.endGroup();
    for(const auto &hash:queue){
        if(!hashId(hash)||hash==old||hash==mounted||hash==settings.value(key+"skipped").toString())continue;
        const auto original=base+"/"+hash, parked=original+".retiring";
        const bool resuming=local(parked,true);
        if(resuming&&QFileInfo::exists(original))continue;
        const auto dir=resuming?parked:original;
        if(!local(dir,true))continue;
        // Only a queued digest can have an interrupted retirement. With
        // the header already gone the sole safe operation is an empty rmdir.
        if(resuming&&!QFileInfo::exists(dir+"/package.json")){
            if(QDir().rmdir(dir))settings.remove("retiredLibrary/"+hash);
            continue;
        }
        const auto header=headerAt(dir);
        const auto doc=authenticate(header);
        if(sha(header)!=hash||doc["id"]!="library"||doc["api"].toInt()!=2||
           doc["serial"].toInteger()>=previous["serial"].toInteger())continue;
        QList<void*> locks;
        const bool ok=verifiedTree(dir,doc,locks,resuming);
        for(auto h:locks)CloseHandle(h);
        if(!ok)continue;
        // Remove only known files from a verified, detached directory.
        // Concurrently created or unrecognized entries are never traversed.
        if(!resuming&&(QFileInfo::exists(parked)||!QDir().rename(dir,parked)))continue;
        if(headerAt(parked)!=header)continue;
        bool done=true;
        for(auto item:doc["files"].toArray()){
            const auto file=parked+"/"+item.toObject()["name"].toString();
            if(resuming&&!QFileInfo::exists(file))continue;
            if(!local(file,false)||!QFile::remove(file)){done=false;break;}
        }
        if(!done)continue;
        QDir().rmdir(parked+"/addon/worker");QDir().rmdir(parked+"/addon");
        if(headerAt(parked)==header&&QFile::remove(parked+"/package.json")&&QDir().rmdir(parked))
            settings.remove("retiredLibrary/"+hash);
    }
}
bool verifiedTree(const QString &dir,const QJsonObject &doc,QList<void*> &pins,bool partial){
    QSet<QString> expected{"package.json"},folders;
    for(const auto &entry:doc["files"].toArray()){
        const auto row=entry.toObject();
        auto name=row["name"].toString(),path=dir+"/"+name;
        for(int i=name.indexOf('/');i>=0;i=name.indexOf('/',i+1))folders.insert(name.left(i));
        if(partial&&!QFileInfo::exists(path))continue;
        expected.insert(name);
        if(!local(path,false))return false;
        const auto wide=QDir::toNativeSeparators(path).toStdWString();
        HANDLE pin=CreateFileW(wide.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(pin==INVALID_HANDLE_VALUE)return false;
        pins<<pin;
        BY_HANDLE_FILE_INFORMATION info{};
        QFile f(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!GetFileInformationByHandle(pin,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||
           !f.open(QFile::ReadOnly)||f.size()!=row["bytes"].toInteger()||!hash.addData(&f)||
           hash.result().toHex()!=row["sha256"].toString().toLatin1())return false;
    }
    QDirIterator it(dir,QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
    while(it.hasNext()){
        auto path=it.next();bool isDir=it.fileInfo().isDir();
        const auto relative=QDir(dir).relativeFilePath(path);
        if(!local(path,isDir)||(isDir?!folders.contains(relative):!expected.remove(relative)))return false;
    }
    return expected.isEmpty();
}
}
bool AddonManager::park(){
    if(!service)return true;
    bool ok=false;
    return QMetaObject::invokeMethod(service,"quiesce",Qt::DirectConnection,Q_RETURN_ARG(bool,ok))&&ok;
}
bool AddonManager::activate(const QString &id,const QString &hash){
    if(!host||service||!hashId(hash)||!local(base,true))return false;
    const QString folder=base+"/"+hash,dir=profile+"/external/"+id;
    const auto raw=headerAt(folder);
    auto doc=authenticate(raw);
    if(sha(raw)!=hash||doc["id"]!=id||doc["api"].toInt()!=2)return false;
    QList<void*> held;
    auto release=qScopeGuard([&]{for(auto h:held)CloseHandle(h);});
    if(!verifiedTree(folder,doc,held))return false;
    if(!QDir().mkpath(profile+"/external")||!local(profile+"/external",true)||
       (QFileInfo::exists(dir)&&!local(dir,true)))return false;
    auto path=QDir::toNativeSeparators(folder+"/provider.dll").toStdWString();
    auto lib=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!lib)return false;
    using Create=CineSync::Sdk::Create;
    auto create=reinterpret_cast<Create>(GetProcAddress(lib,"cineCreateV2"));
    if(!create){FreeLibrary(lib);return false;}
    // Qt retains resource and meta-type references. Never hot-swap provider DLLs.
    if(isolated)testImages<<lib;
    std::unique_ptr<QObject> plugin;
    try{plugin.reset(create(&dir,&folder,&engine,host,isolated));}catch(...){return false;}
    if(!plugin||plugin->property("version").toString()!=doc["version"].toString())return false;
    QQmlEngine::setObjectOwnership(plugin.get(),QQmlEngine::CppOwnership);
    for(const char *name:{"page","settingsPage"}){
        const auto url=plugin->property(name).toUrl();
        if(url.scheme()!="qrc")return false;
        QQmlComponent view(&engine,url,QQmlComponent::PreferSynchronous);
        if(!view.isReady()){qWarning()<<view.errors();return false;}
    }
    bool accepted=false;
    if(!QMetaObject::invokeMethod(host,"bindWorkspace",Qt::DirectConnection,Q_RETURN_ARG(bool,accepted),
                    Q_ARG(QObject*,plugin.get()))||!accepted)return false;
    if(!QMetaObject::invokeMethod(plugin.get(),"activate",Qt::DirectConnection,Q_ARG(bool,isolated))){
        QMetaObject::invokeMethod(host,"bindWorkspace",Q_ARG(QObject*,nullptr));return false;
    }
    attachService=reinterpret_cast<CineSync::Sdk::Attach>(GetProcAddress(lib,"cineAttachV1"));
    service=plugin.release();mounted=hash;liveId=id;pins.swap(held);
    return true;
}
void AddonManager::launch(const QString &id){
    const auto key=packageKey(id);
    const auto hash=settings.value(key+"current").toString(),old=settings.value(key+"previous").toString();
    bool interrupted=settings.value(key+"loading").toString()==hash;
    settings.setValue(key+"loading",hash);settings.sync();
    if(settings.status()!=QSettings::NoError){notice="无法保存模组状态";return;}
    if(interrupted||!activate(id,hash)){
        if(old!=hash&&hashId(old)&&activate(id,old)){
            settings.setValue(key+"index",headerAt(base+"/"+old));
            settings.setValue(key+"current",old);settings.remove(key+"previous");
            settings.setValue(key+"skipped",hash);
            settings.setValue(key+"warning","新版启动失败，已恢复上一个签名版本。");
            notice=id+" 已恢复上一个签名版本";
        }else{
            settings.setValue(key+"fault",true);
            notice=id+" 启动失败，已隔离。请重新加载签名包。";
        }
    }
    if(service){
        settings.remove(key+"fault");
        // Keep crash marker through creation of the host's QML window.
        QTimer::singleShot(0,this,[this,key]{settings.remove(key+"loading");settings.sync();if(key==packageKey("library"))prunePrevious(settings,base,mounted);});
    }
}
void AddonManager::rest(const QString &id,const QJsonObject &doc){
    auto place=new RestingLibrary(doc["label"].toString(),restFile(),[this,id]{return wakeWorkspace(id);});
    standIn=place;
    QQmlEngine::setObjectOwnership(place,QQmlEngine::CppOwnership);
    QMetaObject::invokeMethod(host,"bindWorkspace",Qt::DirectConnection,Q_ARG(QObject*,place));
}
QObject *AddonManager::wakeWorkspace(const QString &id){
    const auto key=packageKey(id);
    if(service)return service;
    if(settings.value(key+"removed").toBool()||settings.value(key+"disabled").toBool())return nullptr;
    launch(id);settings.sync();
    if(service&&attachService)attachService(service,window,tray);
    // Nothing took the place: do not offer again what cannot be loaded.
    if(!service)QMetaObject::invokeMethod(host,"bindWorkspace",Qt::DirectConnection,Q_ARG(QObject*,nullptr));
    // The caller may still be a function of the stand-in.
    if(standIn)standIn->deleteLater();
    emit changed();
    return service;
}
void AddonManager::followStart(QString id,bool on){
    if(workspaceKey(id).isEmpty())return;
    settings.setValue(packageKey(id)+"lazy",!on);settings.sync();emit changed();
}
void AddonManager::bootstrap(QObject *owner,QString root){
    host=owner;
    QSettings prior(profile+"/native.ini",QSettings::IniFormat);
    QDir dir(root);
    packageDir=dir.absolutePath();
    inbox=QDir::cleanPath(packageDir+"/../../Addons-Inbox");
    for(const auto &filename:dir.entryList({"*.csaddon"},QDir::Files|QDir::NoSymLinks)){
        QFile file(dir.filePath(filename));
        auto header=headerFrom(file);auto doc=authenticate(header);
        auto id=doc["id"].toString(),key=packageKey(id);
        if(workspaceKey(id).isEmpty()&&!doc.isEmpty())continue; // Private copies are not bundled workspaces.
        if(workspaceKey(id).isEmpty()){notice="预装包签名或兼容性检查失败";continue;}
        bundles[id]=file.fileName();
        if(!settings.contains(key+"index")){
            bool inherit=settings.value("profile/origin")=="1.2.0";
            bool removed=inherit&&!prior.value("module/"+id,true).toBool();
            if(!removed&&!unpack(file,header,doc,base)){notice="预装包校验失败";continue;}
            if(!removed)settings.setValue(key+"current",sha(header));
            settings.setValue(key+"index",header);
            settings.setValue(key+"removed",removed);
            settings.setValue(key+"disabled",inherit&&prior.value("disabled/"+id,false).toBool());
        }else if(!settings.value(key+"removed").toBool()&&!settings.value(key+"unsubscribed").toBool()&&
                 settings.value("sources/"+id,workspaceFeed(id)).toString()==workspaceFeed(id)&&
                 !settings.contains(key+"staged")&&!settings.contains(key+"loading")&&
                 settings.value(key+"skipped").toString()!=sha(header)){
            // Cold installer upgrade. Never replace a newer independent install,
            // a user-selected feed or an explicitly rolled back version.
            auto former=settings.value(key+"index").toByteArray();
            auto installed=authenticate(former);
            if(installed["id"]==id&&sha(former)==settings.value(key+"current").toString()&&
               installed["serial"].toInteger()<doc["serial"].toInteger()){
                if(unpack(file,header,doc,base)){
                    retirePrevious(settings,key);settings.setValue(key+"previous",sha(former));settings.setValue(key+"current",sha(header));
                    settings.setValue(key+"index",header);settings.remove(key+"warning");settings.remove(key+"fault");
                }else settings.setValue(key+"warning","随附更新验证失败，已保留原版本。");
            }
        }
    }
    settings.beginGroup("packages");const auto ids=settings.childGroups();settings.endGroup();
    for(const auto &id:ids){
        if(workspaceKey(id).isEmpty())continue;
        const auto key=packageKey(id);
        if(settings.value(key+"removed").toBool()){
            // After restart the DLL and worker are unlocked. Only purge the signed package tree.
            for(const auto suffix:{"current","previous"}){
                const auto hash=settings.value(key+suffix).toString();
                if(!hashId(hash))continue;
                const auto dest=base+"/"+hash;
                auto bytes=headerAt(dest);auto doc=authenticate(bytes);
                if(local(base,true)&&sha(bytes)==hash&&doc["id"]==id){
                    QList<void*> locks;bool valid=verifiedTree(dest,doc,locks);
                    for(auto pin:locks)CloseHandle(pin);
                    if(valid&&QDir(dest).removeRecursively())settings.remove(key+suffix);
                    else notice="已卸载，部分缓存未通过安全清理检查";
                }
            }
            continue;
        }
        if(settings.value(key+"disabled").toBool()||settings.value(key+"fault").toBool())continue;
        const auto current=settings.value(key+"current").toString();
        // Not loaded with the program: the first use loads it. A start that was cut short
        // and downloads that still run go the usual way.
        if(settings.value(key+"lazy").toBool()&&settings.value(key+"loading").toString()!=current&&!RestingLibrary::unfinished(restFile())){
            const auto raw=headerAt(base+"/"+current);const auto doc=authenticate(raw);
            if(sha(raw)==current&&doc["id"]==id){rest(id,doc);continue;}
        }
        launch(id);
    }
    settings.sync();
}
QVariantList AddonManager::managed()const{
    QVariantList out;
    for(const auto &path:settings.allKeys()){
        if(!path.startsWith("packages/")||!path.endsWith("/index"))continue;
        auto id=path.section('/',1,1),key=packageKey(id);
        if(workspaceKey(id).isEmpty())continue;
        auto doc=authenticate(settings.value(path).toByteArray());if(doc["id"]!=id)continue;
        bool present=!settings.value(key+"removed").toBool(),enabled=!settings.value(key+"disabled").toBool();
        const auto offer=authenticate(offers.value(id));
        const bool ready=settings.contains(key+"staged");
        QString state=ready?"已就绪，正常退出后切换":updates.contains(id)?"重启后生效":!present?"未安装":!enabled?"已停用":
            settings.value(key+"fault").toBool()?"加载失败":"已启用";
        out<<QVariantMap{{"id",id},{"label",doc["label"].toString()},{"version",doc["version"].toString()},
            {"latest",offer["version"].toString()},{"notes",offer["notes"].toString().left(500)},
            {"ready",ready},{"warning",settings.value(key+"warning").toString()},
            {"status",state},{"present",present},{"enabled",enabled},{"subscribed",sources.contains(id)},
            {"defaultFeed",bundles.contains(id)&&!workspaceFeed(id).isEmpty()},
            {"follows",!settings.value(key+"lazy").toBool()},{"resting",present&&enabled&&id!=liveId&&standIn},
            {"rollback",present&&hashId(settings.value(key+"previous").toString())}};
    }
    return out;
}
bool AddonManager::manage(QString id,QString op){
    const auto key=packageKey(id);
    if(working||workspaceKey(id).isEmpty()||!settings.contains(key+"index"))return false;
    if(op=="install"){
        if(!settings.value(key+"removed").toBool())return false;
        if(!bundles.contains(id)){openFile();return false;}
        const QUrl source(settings.value("sources/"+id).toString(),QUrl::StrictMode);
        if(!isolated&&indexUrl(source)&&!settings.value(key+"unsubscribed").toBool()){
            if(QMessageBox::question(nullptr,"重新安装","获取订阅中的最新签名版本？在线安装失败时会使用随附版本。")!=QMessageBox::Yes)return false;
            reinstall=id;
            request(source,{},true,id);return true;
        }
        return importFile(bundles[id]);
    }
    if(settings.value(key+"removed").toBool())return false;
    if(op!="toggle"&&op!="remove"&&op!="rollback")return false;
    if(op=="remove"&&!isolated&&QMessageBox::question(nullptr,"卸载模组","重启后移除模组文件。保留媒体、配置和任务进度。")!=QMessageBox::Yes)return false;
    if(!park()){say("请等待文件操作或任务保存完成。");return false;}
    if(op=="rollback"){
        auto prev=settings.value(key+"previous").toString();
        if(!hashId(prev))return false;
        auto raw=headerAt(base+"/"+prev);auto doc=authenticate(raw);
        if(sha(raw)!=prev||doc["id"]!=id)return false;
        settings.remove(key+"fault");settings.remove(key+"loading");
        settings.setValue(key+"skipped",settings.value(key+"current"));
        settings.remove(key+"staged");offers.remove(id);
        settings.setValue(key+"index",raw);
        settings.setValue(key+"previous",settings.value(key+"current"));
        settings.setValue(key+"current",prev);
    }else if(op=="remove"){
        settings.remove(key+"staged");settings.remove(key+"warning");offers.remove(id);
        settings.setValue(key+"removed",true);settings.setValue(key+"disabled",false);
        sources.remove(id);
    }else settings.setValue(key+"disabled",!settings.value(key+"disabled").toBool());
    settings.sync();
    if(settings.status()!=QSettings::NoError){say("保存失败");return false;}
    if(!updates.contains(id))updates<<id;
    say("已保存。重启后生效。");return true;
}
