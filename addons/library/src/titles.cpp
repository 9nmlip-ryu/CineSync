#include "titles.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace Titles {
static QString script(QString s,bool traditional){
    static const QRegularExpression han(R"(\p{Han})");
    if(!han.match(s).hasMatch())return s;
#ifdef Q_OS_WIN
    const DWORD mode=traditional?LCMAP_TRADITIONAL_CHINESE:LCMAP_SIMPLIFIED_CHINESE;
    QString out(s.size(),Qt::Uninitialized);
    const int n=LCMapStringEx(LOCALE_NAME_INVARIANT,mode,reinterpret_cast<LPCWSTR>(s.utf16()),s.size(),
                              reinterpret_cast<LPWSTR>(out.data()),out.size(),nullptr,nullptr,0);
    if(n>0)s=out.left(n);
#elif defined(Q_OS_MACOS)
    auto original=s.toCFString();
    auto out=CFStringCreateMutableCopy(nullptr,0,original);
    if(CFStringTransform(out,nullptr,traditional?CFSTR("Simplified-Traditional"):CFSTR("Traditional-Simplified"),false))
        s=QString::fromCFString(out);
    CFRelease(out);CFRelease(original);
#endif
    return s;
}
QString convert(const QString &text,bool traditional){return script(text.normalized(QString::NormalizationForm_KC),traditional);}
QString simplified(QString text){return script(std::move(text),false);}

QString key(const QString &text){
    static const QRegularExpression noise(R"([^\p{L}\p{N}]+)");
    return convert(text).toCaseFolded().remove(noise);
}

