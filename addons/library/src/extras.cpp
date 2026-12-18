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
    // Generic folder names such as Scenes or Other count only when the
    // folder sits beside exactly one work.
    bool weak=false;
};

QString kindOf(const QString &tag){
    // Titles::key folds to simplified Chinese, Japanese kanji included.
    const auto k=Titles::key(tag);
    auto has=[&](std::initializer_list<const char*> words){
        return std::any_of(words.begin(),words.end(),[&](const char *w){return k.contains(QString::fromUtf8(w));});
    };
    static const QRegularExpression credits(R"(^(?:nc|creditless|clean|textless|noncredit(?:ed)?|ノンクレジット|ノンテロップ)(op|ed|openings?|endings?)\d*$)");
    if(k.startsWith("sample"))return "样片";
    if(k.startsWith("menu"))return "菜单";
    if(has({"alternate","deleted","删减","刪減","删除","刪除","未公开","未公開","삭제","extendedscene"}))return "删减片段";
    if(const auto m=credits.match(k);m.hasMatch())return m.captured(1).startsWith('o')?"NCOP":"NCED";
    if(has({"ノンクレジット","ノンテロップ"}))return "无字幕片头片尾";
    if(k=="mv"||k.endsWith("mv")||has({"musicvideo"}))return "MV";
    if(has({"首映","发布会","發布會","见面会","見面會","路演","舞台挨拶"}))return "活动";
    if(has({"彩蛋"}))return "彩蛋";
    if(k=="pv"||k=="cm"||has({"宣传","宣傳","番宣","spot"})||k.startsWith("promo"))return "宣传片";
    if(has({"trailer","teaser","预告","預告","予告","特報","特报","片花","preview","yokoku","sneakpeek","예고","티저"}))return "预告片";
    if(has({"interview","访谈","訪談","采访","採訪","インタビュー","인터뷰"})||k=="iv")return "访谈";
    if(has({"behind"}))return "花絮";
    if(k.startsWith("scene")||k.startsWith("clip"))return "片段";
    if(k.startsWith("short"))return "短片";
    return "花絮";
}

// Words that name non-feature videos. Latin words and the bare CJK words
// need a separator before them; CJK words with a qualifier may follow the
// title directly, as in 流浪地球2终极预告.
const QString latinTags=R"(PV|CM|NCOP|NCED|(?:official[ ._-]+)?(?:trailers?|teasers?)|tv[ ._-]*spots?|promos?|sneak[ ._-]*peeks?)"
    R"(|(?:cast[ ._-]+|director[ ._-]+)?interviews?|deleted(?:[ ._-]*scenes?)?|alternate[ ._-]+(?:endings?|openings?|scenes?|takes?))"
    R"(|extended[ ._-]+scenes?|making[ ._-]*of|behind[ ._-]*the[ ._-]*scenes|featurettes?|gag[ ._-]*reels?|bloopers?|outtakes?)"
    R"(|samples?|menus?|(?:web[ ._-]*)?previews?|yokoku|IV(?=\d{2}(?!\d)))"
    R"(|(?:creditless|clean|textless|non[ ._-]?credit(?:ed)?)[ ._-]*(?:OP|ED|openings?|endings?))";
