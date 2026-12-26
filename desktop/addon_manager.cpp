#include "addon_manager.h"
#include "module_key.h"
#include "addon_keys.h"
#include "native_provider.h"
#include "resting.h"
#include <QQmlComponent>
#include <QScopeGuard>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QDir>
#include <QFileDialog>
#include <QCheckBox>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QScopedValueRollback>
#include <io.h>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <QUuid>
#include <QWindow>
#include <QQuickItem>
#include <QtEndian>
#include <windows.h>
#include <openssl/evp.h>

namespace {
QList<HMODULE> testImages;
bool validId(const QString &id){
    static const QRegularExpression identifier(R"(\A[a-z][a-z0-9_-]{0,47}\z)");
    static const QSet<QString> reserved{"sync","voice","art","organize","search","download"};
    return identifier.match(id).hasMatch()&&!reserved.contains(id);
}
constexpr qint64 MaxArchive=1024LL*1024*1024, MaxHeader=65536;
QString sha(const QByteArray &data){
    return QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex());
}
bool hashId(const QString &id){
    static const QRegularExpression re("^[0-9a-f]{64}$");
    return id.size()==64&&re.match(id).hasMatch();
}
bool local(const QString &path,bool dir){
    const auto w=QDir::toNativeSeparators(path).toStdWString();
    auto a=GetFileAttributesW(w.c_str());
    return a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT)&&bool(a&FILE_ATTRIBUTE_DIRECTORY)==dir
        &&!path.startsWith("//")&&!path.startsWith("\\\\")
        &&QFileInfo(path).canonicalFilePath().compare(QDir::cleanPath(path),Qt::CaseInsensitive)==0;
}
bool indexUrl(const QUrl &u){
    return u.isValid()&&u.scheme()=="https"&&!u.host().isEmpty()&&u.userInfo().isEmpty()&&
        !u.hasQuery()&&!u.hasFragment()&&u.fileName().endsWith(".json");
}
QJsonObject authenticate(const QByteArray &header){
    if(header.isEmpty()||header.size()>MaxHeader)return {};
    auto env=QJsonDocument::fromJson(header).object();
    auto bytes=[&](const char *k){return QByteArray::fromBase64(env[k].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);};
    auto body=bytes("body"),sig=bytes("sig"),key=QByteArray::fromHex(moduleVerificationKey);
    const auto request=QJsonDocument::fromJson(body).object();
    const auto scoped=workspaceKey(request["id"].toString());
    const bool v2=request["abi"]=="qt-mingw64-v2";
    if(v2){
        if(request["slot"]!="workspace"||request["api"].toInt()!=CineSync::Sdk::serviceApi||
           !QRegularExpression(R"(\A[0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6}\z)").match(request["version"].toString()).hasMatch())return {};
        key=scoped;
    }else if(!scoped.isEmpty())return {};
    if(env.size()!=2||sig.size()!=64||body.isEmpty()||key.size()!=32)return {};
    const auto ptr=[](const QByteArray &b){return reinterpret_cast<const unsigned char*>(b.constData());};
    auto pub=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,ptr(key),key.size());
    auto ctx=EVP_MD_CTX_new();
    bool ok=pub&&ctx&&EVP_DigestVerifyInit(ctx,nullptr,nullptr,nullptr,pub)==1&&
        EVP_DigestVerify(ctx,ptr(sig),sig.size(),ptr(body),body.size())==1;
    EVP_MD_CTX_free(ctx);EVP_PKEY_free(pub);
    if(!ok)return {};
    auto doc=QJsonDocument::fromJson(body).object();
    if(doc["format"]!="cine-addon/1"||doc["platform"]!="win-x64"||doc["qt"]!=QString::fromLatin1(qVersion())||
       (!v2&&doc["abi"]!="qt-mingw64-v1")||doc["serial"].toInteger()<=0||doc["label"].toString().isEmpty()||
       doc["label"].toString().size()>64)return {};
    if(!validId(doc["id"].toString()))return {};
    auto files=doc["files"].toArray();
    if(files.isEmpty()||files.size()>128||files[0].toObject()["name"]!="provider.dll")return {};
    QSet<QString> seen;
    qint64 sum=0;
    static const QRegularExpression component(R"(\A[a-zA-Z0-9_+-][a-zA-Z0-9_+.-]{0,90}\z)");
    for(const auto f:files){
        auto row=f.toObject();const auto path=row["name"].toString();
        const qint64 n=row["bytes"].toInteger();
        if(n<=0||n>MaxArchive||(sum+=n)>MaxArchive||!hashId(row["sha256"].toString())||
           seen.contains(path.toLower())||(path!="provider.dll"&&!path.startsWith("addon/"))||path.size()>180)return {};
        for(const auto &piece:path.split('/')){
            if(!component.match(piece).hasMatch()||piece.endsWith('.')||piece.contains(".."))return {};
        }
        seen.insert(path.toLower());
    }
    return doc;
}
QByteArray headerAt(const QString &dir){
    if(!local(dir,true)||!local(dir+"/package.json",false))return {};
    QFile file(dir+"/package.json");
    return file.open(QFile::ReadOnly)?file.read(MaxHeader+1):QByteArray();
}
QByteArray headerFrom(QFile &file){
    if(!file.open(QFile::ReadOnly)||file.size()>MaxArchive+MaxHeader+8)return {};
    const auto prefix=file.read(8);
    if(prefix.size()!=8||!prefix.startsWith("CSA1"))return {};
    const auto n=qFromBigEndian<quint32>(prefix.constData()+4);
    return n>0&&n<=MaxHeader?file.read(n):QByteArray();
}
bool unpack(QFile &input,const QByteArray &header,const QJsonObject &doc,const QString &base){
    if(!QDir().mkpath(base)||!local(base,true))return false;
    QTemporaryDir stage(base+"/incoming-XXXXXX");
    if(!stage.isValid()||!local(stage.path(),true))return false;
    for(auto value:doc["files"].toArray()){
        const auto file=value.toObject();
        const auto name=stage.filePath(file["name"].toString());
        QFile output(name);
        if(!QDir().mkpath(QFileInfo(name).absolutePath())||!local(QFileInfo(name).absolutePath(),true)||
           !output.open(QFile::NewOnly|QFile::WriteOnly))return false;
        qint64 left=file["bytes"].toInteger();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        while(left>0){
            auto data=input.read(qMin<qint64>(left,1024*1024));
            if(data.isEmpty()||output.write(data)!=data.size())return false;
            hash.addData(data);left-=data.size();
        }
        if(!output.flush()||hash.result().toHex()!=file["sha256"].toString().toLatin1())return false;
    }
    if(!input.atEnd())return false;
    QFile index(stage.filePath("package.json"));
    if(!index.open(QFile::WriteOnly|QFile::NewOnly)||index.write(header)!=header.size()||!index.flush())return false;
    index.close();
    auto dest=base+"/"+sha(header);
    if(QFileInfo::exists(dest)){
        if(!local(dest,true)||headerAt(dest)!=header)return false;
        bool intact=true;
        for(auto value:doc["files"].toArray()){
            const auto file=value.toObject();
            QFile existing(dest+"/"+file["name"].toString());
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if(!local(existing.fileName(),false)||!existing.open(QFile::ReadOnly)||
               existing.size()!=file["bytes"].toInteger()||!hash.addData(&existing)||
               hash.result().toHex()!=file["sha256"].toString().toLatin1()){intact=false;break;}
        }
        if(intact)return true;
        // A failed staged update can be re-downloaded after rollback. Preserve
        // the damaged cache for inspection, never overwrite an unknown directory.
        const auto saved=base+"/damaged-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        if(!QDir().rename(dest,saved))return false;
        if(!QDir().rename(stage.path(),dest)){QDir().rename(saved,dest);return false;}
        stage.setAutoRemove(false);return true;
    }
    if(!QDir().rename(stage.path(),dest))return false;
    stage.setAutoRemove(false);return true;
}
}

