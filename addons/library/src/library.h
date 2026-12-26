#pragma once
#include <QObject>
#include <functional>
#include <QUrl>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QVariant>
#include <QSettings>
#include <QFutureWatcher>
#include <QJsonObject>
#include <memory>
#include <atomic>
#include "organize.h"
#include "platform_paths.h"
#include <QJsonObject>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QNetworkReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
void classifyFiles(QVariantList &rows);
struct ScanResult {
    QVariantList rows;
    QString error;
    int reused=0, inspected=0;
    QStringList directories;
    QVariantList raw;
    int retained=0;
    QStringList offline;
    QStringList nonVideoRoots;
    bool unchanged=false;
    // Known to the last scan and not there any more. Only asked for by a first, complete scan.
    QVariantList lost;
};
ScanResult indexMovies(const QString &database, const QStringList &roots,
                       const std::shared_ptr<std::atomic_bool> &stop);
ScanResult indexChanged(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop,
                        const QStringList &changes,const QVariantList &raw,const QStringList &dirs);
ScanResult scanProgress(const QString &database,const QStringList &roots,const std::shared_ptr<std::atomic_bool> &stop,
                        const QStringList &changes,const QVariantList &raw,const QStringList &dirs,const std::shared_ptr<std::atomic_int> &progress);
ScanResult scanForImport(const QString &source,bool recursive,const std::shared_ptr<std::atomic_bool> &stop);
class Tracker;
class Captions;
class Diary;
class Covers;
class Frames;
class Archive;
class Downloads;
namespace platform {inline constexpr auto worker="/CineSyncTransfer.exe";}
QVariantMap oneMovie(const QString &path);
class Library final : public QObject {
    friend class Tracker;
    Tracker *tracker;
    friend class Captions;
    Captions *subs;
    friend class Diary;
    friend class Season;
    friend class Covers;
    friend class Frames;
    friend class Archive;
    friend class Downloads;
    Diary *journal;
    Covers *posterDesk;
    Frames *frameDesk;
    Archive *past;
    Downloads *downloadDesk;
    Q_OBJECT
    Q_PROPERTY(QObject *tracking READ tracking CONSTANT)
    Q_PROPERTY(QObject *covers READ covers CONSTANT)
    Q_PROPERTY(QObject *frames READ frames CONSTANT)
    Q_PROPERTY(QObject *archive READ archive CONSTANT)
    Q_PROPERTY(QObject *downloads READ downloads CONSTANT)
    Q_PROPERTY(QObject *captions READ captionService CONSTANT)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)
    Q_PROPERTY(QString undoKey READ undoKey NOTIFY undoChanged)
    Q_PROPERTY(QObject *diary READ diary CONSTANT)
    Q_PROPERTY(bool hasDirectories READ hasDirectories NOTIFY updated)
    Q_PROPERTY(int directoryCount READ directoryCount NOTIFY updated)
    int directoryCount()const{return prefs.value("roots").toStringList().size();}
    bool hasDirectories()const{return !prefs.value("roots").toStringList().isEmpty();}
    Q_PROPERTY(QVariantList homeRows READ homeRows NOTIFY homeRowsChanged)
    QVariantList homeRows()const{return homeCatalogue;}
    Q_PROPERTY(QVariantList movies READ movies NOTIFY moviesChanged)
    Q_PROPERTY(QVariantList aliases READ aliases CONSTANT)
    Q_PROPERTY(int titleRevision READ titleRevision NOTIFY titlesChanged)
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY downloadsChanged)
    Q_PROPERTY(QVariantMap transferStatus READ transferStatus NOTIFY downloadsChanged)
    Q_PROPERTY(QVariantMap railActivity READ railActivity NOTIFY railActivityChanged)
    Q_PROPERTY(QString status READ status NOTIFY updated)
    // Something is being read, recognised or looked for, and `status` says what.
    Q_PROPERTY(bool working READ working NOTIFY updated)
    Q_PROPERTY(QString filter READ filter NOTIFY updated)
    Q_PROPERTY(bool enabled READ enabled NOTIFY updated)
    Q_PROPERTY(QString runMode READ runMode NOTIFY policyChanged)
    Q_PROPERTY(bool backgroundTransfers READ backgroundTransfers NOTIFY policyChanged)
    Q_PROPERTY(bool scanOnStartup READ scanOnStartup NOTIFY policyChanged)
    Q_PROPERTY(bool posters READ posters NOTIFY updated)
    Q_PROPERTY(QVariantMap artwork READ artwork NOTIFY artChanged)
    Q_PROPERTY(QVariantMap watchStates READ watchStates NOTIFY statesChanged)
    // One view model for the page and the list in the side bar. Whoever is shown first makes it.
    Q_PROPERTY(QObject *shelf MEMBER sharedShelf NOTIFY shelfChanged)
    Q_PROPERTY(QUrl sideList READ sideList CONSTANT)
    Q_PROPERTY(QVariantList searchSites READ searchSites NOTIFY searchSitesChanged)