namespace {
bool chinese(const QString &s){
    static const QRegularExpression han(R"(\p{Han})"),kana(R"([\x{3040}-\x{30ff}])");
    static const QRegularExpression prefix(R"(^\s*(?:剧场版|劇場版|電影版|电影版))");
    return han.match(QString(s).remove(prefix)).hasMatch()&&!kana.match(s).hasMatch();
}
struct Dictionary {
    QVariantList groups;
    QHash<QString,QStringList> byName;
    QHash<QString,QStringList> films;
    QHash<QString,QString> numberedFilms;
    QHash<QString,QList<FilmEdition>> editions;
    QSet<QString> animation;
    Dictionary(){
        QFile filmsFile(":/film-names.json");
        if(filmsFile.open(QIODevice::ReadOnly)){
            for(const auto &v:QJsonDocument::fromJson(filmsFile.readAll()).array()){
                const auto entry=v.toObject();
                const auto prefix=entry["year"].toString()+"/";
                const auto group=(v.isArray()?v:entry["names"]).toVariant().toStringList();
                for(const auto &name:group){
                    const auto k=key(name);
                    films.insert(prefix+k,group);
                    // A short numeric sequel may lack a year. Only an exact,
                    // uniquely dated film alias can disambiguate that number.
                    if(k.isEmpty()||!k.back().isDigit()||prefix=="/")continue;
                    const auto year=entry["year"].toString();
                    if(!numberedFilms.contains(k))numberedFilms.insert(k,year);
                    else if(numberedFilms.value(k)!=year)numberedFilms[k].clear();
                }
                if(!entry["edition"].toString().isEmpty()&&group.size()>=2){
                    QStringList years{entry["year"].toString()};
                    years.append(entry["otherYears"].toVariant().toStringList());
                    FilmEdition edition{entry["edition"].toString(),years,group};
                    QSet<QString> seen;
                    for(const auto &name:group){
                        auto k=key(name);
                        if(!seen.contains(k))editions[k]<<edition;
                        seen.insert(k);
                    }
                }
            }
        }
        for(QString file:{":/series-aliases.json",":/movie-aliases.json"}){
            QFile input(file);
            if(!input.open(QIODevice::ReadOnly))continue;
            for(auto v:QJsonDocument::fromJson(input.readAll()).array()){
                const auto group=v.toVariant().toStringList();
                if(group.isEmpty())continue;
                groups.append(QVariant(group));
                for(const auto &name:group){
                    const auto k=key(name);
                    byName.insert(k,group);
                    if(file.startsWith(":/series"))animation.insert(k);
                }
            }
        }
    }
};
const Dictionary &dictionary(){static const Dictionary d;return d;}

QStringList splitNames(QString title){
    // Only explicit alternate names are evidence. Release metadata and
    // arbitrary neighbouring brackets are not alternate titles.
    static const QRegularExpression separator(R"(\s*[/／|｜]\s*)");
    static const QRegularExpression tag(R"((?i)^(?:\d+|v\d+|[48]k|(?:480|720|1080|2160)[pi]?|BD(?:Rip|MV)?|WEB(?:[- ]?DL|Rip)?|HEVC|AVC|[xh]26[45]|CH[ST]|BIG5|GB|RAW[S]?|[简簡繁中日英双雙][体體日英繁中字幕语語]+|.*(?:字幕[组組社]|解[禁除]版|修正[版]?|修正中|无修|無修|合集|全集))$)");
    static const QRegularExpression ends(R"(^[\s\[\]【】()（）\-]+|[\s\[\]【】()（）\-]+$)");
    title=title.simplified();
    // A release may put both titles side by side, without a slash. Require
    // a substantial script boundary, never split a mixed name like "F1 狂飙飞车".
    static const QRegularExpression adjacent(R"(^([\p{Han}ぁ-ヿ][\p{Han}ぁ-ヿ！!？?· ，、：:]{2,}?)\s*[-_–— ]+\s*([A-Za-z][A-Za-z0-9.'’!:?&\- ]{3,})$)");
    static const QRegularExpression reversed(R"(^([A-Za-z][A-Za-z0-9.'’!:?&\- ]{3,}?)\s*[-_–— ]+\s*([\p{Han}ぁ-ヿ][\p{Han}ぁ-ヿ！!？?· ，、：:]{2,})$)");
    auto pair=adjacent.match(title);if(!pair.hasMatch())pair=reversed.match(title);
    if(pair.hasMatch()){
        const auto a=pair.captured(1).trimmed(),b=pair.captured(2).trimmed();
        const auto latin=chinese(a)?b:a;
        static const QRegularExpression technical(R"((?i)\b(?:web|dl|remux|hdr|sub|subs|hevc|avc|bd|blu|season|part|movie|ova|special|final|version|episode|uncut)\b)");
        if(!technical.match(latin).hasMatch()&&!tag.match(latin).hasMatch()&&
           (latin.contains(' ')||!filmNames(latin).isEmpty()))title=a+" / "+b;
    }
    // "中文名 (Original Title)" is common in both filenames and feeds.
    static const QRegularExpression bilingual(R"(^(.{2,100}?)\s*[(（]([^()（）]{2,100})[)）]$)");
    const auto m=bilingual.match(title);
    if(m.hasMatch()&&chinese(m.captured(1))!=chinese(m.captured(2))&&!tag.match(m.captured(2)).hasMatch())
        title=m.captured(1)+" / "+m.captured(2);
    title.remove(ends);
    if(!filmNames(title).isEmpty())return {title};
    auto parts=title.split(separator,Qt::SkipEmptyParts);
    QStringList names;
    for(auto part:parts){
        part=part.remove(ends).trimmed();
        if(part.size()<2||part.size()>150||tag.match(part).hasMatch())continue;
        names<<part;
    }
    if(names.isEmpty()||names.size()>6)return {title};
    // Keep names such as Fate/stay night intact.
    if(names.size()>1&&!title.contains('|')&&!title.contains(QChar(0xff5c))&&
       std::none_of(names.cbegin(),names.cend(),chinese))return {title};
    return names;
}

// Search may tolerate a small gap inside one name. Never use this path for
// merging works, selecting a file, matching a download or starting playback.
bool nearby(const QString &name,const QString &token){
    if(token.size()<2||token.size()>48||name.size()>200||token.front().isDigit())return false;
    const bool han=chinese(token);
    if(!han&&token.size()<4)return false;
    const int extra=token.size()<4?1:2;
    for(auto i=name.indexOf(token.front());i>=0;i=name.indexOf(token.front(),i+1)){
        qsizetype j=1;
        for(auto k=i+1;k<name.size()&&k<i+token.size()+extra&&j<token.size();++k)
            if(name[k]==token[j])++j;
        if(j==token.size())return true;
    }
    return false;
}
}

