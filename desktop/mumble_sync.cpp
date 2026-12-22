#include "mumble_sync.h"
#include "mumble_wire.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

void MumbleBus::update(int self,int channelId,const QString &selfName,const QMap<int,QString> &peers,const QString &label){
    if(self<0){channelId=-1;}
    const bool same=self==me&&channelId==room&&selfName==myName&&peers==others;
    where=label;
    if(same)return;
    me=self;room=channelId;myName=selfName;others=self<0?QMap<int,QString>():peers;
    emit rosterChanged();
}
void MumbleBus::deliver(int sender,const QByteArray &data){
    if(unconfirmedMove)return;
    if(me<0||sender==me||!others.contains(sender)||data.isEmpty()||data.size()>mumble::pluginDataMax)return;
    emit received(sender,data);
}
void MumbleBus::transmit(const QList<int> &to,const QByteArray &data){
    if(unconfirmedMove)return;
    QList<int> targets;
    for(int s:to)if(s!=me&&others.contains(s)&&!targets.contains(s))targets<<s;
    if(me<0||targets.isEmpty()||data.isEmpty()||data.size()>mumble::pluginDataMax)return;
    emit outgoing(targets,data);
}

bool PluginLimiter::ready(qint64 now,int reserve)const{
    qint64 level=tokens;
    if(mark>=0){
        const qint64 drain=(now-mark)*rate/1000;
        level=qMax<qint64>(0,level-qMax<qint64>(0,drain));
    }
    return level<capacity-reserve;
}
bool PluginLimiter::take(qint64 now){
    if(mark<0)mark=now;
    const qint64 drain=(now-mark)*rate/1000;
    if(drain>0)mark=now;
    tokens=tokens<drain?0:tokens-qMax<qint64>(0,drain);
    if(tokens>capacity-1)return false;
    ++tokens;
    return true;
}

static QByteArray compact(const QJsonObject &o){return QJsonDocument(o).toJson(QJsonDocument::Compact);}
static QJsonArray sessions(const QSet<int> &set){
    QList<int> list(set.begin(),set.end());
    std::sort(list.begin(),list.end());
    QJsonArray out;
    for(int s:list)out.append(s);
    return out;
}
bool PluginOutbox::contains(const QString &key)const{
    for(const auto &item:items)if(item.key==key)return true;
    return false;
}
bool PluginOutbox::push(const QString &key,int priority,const QList<int> &to,const QJsonObject &body,qint64 now){
    QSet<int> targets(to.begin(),to.end());
    if(targets.isEmpty())return true;
    // A single item uses the packet's receiver list and needs no JSON envelope.
    if(compact(body).size()>mumble::pluginDataMax)return false;
    for(auto &item:items){
        if(item.key!=key)continue;
        // Newest body wins; reset the queue time so a replaced pong reports its own wait.
        item.body=body;item.to=key=="room"?item.to|targets:targets;
        item.priority=qMin(item.priority,priority);item.queued=now;
        return true;
    }
    // Reserve slots for room/control updates. Never evict a chat already echoed locally.
    if(priority>=2&&items.size()>=maxItems-8)return false;
    if(items.size()>=maxItems)return false;
    items.append({key,priority,targets,body,now,++counter});
    return true;
}
PluginOutbox::Batch PluginOutbox::take(qint64 now,const QSet<int> &present,const Finalize &finalize){
    Batch batch;
    for(auto &item:items)item.to&=present;
    items.removeIf([](const PluginItem &item){return item.to.isEmpty();});
    if(items.isEmpty())return batch;
    std::stable_sort(items.begin(),items.end(),[](const PluginItem &a,const PluginItem &b){
        return a.priority!=b.priority?a.priority<b.priority:a.order<b.order;
    });
    QList<int> chosen;
    QList<QJsonObject> bodies;
    QSet<int> all;
    int budget=2;
    for(int i=0;i<items.size();++i){
        if(!chosen.isEmpty()&&(items[i].body["t"]=="chat"||bodies.first()["t"]=="chat")&&items[i].to!=all)continue;
        auto body=items[i].body;
        if(finalize)finalize(body,items[i],now);
        auto probe=body;probe["@"]=sessions(items[i].to);
        const int size=int(compact(probe).size())+1;
        if(budget+size>mumble::pluginDataMax){
            if(!chosen.isEmpty())break;
            // It fits on its own, even when the conservative batch estimate exceeds 1000.
            if(compact(body).size()>mumble::pluginDataMax)return batch;
            chosen<<i;bodies<<body;all=items[i].to;break;
        }
        budget+=size;chosen<<i;bodies<<body;all|=items[i].to;
    }
    if(chosen.isEmpty())return batch;
    QJsonArray out;
    for(int k=0;k<chosen.size();++k){
        auto body=bodies[k];
        if(items[chosen[k]].to!=all)body["@"]=sessions(items[chosen[k]].to);
        out.append(body);
    }
    batch.items=int(chosen.size());
    batch.data=out.size()==1?compact(out.first().toObject()):QJsonDocument(out).toJson(QJsonDocument::Compact);
    for(int s:all)batch.to<<s;
    std::sort(batch.to.begin(),batch.to.end());
    for(int k=int(chosen.size())-1;k>=0;--k)items.removeAt(chosen[k]);
    return batch;
}
QList<QJsonObject> PluginOutbox::decode(const QByteArray &data,int self){
    QList<QJsonObject> out;
    if(data.size()>mumble::pluginDataMax)return out;
    const auto doc=QJsonDocument::fromJson(data);
    QJsonArray list=doc.isArray()?doc.array():QJsonArray{doc.object()};
    if(!doc.isArray()&&!doc.isObject())return out;
    for(const auto &value:list){
        if(!value.isObject()||out.size()>=maxItems)continue;
        auto o=value.toObject();
        if(o.contains("@")){
            if(!o["@"].isArray()||!o["@"].toArray().contains(self))continue;
            o.remove("@");
        }
        if(o["t"].isString())out<<o;
    }
    return out;
}