public:

    Library(const QString &directory,const QString &worker,QObject *services=nullptr,
            std::unique_ptr<QNetworkAccessManager> transport={});
    ~Library() override;
    QObject *tracking()const;
    QObject *diary()const;
    void chineseWords(const QStringList &ids,bool series,const QString &have,std::function<void(QString text,bool complete,QString article)> done);
    QObject *covers()const;
    QObject *frames()const;
    QObject *archive()const;
    QObject *downloads()const;
    QVariantMap railActivity() const;
    Q_INVOKABLE void popupMenu();
    Q_INVOKABLE void activate(bool offline=false);
    Q_INVOKABLE bool quiesce();
    QString runMode()const{return prefs.value("policy/runMode","tasks").toString();}
    bool backgroundTransfers()const{return prefs.value("policy/backgroundTransfers",true).toBool();}
    bool scanOnStartup()const{return prefs.value("policy/scanOnStartup",true).toBool();}
    Q_INVOKABLE void setRunMode(QString mode);
    Q_INVOKABLE void setForeground(bool visible);
    Q_INVOKABLE void eventFromHost(QString topic,QVariantMap data);
    Q_PROPERTY(QUrl page READ page CONSTANT)
    Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)
    Q_PROPERTY(QUrl settingsPage READ settingsPage CONSTANT)
    Q_PROPERTY(QString diagnostics READ diagnostics CONSTANT)
    QString diagnostics()const{return !enabled()?"未启用":QFileInfo(helper+platform::worker).isFile()?"下载组件可用":"未找到下载组件";}
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    QUrl page()const{return QUrl("qrc:/Panel.qml");}
    QUrl homeCard()const{return QUrl("qrc:/addons/library/home/LibraryCard.qml");}
    // The part of the module that stands in the side bar of the shell.
    QUrl sideList()const{return QUrl("qrc:/SideList.qml");}
    QUrl settingsPage()const{return QUrl("qrc:/LibrarySettings.qml");}
    QString label()const{return QStringLiteral("影视库");}
    QString version()const{return QStringLiteral(LIBRARY_VERSION);}
    Q_INVOKABLE QString preferenceText(QString key)const{return prefs.value(key).toString();}
    Q_INVOKABLE void resizeList(int width){prefs.setValue("layout/libraryList",width);}
    QVariant call(QString op,QVariantMap args={}) const;
    QVariant state(QString name)const{return call("state").toMap().value(name);}
    QObject *captionService() const;
    QVariantList movies() const { return visible; }
    QVariantList aliases() const;
    int titleRevision()const{return revision;}
    Q_INVOKABLE QVariantList resolveTitles(const QVariantList &titles) const;
    Q_INVOKABLE QVariantList resolveSearchTitles(const QVariantList &titles,const QString &query) const;
    Q_INVOKABLE bool matchesTitle(const QString &text,const QString &query,const QStringList &titles) const;
    QVariantList jobs() const;
    QString status() const { return note; }
    bool working() const { return (watcher.isRunning()&&!quietScan)||verifier.isRunning()||filingActive||pictureHunt; }
    QString filter() const { return category; }
    bool enabled() const { return installed("download"); }
    QVariantList searchSites()const;
    Q_INVOKABLE void editSearchSites();
    // Sources of the search. What is wrong comes back in words, or nothing.
    Q_INVOKABLE void useSite(const QString &name,bool on);
    Q_INVOKABLE QString storeSite(const QString &old,const QVariantMap &site);
    Q_INVOKABLE void dropSite(const QString &name);
    Q_INVOKABLE void browseSite(const QString &name,const QString &query);
    // {asked: [names], failed: {name: reason}} of the last search.
    Q_INVOKABLE QVariantMap searchState()const;
    // Short lists of words the pages keep: "recent" searches and own "tags".
    Q_INVOKABLE QStringList words(const QString &list)const;
    Q_INVOKABLE void keepWords(const QString &list,const QStringList &words);
    QVariantMap artwork()const{return pictures;}
    Q_INVOKABLE QVariantMap aboutOf(const QString &key)const;
    Q_INVOKABLE void needAbout(const QString &key,bool force=false);
    QVariantMap watchStates()const;
    Q_INVOKABLE void setWatchState(const QString &key,const QString &state);
    Q_INVOKABLE void markWork(const QString &key,bool seen);
    Q_INVOKABLE void hideWork(const QString &key);
    Q_INVOKABLE bool installed(const QString &key) const {return active.contains(key);}
    Q_INVOKABLE QUrl modulePage(const QString &key)const;
    Q_INVOKABLE QByteArray sanitizeShare(QString path){
        QProcess p;p.start(helper+platform::worker,QStringList{});
        p.write(QJsonDocument(QJsonObject{{"share",path}}).toJson(QJsonDocument::Compact)+"\n");p.closeWriteChannel();
        if(!p.waitForFinished(8000)||p.exitCode()||p.exitStatus()!=QProcess::NormalExit)return {};
        return p.readAllStandardOutput();
    }
    bool posters() const { return prefs.value("grid",true).toBool(); }
    Q_INVOKABLE void request(const QString &op,const QString &value,int index);
    QString undoText()const{return undoStack.isEmpty()?QString{}:undoStack.last().text;}
    QString undoKey()const{return undoStack.isEmpty()?QString{}:undoStack.last().key;}
    Q_INVOKABLE void undoRemoval();
    Q_INVOKABLE bool importDrop(const QList<QUrl> &urls);
    Q_INVOKABLE void webPart(int id,QString url,QString action);
    Q_INVOKABLE void markWeb(int id,int season,int episode);
    Q_INVOKABLE void action(const QString &key,int id=0);
    Q_INVOKABLE void search(const QString &words,bool download);
    Q_INVOKABLE void preference(const QString &key,bool value);
    // Makes the shared view model for a view that is shown first. It belongs to no view: one
    // made in the QML of the page would stop working with the page, which rests after a minute.
    Q_INVOKABLE QObject *needShelf(QObject *view);
    bool smoke(const QString &path);
    bool smokeTransfer();
    void scan();
    Q_INVOKABLE bool setting(QString key)const{return prefs.value(key,key=="webBridge"||key=="search/translate").toBool();}
    void listenBookmarks(quint16 port=52522);
    quint16 bookmarkPort=0;
    Q_INVOKABLE bool autoMatch() const {return prefs.value("autoMatch",false).toBool();}
