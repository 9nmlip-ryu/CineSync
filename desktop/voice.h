#pragma once
#include <QByteArray>
#include <QObject>
#include "datagram.h"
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
    void seating(Seats angles);
    void userVolume(int user,int percent,int reduction=-1);
    void forgetUser(int id);
    static bool noiseAvailable();
    void close();
    bool microphone(bool on,quint64 ticket=0);
    void silence(bool on);
    void receive(quint32 session,const QByteArray &opus);
    int decoded() const;
    bool codecReady() const;
    static QByteArray testTone();
signals:
    void level(int value);
    void encoded(const QByteArray &frame,quint64 ticket);
    void warning(const QString &message);
private:
    struct Data;
    std::unique_ptr<Data> data;
    QTimer timer;
    void poll();
};
class Voice final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY textChanged)
public:
    explicit Voice(const QString &path,bool simulation=false);
    ~Voice() override;
    QVariantMap info() const;
    QVariantList messages() const;
    Q_PROPERTY(QVariantMap audio READ audioPreferences NOTIFY audioChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_INVOKABLE void option(QString key,QVariant value);
    Q_INVOKABLE QStringList devices(bool input);
    Q_INVOKABLE void server(QString op,QString id);
    QVariantList profiles();
    void preview();
    Q_PROPERTY(int inputLevel READ inputLevel NOTIFY meter)
    int inputLevel()const{return level;}
    Q_INVOKABLE bool canDenoise()const{return VoiceAudio::noiseAvailable();}
    Q_INVOKABLE bool canLocate()const{return Spatializer::available();}
    Q_INVOKABLE void options(QString op);
    Q_INVOKABLE void memberVolume(int id);
    Q_INVOKABLE void saveDuck(bool movie);
    Q_INVOKABLE void previewDuck(bool on);
    Q_INVOKABLE void reading(bool visible);
    Q_INVOKABLE bool testInput(bool enabled);
    Q_INVOKABLE bool submit(QString text);
    QVariantList networkHistory()const{return samples;}
    QStringList networkEvents()const{return udp.events();}
    QString summary()const;
    Q_INVOKABLE void privateChat(int id);
    Q_INVOKABLE void volume(bool input,int percent);
    int importProfiles(const QJsonArray &profiles,const QString &folder,bool identities,int &certs,int &skipped);
    void connectionDialog(QString address,int port,int channel,QString name);
    void seats(QVariantList members,QString self);
    QString destination()const;
    int imageLimit()const{return html?imageBytes:0;}
    void sendImage(QString jpeg);
    QVariantMap audioPreferences()const{return settings;}
    void applyAudio();
    void arrival();
    void lost(QString why);
    void dial(QString server,int port,QString name,QString secret);
    void transmitText(QString text,QString jpeg={});
    Q_INVOKABLE QVariantMap offer(QString invite) const;
    void speakerReference(QByteArray pcm);
    Q_INVOKABLE void retryPassword(QString password);
    Q_INVOKABLE void recoverIdentity();
    Q_INVOKABLE void retryNow();
    Q_INVOKABLE QVariantMap jointPreference()const{return config.value("joint").toMap();}
    Q_INVOKABLE void clearJoint(){config.remove("joint");}
    Q_INVOKABLE void joinChoice(QVariantMap profile,QVariantMap channel,QString fallback,QString password);
    Q_INVOKABLE void enter(const QString &server,int port,const QString &name,const QString &password);
    Q_INVOKABLE void enterSync(const QString &server,int port,const QString &name,const QString &password);
    Q_INVOKABLE void setAudioEnabled(bool enabled);
    bool syncOnly() const {return dataOnly;}
    Q_INVOKABLE void trust(const QString &fingerprint);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void setMic(bool on);
    Q_INVOKABLE void setDeaf(bool on);
    Q_INVOKABLE void changeChannel(int id);
    Q_INVOKABLE void say(const QString &text);
    bool online() const {return session>=0;}
    int decoded() const {return sound.decoded();}
    void sendTestAudio();
    MumbleBus &syncBus(){return pluginBus;}
signals:
    void changed();
    void textChanged();
    void audioChanged();
    void profilesChanged();
    void event(QString message);
    void meter();
private:
    struct User {
        QString name,hash;
        int channel=0;
        bool mute=false,deaf=false,selfMute=false,selfDeaf=false,suppressed=false;
    };
    int level=0;
    QMap<int,User> users;
    std::unique_ptr<VoiceAudio> trial;
    QVariantList samples;
    qint64 lastNetwork=-2000,duckUntil=0;
    quint64 sent=0,sentUdp=0,upLate=0;
    QTimer duckPreview;
    bool chatVisible=false;
    QMap<int,int> unread;
    void sampleNetwork();
    void userConfig(int id);
    QMap<int,QString> channels;
    QHash<int,int> parents;
    QHash<int,qint64> activity;
    QSet<int> speaking;
    bool previewing=false;
    bool dataOnly=false;
    void startAudio();
    QPointer<QSslSocket> socket;
    QThread audioThread;
    VoiceAudio sound;
    QSettings config;
    QTimer clock,retry;
    Datagram udp;
    int target=-1,peerId=-1,imageBytes=131072,messageBytes=5000,failures=0;
    quint64 generation=0;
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
    QElapsedTimer elapsed;
    QByteArray buffer;
    QString host,nick,pass,expected,pending,notice;
    int session=-1,port=64738;
    qint64 pingAt=0,heardAt=0;
    quint64 sequence=0,ticket=0;
    bool mic=false,deaf=false,authenticated=false,simulated;
    QVariantList chat;
    int current() const;
    void authorize();
    void stop(const QString &reason);
    bool blocked() const;
    void selfUpdate();
    void transmit(const QByteArray &payload,bool end=false);
    void send(int type,const QByteArray &data);
    void dispatch(int type,const QByteArray &data);
    void post(const QString &name,const QString &text,int peer=-1,QString image={},bool mine=false);
    void read();
    MumbleBus pluginBus;
    void publishSync();
};
