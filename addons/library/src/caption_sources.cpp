#include "caption_sources.h"
#include "titles.h"
#include <QtCore>
#include <QtNetwork>
#include <QJSEngine>
namespace CaptionIO {
QStringList defaults(){return {"zh-Hans","zh-en","zh-ja","zh-Hant","zh","en","ja","und"};}
static QString lang(QString key){
    key=key.toLower();
    static const QHash<QString,QString> codes{{"zh-cn","zh-Hans"},{"zh-tw","zh-Hant"},{"zh-hans","zh-Hans"},{"zh-hant","zh-Hant"},{"ze","zh-Hant"},{"zh","zh"},{"en","en"},{"ja","ja"}};
    if(codes.contains(key))return codes.value(key);
    if(key.contains("lang"))key.replace("langchs","简体").replace("langcht","繁体").replace("langeng","英语").replace("langjpn","日语").replace("langdou","中文");
    auto l=language(key);return l=="und"&&key.size()==2?key:l;
}
Rows readResponse(QString source,QByteArray bytes,QString &error){
    auto doc=QJsonDocument::fromJson(bytes);Rows out;
    if(!doc.isObject()){error="服务未返回有效数据";return {};}
    const auto o=doc.object();
    bool assrt=source=="ASSRT",opensub=source=="OpenSubtitles";
    if((assrt&&o["status"].toInt()!=0)||(!assrt&&!opensub&&o["status"].isBool()&&!o["status"].toBool())||o.contains("error")){
        error="请检查接口密钥、配额或搜索条件";return {};
    }
    auto entries=assrt?o["sub"]["subs"].toArray():opensub?o["data"].toArray():o["subtitles"].toArray();
    for(const auto &entry:entries){
        const auto v=entry.toObject();const auto a=opensub?v["attributes"].toObject():v;
        Row r{{"source",source},{"fps",a["fps"].toVariant().toDouble()}};
        for(auto key:{"duration_ms","runtime_ms","movie_duration_ms"})if(a[key].toVariant().toLongLong()>0){
            r["durationMs"]=a[key].toVariant().toLongLong();break;
        }
        if(assrt){
            r["id"]=v["id"].toVariant().toString();
            r["name"]=(v["native_name"].toString()+" "+v["videoname"].toString()).trimmed();
            r["group"]=v["release_site"].toString();r["format"]=v["subtype"].toString().toLower();
            r["lang"]=lang(v["lang"]["langlist"].toObject().keys().join(" "));
        }else if(opensub){
            auto f=a["feature_details"].toObject();
            r["season"]=f["season_number"].toInt(-1);r["episode"]=f["episode_number"].toInt(-1);
            r["year"]=f["year"].toInt();r["group"]=a["uploader"]["name"].toString();
            r["lang"]=lang(a["language"].toString());r["hash"]=a["moviehash_match"].toBool();
            for(const QJsonValue file:a["files"].toArray()){
                auto sub=r;sub["id"]=file["file_id"].toVariant().toString();
                sub["name"]=file["file_name"].toString(a["release"].toString(f["title"].toString()));
                sub["format"]=a["format"].toString(QFileInfo(sub["name"].toString()).suffix()).toLower();
                if(!sub["id"].toString().isEmpty())out<<sub;
            }
            continue;
        }else{
            r["id"]=v["url"].toString();r["name"]=v["release_name"].toString();
            if(r["name"].toString().trimmed().isEmpty())r["name"]=v["name"].toString();
            r["pack"]=v["full_season"].toBool()||v["episode_end"].toInt()>qMax(1,v["episode_from"].toInt());
            r["season"]=v["season"].toInt(-1);r["episode"]=v["episode"].toInt(-1);
            r["group"]=v["author"].toString();r["lang"]=lang(v["language"].toString(v["lang"].toString()));r["format"]=v["format"].toString("zip");
        }
        if(!r["id"].toString().isEmpty()&&!r["name"].toString().isEmpty())out<<r;
    }
    return out;
}
static QString edition(QString text){
    text=text.toLower();
    if(text.contains(QRegularExpression("blu.?ray|bd(rip|remux)")))return "BD";
    if(text.contains(QRegularExpression("web[ .-]?(dl|rip)")))return "WEB";
    return {};
}
Rows ranked(Rows list,Row video,QStringList languages,bool season){
    auto ep=episode(video["ep"].toString());
    Rows out;QSet<QString> seen;
    const auto ms=video["durationMs"].toLongLong();
    auto vf=video["fps"].toDouble();
    auto release=edition(video["path"].toString());
    for(auto t:list){
        auto r=t.toMap();auto name=r["name"].toString();auto e=episode(name);
        int s=r.value("season",-1).toInt(),n=r.value("episode",-1).toInt();
        if(s<0)s=e.first;if(n<=0)n=e.second;
        if(ep.first>=0&&s>=0&&ep.first!=s)continue;
        const bool pack=r["pack"].toBool()||name.contains(QRegularExpression(R"((?i)全集|全季|合集|整季|season[ ._-]*pack|complete|(?:^|\D)\d{1,3}\s*[-~]\s*\d{1,3}(?!\d))"));
        if(ep.second>=0&&!season&&!pack&&n>=0&&ep.second!=n)continue;
        if(ep.second<0&&e.first>=0)continue;
        if(ep.second<0&&r["year"].toInt()&&video["year"].toInt()&&r["year"].toInt()!=video["year"].toInt())continue;
        if(!languages.contains(r["lang"].toString())&&r["lang"].toString().isEmpty())r["lang"]="und";
        auto key=r["source"].toString()+"/"+r["id"].toString();
        if(seen.contains(key))continue;
        seen.insert(key);
        r["episode"]=pack?-1:n;r["pack"]=pack;
        auto duration=r["durationMs"].toLongLong();
        if(!duration){
            auto hit=QRegularExpression(R"((?i)(?:片长|时长|時長|duration|runtime)\s*[:：=]?\s*(\d{1,2}):(\d{2}):(\d{2})(?:[.,](\d+))?)").match(name);
            if(hit.hasMatch())duration=((hit.captured(1).toInt()*60+hit.captured(2).toInt())*60+hit.captured(3).toInt())*1000+hit.captured(4).left(3).leftJustified(3,'0').toInt();
        }
        double fps=r["fps"].toDouble();
        auto rel=edition(name);
        int rank=1;QString reason="时长未知";
        if(r["hash"].toBool()){rank=5;reason="指纹匹配";}
        else if(ms>0&&duration==ms){rank=4;reason="时长一致";}
        else if((duration&&ms&&qAbs(duration-ms)>2000)||(vf&&fps&&qAbs(vf-fps)>.08)||(!release.isEmpty()&&!rel.isEmpty()&&release!=rel)){rank=0;reason="版本可能不同";}
        else if(duration&&ms){rank=3;reason="时长接近";}
        else if((!release.isEmpty()&&release==rel)||(vf&&fps&&qAbs(fps-vf)<.01)){rank=2;reason="版本相近";}
        int pref=languages.indexOf(r["lang"].toString());
        r["match"]=reason;r["langText"]=label(r["lang"].toString());r["durationMs"]=duration;
        r["score"]=rank*100+(pref<0?0:40-pref)+(ep.second>=0&&ep.second==n?10:0)+(season&&pack?8:0);
        out<<r;
    }
    std::stable_sort(out.begin(),out.end(),[](const QVariant &a,const QVariant &b){return a.toMap()["score"].toInt()>b.toMap()["score"].toInt();});
    return out;
}
static bool allowed(const QUrl &url){
    if(!url.isValid()||url.scheme()!="https"||!url.userInfo().isEmpty()||url.port(443)!=443)return false;
    auto h=url.host();
    for(auto root:{"assrt.net","opensubtitles.com","opensubtitles.org","subdl.com"})
        if(h==root||h.endsWith("."+QString(root)))return true;
    return false;
}
QList<Source> publicSources(const QString &script){
    if(script.isEmpty())return {};
    return {{"迅雷字幕",{},{},"xunlei",script},{"Stremio · OpenSubtitles",{},{},"stremio",script},{"Subtitle Cat",{},{},"cat",script}};
}
// Host policy is independent of the signed parser. Remote data can select only
// HTTPS subtitle downloads on the matching service, never a local or private URL.
bool permittedPublicUrl(const QString &adapter,const QUrl &url,bool file){
    if(!url.isValid()||url.scheme()!="https"||url.port(443)!=443||!url.userInfo().isEmpty()||
       url.hasFragment()||url.toEncoded().size()>2048)return false;
    auto h=url.host(),p=url.path();
    if(p.contains('\\')||p.contains(QChar(0))||p.split('/').contains("..")||p.split('/').contains("."))return false;
    if(adapter=="xunlei"){
        if(!file)return h=="api-shoulei-ssl.xunlei.com"&&p=="/oracle/subtitle";
        return h=="subtitle.v.geilijiasu.com"&&p.contains(QRegularExpression(R"((?i)^/[a-f0-9]{2}/[a-f0-9]{2}/[0-9a-f]{40}\.(srt|ass|ssa|sup|sub|idx|vtt|zip|rar|7z)$)"));
    }
    if(adapter=="stremio"){
        if(!file)return (h=="v3.sg.media-imdb.com"&&p.startsWith("/suggestion/")&&p.endsWith(".json"))
            ||(h=="opensubtitles-v3.strem.io"&&p.startsWith("/subtitles/")&&p.endsWith(".json"));
        return h.contains(QRegularExpression(R"(^subs[0-9]{0,2}\.strem\.io$)"))&&p.startsWith("/en/download/");
    }
    if(adapter=="cat"&&h=="www.subtitlecat.com"){
        if(!file&&p=="/index.php")return true;
        return p.startsWith("/subs/")&&p.endsWith(file?".srt":".html",Qt::CaseInsensitive);
    }
    return false;
}
static QByteArray get(QUrl url,const Source &s,QByteArray post,Cancel stop,QString &error,int redirects=0,bool file=false){
    if(stop->load())return {};
    if(!(s.adapter.isEmpty()?allowed(url):permittedPublicUrl(s.adapter,url,file))||redirects>3){error="下载域名或重定向不受支持";return {};}
    QNetworkAccessManager net;QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("User-Agent","CineSync-Library/" LIBRARY_VERSION);
    if(url.host()=="api.assrt.net"&&s.name=="ASSRT")req.setRawHeader("Authorization","Bearer "+s.key.toUtf8());
    if(url.host()=="api.opensubtitles.com"&&s.name=="OpenSubtitles"){
        req.setRawHeader("Api-Key",s.key.toUtf8());
        if(!s.token.isEmpty())req.setRawHeader("Authorization","Bearer "+s.token.toUtf8());
    }
    if(url.host()=="dl.subdl.com"&&s.name=="SubDL")req.setRawHeader("X-API-Key",s.key.toUtf8());
    if(!post.isEmpty())req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply=post.isEmpty()?net.get(req):net.post(req,post);
    QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();
    QByteArray body;const int max=(!s.adapter.isEmpty()&&!file?2:32)*1024*1024;
    reply->setReadBufferSize(65536);
    QObject::connect(reply,&QNetworkReply::readyRead,&loop,[&]{
        body+=reply->readAll();if(body.size()>max){error="字幕或搜索响应过大";reply->abort();}
    });
    QObject::connect(&timer,&QTimer::timeout,&loop,[&]{if(stop->load()||clock.elapsed()>18000){error="已取消或响应超时";reply->abort();}});
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    timer.start(120);if(!reply->isFinished())loop.exec();
    if(stop->load()||!error.isEmpty())return {};
    auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(code>=300&&code<400&&post.isEmpty())return get(url.resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl()),s,{},stop,error,redirects+1,file);
    if(reply->error()!=QNetworkReply::NoError||code!=200){error=code==429?"请求过多，请稍后重试":code==401||code==403?"授权失败，请检查密钥或账号":QString("请求失败 (%1)").arg(code);return {};}
    return body;
}
static Hits publicLookup(const Source &s,const Row &video,const QString &title,bool batch,Cancel stop){
    QJSEngine js;
    if(js.evaluate(s.script,"SubtitleProviders.js").isError())return {{},"解析规则无效"};
    auto step=js.globalObject().property("subtitleStep");
    if(!step.isCallable())return {{},"缺少解析规则"};
    auto ep=episode(video["ep"].toString());
    auto term=title;
    if(!batch&&ep.first>=0&&!term.contains(video["ep"].toString(),Qt::CaseInsensitive))
        term+=" "+video["ep"].toString();
    QString alias;
    if(title.contains(QRegularExpression("[一-龥ぁ-ヿ]"))){
        for(auto name:video.value("aliases").toStringList()){
            if(name.size()>=2&&name.size()<120&&name.contains(QRegularExpression("^[a-zA-Z0-9][a-zA-Z0-9 .'!?&:-]+$"))){
                alias=name;break;
            }
        }
    }
    // Do not expose paths, video hashes, player state or account credentials to a parser.
    const auto context=js.toScriptValue(Row{{"source",s.adapter},{"title",title},{"query",term},{"alias",alias},
        {"season",ep.first},{"episode",ep.second},{"batch",batch},{"auto",video.value("episodic").toBool()},{"year",video["year"].toInt()}});
    QJSValue last;QString text;Hits out;
    for(int count=0;count<5&&!stop->load();++count){
        auto state=step.call({context,last,js.toScriptValue(text)});
        if(state.isError()||!state.isObject()){out.error="无法解析搜索结果";break;}
        auto hits=state.property("hits");
        if(hits.isArray())for(auto t:hits.toVariant().toList()){
            Row hit=t.toMap();
            if(out.rows.size()>=500)break;
            if(!permittedPublicUrl(s.adapter,QUrl(hit.value("id").toString()),true)||hit.value("name").toString().isEmpty())continue;
            hit["source"]=s.name;
            if(hit["lang"]=="und"){
                auto hint=hit.value("languageHint").toString()+" "+hit.value("name").toString();
                hit["lang"]=language(hint.remove(title,Qt::CaseInsensitive));
            }
            out.rows<<hit;
        }
        if(state.property("error").isString()){out.error=state.property("error").toString();break;}
        if(!state.property("next").isString())break;
        auto url=QUrl(state.property("next").toString());
        auto raw=get(url,s,{},stop,out.error);
        if(!out.error.isEmpty())break;
        last=state;text=QString::fromUtf8(raw);
    }
    return out;
}
Hits lookup(Source s,Row video,QString title,bool season,Cancel stop){
    if(!s.adapter.isEmpty())return publicLookup(s,video,title,season,stop);
    auto ep=episode(video["ep"].toString());
    QUrl url;QUrlQuery q;
    if(s.name=="ASSRT"){
        url=QUrl("https://api.assrt.net/v1/sub/search");
        if(!season&&ep.first>=0)title+=" "+video["ep"].toString();
        q.addQueryItem("q",title);q.addQueryItem("cnt","15");q.addQueryItem("filelist","1");
    }else{
        bool os=s.name=="OpenSubtitles";
        url=QUrl(os?"https://api.opensubtitles.com/api/v1/subtitles":"https://api.subdl.com/api/v1/subtitles");
        if(!os){
            q.addQueryItem("api_key",s.key);q.addQueryItem("subs_per_page","30");q.addQueryItem("type",ep.first>=0?"tv":"movie");
            q.addQueryItem("client","custom_integration");
        }
        q.addQueryItem(os?"query":"film_name",title);
        if(os&&!season&&!video["movieHash"].toString().isEmpty())q.addQueryItem("moviehash",video["movieHash"].toString());
        if(ep.first>=0){
            q.addQueryItem("season_number",QString::number(ep.first));
            if(!season)q.addQueryItem("episode_number",QString::number(ep.second));
        }else if(video["year"].toInt())q.addQueryItem("year",video["year"].toString());
    }
    url.setQuery(q);
    Hits h;auto raw=get(url,s,{},stop,h.error);
    if(!raw.isEmpty())h.rows=readResponse(s.name,raw,h.error);
    if(s.name=="ASSRT"&&!season&&ep.first>=0&&h.rows.isEmpty()&&h.error.isEmpty()&&!stop->load()&&!video.value("episodic").toBool()){
        q.removeAllQueryItems("q");q.addQueryItem("q",title.section(' ',0,-2));url.setQuery(q);
        raw=get(url,s,{},stop,h.error);
        if(!raw.isEmpty())h.rows=readResponse(s.name,raw,h.error);
    }
    return h;
}
Bundle download(Source s,Row item,Cancel stop){
    QString error;QUrl url;auto id=item["id"].toString();
    if(!s.adapter.isEmpty())url=QUrl(id);
    else if(s.name=="SubDL"){
        if(!id.startsWith("/subtitle/"))return {{},"无效的下载地址"};
        url=QUrl("https://dl.subdl.com"+id);
    }else{
        bool os=s.name=="OpenSubtitles";
        QUrl api(os?"https://api.opensubtitles.com/api/v1/download":"https://api.assrt.net/v1/sub/detail");
        if(!os){QUrlQuery q;q.addQueryItem("id",id);api.setQuery(q);}
        const auto json=QJsonDocument::fromJson(get(api,s,os?QJsonDocument(QJsonObject{{"file_id",id.toInt()}}).toJson(QJsonDocument::Compact):QByteArray(),stop,error)).object();
        if(!error.isEmpty())return {{},error};
        url=QUrl(os?json["link"].toString():json["sub"]["subs"].toArray().first().toObject()["url"].toString());
        if(url.scheme()=="http")url.setScheme("https");
    }
    auto bytes=get(url,s,{},stop,error,0,true);
    if(!error.isEmpty())return {{},error};
    return unpack(bytes,item["name"].toString());
}
}