QString caption(const QString &display,const QString &original){
    const auto name=original.simplified();
    if(!chinese(display)||name.isEmpty()||key(display).contains(key(name)))return display;
    return display+"（"+name+"）";
}
QVariantList aliases(){return dictionary().groups;}
QString cleanTitle(QString title){
    // Compare the two *whole* labels, never strip a distinct second language.
    static const QRegularExpression film(R"((?:剧场版|劇場版|电影版|電影版))");
    auto it=film.globalMatch(title);
    if(it.hasNext()){
        auto first=it.next();
        if(first.capturedStart()==0&&it.hasNext()){
            const auto split=it.next().capturedStart();
            const auto a=title.left(split).trimmed();
            if(key(a).size()>=7&&key(a)==key(title.mid(split)))return a;
        }
    }
    return title;
}

// Suggestions are deliberately separate from names(): no fuzzy evidence in
// grouping, automatic downloads, file operations or artwork identity.
QStringList suggestion(const QString &title){
    const auto input=key(title);
    if(input.size()<4||input.size()>48||!chinese(input))return {};
    QStringList match;
    for(const auto &v:dictionary().groups){
        const auto family=v.toStringList();
        for(const auto &label:family){
            const auto name=key(label);
            if(!chinese(name)||name==input)continue;
            bool possible=name.contains(input)||nearby(name,input);
            if(!possible&&name.size()==input.size()&&input.size()>=5){
                int edits=0;
                for(int i=0;i<input.size();++i)if(name[i]!=input[i]){
                    if(name[i].isDigit()||input[i].isDigit()){edits=2;break;}
                    ++edits;
                }
                possible=edits==1;
            }
            if(!possible)continue;
            if(!match.isEmpty()&&match!=family)return {};
            match=family;
            break;
        }
    }
    return match;
}
QStringList names(const QString &title){return dictionary().byName.value(key(title));}
QList<FilmEdition> editions(const QString &title,const QString &year){
    auto possible=dictionary().editions.value(key(title));
    if(!year.isEmpty())possible.removeIf([&](const auto &f){return !f.years.contains(year);});
    return possible;
}

QString numberedFilmYear(const QString &title){
    return dictionary().numberedFilms.value(key(title));
}
QStringList filmNames(const QString &title,const QString &year){
    const auto &d=dictionary();
    const auto k=key(title);
    const auto specific=d.films.constFind(year+"/"+k);
    if(specific!=d.films.cend())return *specific;
    // Some releases write a fractional sequel as "2.5" or "33 1 3".
    // Only recover an exact dated title WITH its distinctive subtitle and
    // a fractional spelling in the alias set. Never drop an ordinary number.
    if(!year.isEmpty()){
        static const QRegularExpression fraction(R"(^(.{4,}?\b\d{1,2})[. ](?:5|1[. ][23])[. :_-]+([\p{L}][\p{L} _-]{6,})$)");
        auto m=fraction.match(title);
        if(m.hasMatch()){
            const auto variant=d.films.value(year+"/"+key(m.captured(1)+" "+m.captured(2)));
            for(const auto &label:variant)
                if(label.contains(u'½')||label.contains(u'⅓'))return variant;
        }
    }
    return d.films.value("/"+k,d.byName.value(k));
}
bool animated(const QString &title){return dictionary().animation.contains(key(title));}

