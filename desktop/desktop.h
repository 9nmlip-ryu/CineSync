#pragma once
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
#include "organize.h"
#include "webplayer.h"

void classifyFiles(QVariantList &rows);
struct ScanResult {
    QVariantList rows;
    QString error;
};
ScanResult indexMovies(const QString &database, const QStringList &roots,
                       const std::shared_ptr<std::atomic_bool> &stop);
ScanResult scanForImport(const QString &source,bool recursive,const std::shared_ptr<std::atomic_bool> &stop);
QString locatePlayer(const QString &configured);
QVariantMap oneMovie(const QString &path);
struct LaunchResult {QString message; quintptr window=0;};
LaunchResult launchAndVerify(const QString &exe,const QVariantMap &record,PotTarget prior);

class Captions;
class Desktop final : public QObject {
    friend class Captions;
    Captions *subs;
    Q_OBJECT
    QObject *libraryUpdate=nullptr;
    Q_PROPERTY(QObject *libraryUpdate MEMBER libraryUpdate CONSTANT)
    Q_PROPERTY(QObject *captions READ captionService CONSTANT)
    Q_PROPERTY(QVariantList movies READ movies NOTIFY updated)
    Q_PROPERTY(QVariantList aliases READ aliases CONSTANT)
    Q_PROPERTY(int titleRevision READ titleRevision NOTIFY titlesChanged)
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY downloadsChanged)
    Q_PROPERTY(double continueAt READ continueAt NOTIFY playbackChanged)
    Q_PROPERTY(QString clockReport MEMBER clockReport NOTIFY playbackChanged)
    Q_PROPERTY(QString diagnosis READ diagnosis NOTIFY playbackChanged)
    Q_PROPERTY(QString status READ status NOTIFY updated)
    Q_PROPERTY(QString filter READ filter NOTIFY updated)
    Q_PROPERTY(bool enabled READ enabled NOTIFY updated)
    Q_PROPERTY(bool light READ light NOTIFY updated)
    Q_PROPERTY(QVariantMap themeColors READ themeColors NOTIFY themeChanged)
    Q_PROPERTY(bool posters READ posters NOTIFY updated)
    Q_PROPERTY(QVariantList modules READ modules NOTIFY modulesChanged)
    Q_PROPERTY(QVariantMap artwork READ artwork NOTIFY artChanged)
    Q_PROPERTY(QVariantList searchSites READ searchSites NOTIFY searchSitesChanged)
    Q_PROPERTY(bool betaBuild READ betaBuild CONSTANT)
    Q_PROPERTY(QString extensionStatus READ extensionStatus NOTIFY extensionChanged)
