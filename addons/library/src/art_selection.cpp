#include "art_selection.h"
#include "titles.h"
#include "library.h"
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QSet>
#include <QXmlStreamReader>
#include <cmath>

namespace {
bool hasChinese(const QString &title){
    static const QRegularExpression han(R"(\p{Han})"),kana(R"([\x{3040}-\x{30ff}\x{ac00}-\x{d7a3}])");
    return title.size()<=140&&han.match(title).hasMatch()&&!kana.match(title).hasMatch();
}
QVariantMap nfoMetadata(const QFileInfo &file,bool series){
    if(!file.isFile()||file.isSymLink()||file.size()>1048576)return {};
    QFile input(file.absoluteFilePath());
    if(!input.open(QIODevice::ReadOnly))return {};
    QXmlStreamReader xml(input.read(1048576));QString root,display,original,year;QStringList regions,languages;
    QStringList names;
    QMap<QString,QString> ids;
    static const QRegularExpression digits("^[1-9][0-9]{0,11}$"),imdb("^tt[0-9]{6,12}$");
    while(!xml.atEnd()){
        if(xml.readNext()==QXmlStreamReader::DTD)return {};
        if(!xml.isStartElement())continue;
        auto tag=xml.name().toString().toLower();
        if(root.isEmpty())root=tag;
        const bool work=root==(series?"tvshow":"movie");
        if((work&&QStringList{"title","originaltitle","localtitle"}.contains(tag))||(series&&tag=="showtitle")){
            auto name=xml.readElementText().simplified();
            if(!name.isEmpty()&&name.size()<=140){
                names<<name;
                if(tag=="originaltitle")original=name;
                if(display.isEmpty())display=chineseTitle(name);
            }
        }else if(work&&(tag=="country"||tag=="originallanguage")){
            auto value=xml.readElementText().simplified();
            auto &list=tag=="country"?regions:languages;
            if(!value.isEmpty()&&value.size()<=60&&!list.contains(value)&&list.size()<16)list<<value;
        }else if(work&&!series&&(tag=="year"||tag=="premiered")){
            const auto value=xml.readElementText().trimmed().left(4);
            if(value.toInt()>=1888&&value.toInt()<2040)year=value;
        }else if(work&&(tag=="uniqueid"||tag=="tmdbid"||tag=="tvdbid"||tag=="imdbid"||tag=="bangumiid"||tag=="anilistid")){
            auto type=tag=="uniqueid"?xml.attributes().value("type").toString().toLower():tag.chopped(2);
            const auto id=xml.readElementText().trimmed();
            if((type=="imdb"&&imdb.match(id).hasMatch())||
               (QStringList{"tmdb","tvdb","anilist","bangumi"}.contains(type)&&digits.match(id).hasMatch()))
                ids[type]=type+":"+id;
        }
    }
    if(xml.hasError())return {};
    QVariantMap out{{"countries",regions},{"languages",languages},{"metaNames",names},{"nfoName",display},{"nfoOriginal",original},{"year",year}};
    out["providerIds"]=QStringList(ids.values());
    for(QString type:{"tmdb","tvdb","imdb","anilist","bangumi"})if(ids.contains(type)){
        out["providerId"]=ids[type];break;
    }
    return out;
}
// Compare the fraction of the source retained after a center crop. A landscape
// episode still cannot replace a portrait poster, even if it is named poster.jpg.
int score(QString kind,int w,int h,QString language={}){
    if(w<=0||h<=0||qint64(w)*h>36000000)return -1;
    double ratio=double(w)/h;
    bool wide=kind=="banner",logo=kind=="logo";
    if(wide&&(ratio<1.32||ratio>4.2||w<420||h<150))return -1;
    if(!wide&&!logo&&(ratio<.44||ratio>1.05||h<200))return -1;
    if(logo&&(w<100||h<32))return -1;
    auto ideal=wide?2.05:logo?2.5:2./3.;
    int fit=qRound(52*qMin(ratio/ideal,ideal/ratio));
    int quality=qRound(35*qMin(1.,double(w)/(wide?1920:logo?700:900)));
    int lang=wide?(language.isEmpty()?44:language=="zh"?17:0):
        (language=="zh"?46:language.isEmpty()?18:language=="ja"?7:0);
    return fit+quality+lang;
}
struct FileArt {QString url;int width=0,height=0;};
struct Folder {
    QHash<QString,QList<FileArt>> images;
    QHash<QString,QFileInfo> meta;
};
Folder catalog(const QString &path){
    Folder folder;
    const auto files=QDir(path).entryInfoList({"*.jpg","*.jpeg","*.png","*.webp","*.nfo"},
                QDir::Files|QDir::NoSymLinks|QDir::Readable,QDir::Name|QDir::IgnoreCase);
    for(auto f:files){
        if(!f.size()||f.size()>16*1024*1024)continue;
        auto stem=workKey(f.completeBaseName(),true);
        if(f.suffix().toLower()=="nfo"){folder.meta[stem]=f;continue;}
        QImageReader reader(f.absoluteFilePath());auto size=reader.size();
        if(!size.isValid())continue;
        if(reader.transformation().testFlag(QImageIOHandler::TransformationRotate90))size.transpose();
        auto url=QUrl::fromLocalFile(f.absoluteFilePath());
        url.setQuery("v="+QString::number(f.lastModified().toMSecsSinceEpoch()));
        folder.images[stem].append({url.toString(),size.width(),size.height()});
    }
    return folder;
}
QString seasonParent(QFileInfo file){
    auto dir=file.dir();
    static const QRegularExpression season(R"(^\s*(?:s(?:eason)?[\s._-]*\d{1,3}|第[一二三四五六七八九十\d]+季|specials|sp|特典)\s*$)",QRegularExpression::CaseInsensitiveOption);
    return season.match(dir.dirName()).hasMatch()&&dir.cdUp()?dir.absolutePath():QString();
}
}
QString chineseTitle(QString title){
    title=title.simplified();
    static const QRegularExpression divide(R"(\s*(?:[/|／｜]|\s[-–—]\s|[【】\[\]])\s*)");
    for(auto part:title.split(divide,Qt::SkipEmptyParts)){
        part=part.trimmed();
        if(!hasChinese(part))continue;
        static const QRegularExpression noise(R"(字幕组|中字|简繁|簡繁|双语|雙語|内封|内嵌|外挂|招募|合集|简体|繁体)");
        if(noise.match(part).hasMatch())continue;
        static const QRegularExpression suffix(R"(\s*[（(][a-zA-Z0-9 .:'\-]+[）)]$)");
        return part.remove(suffix).trimmed();
    }
    return {};
}
QString builtinLocalizedName(const QString &title){
    // Only the bundled dictionary is immutable. Preserve first-match order;
    // caller-provided alias groups still use the general lookup below.
    static const auto names=[]{
        QHash<QString,QString> index;
        for(const auto &group:Titles::aliases()){
            const auto list=group.toStringList();
            const auto first=std::find_if(list.begin(),list.end(),hasChinese);
            if(first==list.end())continue;
            for(const auto &alias:list){
                auto key=workKey(alias,true);
                if(!index.contains(key))index.insert(key,*first);
            }
        }
        return index;
    }();
    const auto found=names.constFind(workKey(title,true));
    return found==names.cend()?chineseTitle(title):found.value();
}
QString localizedName(QString title,const QVariantList &aliases){
    auto id=workKey(title,true);
    for(auto set:aliases){
        const auto list=set.toStringList();
        for(const auto &alias:list)if(workKey(alias,true)==id){
            for(auto candidate:list)if(hasChinese(candidate))return candidate;
            break;
        }
    }
    return chineseTitle(title);
}
QString preferredImage(const QJsonArray &candidates,const QString &kind){
    QString winner;int best=-1;
    static const QRegularExpression valid(R"(^/[A-Za-z0-9_-]+\.(jpg|jpeg|png|webp)$)",QRegularExpression::CaseInsensitiveOption);
    for(auto v:candidates){
        auto img=v.toObject();auto file=img["file_path"].toString();
        if(!valid.match(file).hasMatch())continue;
        int rank=score(kind,img["width"].toInt(),img["height"].toInt(),img["iso_639_1"].toString());
        if(rank<0)continue;
        int votes=qBound(0,img["vote_count"].toInt(),100000);
        if(votes)rank+=qRound(qBound(0.,img["vote_average"].toDouble(),10.)*votes/(votes+6.)+qMin(7.,std::log1p(votes)));
        if(rank>best){best=rank;winner=file;}
    }
    return winner;
}
void selectLocalArt(QVariantList &movies,const QStringList &roots){
    QHash<QString,Folder> cache;
    QHash<QString,QSet<QString>> titles;
    QHash<QString,QVariantMap> nfoCache;
    QSet<QString> bases;
    for(auto root:roots)bases.insert(QDir(root).absolutePath().toCaseFolded());
    for(auto v:movies){
        auto r=v.toMap();QFileInfo file(r["path"].toString());
        auto id=workKey(r["title"].toString(),!r["ep"].toString().isEmpty(),r["year"].toString());
        titles[file.absolutePath()].insert(id);
        auto show=seasonParent(file);
        if(!show.isEmpty())titles[show].insert(id);
    }
    for(auto &v:movies){
        auto r=v.toMap();r.remove("poster");
        if(r.value("offline").toBool()){v=r;continue;}
        QFileInfo file(r["path"].toString());
        bool series=!r["ep"].toString().isEmpty();
        QStringList folders{file.absolutePath()};
        auto parent=seasonParent(file);
        if(series&&!parent.isEmpty()&&!bases.contains(file.absolutePath().toCaseFolded()))folders<<parent;
        QVariantMap selected;QHash<QString,int> ranks;
        for(const auto &path:folders){
            if(!cache.contains(path))cache.insert(path,catalog(path));
            const auto &dir=cache.constFind(path).value();
            bool exclusive=titles.value(path).size()==1;
            const bool up=path!=file.absolutePath();
            auto meta=[&](QString name){
                if(r.contains("nfoProvider"))return;
                auto f=dir.meta.value(workKey(name,true));if(f.filePath().isEmpty())return;
                auto key=f.filePath()+(series?"/tv":"/film");
                if(!nfoCache.contains(key))nfoCache.insert(key,nfoMetadata(f,series));
                const auto meta=nfoCache.value(key);
                if(r["year"].toString().isEmpty()&&!meta["year"].toString().isEmpty())r["year"]=meta["year"];
                for(auto k:{"countries","languages"})if(!meta[k].toStringList().isEmpty())r[k]=meta[k];
                if(r["nfoOriginal"].toString().isEmpty())r["nfoOriginal"]=meta["nfoOriginal"];
                if(r["nfoName"].toString().isEmpty())r["nfoName"]=meta["nfoName"];
                r["metaNames"]=r["metaNames"].toStringList()+meta["metaNames"].toStringList();
                if(meta.contains("providerId")){
                    r["providerId"]=meta["providerId"];r["nfoProvider"]=true;
                    r["providerIds"]=meta["providerIds"].toStringList()+r["providerIds"].toStringList();
                }
            };
            if(!up)meta(file.completeBaseName());
            if(exclusive)meta(series?"tvshow":"movie");
            auto pick=[&](QString kind,QString stem,int weight){
                auto it=dir.images.constFind(workKey(stem,true));if(it==dir.images.cend())return;
                for(const auto &img:it.value()){
                    int value=score(kind,img.width,img.height);
                    if(value<0)continue;
                    int merit=value+weight+(up?6:0);
                    if(merit<=ranks.value(kind))continue;
                    ranks[kind]=merit;selected[kind]=img.url;selected[kind+"Rank"]=merit;
                }
            };
            const QString name=file.completeBaseName(),title=r["title"].toString();
            for(auto kind:{"poster","banner","logo"}){
                QStringList tags;
                if(QString(kind)=="poster")tags={"poster","cover","folder"};
                else if(QString(kind)=="banner")tags={"fanart","backdrop","landscape","banner","background","fanart1"};
                else tags={"clearlogo","logo"};
                int priority=12;
                for(const auto &tag:tags){
                    if(exclusive)pick(kind,tag,priority+24);
                    pick(kind,title+"-"+tag,priority+38);
                    if(!up&&name!=title)pick(kind,name+"-"+tag,priority+(series?5:45));
                    priority-=2;
                }
            }
            if(!up){
                pick("poster",name,series?1:28);
                pick("banner",name,series?0:18);
                pick("banner",name+"-thumb",1);
            }
        }
        r["localArt"]=selected;v=r;
    }
}
