#include "desktop.h"
#include <QGuiApplication>
#include <QClipboard>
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
    if(!manual&&!installed("library")&&!installed("sync"))return finish("网页功能未启用");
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
    if(!live.exists()&&!foreign(QFileInfo(backup))&&read(backup+"/"+tag)==marker)
        QDir().rename(backup,target);
    if(foreign(QFileInfo(target)))return finish("扩展目录是链接，未写入");
    if(live.exists()){
        if(foreign(QFileInfo(live.filePath(tag)))||read(live.filePath(tag))!=marker)
            return finish("固定目录包含非托管文件，已保留，请检查");
        const auto current=QJsonDocument::fromJson(read(live.filePath("manifest.json"))).object()["version"].toString();
        if(QVersionNumber::fromString(current)>QVersionNumber::fromString(version))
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
    return finish(existing?"已更新到 "+version+" · 浏览器空闲后重载":"已准备 "+version+" · 首次使用请加载固定目录",true);
}

void Desktop::openExtension() {
    if(!QDir(extensionPath()).exists()&&!syncExtension(true))return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(extensionPath()));
}

bool Desktop::prepareBrowserExtension(const QString &browser) {
    if(browser!="Chrome"&&browser!="Edge")return false;
    if(!syncExtension(true))return false;
    const bool edge=browser=="Edge";
    const QString page=edge?"edge://extensions/":"chrome://extensions/";
    const QString folder=QDir::toNativeSeparators(extensionPath());
    bool started=false;
    const bool test=QCoreApplication::instance()->property("extensionSetupTest").toBool()
        ||QCoreApplication::instance()->property("offlineArtwork").toBool();
    if(!test){
        QGuiApplication::clipboard()->setText(folder);
#ifdef Q_OS_WIN
        const QString suffix=edge?"/Microsoft/Edge/Application/msedge.exe":"/Google/Chrome/Application/chrome.exe";
        for(auto variable:{"ProgramFiles","ProgramFiles(x86)","LOCALAPPDATA"}){
            const auto prefix=qEnvironmentVariable(variable);
            if(prefix.isEmpty())continue;
            QFileInfo program(prefix+suffix);
            if(program.isFile()&&QProcess::startDetached(program.absoluteFilePath(),{page})){started=true;break;}
        }
#elif defined(Q_OS_MACOS)
        started=QProcess::startDetached("/usr/bin/open",{"-a",edge?"Microsoft Edge":"Google Chrome",page});
#endif
    }
    browserStatus=(started?QString("已请求打开 %1，若未跳转请手动打开 ").arg(browser):QString("请手动打开 "))
        +page+"\n已复制目录路径。启用开发者模式，点击「加载解压缩的扩展」，粘贴路径并选定目录。\n"+folder;
    emit extensionChanged();
    return true;
}
