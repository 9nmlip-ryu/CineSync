#pragma once
#include <functional>
#include "pot_sync.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QTcpServer>
#include <QWebSocket>
#include <QNetworkReply>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QTimer>
#include <QPointer>
#include <QFutureWatcher>
#include <QSet>
#include <QProcess>
#include <atomic>
#include <memory>
#include "mumble_sync.h"

class Room;
void feedAudio(Room* room,QByteArray pcm,double start);
void stopLoopback(Room* room);
bool startLoopback(Room* room);
QString roomId();
QByteArray roomProof(const QString &key,const QString &nonce);
bool validWork(const QJsonObject &work);
QString mediaData(const QString &id,const QVariantMap &record);
bool validMovie(const QJsonObject &movie);
QJsonObject movieHint(const QVariantMap &entry);
struct Peer {
    QString uid,token;
    QJsonObject profile;
    qint64 seen=0,window=0;
    int probes=0,count=0;
    bool ready=false;
};
class RoomHost final: public QObject {
    Q_OBJECT
public:
    RoomHost();
    bool listening() const {return server.isListening();}
    ~RoomHost() override;
    QString listen(const QHostAddress &address,quint16 port,const QString &uid,const QString &token,const QHostAddress &backup={});
    QString remoteAddress()const;
    void stop();
    // Mumble mode: the room authority runs inside the leader's client and its
    // peers are Mumble sessions. Output goes through deliver() instead of TCP.
    static QString sessionId(int session);
    void lead(const QString &uid,qint64 term);
    void restore(const QJsonObject &room,const QSet<int> &present);
    void receive(int session,QJsonObject o);
    void forget(int session);
    void announce(int extra=-1);
    bool authority() const {return virtualMode;}
    QString leaderId() const {return leader;}
    qint64 epoch() const {return term;}
signals:
    void deliver(QList<int> sessions,QJsonObject o);
private:
    QTcpServer server,alternate;
    QMap<QObject*,Peer> peers;
    QHash<int,QObject*> endpoints;
    QElapsedTimer clock;
    QTimer reap;
    QString key,host,secret,leader,mode,media;
    QJsonObject schedule,holds,calibration,page;
    bool calibrating=false,virtualMode=false;
    qint64 seq=0,term=0;
    void accept(QTcpServer &listener);
    void packet(QObject *s,QJsonObject o);
    void drop(QObject *s);
    void publish(int only=-1);
    void send(QObject *link,const QJsonObject &o);
    void close(QObject *link,bool now=false);
    QObject *endpoint(int session);
    void sendAll(const QJsonObject &o,QObject *except=nullptr);
};

struct Transport {
    bool valid=false,playing=false;
    double position=0,duration=0;
    int localVolume=-1;
    // Monotonic time of the position read (QElapsedTimer reference ms), 0 if unknown.
    qint64 sampled=0;
    bool located=false,skipped=false;
    double beforeSeek=0;
    int correction=0;
    double rate=1;
};
struct PotTarget {
    quintptr window=0;
    QString path;
};
QString playerTitle(quintptr window);
#ifdef Q_OS_WIN
struct PotHint {
    bool poll=false;
    double position=-1;
    qint64 at=0;
    operator bool() const{return poll;}
};
PotHint potControlHint(quintptr window,PotReading last,qint64 now,bool readPosition=true);
#endif
QList<PotTarget> openPlayers();
PotTarget selectPlayer(const QList<PotTarget> &players,quintptr previous);
QList<PotTarget> followable(QList<PotTarget> players,const std::function<struct Transport(const PotTarget&)> &read);
double filteredPosition(double expected,double actual);
struct AudioTrack { QString description; bool primary=false; };
QList<AudioTrack> parseTracks(const QString &text);
QList<AudioTrack> probeTracks(QString path);
struct Command {
    bool active=false,playing=false;
    double position=0;
    int localVolume=-1; // Only populated at the final handoff to the local player.
    // Drift correction that a browser video may apply by playback speed.
    bool soft=false;
    // Monotonic time (QElapsedTimer reference ms) at which position was computed.
    qint64 issued=0;
    PotIntent intent=PotIntent::Position;
    PotReading observation{};
    double tolerance=.30;
    double rate=1;
};
using Epoch=std::shared_ptr<std::atomic_uint64_t>;
Transport exchangePlayer(const PotTarget &target,Command cmd,const Epoch &epoch,quint64 generation);

