#include "caption_io.h"
#include "platform_paths.h"
#include "organize.h"
#include "titles.h"
#include <QtCore>
#include <QtEndian>
#include <QProcess>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace CaptionIO {
static const QSet<QString> suffixes{"srt","ass","ssa","vtt","sup","idx","sub"};
bool subtitle(const QString &file){return suffixes.contains(QFileInfo(file).suffix().toLower());}
static bool plain(const QFileInfo &f){
    return !f.isSymLink()&&f.isFile()&&f.size()>0&&f.absoluteFilePath().compare(f.canonicalFilePath(),Qt::CaseInsensitive)==0;
}
bool validVideo(const Row &v){
    QFileInfo f(v["path"].toString());
    if(!plain(f)||f.size()!=v["bytes"].toLongLong()||f.lastModified().toMSecsSinceEpoch()!=v["modified"].toLongLong())return false;
    if(v.contains("scanInode")){
        auto stamp=fileStamp(f.absoluteFilePath());
        if(!stamp.links||stamp.volume!=v["scanVolume"].toULongLong()||stamp.inode!=v["scanInode"].toULongLong())return false;
    }
    return true;
}
QString movieHash(QFile &f){
    if(f.size()<131072)return {};
    quint64 n=f.size();
    for(qint64 pos:{qint64(0),f.size()-65536}){
        if(!f.seek(pos))return {};
        auto bytes=f.read(65536);
        if(bytes.size()!=65536)return {};
        for(int i=0;i<65536;i+=8)n+=qFromLittleEndian<quint64>(bytes.constData()+i);
    }
    return QString::number(n,16).rightJustified(16,'0');
}
QString label(const QString &code){
    static const QMap<QString,QString> map{{"zh-Hans","简体中文"},{"zh-Hant","繁体中文"},{"zh","中文"},{"zh-en","中英双语"},{"zh-ja","中日双语"},{"en","英语"},{"ja","日语"},{"ko","韩语"},{"fr","法语"},{"es","西班牙语"},{"und","语言未知"}};
    return map.value(code,code);
}
bool chinese(const Row &t){return t["lang"].toString().startsWith("zh");}
static QString decode(const QByteArray &bytes){
    if(bytes.startsWith("\xff\xfe")||bytes.startsWith("\xfe\xff"))
        return QStringDecoder(QStringDecoder::Utf16).decode(bytes);
    if(bytes.isValidUtf8())return QString::fromUtf8(bytes);
    if(bytes.size()==65536||bytes.size()==131072)
        for(int i=1;i<=3;i++)if(QByteArrayView(bytes).chopped(i).isValidUtf8())return QString::fromUtf8(bytes.constData(),bytes.size()-i);
#ifdef Q_OS_WIN
    int n=MultiByteToWideChar(936,0,bytes.data(),bytes.size(),nullptr,0);
    if(n>0){QString s(n,Qt::Uninitialized);MultiByteToWideChar(936,0,bytes.data(),bytes.size(),(LPWSTR)s.data(),n);return s;}
#endif
    return QString::fromUtf8(bytes);
}
QString language(QString hint,const QByteArray &sample){
    const auto text=hint.toLower();
    auto has=[&](QString re){return text.contains(QRegularExpression(re));};
    const bool hans=has(R"(简|簡|chs|zh[-_]?(?:hans|cn)|(?:^|\W)(?:sc|gb|gbk|zhs)(?:$|\W))");
    const bool hant=has(R"(繁|cht|zh[-_]?(?:hant|tw|hk)|(?:^|\W)(?:tc|big5|zht)(?:$|\W))");
    bool cn=hans||hant||has(R"(中文|中英|中日|双语|雙語|chinese|(?:^|[^a-z])(?:chi|zh|zho|cmn)(?:$|[^a-z]))");
    bool en=has(R"(英文|英语|英語|[中简簡繁]英|english|(?:^|[^a-z])(?:en|eng)(?:$|[^a-z]))");
    bool ja=has(R"(日语|日語|日文|[中简簡繁]日|japanese|(?:^|[^a-z])(?:jp|ja|jpn)(?:$|[^a-z]))");
    QString body;
    if(!sample.isEmpty()){
        body=decode(sample.left(65536));
        body.remove(QRegularExpression(R"((?im)^(?:Dialogue:[^,\n]*,(?:[^,\n]*,){8}|(?:Style:|Format:|ScriptType:|Title:)[^\n]*))"));
        body.remove(QRegularExpression(R"(\{[^}]*\}|<[^>]*>)"));
        ja|=body.count(QRegularExpression("[ぁ-ヿ]"))>=3;
        cn|=body.contains(QRegularExpression("[一-龥]"))&&(!ja||body.contains(QRegularExpression(R"((?:^|\\N|\n)[一-龥，。！？、 ]{5,}(?:$|\\N|\r?\n))")));
        en|=body.count(QRegularExpression(R"([A-Za-z]{2,}\s+[A-Za-z]{2,})"))>=2;
    }
    if(cn&&ja)return "zh-ja";
    if(cn&&en)return "zh-en";
    if(hant&&!hans)return "zh-Hant";
    if(hans)return "zh-Hans";
    if(cn){
        if(body.contains(QRegularExpression("[這們來說會麼嗎對個裡與時點為還]")))return "zh-Hant";
        if(body.contains(QRegularExpression("[这们来说会么吗对个里与时点为还]")))return "zh-Hans";
        return "zh";
    }
    if(en)return "en";
    if(ja)return "ja";
    if(has(R"(\b(ko|kor)\b|韩语)"))return "ko";
    return "und";
}
void inspect(Row &v,const QString &report){
    const auto time=QRegularExpression(R"(Duration:\s*(\d+):(\d+):(\d+)(?:\.(\d+))?)").match(report);
    const auto ms=((time.captured(1).toLongLong()*60+time.captured(2).toInt())*60+time.captured(3).toInt())*1000+time.captured(4).left(3).leftJustified(3,'0').toInt();
    v["durationMs"]=ms;v["fps"]=QRegularExpression(R"(Video:[^\n]*?([\d.]+) fps)").match(report).captured(1).toDouble();
    Rows tracks;
    const QRegularExpression re(R"(^\s*Stream #0:(\d+)(?:\[[^\]]*\])?(?:\(([^)]+)\))?:\s*Subtitle:\s*([a-zA-Z0-9_]+))");
    for(const auto &block:report.split(QRegularExpression(R"(\r?\n(?=\s*Stream #))"))){
        auto match=re.match(block);if(!match.hasMatch())continue;
        auto name=QRegularExpression(R"((?i)\btitle\s*:\s*([^\r\n]+))").match(block).captured(1).trimmed().left(96);
        auto hint=match.captured(2)+" "+name;
        auto lang=language(hint);auto fmt=match.captured(3).toLower();
        if(fmt=="subrip")fmt="srt";if(fmt=="webvtt")fmt="vtt";if(fmt=="hdmv_pgs_subtitle")fmt="sup";
        tracks<<Row{{"embedded",true},{"index",match.captured(1).toInt()},{"default",block.contains("(default)")},
            {"key","#"+match.captured(1)},{"format",fmt},{"lang",lang},{"name",name.isEmpty()?match.captured(2):name}};
    }
    v["embedded"]=tracks;
    v["subtitleProbed"]=report.contains("Video:");
}
QPair<int,int> episode(const QString &name){
    static const QRegularExpression full(R"((?i)(?:S(\d{1,2})[ ._-]*E|(?:^|\D)(\d{1,2})x)(\d{1,4})(?!\d))");
    static const QRegularExpression simple(R"((?i)(?:第\s*|(?:^|[^a-z])(?:ep?|episode)[ ._-]*|[\[【]|(?:^|\s-\s|[._ -]))(\d{1,3})(?:v\d)?(?:\s*[话話集]|[\]】]|(?=[ ._\-]|$)))");
    auto m=full.match(name);if(m.hasMatch())return {m.captured(1).isEmpty()?m.captured(2).toInt():m.captured(1).toInt(),m.captured(3).toInt()};
    auto clean=name.section('/',-1);
    clean.remove(QRegularExpression(R"((?i)\b(?:\d{2}\.\d{1,3}(?:fps)?|x26[45]|h\.?26[45]|[0-9]+bit|\d{3,4}p|\d{4}[-.]\d\d[-.]\d\d)\b)"));
    auto it=simple.globalMatch(clean);int ep=-1;
    while(it.hasNext()){auto part=it.next();auto n=part.captured(1).toInt();if(n!=264&&n!=265&&n!=720&&n!=480)ep=n;}
    auto season=QRegularExpression(R"((?i)(?:\bS(?:eason)?[ ._-]*|第)(\d{1,2})(?:季|[ /_.-]))").match(name);
    return {season.hasMatch()?season.captured(1).toInt():-1,ep};
}
QStringList subdirectories(const QString &folder){
    QStringList dirs{folder};
    for(const auto &entry:QDir(folder).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))
        if(QStringList{"subs","subtitles","字幕","sub"}.contains(entry.fileName(),Qt::CaseInsensitive)&&
           entry.canonicalFilePath().compare(entry.absoluteFilePath(),Qt::CaseInsensitive)==0)dirs<<entry.absoluteFilePath();
    return dirs;
}
QString pathFor(const Row &video,const Row &track){
    QString rel=track["key"].toString();if(rel.isEmpty()||track["embedded"].toBool()||rel.contains(':')||rel.contains('\\')||rel.split('/').contains("..")||QDir::isAbsolutePath(rel))return {};
    const auto dir=QFileInfo(video["path"].toString()).dir();
    QFileInfo f(dir.filePath(rel));
    if(!plain(f)||!subtitle(rel)||!subdirectories(dir.absolutePath()).contains(f.absolutePath()))return {};
    return f.absoluteFilePath();
}
QHash<int,Rows> externalTracks(const Rows &videos){
    QHash<int,Rows> found;
    QMap<QString,QList<Row>> dirs;
    for(const auto &item:videos){auto v=item.toMap();if(v["path"].toString().isEmpty())continue;dirs[QFileInfo(v["path"].toString()).absolutePath()]<<v;}
    for(auto d=dirs.begin();d!=dirs.end();++d){
        QMultiHash<QString,int> owners;
        for(const auto &v:d.value())owners.insert(QFileInfo(v["path"].toString()).completeBaseName().toCaseFolded(),v["ident"].toInt());
        for(const auto &dir:subdirectories(d.key())){
            for(const auto &f:QDir(dir).entryInfoList(QDir::Files|QDir::NoSymLinks)){
                if(!subtitle(f.fileName())||!plain(f))continue;
                auto stem=f.completeBaseName().toCaseFolded();auto fmt=f.suffix().toLower();
                if(fmt=="sub"&&QFileInfo::exists(f.dir().filePath(f.completeBaseName()+".idx")))continue;
                if(fmt=="idx"&&!plain(QFileInfo(f.dir().filePath(f.completeBaseName()+".sub"))))continue;
                QString k=stem;
                while(!owners.contains(k)&&k.contains('.'))k.truncate(k.lastIndexOf('.'));
                auto ids=owners.values(k);
                bool exact=!ids.isEmpty();
                if(!exact){
                    const auto e=episode(stem);
                    const auto clean=Titles::key(stem);
                    for(const auto &v:d.value()){
                        auto ve=episode(v["ep"].toString());
                        if(ve.second!=e.second||(e.first>=0&&ve.first!=e.first))continue;
                        auto names=v["aliases"].toStringList();names<<v["title"].toString()<<v["work"].toString();
                        bool match=false;
                        for(auto &title:names){auto key=Titles::key(title);if(key.size()>=2&&clean.contains(key)){match=true;break;}}
                        if(match)ids<<v["ident"].toInt();
                    }
                    if(ids.size()!=1)continue;
                }
                const auto key=QDir(d.key()).relativeFilePath(f.absoluteFilePath());
                QByteArray sample;
                if(fmt!="sup"&&fmt!="idx"){QFile src(f.filePath());if(src.open(QIODevice::ReadOnly))sample=src.read(65536);}
                auto lang=language(exact?stem.mid(k.size()):stem,sample);
                for(auto id:ids)found[id]<<Row{{"key",key},{"name",f.fileName()},{"lang",lang},{"format",fmt},
                    {"shared",!exact||ids.size()>1},{"bytes",f.size()},{"mtime",f.lastModified().toMSecsSinceEpoch()}};
            }
        }
    }
    return found;
}
static QString detect(const QByteArray &body,QString ext){
    if(body.startsWith("PG")&&body.size()>=13)return "sup";
    if(body.startsWith("# VobSub index file"))return "idx";
    if(body.startsWith(QByteArray::fromHex("000001ba")))return "sub";
    auto s=decode(body.left(131072)).trimmed();
    if(s.contains(QChar(0))||s.startsWith("<!DOCTYPE",Qt::CaseInsensitive)||s.startsWith("<html",Qt::CaseInsensitive))return {};
    if(s.startsWith("WEBVTT"))return "vtt";
    if(s.contains("[Events]",Qt::CaseInsensitive)&&s.contains("Dialogue:",Qt::CaseInsensitive))return ext=="ssa"?"ssa":"ass";
    if(s.contains(QRegularExpression(R"(\d+:\d\d:\d\d[,.]\d+\s*-->\s*\d+:\d\d:\d\d[,.]\d+)")))return "srt";
    if(s.contains(QRegularExpression(R"((?m)^\{\d+\}\{\d+\})")))return "sub";
    return {};
}
// Decode in memory only. Archive paths never become destination paths.
Bundle unpack(const QByteArray &bytes,const QString &suggested){
    auto fail=[](QString s){return Bundle{{},s};};
    if(bytes.isEmpty()||bytes.size()>32*1024*1024)return fail("文件为空或超过 32 MB");
    QMap<QString,QByteArray> data;
    if(bytes.startsWith("PK")||bytes.startsWith("Rar!")||bytes.startsWith("7z")){
#ifdef Q_OS_WIN
        wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
        QLibrary lib(QString::fromWCharArray(sys)+"/archiveint.dll");
#else
        QLibrary lib("/usr/lib/libarchive.dylib");
#endif
        if(!lib.load())return fail("此系统缺少解压组件，请先手动解压再导入");
#define BIND(symbol,ret,...) auto symbol=reinterpret_cast<ret(*)(__VA_ARGS__)>(lib.resolve(#symbol));if(!symbol)return fail("系统解压组件版本不支持此格式")
        BIND(archive_read_new,void*);
        BIND(archive_read_free,int,void*);
        BIND(archive_read_support_format_all,int,void*);
        BIND(archive_read_open_memory,int,void*,const void*,size_t);
        BIND(archive_read_next_header,int,void*,void**);
        BIND(archive_entry_pathname_utf8,const char*,void*);
        BIND(archive_entry_pathname,const char*,void*);
        BIND(archive_entry_filetype,int,void*);
        BIND(archive_entry_size,qint64,void*);
        BIND(archive_read_data,qintptr,void*,void*,size_t);
        BIND(archive_entry_hardlink,const char*,void*);
#undef BIND
        auto r=archive_read_new();if(!r)return fail("无法初始化解压组件");
        auto release=qScopeGuard([&]{archive_read_free(r);});
        archive_read_support_format_all(r);
        if(archive_read_open_memory(r,bytes.data(),bytes.size())!=0)return fail("无法打开压缩包");
        int count=0; qint64 total=0;
        while(true){
            void *entry=nullptr;auto status=archive_read_next_header(r,&entry);
            if(status==1)break;
            if((status!=0&&status!=-20)||!entry||++count>512)return fail("压缩包损坏或条目过多");
            if(archive_entry_filetype(entry)!=0100000||archive_entry_hardlink(entry))continue;
            auto utf=archive_entry_pathname_utf8(entry);
            auto path=(utf?QString::fromUtf8(utf):decode(QByteArray(archive_entry_pathname(entry)))).replace('\\','/');
            if(path.startsWith('/')||path.contains(':')||path.contains(QChar(0))||path.split('/').contains("..")||path.size()>512)return fail("已拒绝不安全的压缩包路径");
            auto n=archive_entry_size(entry);
            if(n<0||n>32*1024*1024||(total+=n)>96*1024*1024)return fail("解压后文件过大");
            if(!subtitle(path)||n==0||path.startsWith("__MACOSX/")||QFileInfo(path).fileName().startsWith("._"))continue;
            QByteArray buf(n,Qt::Uninitialized);
            for(qint64 pos=0;pos<n;){
                auto got=archive_read_data(r,buf.data()+pos,n-pos);
                if(got<=0)return fail("字幕损坏或压缩包需要密码");
                pos+=got;
            }
            char last;if(archive_read_data(r,&last,1)!=0)return fail("解压校验失败");
            if(data.contains(path))return fail("压缩包包含重复文件名");
            data.insert(path,buf);
        }
    }else{
        auto fmt=detect(bytes,QFileInfo(suggested).suffix().toLower());
        if(fmt.isEmpty())return fail("未识别到有效字幕，请检查下载内容或登录状态");
        data[QFileInfo(suggested).completeBaseName()+"."+fmt]=bytes;
    }
    Bundle b;
    for(auto it=data.cbegin();it!=data.cend();++it){
        auto name=it.key();auto ext=QFileInfo(name).suffix().toLower();
        auto fmt=detect(it.value(),ext);if(fmt.isEmpty())continue;
        if(fmt=="sub"&&it.value().startsWith(QByteArray::fromHex("000001ba")))continue;
        File file{name.left(name.lastIndexOf('.'))+"."+fmt,it.value(),{}};
        if(fmt=="idx"){
            auto target=name.chopped(3)+"sub";
            for(auto p=data.cbegin();p!=data.cend();++p)if(!p.key().compare(target,Qt::CaseInsensitive)&&p.value().startsWith(QByteArray::fromHex("000001ba")))file.pair=p.value();
            if(file.pair.isEmpty())continue;
        }
        b.files<<file;
    }
    if(b.files.isEmpty())return fail("没有可用的字幕文件，IDX 与 SUB 需成对导入");
    return b;
}
QString save(const Row &video,const File &file,const QString &lang,QString &error){
    auto ext=QFileInfo(file.name).suffix().toLower();
    if(!validVideo(video)||!suffixes.contains(ext)||file.body.isEmpty()){error="视频已变化或字幕无效，请刷新";return {};}
    QFileInfo v(video["path"].toString());
    auto code=lang.contains(QRegularExpression("^[a-zA-Z-]{2,12}$"))?lang:QString("und");
    auto stem=v.dir().filePath(v.completeBaseName()+"."+code);
    auto put=[](const QString &path,const QByteArray &data){
        QFile out(path);
        if(!out.open(QIODevice::NewOnly|QIODevice::WriteOnly))return false;
        if(out.write(data)!=data.size()||!out.flush()){out.remove();return false;}
        return true;
    };
    for(int n=0;n<100;n++){
        auto prefix=stem+(n?"."+QString::number(n+1):"");
        auto path=prefix+"."+ext;auto sub=prefix+".sub";
        if(QFileInfo::exists(path)||QFileInfo(path).isSymLink()||(!file.pair.isEmpty()&&(QFileInfo::exists(sub)||QFileInfo(sub).isSymLink())))continue;
        if(!put(path,file.body)){error="无法新建字幕，请检查目录权限和可用空间";return {};}
        if(!file.pair.isEmpty()&&!put(sub,file.pair)){QFile::remove(path);error="无法写入配套 SUB 文件";return {};}
        return QFileInfo(path).fileName();
    }
    error="同名字幕版本过多";return {};
}
QByteArray retime(const QByteArray &bytes,const QString &format,int offset){
    if(offset==0)return bytes;
    const bool ass=format=="ass"||format=="ssa";
    if(!ass&&format!="srt"&&format!="vtt")return {};
    const QRegularExpression time(R"((?:(\d+):)?(\d\d):(\d\d)([.,])(\d{2,3}))");
    auto lines=decode(bytes).split('\n');bool has=false;
    for(auto &line:lines){
        if(ass?!line.startsWith("Dialogue:",Qt::CaseInsensitive):!line.contains("-->"))continue;
        int start=0;
        for(int part=0;part<2;part++){
            auto m=time.match(line,start);if(!m.hasMatch())break;
            auto total=qMax<qint64>(0,((m.captured(1).toLongLong()*60+m.captured(2).toInt())*60+m.captured(3).toInt())*1000+m.captured(5).leftJustified(3,'0').toInt()+offset);
            QString t=QString("%1:%2:%3%4%5").arg(total/3600000,ass?1:2,10,QChar('0')).arg(total/60000%60,2,10,QChar('0')).arg(total/1000%60,2,10,QChar('0')).arg(m.captured(4)).arg(ass?total/10%100:total%1000,ass?2:3,10,QChar('0'));
            line.replace(m.capturedStart(),m.capturedLength(),t);start=m.capturedStart()+t.size();has=true;
        }
    }
    return has?lines.join('\n').toUtf8():QByteArray();
}
QString materialize(const Row &video,const Row &track,int shift,const QString &cache,QString &error){
    if(track.isEmpty()||track["key"].toString().isEmpty())return {};
    QString fmt=track["format"].toString();
    QString path=pathFor(video,track);
    QByteArray bytes;
    if(track["embedded"].toBool()){
        if(!validVideo(video)||!QStringList{"ass","ssa","vtt","srt","sup","mov_text"}.contains(fmt)){error="此内嵌轨需在播放器中选择";return {};}
        bool convert=fmt=="mov_text";
        if(convert)fmt="srt";if(fmt=="ssa")fmt="ass";
        QProcess proc;
        proc.start(QCoreApplication::applicationDirPath()+platform::ffmpeg,{"-nostdin","-loglevel","error","-protocol_whitelist","file","-i",video["path"].toString(),"-map","0:"+track["index"].toString(),"-c:s",convert?"srt":"copy","-f",fmt=="vtt"?"webvtt":fmt,"pipe:1"});
        QElapsedTimer timer;timer.start();
        while(proc.state()!=QProcess::NotRunning&&timer.elapsed()<20000&&bytes.size()<32*1024*1024){
            proc.waitForReadyRead(150);bytes+=proc.readAllStandardOutput();
        }
        if(proc.state()!=QProcess::NotRunning){proc.kill();proc.waitForFinished(500);error="字幕提取超时或文件过大，请用播放器的字幕菜单选择";return {};}
        bytes+=proc.readAllStandardOutput();
        if(proc.exitCode()!=0||bytes.size()>32*1024*1024||detect(bytes,fmt).isEmpty()){error="无法提取内嵌轨，请用播放器的字幕菜单选择";return {};}
    }else{
        if(path.isEmpty()){error="已选字幕文件不存在，请重新选择";return {};}
        if(!shift)return path;
        QFile f(path);
        if(f.size()>16*1024*1024||!f.open(QIODevice::ReadOnly)){error="字幕过大或不可读";return {};}
        bytes=f.readAll();
    }
    bytes=retime(bytes,fmt,shift);
    if(bytes.isEmpty()){error="该字幕格式不支持时间偏移";return {};}
    if(!QDir().mkpath(cache)||QFileInfo(cache).isSymLink()){error="无法创建播放缓存";return {};}
    auto target=QDir(cache).filePath(QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())+"."+fmt);
    QSaveFile f(target);
    if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit()){error="无法写入播放缓存";return {};}
    return target;
}
}
