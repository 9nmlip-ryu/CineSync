#include "library.h"
#include "archive.h"
#include "titles.h"
#include "art_selection.h"
#include <QFileDialog>
#include "pending.h"
#include <QPointer>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QImageReader>
#include <QBuffer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QSaveFile>
#include <QThreadPool>
#include <QtConcurrentRun>
#include <QRegularExpression>
#include <QTimer>
#include <QCoreApplication>

namespace {
QString cached(const QString &path){
    QFileInfo info(path);
    return info.isFile()?QUrl::fromLocalFile(path).toString():QString();
}
QString checkedFile(const QString &kind,const QString &stamp){
    return kind+"-verified-"+stamp.left(16)+".png";
}
QString autoFile(const QString &kind){
    return kind=="thumb"?"thumb-scene-v2.png":kind+"-auto.png";
}
QString canonical(QString name){return workKey(name,true);}
}
void Library::storeImage(QString key,QString kind,QByteArray data,bool manual){
    auto folder=home+"/art/"+pathKey(key);
    if(!QDir().mkpath(folder))return;
    QBuffer buffer(&data);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
    auto size=reader.size();
    if(!size.isValid()||qint64(size.width())*size.height()>36000000){if(manual)notify("图片无法读取或尺寸过大");return;}
    if(size.width()>2200||size.height()>2200)reader.setScaledSize(size.scaled(2200,2200,Qt::KeepAspectRatio));
    auto image=reader.read();
    if(image.isNull()){if(manual)notify("无法解码图片");return;}
    const auto stamp=pictures[key].toMap()["identityStamp"].toString();
    auto target=folder+"/"+(manual?kind+"-user.png":kind=="thumb"||stamp.isEmpty()?autoFile(kind):checkedFile(kind,stamp));
    QSaveFile file(target);
    if(!file.open(QFile::WriteOnly)||!image.save(&file,"PNG")||!file.commit()){notify("封面缓存无法写入");return;}
    auto entry=pictures.value(key).toMap();
    if(manual||(!QFileInfo::exists(folder+"/"+kind+"-user.png")&&!entry.contains(kind))){
        if(kind=="logo"&&manual)entry["userLogo"]=true;
        entry[kind]=cached(target)+"?v="+QString::number(QDateTime::currentMSecsSinceEpoch());
        pictures[key]=entry;emit artChanged();
    }
}
void Library::searchArtwork(const QString &value){
    if(!installed("art"))return;
    auto item=QJsonDocument::fromJson(value.toUtf8()).object();
    auto id=item["id"].toString();
    if(id.isEmpty()||id.size()>160)return;
    QString key="search/"+id;
    if(item["priority"].toBool()){
        focusedArt=key;
        artQueue.removeIf([](auto it){return it.key().startsWith("search/");});
    }
    if(!pictures.contains(key)){
        QVariantMap entry;
        for(QString part:{"poster","banner"}){
            auto url=cached(home+"/art/"+pathKey(key)+"/"+autoFile(part));
            if(!url.isEmpty())entry[part]=url;
        }
        pictures[key]=entry;if(!entry.isEmpty())emit artChanged();
    }
    queueArtwork(key,item["title"].toString(),item["year"].toString(),item["anime"].toBool(),item["series"].toBool());
}
void Library::refreshPictures(){
    queueIdentities();
    QHash<QString,QString> previous;
    for(auto it=pictures.begin();it!=pictures.end();){
        if(it.key().startsWith("search/"))++it;
        else{
            previous[it.key()]=it.value().toMap()["ownerStamp"].toString();
            it=pictures.erase(it);
        }
    }
    static QThreadPool thumbs;
    thumbs.setMaxThreadCount(1);
    connect(qApp,&QCoreApplication::aboutToQuit,&thumbs,&QThreadPool::clear,Qt::UniqueConnection);
    int count=0;
    for(auto it=links.cbegin();it!=links.cend();++it){
        auto key="web/"+QString::number(-it.key());QVariantMap entry;
        auto dir=home+"/art/"+pathKey(key)+"/";
        for(QString field:{"poster","banner","logo"}){
            auto url=cached(dir+field+"-user.png");
            if(field=="logo"&&!url.isEmpty())entry["userLogo"]=true;
            if(url.isEmpty())url=cached(dir+field+"-auto.png");
            if(!url.isEmpty())entry[field]=url;
        }
        pictures[key]=entry;
        auto item=it.value();
        queueArtwork(key,item["title"].toString(),{},item["category"]=="动画",item["category"]=="动画"||item["category"]=="电视剧");
    }
    past->addPictures();
    QMap<QString,QVariantMap> representatives;
    QMap<QString,QVariantMap> local;
    for(auto &v:library){
        auto r=decorate(v.toMap());if(r.contains("extraKind"))continue;
        auto key=r["groupId"].toString();
        if(r["omitted"].toBool()||prefs.value("items/"+r["ident"].toString()+"/hidden").toBool())continue;
        const auto candidate=r["localArt"].toMap();
        auto &best=local[key];
        for(QString type:{"poster","banner","logo"}){
            if(candidate[type+"Rank"].toInt()>best[type+"Rank"].toInt()){
                best[type]=candidate[type];best[type+"Rank"]=candidate[type+"Rank"];
            }
        }
        auto &current=representatives[key];
        if(!current.isEmpty()&&current.value("offline").toBool()!=r.value("offline").toBool()){
            if(!r.value("offline").toBool())current=r;
            continue;
        }
        if(current.isEmpty()||r["ep"].toString()<current["ep"].toString()||
            (r["ep"]==current["ep"]&&r["bytes"].toLongLong()>current["bytes"].toLongLong()))current=r;
    }
    // A TMDB canonical key can still have a verified IMDb mapping in
    // Wikidata. Keep movie years and TV IDs in separate namespaces.
    QHash<QString,QStringList> mapped;
    for(const auto &v:std::as_const(titleRecords)){
        const auto record=v.toMap();
        if(record["source"]!="wikidata")continue;
        auto refs=record["providerIds"].toStringList();
        refs<<record["providerId"].toString();
        const auto scope=record["series"].toBool()?QString("tv/"):record["year"].toString()+"/";
        for(const auto &ref:std::as_const(refs))if(Titles::validId(ref))mapped[scope+ref]<<refs;
    }
    for(auto it=representatives.cbegin();it!=representatives.cend();++it){
        auto key=it.key();const auto &r=it.value();
        auto folder=home+"/art/"+pathKey(key)+"/";QVariantMap entry;
        const auto prior=home+"/art/"+pathKey(r["legacyGroup"].toString())+"/";
        const bool anime=r["category"]=="动画",series=!r["ep"].toString().isEmpty();
        auto ids=r["providerIds"].toStringList();
        ids<<r["autoId"].toString();
        const auto scope=series?QString("tv/"):r["year"].toString()+"/";
        const auto direct=ids;
        for(const auto &ref:direct)ids<<mapped.value(scope+ref);
        ids.removeIf([](const QString &s){return !Titles::validId(s);});
        ids.removeDuplicates();ids.sort();
        const auto stamp=pathKey("art-v2|"+key+"|"+r["category"].toString()+"|"+r["year"].toString()+
                                 "|"+ids.join(",")+"|"+r["work"].toString());
        entry["identityStamp"]=stamp;
        const auto owner=stamp+"/"+r["ident"].toString()+"/"+r["sample"].toString();
        entry["ownerStamp"]=owner;
        static const QRegularExpression chineseName(R"(\p{Han})"),kanaName(R"([\p{Katakana}\p{Hiragana}])");
        static const QRegularExpression formatPrefix(R"(^\s*(?:剧场版|劇場版|電影版|电影版))");
        const auto display=r["displayTitle"].toString().remove(formatPrefix);
        entry["needsName"]=!r["manualGroup"].toBool()&&!prefs.contains("work/"+pathKey(key)+"/displayName")&&
            (!chineseName.match(display).hasMatch()||kanaName.match(display).hasMatch());
        entry["needsRegion"]=r["countries"].toStringList().isEmpty()&&prefs.value("verifiedAreas/"+stamp).toStringList().isEmpty();
        if(previous.value(key)!=owner){
            lookedUp.remove("online/"+key);
            lookedUp.remove("thumb/"+key);
            artQueue.remove(key);
        }
        for(QString kind:{"poster","banner","logo","thumb"}){
            QString url=cached(folder+kind+"-user.png");
            if(url.isEmpty()&&prior!=folder)url=cached(prior+kind+"-user.png");
            if(kind=="logo"&&!url.isEmpty())entry["userLogo"]=true;
            if(url.isEmpty())url=local[key][kind].toString();
            if(url.isEmpty())url=cached(folder+(kind=="thumb"?autoFile(kind):checkedFile(kind,stamp)));
            if(url.isEmpty()&&!autoArtwork())url=cached(folder+autoFile(kind));
            if(url.isEmpty()&&kind=="thumb"&&prior!=folder)url=cached(prior+autoFile(kind));
            if(!url.isEmpty())entry[kind]=url;
        }
        pictures[key]=entry;
        if(r.value("offline").toBool())continue;
        if(!entry.contains("thumb")&&!entry.contains("banner")&&r["bytes"].toLongLong()>1024&&!lookedUp.contains("thumb/"+key)&&count++<120){
            lookedUp<<"thumb/"+key;
            auto w=new QFutureWatcher<QByteArray>(this);
            connect(w,&QFutureWatcher<QByteArray>::finished,this,[this,w,key,owner]{
                auto data=w->result();w->deleteLater();
                if(!quitting&&!draining&&!data.isEmpty()&&pictures.value(key).toMap()["ownerStamp"]==owner)storeImage(key,"thumb",data,false);
            });
            w->setFuture(QtConcurrent::run(&thumbs,thumbnail,r["path"].toString()));
        }
        if(r["edition"]=="版本待确认")continue;
        const auto name=r["work"].toString(),year=r["year"].toString();
        const auto memo=prefs.value("recognition/v2/"+stamp).toMap();
        if(memo.value("until").toLongLong()>QDateTime::currentSecsSinceEpoch()&&
           !(memo["status"]=="verified"&&entry["needsRegion"].toBool()&&!memo["regionRetry"].toBool()))continue;
        // A local display override is private. Never search for that spelling.
        if(r["manualGroup"].toBool()&&!r["matched"].toBool())continue;
        queueArtwork(key,r["autoWork"].toString().isEmpty()?r["title"].toString():r["autoWork"].toString(),year,anime,series,r["autoId"].toString());
        if(artQueue.contains(key)){
            auto &q=artQueue[key];
            auto matched=ids+memo["ids"].toStringList();matched.removeDuplicates();
            q["ids"]=matched;q["stamp"]=stamp;q["owner"]=owner;
            q["aliases"]=r["aliases"].toStringList()<<r["autoOriginal"].toString();
            q["known"]=!r["nfoOriginal"].toString().isEmpty()||(!series&&!Titles::filmNames(name,year).isEmpty());
        }
    }
    emit artChanged();
}
void Library::artMenu(const QString &key,int id){
    QString title=links.value(id)["title"].toString();
    for(auto &v:library)if(v.toMap()["ident"].toInt()==id)title=decorate(v.toMap())["work"].toString();
    const bool present=!title.isEmpty();
    if(!present)title=past->title(key);
    if(title.isEmpty())return;
    QMenu menu;
    auto rename=menu.addAction("修正影片显示名称…");
    auto retry=menu.addAction("重新识别");
    retry->setVisible(id>0&&present&&installed("art"));retry->setEnabled(!recognizing);
    menu.addAction("选择封面…")->setData("poster");
    menu.addAction("选择横幅…")->setData("banner");
    menu.addAction("选择透明标题 Logo…")->setData("logo");
    auto bg=menu.addAction("在 Bangumi 查找封面…");bg->setVisible(installed("art"));
    auto tm=menu.addAction("在 TMDB 查找海报、横幅和 Logo…");tm->setVisible(installed("art"));
    const QString dir=home+"/art/"+pathKey(key)+"/";
    const QStringList types{"poster","banner","logo"};
    auto reset=menu.addAction("恢复自动图片");
    auto undo=menu.addAction("撤销恢复自动图片");
    bool backed=false;
    for(const auto &type:types)backed|=QFileInfo::exists(dir+type+"-user.undo");
    undo->setVisible(backed);
    auto a=menu.exec(QCursor::pos());if(!a)return;
    if(a==retry){recognize("single",key);return;}
    if(a==rename){
        auto field="work/"+pathKey(key)+"/displayName";bool accepted=false;
        auto value=QInputDialog::getText(nullptr,"修正片名","仅修改影片显示名称，留空恢复自动识别",QLineEdit::Normal,
            prefs.value(field,title).toString(),&accepted);
        if(accepted){
            if(value.trimmed().isEmpty())prefs.remove(field);else prefs.setValue(field,value.trimmed().left(140));
            render();
        }
        return;
    }
    if(a==reset||a==undo){
        bool failed=false,changed=false;
        for(const auto &type:types){
            const auto image=dir+type+"-user.png",backup=dir+type+"-user.undo";
            if(a==undo){
                if(!QFileInfo::exists(backup))continue;
                if(QFileInfo::exists(image)||!QFile::rename(backup,image))failed=true;
                else changed=true;
            }else if(QFileInfo::exists(image)){
                if(QFileInfo::exists(backup)&&!QFile::remove(backup)){failed=true;continue;}
                if(!QFile::rename(image,backup))failed=true;else changed=true;
            }
        }
        if(changed)refreshPictures();
        if(failed)notify("部分图片未能切换，已保留现有图片");
        else if(changed&&a==reset)notify("已恢复自动图片，可在图片菜单中撤销");
        return;
    }
    if(a==bg||a==tm){
        if(a==tm&&apiToken.isEmpty()){imageSettings();if(apiToken.isEmpty())return;}
        auto query=QInputDialog::getText(nullptr,"在线查找","仅发送以下片名",QLineEdit::Normal,title).trimmed();
        if(!query.isEmpty())onlinePictures(key,query,true,a==bg);
        return;
    }
    auto file=QFileDialog::getOpenFileName(nullptr,"选择图片",{},"图片 (*.jpg *.jpeg *.png *.webp)");
    if(file.isEmpty())return;
    QFile f(file);
    if(!f.open(QFile::ReadOnly)||f.size()>16*1024*1024){notify("请选择小于 16 MiB 的本地图片");return;}
    storeImage(key,a->data().toString(),f.readAll(),true);
}
void Library::imageSettings(){
    QDialog dlg;dlg.setWindowTitle("在线海报来源");dlg.setMinimumWidth(450);
    auto form=new QFormLayout(&dlg);
    auto explain=[form](const QString &text){
        auto note=new QLabel(text);
        note->setWordWrap(true);
        form->addRow(note);
    };
    explain("手动和本地图片优先。联网查图会查询片名或作品编号，不发送视频或本地路径。");
    auto token=new QLineEdit(apiToken);token->setEchoMode(QLineEdit::Password);
    form->addRow("TMDB 读取令牌（本次运行）",token);
    auto automatic=new QCheckBox("联网自动补全海报和横幅，重名无法区分时跳过");
    const bool optIn=qApp->property("offlineArtwork").toBool()&&qApp->property("labArtworkOptIn").toBool();
    const auto setting=optIn?"images/labAuto":"images/auto";
    automatic->setChecked(prefs.value(setting,!optIn).toBool());form->addRow(automatic);
    explain("动画优先使用 Bangumi，AniList 补图。\n"
            "电影和剧集使用 Cinemeta，按作品编号向 IMDb 核对。\n"
            "填写 TMDB 令牌后优先使用其图片。\n"
            "This product uses the TMDB API but is not endorsed or certified by TMDB.");
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    if(dlg.exec()){apiToken=token->text().trimmed();prefs.setValue(setting,automatic->isChecked());artTimer.stop();artQueue.clear();lookedUp.clear();refreshPictures();}
}
void Library::onlinePictures(QString key,QString title,bool interactive,bool bgm,QString ref){
    QFile f(":"+modulePage("art").path());if(!f.open(QFile::ReadOnly))return;
    auto endpoints=QJsonDocument::fromJson(f.readAll()).object();
    auto tm=endpoints["tmdb"].toString(),cdn=endpoints["cdn"].toString();
    QString kind=key.startsWith("series/")||(key.startsWith("search/")&&key.endsWith("/s"))?"tv":"movie";
    if(key.startsWith("web/")){
        auto item=links.value(-key.section('/',-1).toInt());
        if(item["category"]=="电视剧"||item["category"]=="动画")kind="tv";
    }
    QUrl url(bgm?endpoints["bangumi"].toString()+"/v0/search/subjects?limit=10":tm+"/search/"+kind+"?language=zh-CN&query="+QString::fromLatin1(QUrl::toPercentEncoding(title)));
    const bool exact=Titles::validId(ref)&&ref.startsWith(bgm?"bangumi:":"tmdb:");
    if(exact){
        const auto id=ref.section(':',1);
        url=QUrl(bgm?endpoints["bangumi"].toString()+"/v0/subjects/"+id:
                 tm+"/"+kind+"/"+id+"?language=zh-CN&append_to_response=external_ids");
    }
    auto receive=[this,key,interactive](QString part,QUrl u){
        if(!interactive&&(!autoArtwork()||pictures.value(key).toMap().contains(part)))return;
        if(u.scheme()!="https"||!QStringList{"image.tmdb.org","lain.bgm.tv","lain.bangumi.tv"}.contains(u.host()))return;
        fetch(u,16*1024*1024,[this,key,part,interactive](QByteArray data,QString error){
            if(!error.isEmpty()){if(interactive)notify("图片获取失败 "+error);return;}
            if(interactive||(autoArtwork()&&pictures.contains(key)&&!pictures[key].toMap().contains(part)))storeImage(key,part,data,interactive);
        });
    };
    if(interactive){pictureHunt=true;notify("正在查找 "+title);}
    fetch(url,4*1024*1024,[=,this](QByteArray data,QString error){
        if(interactive){pictureHunt=false;emit updated();}
        if(!interactive&&(!autoArtwork()||!pictures.contains(key)))return;
        const auto response=QJsonDocument::fromJson(data).object();
        if(exact&&(QString::number(response["id"].toInteger())!=ref.section(':',1)||!error.isEmpty()))return;
        auto items=exact?QJsonArray{response}:response[bgm?"data":"results"].toArray();
        QStringList labels;QList<QJsonObject> options;
        for(auto value:items){
            auto r=value.toObject();auto a=r[bgm?"name_cn":kind=="tv"?"name":"title"].toString();
            auto b=r[bgm?"name":kind=="tv"?"original_name":"original_title"].toString();
            if(!interactive&&!exact){
                const auto normalized=canonical(title);
                if(normalized!=canonical(a)&&normalized!=canonical(b)&&
                   normalized!=canonical(localizedName(b,aliases()))&&normalized!=canonical(localizedName(a,aliases())))continue;
                auto year=key.section('/',-1);
                if(kind=="movie"&&year.size()==4&&!r["release_date"].toString().startsWith(year))continue;
            }
            auto date=r[bgm?"date":kind=="tv"?"first_air_date":"release_date"].toString().left(4);
            labels<<a+"   "+b+"   "+date+"   #"+QString::number(r["id"].toInt());options<<r;
        }
        if(options.isEmpty()){if(interactive)notify(error.isEmpty()?"没有匹配的作品":"在线获取失败 "+error);return;}
        int i=0;
        if(interactive){
            auto choice=QInputDialog::getItem(nullptr,"选择作品","匹配到多个来源时请核对片名和年份",labels,0,false);
            i=labels.indexOf(choice);if(i<0)return;
        }else if(options.size()!=1)return;
        auto result=options[i];
        if(!key.startsWith("web/")&&result["id"].toInt()>0){
            const auto a=result[bgm?"name_cn":kind=="tv"?"name":"title"].toString();
            const auto b=result[bgm?"name":kind=="tv"?"original_name":"original_title"].toString();
            const auto year=kind=="movie"?result[bgm?"date":"release_date"].toString().left(4):QString();
            const auto source=(bgm?"bangumi:":"tmdb:")+QString::number(result["id"].toInt());
            const auto imdb="imdb:"+result["external_ids"].toObject()["imdb_id"].toString();
            QStringList ids{source};if(!bgm&&Titles::validId(imdb))ids<<imdb;
            sourceIds[key]=source;
            rememberTitle({{"providerId",source},{"providerIds",ids},
                           {"names",QStringList{a,b}},{"original",b},{"series",kind=="tv"},{"year",year}});
        }
        auto translated=chineseTitle(result[bgm?"name_cn":kind=="tv"?"name":"title"].toString());
        if(!translated.isEmpty())prefs.setValue("work/"+pathKey(key)+"/zh",translated);
        if(interactive){
            auto genres=result["genre_ids"].toArray();
            auto type=bgm||genres.contains(16)?"动画":genres.contains(99)?"纪录片":kind=="tv"?"电视剧":"电影";
            prefs.setValue("work/"+pathKey(key)+"/matchedType",type);
        }
        if(interactive||!translated.isEmpty())render();
        if(bgm){
            auto image=result["images"].toObject()["large"].toString();
            if(image.isEmpty()){if(interactive)notify("该作品没有封面");return;}
            receive("poster",QUrl(image));return;
        }
        auto id=QString::number(result["id"].toInt());
        fetch(QUrl(tm+"/"+kind+"/"+id+"/images?include_image_language=zh,ja,en,null"),4*1024*1024,[=,this](QByteArray body,QString err){
            auto images=QJsonDocument::fromJson(body).object();
            if(interactive&&!err.isEmpty())notify(err);
            for(QString section:{"posters","backdrops","logos"}){
                auto list=images[section].toArray();
                auto part=section=="posters"?"poster":section=="logos"?"logo":"banner";
                auto path=preferredImage(list,part);
                if(path.isEmpty()&&section!="logos")path=result[section=="posters"?"poster_path":"backdrop_path"].toString();
                if(path.startsWith('/')&&!path.contains("..")&&!path.mid(1).contains('/'))
                    receive(part,QUrl(cdn+(section=="backdrops"?"/w1280":section=="posters"?"/w780":"/w500")+path));
            }
        });
    },bgm&&!exact?QJsonDocument(QJsonObject{{"keyword",title},{"filter",QJsonObject{{"type",QJsonArray{2}}}}}).toJson(QJsonDocument::Compact):QByteArray());
}