QVariantList resolve(const QVariantList &input,const QVariantList &referenceData){
    auto references=referenceData;
    // Resolve remakes before alias expansion. A shared translation can
    // identify several releases, but an original title or year narrows it.
    QVariantList entries;
    for(const auto &v:input){
        auto r=v.toMap();
        if(r.value("series",!r["ep"].toString().isEmpty()).toBool()){
            // Strip explicit season labels only. A bare number can be a sequel.
            auto base=[](QString s){
                static const QRegularExpression suffix(R"((?i)(?:[ ._-]+S(?:eason)?[ ._-]*\d{1,2}|第\s*[0-9一二三四五六七八九十]{1,2}\s*[季期]|[ ._-]+\d{1,2}(?:st|nd|rd|th)[ ._-]+season)\s*$)");
                auto clean=QString(s).remove(suffix).trimmed();
                return clean.size()>=2?clean:s;
            };
            r["title"]=base(r["title"].toString());
            auto names=r["metaNames"].toStringList()+r["alternates"].toStringList();
            for(auto &name:names)name=base(name);
            names.removeDuplicates();r["metaNames"]=names;
        }else{
            const auto year=r["year"].toString();
            const auto title=r["title"].toString();
            auto labels=QStringList{title}+splitNames(title)+r["metaNames"].toStringList()+r["alternates"].toStringList();
            QMap<QString,FilmEdition> candidates;
            bool recognized=false;
            for(const auto &label:std::as_const(labels)){
                auto choices=editions(label);
                if(choices.isEmpty())continue;
                QMap<QString,FilmEdition> subset;
                for(const auto &f:choices){
                    const auto &id=f.names.first();
                    if((!recognized||candidates.contains(id))&&(year.isEmpty()||f.years.contains(year)))subset[id]=f;
                }
                candidates=subset;recognized=true;
            }
            if(candidates.size()==1){
                const auto &film=candidates.first();
                r["edition"]=film.label;
                r["year"]=film.years.first();
                r["title"]=film.names.first();
                r["metaNames"]=film.names;
            }else if(recognized&&year.isEmpty())r["edition"]="版本待确认";
        }
        entries<<r;
    }
    reconcile(entries,references);
    // Build the complete graph first: a bilingual listing may arrive after
    // either monolingual release. Keep film years and film/series separate.
    QStringList rows;
    QHash<QString,QString> parents;
    QHash<QString,QStringList> labels;
    QHash<QString,QSet<QString>> linkedFamilies;
    QList<QStringList> links;
    auto root=[&](QString k){
        const auto first=k;
        while(parents.contains(k))k=parents.value(k);
        if(first!=k)parents[first]=k;
        return k;
    };
    auto scopeOf=[](const QVariantMap &r){
        const bool series=r.value("series",!r["ep"].toString().isEmpty()).toBool();
        return series?QString("s/"):"m/"+r["year"].toString()+"/";
    };
    auto family=[](const QString &scope,const QString &name){
        return scope.startsWith("m/")?filmNames(name,scope.section('/',1,1)):names(name);
    };
    auto familyKey=[&](const QString &scope,const QString &s){
        const auto k=key(s);
        const auto group=family(scope,s);
        return group.isEmpty()?k:key(group.first());
    };
    // References are scoped by provider and type. A reused translation
    // can point to multiple IDs and then cannot identify an untagged file.
    QHash<QString,QSet<QString>> byAlias,customAliases;
    QHash<QString,QStringList> byId;
    QHash<QString,QString> identities,originals;
    auto registerNames=[&](const QString &scope,const QString &id,const QStringList &terms){
        if(id.isEmpty())return;
        const auto group=scope+"@"+id;
        identities[group]=id;
        for(const auto &term:terms){
            auto k=familyKey(scope,term);
            if(k.isEmpty()||term.size()>150)continue;
            if(!byId[group].contains(term))byId[group]<<term;
            if(k.size()>1)byAlias[scope+k].insert(group);
        }
    };
    for(const auto &ref:references){
        const auto r=ref.toMap();
        const auto scope=scopeOf(r),id=r["providerId"].toString();
        const auto names=r["names"].toStringList();
        registerNames(scope,id,names);
        const auto original=r["original"].toString();
        if(!id.isEmpty()&&!original.isEmpty())originals[scope+"@"+id]=original;
        if(r.contains("custom"))for(const auto &name:names)customAliases[scope+familyKey(scope,name)].insert(scope+"@"+id);
    }
    QList<QStringList> parsed;
    // An explicitly bilingual film title or an NFO can distinguish two
    // films even in the same year. Shared translations must not join them.
    QHash<QString,QSet<QString>> originalsByTranslation;
    QStringList sourceNames;
    QHash<QString,QString> separate;
    for(const auto &v:entries){
        const auto r=v.toMap();
        auto terms=splitNames(r["title"].toString());
        const auto explicitNames=terms;
        terms.append(r["metaNames"].toStringList());
        const auto nfo=r["nfoName"].toString().trimmed();
        if(nfo.size()>=2&&nfo.size()<=140)terms<<nfo;
        terms.removeDuplicates();
        auto native=r["nfoOriginal"].toString();
        const auto scope=scopeOf(r);
        if(scope.startsWith("m/")&&terms.size()>1&&!r.contains("edition")){
            if(native.isEmpty())for(const auto &part:explicitNames){
                if(!chinese(part)&&!key(part).isEmpty()){native=part;break;}
            }
            if(!native.isEmpty())for(const auto &part:native==r["nfoOriginal"].toString()?terms:explicitNames)if(chinese(part))
                originalsByTranslation[scope+key(part)].insert(familyKey(scope,native));
        }
        sourceNames<<native;
        parsed<<terms;
        registerNames(scopeOf(r),r["providerId"].toString(),terms);
    }
    for(int index=0;index<entries.size();++index){
        const auto r=entries[index].toMap();
        const auto scope=scopeOf(r);
        const auto &parts=parsed[index];
        const bool ambiguous=std::any_of(parts.cbegin(),parts.cend(),[&](const auto &part){
            return originalsByTranslation.value(scope+key(part)).size()>1;
        });
        auto id=r["providerId"].toString();
        QString ref=id.isEmpty()?QString():scope+"@"+id;
        if(ref.isEmpty()){
            QSet<QString> candidates;
            for(const auto &part:parts)candidates.unite(customAliases.value(scope+familyKey(scope,part)));
            if(candidates.isEmpty())for(const auto &part:parts)
                if(!ambiguous||!chinese(part))candidates.unite(byAlias.value(scope+familyKey(scope,part)));
            if(candidates.size()==1)ref=*candidates.cbegin();
        }
        if(!ref.isEmpty()&&!byId.value(ref).isEmpty()){
            auto &all=labels[ref];if(all.isEmpty())all=byId[ref];
            for(const auto &part:parts)if(!part.isEmpty()&&!all.contains(part))all<<part;
            rows<<ref;continue;
        }
        if(ambiguous&&!sourceNames[index].isEmpty()){
            const auto unique=scope+familyKey(scope,sourceNames[index]);
            separate[unique]=sourceNames[index];
            labels[unique].append(parts);
            rows<<unique;
            continue;
        }
        QStringList ids;
        QSet<QString> known;
        for(const auto &name:parts){
            auto k=key(name);
            if(k.isEmpty())continue;
            const auto group=family(scope,name);
            if(!group.isEmpty()){k=key(group.first());known.insert(k);}
            const auto id=scope+k;
            auto &list=labels[id];
            if(!list.contains(name))list<<name;
            ids<<id;
        }
        if(ids.isEmpty()){rows<<QString();continue;}
        rows<<ids.first();
        if(ids.size()<2||known.size()>1)continue;
        links<<ids;
        if(!known.isEmpty())for(const auto &id:ids)linkedFamilies[id].unite(known);
    }
    // Avoid a generic or conflicting translation joining distinct known works.
    for(const auto &ids:std::as_const(links)){
        QString first;
        for(const auto &id:ids){
            if(linkedFamilies.value(id).size()>1)continue;
            if(first.isEmpty()){first=id;continue;}
            const auto a=root(id),b=root(first);
            if(a==b)continue;
            auto families=linkedFamilies.value(a);families.unite(linkedFamilies.value(b));
            if(families.size()>1)continue;
            parents[qMax(a,b)]=qMin(a,b);
            linkedFamilies[qMin(a,b)]=families;
        }
    }
    QHash<QString,QStringList> clusters;
    for(auto i=labels.cbegin();i!=labels.cend();++i)clusters[root(i.key())].append(i.value());
    QHash<QString,QVariantMap> resolved;
    for(auto i=clusters.cbegin();i!=clusters.cend();++i){
        auto all=i.value();all.sort();
        QStringList known;
        for(const auto &name:std::as_const(all)){
            const auto group=family(i.key(),name);
            if(!group.isEmpty()){known=group;break;}
        }
        all=known+all;all.removeDuplicates();
        QString display,original,native=originals.value(i.key());
        static const QRegularExpression script(R"([ぁ-ヿ가-힣])");
        for(const auto &name:std::as_const(all)){
            if(display.isEmpty()&&chinese(name))display=convert(name);
            if(native.isEmpty()&&script.match(name).hasMatch())native=name;
            if(original.isEmpty()&&!name.isEmpty()&&name.front().isLetter()&&name.front().unicode()<128)original=name;
        }
        if(display.isEmpty())display=all.value(0);
        // Lookup aliases remain searchable even when their role is unknown.
        if(native.isEmpty()&&!known.isEmpty()&&known.contains(original))native=original;
        const auto canonical=separate.value(i.key(),known.isEmpty()?display:known.first());
        resolved[i.key()]={{"canonical",canonical},{"distinct",separate.contains(i.key())},{"display",display},{"lookup",original},{"names",all},
                           {"original",native},{"caption",caption(display,native)},
                           {"animated",animated(canonical)||identities.value(i.key()).startsWith("anilist:")},
                           {"providerId",identities.value(i.key())}};
    }
    QVariantList result;
    for(int n=0;n<rows.size();++n){
        auto item=resolved.value(root(rows[n]));
        const auto r=entries[n].toMap();
        if(item["original"].toString().isEmpty()&&!r["nfoOriginal"].toString().isEmpty()){
            item["original"]=r["nfoOriginal"];item["caption"]=caption(item["display"].toString(),r["nfoOriginal"].toString());
        }
        if(!r["providerId"].toString().isEmpty()&&!r["year"].toString().isEmpty())item["filmYear"]=r["year"];
        if(r.contains("edition")){
            item["edition"]=r["edition"];
            item["filmYear"]=r["year"];
        }
        result.append(item);
    }
    // Bangumi and AniList can assign a separate subject to each season.
    // Group the view only. IDs for artwork and metadata stay intact.
    QMap<QString,QMap<int,QSet<QString>>> seasons;
    QMap<QString,QList<int>> members;
    for(int i=0;i<result.size();++i){
        auto r=entries[i].toMap(),item=result[i].toMap();
        if(!r.value("series",!r["ep"].toString().isEmpty()).toBool())continue;
        const int n=r.value("season",r["ep"].toString().mid(1).section('E',0,0)).toInt();
        QString label=key(item["canonical"].toString());
        if(n<1||label.size()<2)continue;
        auto id=item["providerId"].toString();
        if(!id.isEmpty())seasons[label][n].insert(id);
        else seasons[label][n];
        members[label]<<i;
    }
    for(auto it=seasons.cbegin();it!=seasons.cend();++it){
        if(it->size()<2)continue;
        QSet<QString> namespaces;
        QString anchor;
        bool conflict=false;
        for(const auto &ids:it.value()){
            if(ids.size()>1){conflict=true;break;}
            if(ids.isEmpty())continue;
            const auto id=*ids.cbegin();
            namespaces.insert(id.section(':',0,0));
            if(anchor.isEmpty())anchor=id;
        }
        if(conflict||namespaces.size()!=1||!(anchor.startsWith("anilist:")||anchor.startsWith("bangumi:")))continue;
        for(int i:members.value(it.key())){
            auto item=result[i].toMap();item["groupRef"]=anchor;result[i]=item;
        }
    }
    return result;
}