class Room final: public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
    Q_PROPERTY(QVariantMap timeline READ timeline NOTIFY timeChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY chatChanged)
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    Q_PROPERTY(QStringList addresses READ addresses CONSTANT)
public:
    explicit Room(QObject *parent=nullptr);
    ~Room() override;
    QVariantMap info() const;
    QVariantMap timeline() const;
    QVariantList messages() const { return chat; }
    QVariantList candidates() const { return matches; }
    QStringList addresses() const;
    bool validBinding(QString address)const;
    Q_INVOKABLE QString hostingAddress(int mode) const;
    QString invitation() const { return link; }
    bool online() const { return !members.isEmpty(); }
    bool leading() const { return online() && leader==uid; }
    bool connected() const { return !link.isEmpty(); }
    QString myId() const { return uid; }
    Q_INVOKABLE void host(const QString &name,const QString &address,int port);
    Q_INVOKABLE void join(const QString &name,const QString &url);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void copyInvite();
    Q_INVOKABLE void sendChat(const QString &text);
    bool saveChat=true;
    void expireChat(qint64 t){chat.removeIf([=](auto v){auto ms=v.toMap()["sentAt"].toLongLong();return ms>0&&ms<t;});emit chatChanged();}
    void clearChatMemory(){chat.clear();emit chatChanged();}
    void setChatRoot(QString root){chatRoot=root;}
    Q_INVOKABLE bool sendLine(QString text,QString reference={},QString quote={},bool overlay=true);
    QString currentChatFile()const{return online()?chatFile:QString();}
    void forgetChatLine(QString id){chat.removeIf([&](auto v){return v.toMap()["lineId"]==id;});emit chatChanged();}
    Q_INVOKABLE bool react(QString line,QString mark,bool add);
    Q_INVOKABLE bool interact(QString mark);
    Q_INVOKABLE void cancelEmoji(){outbox.filterChat(roomSessions(),clock.elapsed(),true);}
    Q_INVOKABLE QVariantList searchMessages(QString query) const;
    Q_INVOKABLE QVariantList chatArchives() const;
    Q_INVOKABLE QVariantList searchArchive(QString id,QString query) const;
    Q_PROPERTY(bool interactionReady READ interactionReady NOTIFY changed)
    Q_INVOKABLE int messageBudget(QString text,QString reference,QString quote,bool overlay)const;
    bool interactionReady()const{return online()&&!browser&&chatCapable;}
    Q_INVOKABLE void chooseSeat(const QString &seat);
    Q_INVOKABLE void give(const QString &id);
    Q_INVOKABLE void requestLead(bool on);
    Q_INVOKABLE void setLocked(bool on);
    Q_INVOKABLE void offset(double seconds);
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void setLocalVolume(int percent);
    Q_INVOKABLE void choose(int id);
    void catalogue(const QVariantList &rows,bool automatic);
    quint64 beginOpen(quintptr keep=0);
    void opened(quint64 ticket,const QVariantMap &record,quintptr window,bool announce);
    void failed(quint64 ticket,const QString &why);
    bool adopt(Room &candidate);
    void useSimulator(const Transport &snapshot);
    static QString origin(const QString &link);
    void cloud(const QString &name,const QString &origin,const QString &invite={},const QString &code={});
    // Third transport: room messages ride on Mumble PluginDataTransmission in the current channel.
    void useMumble(MumbleBus *source);
    Q_INVOKABLE void mumble(const QString &name);
    double browserRate() const {return remote.active?remote.rate:model.rate;}
    bool overMumble() const {return viaMumble;}
    int authoritySession() const {return authority;}
    void useWeb(bool on);
    void webPage(QString id,QString url);
    void webHold(QString why);
    Q_INVOKABLE void scheduleAt(double utc,double start);
    Q_INVOKABLE void calibrate(QString action);
    Q_INVOKABLE void align();
    void setAlignmentSource(QString file,int track);
    double referenceOffset()const{return clockSynced?deltaUtc:(networkAt>=0&&clock.elapsed()-networkAt<3600000?networkOffset:0.);}
    void updateNetworkClock(qint64 ms){networkAt=clock.elapsed();networkOffset=ms/1000.;emit changed();}
    bool discoverPlayers=false,loopbackEnabled=false,autoFile=true;
    void configureAudio(bool loopback,bool file);
    PotTarget activePlayer()const{return ready&&!browser&&!simulated?target:PotTarget{};}
    QString localPath()const{return target.path;}
    Epoch openEpoch()const{return epoch;}
    // The player whose film just stopped or changed. Its window may stay in the page meanwhile.
    // Not when the player has to be picked by hand: the page offers that in its place.
    quintptr lostPlayer()const{return awaitsPlayer()?heldPlayer:0;}
    bool awaitsPlayer()const{return discoverPlayers&&!ready&&!browser&&!simulated&&!choosing;}
    // Dropped out of a room, on the way back in.
    bool rejoining()const{return joinedBefore&&connected()&&!online();}
    bool changingMedia()const{return opening;}
    // Asked when the film of the room becomes known, before this computer looks for it or
    // takes a player over. While it says true nothing here changes. release() goes on.
    std::function<bool()> askFirst;
    bool onHold()const{return held;}
    void hold(){held=true;}
    void release();
    // Whether a file on this computer is the film the room shows, as far as names can tell.
    bool sameFilm(const QString &path)const;
    quint64 mediaGeneration()const{return epoch->load();}
    bool correct=true,bufferWait=true;
    void setThreshold(double value){threshold=qBound(.05,value,3.);}
    void sendPicture(const QString &jpeg);
    void sendResource(QString data);
    void demo(int guests=1);
    Q_INVOKABLE void deny(const QString &id);
    Q_INVOKABLE void nudge(double step);
    Q_INVOKABLE void enableOffset(bool enabled);
    Q_INVOKABLE void syncClock(){lastPing=-5000;}
    Q_INVOKABLE void resync(bool publish);
    Q_INVOKABLE QString inviteUrl()const{return link;}
    Q_INVOKABLE QString interfaceAddress(bool tailscale)const;
    void webState(Transport st);
    bool webActive()const{return browser;}
    bool manualWebPage()const{return page["id"]=="local";}
    QString historySource() const {
        return !online()||simulated||!ready?QString():browser?page["url"].toString():target.path;
    }
    double activeOffset()const{return adjust;}
    QString unsupportedOverMumble(const QJsonObject &o) const;
