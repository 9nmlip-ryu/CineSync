#pragma once
// Room synchronization over Mumble PluginDataTransmission (message type 26).
// The Mumble server only forwards these messages, so ordering of sessions,
// rate limiting and coalescing all happen on the clients.
#include <QObject>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <functional>

// Bridge between the Mumble client (Voice) and Room. Voice feeds the roster of
// the current channel and received plugin data; Room transmits through it.
class MumbleBus final: public QObject {
    Q_OBJECT
public:
    static QByteArray dataId(){return QByteArrayLiteral("cinesync/1");}
    bool unconfirmedMove=false;
    QString historyScope; // Local-only digest of server, self and channel. Never transmitted.
    int self()const{return me;}
    int channel()const{return room;}
    bool online()const{return me>=0;}
    QMap<int,QString> peers()const{return others;}
    QString name(int session)const{return session==me?myName:others.value(session);}
    QString label()const{return where;}
    void update(int self,int channel,const QString &selfName,const QMap<int,QString> &peers,const QString &label={});
    void deliver(int sender,const QByteArray &data);
    void transmit(const QList<int> &to,const QByteArray &data);
signals:
    void rosterChanged();
    void received(int sender,QByteArray data);
    void outgoing(QList<int> to,QByteArray data);
private:
    int me=-1,room=-1;
    QString myName,where;
    QMap<int,QString> others;
};

// Same algorithm as murmur's LeakyBucket (src/murmur/ServerUser.cpp), including
// the integer drain, so the client can predict what the server will accept.
class PluginLimiter {
public:
    PluginLimiter(int perSecond=4,int burst=15):rate(perSecond),capacity(burst){}
    bool ready(qint64 now,int reserve=0)const;
    bool take(qint64 now);
    qint64 level()const{return tokens;}
    void reset(){tokens=0;mark=-1;}
private:
    int rate,capacity;
    qint64 tokens=0,mark=-1;
};

struct PluginItem {
    QString key;
    int priority=5;
    QSet<int> to;
    QJsonObject body;
    qint64 queued=0;
    quint64 order=0;
};
// Outgoing queue: one entry per key (newer bodies replace older ones), sent as
// a single batch per plugin message. Entries carry "@" receivers when the batch
// goes to a wider set of sessions than the entry itself.
class PluginOutbox {
public:
    struct Batch {QList<int> to;QByteArray data;int items=0;};
    using Finalize=std::function<void(QJsonObject &,const PluginItem &,qint64)>;
    bool push(const QString &key,int priority,const QList<int> &to,const QJsonObject &body,qint64 now);
    Batch take(qint64 now,const QSet<int> &present,const Finalize &finalize={});
    bool isEmpty()const{return items.isEmpty();}
    int size()const{return int(items.size());}
    bool contains(const QString &key)const;
    void filterChat(const QList<int> &members,qint64 now,bool cancelEmoji=false){
        const QSet<int> allowed(members.cbegin(),members.cend());
        for(auto &item:items)if(item.body["t"]=="chat"){
            item.to&=allowed;
            if(item.body["cine"].toObject()["op"]=="emoji"&&(cancelEmoji||now-item.queued>1800))item.to.clear();
        }
        items.removeIf([](const PluginItem &item){return item.to.isEmpty();});
    }
    void clear(){items.clear();}
    void dropPlayback(){
        items.removeIf([](const PluginItem &i){
            return i.key=="hb"||i.key=="state"||i.key=="media"||i.key=="page"||i.key.startsWith("align_");
        });
    }
    static QList<QJsonObject> decode(const QByteArray &data,int self);
    static constexpr int maxItems=48;
private:
    QList<PluginItem> items;
    quint64 counter=0;
};
