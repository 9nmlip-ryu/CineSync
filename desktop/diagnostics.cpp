#include "room.h"
#include "sync_health.h"

double Room::tolerance()const{
    const auto it=peerState.constFind(leader);
    return SyncHealth::tolerance(threshold,rtt,jitter,it==peerState.cend()?0:it->noise);
}

void Room::diagnostics(QVariantList &roster,QVariantMap &details)const{
    const qint64 now=clock.elapsed();
    auto peers=peerState;
    if(ready&&state.valid&&!pending.active&&!applying){
        auto &me=peers[uid];
        me.stamp=now;me.position=currentPosition()-adjust;me.playing=state.playing;me.lag=rtt;
        me.duration=state.duration;me.source=SyncHealth::source(local,leader,browser);
    }
    auto active=[&](const QString &id){
        return peers.contains(id)&&now-peers.value(id).stamp<(viaMumble?7500:4500);
    };
    auto projected=[&](const QString &id){
        const auto p=peers.value(id);
        return p.position+(id==uid||!p.playing?0.:(now-p.stamp)/1000.+SyncHealth::transit(p.lag,rtt,viaMumble));
    };
    int warnings=0;
    for(auto &v:roster){
        auto row=v.toMap();const auto id=row["uid"].toString();
        const auto member=peers.value(id),control=peers.value(leader);
        const bool available=active(id),both=available&&active(leader);
        QString status=available?"等待主控":"等待片源或心跳",warning;
        if(available){
            row["ready"]=true;row["playing"]=member.playing;row["delay"]=qRound(1000*member.lag);
            if(id==leader)status="主控基准";
            else if(both){
                warning=SyncHealth::compare(control.source,member.source,control.duration,member.duration);
                if(!warning.isEmpty())++warnings;
                if(member.playing!=control.playing)status="播放状态不同";
                else if(waiting||calibrating)status="等待稳定";
                else{
                    const auto delta=qRound64(1000*(projected(id)-projected(leader)));
                    row["skewMs"]=delta;
                    status=delta==0?"已对齐":QString("%1 %2 ms").arg(delta>0?"领先":"落后").arg(qAbs(delta));
                }
            }
        }
        row["syncText"]=status;row["sourceWarning"]=warning;
        row["sourceInfo"]=!both||id==leader?QString():!warning.isEmpty()?warning:
            control.source.contains("tag")&&member.source.contains("tag")?QString("文件指纹一致"):
            control.duration>0&&member.duration>0?QString("时长接近，版本待核对"):QString("片源信息不足");
        v=row;
    }
    details["sourceWarnings"]=warnings;
    details["thresholdMs"]=qRound(1000*tolerance());
    details["baseMs"]=qRound(1000*threshold);
}
