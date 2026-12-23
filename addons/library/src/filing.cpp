#include "titles.h"
#include "organize.h"
#include "caption_io.h"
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
#include <sys/stat.h>
#include <stdio.h>
#endif

QString workKey(const QString &name,bool show,const QString &year){
    // Asked for every entry on each refresh: compile the pattern once.
    static const QRegularExpression marks(R"([\s._・·,，:：!！?？()（）【】\[\]'’\-—])");
    const auto key=Titles::convert(name).toCaseFolded().remove(marks);
    return (show?"series/":"film/")+key+(show?QString():"/"+year);
}
QString pathKey(const QString &path){
    return QString::fromLatin1(QCryptographicHash::hash(path.toCaseFolded().toUtf8(),QCryptographicHash::Sha256).toHex());
}
QString cleanName(QString name){
    static const QRegularExpression forbidden(R"([<>:"/\\|?*\x00-\x1F])"),ending("[. ]+$"),
        device("(?i)^(CON|NUL|AUX|PRN|COM[1-9]|LPT[1-9])(\\.|$)");
    name.replace(forbidden,"_");
    name=name.trimmed().remove(ending);
    if(name.contains(device))return {};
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
FileStamp fileStamp(const QString &path){
    const QFileInfo f(path);
    if(!f.isFile()||!physical(path))return {};
    FileStamp stamp;
#ifdef Q_OS_WIN
    auto name=QDir::toNativeSeparators(path).toStdWString();
    auto handle=CreateFileW(name.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE)return {};
    BY_HANDLE_FILE_INFORMATION info{};
    const bool ok=GetFileInformationByHandle(handle,&info);
    CloseHandle(handle);
    if(!ok||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return {};
    stamp.volume=info.dwVolumeSerialNumber;
    stamp.inode=(quint64(info.nFileIndexHigh)<<32)|info.nFileIndexLow;
    stamp.links=info.nNumberOfLinks;
#else
    struct stat info{};
    if(::lstat(QFile::encodeName(path).constData(),&info)||!S_ISREG(info.st_mode))return {};
    stamp.volume=info.st_dev;stamp.inode=info.st_ino;stamp.links=info.st_nlink;
#endif
    stamp.bytes=f.size();stamp.modified=f.lastModified().toMSecsSinceEpoch();
    return stamp;
}

QHash<QString,QStringList> companionIndex(const QString &directory){
    static const QSet<QString> extensions={"srt","ass","ssa","vtt","sup","sub","idx","mka","ac3","dts","flac","aac"};
    QMultiHash<QString,QString> owners;
    QList<QFileInfo> sidecars;
    for(const auto &entry:QDir(directory).entryInfoList(QDir::Files|QDir::NoSymLinks)){
        const auto ext=entry.suffix().toLower();
        if(videoExtensions.contains(ext))owners.insert(entry.completeBaseName().toCaseFolded(),entry.absoluteFilePath());
        else if(extensions.contains(ext))sidecars<<entry;
    }
    for(const auto &sub:CaptionIO::subdirectories(directory)){
        if(sub==QDir(directory).absolutePath()||sub==directory)continue;
        const auto entries=QDir(sub).entryInfoList(QDir::Files|QDir::NoSymLinks);
        bool localVideo=false;
        for(const auto &f:entries)if(videoExtensions.contains(f.suffix().toLower()))localVideo=true;
        if(!localVideo)for(const auto &f:entries)if(CaptionIO::subtitle(f.fileName()))sidecars<<f;
    }
    QHash<QString,QStringList> result;
    for(const auto &file:sidecars){
        // Longest matching video stem wins. Identical titles with different
        // containers may share a subtitle; never move or delete it by inference.
        auto key=file.completeBaseName().toCaseFolded();
        while(!key.isEmpty()){
            const auto matches=owners.count(key);
            if(matches==1)result[owners.value(key)]<<file.absoluteFilePath();
            if(matches)break;
            const auto dot=key.lastIndexOf('.');
            if(dot<0)break;
            key.truncate(dot);
        }
    }
    return result;
}
QStringList relatedFiles(const QString &path){
    const QFileInfo video(path);
    return companionIndex(video.absolutePath()).value(video.absoluteFilePath());
}

static bool exclusiveMove(const QString &from,const QString &to){
#ifdef Q_OS_WIN
    return MoveFileW(QDir::toNativeSeparators(from).toStdWString().c_str(),QDir::toNativeSeparators(to).toStdWString().c_str());
#else
    return ::renamex_np(QFile::encodeName(from),QFile::encodeName(to),RENAME_EXCL)==0;
#endif
}
Filing planFiling(const QVariantMap &r,QString root,QString folder,QString name,QString mode,bool extras){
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
        auto title=r["displayTitle"].toString().isEmpty()?r["work"].toString():r["displayTitle"].toString();
        const auto edition=r["edition"].toString();
        if(!edition.isEmpty()&&!title.contains(edition))title+="（"+edition+"）";
        s.replace("{类型}",cleanName(r["category"].toString())).replace("{片名}",cleanName(title))
         .replace("{年份}",r["year"].toString()).replace("{季度}",season.isEmpty()?QString():"Season "+season)
         .replace("{季集}",ep).replace("{画质}",r["quality"].toString()).replace("{原名}",fi.completeBaseName());
        return cleanName(s);
    };
    auto dir=root;
    if(r.contains("extraKind")&&!folder.isEmpty()){
        folder+="/附加内容";
        name="{原名}";
    }
    for(auto part:QDir::fromNativeSeparators(folder).split('/',Qt::SkipEmptyParts)){
        if(part=="."||part==".."||part.contains(':'))return fail("目录模板不能包含上级目录或盘符");
        auto value=expand(part);
        if(value.isEmpty())continue;
        dir=QDir(dir).filePath(value);
        if(QFileInfo::exists(dir)&&(!physical(dir)||!QFileInfo(dir).isDir()))return fail("目标含链接或同名文件");
    }
    const bool preserve=name=="{原名}";
    const QString stem=preserve?fi.completeBaseName():expand(name);
    if(stem.isEmpty()||(name+folder).contains(QRegularExpression(R"(\{(?!(类型|片名|年份|季度|季集|画质|原名)\})[^{}]+\})")))return fail("请检查命名模板");
    auto add=[&](QFileInfo file){
        job.from<<file.absoluteFilePath();
        job.stamps<<fileStamp(file.absoluteFilePath());
        job.to<<QDir(dir).filePath(preserve?file.fileName():stem+file.fileName().mid(fi.completeBaseName().size()));
    };
    add(fi);job.target=job.to.first();
    if(job.source.compare(job.target,Qt::CaseInsensitive)==0)return fail("已在目标位置");
    if(extras){
        auto companions=r.contains("scannedCompanions")?r["scannedCompanions"].toStringList():relatedFiles(job.source);
        for(const auto &path:companions){
            QFileInfo sidecar(path);
            if((sidecar.absolutePath()!=fi.absolutePath()&&(!CaptionIO::subtitle(path)||!CaptionIO::subdirectories(fi.absolutePath()).contains(sidecar.absolutePath())))||!sidecar.fileName().startsWith(fi.completeBaseName()+".",Qt::CaseInsensitive))
                return fail("附件路径异常");
            add(sidecar);
            if(job.to.indexOf(job.to.last())!=job.to.size()-1)return fail("附件重名，请先核对字幕目录");
        }
    }
    for(const auto &stamp:job.stamps)if(!stamp.links)return fail("文件不可访问或为链接");
    for(const auto &to:job.to)if(QFileInfo::exists(to)||QFileInfo(to).isSymLink())return fail("目标已存在，保留原文件");
    const bool same=QStorageInfo(fi.absolutePath()).device()==QStorageInfo(root).device();
    job.sameVolume=same;
    if(mode=="auto"){
        job.mode=same?"link":"copy";
        job.allowCopy=same;
    }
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
    if(stop->load()||j.stamps.size()!=j.from.size())return "计划已失效或已暂停";
    qint64 required=0;
    for(int i=0;i<j.from.size();++i){
        if(!j.stamps[i].links||fileStamp(j.from[i])!=j.stamps[i])return "预览后文件发生变化，请重新扫描";
        required+=j.stamps[i].bytes;
    }
    QString dir=QFileInfo(j.target).absolutePath();
    auto ancestor=dir;
    while(!QFileInfo::exists(ancestor)){
        if(QFileInfo(ancestor).isSymLink()||QFileInfo(ancestor).absolutePath()==ancestor)return "目标目录异常";
        ancestor=QFileInfo(ancestor).absolutePath();
    }
    if(!physical(ancestor))return "目标目录已变化";
    if((j.mode=="copy"||(j.mode=="move"&&!j.sameVolume))&&QStorageInfo(ancestor).bytesAvailable()<j.reserve+required)
        return "目标可用空间不足，保留原文件";
    if(!QDir().mkpath(dir)||!physical(dir))return "目标无法创建";
    for(auto &dest:j.to)if(QFileInfo::exists(dest))return "目标已存在，已跳过";
    if(j.mode=="move"&&j.sameVolume){
        // Move companions first. A failed group never overwrites a competing file.
        for(int i=j.from.size()-1;i>=0;--i){
            if(stop->load()||fileStamp(j.from[i])!=j.stamps[i]||!exclusiveMove(j.from[i],j.to[i])){
                bool restored=true;
                for(int k=i+1;k<j.from.size();++k){
                    if(fileStamp(j.to[k])!=j.stamps[k]||!exclusiveMove(j.to[k],j.from[k]))restored=false;
                }
                return restored?"文件已改变、冲突或被占用，已取消移动":"未能完整还原，请核对源目录和目标目录";
            }
        }
        return {};
    }
    QStringList staged;
    auto cleanup=[&]{for(const auto &path:staged)QFile::remove(path);};
    auto fail=[&](QString msg){cleanup();return msg;};
    auto wide=[](const QString &p){return QDir::toNativeSeparators(p).toStdWString();};
    QList<QPair<qint64,qint64>> stamps;
    for(auto &p:j.from){
        QFileInfo f(p);
        if(stop->load()||!physical(p))return fail("暂停或文件不可用");
        stamps.append({f.size(),f.lastModified().toMSecsSinceEpoch()});
        auto tmp=dir+"/.cinesync-"+QUuid::createUuid().toString(QUuid::Id128)+".part";
        if(j.mode=="link"){
#ifdef Q_OS_WIN
            const bool linked=CreateHardLinkW(wide(tmp).c_str(),wide(p).c_str(),nullptr);
#else
            const bool linked=::link(QFile::encodeName(p),QFile::encodeName(tmp))==0;
#endif
            if(!linked){
                if(!j.allowCopy)return fail("卷不支持硬链接，请改用复制");
                cleanup();
                qint64 needed=j.reserve;
                for(const auto &file:j.from)needed+=QFileInfo(file).size();
                if(QStorageInfo(dir).bytesAvailable()<needed)return "无法创建硬链接，剩余空间不足以复制";
                auto copy=j;
                copy.mode="copy";copy.allowCopy=false;
                return executeFiling(copy,stop);
            }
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
        if(!exclusiveMove(staged[i],j.to[i]))return fail("目标冲突，源文件保留");
        staged.removeLast();
    }
    if(j.mode=="move"){
        for(int i=j.from.size()-1;i>=0;--i){
            if(!unchanged(i)||!QFile::moveToTrash(j.from[i]))return "已复制，源文件未全部移入回收站，请核对";
        }
    }
    return {};
}
