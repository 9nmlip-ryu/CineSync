#pragma once
#include <QByteArray>
#include <QObject>
#include "voice_link.h"
#include "../sdk/deferred_dialog.h"
#include "spatial.h"
#include "mumble_sync.h"
#include <QProcess>
#include <QMap>
#include <QVariant>
#include <QTimer>
#include <QThread>
#include <atomic>
#include <QElapsedTimer>
#include <QPointer>
#include <QSettings>
#include <QSslSocket>
#include <array>
#include <memory>

class VoiceAudio final:public QObject {
    Q_OBJECT
public:
    explicit VoiceAudio(bool simulated);
    ~VoiceAudio() override;
    void start();
    void renderSystem(QByteArray pcm);
    static QStringList devices(bool capture);
    void configure(QVariantMap settings);
    void seating(bool cinema,Seats angles,Positions positions);
    void userVolume(int user,int percent,int reduction=-1,bool priority=false);
    void forgetUser(int id);
    static bool noiseAvailable();
    void close();
    // Undo the thread scheduling class before the audio thread ends.
    void leaveThread();
    bool microphone(bool on,quint64 ticket=0);
    void silence(bool on);
    void receive(quint32 session,const QByteArray &opus);
    void packet(quint32 id,quint64 seq,const QByteArray &payload,bool end,quint64 serial);
    void sidetone(bool enabled);
    void network(int bandwidth,int loss,bool tunnel);
    int decoded() const;
    bool codecReady() const;
    static QByteArray testTone();
signals:
    void routeChanged();
    void audible(int id,quint64 serial,int strength);
    void quality(int rate,int frame,int buffer,int repaired,int lost,int discarded,int jitterMs);
    void level(int value);
    // What the gate measured, what it takes to open, and whether the frame is sent.
    // Nothing is measured for it unless somebody listens.
    void gate(int loudness,int trigger,bool sent);
    void encoded(const QByteArray &frame,quint64 ticket);
    void warning(const QString &message);
private:
    friend struct VoiceChecks;
    enum class Effects { Dry, Spatial, Hall };
    Effects effects() const;
    struct Data;
    std::unique_ptr<Data> data;
    QTimer timer;
    bool decode(quint32 id,qint64 now);
    void poll();
};
namespace mumble {struct Packet;}
class Voice final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap info READ viewInfo NOTIFY viewChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY textChanged)
    Q_PROPERTY(QVariantList conversationFeed READ conversationFeed NOTIFY feedChanged)
    Q_PROPERTY(QVariantList channelMessages READ channelMessages NOTIFY textChanged)
    Q_PROPERTY(QVariantList besideMessages READ besideMessages NOTIFY textChanged)
