#include "desktop.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QBuffer>
#include <QImage>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#else
#include <QFileIconProvider>
#endif
#include <QProcess>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QVersionNumber>

namespace {
QByteArray read(const QString &path) {
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)||f.size()>2*1024*1024)return {};
    return f.readAll();
}
bool foreign(const QFileInfo &f) {
    return f.isSymLink()||f.isJunction();
}
}

QString Desktop::extensionPath() const {
    QDir base(home);
    // Production uses the app family's stable folder. Test/demo profiles stay
    // inside their temporary directory and never touch an installed extension.
    if(base.dirName()=="CineSync Native")base.cdUp();
    return base.filePath("BrowserExtension");
}

bool Desktop::syncExtension(bool manual) {
    auto finish=[this](const QString &message,bool ok=false){
        browserStatus=message;emit extensionChanged();return ok;
    };
    if(!manual&&!prefs.value("extensionAuto",true).toBool())return finish("已关闭随客户端更新");
    if(!manual&&!workspace()&&!installed("sync"))return finish("网页功能未启用");
    const QString target=extensionPath();
    QLockFile lock(target+".lock");
    if(!lock.tryLock())return finish("扩展目录正被使用，请稍后重试");
    const QDir bundle(":/browser");
    const auto files=bundle.entryList(QDir::Files);
    const auto manifest=QJsonDocument::fromJson(read(bundle.filePath("manifest.json"))).object();
    const auto version=manifest["version"].toString();
    if(version.isEmpty()||!files.contains("local-update.js"))return finish("客户端缺少内置扩展");
    const QDir live(target);
    const auto marker=QByteArray("CineSync Browser Extension 1\n");
    const auto tag=QStringLiteral("cinesync-managed.txt");
    const auto backup=target+".previous";
    bool renumber=false;
    if(!live.exists()&&!foreign(QFileInfo(backup))&&read(backup+"/"+tag)==marker)
        QDir().rename(backup,target);
    if(foreign(QFileInfo(target)))return finish("扩展目录是链接，未写入");
    if(live.exists()){
        if(foreign(QFileInfo(live.filePath(tag)))||read(live.filePath(tag))!=marker)
            return finish("固定目录包含非托管文件，已保留，请检查");
        const auto previous=QJsonDocument::fromJson(read(live.filePath("manifest.json"))).object();
        const auto current=previous["version"].toString();
        // A reinstall can leave the managed folder behind. Only an explicit
        // load/repair may reset the known pre-1.2 numbering for this extension.
        renumber=manual&&(version.startsWith("1.2.")||version.startsWith("1.3."))&&(current=="2.9.0"||current=="2.9.1")
            &&!manifest["key"].toString().isEmpty()&&previous["key"]==manifest["key"];
        if(!renumber&&QVersionNumber::fromString(current)>QVersionNumber::fromString(version))
            return finish("已保留更新的扩展 "+current,true);
        bool same=true;
        for(const auto &f:files){
            const auto dest=live.filePath(f);
            if(foreign(QFileInfo(dest)))return finish("扩展文件是链接，未写入");
            if(read(dest)!=read(bundle.filePath(f)))same=false;
        }
        if(same)return finish("固定目录已就绪 · "+version,true);
    }
    QTemporaryDir stage(target+".new-XXXXXX");
    if(!stage.isValid())return finish("无法准备扩展目录");
    for(const auto &name:files+QStringList{tag}){
        const auto bytes=name==tag?marker:read(bundle.filePath(name));
        QFile file(stage.filePath(name));
        if(bytes.isEmpty()||!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)||
           file.write(bytes)!=bytes.size()||!file.flush())return finish("写入扩展失败，保留原版");
        file.close();
        if(read(file.fileName())!=bytes)return finish("扩展文件校验失败，保留原版");
    }
    const bool existing=live.exists();
    if(existing){
        // Never recursively delete a directory a user may have edited.
        if(QFileInfo::exists(backup)){
            if(foreign(QFileInfo(backup))||read(backup+"/"+tag)!=marker||
               !QDir().rename(backup,backup+"-"+QUuid::createUuid().toString(QUuid::Id128)))
                return finish("上次备份不可移动，未更改扩展");
        }
        if(!QDir().rename(target,backup))return finish("扩展目录被占用，关闭浏览器后请重试");
    }
    if(!QDir().rename(stage.path(),target)){
        if(existing&&!QDir().rename(backup,target))return finish("未能恢复目录，请关闭浏览器后重新检查");
        return finish("扩展更新失败，已保留旧版");
    }
    stage.setAutoRemove(false);
    if(renumber)return finish("已准备扩展 "+version+"，请在浏览器中移除旧副本并重新加载固定目录",true);
    return finish(existing?"已更新到 "+version+" · 浏览器空闲后重载":"已准备 "+version+" · 首次使用请加载固定目录",true);
}

void Desktop::openExtension() {
    if(!QDir(extensionPath()).exists()&&!syncExtension(true))return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(extensionPath()));
}

