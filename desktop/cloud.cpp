#include "room.h"
#include <QNetworkAccessManager>
#include <QJsonDocument>
#include <QUrlQuery>
#include <QWebSocketHandshakeOptions>
#include <QDateTime>
#include <QRegularExpression>

QString Room::origin(const QString &link){
    QUrl u(link.trimmed(),QUrl::StrictMode);
    if(!u.isValid()||u.host().isEmpty()||!u.userInfo().isEmpty()||u.hasQuery()||u.port()==0)return {};
    if(u.scheme()!="https"&&!(u.scheme()=="http"&&QStringList{"localhost","127.0.0.1","::1"}.contains(u.host())))return {};
    if(u.hasFragment()){
        static const QRegularExpression key("^[a-f0-9]{32}[.][a-f0-9]{32}$");
        if(u.path()!="/join"||!key.match(u.fragment(QUrl::FullyEncoded)).hasMatch())return {};
    }else if(u.path()!="/"&&!u.path().isEmpty())return {};
    u.setPath({});u.setFragment({});return QString::fromUtf8(u.toEncoded());
}
void Room::cloud(const QString &name,const QString &server,const QString &invite,const QString &code){
    if(connected())return;
    originUrl=origin(server);nickname=name.simplified().left(20);
    if(originUrl.isEmpty()||nickname.isEmpty()||code.contains('\r')||code.contains('\n'))
        return stop("请检查昵称和服务器地址");
    token=roomId();
    if(!invite.isEmpty()){
        if(origin(invite)!=originUrl||!invite.contains('#'))return stop("网页邀请不完整或与服务器不匹配");
        link=invite;dial();return;
    }
    link=originUrl;
    auto net=new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(originUrl+"/rooms")};
    req.setTransferTimeout(10000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("X-Member",token.toLatin1());
    if(!code.isEmpty())req.setRawHeader("X-Create-Code",code.toUtf8());
    auto reply=net->post(req,QByteArray());
    creating=reply;reply->setReadBufferSize(65536);
    connect(reply,&QObject::destroyed,net,&QObject::deleteLater);
    connect(reply,&QNetworkReply::finished,this,[this,reply]{
        if(creating!=reply)return;
        creating.clear();reply->deleteLater();
        auto result=QJsonDocument::fromJson(reply->read(8192)).object();
        auto url=result["link"].toString();
        if(reply->error()!=QNetworkReply::NoError||!url.startsWith(originUrl+"/join#")||origin(url)!=originUrl)
            return stop("建房失败，检查服务地址、网络和建房码 "+result["error"].toString().left(80));
        link=url;dial();
    });
    dialogMessage("正在创建网页房间…");
}
void Room::connectCloud(){
    auto id=link.section('#',1).section('.',0,0),secret=link.section('.',-1);
    QUrl url(originUrl+"/ws/"+id);url.setScheme(url.scheme()=="https"?"wss":"ws");
    QUrlQuery q;q.addQueryItem("pc","1");q.addQueryItem("chatV1","1");q.addQueryItem("n",nickname);
    q.addQueryItem("tz",QString::number(QDateTime::currentDateTime().offsetFromUtc()/60));
    url.setQuery(q);
    QWebSocketHandshakeOptions options;options.setSubprotocols({"cinesync",secret,token});
    auto w=new QWebSocket(QString(),QWebSocketProtocol::VersionLatest,this);ws=w;
    w->setMaxAllowedIncomingMessageSize(4200000);
    lastSeen=clock.elapsed();lastSeq=-1;snapshot={};welcomed=false;
    attachCloud(w);
    w->open(url,options);dialogMessage("正在加入网页房间…");
}
void Room::attachCloud(QWebSocket *w){
    connect(w,&QWebSocket::textMessageReceived,this,[this,w](const QString &data){
        if(w!=ws)return;
        lastSeen=clock.elapsed();
        fromCloud(QJsonDocument::fromJson(data.toUtf8()).object());
    });
    connect(w,&QWebSocket::disconnected,this,[this,w]{
        if(w!=ws)return;
        auto code=int(w->closeCode());
        if(code==4001||code==4003)stop("房间已结束或邀请无效");else lost();
    });
    connect(w,&QWebSocket::errorOccurred,this,[this,w](auto){if(ws==w)lost();});

}
void Room::toCloud(QJsonObject o){
    if(!ws||ws->state()!=QAbstractSocket::ConnectedState||ws->bytesToWrite()>2500000)return;
    auto t=o["t"].toString();
    if(t=="state"||t=="hb"){
        auto current=snapshot["page"].toObject()["id"].toString();
        if(t=="hb"&&!leading())o["t"]="presence";
        else if(leading()&&!browser&&current!="local")o={{"t","page"},{"local",true}};
        else {
            if(current.isEmpty()||(leading()&&browser&&page["id"]!=current))return;
            o["seq"]=snapshot["seq"];o["rev"]=snapshot["revision"];o["pageId"]=current;
            o["action"]=o["reason"].toString();
        }
        const double rate=o["rate"].toDouble(1.);
        o["rate"]=browser&&qIsFinite(rate)&&rate>=.25&&rate<=4.?rate:1.;
    }else if(t=="control")o["all"]=o["mode"]=="all";
    else if(t=="hold")o["rev"]=snapshot["revision"];
    else if(t=="page"){
        const auto next=o["page"].toObject();
        if(next["id"]=="local")o={{"t","page"},{"local",true}};
        else o["url"]=next["url"];
    }
    else if(t.startsWith("leader_"))o["t"]=t.mid(7);
    ws->sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}
void Room::fromCloud(QJsonObject o){
    auto t=o["t"].toString();
    if(t=="error")return stop(o["text"].toString().left(150));
    if(t=="welcome"&&!welcomed){
        chatService=o["chatV1"].toBool();
        uid=o["id"].toString();
        if(uid.isEmpty())return stop("服务器未返回身份");
        welcomed=true;write({{"t","profile"},{"src","PotPlayer"},{"offset",0},{"offset_on",false}});return;
    }
    if(!welcomed)return;
    if(t=="room"){
        auto previous=snapshot;snapshot=o;attempts=0;joinedBefore=true;
        QJsonArray roster;QJsonObject hold;
        for(auto v:o["members"].toArray()){
            auto m=v.toObject();m["uid"]=m["id"].toString();m["requesting"]=m["request"].toBool();
            if(!m["hold"].toString().isEmpty())hold[m["id"].toString()]=m["hold"].toString();
            roster<<m;
        }
        o["members"]=roster;o["hold"]=hold;o["control"]=o["all"].toBool()?"all":"leader";
        process(o);
        if(!online()||leading())return;
        auto p=o["page"].toObject();
        if(!p.isEmpty())onPage(p);
        if(!recoveringState&&previous["seq"]==o["seq"]&&previous["leader"]==o["leader"])return;
        auto st=o["state"].toObject();
        if(st.isEmpty())return;
        auto pos=st["pos"].toDouble();
        if(st["playing"].toBool())pos+=qMax(0.,o["at"].toDouble()-st["at"].toDouble())/1000.;
        process({{"t","hb"},{"from",leader},{"pos",pos},{"playing",st["playing"]}});return;
    }
    if(t=="state"||t=="hb"){
        if(o["rev"]!=snapshot["revision"]||o["seq"].toInteger()<snapshot["seq"].toInteger())return;
        snapshot["seq"]=o["seq"].toInteger();
        auto st=o["state"].toObject();o["playing"]=st["playing"];o["pos"]=st["pos"];
    }
    if(t=="presence"){
        if(o["from"].toString()==leader)return;
        o["t"]="hb";
    }
    process(o);
}