#include "workspace.inc"
#include "addon_updates.inc"
AddonManager::AddonManager(QString dir,QQmlApplicationEngine &qml,bool test,QNetworkAccessManager *transport):
    profile(dir),base(dir+"/addon-host"),settings(dir+"/addon-host.ini",QSettings::IniFormat),engine(qml),isolated(test),
    network(transport?transport:new QNetworkAccessManager(this)){}
AddonManager::~AddonManager(){
    if(service&&settings.value(packageKey(liveId)+"lazy").toBool())RestingLibrary::remember(service,restFile());
    const bool saved=park();
    delete standIn.data();
    if(service)delete service.data();
    if(saved)finishUpdates();
    for(auto pin:pins)CloseHandle(pin);
    while(!live.isEmpty())delete live.takeLast().plugin;
}
QObject *AddonManager::find(const QString &id)const{
    if(liveId==id&&service)return service;
    for(const auto &p:live)if(p.id==id)return p.plugin;
    return nullptr;
}
int AddonManager::slotIndex(const QString &id)const{
    for(int i=0;i<live.size();++i)if(live[i].id==id)return i;
    return -1;
}
QVariantList AddonManager::providers()const{
    QVariantList result;
    for(const auto &p:live){
        const auto key=packageKey(p.id);
        result<<QVariantMap{{"id",p.id},{"page",5+int(result.size())},{"plugin",QVariant::fromValue(p.plugin)},
            {"label",p.label},{"glyph",p.glyph},{"lazy",settings.value(key+"lazy").toBool()},
            {"dormant",!p.plugin&&!forgotten.contains(p.id)},{"disabled",settings.value(key+"disabled").toBool()}};
    }
    return result;
}
bool AddonManager::wake(QString id){
    const int i=slotIndex(id);
    if(i<0||forgotten.contains(id)||settings.value(packageKey(id)+"disabled").toBool())return false;
    if(live[i].plugin)return true;
    const auto key=packageKey(id),current=live[i].digest;
    if(mount(current,id,true))return true;
    const auto old=settings.value(key+"previous").toString();
    if(old!=current&&mount(old,id,true)){
        settings.setValue(key+"current",old);settings.sync();
        say(id+" 已恢复上个签名包");return true;
    }
    say(id+" 加载失败，请检查依赖或重新加载签名包。");return false;
}
void AddonManager::startup(QString id,bool lazy){
    if(slotIndex(id)<0||forgotten.contains(id))return;
    settings.setValue(packageKey(id)+"lazy",lazy);
    settings.sync();
    emit providersChanged();
    if(!lazy)wake(id);
}
void AddonManager::panelAction(QString id,bool install,bool on){
    int index=slotIndex(id);
    if(index<0||forgotten.contains(id)||working)return;
    auto p=live[index].plugin;
    const auto key=packageKey(id);
    if(p){
        QMetaObject::invokeMethod(p,install?"setInstalled":"setEnabled",Q_ARG(bool,on));
        // A provider can veto a stop. Keep its actual state authoritative.
        settings.setValue(key+"nativeOff",!p->property("panel").value<QObject*>());
    }else if(!install){
        settings.setValue(key+"disabled",!on);
        if(on&&!settings.value(key+"lazy").toBool())wake(id);
    }else if(!on){
        if(QMessageBox::question(QApplication::activeWindow(),"卸载模组","移除按需加载记录？保留配置和订阅，不会启动该模组。",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        settings.remove("packages/"+id);
        forgotten<<id;
        say("已移除加载记录，重启后可重新安装。");
    }
    settings.sync();emit providersChanged();
}
QVariantList AddonManager::available()const{
    QVariantList rows;
    for(const auto &id:sources.keys()){
        if(slotIndex(id)>=0||!workspaceKey(id).isEmpty())continue;
        const auto doc=authenticate(settings.value("indexes/"+id).toByteArray());
        if(doc["id"]==id)rows<<QVariantMap{{"id",id},{"label",doc["label"].toString()}};
    }
    return rows;
}
void AddonManager::say(QString msg,bool running){
    if(!running&&!reinstall.isEmpty()){
        const auto id=std::exchange(reinstall,QString{});
        if(settings.value(packageKey(id)+"removed").toBool()&&bundles.contains(id)){
            working=false;
            if(importFile(bundles[id],{},true))say("在线安装未完成，已使用随附的签名版本，重启后生效。");
            return;
        }
    }
    if(!running&&!summary.isEmpty())msg=summary.join("  ·  ")+"  ·  "+msg;
    if(!running&&!queue.isEmpty()){
        summary={msg};running=true;
        QTimer::singleShot(0,this,&AddonManager::next);
    }else if(!running)summary.clear();
    notice=msg;working=running;emit changed();
}
void AddonManager::attach(QWindow *win,QSystemTrayIcon *icon){
    window=win;tray=icon;
    if(service&&attachService)attachService(service,win,icon);
    restoreSources();
    refreshOffers();
    if(isolated){emit changed();return;}
    restore();
    if(!inbox.isEmpty()){
        QTimer::singleShot(0,this,[this]{finishLocal();scanInbox();});
        connect(this,&AddonManager::providersChanged,this,&AddonManager::finishLocal,Qt::QueuedConnection);
    }
    QTimer::singleShot(10000,this,&AddonManager::checkBackground);
    auto timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,&AddonManager::checkBackground);
    timer->start(6*60*60*1000);
}
void AddonManager::restoreSources(){
    sources.clear();
    const auto legacy=settings.value("sourceId").toString();
    QUrl url(settings.value("source").toString(),QUrl::StrictMode);
    if(validId(legacy)&&indexUrl(url)){
        if(!settings.contains("sources/"+legacy))settings.setValue("sources/"+legacy,url.toString());
        settings.remove("source");settings.remove("sourceId");
    }
    // Seed missing subscriptions for both fresh installs and existing
    // profiles. Explicit sources (including legacy ones) always win.
    for(auto it=bundles.cbegin();it!=bundles.cend();++it){
        const auto id=it.key(),key=packageKey(id),source="sources/"+id;
        const auto feed=workspaceFeed(id);
        if(feed.isEmpty()||settings.contains(source)||settings.value(key+"unsubscribed").toBool()
           ||settings.value(key+"removed").toBool())continue;
        const auto header=settings.value(key+"index").toByteArray();
        if(sha(header)==settings.value(key+"current").toString()&&authenticate(header)["id"]==id)
            settings.setValue(source,feed);
    }
    settings.beginGroup("sources");
    const auto keys=settings.childKeys();
    settings.endGroup();
    for(const auto &key:keys){
        // Keep the chosen source for reinstall, but never poll a removed workspace.
        if(!workspaceKey(key).isEmpty()&&settings.value(packageKey(key)+"removed").toBool())continue;
        QUrl source(settings.value("sources/"+key).toString(),QUrl::StrictMode);
        if(validId(key)&&indexUrl(source))sources.insert(key,source);
    }
    settings.sync();
}
void AddonManager::restore(){
    settings.beginGroup("packages");auto names=settings.childGroups();settings.endGroup();
    const auto selected=settings.value("selected").toString();
    if(names.removeOne(selected))names.prepend(selected);
    QStringList warnings;
    for(const auto &name:names){
        if(!validId(name)||!workspaceKey(name).isEmpty())continue;
        const auto key="packages/"+name+"/";
        auto id=settings.value(key+"current").toString();
        if(mount(id,name))continue;
        const auto old=settings.value(key+"previous").toString();
        if(old!=id&&mount(old,name)){
            settings.setValue(key+"current",old);
            warnings<<name+" 已恢复上个签名包";
        }else warnings<<name+" 加载失败，请重新加载兼容的签名包";
    }
    settings.sync();
    if(!notice.isEmpty())warnings.prepend(notice);
    say(warnings.join("  ·  "));
}
bool AddonManager::mount(QString id,QString name,bool wake){
    if(!workspaceKey(name).isEmpty()||find(name)||!validId(name)||!hashId(id)||!local(base,true))return false;
    const auto folder=base+"/"+id;
    const auto signedBytes=headerAt(folder);
    const auto doc=authenticate(signedBytes);
    if(doc.isEmpty()||doc["id"]!=name||sha(signedBytes)!=id)return false;
    // A signed icon name is available even before loading the DLL. QML
    // resolves it against the bundled theme paths, never a URL or SVG.
    const auto glyph=doc["glyph"].toString().left(48);
    const int existing=slotIndex(name);
    const int index=existing<0?int(live.size()):existing;
    const auto key=packageKey(name);
    if(!settings.contains(key+"lazy")&&doc["startup"]=="demand")settings.setValue(key+"lazy",true);
    const auto pin=doc["files"].toArray().first().toObject();
    auto path=folder+"/provider.dll";
    if(!local(path,false))return false;
    auto wide=QDir::toNativeSeparators(path).toStdWString();
    HANDLE locked=CreateFileW(wide.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(locked==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION info{};
    QFile source(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    bool valid=GetFileInformationByHandle(locked,&info)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&
        source.open(QFile::ReadOnly)&&source.size()==pin["bytes"].toInteger()&&hash.addData(&source)&&
        hash.result().toHex()==pin["sha256"].toString().toLatin1();
    // Defer DLL loading and factory/attach until first use. Never trust the
    // initial validation on wake: reopen, lock, authenticate and rehash again.
    if(valid&&!wake&&!isolated&&!settings.value(key+"nativeOff").toBool()&&
       (settings.value(key+"lazy").toBool()||settings.value(key+"disabled").toBool())){
        CloseHandle(locked);
        Loaded stub{name,id,nullptr,nullptr,doc["label"].toString(),glyph};
        if(existing<0)live.append(stub);else live[index]=stub;
        emit providersChanged();return true;
    }
    // Keep the provider resident for the lifetime of Qt's type and resource caches.
    auto library=valid?LoadLibraryExW(wide.c_str(),nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32):nullptr;
    CloseHandle(locked);
    if(!library)return false;
    if(isolated||qApp->platformName()=="offscreen")testImages.append(library);
    using Factory=QObject*(*)(const QString*,const QString*,QQmlApplicationEngine*,bool);
    using Connect=void(*)(QObject*,QWindow*,QSystemTrayIcon*);
    auto factory=reinterpret_cast<Factory>(GetProcAddress(library,"cineCreateV1"));
    auto connectHost=reinterpret_cast<Connect>(GetProcAddress(library,"cineAttachV1"));
    auto verify=reinterpret_cast<Check>(GetProcAddress(library,"cineCheckV1"));
    if(!factory||!connectHost||!verify)return false;
    const auto dataDir=profile+"/external/"+name;
    if(!QDir().mkpath(dataDir)||!local(dataDir,true))return false;
    std::unique_ptr<QObject> plugin;
    try{plugin.reset(factory(&dataDir,&folder,&engine,isolated));}catch(...){return false;}
    if(!plugin)return false;
    QQmlEngine::setObjectOwnership(plugin.get(),QQmlEngine::CppOwnership);
    // ABI v1 discovers the mount point by name during attach. Only the new
    // slot carries that temporary name. Existing slots and their panels stay alive.
    QVariant result;
    if(!QMetaObject::invokeMethod(window,"createAddonSlot",Q_RETURN_ARG(QVariant,result),
        Q_ARG(QVariant,QVariant(5+index)),Q_ARG(QVariant,QVariant::fromValue(plugin.get()))))return false;
    auto slot=result.value<QObject*>();
    if(!slot)return false;
    try{connectHost(plugin.get(),window,tray);}catch(...){delete slot;return false;}
    slot->setObjectName("addonContainer-"+name);
    Loaded row{name,id,plugin.release(),verify,doc["label"].toString(),glyph};
    if(existing<0)live.append(row);else live[index]=row;
    emit providersChanged();
    return true;
}
bool AddonManager::importFile(QString path,QByteArray expected,bool confirmed){
    auto fail=[&](QString why){say(why);return false;};
    QFile file(path);
    const auto header=headerFrom(file);
    auto doc=authenticate(header);
    if(doc.isEmpty()||(!expected.isEmpty()&&header!=expected))
        return fail("签名不正确、文件已变化或与本版不兼容。");
    const auto name=doc["id"].toString(),key="packages/"+name+"/";
    const bool restart=find(name)!=nullptr;
    if(forgotten.contains(name))return fail("请先重启完成移除，再重新加载。");
    auto old=settings.value(key+"current").toString();
    if(hashId(old)){
        const auto prev=authenticate(headerAt(base+"/"+old));
        if(prev["id"]==name&&prev["serial"].toInteger()>doc["serial"].toInteger())return fail("已安装更高版本。");
        if(prev["id"]==name&&prev["serial"]==doc["serial"]&&sha(header)!=old)return fail("同序号的签名包不一致。");
    }
    const auto staged=settings.value(key+"staged").toByteArray();
    if(!staged.isEmpty()&&staged!=header&&authenticate(staged)["serial"].toInteger()>=doc["serial"].toInteger())
        return fail("已准备相同或更新版本，请先重启。");
    if(!isolated&&!confirmed&&QMessageBox::question(window?QApplication::activeWindow():nullptr,"加载签名模组",
        QString("加载 %1（%2）？\n已验证 M&C 发行签名。此模组可在当前用户权限下运行本机代码。")
         .arg(doc["label"].toString()).arg(doc["serial"].toInteger()),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)
        return fail("已取消，未加载。");
    say("正在核对并解包…",true);
    if(!unpack(file,header,doc,base))return fail("文件校验或解包失败，保留原版本。");
    if(!workspaceKey(name).isEmpty()){
        const auto digest=sha(header);
        if(mounted==digest&&old==digest){say("当前已是此版本。");return true;}
        if(old!=digest&&hashId(old)&&!settings.value(key+"removed").toBool()&&!settings.value(key+"fault").toBool()){
            // The active provider owns its worker until the host actually exits.
            settings.setValue(key+"staged",header);
            settings.remove(key+"skipped");
            settings.sync();
            if(settings.status()!=QSettings::NoError)return fail("无法保存更新记录。");
            offers[name]=header;
            if(!updates.contains(name))updates<<name;
            say(doc["label"].toString()+" 更新已就绪，正常退出后切换。");return true;
        }
        settings.remove(key+"staged");settings.remove(key+"skipped");
        offers.remove(name);
        if(old!=digest)settings.setValue(key+"previous",mounted.isEmpty()?old:mounted);
        settings.setValue(key+"current",digest);
        settings.setValue(key+"removed",false);
        settings.setValue(key+"index",header);
        settings.remove(key+"fault");settings.remove(key+"loading");
        settings.sync();
        if(settings.status()!=QSettings::NoError)return fail("无法保存安装记录。");
        restoreSources();
        if(!updates.contains(name))updates<<name;
        say(doc["label"].toString()+" 已校验，重启后生效。");return true;
    }
    if(!restart&&!mount(sha(header),name))return fail("模组启动失败，请核对依赖和客户端版本。");
    // If several versions arrive before a restart, roll back to the last
    // version that actually ran, not another untried update.
    if(old!=sha(header)){
        for(const auto &p:live)if(p.id==name&&p.digest!=sha(header))old=p.digest;
        settings.setValue(key+"previous",old);
    }
    settings.setValue(key+"current",sha(header));
    settings.sync();
    if(settings.status()!=QSettings::NoError)return fail("无法保存模组记录。");
    const auto label=doc["label"].toString();
    offers.remove(name);
    for(const auto &p:live)if(p.id==name&&p.digest!=sha(header)){
        if(!updates.contains(name))updates<<name;
        say(label+" 更新已就绪，重启后生效。");return true;
    }
    if(auto *p=find(name);p&&!p->property("installed").toBool()&&!p->property("deploying").toBool())
        QMetaObject::invokeMethod(p,"setInstalled",Q_ARG(bool,true));
    if(auto *p=find(name);p&&p->property("failed").toBool())return fail(label+" 加载异常，请查看模组详情。");
    say(label+(find(name)?" 已加载。":" 已安装，首次打开时加载。"));
    return true;
}
void AddonManager::releaseTestImage(){
    while(!testImages.isEmpty())FreeLibrary(testImages.takeLast());
}
int AddonManager::check(QApplication &app,const QString &path){
    if(!isolated||path.isEmpty()||!importFile(path)||live.isEmpty())return 92;
    const auto first=live.first();
    return first.verify(first.plugin,&app);
}
#include "local_install.inc"
void AddonManager::unsubscribe(QString id){
    if(working||isolated||!sources.contains(id))return;
    if(QMessageBox::question(nullptr,"取消订阅","停止检查此模组的更新？已安装的版本和个人配置将保留。")!=QMessageBox::Yes)return;
    if(!workspaceKey(id).isEmpty())settings.setValue(packageKey(id)+"unsubscribed",true);
    settings.remove("sources/"+id);settings.remove("indexes/"+id);
    sources.remove(id);settings.sync();
    if(!settings.contains(packageKey(id)+"staged"))offers.remove(id);
    say("已取消订阅。");
}
void AddonManager::restoreSubscription(QString id){
    if(working||isolated||!bundles.contains(id)||workspaceFeed(id).isEmpty()
       ||settings.contains("sources/"+id)||settings.value(packageKey(id)+"removed").toBool())return;
    settings.remove(packageKey(id)+"unsubscribed");
    restoreSources();
    if(!sources.contains(id)||settings.status()!=QSettings::NoError){say("无法恢复预装模组订阅。");return;}
    refresh(id);
}
void AddonManager::forget(QString id){
    if(working||isolated||!validId(id))return;
    auto *plugin=find(id);
    if(!plugin||plugin->property("installed").toBool()||plugin->property("deploying").toBool())return;
    if(QMessageBox::question(nullptr,"移除模组记录","重启后不再加载此模组，同时取消其订阅。保留个人配置。")!=QMessageBox::Yes)return;
    settings.remove("packages/"+id);
    if(settings.value("selected").toString()==id)settings.remove("selected");
    settings.remove("sources/"+id);settings.remove("indexes/"+id);sources.remove(id);
    forgotten<<id;
    settings.sync();say("已移除记录，重启后生效。");
}
void AddonManager::subscribe(){
    if(working||isolated)return;
    bool ok=false;
    auto url=QInputDialog::getText(nullptr,"订阅模组","填写发布者提供的 HTTPS 订阅地址（.json）。启动时仅检查更新。",
        QLineEdit::Normal,{},&ok).trimmed();
    if(!ok||url.isEmpty())return;
    if(!indexUrl(QUrl(url,QUrl::StrictMode))){say("请输入不含账号、参数和片段的 HTTPS .json 地址。");return;}
    request(QUrl(url));
}
void AddonManager::refresh(QString id){
    if(working||isolated)return;
    if(!id.isEmpty()&&!sources.contains(id))return;
    background=false;
    queue=id.isEmpty()?sources.keys():QStringList{id};
    if(queue.isEmpty()){say("尚未订阅模组，可加载本地新版签名包。");return;}
    next();
}
void AddonManager::next(){
    if(queue.isEmpty())return;
    const auto id=queue.takeFirst();
    request(sources.value(id),{},background,id);
}
void AddonManager::request(QUrl url,QByteArray expected,bool silent,QString requiredId){
    if(isolated||!indexUrl(url))return;
    const bool index=expected.isEmpty();
    auto address=url;
    if(!index)address.setPath(url.path().chopped(5)+".csaddon");
    auto file=std::make_shared<QTemporaryFile>();
    if(!file->open()){say("无法准备模组下载。");return;}
    say(index?"正在检查订阅…":"正在下载签名包…",true);
    QNetworkRequest req(address);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(30000);
    auto *reply=network->get(req);
    reply->setReadBufferSize(512*1024);
    QTimer::singleShot(index?45000:600000,reply,&QNetworkReply::abort);
    auto flush=[file,reply,index](){
        auto data=reply->readAll();
        return file->size()+data.size()<=(index?MaxHeader:MaxArchive+MaxHeader+8)&&file->write(data)==data.size();
    };
    connect(reply,&QNetworkReply::readyRead,this,[reply,flush]{if(!flush())reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,flush,file,url,expected,index,silent,requiredId]{
        reply->deleteLater();
        if(reply->error()!=QNetworkReply::NoError||reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200||
           !flush()||!file->flush()||!file->seek(0)){say(requiredId+" 无法下载，请核对订阅地址和网络。");return;}
        if(!index){file->close();importFile(file->fileName(),expected,true);return;}
        const auto header=file->readAll();
        auto doc=authenticate(header);
        if(doc.isEmpty()){say(requiredId+" 订阅签名或兼容性验证失败。");return;}
        const auto id=doc["id"].toString(),label=doc["label"].toString();
        if((!requiredId.isEmpty()&&requiredId!=id)||(sources.values().contains(url)&&sources.value(id)!=url)){
            say("订阅标识不一致，请核对发布者。");return;
        }
        if(forgotten.contains(id)){say("请重启完成移除后再订阅。");return;}
        if(sources.contains(id)&&sources.value(id)!=url&&
            QMessageBox::question(nullptr,"更换订阅","替换 "+label+" 的现有订阅地址？")!=QMessageBox::Yes){
            say("保留原订阅。");return;
        }
        if(!silent&&reinstall.isEmpty()){
            sources.insert(id,url);
            if(!workspaceKey(id).isEmpty())settings.remove(packageKey(id)+"unsubscribed");
            settings.setValue("sources/"+id,url.toString());settings.setValue("indexes/"+id,header);settings.sync();
        }
        const auto key=packageKey(id);
        const auto current=settings.value(key+"current").toString();
        // Disabled workspaces and pending updates can have no live QObject.
        const bool installedWorkspace=!workspaceKey(id).isEmpty()&&!settings.value(key+"removed").toBool()
            &&!settings.value(key+"fault").toBool();
        if(hashId(current)&&(installedWorkspace||find(id)||slotIndex(id)>=0)){
            const auto raw=headerAt(base+"/"+current);
            const auto prev=authenticate(raw);
            if(sha(raw)==current&&prev["id"]==id&&prev["serial"].toInteger()>=doc["serial"].toInteger()){
                if(doc["serial"]==prev["serial"]&&header!=raw){say(label+" 同序号签名包不一致。");return;}
                if(!settings.contains(key+"staged"))offers.remove(id);
                say(label+" 已是最新版本");return;
            }
        }
        const auto staged=settings.value(key+"staged").toByteArray();
        if(!staged.isEmpty()&&authenticate(staged)["serial"].toInteger()>=doc["serial"].toInteger()){
            say(label+" 更新已就绪，正常退出后切换。");return;
        }
        if(reinstall==id&&bundles.contains(id)){
            QFile seed(bundles[id]);
            auto bundled=authenticate(headerFrom(seed));
            if(bundled["id"]==id&&bundled["serial"].toInteger()>doc["serial"].toInteger()){
                say("随附版本较新。");return;
            }
        }
        if(silent&&reinstall.isEmpty()&&settings.value(key+"skipped").toString()==sha(header)){
            say(label+" 保留回滚版本，可手动检查更新。");return;
        }
        offers[id]=header;
        const bool bundled=installedWorkspace&&bundles.contains(id)&&hashId(current)&&sources.value(id)==workspaceFeed(id);
        const auto version=doc["version"].toString(QString::number(doc["serial"].toInteger()));
        const auto notes=doc["notes"].toString().left(500);
        bool proceed=!reinstall.isEmpty()||(silent&&autoDownload()&&bundled);
        if(!proceed&&!silent){
            QMessageBox ask(QMessageBox::Question,"订阅模组",{},QMessageBox::Yes|QMessageBox::No);
            ask.setTextFormat(Qt::PlainText);
            ask.setText("下载 "+label+" v"+version+" 的签名包？\n"+notes+
                "\n已验证发行签名。此模组可在当前用户权限下运行本机代码。");
            ask.setDefaultButton(QMessageBox::No);
            proceed=ask.exec()==QMessageBox::Yes;
        }
        if(!proceed){say(label+" 有新版本，点击「检查更新」获取。");return;}
        if(!installedWorkspace||!tryPart(url,header,silent,id))request(url,header,silent,id);
    });
}
