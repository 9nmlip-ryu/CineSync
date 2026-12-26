#include "about.h"
#include "library.h"
#include "archive.h"
#include "diary.h"
#include "titles.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
constexpr qint64 again=24*3600,fresh=60*24*3600;
// Catalogues mix line breaks, markup and credits into their descriptions.
QString prose(QString text){
    static const QRegularExpression breaks("<br\\s*/?>",QRegularExpression::CaseInsensitiveOption),tags("<[^>]{1,120}>"),
        source("\\s*[(（\\[](?:Source|来源|文|简介来源)[^)）\\]]{0,80}[)）\\]]\\s*$",QRegularExpression::CaseInsensitiveOption),gaps("\\n\\s*\\n+");
    text.remove('\r').replace(breaks,"\n").remove(tags);
    for(const auto &pair:{std::pair{"&amp;","&"},std::pair{"&quot;","\""},std::pair{"&#039;","'"},std::pair{"&lt;","<"},std::pair{"&gt;",">"},std::pair{"&nbsp;"," "}})
        text.replace(pair.first,pair.second);
    text=text.trimmed().remove(source);
    QStringList lines;
    for(const auto &line:text.replace(gaps,"\n").split('\n'))if(!line.simplified().isEmpty())lines<<line.simplified();
    return lines.join('\n').left(1200);
}
// The names of the usual kinds in one language. Anything unknown stays as it came.
QString kindName(const QString &name){
    static const QHash<QString,QString> words{
        {"action","动作"},{"adventure","冒险"},{"action & adventure","动作冒险"},{"animation","动画"},{"biography","传记"},{"comedy","喜剧"},
        {"crime","犯罪"},{"documentary","纪录"},{"drama","剧情"},{"ecchi","轻度成人"},{"family","家庭"},{"fantasy","奇幻"},{"history","历史"},{"horror","恐怖"},
        {"kids","儿童"},{"mahou shoujo","魔法少女"},{"mecha","机甲"},{"music","音乐"},{"musical","歌舞"},{"mystery","悬疑"},{"psychological","心理"},
        {"romance","爱情"},{"sci-fi","科幻"},{"science fiction","科幻"},{"sci-fi & fantasy","科幻奇幻"},{"slice of life","日常"},{"sport","运动"},{"sports","运动"},
        {"supernatural","超自然"},{"thriller","惊悚"},{"tv movie","电视电影"},{"war","战争"},{"war & politics","战争政治"},{"western","西部"}};
    return words.value(name.trimmed().toLower(),name.simplified().left(24));
}
void put(QVariantMap &out,const QString &key,const QVariant &value){
    if(value.typeId()==QMetaType::QStringList?!value.toStringList().isEmpty():value.typeId()==QMetaType::Int?value.toInt()>0:!value.toString().isEmpty())out[key]=value;
}
int minutes(const QString &text){
    static const QRegularExpression both("(\\d+)\\s*h(?:our)?s?\\s*(\\d+)?"),only("(\\d{1,3})");
    if(const auto m=both.match(text);m.hasMatch())return m.captured(1).toInt()*60+m.captured(2).toInt();
    return only.match(text).captured(1).toInt();
}
}