bool matches(const QString &text,const QString &query,const QStringList &titles){
    if(query.trimmed().isEmpty())return true;
    const auto folded=key(text);
    QStringList words;
    for(const auto &name:titles)words<<key(name);
    return matchesFolded(folded,query,words);
}
bool matchesFolded(const QString &folded,const QString &query,const QStringList &words){
    if(query.isEmpty()||folded.contains(query))return true;
    // Accept a joined Chinese title and year in the local filter too.
    static const QRegularExpression withYear(R"((?<=\p{Han})((?:18[89]|19\d|20[0-3])\d)(?:年(?:版)?)?$)");
    auto clean=query.normalized(QString::NormalizationForm_KC).simplified();
    if(!folded.contains(key(clean))&&filmNames(clean).isEmpty())clean.replace(withYear," \\1");
    for(const auto &word:clean.split(' ',Qt::SkipEmptyParts)){
        const auto token=key(word);
        if(token.isEmpty()||folded.contains(token))continue;
        if(std::none_of(words.cbegin(),words.cend(),[&](const auto &n){return n.contains(token)||nearby(n,token);}))return false;
    }
    return true;
}

QStringList queries(const QString &query,bool international,const QVariantList &publicNames){
    const auto input=query.trimmed().left(80);
    static const QRegularExpression suffix(R"((?i)(\s+(?:(?:19|20)\d{2}|s\d{1,2}(?:e\d+)?|ep?\d+|\d{1,3}|第\d+[话話集季]|(?:720|1080|2160)p|4k)(?:\s+.*)?)$)");
    const auto tail=suffix.match(input).captured(1);
    const auto title=input.chopped(tail.size());
    auto group=names(title);
    if(group.isEmpty())group=suggestion(title);
    const auto exact=key(title);
    if(group.isEmpty()&&exact.size()>=2){
        for(const auto &v:publicNames){
            const auto aliases=v.toStringList();
            if(std::none_of(aliases.cbegin(),aliases.cend(),[&](const auto &s){return key(s)==exact;}))continue;
            if(!group.isEmpty()){group.clear();break;}
            group=aliases;
        }
    }
    if(group.isEmpty()&&key(title).size()>=2){
        // Only expand a partial query when it identifies a single family.
        const auto token=key(title);
        for(const auto &v:dictionary().groups+publicNames){
            auto aliases=v.toStringList();
            if(std::none_of(aliases.cbegin(),aliases.cend(),[&](const auto &s){
                auto n=key(s);return n.contains(token)||nearby(n,token);
            }))continue;
            if(!group.isEmpty()){group.clear();break;}
            group=aliases;
        }
    }
    QStringList out{input};
    auto add=[&](const QString &value){
        auto q=value+tail;
        if(!value.isEmpty()&&q.size()<=80&&!out.contains(q,Qt::CaseInsensitive))out<<q;
    };
    if(international)for(const auto &name:group)if(!chinese(name)&&key(name)!=key(title))add(name);
    for(const auto &name:group)if(chinese(name)&&key(name)!=key(title))add(convert(name));
    add(convert(title));add(convert(title,true));
    if(!group.isEmpty())add(group.first());
    return out.mid(0,2);
}
}
