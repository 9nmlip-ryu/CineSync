#include "titles.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace Titles {
QString convert(const QString &text,bool traditional){
    auto s=text.normalized(QString::NormalizationForm_KC);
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

QString key(const QString &text){
    static const QRegularExpression noise(R"([^\p{L}\p{N}]+)");
    return convert(text).toCaseFolded().remove(noise);
}

namespace {
bool chinese(const QString &s){
    static const QRegularExpression han(R"(\p{Han})"),kana(R"([\x{3040}-\x{30ff}])");
    return han.match(s).hasMatch()&&!kana.match(s).hasMatch();
}
struct Dictionary {
    QVariantList groups;
    QHash<QString,QStringList> byName;
    QSet<QString> animation;
    Dictionary(){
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
           (latin.contains(' ')||!names(latin).isEmpty()))title=a+" / "+b;
    }
    // "中文名 (Original Title)" is common in both filenames and feeds.
    static const QRegularExpression bilingual(R"(^(.{2,100}?)\s*[(（]([^()（）]{2,100})[)）]$)");
    const auto m=bilingual.match(title);
    if(m.hasMatch()&&chinese(m.captured(1))!=chinese(m.captured(2))&&!tag.match(m.captured(2)).hasMatch())
        title=m.captured(1)+" / "+m.captured(2);
    title.remove(ends);
    if(dictionary().byName.contains(key(title)))return {title};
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

QVariantList aliases(){return dictionary().groups;}
QStringList names(const QString &title){return dictionary().byName.value(key(title));}
bool animated(const QString &title){return dictionary().animation.contains(key(title));}

QVariantList resolve(const QVariantList &entries,const QVariantList &references){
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
    auto familyKey=[](const QString &s){
        const auto k=key(s);
        const auto group=dictionary().byName.value(k);
        return group.isEmpty()?k:key(group.first());
    };
    // References are scoped by provider and type. A reused translation
    // can point to multiple IDs and then cannot identify an untagged file.
    QHash<QString,QSet<QString>> byAlias,customAliases;
    QHash<QString,QStringList> byId;
    QHash<QString,QString> identities;
    auto registerNames=[&](const QString &scope,const QString &id,const QStringList &terms){
        if(id.isEmpty())return;
        const auto group=scope+"@"+id;
        identities[group]=id;
        for(const auto &term:terms){
            auto k=familyKey(term);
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
        if(r.contains("custom"))for(const auto &name:names)customAliases[scope+familyKey(name)].insert(scope+"@"+id);
    }
    QList<QStringList> parsed;
    for(const auto &v:entries){
        const auto r=v.toMap();
        auto terms=splitNames(r["title"].toString());
        terms.append(r["metaNames"].toStringList());
        const auto nfo=r["nfoName"].toString().trimmed();
        if(nfo.size()>=2&&nfo.size()<=140)terms<<nfo;
        terms.removeDuplicates();
        parsed<<terms;
        registerNames(scopeOf(r),r["providerId"].toString(),terms);
    }
    for(int index=0;index<entries.size();++index){
        const auto r=entries[index].toMap();
        const auto scope=scopeOf(r);
        const auto &parts=parsed[index];
        auto id=r["providerId"].toString();
        QString ref=id.isEmpty()?QString():scope+"@"+id;
        if(ref.isEmpty()){
            QSet<QString> candidates;
            for(const auto &part:parts)candidates.unite(customAliases.value(scope+familyKey(part)));
            if(candidates.isEmpty())for(const auto &part:parts)candidates.unite(byAlias.value(scope+familyKey(part)));
            if(candidates.size()==1)ref=*candidates.cbegin();
        }
        if(!ref.isEmpty()&&!byId.value(ref).isEmpty()){
            auto &all=labels[ref];if(all.isEmpty())all=byId[ref];
            for(const auto &part:parts)if(!part.isEmpty()&&!all.contains(part))all<<part;
            rows<<ref;continue;
        }
        QStringList ids;
        QSet<QString> known;
        for(const auto &name:parts){
            auto k=key(name);
            if(k.isEmpty())continue;
            const auto group=dictionary().byName.value(k);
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
            const auto group=names(name);
            if(!group.isEmpty()){known=group;break;}
        }
        all=known+all;all.removeDuplicates();
        QString display,original;
        for(const auto &name:std::as_const(all)){
            if(display.isEmpty()&&chinese(name))display=convert(name);
            if(original.isEmpty()&&name.front().isLetter()&&name.front().unicode()<128)original=name;
        }
        if(display.isEmpty())display=all.first();
        const auto canonical=known.isEmpty()?display:known.first();
        resolved[i.key()]={{"canonical",canonical},{"display",display},{"lookup",original},{"names",all},
                           {"animated",animated(canonical)||identities.value(i.key()).startsWith("anilist:")},
                           {"providerId",identities.value(i.key())}};
    }
    QVariantList result;
    for(const auto &row:rows)result.append(resolved.value(root(row)));
    return result;
}

bool matches(const QString &text,const QString &query,const QStringList &titles){
    if(query.trimmed().isEmpty())return true;
    const auto folded=key(text);
    QStringList words;
    for(const auto &name:titles)words<<key(name);
    for(const auto &word:query.simplified().split(' ',Qt::SkipEmptyParts)){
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