namespace About {
QVariantMap read(const QString &provider,const QByteArray &json){
    const auto root=QJsonDocument::fromJson(json).object();
    QVariantMap out;
    QStringList kinds;
    const auto kind=[&](const QString &name){const auto word=kindName(name);if(!word.isEmpty()&&!kinds.contains(word)&&kinds.size()<4)kinds<<word;};
    if(provider=="bangumi"){
        put(out,"text",prose(root["summary"].toString()));
        // The tags are whatever the visitors wrote. Only words that name a kind are taken.
        static const QStringList known{"原创","漫画改","小说改","游戏改","日常","搞笑","恋爱","校园","奇幻","科幻","战斗","冒险","悬疑","推理","治愈","致郁","百合","机战","机甲",
            "音乐","运动","美食","热血","异世界","历史","恐怖","魔法","偶像","青春","剧情","喜剧","后宫","职场","战争","犯罪","家庭"};
        for(const auto &v:root["tags"].toArray())if(known.contains(v.toObject()["name"].toString()))kind(v.toObject()["name"].toString());
        QString made,by;
        for(const auto &v:root["infobox"].toArray()){
            const auto o=v.toObject();const auto key=o["key"].toString();
            const auto value=o["value"].isString()?o["value"].toString():o["value"].toArray().first().toObject()["v"].toString();
            if(key=="导演"&&made.isEmpty())made=value;
            else if((key=="动画制作"||key=="製作"||key=="制作")&&by.isEmpty())by=value;
            else if(key=="片长")put(out,"minutes",minutes(value));
        }
        static const QRegularExpression first("[、,，/／(（].*$");
        made=made.remove(first).simplified().left(40);by=by.remove(first).simplified().left(40);
        put(out,"by",QStringList{made.isEmpty()?QString():"导演 "+made,by.isEmpty()?QString():"制作 "+by}.filter(QRegularExpression(".")).join(" · "));
        put(out,"episodes",root["total_episodes"].toInt(root["eps"].toInt()));
        put(out,"year",root["date"].toString().left(4));
    }else if(provider=="tmdb"){
        put(out,"text",prose(root["overview"].toString()));
        for(const auto &v:root["genres"].toArray())kind(v.toObject()["name"].toString());
        put(out,"minutes",root["runtime"].toInt());
        QStringList names;
        for(const auto &v:root["created_by"].toArray())if(names.size()<2)names<<v.toObject()["name"].toString();
        for(const auto &v:root["credits"].toObject()["crew"].toArray())if(v.toObject()["job"]=="Director"&&names.size()<2)names<<v.toObject()["name"].toString();
        put(out,"by",names.isEmpty()?QString():(root.contains("created_by")?"主创 ":"导演 ")+names.join("、"));
        put(out,"episodes",root["number_of_episodes"].toInt());
        put(out,"year",(root.contains("release_date")?root["release_date"]:root["first_air_date"]).toString().left(4));
    }else if(provider=="imdb"){
        const auto meta=root["meta"].toObject();
        put(out,"text",prose(meta["description"].toString()));
        for(const auto &v:(meta.contains("genres")?meta["genres"]:meta["genre"]).toArray())kind(v.toString());
        put(out,"minutes",minutes(meta["runtime"].toString()));
        QStringList names;
        const auto directors=meta["director"];
        if(directors.isString())names<<directors.toString();
        for(const auto &v:directors.toArray())if(names.size()<2)names<<v.toString();
        names.removeAll({});
        put(out,"by",names.isEmpty()?QString():"导演 "+names.join("、"));
        put(out,"year",meta["releaseInfo"].toString().left(4));
        const auto land=meta["country"].toString().split(QRegularExpression("[,，]\\s*"),Qt::SkipEmptyParts).mid(0,3);
        put(out,"countries",land);
    }else if(provider=="anilist"){
        const auto media=root["data"].toObject()["Media"].toObject();
        put(out,"text",prose(media["description"].toString()));
        for(const auto &v:media["genres"].toArray())kind(v.toString());
        put(out,"minutes",media["duration"].toInt());
        put(out,"episodes",media["episodes"].toInt());
        put(out,"year",media["seasonYear"].toInt()?QString::number(media["seasonYear"].toInt()):QString());
        for(const auto &v:media["studios"].toObject()["nodes"].toArray()){put(out,"by","制作 "+v.toObject()["name"].toString());break;}
    }
    put(out,"kinds",kinds);
    if(!out.contains("text")&&!out.contains("kinds"))return {};
    out["source"]=provider;
    return out;
}
QString choose(const QStringList &ids,bool token){
    for(const auto &provider:{"bangumi:","tmdb:","imdb:","anilist:"}){
        if(!token&&QString(provider)=="tmdb:")continue;
        for(const auto &id:ids)if(id.startsWith(provider)&&Titles::validId(id))return id;
    }
    return {};
}
QUrl address(const QString &id,bool series,QByteArray *body){
    const auto provider=id.section(':',0,0),ref=id.section(':',1);
    if(provider=="bangumi")return QUrl("https://api.bgm.tv/v0/subjects/"+ref);
    if(provider=="tmdb")return QUrl("https://api.themoviedb.org/3/"+QString(series?"tv/":"movie/")+ref+"?language=zh-CN&append_to_response=credits");
    if(provider=="imdb")return QUrl("https://v3-cinemeta.strem.io/meta/"+QString(series?"series/":"movie/")+ref+".json");
    *body=QJsonDocument(QJsonObject{{"query","query($id:Int){Media(id:$id){description(asHtml:false) genres duration episodes seasonYear studios(isMain:true){nodes{name}}}}"},
                                    {"variables",QJsonObject{{"id",ref.toInt()}}}}).toJson(QJsonDocument::Compact);
    return QUrl("https://graphql.anilist.co");
}
bool chinese(const QString &text){
    int han=0,kana=0;
    for(const QChar c:text){
        if(c.script()==QChar::Script_Han)++han;
        else if(c.script()==QChar::Script_Hiragana||c.script()==QChar::Script_Katakana)++kana;
    }
    // A Chinese text may quote a Japanese name.
    return han>=6&&kana*8<han;
}
QUrl entry(const QString &id,bool series){
    const auto provider=id.section(':',0,0);
    const auto property=provider=="imdb"?"P345":provider=="tmdb"?(series?"P4983":"P4947"):provider=="anilist"?"P8729":provider=="bangumi"?"P5732":"";
    if(!*property)return {};
    return QUrl::fromEncoded("https://www.wikidata.org/w/api.php?format=json&action=query&list=search&srnamespace=0&srlimit=3&srsearch="+
        QUrl::toPercentEncoding(QString("haswbstatement:%1=%2").arg(property,id.section(':',1))));
}
QUrl article(const QStringList &entries){
    return QUrl("https://www.wikidata.org/w/api.php?format=json&action=wbgetentities&props=sitelinks&sitefilter=zhwiki&ids="+entries.join('|'));
}
QUrl words(const QString &title){
    return QUrl::fromEncoded("https://zh.wikipedia.org/w/api.php?format=json&action=query&prop=extracts&explaintext=1&exsectionformat=wiki&exlimit=1&redirects=1&variant=zh-cn&uselang=zh-cn&titles="+
        QUrl::toPercentEncoding(title));
}
QStringList entries(const QByteArray &json){
    static const QRegularExpression valid("^Q[1-9][0-9]{0,11}$");
    QStringList out;
    for(const auto &v:QJsonDocument::fromJson(json).object()["query"].toObject()["search"].toArray())
        if(const auto id=v.toObject()["title"].toString();valid.match(id).hasMatch()&&out.size()<3)out<<id;
    return out;
}
QString title(const QByteArray &json){
    QStringList found;
    const auto all=QJsonDocument::fromJson(json).object()["entities"].toObject();
    for(const auto &e:all)
        if(const auto name=e.toObject()["sitelinks"].toObject()["zhwiki"].toObject()["title"].toString();!name.isEmpty())found<<name;
    // Two articles with one number: nobody can say which one is meant.
    return found.size()==1?found.first():QString();
}
QString plot(const QByteArray &json){
    QString text;
    const auto pages=QJsonDocument::fromJson(json).object()["query"].toObject()["pages"].toObject();
    for(const auto &p:pages)text=Titles::simplified(p.toObject()["extract"].toString());
    static const QRegularExpression head("^(=+)\\s*(.+?)\\s*=+\\s*$"),story("剧情|故事|情节|内容简介|作品简介|简介|大纲"),gap("\\s*\\n\\s*");
    QString lead,told;
    int part=0;                      // 0 before the first heading, 1 the story, 2 anything else
    for(const auto &raw:text.split('\n')){
        const auto line=raw.simplified();
        if(const auto m=head.match(line);m.hasMatch()){part=m.captured(2).contains(story)&&told.isEmpty()?1:2;continue;}
        if(line.isEmpty())continue;
        // Its first paragraph says how it begins. The rest would give the end away.
        if(part==0&&lead.isEmpty())lead=line;
        else if(part==1&&told.size()<60)told+=line;
    }
    auto out=told.size()>=30?told:lead;
    constexpr int most=260;
    if(out.size()>most){
        const int stop=std::max({out.lastIndexOf(u'。',most),out.lastIndexOf(u'！',most),out.lastIndexOf(u'？',most)});
        out=stop>60?out.left(stop+1):out.left(most)+"…";
    }
    return chinese(out)?out:QString();
}
}