const QString musicTags=R"(MV|music[ ._-]+videos?)";
const QString cjkBare=R"(特[辑輯]|幕[后後]|彩蛋|访谈|訪談|采访|採訪|预告|預告|予告|发布会|發布會|见面会|見面會|路演|예고편|티저|메이킹|비하인드|인터뷰|삭제[ ]?장면)";
const QString cjkGlue=R"((?:正式|先导|先導|终极|終極|定档|定檔|首支|首款|最新|国际|國際|中文|官方|角色|人物|剧情|劇情|口碑|前导|前導|预热|預熱|特别|特別|电视|電視|超前|新版|首曝|曝光|发布|發佈|版|款|支)?(?:预告|預告)片)"
    R"(|(?:正式|先导|先導|终极|終極|定档|定檔|首支|首款|最新|国际|國際|中文|官方|角色|人物|剧情|劇情|口碑|前导|前導|预热|預熱|特别|特別|电视|電視|超前|新版|首曝|曝光|发布|發佈|版|款|支)(?:预告|預告))"
    R"(|(?:幕后|幕後|制作|製作|拍摄|拍攝|独家|獨家|NG)?花絮)"
    R"(|(?:幕后|幕後|制作|製作|人物|角色|拍摄|拍攝|终极|終極|独家|獨家|导演|導演|主创|主創|视效|視效|特效|动作|動作|音乐|音樂|IMAX)特[辑輯])"
    R"(|(?:独家|獨家|首曝|首支|最新)?片花|(?:导演|導演|主创|主創|演员|演員|独家|獨家|主演)(?:访谈|訪談|采访|採訪))"
    R"(|删减片段|刪減片段|删减镜头|刪減鏡頭|删除片段|刪除片段|未公开片段|未公開片段|删减戏份|刪減戲份|首映[礼禮式]|宣[传傳]片)"
    R"(|映[像畫]特典|特典映像|予告編|(?:本|特|新|劇場版?|TV|WEB|Web|次回|第[0-9一二三四五]弾|第\d{1,3}[话話集])予告)"
    R"(|特報|番宣(?:CM|PV)?|舞台挨拶|メイキング|インタビュー|ノンクレジット(?:OP|ED)?|ノンテロップ(?:OP|ED)?|未公開(?:シーン|映像))";
const QString cjkMusic=R"((?:主题曲|主題曲|片尾曲|片头曲|片頭曲|插曲|推广曲|推廣曲|宣传曲|宣傳曲|主题歌|主題歌)MV)";
const QString before=R"((?:^|[ ._【「『（(\[\-]))";
const QString after=R"(([ ._-]*\d{1,3})?(?=$|[ ._】」』）)\]\-【「『（(\[]))";

struct Marker {
    qsizetype start=-1,end=-1;
    QString tag,number;
    // cjk: written in CJK; strong: a CJK word that never starts a title.
    bool cjk=false,strong=false;
};
QList<Marker> markers(const QString &base){
    static const QRegularExpression separated("(?i)"+before+"("+latinTags+"|"+musicTags+"|"+cjkBare+"|"+cjkGlue+"|"+cjkMusic+")"+after);
    static const QRegularExpression glued("(?i)(?<=[\\p{Han}\\p{N}ぁ-ヿ])("+cjkGlue+"|"+cjkMusic+")"+after);
    static const QRegularExpression cjk(R"([\p{Han}ぁ-ヿ가-힣])");
    static const QRegularExpression strong("(?i)^(?:"+cjkGlue+"|"+cjkMusic+")$");
    QList<Marker> out;
    for(const auto *re:{&separated,&glued}){
        auto it=re->globalMatch(base);
        while(it.hasNext()){
            const auto m=it.next();
            Marker x{m.capturedStart(),m.capturedEnd(),m.captured(1),m.captured(2)};
            x.cjk=cjk.match(x.tag).hasMatch();x.strong=x.cjk&&strong.match(x.tag).hasMatch();
            if(std::none_of(out.cbegin(),out.cend(),[&](const Marker &o){return o.start<=x.start&&o.end>=x.end;}))out<<x;
        }
    }
    std::sort(out.begin(),out.end(),[](const Marker &a,const Marker &b){return a.start<b.start;});
    return out;
}

