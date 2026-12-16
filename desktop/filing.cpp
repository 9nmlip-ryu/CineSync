#include "organize.h"
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QStorageInfo>
#include <QUuid>
#include <QDateTime>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#include <stdio.h>
#endif

QString workKey(const QString &name,bool show,const QString &year){
    auto key=name.toLower().remove(QRegularExpression(R"([\s._・·,，:：!！?？()（）【】\[\]'’\-—])"));
    return (show?"series/":"film/")+key+(show?QString():"/"+year);
}
QString pathKey(const QString &path){
    return QString::fromLatin1(QCryptographicHash::hash(path.toCaseFolded().toUtf8(),QCryptographicHash::Sha256).toHex());
}
QString cleanName(QString name){
    name.replace(QRegularExpression(R"([<>:"/\\|?*\x00-\x1F])"),"_");
    name=name.trimmed().remove(QRegularExpression("[. ]+$"));
    if(name.contains(QRegularExpression("(?i)^(CON|NUL|AUX|PRN|COM[1-9]|LPT[1-9])(\\.|$)")))return {};
    return name;
}
QString destination(QSettings &prefs,const QVariantMap &r,const QString &task){
    if(!task.isEmpty())return task;
    const QStringList order={"work/"+pathKey(r["groupId"].toString())+"/target",
        "sort/category/"+r["category"].toString(),"sort/default"};
    for(auto &key:order){
        auto folder=prefs.value(key).toString().trimmed();
        if(!folder.isEmpty())return folder;
    }
    return {};
}
static bool physical(const QString &path){
    auto f=QFileInfo(path);
    return f.exists()&&!f.isSymLink()&&!f.isJunction()&&f.canonicalFilePath().compare(f.absoluteFilePath(),Qt::CaseInsensitive)==0;
}
Filing planFiling(const QVariantMap &r,QString root,QString folder,QString name,QString mode){
    Filing job;
    job.id=r["ident"].toInt();job.source=r["path"].toString();job.bytes=r["bytes"].toLongLong();
    job.mtime=r["modified"].toLongLong();job.mode=mode;
    auto fail=[&](QString reason){job.error=reason;return job;};
    auto fi=QFileInfo(job.source);
    if(root.isEmpty())return fail("未设置目标，仅入库");
    root=QDir::cleanPath(QDir::fromNativeSeparators(root));
    if(!QDir::isAbsolutePath(root)||!physical(root)||!QFileInfo(root).isDir())return fail("目标不可用");
    if(!physical(job.source))return fail("源文件离线或为链接");
    auto ep=r["ep"].toString(),season=ep.section("E",0,0).mid(1);
    auto expand=[&](QString s){
        const auto title=r["work"].toString();
        s.replace("{类型}",cleanName(r["category"].toString())).replace("{片名}",cleanName(title))
         .replace("{年份}",r["year"].toString()).replace("{季度}",season.isEmpty()?QString():"Season "+season)
         .replace("{季集}",ep).replace("{画质}",r["quality"].toString()).replace("{原名}",fi.completeBaseName());
        return cleanName(s);
    };
    auto dir=root;
    for(auto part:QDir::fromNativeSeparators(folder).split('/',Qt::SkipEmptyParts)){
        if(part=="."||part==".."||part.contains(':'))return fail("目录模板不能包含上级目录或盘符");
        auto value=expand(part);
        if(value.isEmpty())continue;
        dir=QDir(dir).filePath(value);
        if(QFileInfo::exists(dir)&&(!physical(dir)||!QFileInfo(dir).isDir()))return fail("目标含链接或同名文件");
    }
    const QString stem=expand(name);
    if(stem.isEmpty()||(name+folder).contains(QRegularExpression(R"(\{(?!(类型|片名|年份|季度|季集|画质|原名)\})[^{}]+\})")))return fail("请检查命名模板");
    auto add=[&](QFileInfo file){
        job.from<<file.absoluteFilePath();
        job.to<<QDir(dir).filePath(stem+file.fileName().mid(fi.completeBaseName().size()));
    };
    add(fi);job.target=job.to.first();
    if(job.source.compare(job.target,Qt::CaseInsensitive)==0)return fail("已在目标位置");
    static const QStringList subs={"srt","ass","ssa","vtt","sup","sub","idx","mka","ac3","dts","flac","aac"};
    for(const auto &s:fi.dir().entryInfoList(QDir::Files|QDir::NoSymLinks)){
        if(subs.contains(s.suffix().toLower())&&s.fileName().startsWith(fi.completeBaseName()+".",Qt::CaseInsensitive))add(s);
    }
    for(const auto &to:job.to)if(QFileInfo::exists(to))return fail("目标已存在，保留原文件");
    const bool same=QStorageInfo(fi.absolutePath()).device()==QStorageInfo(root).device();
    if(mode=="auto")job.mode=same?"link":"copy";
    if(job.mode=="link"&&!same)return fail("硬链接需要同一卷");
    return job;
}
static QByteArray digest(const QString &path,const std::shared_ptr<std::atomic_bool> &stop){
    QFile f(path);
    if(!f.open(QFile::ReadOnly))return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while(!f.atEnd()){
        if(stop->load())return {};
        auto block=f.read(1024*1024);
        if(block.isEmpty())return {};
        hash.addData(block);
    }
    return hash.result();
}
QString executeFiling(const Filing &j,const std::shared_ptr<std::atomic_bool> &stop){
    if(!j.error.isEmpty())return j.error;
    if(j.from.isEmpty()||j.from.size()!=j.to.size())return "无可整理文件";
    auto src=QFileInfo(j.source);
    if(!physical(j.source)||src.size()!=j.bytes||src.lastModified().toMSecsSinceEpoch()!=j.mtime)return "源文件已变更";
    QString dir=QFileInfo(j.target).absolutePath();
    if(!QDir().mkpath(dir)||!physical(dir))return "目标无法创建";
    for(auto &dest:j.to)if(QFileInfo::exists(dest))return "目标已存在，已跳过";
    QStringList staged;
    auto fail=[&](QString msg){for(auto &path:staged)QFile::remove(path);return msg;};
    auto wide=[](const QString &p){return QDir::toNativeSeparators(p).toStdWString();};
    QList<QPair<qint64,qint64>> stamps;
    for(auto &p:j.from){
        QFileInfo f(p);
        if(stop->load()||!physical(p))return fail("暂停或文件不可用");
        stamps.append({f.size(),f.lastModified().toMSecsSinceEpoch()});
        auto tmp=dir+"/.cinesync-"+QUuid::createUuid().toString(QUuid::Id128)+".part";
        if(j.mode=="link"){
#ifdef Q_OS_WIN
            if(!CreateHardLinkW(wide(tmp).c_str(),wide(p).c_str(),nullptr))return fail("卷不支持硬链接，请改用复制");
#else
            if(::link(QFile::encodeName(p),QFile::encodeName(tmp))!=0)return fail("卷不支持硬链接，请改用复制");
#endif
            staged<<tmp;
        }else{
            QFile in(p),out(tmp);
            if(!in.open(QFile::ReadOnly)||!out.open(QFile::WriteOnly|QFile::NewOnly))return fail("无法读写文件");
            staged<<tmp;
            bool ok=true;
            while(!in.atEnd()){
                auto block=in.read(1024*1024);
                if(block.isEmpty()||stop->load()||out.write(block)!=block.size()){ok=false;break;}
            }
            ok=ok&&out.flush();out.close();in.close();
            if(!ok)return fail("已暂停或复制失败，源文件保留");
            auto h=digest(p,stop);
            if(h.isEmpty()||h!=digest(tmp,stop))return fail("校验未完成，源文件保留");
        }
    }
    auto unchanged=[&](int i){
        QFileInfo f(j.from[i]);
        return physical(j.from[i])&&f.size()==stamps[i].first&&f.lastModified().toMSecsSinceEpoch()==stamps[i].second;
    };
    for(int i=0;i<j.from.size();i++)if(!unchanged(i)||stop->load())return fail("文件已变动或整理暂停");
    for(int i=staged.size()-1;i>=0;--i){
#ifdef Q_OS_WIN
        if(!MoveFileW(wide(staged[i]).c_str(),wide(j.to[i]).c_str()))return fail("目标冲突，源文件保留");
#else
        if(::renamex_np(QFile::encodeName(staged[i]),QFile::encodeName(j.to[i]),RENAME_EXCL)!=0)return fail("目标冲突，源文件保留");
#endif
        staged.removeLast();
    }
    if(j.mode=="move"){
        for(int i=j.from.size()-1;i>=0;--i){
            if(!unchanged(i)||!QFile::moveToTrash(j.from[i]))return "已复制，源文件未全部移入回收站，请核对";
        }
    }
    return {};
}
