// Included by the production manager and its isolated fixture build.
namespace {
QString packageKey(const QString &id){return "packages/"+id+"/";}
bool verifiedTree(const QString &dir,const QJsonObject &doc,QList<void*> &pins){
    QSet<QString> expected{"package.json"};
    for(const auto &entry:doc["files"].toArray()){
        const auto row=entry.toObject();
        auto name=row["name"].toString(),path=dir+"/"+name;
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
        if(!local(path,isDir)||(!isDir&&!expected.remove(QDir(dir).relativeFilePath(path))))return false;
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
void AddonManager::bootstrap(QObject *owner,QString root){
    host=owner;
    QSettings prior(profile+"/native.ini",QSettings::IniFormat);
    QDir dir(root);
    for(const auto &filename:dir.entryList({"*.csaddon"},QDir::Files|QDir::NoSymLinks)){
        QFile file(dir.filePath(filename));
        auto header=headerFrom(file);auto doc=authenticate(header);
        auto id=doc["id"].toString(),key=packageKey(id);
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
        const auto hash=settings.value(key+"current").toString(),old=settings.value(key+"previous").toString();
        bool interrupted=settings.value(key+"loading").toString()==hash;
        settings.setValue(key+"loading",hash);settings.sync();
        if(settings.status()!=QSettings::NoError){notice="无法保存模组状态";continue;}
        if(interrupted||!activate(id,hash)){
            if(old!=hash&&hashId(old)&&activate(id,old)){
                settings.setValue(key+"index",headerAt(base+"/"+old));
                settings.setValue(key+"current",old);settings.remove(key+"previous");
                notice=id+" 已恢复上一个签名版本";
            }else{
                settings.setValue(key+"fault",true);
                notice=id+" 启动失败，已隔离。请重新加载签名包。";
            }
        }
        if(service){
            settings.remove(key+"fault");
            // Keep crash marker through creation of the host's QML window.
            QTimer::singleShot(0,this,[this,key]{settings.remove(key+"loading");settings.sync();});
        }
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
        QString state=updates.contains(id)?"重启后生效":!present?"未安装":!enabled?"已停用":
            settings.value(key+"fault").toBool()?"加载失败":"已启用";
        out<<QVariantMap{{"id",id},{"label",doc["label"].toString()},{"version",doc["version"].toString()},
            {"status",state},{"present",present},{"enabled",enabled},{"subscribed",sources.contains(id)},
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
        settings.setValue(key+"index",raw);
        settings.setValue(key+"previous",settings.value(key+"current"));
        settings.setValue(key+"current",prev);
    }else if(op=="remove"){
        settings.setValue(key+"removed",true);settings.setValue(key+"disabled",false);
    }else settings.setValue(key+"disabled",!settings.value(key+"disabled").toBool());
    settings.sync();
    if(settings.status()!=QSettings::NoError){say("保存失败");return false;}
    if(!updates.contains(id))updates<<id;
    say("已保存。重启后生效。");return true;
}