Extra detect(const QString &path){
    const QFileInfo file(QDir::fromNativeSeparators(path));
    if(!videoExtensions.contains(file.suffix().toLower()))return {};
    auto directory=file.path();
    const auto base=file.completeBaseName().normalized(QString::NormalizationForm_KC);
    static const QRegularExpression folder("(?i)^(?:"+latinTags+"|"+cjkBare+"|"+cjkGlue+R"(|extras?|bonus(?:[ ._-]*(?:features?|material|disc))?|special[ ._-]*features?|附加内容|附加內容|特典|特典视频|特典影片)$)");
    static const QRegularExpression generic(R"((?i)^(?:scenes?|clips?|shorts?|others?)$)");
    // Plex, Jellyfin and Emby name local extras "Movie (2010)-trailer".
    static const QRegularExpression suffix(R"((?i)(?<=[\p{L}\p{N})\]])-(trailers?|teasers?|featurettes?|behindthescenes|deleted(?:scenes?)?|interviews?|scenes?|clips?|shorts?|others?|extras?|samples?)$)");
    static const QRegularExpression story(R"((?i)(?:^|[ ._\[-])(?:S\d{1,2}E\d+|(?:SP|OVA|OAD|EP?)\d{1,4}|第\d+[话話集]|特别篇|特別篇)(?=$|[ ._\]-])|(?:^|[ ._])-[ ._]*(?!(?:19|20)\d\d(?!\d))\d{1,4}(?:v\d)?(?=$|[ ._\[(])|\[(?!(?:19|20)\d\d\])\d{1,4}(?:v\d)?\])");
    // "NCED_EP12" and "次回予告 第1話" name the episode they belong to.
    static const QRegularExpression owner(R"((?i)(?<=NCOP|NCED)[ ._-]*(?:EP?|#)?\d{1,4}|(?<=予告)[ ._-]*第\d{1,4}[话話集])");
    static const QRegularExpression titleYear(R"((?:^|[ ._(\[-])(?:19\d\d|20[0-3]\d)(?=$|[ ._)\]-]))");
    static const QRegularExpression leading(R"((?i)^[ ._(-]*(?:\[|720p|1080p|2160p|4k))");
    static const QRegularExpression group(R"(^\[[^\]]+\]\s*(?=\S))");
    static const QRegularExpression tech(R"((?i)[ ._(\[-](?:(?:19|20)\d{2}|(?:720|1080|2160)p|BDRip|BluRay|WEB-DL)\b.*$)");
    // A scene release ends in its group name, which may be any word.
    static const QRegularExpression release(R"((?i)(?:^|[ ._-])(?:480p|720p|1080[pi]|2160p|4k|blu-?ray|bdrip|web-?dl|webrip|hdtv|x26[45]|h\.?26[45]|hevc|remux)(?=$|[ ._-]))");
    Extra result;
    if(story.match(QString(base).remove(owner)).hasMatch())return result;
    for(int depth=0;depth<3&&directory!=".";++depth){
        const QFileInfo dir(directory);
        if(folder.match(dir.fileName()).hasMatch()){
            result.dedicated=true;result.weak=false;
            if(result.kind.isEmpty()||result.kind=="花絮")result.kind=kindOf(dir.fileName());
            result.directory=dir.path();
        }else if(depth==0&&generic.match(dir.fileName()).hasMatch()){
            // Only inside a folder named after the work, as in Plex.
            result.dedicated=result.weak=true;
            result.kind=kindOf(dir.fileName());
            result.directory=dir.path();
            auto name=QFileInfo(dir.path()).fileName();
            result.prefix=Titles::key(name.remove(group).remove(tech));
            if(result.prefix.isEmpty())return {};
        }
        directory=dir.path();
    }
    auto prefixOf=[&](qsizetype end){
        auto prefix=base.left(end).trimmed();
        return Titles::key(prefix.remove(group).remove(tech));
    };
    if(const auto m=suffix.match(base);m.hasMatch()&&!release.match(base).hasMatch()){
        if(!result.dedicated){
            result.directory=file.path();
            result.prefix=prefixOf(m.capturedStart());
            if(result.prefix.isEmpty())return {};
        }
        result.weak=false;
        result.kind=kindOf(m.captured(1));
        return result;
    }
    for(const auto &m:markers(base)){
        if(!result.dedicated){
            // "The Interview (2014)" and "Interview with …" are titles.
            const auto tail=base.mid(m.end);
            const bool bracket=m.start<base.size()&&QStringLiteral("[【「『（(").contains(base.at(m.start));
            const bool scene=m.tag.startsWith("sample",Qt::CaseInsensitive)&&tail.startsWith('-');
            if(!m.strong&&titleYear.match(tail).hasMatch())continue;
            if(m.start==0&&!tail.isEmpty()&&m.number.isEmpty()&&!m.cjk&&!bracket&&!scene&&!leading.match(tail).hasMatch())continue;
            result.directory=file.path();
            result.prefix=prefixOf(m.start);
            if(result.prefix=="the"||result.prefix=="an"||result.prefix=="a")continue;
        }
        result.weak=false;
        result.kind=kindOf(m.tag);
        return result;
    }
    return result;
}

