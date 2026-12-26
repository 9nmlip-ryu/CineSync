#pragma once
#include <functional>
#include "../sdk/deferred_dialog.h"
#include "version.h"
#include <QColor>
#include <QObject>
#include <QUrl>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QVariant>
#include <QSettings>
#include <QFutureWatcher>
#include <QJsonObject>
#include <memory>
#include <atomic>
#include "room.h"
#include <QWindow>
#include "voice.h"
#include "webplayer.h"

QString sessionKey(const QString &path);
QString safeFileName(QString name);
QString locatePlayer(const QString &configured);
QVariantMap manualMedia(const QString &path);
struct LaunchResult {
    QString message; quintptr window=0; double position=0,duration=0;
    QList<quintptr> replaced; // Windows with an earlier film from this app, to be closed.
};
LaunchResult launchAndVerify(const QString &exe,const QVariantMap &record,PotTarget prior
#ifdef Q_OS_WIN
    ,Epoch epoch={},quint64 generation=0
#endif
);
class Backdrop;
class Desktop final : public QObject {
    Q_OBJECT
    // The colours of the desktop for the frosted glass behind the main window.
    Q_PROPERTY(QObject* backdrop READ backdropObject CONSTANT)
    Q_PROPERTY(double continueAt READ continueAt NOTIFY playbackChanged)
    Q_PROPERTY(QString clockReport MEMBER clockReport NOTIFY playbackChanged)
    Q_PROPERTY(QString diagnosis READ diagnosis NOTIFY playbackChanged)
    Q_PROPERTY(bool light READ light NOTIFY updated)
    Q_PROPERTY(QVariantMap themeColors READ themeColors NOTIFY themeChanged)
    Q_PROPERTY(QVariantList modules READ modules NOTIFY modulesChanged)
    Q_PROPERTY(bool betaBuild READ betaBuild CONSTANT)
    Q_PROPERTY(QString extensionStatus READ extensionStatus NOTIFY extensionChanged)
    // Without a room: the player this app opened, for the watch page only.
    Q_PROPERTY(QVariantMap solo READ solo NOTIFY soloChanged)
    Q_PROPERTY(QVariantMap embedding READ embedding NOTIFY embeddingChanged)
public:
    explicit Desktop(const QString &directory);
    ~Desktop() override;
    Q_PROPERTY(QString clientVersion READ clientVersion CONSTANT)
    QString clientVersion()const{return QStringLiteral(CINESYNC_VERSION);}
    double continueAt() const {return lastPosition;}
    QString diagnosis() const {return playerReading;}
    bool betaBuild() const;
    QString extensionStatus() const {return browserStatus;}
    QString extensionPath() const;
    Q_INVOKABLE bool syncExtension(bool manual=false);
    // Number of open player windows; the room menu offers choosing one only when there are several.
    Q_INVOKABLE bool dropSource(const QList<QUrl> &urls);
    Q_INVOKABLE int playerWindows()const;
    Q_INVOKABLE void refreshPlayers();
    Q_INVOKABLE bool playerInstalled()const;
    Q_INVOKABLE void bindPlayer(const QString &window);
    Q_INVOKABLE void openExtension();
    Q_INVOKABLE QVariantMap extensionInfo()const;
    Q_INVOKABLE bool copyExtensionPath();
    Q_INVOKABLE bool manageBrowserExtension(const QString &browser);
    Q_INVOKABLE bool prepareBrowserExtension(const QString &browser);
    QVariantList modules() const;
    Q_INVOKABLE bool installed(const QString &key)const{return active.contains(key);}
    Q_INVOKABLE QUrl modulePage(const QString &key) const;
    // System "reduce motion" / "show animations" preference.
    Q_INVOKABLE bool reduceMotion() const;
    // PotPlayer picture snapped onto an area of the main window (Windows only).
    // PotPlayer stays its own top-level window: borderless, hidden from the taskbar,
    // kept directly above CineSync in z-order and moved with the area. Never reparented.
    QVariantMap embedding() const;
    Q_INVOKABLE bool filmOpen()const;
    // Came into a room with a film of one's own in the page, and the room shows another.
    // Nothing changes until this is answered.
    // The film that is on, in a room or alone, on whatever page: a path, or an address.
    Q_PROPERTY(QString chosenFilm READ chosenFilm NOTIFY chosenFilmChanged)
    QString chosenFilm()const{return room.online()?room.historySource():watching.window?watching.path:QString();}
    Q_PROPERTY(QVariantMap filmQuestion READ filmQuestion NOTIFY filmQuestionChanged)
    QVariantMap filmQuestion()const;
    Q_INVOKABLE void answerFilm(bool close);
    Q_INVOKABLE void embedPlayer(qreal x,qreal y,qreal width,qreal height);
    Q_INVOKABLE void embedViewport(QRectF area,QRectF target,bool hold);
    Q_INVOKABLE void releasePlayer();
    // Ask the bound PotPlayer to toggle its own fullscreen.
    Q_INVOKABLE void playerFullscreen();
    QVariantMap solo() const;
    void playbackKey(int code);
    Q_INVOKABLE void soloWatch(bool on);
    Q_INVOKABLE void soloToggle();
    Q_INVOKABLE void soloSeek(double seconds);
    Q_INVOKABLE void soloVolume(int percent);
    Q_INVOKABLE void closeEmbeddedPlayer();
    Q_INVOKABLE void toggleModule(const QString &key);
    Q_INVOKABLE void setModuleEnabled(const QString &key,bool enabled);
    Voice voice;
    Backdrop *backdrop=nullptr;
    QObject *backdropObject() const;
    bool light() const { return prefs.value("light",false).toBool(); }
    QVariantMap themeColors() const;
    Q_INVOKABLE QVariantMap previewColors(int mode,QString surface,QString accent) const;
    Q_INVOKABLE QString avatarLetter(const QString &name,const QStringList &group)const;
    Q_INVOKABLE bool setInterface(int mode,QString surface,QString accent);
    Q_INVOKABLE void resetColors();
    Q_INVOKABLE bool setThemeColor(QString hex, bool custom);
    Q_INVOKABLE void screeningConnect(QString nick,QString invite,QString address,int port,bool withVoice);
    Q_INVOKABLE bool validInvitation(QString text) const;
    Q_INVOKABLE void roomMenu(QString op);
    Q_INVOKABLE bool picture(bool channel,bool paste,bool channelOnly=false,bool beside=false);
    Q_INVOKABLE void viewPicture(QString image);
    Q_INVOKABLE void action(const QString &key,int id=0);
    Q_INVOKABLE void preference(const QString &key,bool value);
    void importBeta();
    QString clockReport;
    Q_INVOKABLE void networkClock();
    QString migrateBeta(const QString &source,bool identities,bool trust=false);
    void shell(QWindow *window);
    // Where the main window opens. Known before the window itself exists.
    struct StartPlace {QRect rect;int full,side;bool compact,maximised,first;};
    StartPlace startPlace()const;
    struct OpeningLook openingLook()const;      // opening.h
    // What closing the window does: "ask", "tray" or "quit".
    Q_INVOKABLE QString closingWay()const;
    Q_INVOKABLE void setClosing(QString way);
    Q_INVOKABLE bool toTray();
    std::function<bool()> trayReady;
    // Out of the program without another question.
    void endNow();
    Q_INVOKABLE void shellOptions(QString op);
    Q_INVOKABLE void launchDemo(int guests);
    Q_INVOKABLE bool shortcutAvailable(int index) const;
    Q_INVOKABLE bool setKey(int index,int key,int modifiers);
    Q_INVOKABLE void threshold(double seconds);
    Q_INVOKABLE QStringList syncServers() const;
    Q_INVOKABLE void manageServer(QString address,bool remove);
    Q_INVOKABLE bool switchRoom(QString nick,QString invite,QString address,int port,bool withVoice,QString method="auto");
    // The way a new room is opened: the last one, else what this computer has.
    Q_INVOKABLE QString usualMethod()const;
    Q_INVOKABLE void uiValue(const QString &key,int value);
    Q_INVOKABLE void navigation(QString key,QString value){
        if(key=="memberView" && QStringList{"auto","cards","compact"}.contains(value))
            prefs.setValue("layout/memberView",value);
        if(QStringList{"homeWidths","homeHidden","roomMethod","roomAddress","tabs","pins","entries","lastPage","sideOpen","hallTab","embedPanel"}.contains(key)&&value.size()<=16384)
            prefs.setValue("layout/"+key,value);
    }
    // Colours of the logo: 0 its own, 1 one colour, 2 lighter and darker. No colour: that of the text.
    Q_INVOKABLE void logoStyle(int tint,QString mono){
        prefs.setValue("ui/logoTint",qBound(0,tint,2));
        prefs.setValue("ui/logoMono",QColor::isValidColorName(mono)?QColor(mono).name():QString());
        emit updated();
    }
    Q_INVOKABLE void layoutValue(QString key,int v){if(key.startsWith("hall-")||key=="rail"||key=="split"||key=="channels"||key.startsWith("view-"))prefs.setValue("layout/"+key,v);}
    Q_PROPERTY(QVariantMap interaction READ interaction NOTIFY interactionChanged)
    QVariantMap interaction()const;
    Q_INVOKABLE void configureInteraction(QString key,QVariant value);
    Q_INVOKABLE QVariantMap videoArea()const;
    Q_INVOKABLE int findChat(bool movie,QString archive,QString text,QString user,QString date,QString film,int limit);
    Q_INVOKABLE bool removeLocalLine(bool movie,QString id);
    Q_INVOKABLE QString chatUsage()const;
    Q_INVOKABLE bool chatUnreadable(bool movie)const;
    Q_INVOKABLE int pendingDelete(bool movie,QString id,QString archive={});
    Q_INVOKABLE bool finishDelete(int token,bool undo);
    Q_INVOKABLE void chatPolicy(QString action,int days=0);
    Q_INVOKABLE QString lastUpdateCheck()const;
    Q_SIGNAL void historyReset();
    Q_SIGNAL void historyOptionsChanged();
    Q_SIGNAL void updateOptionsChanged();
    struct PendingDelete {QString path,id;bool movie=false;};
    QHash<int,PendingDelete> removals;
    int chatRequest=0,deleteSerial=0,chatGeneration=0;
    bool changeChatFile(const QString &path,const QString &id,qint64 before=0);
    void expireHistory(int days);
    void finishDeletes();
    Q_INVOKABLE void videoKeys(int mode);
    Q_INVOKABLE void releaseMovieSurface(QWindow *window);
    Q_INVOKABLE void videoInput(QWindow *panel,bool editing);
    Q_PROPERTY(bool interactionConflict MEMBER interactionConflict NOTIFY interactionChanged)
    bool interactionConflict=false;
    // The plain home page is being redesigned. Until it is offered again everybody
    // sees the moving one; the saved choice stays as it is.
    Q_PROPERTY(bool leanOffered MEMBER leanOffered NOTIFY updated)
    bool leanOffered=false;
    Q_INVOKABLE bool setting(QString key)const{
        if(key=="simpleHome"&&!leanOffered)return false;
        return prefs.value(key,key=="webBridge").toBool();
    }
    Room room;
    WebPlayer web{room};
    Q_INVOKABLE QString preferenceText(const QString &key) const {return prefs.value(key).toString();}
    Q_INVOKABLE void saveName(const QString &name) {prefs.setValue("nickname",name.trimmed().left(20));emit updated();}
signals:
    void playersReady(QVariantList rows);
    void extensionChanged();
    void themeChanged();
    void playbackChanged();
    void toast(QString text,bool joined);
    void memberAlert(bool joined,QString name,QString scope);
    void cuePlayed(bool joined,int style,int volume);
    void modulesChanged();
    void updated();
    void showRoom();
    void showPlayback();
    void showPreferences(int section);
    void embeddingChanged();
    void filmQuestionChanged();
    void chosenFilmChanged();
    void soloChanged();
    void interactionChanged();
    void interactionKey(int key);
    void foundChat(int request,QVariantMap result);
private:
    friend struct VoiceChecks;
    friend struct SoloChecks;
    DeferredDialog dialog;
    void openRoomMenu(QString op);
    struct Snap {
        quintptr window=0,surface=0;
        QRect originalSurface;
        quint32 pid=0;
        qintptr style=0,exStyle=0;
        QByteArray placement,originalRegion;
        QRect clip;
        QMargins chrome;
        QRectF area,content;
        QRect placed,sizingSurface;
        QSize sizingStart;
        bool dirty=false,retry=false;
        bool held=false,full=false,shown=false;
    } snap;
    quintptr lastEmbedTarget=0;
    // Without a room the picture is the player this app opened itself.
    // An embedded player stays until its window closes: when its film ends or changes, when
    // the room gets another film, connects again, or is only just being joined.
    PotTarget embedTarget()const{
        if(asked.window&&snap.window==asked.window)return asked;
        if(!room.online())return room.rejoining()&&holdsPicture(room.lostPlayer())?PotTarget{snap.window,{}}:watching;
        const auto now=room.activePlayer();
        if(now.window)return now;
        if(holdsPicture(room.lostPlayer()))return {snap.window,{}};
        return room.awaitsPlayer()&&!room.changingMedia()&&holdsPicture(watching.window)?watching:now;
    }
    // The film window a room had last. It is taken along when the room is left.
    PotTarget roomFilm;
    bool wasSeated=false;
    void followFilm();
    PotTarget joinedWith,asked;
    bool askAboutFilm();
    QString toldFilm;
    void tellFilm(){if(const auto now=chosenFilm();now!=toldFilm){toldFilm=now;emit chosenFilmChanged();}}
    bool holdsPicture(quintptr window)const{return window&&snap.window==window;}
    QTimer *snapTimer=nullptr;
    void placePlayer();
    void freePlayer(bool closing=false);
    void takePlayer(const PotTarget &chosen);
    bool scanningPlayers=false,bindingPlayer=false;
    QList<PotTarget> candidates;
    bool snapAvailable() const;
    QPointer<QWindow> primary;
    QObject *hotkeys=nullptr;
    QVariantList lastVoice,lastRoom;
    int lastChannel=-1;
    bool wasVoiceOnline=false,wasRoomOnline=false;
    void applyKeys();
    void alerts(bool isVoice,QVariantMap state);
    void receiveResource(QString user,QString data);
    void shareResource();
    QList<QPair<QString,QJsonObject>> attachments;
    QTimer remember;
    QFutureWatcher<Transport> progress;
    QFutureWatcher<QVariantMap> manual;
    void rememberPlayback(bool force=false);
    void diagnosePlayer();
    QString playerReading,lastSource,historyKey;
    double lastPosition=0,lastOffset=0;
    qint64 savedAt=0;
    std::shared_ptr<std::atomic_bool> stop=std::make_shared<std::atomic_bool>(false);
    QFutureWatcher<QString> sampling;
    PotTarget watching;
    struct {
        bool on=false;
        QTimer *timer=nullptr;
        QFutureWatcher<Transport> poll;
        quint64 reading=0;
        Transport state;
        Command next;
        int volume=-1,failures=0;
        QString path;
    } alone;
    double soloPosition() const;
    void soloClear();
    void soloRun();
    void soloRead();
    void soloFollow();
    QFutureWatcher<PotTarget> following;
    QFuture<void> closing;
    void soloSend(bool playing,double position,bool toggle);
    quint64 progressEpoch=0;
    Epoch playbackEpoch=std::make_shared<std::atomic_uint64_t>(0);
    int failures=0;
    void trackPosition();
    QStringList present,active;
    void prepareModules();
    const QString home;
    QString browserStatus;
    mutable QSettings prefs;
    QFutureWatcher<LaunchResult> player;
    QVariantMap opening, playbackIdentity;
    quint64 playSerial=0, historyEpoch=0, progressHistoryEpoch=0;
    quint64 ticket=0;
    bool announcing=false;

    QPointer<QObject> provider;
    QString playingPath;
    void play(QVariantMap item,bool announce=false,bool automatic=false);
    void notify(QString message){emit toast(message,false);}
public:
    Q_PROPERTY(QObject *workspace READ workspace NOTIFY modulesChanged)
    QObject *workspace()const{return provider;}
    Q_INVOKABLE bool bindWorkspace(QObject *service);
    Q_INVOKABLE QVariant invokeService(QString op,QVariantMap args);
    void publish(QString topic,QVariantMap data={});
signals:
    void openDownloads();
    void serviceEvent(QString topic,QVariantMap data);
};