namespace {
bool extensionDryRun(){
    const auto app=QCoreApplication::instance();
    return app->property("extensionSetupTest").toBool()||app->property("offlineArtwork").toBool();
}

QString browserFile(const QString &browser){
    if(browser!="Chrome"&&browser!="Edge")return {};
#ifdef Q_OS_WIN
    const bool edge=browser=="Edge";
    const QString executable=edge?"msedge.exe":"chrome.exe";
    const QString suffix=edge?"/Microsoft/Edge/Application/":"/Google/Chrome/Application/";
    for(auto variable:{"ProgramFiles","ProgramFiles(x86)","LOCALAPPDATA"}){
        const auto prefix=qEnvironmentVariable(variable);
        if(!prefix.isEmpty()&&QFileInfo(prefix+suffix+executable).isFile())return prefix+suffix+executable;
    }
    for(auto hive:{"HKEY_CURRENT_USER","HKEY_LOCAL_MACHINE"}){
        const QSettings key(QString(hive)+"\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"+executable,QSettings::NativeFormat);
        const QFileInfo file(key.value("Default").toString().remove('"'));
        if(file.isAbsolute()&&!file.fileName().compare(executable,Qt::CaseInsensitive)&&file.isFile())
            return file.absoluteFilePath();
    }
#elif defined(Q_OS_MACOS)
    const QString app=browser=="Edge"?"Microsoft Edge.app":"Google Chrome.app";
    for(const QString &dir:QStringList{"/Applications/",QDir::homePath()+"/Applications/"})
        if(QFileInfo(dir+app).isDir())return dir+app;
#endif
    return {};
}

QString browserIcon(const QString &file){
    if(file.isEmpty())return {};
    static QHash<QString,QString> cache;
    if(cache.contains(file))return cache.value(file);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
#ifdef Q_OS_WIN
    HICON handle=nullptr;
    if(ExtractIconExW(QDir::toNativeSeparators(file).toStdWString().c_str(),0,&handle,nullptr,1)!=1||!handle)
        return {};
    const auto image=QImage::fromHICON(handle);
    DestroyIcon(handle);
#else
    const auto image=QFileIconProvider().icon(QFileInfo(file)).pixmap(64,64).toImage();
#endif
    if(!image.isNull()&&image.save(&buffer,"PNG"))
        cache[file]="data:image/png;base64,"+QString::fromLatin1(png.toBase64());
    return cache.value(file);
}

QString browserPage(const QString &browser){
    if(browser=="Edge")return "edge://extensions/";
    if(browser=="Chrome")return "chrome://extensions/";
    return {};
}

bool showBrowser(const QString &browser){
    if(extensionDryRun())return false;
    const auto file=browserFile(browser);
    if(file.isEmpty())return false;
#ifdef Q_OS_WIN
    return QProcess::startDetached(file,{browserPage(browser)});
#elif defined(Q_OS_MACOS)
    return QProcess::startDetached("/usr/bin/open",{"-a",file,browserPage(browser)});
#else
    return false;
#endif
}
}

QVariantMap Desktop::extensionInfo()const{
    QVariantList list;
    for(QString name:{"Edge","Chrome"}){
        const auto file=browserFile(name);
        QVariantMap row{{"key",name},{"found",!file.isEmpty()},{"icon",browserIcon(file)}};
        if(!file.isEmpty()&&!list.isEmpty()&&!list.first().toMap()["found"].toBool())list.prepend(row);
        else list.append(row);
    }
    const QString path=extensionPath();
    auto version=[](const QString &file){
        const QString v=QJsonDocument::fromJson(read(file)).object()["version"].toString();
        return QVersionNumber::fromString(v).toString();
    };
    const auto manifest=path+"/manifest.json";
    const bool managed=!foreign(QFileInfo(path))&&!foreign(QFileInfo(path+"/cinesync-managed.txt"))&&
        read(path+"/cinesync-managed.txt")=="CineSync Browser Extension 1\n"&&!foreign(QFileInfo(manifest));
    return {{"browsers",list},{"bundled",version(":/browser/manifest.json")},
            {"local",managed?version(manifest):QString()}};
}

bool Desktop::copyExtensionPath(){
    if(!syncExtension(true))return false;
    if(!extensionDryRun())QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(extensionPath()));
    return true;
}

bool Desktop::manageBrowserExtension(const QString &browser){
    const auto page=browserPage(browser);
    if(page.isEmpty())return false;
    const bool started=showBrowser(browser);
    browserStatus=started?"已请求打开 "+page:"请在浏览器地址栏打开 "+page;
    emit extensionChanged();
    return started;
}

bool Desktop::prepareBrowserExtension(const QString &browser) {
    const auto page=browserPage(browser);
    if(page.isEmpty()||!copyExtensionPath())return false;
    const bool started=showBrowser(browser);
    browserStatus=(started?QString("已请求打开 "):QString("请在浏览器地址栏打开 "))+page+
        "。目录路径已复制，在开发者模式下点击「加载已解压的扩展」，粘贴路径即可。";
    emit extensionChanged();
    return true;
}