QString Library::aboutFile(const QString &key)const{return home+"/art/"+pathKey(key)+"/about.json";}
QVariantMap Library::aboutOf(const QString &key)const{
    auto it=abouts.constFind(key);
    if(it==abouts.cend()){
        QFile file(aboutFile(key));
        QVariantMap saved;
        if(file.open(QFile::ReadOnly)&&file.size()<64*1024)saved=QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
        it=abouts.insert(key,saved);
    }
    if(!askingAbout.contains(key))return *it;
    auto shown=*it;shown["waiting"]=true;
    return shown;
}
QStringList Library::knownIds(const QString &key)const{
    QStringList ids;
    if(sourceIds.contains(key))ids<<sourceIds.value(key);
    for(const auto &item:std::as_const(viewRows)){
        // The rows of a work agree about its catalogue, so the first one is enough.
        if(item.view.value("groupId").toString()!=key)continue;
        ids<<item.view["providerIds"].toStringList()<<item.view["autoId"].toString()<<item.view["providerId"].toString();
        break;
    }
    const auto stamp=pictures.value(key).toMap()["identityStamp"].toString();
    if(!stamp.isEmpty())ids<<prefs.value("recognition/v2/"+stamp).toMap()["ids"].toStringList();
    ids<<journal->catalogueOf(key)<<past->catalogue(key);
    ids.removeIf([](const QString &id){return !Titles::validId(id);});
    ids.removeDuplicates();
    return ids;
}
void Library::needAbout(const QString &key,bool force){
    if(key.isEmpty()||quitting||draining||!autoArtwork()||askingAbout.contains(key))return;
    const auto have=aboutOf(key);
    const auto now=QDateTime::currentSecsSinceEpoch();
    const auto age=now-have["at"].toLongLong();
    // Texts kept from before Chinese ones were looked for everywhere are asked for once more.
    const bool foreign=have.contains("text")&&!have.contains("searched")&&!About::chinese(have["text"].toString());
    if(!force&&!have.isEmpty()&&!foreign&&age<(have.contains("text")||have.contains("kinds")?fresh:again))return;
    // Nobody answered a moment ago.
    if(!force&&now-aboutTried.value(key)<300)return;
    const auto ids=knownIds(key);
    const auto id=About::choose(ids,!apiToken.isEmpty());
    if(id.isEmpty())return;
    aboutTried[key]=now;
    const auto provider=id.section(':',0,0);
    QByteArray body;
    const bool series=key.startsWith("series/")||key.endsWith("/s");
    const auto url=About::address(id,series,&body);
    askingAbout.insert(key);
    fetch(url,4*1024*1024,[=,this](QByteArray data,QString error){
        if(!error.isEmpty()||quitting){askingAbout.remove(key);if(!quitting)emit aboutChanged(key);return;}
        const auto found=About::read(provider,data);
        chineseWords(ids,series,found["text"].toString(),[=,this](QString text,bool complete,QString article){
            askingAbout.remove(key);
            if(quitting)return;
            auto kept=found;
            if(!text.isEmpty())kept["text"]=text;
            if(!article.isEmpty())kept["article"]=article;
            if(complete)kept["searched"]=true;
            kept["at"]=QDateTime::currentSecsSinceEpoch();
            abouts[key]=kept;
            if(QDir().mkpath(QFileInfo(aboutFile(key)).absolutePath())){
                QSaveFile file(aboutFile(key));
                if(file.open(QFile::WriteOnly)){file.write(QJsonDocument(QJsonObject::fromVariantMap(kept)).toJson(QJsonDocument::Compact));file.commit();}
            }
            emit aboutChanged(key);
        });
    },body);
}
// Gives a Chinese description of the work with one of these numbers: the one that is there
// already, else that of TMDB, else what the Chinese Wikipedia says. Nothing found: empty, and
// `complete` tells whether everybody has answered. Words of the Wikipedia come with the name
// of their article, because its licence wants the source named beside them.
void Library::chineseWords(const QStringList &ids,bool series,const QString &have,std::function<void(QString,bool,QString)> done){
    if(About::chinese(have)){done(have,true,{});return;}
    const auto wiki=[=,this]{
        // Wikidata is asked with a number only, and not at all once it was switched off.
        QString id;
        for(const auto &provider:{"imdb:","tmdb:","anilist:","bangumi:"})for(const auto &v:ids)if(id.isEmpty()&&v.startsWith(provider))id=v;
        const auto url=About::entry(id,series);
        if(url.isEmpty()||quitting||!prefs.value("search/translate",true).toBool()){done({},true,{});return;}
        fetch(url,256*1024,[=,this](QByteArray data,QString error){
            const auto found=About::entries(data);
            if(!error.isEmpty()||found.isEmpty()||quitting){done({},error.isEmpty(),{});return;}
            fetch(About::article(found),1024*1024,[=,this](QByteArray links,QString failure){
                const auto title=About::title(links);
                if(!failure.isEmpty()||title.isEmpty()||quitting){done({},failure.isEmpty(),{});return;}
                fetch(About::words(title),2*1024*1024,[done,title](QByteArray page,QString fault){
                    const auto text=fault.isEmpty()?About::plot(page):QString();
                    done(text,fault.isEmpty(),text.isEmpty()?QString():title);
                });
            });
        });
    };
    QString film;
    if(!apiToken.isEmpty())for(const auto &v:ids)if(v.startsWith("tmdb:"))film=v;
    if(film.isEmpty()){wiki();return;}
    QByteArray body;
    fetch(About::address(film,series,&body),4*1024*1024,[=](QByteArray data,QString error){
        const auto text=error.isEmpty()?About::read("tmdb",data)["text"].toString():QString();
        if(About::chinese(text))done(text,true,{});else wiki();
    });
}