signals:
    void closingMedia();
    void speakerFrame(QByteArray pcm);
    void event(QString message);
    void navigate(QString url);
    void resource(QString who,QString data);
    void webCommand(double position,bool playing,bool soft);
    void webVolume(int percent);
    void changed();
    void timeChanged();
    void chatChanged();
    void liveLine(QVariantMap row);
    void playbackMessage(QString text,QString name,bool emoji,QString actor,bool mine);
    void videoEffect(QString text,QString name,bool emoji);
    void openLocal(int id,bool automatic);
    void receivedState();
private:
    friend struct ChatChecks;
    friend struct VoiceChecks;
    bool joinedBefore=false;
    int attemptLimit()const{return joinedBefore?12:4;}
    void startArchive();
    QString chatRoot,chatFile;
    bool chatCapable=false,chatService=false;
    QStringList recentEffects;
    QHash<QString,qint64> nextEmoji;
    QJsonObject chatPacket(const QString &text,QJsonObject meta,bool overlay)const;
    bool sendEvent(QString text,QJsonObject extras,bool overlay=true);
    void chatReceived(const QJsonObject &packet);
    QList<Room*> companions;
    double rememberedOffset=0,jitter=0;
    int reconnects=0;
    bool clockSynced=false;
    // Recent (round trip, clock offset) pairs; the offset of the fastest one is used.
    QList<std::pair<double,double>> clockSamples;
    struct PeerState {
        qint64 stamp=0;double position=0,lag=0;bool playing=false;
        double duration=0,noise=0;
        QJsonObject source;
    };
    void diagnostics(QVariantList &roster,QVariantMap &details)const;
    double tolerance()const;
    int deviations=0,direction=0;
    qint64 healthUpdate=-1000;
    QHash<QString,PeerState> peerState;
    std::unique_ptr<RoomHost> relay=std::make_unique<RoomHost>();
    QPointer<QWebSocket> ws;
    QPointer<QNetworkReply> creating;
    QString originUrl,runId,alignFile,holdReason;
    int attempts=0,alignTrack=-1;
    QJsonObject snapshot,schedule,page;
    bool calibrating=false,waiting=false,resume=false;
    int comparing=0;                    // audio comparisons under way, only for display
    double scheduled=0,deltaUtc=0,threshold=.3;
    qint64 networkAt=-1;
    double networkOffset=0;
    qint64 lastAlign=-15000;
    void connectCloud();
    void fromCloud(QJsonObject o);
    void toCloud(QJsonObject o);
    void roomFlags(const QJsonObject &o);
    void autoSync(const QJsonObject &o);
    void onPage(QJsonObject next);
    void syncTick();
    void dialogMessage(const QString &text){notice=text;emit changed();}
    void refreshRoute();
    void attachSocket(QTcpSocket *s,bool handshake=true);
    void attachCloud(QWebSocket *w);
    QPointer<MumbleBus> bus;
    bool viaMumble=false;
    int authority=-1;
    int joinedChannel=-1;
    bool flushQueued=false;
    qint64 term=0,localSeq=0,joinedAt=0,helloAt=0,heardAuthority=0,electedAt=-1;
    QHash<int,qint64> knocking,nudged;
    QSet<int> chatKnocks;
    // A room in our voice channel that we have not joined, learned from its silent beacon.
    struct Nearby {int session=-1,channel=-1,count=0;QString film;qint64 at=-1;} nearby;
    qint64 beaconAt=-100000;
    QSet<int> beaconed;
    void sendBeacon(qint64 now);
    void hearBeacon(int sender,const QJsonObject &o);
    QVariantMap nearbyRoom()const;
    QJsonObject lastRoom;
    PluginOutbox outbox;
    PluginLimiter limiter{3,9};
    // At most one short feature transfer per participant. Audio never enters this channel.
    struct FeatureParts {
        QString run,hash;
        bool probe=false;
        double start=0;
        QStringList chunks;
        int received=0;
        qint64 expires=0;
        int full() const {return (1<<chunks.size())-1;}
    };
    FeatureParts featureTx;
    QMap<int,FeatureParts> featureRx;
    QMap<int,int> featureAcks;
    QList<qint64> featureSent;
    void resetFeatures();
    void sendFeature(const QJsonObject &o,const QList<int> &peers);
    void featureTick(qint64 now);
    void featurePacket(int sender,const QJsonObject &o);
    void toMumble(QJsonObject o);
    void fromMumble(int sender,const QByteArray &data);
    void mumbleItem(int sender,QJsonObject o,bool local);
    void authorityInput(int session,QJsonObject o);
    void relayed(QList<int> sessions,QJsonObject o);
    void leaveMumble();
    void mumbleRoster();
    void mumbleTick();
    void flushMumble();
    void queueMumble(const QList<int> &to,const QJsonObject &o);
    void deliverLocal(const QJsonObject &o);
    void becomeAuthority(const QJsonObject &snapshot,qint64 nextTerm,int departed=-1);
    void elect(int departed);
    void sayHello();
    QList<int> roomSessions() const;
    QSet<int> presentSessions() const;
    QPointer<QObject> racing;
    QPointer<QProcess> pathQuery;
    QString routeLabel,activeAddress;
    qint64 pathChecked=-8000;
    QPointer<QTcpSocket> socket;
    QTimer tick,retry,scheduledWake;
    QElapsedTimer clock;
    QString uid,token,nickname,link,key,leader,notice,remoteId,ownId;
    QStringList routes;
    int port=0,route=0;
    QVariantList members,chat,matches,library;
    QJsonObject hint,work;
    void publishProbe();
    void acceptProbe(const QJsonObject &o);
    void tryProbe();
    void clearProbe();
    QJsonObject probe;
    QMap<int,QVariantMap> checkedAudio;
    QString probing,checkedRun;
    QVariantMap pendingMatch;
    qint64 lastProbeAt=-10000;
    bool locked=false,automatic=false,simulated=false,ready=false,welcomed=false;
    double adjust=0,rtt=0;
    qint64 lastPing=-5000,lastSeen=0,lastBeat=-1000,lastSample=0,lastSeq=-1;
    qint64 commandAt=0,lastOwn=0;
    int op=0,awaitingOp=0;
    bool recoveringState=false;
    qint64 echoTimeout()const{return qBound(1500.,3000.*rtt,8000.);}
    // Direct and cloud rooms echo the authoritative order. Plugin messages
    // are peer to peer, so simultaneous operations need a stable tie break.
    qint64 playClock=0;
    QString playOwner;
    bool acceptOrder(const QJsonObject &packet,const QString &sender);
    QFutureWatcher<Transport> poller;
