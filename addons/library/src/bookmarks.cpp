#include "titles.h"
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
    prefs.beginGroup("webItems");
    for(auto k:prefs.childKeys()){
        auto item=QJsonDocument::fromJson(vault(prefs.value(k).toByteArray(),true)).object();
        if(k.toInt()<0&&safePage(item["url"].toString()))links[k.toInt()]=item;
    }
    prefs.endGroup();
}
QJsonObject Library::bookmark(QJsonObject request){
    auto key=request["key"].toString();
    if(!key.isEmpty()&&!QRegularExpression("^[a-f0-9]{64}$").match(key).hasMatch())return {};
    const auto op=request["op"].toString();
    if(op=="track"||op=="tracking"){
        const int id=request["id"].toInt();
        auto item=links.value(id);
        if(id>=0||key.isEmpty()||item["key"]!=key)return {};
        if(op=="tracking"){
            if(!request["tracking"].isBool())return {};
            item["tracking"]=request["tracking"];
        }else{
            const auto url=request["url"].toString(),episode=request["episode"].toString().simplified();
            const QUrl before(item["url"].toString()),after(url);
            if(!item["tracking"].toBool(true)||!safePage(url)||before.scheme()!=after.scheme()||
               before.authority()!=after.authority()||episode.size()>36||episodeOrder(episode)<=0)return {};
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
        // The extension reports only that an episode was finished, never a position.
        const int id=request["id"].toInt();
        const auto item=links.value(id);
        const auto episode=request["episode"].toString().simplified();
        const int order=episodeOrder(episode);
        if(id>=0||key.isEmpty()||item["key"]!=key||!item["tracking"].toBool(true)||episode.size()>36||order<=0||setting("skipHistory"))return {};
        journal->recordWeb(id,order/10000,order%10000);
        return {{"ok",true}};
    }
    if(op=="lookup"){
        for(auto it=links.cbegin();it!=links.cend();++it)if(!key.isEmpty()&&it->value("key")==key){
            // Online episode length lets the extension ignore clips appended after the episode.
            const int order=episodeOrder(request["episode"].toString().simplified());
            const int runtime=order>0?journal->runtime("web/"+QString::number(-it.key())+"#1",order%10000):0;
            return {{"id",it.key()},{"title",it->value("title")},{"category",it->value("category")},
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
        if((categories.contains(category)&&kind!=category)||QStringList{"重复文件","已看","想看"}.contains(category))continue;
        auto site=QUrl(r["url"].toString()).host();
        auto key="web/"+QString::number(-i.key());
        auto label=r["episode"].toString();
        auto title=r["title"].toString();
        auto wk="work/"+pathKey(key)+"/";
        static const auto names=aliases();
        auto display=prefs.value(wk+"displayName").toString();
        if(display.isEmpty())display=prefs.value(wk+"zh",localizedName(title,names)).toString();
        const auto aliases=Titles::names(title);
        if(!Titles::matches(title+" "+site+" "+display+" "+label,query,aliases+QStringList{title,display}))continue;
        visible<<QVariantMap{{"aliases",aliases},{"ident",i.key()},{"displayTitle",display.isEmpty()?title:display},{"title",title},{"seriesName",title},{"groupId",key},{"customEpisode",true},
            {"customTitle",true},{"web",true},{"watched",journal->webDone(i.key(),qMax(0,episodeOrder(label)))},{"ep",""},{"category",kind},{"favorite",true},{"played",r["played"].toInteger()},
            {"filename",label.isEmpty()?title:label},{"folder",site},{"size","在线"},{"sub",site+" "+label},{"quality",label}};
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
    auto entry=links.value(id);auto url=entry["url"].toString();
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