// ---- what the owner says about a work: following, seen, put down ------------------------------------
QVariantMap Library::watchStates()const{
    if(statesReady)return states;
    states.clear();
    prefs.beginGroup("watchStates");
    for(const auto &k:prefs.childKeys()){
        const auto v=prefs.value(k).toMap();
        if(!v["key"].toString().isEmpty())states[v["key"].toString()]=v["state"];
    }
    prefs.endGroup();
    statesReady=true;
    return states;
}
void Library::setWatchState(const QString &key,const QString &state){
    static const QStringList known{"none","following","watching","done","parked"};
    if(key.isEmpty()||!known.contains(state)||watchStates().value(key)==state)return;
    prefs.setValue("watchStates/"+pathKey(key),QVariantMap{{"key",key},{"state",state}});
    states[key]=state;
    emit statesChanged();
}
void Library::markWork(const QString &key,bool seen){
    if(past->mark(key,seen))return;
    bool changed=false;
    for(const auto &item:std::as_const(viewRows)){
        if(item.view.value("groupId").toString()!=key||item.view.contains("extraKind"))continue;
        const auto field="items/"+item.view["ident"].toString()+"/seen";
        if(prefs.value(field).toBool()==seen)continue;
        prefs.setValue(field,seen);changed=true;
    }
    if(changed)render();
}
void Library::hideWork(const QString &key){
    QStringList hidden;
    QString title;
    for(const auto &item:std::as_const(viewRows)){
        if(item.view.value("groupId").toString()!=key)continue;
        hidden<<"items/"+item.view["ident"].toString()+"/hidden";
        title=item.view["displayTitle"].toString();
    }
    if(hidden.isEmpty())return;
    for(const auto &field:std::as_const(hidden))prefs.setValue(field,true);
    const auto back=past->drop(key);
    offerUndo("已从影视库移除“"+title+"”，文件没有改动",[this,hidden,back]{
        for(const auto &field:hidden)prefs.remove(field);
        render();back();return true;
    },6000);
    render();
}
