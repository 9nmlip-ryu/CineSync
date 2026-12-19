#include "room.h"
#include <QDateTime>
#include <QUrlQuery>
#include <QRegularExpression>

static bool allowedPage(const QJsonObject &p){
    if(p["id"]=="local")return p["url"].isString()&&p["url"].toString().isEmpty();
    QUrl u(p["url"].toString(),QUrl::StrictMode);
    auto host=u.host();
    if(u.scheme()!="https"||!u.userInfo().isEmpty()||u.port(443)!=443||u.toEncoded().size()>2048)return false;
    if(host=="www.youtube.com"||host=="youtube.com"||host=="m.youtube.com")
        return u.path()=="/watch"&&QRegularExpression("^[a-zA-Z0-9_-]{11}$").match(QUrlQuery(u).queryItemValue("v")).hasMatch();
    return host=="www.bilibili.com"&&QRegularExpression("^/(video/(BV[a-zA-Z0-9]+|av[0-9]+)|bangumi/play/(ep|ss)[0-9]+)/?$").match(u.path()).hasMatch();
}
void Room::webPage(QString id,QString url){
    if(!online()||!browser||id.size()>256||id.isEmpty())return;
    QJsonObject next{{"id",id},{"url",url}};
    if(!allowedPage(next))return;
    if(!leading()){
        if(!page["url"].toString().isEmpty()&&page["id"]!=id)emit navigate(page["url"].toString());
        return;
    }
    if(page["id"]==id)return;
    page=next;stopLoopback(this);alignFile.clear();runId.clear();offset(0);webHold({});
    write({{"t","page"},{"page",page}});
}
void Room::onPage(QJsonObject next){
    if(!allowedPage(next)||next["id"]==page["id"])return;
    page=next;
    if(browser){
        stopLoopback(this);alignFile.clear();runId.clear();rememberedOffset=adjust=0;
        remote={};pending={};state={};ready=false;
        if(page["id"]!="local")emit navigate(page["url"].toString());
        emit timeChanged();
    }
}
void Room::webHold(QString reason){
    if(!bufferWait)reason.clear();
    if(!online()||holdReason==reason)return;
    holdReason=reason;write({{"t","hold"},{"reason",reason}});
}
void Room::scheduleAt(double utc,double start){
    if(online()&&(leading()||!locked))
        write({{"t","schedule"},{"utc",utc>0?QJsonValue(utc):QJsonValue(QJsonValue::Null)},{"start",qMax(0.,start-adjust)}});
}
void Room::calibrate(QString action){
    if(!online())return;
    if(action=="ready"&&calibrating&&state.valid)write({{"t","calib_ready"},{"pos",state.position}});
    if(leading()&&(action=="start"||action=="cancel"))write({{"t","calib_"+action}});
}
void Room::roomFlags(const QJsonObject &o){
    schedule=o["schedule"].toObject();
    if(schedule.isEmpty())scheduled=0;
    armSchedule();
    bool wait=bufferWait&&(!o["hold"].toObject().isEmpty()||o["waiting"].toBool());
    if(wait!=waiting){
        waiting=wait;
        if(waiting){
            resume=state.playing;
            if(ready&&holdReason.isEmpty())enqueue(false,currentPosition(),false,PotIntent::Toggle);
            notice="正在等待成员缓冲或广告结束";
        }else{
            if(resume&&leading()&&ready){enqueue(true,state.position,false,PotIntent::Toggle);push(state.position,true,"play");}
            notice="已恢复同步";resume=false;
        }
    }
    bool active=o["calib"].isObject();
    if(calibrating||active){
        for(auto entry:o["members"].toArray()){
            auto m=entry.toObject();
            if(m["uid"]==uid&&m["offset_on"].toBool()&&qAbs(m["offset"].toDouble())<=86400)rememberedOffset=adjust=m["offset"].toDouble();
        }
        if(active&&!calibrating&&ready)enqueue(false,currentPosition(),false,PotIntent::Toggle);
        if(active)notice="分别拖到同一画面，点击「确认画面」";
        else notice="手动对齐已结束";
        calibrating=active;
    }
}
void Room::armSchedule(){
    scheduledWake.stop();
    const auto utc=schedule["utc"].toDouble();
    if(utc>0&&utc!=scheduled){
        const double wait=(utc-referenceOffset())*1000-QDateTime::currentMSecsSinceEpoch();
        scheduledWake.start(qCeil(qBound(0.,wait,3600000.)));
    }
}
void Room::syncTick(){
    double utc=schedule["utc"].toDouble();
    if(!online()||!ready||waiting||calibrating||!utc||scheduled==utc)return;
    double late=QDateTime::currentMSecsSinceEpoch()/1000.+referenceOffset()-utc;
    if(late<0){if(!scheduledWake.isActive())armSchedule();return;}
    scheduled=utc;
    if(late<10){
        double start=qBound(0.,schedule["start"].toDouble()+adjust+late,1e7);
        // A late wakeup alone must not turn an already cued resume into
        // a keyframe seek. A different start point still needs positioning.
        const bool cued=state.valid&&!state.playing&&!pending.active&&late<.60&&
                        qAbs(state.position-(schedule["start"].toDouble()+adjust))<=.04;
        enqueue(true,start,false,cued?PotIntent::Toggle:PotIntent::Position);
        if(leading())push(start,true,"schedule");
        dialogMessage("已按计划播放");
    }
    if(leading())scheduleAt(0,0);
}
void Room::sendPicture(const QString &jpeg){
    if(online()&&jpeg.size()<=2100000)write({{"t","chat"},{"text",""},{"img",jpeg},{"mime","image/jpeg"}});
}
void Room::sendResource(QString data){
    if(online()&&data.size()<=1400000)write({{"t","resource"},{"data",data}});
}
void Room::demo(int guests){
    if(connected())return;
    host("我","127.0.0.1",0);
    if(!connected())return;
    auto c=std::make_shared<QMetaObject::Connection>();
    *c=connect(this,&Room::changed,this,[this,c,guests]{
        if(!online()&&connected())return;
        disconnect(*c);
        if(!online())return;
        chooseSeat("C3");
        setLocked(false);
        useSimulator({true,true,4355,10143,70});
        opened(beginOpen(),{{"title","星际穿越"}},1,false);
        const QStringList names{"小夏","小林","阿哲","小雨","阿澈","小溪","小鱼"};
        for(int i=0;i<qBound(1,guests,7);++i){
            auto bot=new Room(this);companions<<bot;
            connect(bot,&Room::changed,bot,[bot,i]{
                if(!bot->online()||bot->property("readyDemo").toBool())return;
                bot->setProperty("readyDemo",true);
                if(!i)bot->chooseSeat("C4");
                bot->useSimulator({true,true,4355,10143,70});
                bot->opened(bot->beginOpen(),{{"title","星际穿越"}},1,false);
                if(!i)QTimer::singleShot(380,bot,[bot]{bot->sendChat("这段配乐好好听");});
            });
            bot->join(names[i],invitation());
        }
    });
}