#ifdef Q_OS_WIN
    QTimer controlProbe;
    QFutureWatcher<PotHint> controlWatcher;
    qint64 lastPositionProbe=-1000;
    QList<double> syncPoints;
    QTimer alignWake;
    bool alignAtKeyframe(double target,double error);
    double alignTarget=0;
    qint64 alignStamp=0;
    quint64 controlTicket=0;
#endif
    PotTarget target;
    QVariantMap local;
    Transport state,model;
    PotSync pot;
    Command pending,remote;
    int pendingVolume=-1;
    qint64 queuedAt=0;
    double remoteTransit=0;
    double currentPosition()const;
    void enqueue(bool playing,double position,bool soft=false,PotIntent intent=PotIntent::Position);
    void dispatch();
    void armSchedule();
    qint64 remoteTime=0,modelTime=0;
    Epoch epoch=std::make_shared<std::atomic_uint64_t>(1);
    quint64 pollTicket=0;
    bool applying=false;
    bool browser=false;
    qint64 webAt=0;
    void dial();
    void disconnectClient();
    void lost();
    void stop(const QString &why);
    void write(QJsonObject o);
    void process(const QJsonObject &o);
    void pulse();
    void follow(bool exact,bool toggle=false);
    bool manualHold=false;
    int missingSamples=0;
    bool opening=false,identifying=false;
    qint64 lastScan=-1500,lastCorrection=-3000;
    quintptr previousPlayer=0,heldPlayer=0;
    bool choosing=false,held=false;
    void discover();
    void ingest(Transport st,bool applied);
    void push(double pos,bool playing,const QString &reason);
    void updateMatches(bool allowAuto);
    void invalidate(bool rejoin=false);
};
