#include "version.h"
#include "desktop.h"
#include "update_window.h"
#include <QApplication>
#include <QPushButton>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QDesktopServices>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QDateTime>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QEventLoop>
#include <QFile>
#include <QtConcurrentRun>
#include <QtCore/private/qzipreader_p.h>
#include <openssl/evp.h>
#include <memory>

namespace {
constexpr auto version=CINESYNC_VERSION;
constexpr auto feed="https://raw.githubusercontent.com/9nmlip-ryu/CineSync/updates/win-x64/";
constexpr auto releasePublicKey="ftvtbaH2+s9FDgW6MxkFccmyHV5R2hgeAwp9uKQZKPY=";
constexpr qint64 maxBytes=400ll*1024*1024;
QString packageRoot(QString dir){
    QDir folder(dir);
    if(folder.dirName()=="app"&&folder.cdUp()&&folder.exists("MnC.exe"))return folder.absolutePath();
    return dir;
}
QString digest(const QByteArray &b){return QString::fromLatin1(QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex());}
QList<int> versionParts(QString text){
    static QRegularExpression format(R"(^(\d{1,6})\.(\d{1,6})\.(\d{1,6})(?:-(alpha|beta|rc)\.(\d{1,6})(?:\.(\d{1,6}))?)?$)");
    auto m=format.match(text);if(!m.hasMatch())return {};
    return {m.captured(1).toInt(),m.captured(2).toInt(),m.captured(3).toInt(),int(QStringList{"alpha","beta","rc",""}.indexOf(m.captured(4))),m.captured(5).toInt(),m.captured(6).toInt()};
}
// Both feeds carry a numeric version. Comparing an installed beta against
// "X.Y.Z-beta.1" would offer the same beta on every check.
bool hasUpdate(const QString &remote,bool installedBeta,const QString &channel,int revision=0){
    if(remote==version)return (installedBeta&&channel=="stable")||
        (channel==(installedBeta?"beta":"stable")&&revision>CINESYNC_DESKTOP_REVISION);
    return versionParts(remote)>versionParts(version);
}
bool safe(QString rel){
    if(rel.isEmpty()||rel.size()>200||rel.contains('\\')||rel.contains(':')||rel.contains(QChar(0)))return false;
    for(auto part:rel.split('/'))if(part.isEmpty()||part=="."||part==".."||safeFileName(part)!=part)return false;
    return true;
}
void require(bool valid,QString error){if(!valid)throw error;}
constexpr auto retryableFailure="暂时无法连接更新服务，请稍后重试";
constexpr auto cancelled="已取消";
int nextDelay(bool transient,int failures){
    return transient&&failures>0&&failures<6?300*(1<<failures):86400;
}
bool updateDue(qint64 now,qint64 next,qint64 lastAttempt){
    // A backward clock adjustment must not postpone the check for weeks.
    return now>=next||lastAttempt>now+300||next>now+86400;
}
// before and total only place this file within the whole download on the progress bar.
QByteArray download(const QUrl &url,qint64 limit,UpdateProgress *watch=nullptr,qint64 before=0,qint64 total=0){
    require(!watch||!watch->stop,cancelled);
    if(url.isLocalFile()){
        QFile file(url.toLocalFile());require(file.open(QFile::ReadOnly)&&file.size()<=limit,"无法读取更新文件");return file.read(limit);
    }
    const QUrl origin(feed);
    require(url.isValid()&&url.scheme()=="https"&&url.host()==origin.host()&&url.port()==-1&&
        url.userInfo().isEmpty()&&!url.hasQuery()&&!url.hasFragment()&&url.path().startsWith(origin.path()),
        "更新地址不受信任");
    QNetworkAccessManager network;
    QNetworkRequest request(url);request.setTransferTimeout(20000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::AlwaysNetwork);
    request.setRawHeader("Cache-Control","no-cache");
    auto reply=network.get(request);reply->setReadBufferSize(1024*1024);
    QEventLoop loop;QByteArray data;
    QObject::connect(reply,&QNetworkReply::readyRead,&loop,[&]{
        data+=reply->readAll();if(data.size()>limit)reply->abort();
        if(watch&&total)watch->report(UpdateProgress::Download,before+data.size(),total);
    });
    QTimer cancel;
    if(watch){
        QObject::connect(&cancel,&QTimer::timeout,&loop,[&]{if(watch->stop)reply->abort();});
        cancel.start(100);
    }
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    if(!reply->isFinished())loop.exec();
    require(!watch||!watch->stop,cancelled);
    // Versioned raw URLs are direct. Never follow a redirect to a different update source.
    require(!reply->attribute(QNetworkRequest::RedirectionTargetAttribute).isValid(),"更新地址意外跳转");
    const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    require(data.size()<=limit,"更新文件过大");
    if(status==408||status==429||status>=500||
       (status==0&&reply->error()!=QNetworkReply::NoError&&reply->error()!=QNetworkReply::SslHandshakeFailedError))
        throw QString::fromUtf8(retryableFailure);
    require(!total||status!=200||reply->error()==QNetworkReply::NoError,"下载中断，请检查网络后重试");
    require(reply->error()==QNetworkReply::NoError&&status==200,"更新请求失败或内容不可用");
    return data;
}
QJsonObject validate(QByteArray data,QByteArray signature,QString channel,QByteArray key){
    auto sig=QJsonDocument::fromJson(signature).object();
    auto bytes=QByteArray::fromBase64(sig["sig"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    require(sig["key"]=="cinesync-release-20261217"&&bytes.size()==64&&key.size()==32,"签名格式不正确");
    auto pub=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,reinterpret_cast<const uchar*>(key.constData()),32);
    auto ctx=EVP_MD_CTX_new();
    bool ok=pub&&ctx&&EVP_DigestVerifyInit(ctx,nullptr,nullptr,nullptr,pub)==1&&
        EVP_DigestVerify(ctx,reinterpret_cast<const uchar*>(bytes.constData()),64,reinterpret_cast<const uchar*>(data.constData()),data.size())==1;
    EVP_MD_CTX_free(ctx);EVP_PKEY_free(pub);require(ok,"签名无效，已拒绝更新");
    auto manifest=QJsonDocument::fromJson(data).object();
    auto v=versionParts(manifest["version"].toString());
    require(manifest["product"]=="CineSync"&&manifest["edition"]=="desktop"&&manifest["platform"]=="win-x64"&&
        manifest["channel"]==channel&&!v.isEmpty()&&(channel=="beta"||v[3]==3),"版本或更新渠道不适用");
    if(manifest.contains("revision")){
        const int revision=manifest["revision"].toInt(-1);
        require(revision>=0&&revision<=999999,"无效修订号");
    }
    auto parts=manifest["components"].toObject();
    QSet<QString> names;static QRegularExpression sha("^[a-f0-9]{64}$");
    for(auto name:parts.keys()){
        auto part=parts[name].toObject(),files=part["files"].toObject();QStringList hashes;
        require(QStringList{"app","runtime","native","launcher"}.contains(name)&&sha.match(part["sha256"].toString()).hasMatch()&&!files.isEmpty(),"组件格式无效");
        for(auto path:files.keys()){
            auto lower=path.toLower();
            require(safe(path)&&!names.contains(lower)&&!lower.endsWith(".pyd")&&!lower.endsWith(".py")&&!lower.startsWith("runtime/")&&sha.match(files[path].toString()).hasMatch(),"更新文件无效或属于旧架构");
            names<<lower;hashes<<path+"\t"+files[path].toString();
        }
        require(digest(hashes.join('\n').toUtf8())==part["digest"].toString(),"组件摘要不一致");
    }
    // Releases up to 1.5.1 carry the former name. Their manifest must still be readable, or
    // the check for updates would fail as long as one of them is the newest.
    const QString client=names.contains("mnc.exe")?"MnC.exe":"CineSync.exe";
    const bool compact=names.contains(client.toLower())&&names.contains("app/"+client.toLower())&&names.contains("app/qt6core.dll");
    require(compact||(names.contains("cinesyncnative.exe")&&names.contains("qt6core.dll")),"此更新不适用于 Qt 原生客户端");
    if(compact&&parts.contains("launcher")){
        // Older updaters require these two aliases at the root. Modern clients
        // already have both signed originals and needn't fetch the duplicates.
        const auto aliases=parts["launcher"].toObject()["files"].toObject();
        const auto app=parts["app"].toObject()["files"].toObject();
        const auto runtime=parts["runtime"].toObject()["files"].toObject();
        require(aliases.size()==2&&aliases.contains("CineSyncNative.exe")&&aliases.contains("Qt6Core.dll")&&
                aliases["CineSyncNative.exe"]==app[client]&&aliases["Qt6Core.dll"]==runtime["app/Qt6Core.dll"],
                "旧版兼容入口与主程序不一致");
        parts.remove("launcher");
        manifest["components"]=parts;
    }
    return manifest;
}
QString install(const QUrl &base,const QJsonObject &manifest,const QString &app,UpdateProgress *watch=nullptr){
    const auto tell=[&](UpdateProgress::Step step,qint64 done=0,qint64 total=0){
        require(!watch||!watch->stop,cancelled);
        if(watch)watch->report(step,done,total);
    };
    QTemporaryDir stage(QFileInfo(app).absolutePath()+"/CineSync-"+manifest["version"].toString()+"-XXXXXX");
    require(stage.isValid(),"更新目录不可写");
    QByteArray index="CineSync/1\n";
    auto components=manifest["components"].toObject();
    // Which parts are already here decides how much there is to fetch.
    tell(UpdateProgress::Compare);
    QSet<QString> present;qint64 total=0,fetched=0,count=0,ready=0;
    for(auto name:components.keys()){
        auto comp=components[name].toObject(),files=comp["files"].toObject();
        bool reuse=true;count+=files.size();
        for(auto path:files.keys()){
            tell(UpdateProgress::Compare);
            QFile f(app+"/"+path);
            if(!f.open(QIODevice::ReadOnly)||f.size()>maxBytes||digest(f.readAll())!=files[path].toString()){reuse=false;break;}
        }
        if(reuse)present<<name;
        else total+=comp["size"].toInteger();
    }
    for(auto name:components.keys()){
        auto comp=components[name].toObject(),files=comp["files"].toObject();
        const bool reuse=present.contains(name);
        QBuffer buffer;
        std::unique_ptr<QZipReader> archive;
        if(!reuse){
            auto rel=comp["url"].toString();
            require(safe(rel)&&!rel.contains('%')&&!rel.contains('?')&&!rel.contains('#'),"更新包地址无效");
            tell(UpdateProgress::Download,fetched,total);
            auto raw=download(base.resolved(QUrl(rel)),maxBytes,watch,fetched,total);
            fetched+=raw.size();
            require(comp["size"].toInteger(raw.size())==raw.size()&&digest(raw)==comp["sha256"].toString(),"更新包摘要不一致");
            buffer.setData(raw);buffer.open(QIODevice::ReadOnly);archive=std::make_unique<QZipReader>(&buffer);
            QSet<QString> seen;qint64 total=0;
            for(auto item:archive->fileInfoList()){
                if(item.isDir)continue;
                require(!item.isSymLink&&item.isFile,QString("更新包存在非常规文件 [entry] %1").arg(item.filePath.left(160)));
                require(files.contains(item.filePath)&&!seen.contains(item.filePath),
                        QString("更新包文件名与清单不一致 [path] %1").arg(item.filePath.left(160)));
                require(item.size>=0&&item.size<=maxBytes&&(total+=item.size)<=maxBytes*3,"更新包解压超出大小限制 [size]");
                seen<<item.filePath;
            }
            require(seen.size()==files.size(),"更新包缺少文件");
        }
        for(auto path:files.keys()){
            // Files are written between two downloads as well; the bar only moves on after the last.
            ++ready;
            if(fetched>=total)tell(UpdateProgress::Verify,ready,count);
            else require(!watch||!watch->stop,cancelled);
            QByteArray raw;
            if(reuse){
                QFile f(app+"/"+path);require(f.open(QIODevice::ReadOnly),"无法复用组件");raw=f.read(maxBytes);
            }else raw=archive->fileData(path);
            require(digest(raw)==files[path].toString(),"更新文件校验失败");
            index+=digest(raw).toLatin1()+"\t"+path.toUtf8()+"\n";
            QFile out(stage.filePath(path));QDir().mkpath(QFileInfo(out).absolutePath());
            require(out.open(QIODevice::NewOnly|QIODevice::WriteOnly)&&out.write(raw)==raw.size()&&out.flush(),"更新写入失败");
        }
    }
    const bool compact=QFileInfo::exists(stage.filePath("app/MnC.exe"));
    auto exe=stage.filePath(compact?"MnC.exe":"CineSyncNative.exe");
    QProcess probe;auto env=QProcessEnvironment::systemEnvironment();
    env.insert("QT_QPA_PLATFORM","offscreen");env.insert("QT_QUICK_BACKEND","software");probe.setProcessEnvironment(env);
    QStringList args{"--smoke"};
    if(manifest.contains("revision"))args<<"--verify-revision"<<QString::number(manifest["revision"].toInt());
    tell(UpdateProgress::Probe);
    probe.start(exe,args);
    bool finished=false;
    for(int waited=0;waited<25000&&!finished;waited+=250){
        finished=probe.waitForFinished(250)||probe.state()==QProcess::NotRunning;
        if(watch&&watch->stop){probe.kill();probe.waitForFinished(3000);throw QString(cancelled);}
    }
    require(finished&&probe.error()!=QProcess::FailedToStart&&probe.exitStatus()==QProcess::NormalExit&&probe.exitCode()==0,"新版自检失败，继续使用当前版本");
    if(!base.isLocalFile()){
        require(compact&&QFileInfo::exists(stage.filePath("app/MnC.Update.exe")),"此版本需要通过安装程序升级");
        QFile marker(stage.filePath(".cinesync-install"));
        require(marker.open(QFile::NewOnly|QFile::WriteOnly)&&marker.write(index)==index.size()&&marker.flush(),"更新记录写入失败");
        marker.close();
    }
    require(!watch||!watch->stop,cancelled);
    stage.setAutoRemove(false);
    // Watch the actual client process for startup acknowledgement and rollback.
    return compact?stage.filePath("app/MnC.exe"):exe;
}
// Keep each channel's payload and signature in a single response. A cache
// refresh between two GETs must not mix signatures from different releases.
QJsonObject branchManifest(const QByteArray &envelope,const QString &channel,const QByteArray &key){
    const auto doc=QJsonDocument::fromJson(envelope).object();
    const auto data=QByteArray::fromBase64(doc["body"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    require(doc.size()==3&&!data.isEmpty()&&data.size()<=1024*1024,"更新清单格式无效");
    const auto manifest=validate(data,envelope,channel,key);
    const auto parts=manifest["components"].toObject();
    const int revision=manifest["revision"].toInt();
    const auto ver=manifest["version"].toString()+(revision?"-r"+QString::number(revision):QString());
    require(parts.size()==2&&parts.contains("app")&&parts.contains("runtime"),"缺少更新组件");
    for(const auto &name:parts.keys()){
        const auto part=parts[name].toObject();
        const QString file=(channel=="beta"&&name=="app")?"beta-app":name;
        const QString path="v"+ver+"/CineSync-v"+ver+"-"+file+".zip";
        require(part["url"]==path&&part["size"].toInteger()>0&&part["size"].toInteger()<=maxBytes,
                "更新组件路径或大小无效");
    }
    return manifest;
}
QJsonObject loadRelease(const QUrl &base,const QString &channel,UpdateProgress *watch=nullptr){
    require(channel=="stable"||channel=="beta","更新渠道无效");
    auto envelope=download(base.resolved(QUrl(channel+".json")),2*1024*1024,watch);
    return branchManifest(envelope,channel,QByteArray::fromBase64(releasePublicKey));
}
}
bool releaseTest(QUrl base,QString old){
    if(!base.isLocalFile()&&base!=QUrl(feed))return false;
    if(!base.path().endsWith('/'))base.setPath(base.path()+"/");
    try{
        auto stable=loadRelease(base,"stable"),beta=loadRelease(base,"beta");
        require(stable["version"]==version&&beta["version"]==version,"测试版本或渠道不一致");
        QTemporaryDir temp;
        require(temp.isValid(),"无法创建测试目录");
        auto previous=temp.filePath("previous");
        if(old!="-"){
            QDir src(old);require(src.exists("CineSyncNative.exe")||src.exists("app/MnC.exe")||src.exists("app/CineSync.exe"),"未找到旧客户端");
            auto components=stable["components"].toObject();
            for(auto key:components.keys())for(auto path:components[key].toObject()["files"].toObject().keys()){
                if(!src.exists(path))continue;
                auto dest=previous+"/"+path;
                require(QDir().mkpath(QFileInfo(dest).absolutePath())&&QFile::copy(src.filePath(path),dest),"无法复制测试文件");
            }
        }
        if(!QFileInfo::exists(install(base,stable,previous)))return false;
        return beta["components"]==stable["components"]||QFileInfo::exists(install(base,beta,previous));
    }catch(const QString &e){qWarning()<<e;return false;}
}
bool updateTest(const QUrl &fixture){
    if(safe("../bin")||safe("sub/C:/app")||safe("x/./file")||safe("/a")||!safe("worker/app.dll"))return false;
    if(versionParts(version)>=versionParts("3.0.0"))return false;
    if(nextDelay(true,1)!=600||nextDelay(true,5)!=9600||nextDelay(true,6)!=86400||
       nextDelay(false,1)!=86400||updateDue(200,400,100)||!updateDue(400,400,100)||!updateDue(0,100000,5000))return false;
    if(!hasUpdate(version,false,"stable",CINESYNC_DESKTOP_REVISION+1)||
       hasUpdate(version,false,"stable",CINESYNC_DESKTOP_REVISION)||
       hasUpdate(version,false,"beta",CINESYNC_DESKTOP_REVISION+1))return false;
    if(hasUpdate(version,true,"beta")||hasUpdate(version,false,"stable")||
       !hasUpdate(version,true,"stable")||hasUpdate("0.0.1",true,"stable")||
       !hasUpdate("3.0.0",true,"beta"))return false;
    try{
        validate("{}",R"({"key":"cinesync-release-20261217","sig":"bad"})","stable",{});
        return false;
    }catch(const QString &){}
    {
        // Progress and cancelling sit beside the checks: a stopped job returns
        // nothing, and the window always names the state it is in.
        QTemporaryDir local;QFile part(local.filePath("part"));
        if(!local.isValid()||!part.open(QFile::WriteOnly)||part.write("part")!=4)return false;
        part.close();
        UpdateProgress watch;
        if(download(QUrl::fromLocalFile(part.fileName()),4,&watch)!="part")return false;
        watch.stop=true;
        try{download(QUrl::fromLocalFile(part.fileName()),4,&watch);return false;}
        catch(const QString &reason){if(reason!=cancelled)return false;}
        UpdateWindow window;
        auto headline=window.findChild<QLabel*>("updateHeadline");auto bar=window.findChild<QProgressBar*>();
        window.progress(UpdateProgress::Download,5*1024*1024,10*1024*1024);
        if(!headline->text().contains("5.0 / 10.0 MB")||bar->value()!=425)return false;
        window.progress(UpdateProgress::Verify,1,2);
        if(bar->value()!=900)return false;
        int chosen=0;
        window.state("更新没有完成","原因",-2);
        window.actions("重试",[&]{chosen=1;window.actions({},{},"取消",{});},"关闭",[&]{chosen=2;});
        auto retry=window.findChild<QPushButton*>("brand");retry->click();
        if(chosen!=1||!bar->isHidden()||!retry->isHidden())return false;
    }
    if(fixture.isEmpty())return true;
    // The test runner supplies a local, disposable release, signed with a one-off test key.
    if(!fixture.isLocalFile()||!fixture.host().isEmpty())return false;
    try{
        auto raw=download(fixture.resolved(QUrl("beta.json")),2*1024*1024);
        auto key=download(fixture.resolved(QUrl("test.pub")),32);
        auto manifest=branchManifest(raw,"beta",key);
        try{branchManifest(raw,"stable",key);return false;}catch(const QString &){}
        auto altered=QJsonDocument::fromJson(raw).object();
        altered["body"]=altered["body"].toString().replace(0,4,"AAAA");
        try{branchManifest(QJsonDocument(altered).toJson(),"beta",key);return false;}catch(const QString &){}
        for(const QString name:{"wrong-path","wrong-size"}){
            auto malformed=download(fixture.resolved(QUrl(name+".json")),2*1024*1024);
            try{branchManifest(malformed,"beta",key);return false;}catch(const QString &){}
        }
        QTemporaryDir local;
        if(!local.isValid())return false;
        UpdateProgress stopped;
        stopped.tell=[&](UpdateProgress::Step step,qint64,qint64){if(step==UpdateProgress::Verify)stopped.stop=true;};
        try{install(fixture,manifest,local.filePath("old"),&stopped);return false;}
        catch(const QString &reason){if(reason!=cancelled)return false;}
        if(!QDir(local.path()).isEmpty())return false;
        UpdateProgress watch;int reached=0;
        watch.tell=[&](UpdateProgress::Step step,qint64 done,qint64 total){
            if(int(step)<reached||done>total)reached=99;else reached=step;
        };
        auto target=install(fixture,manifest,local.filePath("old"),&watch);
        if(reached!=UpdateProgress::Probe)return false;
        return QFileInfo::exists(target);
    }catch(const QString &reason){qWarning()<<reason;return false;}
}
namespace {
QPointer<UpdateWindow> current;
// Remove only what this staging wrote, then the folders that are empty.
void discardStage(const QString &stage,const QMap<QString,QString> &expected){
    for(auto it=expected.cbegin();it!=expected.cend();++it){
        QFile file(stage+"/"+it.key());
        if(file.open(QFile::ReadOnly)&&digest(file.readAll())==it.value()){file.close();file.remove();}
    }
    QFile::remove(stage+"/.cinesync-install");
    QStringList folders;
    for(QDirIterator walk(stage,QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDirIterator::Subdirectories);walk.hasNext();)folders<<walk.next();
    std::sort(folders.begin(),folders.end(),[](const QString &x,const QString &y){return x.size()>y.size();});
    for(const auto &folder:std::as_const(folders))QDir().rmdir(folder);
    QDir().rmdir(stage);
}
void finishWindow(UpdateWindow *window,const QString &title,const QString &text,const QString &retry={},std::function<void()> again={}){
    window->abandon={};
    window->state(title,text,-2);
    const auto leave=[window]{window->hide();window->deleteLater();if(current==window)current=nullptr;};
    window->actions(retry,std::move(again),"关闭",leave,leave);
    window->bringForward();
}
// The question that used to follow the self-test, in the window that showed the progress.
void offerRestart(Desktop *desk,UpdateWindow *window,const QString &path,const QJsonObject &m){
    const auto stage=packageRoot(QFileInfo(path).absolutePath());
    QMap<QString,QString> expected;QByteArray canonical="CineSync/1\n";
    for(auto key:m["components"].toObject().keys()){
        auto files=m["components"].toObject()[key].toObject()["files"].toObject();
        for(auto name:files.keys()){
            expected.insert(name,files[name].toString());
            canonical+=files[name].toString().toLatin1()+"\t"+name.toUtf8()+"\n";
        }
    }
    QFile index(stage+"/.cinesync-install");
    const auto bytes=index.open(QFile::ReadOnly)?index.readAll():QByteArray();index.close();
    if(bytes!=canonical){
        discardStage(stage,expected);
        finishWindow(window,"更新没有完成","新版的文件记录与发布清单不一致，已放弃这次更新。当前版本没有改动。");return;
    }
    const auto online=[desk]{return desk->voice.online()||desk->room.online();};
    const auto drop=[=]{
        window->abandon={};window->hide();window->deleteLater();if(current==window)current=nullptr;
        discardStage(stage,expected);
    };
    window->abandon=[=]{discardStage(stage,expected);};
    window->state(QString("新版 %1 已通过校验和自检").arg(m["version"].toString()),online()
        ?"你正在语音或影厅中。选择退出后安装，会在你正常退出 M&C 时替换程序文件并重启。"
        :"现在会关闭 M&C，替换程序文件后自动重启。新版启动异常时恢复当前版本。",1000);
    window->actions(online()?"退出后安装":"立即更新并重启",[=]{
        window->abandon={};window->hide();window->deleteLater();if(current==window)current=nullptr;
        qApp->setProperty("upgradeIndex",digest(canonical));
        qApp->setProperty("upgradeHelper",expected["app/MnC.Update.exe"]);
        qApp->setProperty("stagedUpgrade",path);
        // Joining a call after the window opened must not end it.
        if(online())emit desk->toast("更新将在正常退出后安装并重启",true);
        else desk->endNow();
    },"这次不装",drop,drop);
    window->bringForward();
}
void fetchRelease(Desktop *desk,UpdateWindow *window,const QUrl &base,const QJsonObject &m){
    desk->setProperty("checking",true);
    auto watch=std::make_shared<UpdateProgress>();
    window->abandon=[watch]{watch->stop=true;};
    watch->tell=[at=QElapsedTimer(),last=-1,target=QPointer<UpdateWindow>(window),watching=std::weak_ptr(watch)](UpdateProgress::Step step,qint64 done,qint64 total)mutable{
        // Called from the worker for every network block: a few refreshes per second are enough.
        if(last==int(step)&&at.isValid()&&at.elapsed()<120&&done<total)return;
        last=int(step);at.start();
        QMetaObject::invokeMethod(qApp,[=]{
            const auto live=watching.lock();
            if(target&&live&&!live->stop)target->progress(step,done,total);
        },Qt::QueuedConnection);
    };
    window->progress(UpdateProgress::Compare,0,0);
    window->actions({},{},"取消更新",[watch,window]{
        watch->stop=true;
        window->state("正在取消","正在清理未完成的文件，当前版本没有改动。",-1);
        window->actions({},{},{},{});
    });
    window->bringForward();
    auto job=new QFutureWatcher<QStringList>(desk);
    QObject::connect(job,&QFutureWatcher<QStringList>::finished,desk,[=]{
        desk->setProperty("checking",false);job->deleteLater();
        const auto result=job->result();
        const bool stopped=watch->stop;watch->stop=true;
        if(result.size()==2)offerRestart(desk,window,result[1],m);
        else if(stopped)finishWindow(window,"已取消更新","未完成的文件已清理，当前版本没有改动。需要时可以重新下载。",
                                     "重新下载",[=]{fetchRelease(desk,window,base,m);});
        else finishWindow(window,"更新没有完成",result[0]+"。\n当前版本没有改动，可以继续使用。","重试",[=]{fetchRelease(desk,window,base,m);});
    });
    job->setFuture(QtConcurrent::run([=]()->QStringList{
        try{return {"ok",install(base,m,packageRoot(QCoreApplication::applicationDirPath()),watch.get())};}catch(const QString &s){return {s};}
    }));
}
void checkRelease(Desktop *desk,QSettings &prefs,const QString &channel,bool automatic){
    const QUrl base(feed);
    prefs.setValue("updates/attempt/"+channel,QDateTime::currentSecsSinceEpoch());
    desk->setProperty("checking",true);
    auto watch=std::make_shared<UpdateProgress>();
    UpdateWindow *window=nullptr;
    if(!automatic){
        current=window=new UpdateWindow;
        window->abandon=[watch]{watch->stop=true;};
        window->state("正在检查更新",QString("正在读取%1渠道的发布清单并验证签名。").arg(channel=="beta"?"测试版":"正式版"),-1);
        const auto cancel=[watch,window]{watch->stop=true;window->hide();window->deleteLater();if(current==window)current=nullptr;};
        window->actions({},{},"取消",cancel,cancel);
        window->bringForward();
    }
    auto w=new QFutureWatcher<QJsonObject>(desk);
    QObject::connect(w,&QFutureWatcher<QJsonObject>::finished,desk,[=,&prefs]{
        auto complete=qScopeGuard([desk]{desk->setProperty("checking",false);});
        w->deleteLater();auto m=w->result();
        // Cancelled by the person: neither a failure nor a completed check.
        if(watch->stop)return;
        const auto now=QDateTime::currentSecsSinceEpoch();
        const auto errors="updates/errors/"+channel;
        const bool transient=m.value("error").toString()==retryableFailure;
        const int failures=transient?qBound(1,prefs.value(errors).toInt()+1,6):0;
        prefs.setValue(errors,failures);
        if(!m.contains("error")){prefs.setValue("updates/last/"+channel,now);emit desk->updateOptionsChanged();}
        prefs.setValue("updates/next/"+channel,now+nextDelay(transient,failures));
        if(automatic&&(!prefs.value("updates/auto").toBool()||prefs.value("updates/channel",desk->betaBuild()?"beta":"stable").toString()!=channel))return;
        if(m.contains("error")||!hasUpdate(m["version"].toString(),desk->betaBuild(),channel,m["revision"].toInt())){
            if(automatic)return;
            if(m.contains("error"))finishWindow(window,"没能检查更新",m["error"].toString()+"。","重试",[=,&prefs]{
                window->hide();window->deleteLater();current=nullptr;
                checkRelease(desk,prefs,channel,false);
            });
            else finishWindow(window,"已是最新版本",QString("当前版本 %1，%2渠道没有更新的版本。").arg(version,channel=="beta"?"测试版":"正式版"));
            return;
        }
        const auto identity=m.value("version").toString()+"."+QString::number(m.value("revision").toInt());
        const auto shown="updates/notified/"+channel;
        if(automatic&&prefs.value(shown).toString()==identity)return;
        prefs.setValue(shown,identity);
        if(automatic){emit desk->toast("发现新版，请打开关于与更新",true);return;}
        const auto next=m["version"].toString();
        if(qApp->property("privateEdition").toBool()){
            finishWindow(window,QString("公开版 %1 已发布").arg(next),"此开发版需从相同渠道更新。");return;
        }
        if(!QFileInfo::exists(packageRoot(QCoreApplication::applicationDirPath())+"/.cinesync-install")){
            finishWindow(window,QString("新版 %1 已发布").arg(next),"当前目录没有安装记录。请使用安装器安装到固定目录，保留此副本。");return;
        }
        finishWindow(window,QString("发现新版 %1").arg(next),"只下载有变化的组件，校验并自检通过后再询问是否更新。",
                     "下载并校验",[=]{fetchRelease(desk,window,base,m);});
    });
    w->setFuture(QtConcurrent::run([=]()->QJsonObject{
        try{
            return loadRelease(base,channel,watch.get());
        }catch(const QString &s){return {{"error",s}};}
    }));
}
}
void updates(Desktop *desk,QSettings &prefs,bool automatic){
    if(!qApp->property("stagedUpgrade").toString().isEmpty()){
        if(!automatic)emit desk->toast("更新已准备好，将在正常退出后安装并重启",true);
        return;
    }
    if(!automatic&&current){current->bringForward();return;}
    if(desk->property("checking").toBool()||desk->property("updateDialog").toBool()){
        if(!automatic&&!desk->property("updateDialog").toBool())emit desk->toast("正在后台检查更新，请稍候再试",true);
        return;
    }
    QString channel=prefs.value("updates/channel",desk->betaBuild()?"beta":"stable").toString()=="beta"?"beta":"stable";
    if(!automatic){
        desk->setProperty("updateDialog",true);
        const auto finished=qScopeGuard([desk]{desk->setProperty("updateDialog",false);});
        QDialog d;d.setWindowTitle("关于与更新");d.setMinimumWidth(460);QFormLayout l(&d);
        l.addRow(new QLabel(QString("M&C  %1   ·   %2   ·   Qt %3").arg(version,desk->betaBuild()?"测试版":"正式版",qVersion())));
        auto folder=new QPushButton("打开当前版本目录");
        QObject::connect(folder,&QPushButton::clicked,&d,[]{
            QDesktopServices::openUrl(QUrl::fromLocalFile(packageRoot(QCoreApplication::applicationDirPath())));
        });
        l.addRow(folder);
        auto choice=new QComboBox;choice->addItems({"测试版","正式版"});choice->setCurrentIndex(channel=="beta"?0:1);
        auto autoCheck=new QCheckBox("每天检查一次，只提示");autoCheck->setChecked(prefs.value("updates/auto").toBool());
        l.addRow("更新来源",new QLabel("GitHub · CineSync / updates"));l.addRow("渠道",choice);l.addRow(autoCheck);
        l.addRow(new QLabel(qApp->property("privateEdition").toBool()
            ?"此开发版需单独升级，模组更新请前往模组管理。"
            :"验证发布者签名和文件摘要，在新目录自检，保留旧版供回退。"));
        auto btn=new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto save=btn->addButton("保存",QDialogButtonBox::ActionRole);btn->addButton("检查更新",QDialogButtonBox::AcceptRole)->setObjectName("brand");
        QObject::connect(save,&QPushButton::clicked,&d,[&]{d.done(2);});
        QObject::connect(btn,&QDialogButtonBox::accepted,&d,&QDialog::accept);QObject::connect(btn,&QDialogButtonBox::rejected,&d,&QDialog::reject);l.addRow(btn);
        auto outcome=d.exec();if(!outcome)return;
        channel=choice->currentIndex()==0?"beta":"stable";
        prefs.remove("updates/url");prefs.setValue("updates/channel",channel);prefs.setValue("updates/auto",autoCheck->isChecked());
        emit desk->updateOptionsChanged();
        if(outcome==2)return;
    }else if(!prefs.value("updates/auto").toBool()||!updateDue(QDateTime::currentSecsSinceEpoch(),prefs.value("updates/next/"+channel).toLongLong(),
                            prefs.value("updates/attempt/"+channel).toLongLong()))return;
    checkRelease(desk,prefs,channel,automatic);
}