const QRegularExpression &partMarker(){
    static const QRegularExpression re(R"((?i)(?:^|[ ._\[(-])(?:cd|dis[ck]|part|pt)[ ._-]*\d{1,2}(?=$|[ ._\])-])|(?:^|[ ._-])[上中下](?:集|部|篇)?(?=$|[ ._-]))");
    return re;
}
}

QString extraVideoKind(const QString &path){
    const auto extra=detect(path);
    return extra.weak?QString():extra.kind;
}

// Attach an extra only to a unique work. Never use fuzzy search, file size
// or duration to choose that work. A manual edit remains authoritative.
void Library::linkExtras(QVariantList &rows)const{
    QHash<int,Extra> extras;
    QSet<QString> folders;
    auto choice=[&](const QVariantMap &r){return prefs.value("items/"+r["ident"].toString()+"/extra").toString();};
    for(int i=0;i<rows.size();++i){
        const auto r=rows[i].toMap();
        const auto pinned=choice(r);
        if(pinned=="no")continue;
        auto marker=detect(r["path"].toString());
        if(marker.kind.isEmpty()&&pinned=="yes")marker={"花絮",{},QFileInfo(r["path"].toString()).absolutePath()};
        if(marker.kind.isEmpty())continue;
        extras.insert(i,marker);folders.insert(marker.directory);
    }
    // Index the works of all other files once: their folders for nearby
    // extras, and the longest version of each film.
    QHash<QString,QMap<QString,int>> candidates;
    QHash<QString,int> longest;
    QHash<int,QString> groups;
    for(int i=0;i<rows.size();++i){
        if(extras.contains(i))continue;
        const auto r=rows[i].toMap();
        const auto main=decorate(r);
        const auto id=main["groupId"].toString();
        groups.insert(i,id);
        auto dir=QFileInfo(r["path"].toString()).absolutePath();
        for(int depth=0;depth<3;++depth,dir=QFileInfo(dir).absolutePath())
            if(folders.contains(dir))candidates[dir].insert(id,i);
        if(!main["ep"].toString().isEmpty()||main["manualGroup"].toBool())continue;
        const auto seconds=r["duration"].toInt();
        if(seconds>=2400&&(!longest.contains(id)||seconds>rows[longest[id]].toMap()["duration"].toInt()))longest[id]=i;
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
            // A scene sample carries the release group in front of the title.
            if(!extra.prefix.isEmpty()&&extra.kind!="样片"){
                bool found=false;
                for(const auto &name:main["aliases"].toStringList())if(Titles::key(name)==extra.prefix){found=true;break;}
                if(!found)continue;
            }
            if(parent!=-1){parent=-1;break;}
            parent=i;
        }
        // Elsewhere, only a work with exactly this file's own work key.
        if(parent<0&&!extra.weak){
            const auto own=decorate(r)["groupId"].toString();
            for(auto g=groups.cbegin();g!=groups.cend();++g)if(g.value()==own){parent=g.key();break;}
        }
        if(parent<0){
            if(extra.weak)continue;
            // Still not a film: keep it out of versions and room matching.
            r["extraLabel"]=extra.kind;r["extraOrphan"]=true;
            rows[it.key()]=r;
            continue;
        }
        r["extraParent"]=rows[parent];
        r["extraLabel"]=extra.kind;
        rows[it.key()]=r;
    }
    // A file far shorter than another version of the same film is not a
    // version of it. Duration only moves it within its own work.
    for(auto it=groups.cbegin();it!=groups.cend();++it){
        const auto main=longest.find(it.value());
        if(main==longest.cend()||main.value()==it.key())continue;
        auto r=rows[it.key()].toMap();
        const auto seconds=r["duration"].toInt();
        if(seconds<=0||seconds*2>=rows[main.value()].toMap()["duration"].toInt()||!r["ep"].toString().isEmpty()||choice(r)=="no"
           ||partMarker().match(QFileInfo(r["path"].toString()).completeBaseName()).hasMatch())continue;
        r["extraParent"]=rows[main.value()];
        r["extraLabel"]="疑似附加";
        rows[it.key()]=r;
    }
}
