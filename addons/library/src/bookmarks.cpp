#include "titles.h"
#include <QUrlQuery>
#include <QJsonArray>
#include <QInputDialog>
#include "library.h"
#include <QWebSocket>
#include "art_selection.h"
#include <QWebSocketCorsAuthenticator>
#include <QWebSocketServer>
#include <QJsonDocument>
#include <QDesktopServices>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QFormLayout>
#include <QClipboard>
#include <QApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <QCheckBox>
#include "vault.h"
#include "diary.h"

namespace {
bool safePage(const QString &text){
    QUrl u(text,QUrl::StrictMode);
    return text.size()<=8192&&u.isValid()&&(u.scheme()=="https"||u.scheme()=="http")&&!u.host().isEmpty()&&u.userInfo().isEmpty()&&!text.contains(QRegularExpression("[\\x00-\\x1f]"));
}
QString cleanPage(QString text){
    if(!safePage(text))return {};
    QUrl url(text);QUrlQuery query;
    static const QRegularExpression allowed("^(p|part|id|vid|v|aid|bvid|cid|season|sid|nid|ji|ep|episode|episodeNumber|episode_number|episode_no)$",QRegularExpression::CaseInsensitiveOption);
    for(auto pair:QUrlQuery(url).queryItems()){
        if(!allowed.match(pair.first).hasMatch()||query.hasQueryItem(pair.first)||
           !QRegularExpression("^[A-Za-z0-9_-]{1,80}$").match(pair.second).hasMatch())continue;
        query.addQueryItem(pair.first,pair.second);
    }
    url.setQuery(query);
    if(!QRegularExpression(R"(^!?/[a-zA-Z0-9/_-]+(?:\?(?:ep|episode|id)=\d+)?$|^(?:ep=)?\d+$)").match(url.fragment()).hasMatch())url.setFragment({});
    return url.toString(QUrl::FullyEncoded);
}
QString normalize(QString name){return name.simplified().normalized(QString::NormalizationForm_KC).toCaseFolded();}
// Explicit seasons sort before episode numbers. Unknown labels are never
// replaced automatically, so a special or a manual note stays intact.
int episodeOrder(QString label){
    label=label.normalized(QString::NormalizationForm_KC).simplified().toUpper();
    if(label.isEmpty())return 0;
    static const QRegularExpression code(R"(^(?:S(\d{1,2})[ ._-]*)?(?:E(?:P(?:ISODE)?)?[ ._-]*)?(\d{1,4})$)");
    auto match=code.match(label);
    if(match.hasMatch())return qMax(1,match.captured(1).toInt())*10000+match.captured(2).toInt();
    static const QRegularExpression domestic(R"(^第\s*([0-9零〇一二两三四五六七八九十百千]{1,7})\s*[话話集回期]$)");
    match=domestic.match(label);
    if(!match.hasMatch())return -1;
    QString n=match.captured(1);
    n.replace("〇","零").replace("两","二");
    int sum=0,value=0;
    for(auto c:n){
        const int digit=c.isDigit()?c.digitValue():QString("零一二三四五六七八九").indexOf(c);
        if(digit>=0)value=value*10+digit;
        else{
            const int unit=c==u'十'?10:c==u'百'?100:1000;
            sum+=qMax(value,1)*unit;value=0;
        }
        if(sum+value>9999)return -1;
    }
    return 10000+sum+value;
}
}
void Library::listenBookmarks(quint16 port){
    if(!installed("library"))return;
    auto service=new QWebSocketServer("CineSync Library",QWebSocketServer::NonSecureMode,this);
    connect(service,&QWebSocketServer::originAuthenticationRequired,this,[](QWebSocketCorsAuthenticator *a){
        a->setAllowed(a->origin()=="chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc");
    });
    connect(service,&QWebSocketServer::newConnection,this,[this,service]{
        while(auto s=service->nextPendingConnection()){
            s->setParent(service);s->setMaxAllowedIncomingMessageSize(32768);
            connect(s,&QWebSocket::disconnected,s,&QObject::deleteLater);
            QTimer::singleShot(5000,s,[s]{s->close();});
            connect(s,&QWebSocket::textMessageReceived,s,[this,s](QString message){
                if(s->property("used").toBool()||!s->peerAddress().isLoopback())return;
                s->setProperty("used",true);
                auto r=bookmark(QJsonDocument::fromJson(message.toUtf8()).object());
                s->sendTextMessage(QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact)));
            });
        }
    });
    if(!service->listen(QHostAddress::LocalHost,port)){service->deleteLater();notify("收藏扩展端口已被占用，可手动添加在线入口");}
    else bookmarkPort=service->serverPort();
}
void Library::readBookmarks(){
    if(!installed("library"))return;
    if(prefs.value("webFormat").toInt()<2){
        // Additive migration. Never overwrite the original encrypted blobs or diary references.
        for(const auto &k:prefs.allKeys()){
            if(k=="nextLink"||k.startsWith("webItems/")||k.startsWith("diary/webDone/")||k.startsWith("diary/log/")){
                if(!prefs.contains("webBackup1/"+k))prefs.setValue("webBackup1/"+k,prefs.value(k));
            }
        }
        prefs.sync();if(prefs.status()!=QSettings::NoError)return;
        prefs.setValue("webFormat",2);prefs.sync();
    }
    prefs.beginGroup("webItems");
    for(auto k:prefs.childKeys()){
        auto item=QJsonDocument::fromJson(vault(prefs.value(k).toByteArray(),true)).object();
        if(k.toInt()<0&&safePage(item["url"].toString()))links[k.toInt()]=item;
    }
    prefs.endGroup();
}
bool Library::storeWeb(int id,QJsonObject item){
    auto bytes=vault(QJsonDocument(item).toJson(QJsonDocument::Compact));
    if(bytes.isEmpty()||!links.contains(id))return false;
    const auto key="webItems/"+QString::number(id);
    auto original=prefs.value(key);
    prefs.setValue(key,bytes);prefs.sync();
    if(prefs.status()!=QSettings::NoError){prefs.setValue(key,original);return false;}
    links[id]=item;return true;
}
QJsonObject Library::bookmark(QJsonObject request){
    if(draining||quitting)return {};
    if(request.contains("url"))request["url"]=cleanPage(request["url"].toString());
    auto key=request["key"].toString();
    if(!key.isEmpty()&&!QRegularExpression("^[a-f0-9]{64}$").match(key).hasMatch())return {};
    const auto op=request["op"].toString();
    if(op=="parts"||op=="viewed"){
        const int id=request["id"].toInt();
        auto item=links.value(id);
        if(id>=0||key.isEmpty()||item["key"]!=key||!item["tracking"].toBool(true))return {};
        const QUrl before(item["url"].toString());
        auto same=[&](const QUrl &u){return u.isValid()&&u.scheme()==before.scheme()&&u.authority()==before.authority();};
        if(op=="viewed"){
            const auto label=request["episode"].toString();
            int order=episodeOrder(label);
            auto url=request["url"].toString();
            if(setting("skipHistory")||!safePage(url)||order<=0||label.size()>36||!same(QUrl(url)))return {};
            if(!item["parts"].toArray().isEmpty()){
                bool ok=false;
                for(auto v:item["parts"].toArray()){
                    auto part=v.toObject();
                    if(part["url"]==url&&episodeOrder(part["episode"].toString())==order)ok=true;
                }
                if(!ok)return {};
            }
            item["recent"]=label;item["recentUrl"]=url;
            if(order>episodeOrder(item["episode"].toString())){item["episode"]=label;item["url"]=url;}
            item["played"]=QDateTime::currentSecsSinceEpoch();
            if(!storeWeb(id,item))return {};
            journal->recordWeb(id,order/10000,order%10000,false,pathKey(url));
            render();return {{"ok",true}};
        }
        const auto now=QDateTime::currentMSecsSinceEpoch();
        webBatches.removeIf([now](auto it){return it.value()["until"].toInteger()<now;});
        const auto batch=request["batch"].toString(),source=request["source"].toString();
        const int total=request["total"].toInt(),i=request["i"].toInt(-1),season=request["season"].toInt();
        auto rows=request["items"].toArray();
        if(request["v"]!=1||total<1||total>50||i<0||i>=total||season<1||season>99||rows.isEmpty()||rows.size()>10||
           !QRegularExpression("^[a-fA-F0-9-]{36}$").match(batch).hasMatch()||
           !QRegularExpression("^(BV[A-Za-z0-9]+|av[0-9]+)$").match(source).hasMatch()||
           !(before.host()=="bilibili.com"||before.host().endsWith(".bilibili.com"))||
           before.path().section('/',2,2)!=source)return {};
        auto meta=request;meta.remove("i");meta.remove("items");
        if(!webBatches.contains(batch)){
            if(webBatches.size()>=8)return {};
            webBatches[batch]={{"meta",meta},{"until",now+30000}};
        }
        auto &pending=webBatches[batch];const auto seq=QString::number(i);
        if(pending["meta"]!=meta||(pending.contains(seq)&&pending[seq].toArray()!=rows))return {};
        pending[seq]=rows;
        QJsonArray merged;
        for(int n=0;n<total;n++){
            auto name=QString::number(n);
            if(!pending.contains(name))return {{"ok",true},{"pending",true}};
            for(auto v:pending[name].toArray())merged.append(v);
        }
        webBatches.remove(batch);
        QMap<QString,QJsonObject> parts;
        for(auto v:item["parts"].toArray())parts[v.toObject()["url"].toString()]=v.toObject();
        for(auto v:merged){
            auto row=v.toObject();auto url=cleanPage(row["url"].toString());
            QUrl u(url);int part=row["part"].toInt();
            auto label=row["episode"].toString();int order=episodeOrder(label);
            if(!same(u)||u.path().section('/',1,2)!="video/"+source||url.size()>1024||part<1||part>9999||
               QUrlQuery(u).queryItemValue("p").toInt()!=part||
               (!label.isEmpty()&&(order<=0||order/10000!=season||order%10000==0)))return {};
            if(parts.value(url)["manual"].toBool())continue;
            parts[url]={{"url",url},{"part",part},{"source",source},{"episode",row["extra"].toBool()?QString():label},
                        {"candidate",qBound(0,row["candidate"].toInt(),9999)},{"label",row["label"].toString().left(120)},{"extra",row["extra"].toBool()}};
        }
        if(parts.size()>500)return {};
        QJsonArray list;for(auto v:parts)list.append(v);
        item["parts"]=list;item["claimed"]=qBound(0,request["claimed"].toInt(),9999);
        for(auto field:{"raw","quality","subtitles"})item[field]=request[field].toString().left(240);
        if(!storeWeb(id,item))return {};
        render();return {{"ok",true},{"count",list.size()}};
    }
    if(op=="track"||op=="tracking"){
        const int id=request["id"].toInt();
        auto item=links.value(id);
        if(id>=0||key.isEmpty()||item["key"]!=key)return {};
        if(op=="tracking"){
            if(!request["tracking"].isBool())return {};
            item["tracking"]=request["tracking"];
            webBatches.clear();
        }else{
            const auto url=request["url"].toString(),episode=request["episode"].toString().simplified();
            const QUrl before(item["url"].toString()),after(url);
            if(!item["tracking"].toBool(true)||!safePage(url)||before.scheme()!=after.scheme()||
               before.authority()!=after.authority()||episode.size()>36||episodeOrder(episode)<=0)return {};
            if(!item["parts"].toArray().isEmpty())return {{"ok",true},{"updated",false}};
            const int previous=episodeOrder(item["episode"].toString());
            if(previous<0||episodeOrder(episode)<=previous)return {{"ok",true},{"updated",false}};
            for(auto it=links.cbegin();it!=links.cend();++it)
                if(it.key()!=id&&it->value("url")==url)return {};
            item["episode"]=episode;
            item["url"]=url;
            item["played"]=QDateTime::currentSecsSinceEpoch();
        }
        const auto encoded=vault(QJsonDocument(item).toJson(QJsonDocument::Compact));
        if(encoded.isEmpty())return {};
        prefs.setValue("webItems/"+QString::number(id),encoded);prefs.sync();
        if(prefs.status()!=QSettings::NoError)return {};
        links[id]=item;
        if(op=="track")render();
        return {{"ok",true},{"updated",true}};
    }
    if(op=="watched"){
        // Legacy notifications count as having watched, never as completion.
        const int id=request["id"].toInt();
        const auto item=links.value(id);
        const auto episode=request["episode"].toString().simplified();
        const int order=episodeOrder(episode);
        if(id>=0||key.isEmpty()||item["key"]!=key||!item["tracking"].toBool(true)||episode.size()>36||order<=0||setting("skipHistory"))return {};
        journal->recordWeb(id,order/10000,order%10000,false);render();
        return {{"ok",true}};
    }
    if(op=="lookup"){
        for(auto it=links.cbegin();it!=links.cend();++it)if(!key.isEmpty()&&it->value("key")==key){
            // Online episode length lets the extension ignore clips appended after the episode.
            const int order=episodeOrder(request["episode"].toString().simplified());
            const int runtime=order>0?journal->runtime("web/"+QString::number(-it.key())+"#1",order%10000):0;
            return {{"parts",1},{"id",it.key()},{"title",it->value("title")},{"category",it->value("category")},
                    {"episode",it->value("episode")},{"tracking",it->value("tracking").toBool(true)},{"runtime",runtime}};
        }
        auto title=request["title"].toString().simplified();
        if(!title.isEmpty()&&title.size()<=160){
            const auto key=workKey(Titles::names(title).value(0,title),true);
            const bool animation=Titles::animated(title);
            QSet<QString> matches;
            auto movie=workKey(key.mid(7),false);
            for(auto i=inferred.cbegin();i!=inferred.cend();++i){
                if(i.key()!=key&&!i.key().startsWith(movie))continue;
                if(i->second=="季集编号"||i->second=="单片")continue;
                matches.insert(i->first);
            }
            if(matches.size()==1)return {{"ok",true},{"suggested",*matches.cbegin()},{"basis","本地同名作品"}};
            if(matches.isEmpty()&&animation)return {{"ok",true},{"suggested","动画"},{"basis","动画别名"}};
        }
        return {{"ok",true}};
    }
    QString title=request["title"].toString().simplified(),url=request["url"].toString().trimmed(),category=request["category"].toString();
    if(request["op"]!="save"||!safePage(url)||title.isEmpty()||title.size()>160||!categories.contains(category))
        return {{"error","请检查网页地址、片名和分类"}};
    int id=request["id"].toInt();
    if(id&&!links.contains(id))return {{"error","入口已变更，请重新打开收藏窗口"}};
    for(auto it=links.cbegin();it!=links.cend();++it)if(it.key()!=id){
        if(it->value("url")==url||normalize(it->value("title").toString())==normalize(title)||(!key.isEmpty()&&it->value("key")==key))
            return {{"conflict",it.key()},{"error","已有此入口，请确认要更新的作品"}};
    }
    if(!id)id=qMin(-1,prefs.value("nextLink",-1).toInt());
    const bool tracking=request["tracking"].toBool(links.value(id).value("tracking").toBool(true));
    QJsonObject item{{"title",title},{"url",url},{"category",category},{"key",key},{"tracking",tracking},
                     {"episode",request["episode"].toString().simplified().left(40)},{"played",QDateTime::currentSecsSinceEpoch()}};
    auto prior=links.value(id);
    if(!prior.isEmpty()){
        if(!prior["parts"].toArray().isEmpty()&&episodeOrder(prior["episode"].toString())>episodeOrder(item["episode"].toString())){
            item["episode"]=prior["episode"];
        }
        if(!prior["parts"].toArray().isEmpty()&&(QUrl(prior["url"].toString()).authority()!=QUrl(url).authority()||prior["key"]!=key))
            return {{"error","来源已变化，请另存新作品"}};
        for(auto k:prior.keys())if(!item.contains(k))item[k]=prior[k];
    }
    auto encoded=vault(QJsonDocument(item).toJson(QJsonDocument::Compact));
    if(encoded.isEmpty())return {{"error","当前账户加密失败"}};
    prefs.setValue("webItems/"+QString::number(id),encoded);
    if(!links.contains(id))prefs.setValue("nextLink",id-1);
    prefs.sync();
    if(prefs.status()!=QSettings::NoError)return {{"error","保存失败，请检查配置目录"}};
    links[id]=item;render();refreshPictures();notify("已保存在线入口  ·  "+title);
    return {{"ok",true},{"id",id}};
}
void Library::addWebRows(){
    for(auto i=links.cbegin();i!=links.cend();++i){
        auto r=*i;auto kind=r["category"].toString();
        const bool filtered=(categories.contains(category)&&kind!=category)||QStringList{"重复文件","已看","想看"}.contains(category);
        auto site=QUrl(r["url"].toString()).host();
        auto key="web/"+QString::number(-i.key());
        auto label=r["episode"].toString();
        auto title=r["title"].toString();
        auto wk="work/"+pathKey(key)+"/";
        static const auto names=aliases();
        auto display=prefs.value(wk+"displayName").toString();
        if(display.isEmpty())display=prefs.value(wk+"zh",localizedName(title,names)).toString();
        const auto aliases=Titles::names(title);
        const bool matches=Titles::matches(title+" "+site+" "+display+" "+label,query,aliases+QStringList{title,display});
        QVariantList parts;
        auto sorted=r["parts"].toArray();
        for(auto v:sorted){
            auto f=v.toObject().toVariantMap();
            int order=episodeOrder(f["episode"].toString());
            f["sourceId"]=pathKey(f["url"].toString());f["order"]=order;f["watched"]=journal->webDone(i.key(),qMax(0,order),f["sourceId"].toString());
            parts<<f;
        }
        std::stable_sort(parts.begin(),parts.end(),[](const QVariant &a,const QVariant &b){
            int x=a.toMap()["order"].toInt(),y=b.toMap()["order"].toInt();
            if((x>0)!=(y>0))return x>0;
            return x==y?a.toMap()["part"].toInt()<b.toMap()["part"].toInt():x<y;
        });
        auto meta=prefs.value(wk+"verified").toMap();
        QVariantMap webRow{{"url",r["url"].toString()},{"countries",meta["countries"]},{"bilingualTitle",Titles::caption(display,meta["original"].toString())},{"parts",parts},{"claimed",r["claimed"].toInt()},{"recentUrl",r["recentUrl"].toString()},{"aliases",aliases},{"ident",i.key()},{"displayTitle",display.isEmpty()?title:display},{"title",title},{"seriesName",title},{"groupId",key},{"customEpisode",true},
            {"customTitle",true},{"web",true},{"watched",journal->webDone(i.key(),qMax(0,episodeOrder(label)))},{"ep",""},{"category",kind},{"favorite",true},{"played",r["played"].toInteger()},
            {"filename",label.isEmpty()?title:label},{"folder",site},{"size","在线"},{"sub",site+" "+label},{"quality",label}};
        webRow["homeTitle"]=webRow["displayTitle"];
        homeCatalogue<<webRow;
        if(!filtered&&matches)visible<<webRow;
    }
}
void Library::webPart(int id,QString url,QString action){
    if(draining||quitting||!links.contains(id))return;
    auto item=links.value(id);auto rows=item["parts"].toArray();
    const auto now=QDate::currentDate().toString(Qt::ISODate);
    for(int i=0;i<rows.size();++i){
        auto row=rows[i].toObject();
        if(row["url"]!=url||!safePage(url))continue;
        int order=episodeOrder(row["episode"].toString());
        if(action=="edit"){
            bool ok=false;
            auto label=QInputDialog::getText(nullptr,"修正分集","季集编号（如 S02E01），留空设为附加内容",QLineEdit::Normal,row["episode"].toString(),&ok).trimmed();
            if(!ok||item!=links.value(id)||(!label.isEmpty()&&episodeOrder(label)<=0))return;
            row["episode"]=label;row["manual"]=true;row["extra"]=label.isEmpty();
            rows[i]=row;item["parts"]=rows;if(storeWeb(id,item))render();return;
        }
        if(action=="open"){QDesktopServices::openUrl(QUrl(url,QUrl::StrictMode));return;}
        if(action=="copy"){QApplication::clipboard()->setText(url);return;}
        if(order<=0)return;
        if(action=="mark"){
            if(setting("skipHistory")){notify("已关闭观看记录");return;}
            journal->recordWeb(id,order/10000,order%10000,true,pathKey(url));render();return;
        }
        if(action=="undo"){
            const auto ep=QString("S%1E%2").arg(order/10000,2,10,QChar('0')).arg(order%10000,2,10,QChar('0'));
            if(!journal->setWatchDone(now,id,ep,false))notify("请在日历中选择实际观看日期撤销");
        }
        return;
    }
}
void Library::markWeb(int id,int season,int episode){
    if(!links.contains(id)||id>=0||quitting||draining)return;
    if(setting("skipHistory")){notify("已关闭观看记录");return;}
    if(episode<=0){
        int order=qMax(0,episodeOrder(links.value(id)["episode"].toString()));
        season=qMax(1,order/10000);episode=order%10000;
    }
    if(season<1||season>99||episode>9999)return;
    journal->recordWeb(id,season,episode);
    render();
}
void Library::linkAction(int id,QString op){
    if(id&&!links.contains(id))return;
    auto entry=links.value(id);auto url=cleanPage(entry["url"].toString());
    if(op=="folder"){QApplication::clipboard()->setText(url);notify("已复制观看地址");return;}
    if(op=="play"||op=="resume"){
        if(safePage(url)&&QDesktopServices::openUrl(QUrl(url,QUrl::StrictMode))){
            links[id]["played"]=QDateTime::currentSecsSinceEpoch();
            auto bytes=vault(QJsonDocument(links[id]).toJson(QJsonDocument::Compact));
            if(!bytes.isEmpty())prefs.setValue("webItems/"+QString::number(id),bytes);
            render();
        }else notify("浏览器未能打开该地址");
        return;
    }
    if(id){
        QMenu menu;
        auto edit=menu.addAction("编辑片名、分类与地址…");
        auto copy=menu.addAction("复制观看地址");
        auto remove=menu.addAction("移除在线入口");
        auto a=menu.exec(QCursor::pos());
        if(links.value(id)!=entry)return;
        if(a==copy){linkAction(id,"folder");return;}
        if(a==remove&&links.value(id)==entry){
            const auto stored=prefs.value("webItems/"+QString::number(id));
            if(!stored.isValid())return;
            offerUndo("已移除在线入口",[this,id,stored,entry]{
                if(links.contains(id))return false;
                for(const auto &other:std::as_const(links))
                    if(other["url"]==entry["url"]||(!entry["key"].toString().isEmpty()&&other["key"]==entry["key"]))return false;
                links.insert(id,entry);prefs.setValue("webItems/"+QString::number(id),stored);
                render();refreshPictures();return true;
            });
            links.remove(id);prefs.remove("webItems/"+QString::number(id));render();refreshPictures();return;
        }
        if(a!=edit)return;
    }
    QDialog box;box.setWindowTitle(id?"编辑在线入口":"添加在线入口");box.setMinimumWidth(470);QFormLayout form(&box);
    auto address=new QLineEdit(url);address->setPlaceholderText("粘贴 http 或 https 网页地址");
    auto title=new QLineEdit(entry["title"].toString());
    auto episode=new QLineEdit(entry["episode"].toString());
    auto cat=new QComboBox;cat->addItems(categories);
    cat->setPlaceholderText("选择分类");cat->setCurrentIndex(categories.indexOf(entry["category"].toString()));
    if(!id){
        connect(cat,&QComboBox::activated,cat,[cat]{cat->setProperty("manual",true);});
        connect(title,&QLineEdit::textEdited,cat,[this,cat](const QString &name){
            if(cat->property("manual").toBool())return;
            auto r=bookmark({{"op","lookup"},{"title",name}});
            cat->setCurrentIndex(categories.indexOf(r["suggested"].toString()));
        });
    }
    form.addRow("网页地址",address);form.addRow("作品名称",title);form.addRow("当前集（可选）",episode);form.addRow("分类",cat);
    auto tracking=new QCheckBox("自动更新已观看集数和观看入口",&box);
    tracking->setChecked(entry["tracking"].toBool(true));
    if(!entry["key"].toString().isEmpty())form.addRow(tracking);
    else tracking->hide();
    auto btn=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);form.addRow(btn);
    connect(btn,&QDialogButtonBox::accepted,&box,&QDialog::accept);connect(btn,&QDialogButtonBox::rejected,&box,&QDialog::reject);
    while(box.exec()){
        if(id&&entry!=links.value(id)){notify("入口已更新，请重新编辑");return;}
        QJsonObject data{{"op","save"},{"id",id},{"key",entry["key"]},{"category",cat->currentText()},{"url",address->text()},{"title",title->text()},{"episode",episode->text()}};
        if(!entry["key"].toString().isEmpty())data["tracking"]=tracking->isChecked();
        auto result=bookmark(data);
        if(result.contains("conflict")&&!id&&QMessageBox::question(nullptr,"更新观看入口","已收藏同名作品或相同地址，更新已有记录？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
            data["id"]=result["conflict"].toInt();data["key"]=links.value(data["id"].toInt())["key"];result=bookmark(data);
        }
        if(result["ok"].toBool())return;
        QMessageBox::warning(nullptr,"未保存",result["error"].toString());
    }
}
