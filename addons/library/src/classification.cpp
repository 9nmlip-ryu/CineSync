#include "library.h"
#include <QXmlStreamReader>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

// Re-read sidecars even when the video fingerprint was cached.
namespace {
struct Type { QString name,why; int rank=0; };
Type nfo(const QString &file) {
    QFileInfo f(file);
    if(!f.isFile()||f.isSymLink()||f.size()>1024*1024)return {};
    QFile input(file);
    if(!input.open(QIODevice::ReadOnly))return {};
    QXmlStreamReader xml(input.read(1024*1024));
    Type base;
    while(!xml.atEnd()){
        if(xml.readNext()==QXmlStreamReader::DTD)return {};
        if(!xml.isStartElement())continue;
        auto tag=xml.name().toString().toLower();
        if(tag=="movie")base={"电影","电影 NFO",45};
        if(tag=="tvshow"||tag=="episodedetails")base={"电视剧","剧集 NFO",45};
        if(tag!="genre"&&tag!="tag")continue;
        auto genre=xml.readElementText().simplified().toLower();
        if(genre.contains(QRegularExpression("(纪录片|記錄片|紀錄片|documentar|documental)")))return {"纪录片","NFO 类型",95};
        if(genre.contains(QRegularExpression("(动漫|动画|動畫|アニメ|animation|anime)")))return {"动画","NFO 类型",95};
    }
    return base;
}
Type detect(QString file,QHash<QString,Type> &cache) {
    QFileInfo info(file);
    auto dir=info.dir();
    Type best;
    auto prefer=[&](Type t){if(t.rank>best.rank)best=t;};
    auto check=[&](QString path){
        if(!cache.contains(path))cache.insert(path,nfo(path));
        prefer(cache.value(path));
    };
    check(dir.filePath(info.completeBaseName()+".nfo"));
    static const QRegularExpression anime(R"((动画|動畫|动漫|動漫|番剧|番劇|新番|日漫|国漫|美漫|アニメ|(?:^|\W)(?:anime|animation|cartoons?)(?:$|\W)))",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression doc(R"((纪录片|紀錄片|记录片|ドキュメンタリー|documentar(?:y|ies)|\b(?:BBC Earth|National Geographic|NHK Special)\b))",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression group(R"([\[【](?:ANI|ANi One|喵萌奶茶屋|桜都字幕组|樱都字幕组|北宇治字幕组|极影字幕社|氢气烤肉架|LoliHouse|SweetSub|Sakurato|DMG|VCB-Studio|Nekomoe kissaten|B-Global|Lilith-Raws|SubsPlease|Erai-raws|漫猫字幕组|奇诺字幕组|无字幕组|悠哈璃羽字幕社|澄空学园|华盟字幕社|幻樱字幕组|ANiProject|动漫国字幕组|猎户手抄部|DHR|爱恋字幕社)(?:[\]】\s&＋+]))",QRegularExpression::CaseInsensitiveOption);
    auto name=info.completeBaseName().replace('_',' ');
    if(group.match(name).hasMatch())prefer({"动画","动画发布组",78});
    if(doc.match(name).hasMatch())prefer({"纪录片","文件名",74});
    if(anime.match(name).hasMatch())prefer({"动画","文件名",72});
    for(int depth=0;depth<6;++depth){
        if(depth<2){
            check(dir.filePath("tvshow.nfo"));
            if(depth==0)check(dir.filePath("movie.nfo"));
        }
        QString part=dir.dirName().toLower().replace('_',' ');
        if(doc.match(part).hasMatch())prefer({"纪录片","上级目录",83-depth});
        else if(anime.match(part).hasMatch())prefer({"动画","上级目录",83-depth});
        else if(QStringList{"电影","电影库","電影","movie","movies","films","院线"}.contains(part))prefer({"电影","上级目录",57-depth});
        else if(QStringList{"电视剧","電視劇","美剧","日剧","英剧","韩剧","tv","tv shows","series","drama","剧集"}.contains(part))prefer({"电视剧","上级目录",51-depth});
        if(!dir.cdUp())break;
    }
    return best;
}
}
void classifyFiles(QVariantList &rows){
    QHash<QString,Type> cache;
    for(auto &v:rows){
        auto row=v.toMap();if(row.value("offline").toBool())continue;auto t=detect(row["path"].toString(),cache);
        row["typeHint"]=t.name;row["typeRank"]=t.rank;row["typeWhy"]=t.why;
        v=row;
    }
}
void Library::classifyWorks(QHash<int,QVariantMap> *prepared){
    inferred.clear();
    struct Evidence {int rank=0,count=0;QString why;};
    QHash<QString,QMap<QString,Evidence>> votes;
    for(auto &v:library){
        const auto r=decorate(v.toMap());if(r.contains("extraKind"))continue;
        if(prepared)prepared->insert(r.value("ident").toInt(),r);
        auto &e=votes[r["groupId"].toString()][r["category"].toString()];
        if(e.rank<r["typeRank"].toInt()){e.rank=r["typeRank"].toInt();e.why=r["typeWhy"].toString();e.count=0;}
        if(e.rank==r["typeRank"].toInt())++e.count;
    }
    for(auto i=votes.cbegin();i!=votes.cend();++i){
        Evidence best;
        for(auto j=i->cbegin();j!=i->cend();++j)
            if(j->rank>best.rank||(j->rank==best.rank&&j->count>best.count)){
                inferred[i.key()]={j.key(),j->why};best=*j;
            }
    }
}