public:
    explicit Voice(const QString &path,bool simulation=false);
    ~Voice() override;
    QVariantMap info() const;
    QVariantMap viewInfo() const;
    QVariantList messages() const;
    QVariantList conversationFeed() const;
    Q_INVOKABLE QVariantList searchMessages(QString query)const;
    bool saveChat=true;
    void clearChatMemory(bool all){
        if(all){chat.clear();restoredChats.clear();unread.clear();}
        else {chat.removeIf([&](auto r){return r.toMap()["peer"].toInt()==peerId;});restoredChats.remove(peerId);unread.remove(peerId);}
        emit textChanged();emit changed();
    }
    void forgetStoredLine(const QString &path,const QString &id){
        if(path.isEmpty())return;
        chat.removeIf([&](auto v){auto r=v.toMap();return r["lineId"]==id&&restoredChats.value(r["peer"].toInt())==path;});
        emit textChanged();
    }
    void expireChat(qint64 t){chat.removeIf([=](auto v){auto ms=v.toMap()["sentAt"].toLongLong();return ms>0&&ms<t;});emit textChanged();}
    QString currentChatFile()const{return chatPath(peerId);}
    void forgetChatLine(QString id){
        chat.removeIf([&](auto v){const auto r=v.toMap();return r["lineId"]==id&&r["peer"].toInt()==peerId;});
        emit textChanged();
    }
    Q_INVOKABLE bool react(QString line,QString emoji,bool add);
    Q_INVOKABLE bool replyTo(QString text,QString line,QString excerpt,bool channelOnly=false);
    Q_PROPERTY(bool hideWelcome READ hideWelcome WRITE setHideWelcome NOTIFY textChanged)
    bool hideWelcome()const{return config.value("chat/hideWelcome",false).toBool();}
    void setHideWelcome(bool hide){config.setValue("chat/hideWelcome",hide);emit textChanged();}
    QVariantList channelMessages() const;
    // A private conversation that is open in the floating window, beside the one the
    // voice page shows. -1: none.
    QVariantList besideMessages() const;
    QString besideTarget() const;
    int beside() const{return besidePeer;}
    QString nameOf(int peer) const{return users.value(peer).name;}
    Q_INVOKABLE void openBeside(int peer);
    Q_INVOKABLE void readingBeside(bool active);
    Q_INVOKABLE bool submitBeside(QString text,QString line={},QString excerpt={});
    QString channelTarget() const;
    Q_INVOKABLE void readingChannel(bool active);
    Q_PROPERTY(QVariantMap audio READ audioPreferences NOTIFY audioChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_INVOKABLE void option(QString key,QVariant value);
    Q_INVOKABLE QStringList devices(bool input);
    // False when no microphone exists or the chosen one is unplugged.
    Q_INVOKABLE bool hasInput();
    Q_INVOKABLE void server(QString op,QString id);
    Q_INVOKABLE void editSyncServer(QString id,QString fallback,QObject *owner=nullptr);
    QVariantList profiles();
    void preview();
    Q_PROPERTY(int inputLevel READ inputLevel NOTIFY meter)
    // True while a meter is on the screen.
    Q_PROPERTY(bool metering READ metering WRITE setMetering NOTIFY meteringChanged)
    bool metering()const{return watched;}
    void setMetering(bool on);
    int inputLevel()const{return level;}
    Q_INVOKABLE bool canDenoise()const{return VoiceAudio::noiseAvailable();}
    Q_INVOKABLE bool canLocate()const{return Spatializer::available();}
    Q_INVOKABLE void options(QString op);
#ifdef Q_OS_WIN
    Q_INVOKABLE void importMumble();
#endif
    Q_INVOKABLE void action(QString op,int id=-1,QString value={});
    Q_INVOKABLE bool copyChannelInvite(int id);
    Q_INVOKABLE void memberVolume(int id);
    // Same setting as the member dialog's volume slider, 0-200 %.
    Q_INVOKABLE void setMemberVolume(int id,int percent);
    Q_INVOKABLE void saveDuck(bool movie);
    Q_INVOKABLE void previewDuck(bool on);
    Q_INVOKABLE void reading(bool visible);
    Q_INVOKABLE bool testInput(bool enabled);
    Q_INVOKABLE bool submit(QString text,bool channelOnly=false);
    QVariantList networkHistory()const{return samples;}
    QStringList networkEvents()const{return link.stats().history;}
    QString summary()const;
    Q_INVOKABLE void privateChat(int id);
    Q_INVOKABLE void volume(bool input,int percent);
    int importProfiles(const QJsonArray &profiles,const QString &folder,bool identities,int &certs,int &skipped);
    void connectionDialog(QString address,int port,int channel,QString name,bool sync=false,QObject *owner=nullptr);
    void seats(QVariantList members,QString self,bool sharedMumble=false);
    QString destination()const;
    int imageLimit()const{return html?imageBytes:0;}
    void sendImage(QString jpeg,bool channelOnly=false);
    void sendImageTo(int recipient,QString jpeg){deliver({},jpeg,recipient);}
    QVariantMap audioPreferences()const{return settings;}
    void applyAudio();
    void arrival();
    void lost(QString why);
    void dial(QString server,int port,QString name,QString secret);
    void transmitText(QString text,QString jpeg={},bool channelOnly=false);
    void deliver(QString text,QString jpeg,int recipient);
    bool submitTo(int recipient,QString text);
    QVariantList messagesOf(int peer)const;
    QString targetOf(int peer)const;
    Q_INVOKABLE QVariantMap offer(QString invite) const;
    void speakerReference(QByteArray pcm);
    Q_INVOKABLE void credentialChoice(QString id,bool remember);
    Q_INVOKABLE void retryPassword(QString password);
    Q_INVOKABLE void recoverIdentity();
    Q_INVOKABLE void retryNow();
    Q_INVOKABLE QVariantMap jointPreference()const{return config.value("joint").toMap();}
    Q_INVOKABLE void clearJoint(){config.remove("joint");}
    Q_INVOKABLE void joinChoice(QVariantMap profile,QVariantMap channel,QString fallback,QString password);
    Q_INVOKABLE void enter(const QString &server,int port,const QString &name,const QString &password);
    Q_INVOKABLE QVariantMap syncPreference(QString id) const;
    void saveSyncPreference();
    Q_INVOKABLE void enterSync(const QString &server,int port,const QString &name,const QString &password,
                               QString profile={},bool remember=false,QVariantMap channel={});
    Q_INVOKABLE void setAudioEnabled(bool enabled);
    bool syncOnly() const {return dataOnly;}
    Q_INVOKABLE void trust(const QString &fingerprint);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void setMic(bool on);
    void switchMic(bool on);
    Q_INVOKABLE void setDeaf(bool on);
    Q_INVOKABLE void changeChannel(int id);
    Q_INVOKABLE void say(const QString &text);
    bool online() const {return session>=0;}
    int decoded() const {return sound.decoded();}
    void sendTestAudio();
    MumbleBus &syncBus(){return pluginBus;}
signals:
    void changed();
    void viewChanged();
    void administrativeReply(int type,QByteArray data);
    void textChanged();
    // A private message that nobody has seen yet.
    void privateArrived(int peer,QVariantMap row);
    void feedChanged();
    void audioChanged();
    void profilesChanged();
    void syncServerRequested(QString profile,QString address,int port,QString nick,QVariantMap channel,QObject *owner);
    void event(QString message);
    void meter();
    void gated(int loudness,int trigger,bool sent);
    void meteringChanged();
    void speakerLevel(int session,int strength);
    void mutedActivity(int session);
private:
    friend struct VoiceChecks;
    friend class MumbleImport;
    DeferredDialog dialog;
    void showMemberVolume(int id);
    void showDetail(QString op,int id);
    void serverAction(QString op,QString id);
    void dialAddress(const QString &server,int port,const QString &name,const QString &password);
    QVariant memberPreference(const QString &key,int id,QVariant fallback={}) const;
    struct User {
        quint64 serial=0;
        QSet<int> listening;
        QMap<int,double> factors;
        int registration=-1;
        bool priority=false,recording=false,ignored=false,muted=false,friendMark=false;
        bool hasAvatar=false,hasComment=false;
        QString avatar,comment,note,stats;
        qint64 directed=-3000;
        int percent=100,amplitude=0,preferredVolume=100;
        QString name,hash;
        int channel=0;
        bool mute=false,deaf=false,selfMute=false,selfDeaf=false,suppressed=false;
    };
    struct Channel {
        int order=0,capacity=0;
        bool temporary=false,restricted=false,allowed=true,pinned=false,hidden=false,hasDescription=false;
        QString description;
        QSet<int> links;
    };
    QMap<int,Channel> metadata;
    QMap<int,quint64> permissions;
    quint64 nextSerial=0;
    int pendingChannel=-1,serverVersion=0,maxBandwidth=0,maxUsers=0;
    QString release,welcome,suggested,qualitySummary,invitePath;
    int audioJitter=-1;
    qint64 audioJitterAt=-1;
    int voiceTarget=0,whisperPeer=-1,whisperChannel=-1;
    QString focus;
    QTimer cacheTimer;
    QString userKey(int id)const;
    QString channelPath(int id)const;
    void cacheChannels();
    void changeChannelWithToken(int id,QString token);
    void requestChannel(int id);
    bool canReturnChannel() const;
    mutable QVariantMap viewSnapshot;
    void channelUpdate(int id,const mumble::Packet &p);
    void userUpdate(int id,const mumble::Packet &p);
    void receiveText(int id,const mumble::Packet &p);
    void denied(const mumble::Packet &p);
    void updateNetwork();
    void resetFocus();
    void targetVoice(int peer,int room,QString group={});
    void refreshVolumes();
    void detail(QString op,int id);
    void admin(QString op,int id);
    void accessEditor(int room);
    void registry(int type);
    void readAloud(QString message);
    int level=0;
    QMap<int,User> users;
    std::unique_ptr<VoiceAudio> trial;
    QVariantList samples;
    qint64 lastNetwork=-2000,duckUntil=0;
    quint64 upLate=0,tunnelCount=0,upGood=0,upLost=0;
    PingTrack tunnelPing;
    QTimer duckPreview;
    bool chatVisible=false,channelVisible=false;
    bool besideVisible=false;
    QMap<int,int> unread;
    QMap<int,qint64> utterance;
    void sampleNetwork();
    void userConfig(int id);
    QMap<int,QString> channels;
    mutable QList<int> sortedChannels;
    QHash<int,int> parents;
    QHash<int,qint64> activity;
    QSet<int> speaking;
    void silentFrame(int id,quint64 serial);
    bool previewing=false;
    bool dataOnly=false,monitoring=false;
    QSet<int> stoppedListening;
    void stopMonitor();
    void startAudio();
    void rememberVoiceChannel();
    bool audioSession=false;
    QPointer<QSslSocket> socket;
    QThread audioThread;
    VoiceAudio sound;
    QSettings config;
    QTimer clock,retry;
    // UDP voice runs on netThread; the route copy tells it who may be heard.
    VoiceLink link;
    QThread netThread;
    QTimer routeTimer;
    void publishRoute();
    int jitterMs(const LinkStats &net)const{return net.active?net.jitter:tunnelPing.jitter();}
    bool exhausted=false;
    int target=-1,peerId=-1,besidePeer=-1,imageBytes=131072,messageBytes=5000,failures=0;
    quint64 generation=0;
    quint64 channelEpoch=0,moveRequest=0;
    bool retryGuard=false;
    QString confirmedChannel,confirmedPath;
    int confirmedId=-1;
    bool watched=false;
    bool guard=false,restoreMic=false,html=false,fromRetry=false;
    bool passwordNeeded=false,identityRejected=false;
    void changeIdentity(QString id,QString user,bool rollback);
    QVariantMap joint;
    QString targetName,endpoint;
    QByteArray protectedPass;
    QVariantMap settings;
    QString profileKey(QString server,int port)const;
    bool identity(QSslSocket *s);
    void manageIdentity(QString id,QString op={});
    void loadSettings();
    void duck();
    QProcess attenuation;
    qint64 talking=-3000,hearing=-3000;
    bool inRoom=false;
    bool assignedCinema=false;
    Seats assignedSeats;
    Positions assignedPositions;
    QElapsedTimer elapsed;
    QByteArray buffer;
    QString host,nick,pass,expected,pending,notice;
    int session=-1,port=64738;
    qint64 pingAt=0,heardAt=0;
    quint64 ticket=0;
    bool mic=false,deaf=false,authenticated=false,simulated;
    QVariantList chat;
    // Display-only rows, scoped to this voice connection and never serialized.
    QVariantList channelActivity;
    void addActivity(int channel,int who,QString icon,QString action);
    void memberActivity(int who,const User &before,bool existed);
    void localActivity(bool previousMic,bool previousDeaf);
    int current() const;
    bool matchesProfile(const QString &id,const QString &address,int p,const QString &name) const;
    static QString credentialPath(QString endpoint,QString nick,QString pin,const QSslCertificate &identity,
                                  int channel=-1,QString path={});
    QString credentialKey(int channel=-1);
    QString pendingPath;
    QByteArray pendingToken;
    void authorize();
    void stop(const QString &reason);
    bool blocked() const;
    void selfUpdate();
    void send(int type,const QByteArray &data);
    void dispatch(int type,const QByteArray &data);
    void post(const QString &name,const QString &text,int peer=-1,QString image={},bool mine=false,
              QString line={},QString actor={},QString reference={},QString quote={});
    QString chatPath(int peer)const;
    QString chatActor(int id)const;
    void loadChat(int peer);
    void receiveReaction(int from,const QByteArray &payload);
    QHash<int,QString> restoredChats;
    QString replyLine,replyExcerpt;
    void read();
    MumbleBus pluginBus;
    void publishSync();
};
