#include "movie_search.h"
#include "titles.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace MovieSearch {
namespace {
bool han(const QString &s){
    static const QRegularExpression re(R"(\p{Han})");
    return re.match(s).hasMatch();
}
bool latin(const QString &s){
    static const QRegularExpression re(R"([a-zA-Z])"),other(R"([\p{Han}ぁ-ヿ가-힣])");
    return re.match(s).hasMatch()&&!other.match(s).hasMatch();
}
void append(QStringList &list,QString s){
    s=s.simplified();
    if(!s.isEmpty()&&s.size()<=80&&!list.contains(s,Qt::CaseInsensitive))list<<s;
}
// Release parsing turns dots into spaces. Restore only a known fractional
// sequel, so "2.5" cannot also become a match for a film numbered "25".
QString sequelName(const QString &s){
    static const QRegularExpression fraction(R"((\d)(?:[. ]5|[. ]1[. ]2)(?=$|[. :_-]))");
    if(!s.contains('5')&&!s.contains('2'))return s;
    const auto m=fraction.match(s);
    if(!m.hasMatch())return s;
    const auto prefix=s.left(m.capturedStart()+1);
    if(Titles::numberedFilmYear(prefix+"½").isEmpty())return s;
    return prefix+"½"+s.mid(m.capturedEnd());
}
QString normalizeQuality(QString q){
    q=q.toLower();
    return q=="4k"||q=="uhd"||q=="2160p"?"4K":q;
}
}
QString Query::english()const{
    for(const auto &name:aliases)if(latin(name))return name;
    return {};
}
QString Query::cacheKey()const{return Titles::key(title)+"/"+year;}
bool Query::needsLookup()const{
    static const QRegularExpression unsafe(R"([\\/?&=#\x00-\x1fぁ-ヿ]|://|www\.|\.(?:mkv|mp4|avi|torrent)\b)",QRegularExpression::CaseInsensitiveOption);
    return !episodic&&editionTitles.isEmpty()&&han(title)&&title.size()<=64&&!unsafe.match(title).hasMatch()
        &&english().isEmpty()&&!Titles::animated(title);
}
QUrl Query::lookupUrl()const{
    return QUrl::fromEncoded("https://www.wikidata.org/w/api.php?action=wbsearchentities&format=json&language=zh&uselang=en&type=item&limit=10&search="+QUrl::toPercentEncoding(Titles::convert(title)));
}
void Query::applyTranslation(const QStringList &translation){
    if(translation.size()<2)return;
    append(aliases,translation.first());
    matchedYears=translation.mid(1);
}
Query plan(const QString &input,const QVariantList &publicRecords){
    Query q;
    q.input=input.simplified().left(80);
    q.title=q.input.normalized(QString::NormalizationForm_KC);
    q.title.replace("1⁄2","½").replace("1⁄3","⅓");
    static const QRegularExpression episode(R"((?i)(?:^|[\s._-])(?:s(\d{1,2})(?:e(\d{1,4}))?|ep?(\d{1,4}))$|第\s*(\d{1,4})\s*([集话話季])$)");
    static const QRegularExpression suffix(R"((?i)(?:^|[\s.,(\[]+|(?<=\p{Han}))((?:18[89]|19\d|20[0-3])\d|(?:2160|1080|720|480)p|4k|uhd)(?:年(?:版)?)?[)\]]?$)");
    // Strip qualifiers from the end only. Never eat 1917 or the 2049 in
    // Blade Runner 2049 when they are part of a known title.
    static const QRegularExpression numbered(R"(\s+(\d{2,3})$)");
    while(!q.title.isEmpty()){
        if(!Titles::filmNames(q.title,q.year).isEmpty()||!Titles::numberedFilmYear(q.title).isEmpty())break;
        static const QRegularExpression type(R"(\s+(动画|動畫|动漫|動漫|电影|電影|电视剧|電視劇)$)");
        auto t=type.match(q.title);
        if(t.hasMatch()&&t.capturedStart()>0&&q.kind.isEmpty()){
            q.kind=Titles::convert(t.captured(1));q.title.truncate(t.capturedStart());continue;
        }
        auto m=suffix.match(q.title);
        if(m.hasMatch()&&m.capturedStart()>0){
            const auto term=m.captured(1);
            if(term.back().isDigit()&&q.year.isEmpty())q.year=term;
            else if(!term.back().isDigit()&&q.quality.isEmpty())q.quality=normalizeQuality(term);
            else break;
        }else{
            m=episode.match(q.title);
            if(!m.hasMatch()&&!q.episodic){
                const auto n=numbered.match(q.title);
                if(n.hasMatch()&&n.capturedStart()>0&&Titles::animated(q.title.left(n.capturedStart()))){
                    q.episodic=true;q.episode=n.captured(1).toInt();
                    q.title.truncate(n.capturedStart());q.title=q.title.trimmed();
                    continue;
                }
            }
            if(!m.hasMatch()||m.capturedStart()<=0||q.episodic)break;
            q.episodic=true;
            q.season=m.captured(1).toInt();
            q.episode=qMax(m.captured(2).toInt(),m.captured(3).toInt());
            if(m.captured(5)=="季")q.season=m.captured(4).toInt();
            else if(!m.captured(4).isEmpty())q.episode=m.captured(4).toInt();
        }
        q.title.truncate(m.capturedStart());q.title=q.title.trimmed();
    }
    if(!q.episodic)q.title=sequelName(q.title);
    q.aliases=q.episodic?Titles::names(q.title):Titles::filmNames(q.title,q.year);
    if(!q.episodic&&q.year.isEmpty()&&q.aliases.isEmpty()){
        const auto unique=Titles::numberedFilmYear(q.title);
        if(!unique.isEmpty()){
            q.aliases=Titles::filmNames(q.title,unique);
            q.matchedYears<<unique;
        }
    }
    if(!q.year.isEmpty()&&!q.aliases.isEmpty()&&Titles::filmNames(q.title).isEmpty())q.matchedYears<<q.year;
    if(!q.episodic){
        const auto possible=Titles::editions(q.title,q.year);
        for(const auto &f:possible)append(q.editionTitles,f.names.first());
        if(possible.size()==1){
            q.aliases=possible.first().names;
            q.matchedYears=possible.first().years;
        }
    }
    const auto token=Titles::key(q.title);
    // Only an exact public name + explicit year may select an external ID.
    // A series query, fuzzy suggestion, private edit or undated remake cannot.
    if((q.aliases.isEmpty()||!q.year.isEmpty())&&q.editionTitles.size()<=1&&!q.episodic&&token.size()>=2){
        QSet<QString> originals,ids;
        QStringList labels,years;
        for(const auto &ref:publicRecords){
            const auto row=ref.toMap();
            const auto year=row["year"].toString();
            if(row.contains("custom")||row["series"].toBool()||(!q.year.isEmpty()&&year!=q.year))continue;
            const auto names=row["names"].toStringList();
            if(std::none_of(names.cbegin(),names.cend(),[&](const auto &name){return Titles::key(name)==token;}))continue;
            for(const auto &name:names)if(latin(name))originals<<Titles::key(name);
            if(!q.year.isEmpty()){
                auto links=row["providerIds"].toStringList();
                links<<row["providerId"].toString();
                for(const auto &id:links)
                    if(id.startsWith("imdb:")&&Titles::validId(id))ids.insert(id.mid(5));
            }
            labels.append(names);append(years,year);
        }
        if(originals.size()==1&&ids.size()<=1){
            if(q.aliases.isEmpty()){q.aliases=labels;q.matchedYears=years;}
            if(ids.size()==1&&(q.english().isEmpty()||originals.contains(Titles::key(q.english()))))q.imdb=*ids.cbegin();
        }
    }
    if(q.aliases.isEmpty()&&!q.episodic&&q.editionTitles.isEmpty()){
        q.aliases=Titles::suggestion(q.title);
        for(const auto &label:std::as_const(q.aliases))
            if(han(label)){q.suggestion=label;break;}
    }
    append(q.aliases,q.title);
    return q;
}
QStringList identify(const QByteArray &json,const Query &query,QVariantMap *verified){
    if(verified)verified->clear();
    static const QRegularExpression validId("^Q[1-9][0-9]{0,12}$");
    QSet<QString> ids;
    QString chineseName;
    static const QRegularExpression year(R"(^(18[89]\d|19\d\d|20[0-3]\d)\b.{0,65}\b(?:film|movie)\b)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reject(R"(\b(?:series|festival|director|actor|actress|producer|soundtrack|award|novel|trailer|game|writer|company|editor|critic|filmmaker|screenwriter|disambiguation)\b)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bad(R"([\\/?&=#\x00-\x1f]|://|www\.)",QRegularExpression::CaseInsensitiveOption);
    const auto token=Titles::key(query.title);
    QStringList result;
    for(const auto &v:QJsonDocument::fromJson(json).object()["search"].toArray()){
        auto row=v.toObject(),match=row["match"].toObject();
        if(!match["language"].toString().startsWith("zh")||Titles::key(match["text"].toString())!=token)continue;
        const auto label=row["label"].toString().simplified(),description=row["description"].toString();
        const auto y=year.match(description).captured(1);
        if(y.isEmpty()||(!query.year.isEmpty()&&y!=query.year)||reject.match(description).hasMatch()
           ||!latin(label)||label.size()>80||bad.match(label).hasMatch())continue;
        if(result.isEmpty())result<<label;
        if(Titles::key(label)!=Titles::key(result.first()))return {};
        append(result,y);
        ids.insert(row["id"].toString());
        chineseName=match["text"].toString();
    }
    // Only a single public entity with an exact name and year is
    // suitable for a persistent local reference. Never store the input.
    if(verified&&result.size()==2&&ids.size()==1&&validId.match(*ids.cbegin()).hasMatch()){
        *verified={{"providerId","wikidata:"+*ids.cbegin()},{"year",result.last()},
                   {"series",false},{"names",QStringList{chineseName,result.first()}}};
    }
    return result;
}
QStringList Query::terms(bool international)const{
    QStringList out;
    if(episodic)return {input};
    auto suffix=year.isEmpty()?QString():" "+year;
    append(out,year.isEmpty()||!quality.isEmpty()?input:title+suffix);
    if(editionTitles.size()>1){
        for(const auto &name:editionTitles)append(out,name);
        return out.mid(0,4);
    }
    auto en=english();
    if(international&&!en.isEmpty())append(out,en+suffix);
    if(en.contains(u'½'))append(out,QString(en).replace(u'½',".5")+suffix);
    for(const auto &name:aliases)if(han(name)&&Titles::key(name)!=Titles::key(title)){
        append(out,Titles::convert(name)+suffix);break;
    }
    // On Chinese sites try the dictionary spelling before an English fallback.
    if(!international)for(const auto &name:aliases)if(han(name)&&Titles::key(name)==Titles::key(title)){
        append(out,Titles::convert(name)+suffix);break;
    }
    if(!international&&!en.isEmpty())append(out,en+suffix);
    if(international&&!matchedYears.isEmpty()&&han(title))
        for(const auto &name:aliases)if(latin(name)&&Titles::key(name)!=Titles::key(en))append(out,name+suffix);
    if(!year.isEmpty()&&en.isEmpty())append(out,title);
    if(!quality.isEmpty())append(out,title+suffix);
    if(!en.isEmpty()&&!year.isEmpty())append(out,en);
    if(!kind.isEmpty())append(out,title+suffix);
    static const QRegularExpression sep(R"([\s:：·・\-–—]+)");
    for(const auto &label:aliases){
        if(!han(label)||label.size()<4)continue;
        const auto parts=Titles::convert(label).split(sep,Qt::SkipEmptyParts);
        if(parts.size()!=2||parts.first().size()<2||parts.last().size()<2)continue;
        for(const auto &join:QStringList{"："," ",":","","-"})append(out,parts.join(join)+suffix);
        break;
    }
    if(!en.isEmpty())append(out,QString(en).replace(sep," ")+suffix);
    if(!international&&han(title))append(out,Titles::convert(title,true)+suffix);
    return out.mid(0,8);
}

bool Query::acceptsYear(const QString &value)const{
    return year.isEmpty()||value.isEmpty()||year==value;
}

// Only stop expanding for strong matches. A weaker match can still be useful
// in the results, but must not crowd out the requested edition or quality.
bool Query::exactRelease(const QVariantMap &row,const QSet<QString> &wanted)const{
    const auto y=row.value("year").toString();
    if(!acceptsYear(y)||(!year.isEmpty()&&y.isEmpty())||editionTitles.size()>1)return false;
    if(!matchedYears.isEmpty()&&!y.isEmpty()&&!matchedYears.contains(y))return false;
    if(editionTitles.size()==1&&y.isEmpty())return false;
    if(!quality.isEmpty()&&quality!=row.value("quality").toString())return false;
    if(season&&season!=row.value("season").toInt())return false;
    if(episode&&episode!=row.value("episode").toInt())return false;
    if(!kind.isEmpty()){
        const auto category=Titles::convert(row.value("category").toString());
        if(kind!=category&&!((kind=="动画"||kind=="动漫")&&(category=="动画"||category=="动漫")))return false;
    }
    if(!episodic&&row.value("explicitSeries").toBool()&&!Titles::animated(title)&&!english().isEmpty())return false;
    auto names=row.value("names").toStringList();
    names<<row.value("primary").toString();
    const bool half=english().contains(u'½');
    return std::any_of(names.cbegin(),names.cend(),[&](const auto &s){return wanted.contains(Titles::key(half?sequelName(s):s));});
}

QVariantList rank(const Query &q,const QVariantList &entries,const QVariantList &references){
    // Attach aliases only to exact matches in this result set, never to the
    // persistent library or to another film sharing a translated name.
    QSet<QString> wanted;
    for(const auto &alias:q.aliases)wanted.insert(Titles::key(alias));
    wanted.remove(QString());
    const auto literal=Titles::key(q.title);
    const bool movie=!q.episodic&&!Titles::animated(q.title)&&(!Titles::filmNames(q.title,q.year).isEmpty()||!q.matchedYears.isEmpty());
    // For translated Latin names, require full word boundaries. "Life of
    // Pie" must not be a hit for "Life of Pi", even in a longer title.
    static const QRegularExpression words(R"([^\p{L}\p{N}]+)");
    auto phrase=[](QString name){return name.normalized(QString::NormalizationForm_KC).toCaseFolded().replace(words," ").trimmed();};
    QSet<QString> phrases;
    for(const auto &name:q.aliases)if(latin(name))phrases.insert(" "+phrase(name)+" ");
    const bool half=q.english().contains(u'½');
    QVariantList scoped;
    for(const auto &v:entries){
        auto row=v.toMap();
        const auto year=row["year"].toString();
        auto names=row["alternates"].toStringList();
        names.prepend(row["title"].toString());
        if(half)for(auto &name:names)name=sequelName(name);
        // A local release title may end in "(Original Title" when
        // the parser cut at the following year inside parentheses.
        const auto secondary=row["title"].toString().section('(',-1).trimmed();
        if(row["title"].toString().contains('(')&&wanted.contains(Titles::key(secondary)))names<<secondary;
        const auto exact=std::any_of(names.cbegin(),names.cend(),[&](const auto &s){return wanted.contains(Titles::key(s));});
        if(movie&&exact&&!row["explicitSeries"].toBool()&&!year.isEmpty()
           &&(q.matchedYears.isEmpty()||q.matchedYears.contains(year))){
            row["series"]=false;
            row["movie"]=true;
        }
        if(q.editionTitles.isEmpty()&&!row["series"].toBool()&&!q.episodic&&q.aliases.size()>1
           &&(year.isEmpty()||q.matchedYears.isEmpty()||q.matchedYears.contains(year))
           &&exact){
            row["metaNames"]=q.aliases;
        }
        scoped<<row;
    }
    auto matches=Titles::resolve(scoped,references);
    for(int i=0;i<matches.size();++i){
        auto match=matches[i].toMap();
        const auto row=entries[i].toMap();
        auto names=match["names"].toStringList();
        names.append(row["alternates"].toStringList());
        names<<row["title"].toString();
        int score=0;
        match["movie"]=scoped[i].toMap()["movie"].toBool();
        if(scoped[i].toMap().contains("metaNames")){
            for(const auto &alias:q.aliases)if(han(alias)){match["display"]=Titles::convert(alias);break;}
            if(!q.english().isEmpty()){
                match["lookup"]=q.english();
                if(match["original"].toString().isEmpty())match["original"]=q.english();
            }
        }
        for(const auto &name:std::as_const(names)){
            const auto key=Titles::key(half?sequelName(name):name);
            if(wanted.contains(key)){score=1000;break;}
            for(const auto &token:wanted){
                if(token.size()<2||!han(token))continue;
                if(key.startsWith(token))score=qMax(score,640);
                else if(key.contains(token))score=qMax(score,520);
            }
            if(!phrases.isEmpty()){
                const auto clean=" "+phrase(name)+" ";
                if(q.aliases.size()==1&&literal.size()>=4&&!q.title.contains(' ')&&clean.startsWith(" "+literal))score=qMax(score,450);
                for(const auto &p:phrases)if(p.size()>4&&clean.contains(p))score=qMax(score,clean.startsWith(p)?640:520);
            }
        }
        // A provider may return its entire trending feed on a miss. Only
        // consider title fields, never release groups, codecs or seed counts.
        if(!score&&han(q.title)&&literal.size()>=3&&Titles::matches({},q.title,names))score=410;
        // Year is a strong disambiguator, availability and seeds break ties
        // only after relevance. Never filter out a release missing a year.
        if(score){
            const auto year=row["year"].toString();
            if(!q.year.isEmpty()&&year==q.year)score+=260;
            if(q.season)score+=row["season"].toInt()==q.season?100:-100;
            if(q.episode)score+=row["episode"].toInt()==q.episode?140:-140;
            if(!q.quality.isEmpty()&&q.quality==row["quality"].toString())score+=40;
            if(!q.episodic&&!q.english().isEmpty()&&han(q.title)&&row["series"].toBool()&&!Titles::animated(q.title))score-=120;
            score=qMax(1,score);
        }
        if(q.editionTitles.size()==1){
            if(match["canonical"].toString()!=q.editionTitles.first())score=0;
        }else if(!q.acceptsYear(row["year"].toString()))score=0;
        if(score&&!q.kind.isEmpty()){
            const auto kind=Titles::convert(row["category"].toString());
            const bool anime=q.kind=="动画"||q.kind=="动漫";
            if(kind==q.kind||(anime&&(kind=="动漫"||kind=="动画"||match["animated"].toBool())))score+=180;
        }
        if(score&&!q.suggestion.isEmpty()&&Titles::key(row["title"].toString())!=Titles::key(q.title))score=qMin(score,430);
        if(score&&match["edition"]=="版本待确认")score=qMin(score,300);
        match["caption"]=Titles::caption(match["display"].toString(),match["original"].toString());
        match["score"]=score;
        matches[i]=match;
    }
    return matches;
}
}
