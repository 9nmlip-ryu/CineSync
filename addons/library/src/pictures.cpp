#include "library.h"
#include "titles.h"
#include "art_selection.h"
#include <QFileDialog>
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
    auto target=folder+"/"+(manual?kind+"-user.png":autoFile(kind));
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
    for(auto it=pictures.begin();it!=pictures.end();){
        if(it.key().startsWith("search/"))++it;
        else it=pictures.erase(it);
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
        if(current.isEmpty()||r["ep"].toString()<current["ep"].toString()||
            (r["ep"]==current["ep"]&&r["bytes"].toLongLong()>current["bytes"].toLongLong()))current=r;
    }
    for(auto it=representatives.cbegin();it!=representatives.cend();++it){
        auto key=it.key();const auto &r=it.value();
        auto folder=home+"/art/"+pathKey(key)+"/";QVariantMap entry;
        const auto prior=home+"/art/"+pathKey(r["legacyGroup"].toString())+"/";
        for(QString kind:{"poster","banner","logo","thumb"}){
            QString url=cached(folder+kind+"-user.png");
            if(url.isEmpty()&&prior!=folder)url=cached(prior+kind+"-user.png");
            if(kind=="logo"&&!url.isEmpty())entry["userLogo"]=true;
            if(url.isEmpty())url=local[key][kind].toString();
            if(url.isEmpty())url=cached(folder+autoFile(kind));
            if(url.isEmpty()&&prior!=folder)url=cached(prior+autoFile(kind));
            if(!url.isEmpty())entry[kind]=url;
        }
        pictures[key]=entry;
        if(!entry.contains("thumb")&&!entry.contains("banner")&&r["bytes"].toLongLong()>1024&&!lookedUp.contains("thumb/"+key)&&count++<120){
            lookedUp<<"thumb/"+key;
            auto w=new QFutureWatcher<QByteArray>(this);
            connect(w,&QFutureWatcher<QByteArray>::finished,this,[this,w,key]{
                auto data=w->result();w->deleteLater();
                if(!data.isEmpty())storeImage(key,"thumb",data,false);
            });
            w->setFuture(QtConcurrent::run(&thumbs,thumbnail,r["path"].toString()));
        }
        if(r["edition"]!="版本待确认")queueArtwork(key,r["work"].toString(),r["year"].toString(),r["category"]=="动画",
            !r["ep"].toString().isEmpty(),r["autoId"].toString());
    }
    emit artChanged();
}
void Library::artMenu(const QString &key,int id){
    QString title=links.value(id)["title"].toString();
    for(auto &v:library)if(v.toMap()["ident"].toInt()==id)title=decorate(v.toMap())["work"].toString();
    if(title.isEmpty())return;
    QMenu menu;
    auto rename=menu.addAction("修正影片显示名称…");
    menu.addAction("选择封面…")->setData("poster");
    menu.addAction("选择横幅…")->setData("banner");
    menu.addAction("选择透明标题 Logo…")->setData("logo");
    auto bg=menu.addAction("在 Bangumi 查找封面…");bg->setVisible(installed("art"));
    auto tm=menu.addAction("在 TMDB 查找海报、横幅和 Logo…");tm->setVisible(installed("art"));
    auto reset=menu.addAction("恢复自动图片");
    auto a=menu.exec(QCursor::pos());if(!a)return;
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
    if(a==reset){
        for(QString type:{"poster","banner","logo"})QFile::remove(home+"/art/"+pathKey(key)+"/"+type+"-user.png");
        refreshPictures();return;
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
    form->addRow(new QLabel("手动和本地图片优先。联网查图只按片名检索，不发送视频、网址或本地路径。"));
    auto token=new QLineEdit(apiToken);token->setEchoMode(QLineEdit::Password);
    form->addRow("TMDB 读取令牌（本次运行）",token);
    auto automatic=new QCheckBox("联网自动补全海报和横幅，重名无法区分时跳过");
    automatic->setChecked(prefs.value("images/auto",true).toBool());form->addRow(automatic);
    form->addRow(new QLabel("默认使用 Cinemeta、MetaHub 和 AniList。可手动查找 Bangumi，或填写 TMDB 令牌。\nThis product uses the TMDB API but is not endorsed or certified by TMDB."));
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    if(dlg.exec()){apiToken=token->text().trimmed();prefs.setValue("images/auto",automatic->isChecked());artTimer.stop();artQueue.clear();lookedUp.clear();refreshPictures();}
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
    if(interactive)notify("正在查找 "+title);
    fetch(url,4*1024*1024,[=,this](QByteArray data,QString error){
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
