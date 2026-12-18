#include "library.h"
#include "extras.h"
#include "titles.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace {
struct Extra {
    QString kind, prefix, directory;
    bool dedicated=false;
};

QString kindOf(const QString &tag){
    const auto k=Titles::key(tag);
    if(k=="pv"||k=="cm"||k.contains("宣传"))return "宣传片";
    if(k.contains("trailer")||k.contains("teaser")||k.contains("预告")||k.contains("予告"))return "预告片";
    if(k.contains("interview")||k.contains("访谈")||k.contains("采访")||k.contains("インタビュー"))return "访谈";
    if(k=="ncop"||k=="nced")return k.toUpper();
    if(k.contains("deleted")||k.contains("删减"))return "删减片段";
    return "花絮";
}

Extra detect(const QString &path){
    const QFileInfo file(QDir::fromNativeSeparators(path));
    if(!videoExtensions.contains(file.suffix().toLower()))return {};
    auto directory=file.path();
    const auto base=file.completeBaseName().normalized(QString::NormalizationForm_KC);
    static const QString tags=R"(PV|CM|NCOP|NCED|(?:official[ ._-]+)?(?:trailers?|teasers?)|(?:cast[ ._-]+)?interviews?|deleted[ ._-]+scenes?|making[ ._-]+of|behind[ ._-]+the[ ._-]+scenes|featurettes?|(?:幕后|幕後)?花絮|(?:导演|導演|主创|主創|演员|演員)?(?:访谈|訪談|采访|採訪)|(?:正式|先导|先導)?(?:预告|預告)片?|宣[传傳]片|映[像畫]特典|特典映像|删减片段|予告編|メイキング|インタビュー)";
    static const QRegularExpression folder("(?i)^(?:"+tags+R"(|extras?|bonus(?:[ ._-]+(?:features|material))?|附加内容|附加內容|特典|特典视频|特典影片)$)");
    static const QRegularExpression marker("(?i)(?:^|[ ._【「(\\[-])("+tags+R"()([ ._-]*\d{1,3})?(?=$|[ ._】」)\]-]))");
    static const QRegularExpression story(R"((?i)(?:^|[ ._\[-])(?:S\d{1,2}E\d+|(?:SP|OVA|OAD|EP?)\d{1,4}|第\d+[话話集]|特别篇|特別篇)(?=$|[ ._\]-]))");
    static const QRegularExpression titleYear(R"((?:^|[ ._(\[-])(?:19\d\d|20[0-3]\d)(?=$|[ ._)\]-]))");
    Extra result;
    if(story.match(base).hasMatch())return result;
    for(int depth=0;depth<3&&directory!=".";++depth){
        const QFileInfo dir(directory);
        if(folder.match(dir.fileName()).hasMatch()){
            result.dedicated=true;
            if(result.kind.isEmpty()||result.kind=="花絮")result.kind=kindOf(dir.fileName());
            result.directory=dir.path();
        }
        directory=dir.path();
    }
    const auto m=marker.match(base);
    if(!m.hasMatch())return result;
    if(!result.dedicated){
        // "The Interview (2014)" and "Interview with …" are titles.
        const auto tail=base.mid(m.capturedEnd());
        if(titleYear.match(tail).hasMatch())return {};
        if(m.capturedStart()==0&&!tail.isEmpty()&&m.captured(2).isEmpty()
           &&!QRegularExpression(R"((?i)^[ ._(-]*(?:\[|720p|1080p|2160p|4k))").match(tail).hasMatch())return {};
        result.directory=file.path();
        auto prefix=base.left(m.capturedStart()).trimmed();
        static const QRegularExpression group(R"(^\[[^\]]+\]\s*(?=\S))");
        static const QRegularExpression tech(R"((?i)[ ._(\[-](?:(?:19|20)\d{2}|(?:720|1080|2160)p|BDRip|BluRay|WEB-DL)\b.*$)");
        result.prefix=Titles::key(prefix.remove(group).remove(tech));
        if(result.prefix=="the"||result.prefix=="an"||result.prefix=="a")return {};
    }
    result.kind=kindOf(m.captured(1));
    return result;
}
}

QString extraVideoKind(const QString &path){return detect(path).kind;}

// Attach an extra only to a unique work. Never use fuzzy search, file size
// or duration for this decision. A manual edit remains authoritative.
void Library::linkExtras(QVariantList &rows)const{
    QHash<int,Extra> extras;
    QSet<QString> folders;
    for(int i=0;i<rows.size();++i){
        const auto marker=detect(rows[i].toMap()["path"].toString());
        if(marker.kind.isEmpty())continue;
        extras.insert(i,marker);folders.insert(marker.directory);
    }
    if(extras.isEmpty())return;
    QHash<QString,QMap<QString,int>> candidates;
    for(int i=0;i<rows.size();++i){
        if(extras.contains(i))continue;
        auto r=rows[i].toMap();
        auto dir=QFileInfo(r["path"].toString()).absolutePath();
        for(int depth=0;depth<3;++depth,dir=QFileInfo(dir).absolutePath()){
            if(!folders.contains(dir))continue;
            const auto main=decorate(r);
            candidates[dir].insert(main["groupId"].toString(),i);
        }
    }
    for(auto it=extras.cbegin();it!=extras.cend();++it){
        auto r=rows[it.key()].toMap();
        const auto &extra=it.value();
        const auto nearby=candidates.value(extra.directory);
        int parent=-1;
        for(int i:nearby){
            const auto main=rows[i].toMap();
            if(!r["year"].toString().isEmpty()&&!main["year"].toString().isEmpty()&&r["year"]!=main["year"])continue;
            if(!extra.dedicated&&QFileInfo(main["path"].toString()).absolutePath()!=extra.directory)continue;
            if(!extra.prefix.isEmpty()){
                bool found=false;
                for(const auto &name:main["aliases"].toStringList())if(Titles::key(name)==extra.prefix){found=true;break;}
                if(!found)continue;
            }
            if(parent!=-1){parent=-1;break;}
            parent=i;
        }
        if(parent<0)continue;
        r["extraParent"]=rows[parent];
        r["extraLabel"]=extra.kind;
        rows[it.key()]=r;
    }
}