public:
    Desktop(const QString &directory, const QString &worker);
    ~Desktop() override;
    QObject *captionService() const;
    QVariantList movies() const { return visible; }
    QVariantList aliases() const;
    int titleRevision()const{return revision;}
    Q_INVOKABLE QVariantList resolveTitles(const QVariantList &titles) const;
    Q_INVOKABLE bool matchesTitle(const QString &text,const QString &query,const QStringList &titles) const;
    QVariantList jobs() const;
    double continueAt() const {return lastPosition;}
    QString diagnosis() const {return playerReading;}
    QString status() const { return note; }
    QString filter() const { return category; }
    bool enabled() const { return installed("download"); }
    bool betaBuild() const;
    QString extensionStatus() const {return browserStatus;}
    QString extensionPath() const;
    Q_INVOKABLE bool syncExtension(bool manual=false);
    Q_INVOKABLE void openExtension();
    Q_INVOKABLE QVariantMap extensionInfo()const;
    Q_INVOKABLE bool copyExtensionPath();
    Q_INVOKABLE bool manageBrowserExtension(const QString &browser);
    Q_INVOKABLE bool prepareBrowserExtension(const QString &browser);
    QVariantList searchSites()const;
    Q_INVOKABLE void editSearchSites();
    QVariantList modules() const;
    QVariantMap artwork()const{return pictures;}
    Q_INVOKABLE bool installed(const QString &key) const {return active.contains(key);}
    Q_INVOKABLE QUrl modulePage(const QString &key) const;
    Q_INVOKABLE void toggleModule(const QString &key);
    Q_INVOKABLE void setModuleEnabled(const QString &key,bool enabled);
    Voice voice;
    bool light() const { return prefs.value("light",false).toBool(); }
    QVariantMap themeColors() const;
    Q_INVOKABLE bool setThemeColor(QString hex, bool custom);
    bool posters() const { return prefs.value("grid",true).toBool(); }
    Q_INVOKABLE void request(const QString &op,const QString &value,int index);
    Q_INVOKABLE void screeningConnect(QString nick,QString invite,QString address,int port,bool withVoice);
    Q_INVOKABLE void roomMenu(QString op);
    Q_INVOKABLE bool picture(bool channel,bool paste);
    Q_INVOKABLE void viewPicture(QString image);
    Q_INVOKABLE void action(const QString &key,int id=0);
    Q_INVOKABLE void search(const QString &words,bool download);
    Q_INVOKABLE void preference(const QString &key,bool value);
    bool smoke(const QString &path);
    bool smokeTransfer();
    void scan();
    void importBeta();
    QString clockReport;
    Q_INVOKABLE void networkClock();
    QString migrateBeta(const QString &source,bool identities,bool trust=false);
    void shell(QWindow *window);
    Q_INVOKABLE bool hideInTray();
    Q_INVOKABLE void shellOptions(QString op);
    Q_INVOKABLE void launchDemo(int guests);
    Q_INVOKABLE bool shortcutAvailable(int index) const;
    Q_INVOKABLE bool setKey(int index,int key,int modifiers);
    Q_INVOKABLE void threshold(double seconds);
    Q_INVOKABLE QStringList syncServers() const;
    Q_INVOKABLE void manageServer(QString address,bool remove);
    Q_INVOKABLE bool switchRoom(QString nick,QString invite,QString address,int port,bool withVoice);
    Q_INVOKABLE void uiValue(const QString &key,int value);
    Q_INVOKABLE void layoutValue(QString key,int v){if(key.startsWith("hall-")||key=="rail"||key=="libraryList"||key=="split"||key.startsWith("view-"))prefs.setValue("layout/"+key,v);}
    Q_INVOKABLE bool setting(QString key)const{return prefs.value(key,key=="webBridge").toBool();}
    void listenBookmarks(quint16 port=52522);
    quint16 bookmarkPort=0;
    Room room;
    WebPlayer web{room};
    Q_INVOKABLE QString preferenceText(const QString &key) const {return prefs.value(key).toString();}
    Q_INVOKABLE void saveName(const QString &name) {prefs.setValue("nickname",name.trimmed().left(20));emit updated();}
    Q_INVOKABLE bool autoMatch() const {return prefs.value("autoMatch",false).toBool();}
signals:
    void extensionChanged();
    void themeChanged();
    void playbackChanged();
    void toast(QString text,bool joined);
    void memberAlert(bool joined,QString name,QString scope);

    void artChanged();
    void titlesChanged();
    void searchSitesChanged();
    void resultsReady(QVariantList rows,QString message,bool waiting);
    void openDownloads();
    void modulesChanged();
    void updated();
    void downloadsChanged();
    void scanned();
    void showRoom();