// A retry walks the current catalogue, never the filesystem. The progress
// counter advances only after the last metadata/image reply for a work.
void Library::recognize(QString mode,QString single){
    if(recognizing||quitting||draining)return;
    if(!autoArtwork()){notify("请先在“在线海报来源”开启自动匹配");return;}
    struct Batch{
        QMap<QString,QVariantMap> jobs;
        int total=0,updated=0;
        bool busy=false;
    };
    auto state=std::make_shared<Batch>();
    for(const auto &v:std::as_const(library)){
        const auto r=decorate(v.toMap());
        const auto key=r["groupId"].toString();
        if(!single.isEmpty()&&key!=single)continue;
        const auto image=pictures.value(key).toMap();
        const auto stamp=image["identityStamp"].toString();
        if(stamp.isEmpty()||r.value("offline").toBool()||r.contains("extraKind")||
           r["omitted"].toBool()||r["edition"]=="版本待确认"||state->jobs.contains(key))continue;
        if(mode=="names"&&!image.value("needsName").toBool())continue;
        if(mode=="art"&&image.contains("banner")&&image.contains("poster"))continue;
        QStringList ids=r["providerIds"].toStringList();
        ids<<r["autoId"].toString()<<prefs.value("recognition/v2/"+stamp).toMap().value("ids").toStringList();
        ids.removeIf([](QString id){return !Titles::validId(id);});ids.removeDuplicates();
        if(mode=="missing"&&(!ids.isEmpty()||r["matched"].toBool()))continue;
        auto name=r["autoWork"].toString().simplified();
        if(name.isEmpty()||r["manualGroup"].toBool())name=r["title"].toString().simplified();
        static const QRegularExpression unsafe(R"((://|www\.|[\\?#&=]|^[A-Za-z]:|[\x00-\x1f]|^/|^[a-f0-9]{24,}$))",QRegularExpression::CaseInsensitiveOption);
        if(name.isEmpty()||name.size()>120||unsafe.match(name).hasMatch()||name.count('/')>1)continue;
        QVariantMap q{{"mode",mode},{"owner",image["ownerStamp"]},{"stamp",stamp},{"name",name},
            {"anime",r["category"]=="动画"},{"series",!r["ep"].toString().isEmpty()},{"year",r["year"]},
            {"ids",ids},{"aliases",r["aliases"]},{"known",!Titles::filmNames(name,r["year"].toString()).isEmpty()}};
        state->jobs.insert(key,q);
    }
    if(state->jobs.isEmpty()){notify("没有需要补全的作品");return;}
    recognizing=true;
    const int generation=++recognitionGeneration;
    state->total=state->jobs.size();
    auto progress=new Pending("重新识别","正在重新识别…");
    auto timer=new QTimer(progress);
    connect(this,&QObject::destroyed,progress,&QObject::deleteLater);
    connect(progress,&QDialog::rejected,this,[this,generation,progress,state]{
        if(generation==recognitionGeneration){
            ++recognitionGeneration;recognizing=false;
            notify(QString("已取消 · 已补全 %1 部").arg(state->updated));
        }
        progress->deleteLater();
    });
    connect(timer,&QTimer::timeout,this,[=,this]{
        if(state->busy)return;
        if(!autoArtwork()||quitting||draining||generation!=recognitionGeneration||state->jobs.isEmpty()){
            recognizing=false;progress->deleteLater();
            notify(QString("重新识别 · 已补全 %1 部，共 %2 部 · 未确认的作品保留原资料").arg(state->updated).arg(state->total));
            return;
        }
        const auto key=state->jobs.firstKey();
        auto query=state->jobs.take(key);
        state->busy=true;artQueue.remove(key);
        // A title refresh can schedule the automatic missing-region pass.
        // Keep this explicit request in control of the fields for this owner.
        lookedUp.insert("online/"+key);
        lookedUp.insert("explicit/"+query.value("owner").toString());
        progress->say(QString("正在重新识别  %1 / %2\n%3").arg(state->total-state->jobs.size()).arg(state->total).arg(query.value("name").toString().left(48)));
        const auto before=pictures.value(key);
        const auto nameKey="work/"+pathKey(key)+"/zh";
        const auto prior=prefs.value(nameKey);
        const auto guard=QPointer<Pending>(progress);
        auto done=std::shared_ptr<int>(new int(generation),[=,self=QPointer<Library>(this)](int *token){
            delete token;
            if(!self||!guard||self->recognitionGeneration!=generation)return;
            if(before!=self->pictures.value(key)||prior!=self->prefs.value(nameKey))++state->updated;
            state->busy=false;
        });
        localArtwork(key,query,done);
    });
    progress->show();timer->start(1050);
}
