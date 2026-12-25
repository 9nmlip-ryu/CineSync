#pragma once
#include <QApplication>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTemporaryFile>
#include <memory>

class AddonManager final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList providers READ providers NOTIFY providersChanged)
    Q_PROPERTY(QVariantList available READ available NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool inboxAuto READ inboxAuto WRITE setInboxAuto NOTIFY changed)
    Q_PROPERTY(bool cleanInbox READ cleanInbox WRITE setCleanInbox NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QStringList subscriptions READ subscriptions NOTIFY changed)
    Q_PROPERTY(QStringList removed READ removed NOTIFY changed)
    Q_PROPERTY(QStringList pending READ pending NOTIFY changed)
    Q_PROPERTY(QVariantList managed READ managed NOTIFY changed)
    Q_PROPERTY(QStringList updateIds READ updateIds NOTIFY changed)
    Q_PROPERTY(bool autoDownload READ autoDownload WRITE setAutoDownload NOTIFY changed)
    QMap<QString,QByteArray> offers;
    QString reinstall;
    void finishUpdates();
    void refreshOffers();
    bool tryPart(QUrl url,const QByteArray &header,bool silent,const QString &id);
    QPointer<QObject> host,service;
    QMap<QString,QString> bundles;
    QString mounted,liveId;
    QList<void *> pins;
    void (*attachService)(QObject *,QWindow *,QSystemTrayIcon *)=nullptr;
    bool park();
    bool activate(const QString &id,const QString &hash);
    void launch(const QString &id);
    void rest(const QString &id,const QJsonObject &doc);
    QObject *wakeWorkspace(const QString &id);
    QString restFile()const{return profile+"/library-rest.json";}
    QPointer<QObject> standIn;
    QString profile,base,notice;
    QSettings settings;
    QQmlApplicationEngine &engine;
    bool isolated,working=false;
    QPointer<QWindow> window;
    QPointer<QSystemTrayIcon> tray;
    using Check=int(*)(QObject *,QApplication *);
    struct Loaded {
        QString id,digest;
        QObject *plugin;
        Check verify;
        QString label,glyph;
    };
    QList<Loaded> live;
    QStringList forgotten,updates,queue,summary;
    bool background=false;
    QMap<QString,QUrl> sources;
    QNetworkAccessManager *network;
    void say(QString message,bool running=false);
    void request(QUrl url,QByteArray expected={},bool silent=false,QString requiredId={});
    void next();
    void restoreSources();
    void restore();
    bool mount(QString id,QString name,bool wake=false);
    int slotIndex(const QString &)const;
    friend struct LocalPackageChecks;
    QString packageDir,inbox;
    bool importingLocal=false;
    bool installLocal(QString path,const QByteArray &header,bool clean);
    void finishLocal();
    void scanInbox();
    bool importFile(QString path,QByteArray expected={},bool confirmed=false);
    QObject *find(const QString &id)const;
public:
    AddonManager(QString dir,QQmlApplicationEngine &qml,bool test,QNetworkAccessManager *transport=nullptr);
    ~AddonManager() override;
    QVariantList managed()const;
    Q_INVOKABLE bool manage(QString id,QString op);
    bool stage(const QString &file){return isolated&&importFile(file);}
    void bootstrap(QObject *,QString);
    // Whether a workspace module is loaded together with the program.
    Q_INVOKABLE void followStart(QString id,bool on);
    void attach(QWindow *,QSystemTrayIcon *);
    int check(QApplication &,const QString &path);
    static void releaseTestImage();
    QVariantList providers()const;
    QVariantList available()const;
    QString status()const{return notice;}
    bool busy()const{return working;}
    QStringList subscriptions()const{return sources.keys();}
    QStringList removed()const{return forgotten;}
    QStringList pending()const{return updates;}
    QStringList updateIds()const{return offers.keys();}
    bool autoDownload()const{return settings.value("policy/download",true).toBool();}
    void setAutoDownload(bool on){settings.setValue("policy/download",on);emit changed();}
    Q_INVOKABLE void checkBackground();
    bool inboxAuto()const{return settings.value("drop/authorized",false).toBool();}
    bool cleanInbox()const{return settings.value("drop/clean",false).toBool();}
    void setInboxAuto(bool on){settings.setValue("drop/authorized",on);emit changed();}
    void setCleanInbox(bool on){settings.setValue("drop/clean",on);emit changed();}
    Q_INVOKABLE void openInbox();
    Q_INVOKABLE void openFile();
    Q_INVOKABLE void subscribe();
    Q_INVOKABLE void refresh(QString id);
    Q_INVOKABLE void forget(QString id);
    Q_INVOKABLE bool wake(QString id);
    Q_INVOKABLE void startup(QString id,bool lazy);
    Q_INVOKABLE void panelAction(QString id,bool install,bool on);
    Q_INVOKABLE void unsubscribe(QString id);
    Q_INVOKABLE void restoreSubscription(QString id);
signals:
    void changed();
    void providersChanged();
};