private:
    QPointer<QWindow> primary;
    QObject *hotkeys=nullptr;
    QVariantList lastVoice,lastRoom;
    int lastChannel=-1;
    void applyKeys();
    void alerts(bool isVoice,QVariantMap state);
    QMap<int,QJsonObject> links;
    void readBookmarks();
    void addWebRows();
    void linkAction(int id,QString op);
    QJsonObject bookmark(QJsonObject request);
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
    QFutureWatcher<QString> sampling;
    PotTarget watching;
    Epoch playbackEpoch=std::make_shared<std::atomic_uint64_t>(0);
    QString progressKey;
    int failures=0;
    void trackPosition();
    QVariantMap pictures;
    QVariantMap titleRecords;
    int revision=0;
    QTimer titleRefresh;
    void rememberTitle(QVariantMap metadata);
    void indexTitles(QVariantList &rows)const;
    void editAliases(const QVariantMap &row);
    QString apiToken;
    QSet<QString> lookedUp;
    QMap<QString,QVariantMap> artQueue;
    QString focusedArt;
    QTimer artTimer;
    bool autoArtwork()const;
    void queueArtwork(QString key,QString title,QString year,bool animation,bool series);
    void nextArtwork();
    void retrieveArtwork(const QString &key,QVariantMap query,bool anime);
    void artMenu(const QString &key,int id);
    void imageSettings();
    void refreshPictures();
    void onlinePictures(QString key,QString title,bool interactive,bool bangumi);
    void storeImage(QString key,QString kind,QByteArray data,bool manual);
    QHash<QString,QPair<QString,QString>> inferred;
    void classifyWorks();
    QVariantMap decorate(QVariantMap row) const;
    void organizeSettings();
    void migrationWizard();
    void filingHistory();
    void deleteLocal(const QVariantMap &row,bool permanent);
    void cacheCleanup();
    void recordCacheLinks(const Filing &j);
    QString pairedCache(const QString &target,bool *unverified=nullptr) const;
    int seedingJob(const QString &path) const;
    bool fileInUse(const QString &path,bool allowSeed=false) const;
    QString planBlock(const Filing &job) const;
    void rememberFiling(const Filing &job,const QVariantMap &row);
    void fileMenu(const QVariantMap &row);
    void filePlans(QList<Filing> plans,bool ask=true);
    void nextFiling();
    void automaticFiling();
    void scanForNew();
    void importRoots();
    Filing plan(const QVariantMap &row,QString task={})const;
    void startHistory();
    void undoMove();
    void verifyDuplicates();
    QFutureWatcher<QSet<int>> verifier;
    QSet<int> duplicates;
    QFutureWatcher<QString> filing;
    QList<Filing> waiting;
    Filing current;
    QStringList pendingRoots;
    QString playingPath,filingNote;
    bool filingActive=false,paused=false;
    std::shared_ptr<std::atomic_bool> abortFile=std::make_shared<std::atomic_bool>(false);
    QTimer monitor;
    QSet<QString> stable, filingAttempts;
    QStringList present,active;
    void prepareModules();
    const QString home, helper;
    QString browserStatus;
    mutable QSettings prefs;
    QString note, category="全部影片", query, taskQuery;
    QVariantList library,visible;
    QFutureWatcher<ScanResult> watcher;
    QFutureWatcher<LaunchResult> player;
    QVariantMap opening;
    quint64 ticket=0;
    bool announcing=false;
    std::shared_ptr<std::atomic_bool> stop=std::make_shared<std::atomic_bool>(false);
    bool refresh=false, quitting=false;
    QMap<int,QJsonObject> tasks,retainedDownloads;
    void includeDownloadRoots(QStringList &roots) const;
    void markDownloadSources();
    void localVideoDeleted(const QString &path);
    bool downloadInUse(const QString &path) const;
    QMap<int,QProcess*> workers;
    QMap<int,bool> removals;
    QMap<int,QFutureWatcher<QString>*> cleaning;
    void removeJob(int id,bool clean);
    void finishRemoval(int id);
    void retired(int id,QString error);
    QString cleanupBlock(int id) const;
    bool attachTorrent(int id,const QByteArray &data);
    void stopWorker(int id,bool restart=false);
    void render();
    void filmMenu(int id);
    void play(QVariantMap item,bool announce=false,bool automatic=false);
    void publishCatalogue();
    void loadJobs();
    void addJob(bool magnet,QString source={},QString title={});
    bool setMediaRoot(const QString &path, const QString &watch);
    QString requireMediaRoot();
    static class QLineEdit *folderField(class QFormLayout &form,QString label,QString value);
    QNetworkAccessManager network;
    int generation=0, awaiting=0;
    QString lastSearch;
    void searchArtwork(const QString &value);
    QHash<QString,int> sourceRows;
    QSet<QString> fetchingTorrents;
    void tryTorrent(QStringList urls,QString source,QString title);
    QVariantList sources;
    QStringList notices;
    void cancelSearch();
    QNetworkReply *fetch(const QUrl &url,int limit,std::function<void(QByteArray,QString)> callback,QByteArray body={});
    void findResources(const QString &text);
    void jobMenu(int id);
    void startJob(int id);
    void readJob(int id);
    void saveJob(int id);
    void applyLimits();
    void downloadSettings(int id=0);
    void completeDownload(int id);
    void stopJob(int id);
    void chooseFiles(int id,QVariantList files,QProcess *owner);
    void saveRoot(const QString &path);
    void notify(const QString &s) { note=s; emit updated(); }
};