signals:
    void undoChanged();
    void toast(QString text,bool joined);
    void artChanged();
    void aboutChanged(QString key);
    void statesChanged();
    void shelfChanged();
    void titlesChanged();
    void searchSitesChanged();
    void resultsReady(QVariantList rows,QString message,bool waiting);
    void openDownloads();
    void updated();
    void moviesChanged();
    void homeRowsChanged();
    void downloadsChanged();
    void railActivityChanged();
    void policyChanged();
    void scanned();
    void showRoom();
private:

    QPointer<QObject> host;
    bool started=false,draining=false;
    bool foreground=false,opened=false,scannedOnOpen=false,listening=false;
    bool transfersHeld()const{return !foreground&&(!backgroundTransfers()||(!opened&&runMode()=="demand"));}
    void applyActivity();
    QFutureWatcher<QVariantMap> preparing;
    QStringList active;
    QMap<int,QJsonObject> links;
    QMap<QString,QJsonObject> webBatches;
    bool storeWeb(int id,QJsonObject item);
    void readBookmarks();
    void addWebRows();
    void linkAction(int id,QString op);
    QJsonObject bookmark(QJsonObject request);
    QVariantMap pictures;
    QObject *sharedShelf=nullptr;
    // Descriptions by work, read once, and the catalogue numbers of search results.
    mutable QHash<QString,QVariantMap> abouts;
    QHash<QString,QString> sourceIds;
    QSet<QString> askingAbout;
    QHash<QString,qint64> aboutTried;
    QString aboutFile(const QString &key)const;
    QStringList knownIds(const QString &key)const;
    mutable QVariantMap states;
    mutable bool statesReady=false;
    QVariantMap titleRecords;
    int revision=0;
    QTimer titleRefresh;
    int undoId=0;
    struct UndoEntry {int id;QString text;std::function<bool()> restore;QString key;};
    QList<UndoEntry> undoStack;
    void offerUndo(QString text,std::function<bool()> restore,int timeout=10000,QString key="撤销");
    QMap<QString,QVariantMap> identityQueue;
    bool identityBusy=false;
    bool canResolveIdentity()const;
    void queueIdentities();
    void resolveNextIdentity();
    void endIdentity(const QString &key,const QVariantMap &info,bool cache);
    void rememberTitle(QVariantMap metadata);
    void indexTitles(QVariantList &rows)const;
    void linkExtras(QVariantList &rows)const;
    void editAliases(const QVariantMap &row);
    void correctWork(const QVariantMap &row);
    bool confirmVersion(const QString &title);
    QString apiToken;
    QSet<QString> lookedUp;
    QMap<QString,QVariantMap> artQueue;
    QString focusedArt;
    QTimer artTimer;
    bool autoArtwork()const;
    void queueArtwork(QString key,QString title,QString year,bool animation,bool series,QString providerId={});
    void nextArtwork();
    int recognitionGeneration=0;
    bool recognizing=false,quietScan=false,pictureHunt=false;
    void recognize(QString mode,QString single={});
    void localArtwork(QString key,QVariantMap query,std::shared_ptr<int> batch={});
    void fetchLocalImage(QString key,QString stamp,QString kind,QStringList urls,QStringList sources,int attempt=0,std::shared_ptr<int> batch={});
    void retrieveArtwork(const QString &key,QVariantMap query,bool anime);
    void artMenu(const QString &key,int id);
    void imageSettings();
    void refreshPictures();
    void onlinePictures(QString key,QString title,bool interactive,bool bangumi,QString ref={});
    void storeImage(QString key,QString kind,QByteArray data,bool manual);
    QHash<QString,QPair<QString,QString>> inferred;
    void classifyWorks(QHash<int,QVariantMap> *prepared=nullptr);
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
    void automaticFiling(const QStringList &nonVideoRoots={},bool unchanged=false);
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
    QTimer monitor,changeDelay;
    QFileSystemWatcher directoryChanges;
    void watchFolders(const QStringList &dirs);
    void scanFolders(QStringList dirs,bool periodic=false);
    QSet<QString> changedFolders;
    QStringList indexedRoots,indexedDirs,offlineRoots;
    bool refreshAvailability();
    QVariantList indexedRows,lostRows;
    QSet<QString> stable, filingAttempts;
    const QString home, helper;
    mutable QSettings prefs;
    QString note, category="全部影片", query, taskQuery;
    QVariantList library,visible,homeCatalogue;
    QFutureWatcher<ScanResult> watcher;
    QTimer progressTick;
    QVariantMap opening;
    // Bind positions to the row selected at open time, never to a later
    // occupant of the same filesystem path.
    QVariantMap recording;
    std::shared_ptr<std::atomic_bool> stop=std::make_shared<std::atomic_bool>(false);
    bool refresh=false, quitting=false;
    QMap<int,QJsonObject> tasks,retainedDownloads;
    // Previously verified files stay visible during a read-only recheck.
    // This never grants permission to file, delete or seed them.
    static bool visibleStaged(const QJsonObject &job){
        return job["staged"].toBool()&&(job["complete"].toBool()||job["pendingRecheck"].toBool());
    }
    void includeDownloadRoots(QStringList &roots) const;
    void markDownloadSources();
    void localVideoDeleted(const QString &path);
    bool downloadInUse(const QString &path) const;
    QMap<int,QProcess*> workers;
    // Requested order includes running downloads and seeds. A user pause removes the id.
    QList<int> transferOrder;
    QHash<int,qint64> probeAfter;
    QHash<int,QPair<int,int>> deferredCounters;
    bool queuePaused=false,dispatching=false,offlineTransfers=false;
    QVariantMap transferStatus() const;
    int activeLimit() const;
    void saveTransferOrder();
    void dispatchTransfers();
    void launchJob(int id);
    void pauseQueue(bool pause);
    void moveQueued(int id,int direction);
    bool checkpointFailed=false;
    QSet<int> transferAlerts;
    QMap<int,bool> removals;
    QMap<int,QFutureWatcher<QString>*> cleaning;
    void removeJob(int id,bool clean);
    // The same without a question and without a word about it.
    void dismiss(int id,bool clean);
    QSet<int> quiet;
    QHash<QString,QString> siteOf;   // where a release was found, by its identity
    void finishRemoval(int id);
    void retired(int id,QString error);
    QString cleanupBlock(int id) const;
    bool attachTorrent(int id,const QByteArray &data);
    void stopWorker(int id,bool restart=false,bool retain=false);
    struct ViewRow {
        QVariantMap source,view,match,home;
        QString text;
        QStringList aliases;
        bool later=false;
    };
    QHash<int,ViewRow> viewRows;
    QList<int> viewOrder;
    quint64 rowRevision=0;
    void filterRows();
    void render(bool incremental=false);
    void filmMenu(int id,QString scope="version",QString group={});
    void play(QVariantMap item,bool announce=false,bool automatic=false);
    bool hasDownloadSpace(int id,qint64 total,bool sameSelection=true)const;
    void updatePlaybackRows(const QString &path);
    void loadJobs();
    void addJob(bool magnet,QString source={},QString title={},QString episodeKey={},QString fallbackMagnet={},int searchTicket=-1);
    bool setMediaRoot(const QString &path, const QString &watch);
    QString requireMediaRoot();
    static class QLineEdit *folderField(class QFormLayout &form,QString label,QString value);
    const bool injectedNetwork;
    bool observingNetwork=false;
    std::unique_ptr<QNetworkAccessManager> network;
    int generation=0, awaiting=0;
    struct SearchBatch;
    std::shared_ptr<SearchBatch> searchBatch;
    QHash<QString,QStringList> movieTranslations;
    void sendTerms(bool translated=false,QString only={});
    void finishSearchRequest();
    void publishSearch();
    void mergeResults(const QVariantList &items);
    QTimer searchRefresh;
    QString lastSearch;
    void searchArtwork(const QString &value);
    QHash<QString,int> sourceRows;
    QSet<QString> fetchingTorrents;
    int torrentTicket=0;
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
