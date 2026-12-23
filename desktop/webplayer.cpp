#include "version.h"
#include "webplayer.h"
#include <QJsonDocument>
#include <QRegularExpression>
#include <QWebSocketCorsAuthenticator>
#include <cmath>

WebPlayer::WebPlayer(Room &r):room(r){
    frameDeadline.setSingleShot(true);
    connect(&frameDeadline,&QTimer::timeout,this,[this]{
        if(!frame.isEmpty()){frame.clear();room.webHold({});}
    });
    connect(&server,&QWebSocketServer::originAuthenticationRequired,this,[](QWebSocketCorsAuthenticator *auth){
        static const QRegularExpression safe("^chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc$");
        auth->setAllowed(safe.match(auth->origin()).hasMatch());
    });
    connect(&server,&QWebSocketServer::newConnection,this,&WebPlayer::accept);
    connect(&room,&Room::changed,this,&WebPlayer::sync);
    connect(&room,&Room::webVolume,this,[this](int percent){
        if(!frame.isEmpty())send({{"t","cmd"},{"tab",frame},{"op","localVolume"},{"value",percent}});
    });
    connect(&room,&Room::navigate,this,[this](const QString &url){
        if(!bound.isEmpty())send({{"t","cmd"},{"op","navigate"},{"tab",bound},{"value",url}});
    });
    // Soft commands let the extension catch up by playback speed instead of seeking.
    connect(&room,&Room::webCommand,this,[this](double pos,bool playing,bool soft){
        if(!frame.isEmpty())send({{"t","cmd"},{"tab",frame},{"op","sync"},
            {"value",QJsonObject{{"pos",pos},{"playing",playing},{"rate",room.browserRate()},{"force",!soft}}}});
    });
}
WebPlayer::~WebPlayer(){
    if(peer){peer->disconnect(this);peer->close();}
    server.close();
}
void WebPlayer::enable(bool on){
    if(on){listen(52521);return;}
    release();server.close();if(peer)peer->close();
    note="浏览器连接已关闭";emit changed();
}
void WebPlayer::selectBrowser(bool on){
    // Keep the local bridge available when the user chooses a local player.
    if(!on){
        if(!frame.isEmpty())send({{"t","cmd"},{"tab",frame},{"op","pause"}});
        release();
        return;
    }
    enable(true);
    if(!bound.isEmpty())return;
    waitingForTab=enabled();
    waitingGeneration=room.mediaGeneration();
    if(waitingForTab)note="请在视频页点击「绑定本页」";
    emit changed();
}
void WebPlayer::listen(quint16 port){
    if(server.isListening())return;
    note=server.listen(QHostAddress::LocalHost,port)?"请用扩展绑定当前视频标签页":"无法监听扩展端口，请退出其他版本的 CineSync";
    emit changed();
}
void WebPlayer::send(const QJsonObject &msg){
    if(peer&&peer->bytesToWrite()<128*1024)peer->sendTextMessage(QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}
void WebPlayer::accept(){
    while(auto *s=server.nextPendingConnection()){
        if(peer||!s->peerAddress().isLoopback()){s->close();s->deleteLater();continue;}
        lostSelection=false;
        peer=s;s->setParent(this);s->setMaxAllowedIncomingMessageSize(128*1024);
        connect(s,&QWebSocket::textMessageReceived,this,[this,s](const QString &str){receive(s,str);});
        connect(s,&QWebSocket::disconnected,this,[this,s]{
            if(peer==s){
                // Release stale binding data, but distinguish losing a selected tab
                // from an idle extension disconnecting or an intentional unbind.
                const bool interrupted=selected()&&enabled()&&room.online();
                peer.clear();browserVersion.clear();browserName.clear();release();
                lostSelection=interrupted;
                waitingGeneration=room.mediaGeneration();
                note="扩展已断开";emit changed();
            }
            s->deleteLater();
        });
        note="扩展已连接，请在视频页点击绑定";emit changed();
    }
}
void WebPlayer::release(){
    lostSelection=false;
    frameDeadline.stop();
    if(!frame.isEmpty())room.webHold({});
    waitingForTab=false;pendingTab.clear();bound.clear();frame.clear();
    if(room.webActive())room.useWeb(false);
    send({{"t","bound"},{"tab",QJsonValue::Null}});
    note="扩展未绑定";emit changed();
}
void WebPlayer::bindTab(QString tab){
    waitingForTab=false;pendingTab.clear();
    if(!bound.isEmpty())release();
    room.useWeb(true);bound=tab;frame.clear();
    send({{"t","bound"},{"tab",bound}});
    note="已绑定网页";emit changed();
}
void WebPlayer::sync(){
    if(lostSelection&&(!room.online()||waitingGeneration!=room.mediaGeneration())){
        lostSelection=false;emit changed();
    }
    if(!pendingTab.isEmpty()){
        if(room.online()){bindTab(pendingTab);return;}
        if(!room.connected()){pendingTab.clear();note=room.info()["status"].toString();emit changed();}
    }
    if(waitingForTab&&room.mediaGeneration()!=waitingGeneration){
        waitingForTab=false;emit changed();
    }
    if(!bound.isEmpty()&&(!room.online()||!room.webActive())){
        if(room.online()&&!frame.isEmpty())send({{"t","cmd"},{"tab",frame},{"op","pause"}});
        release();
    }
}
void WebPlayer::receive(QWebSocket *s,const QString &data){
    if(s!=peer||!enabled())return;
    auto msg=QJsonDocument::fromJson(data.toUtf8()).object();
    auto t=msg["t"].toString(),tab=msg["tab"].toString();
    auto rid=msg["rid"];
    if(t=="status_req"||t=="ext_hello"){
        if(t=="ext_hello"&&QRegularExpression(R"(^\d{1,5}(\.\d{1,5}){2}$)").match(msg["version"].toString()).hasMatch()){
            // Identify the current connection for display only. Never persist the user agent.
            const auto agent=s->request().rawHeader("User-Agent");
            browserName=agent.contains("Edg/")?"Edge":
                agent.contains("Chrome/")&&!agent.contains("OPR/")&&!agent.contains("Vivaldi/")?"Chrome":"";
            browserVersion=msg["version"].toString();emit changed();
        }
        const auto status=room.info();
        send({{"t","status"},{"rid",rid},{"memberCount",int(status["members"].toList().size())},
              {"roomLabel",room.online()?(room.overMumble()?"频道观影":status["cloud"].toBool()?"网页房间":"同步观影"):""},{"ok",true},{"version",CINESYNC_VERSION},{"connected",room.online()},
              {"nickname",status["nickname"].toString()},{"error",!room.connected()?status["status"].toString():QString()},
              {"source",room.webActive()?"browser":"potplayer"},{"cloud",room.info()["cloud"].toBool()},{"room_link",room.invitation()},
              {"localRoom",room.manualWebPage()},{"bound_tab",bound.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(bound)}});
    }else if(t=="leave_cloud"&&room.info()["cloud"].toBool()){
        room.leave();send({{"t","leave_cloud_result"},{"rid",rid},{"ok",true}});
    }else if(t=="unbind"){
        release();send({{"t","unbind_result"},{"rid",rid},{"ok",true}});
    }else if(t=="bind"){
        auto reject=[&](QString why){send({{"t","bind_result"},{"rid",rid},{"ok",false},{"text",why}});};
        bool create=msg["create"].toBool();
        auto link=msg["link"].toString().trimmed();
        if(!QRegularExpression("^[0-9]{1,12}$").match(tab).hasMatch()||link.size()>2800||!pendingTab.isEmpty())
            return reject("标签页无效或正在连接中");
        if(room.connected()){
            if(!room.online()||create||(!link.isEmpty()&&link!=room.invitation()))return reject("请先退出当前桌面房间");
            bindTab(tab);
        }else{
            if(!enterRoom||create!=link.isEmpty())return reject("请先创建或加入房间");
            auto why=enterRoom(msg["name"].toString().simplified().left(20),link,create);
            if(!why.isEmpty()||!room.connected())return reject(why.isEmpty()?"连接失败":why);
            pendingTab=tab;sync();
        }
        send({{"t","bind_result"},{"rid",rid},{"ok",true}});
    }else if(!bound.isEmpty()&&room.webActive()&&tab.section(':',0,0)==bound){
        if(t=="audio"&&tab==frame&&msg["sr"].toInt()==8000&&msg["pcm"].toString().size()<=5000){
            if(!room.findChild<QObject*>("speakerLoopback"))feedAudio(&room,QByteArray::fromBase64(msg["pcm"].toString().toLatin1()),msg["pos"].toDouble());
            return;
        }
        if(t=="page"&&tab==bound+":0"){
            // Display the top-level watch title locally. Never forward it as room data.
            QString title=msg["title"].toString().left(160).simplified();
            static const QRegularExpression site(R"(\s*(?:[_\-|｜]\s*(?:哔哩哔哩(?:_bilibili)?|bilibili|YouTube))$)",QRegularExpression::CaseInsensitiveOption);
            title.remove(site);
            if(title.isEmpty()||title.contains("://")||title==bound)title="已绑定网页";
            if(note!=title){note=title;emit changed();}
            room.webPage(msg["pageId"].toString(),msg["url"].toString());return;
        }
        if(t=="gone"&&frame==tab){frameDeadline.stop();frame.clear();room.webHold({});return;}
        if(t=="state"&&frame.isEmpty())frame=tab;
        if(t=="state"&&frame==tab){
            frameDeadline.start(7500);
            room.webHold(msg["ad"].toBool()?"ad":msg["buffering"].toBool()&&msg["playing"].toBool(true)?"buffering":"");
        }
        if(t!="state"||msg["ad"].toBool()||msg["buffering"].toBool()||msg["seeking"].toBool())return;
        auto pos=msg["pos"].toDouble(-1),dur=msg["dur"].toDouble(-1);
        if(!(pos>=0&&pos<1e7&&dur>0&&dur<1e7)||!msg["playing"].isBool())return;
        if(!frame.isEmpty()&&frame!=tab&&!msg["user"].toBool())return;
        if(frame!=tab)room.webHold({});
        frame=tab;frameDeadline.start(7500);
        const int level=msg["localVolume"].toInt(-1);
        Transport sample{true,msg["playing"].toBool(),pos,dur,level>=0&&level<=100?level:-1};
        const auto rate=msg["rate"].toDouble();
        if(rate>=.1&&rate<=16)sample.rate=rate;
        room.webState(sample);
    }
}
