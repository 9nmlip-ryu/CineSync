#pragma once
#include <QObject>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSettings>
#include <QQueue>
#include <QUrl>
#include <functional>

class ModuleStore final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool hasSource READ hasSource NOTIFY changed)
public:
    explicit ModuleStore(const QString &profile,QString seedDir={});
    ~ModuleStore() override;
    QString status()const{return message;}
    bool busy()const{return working;}
    double progress()const{return fraction;}
    bool automatic()const{return config.value("modules/automatic",false).toBool();}
    bool hasSource()const{return !config.value("modules/source").toString().isEmpty();}
    void setAutomatic(bool on);
    QString directory(const QString &id)const{return paths.value(id);}
    bool enabled(const QString &id)const{return active.contains(id);}
    QVariantList rows()const;
    void toggle(QString id);
    QString label(const QString &id)const;
    Q_INVOKABLE void configure();
    Q_INVOKABLE void check(bool automatic=false);
    Q_INVOKABLE void installFile();
    Q_INVOKABLE void update(QString id);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void rollback(QString id);
    bool setSource(QUrl url);
    bool importPackage(const QString &file);
    static QString platform();
    bool verifyTool()const;
signals:
    void changed();
    void progressChanged();
private:
    struct Package { QString path,version,label,hash; };
    QSettings config;
    QString root,seeds,message;
    bool modular=false,working=false,cancelled=false;
    double fraction=0;
    QMap<QString,QString> paths;
    QMap<QString,Package> current,next;
    QSet<QString> active;
    QJsonObject remote;
    QQueue<QString> queue;
    QStringList requested;
    QNetworkAccessManager net;
    QPointer<class QNetworkReply> reply;
    bool wanted(const QString &)const;
    bool bundled(const QString &)const;
    bool canInstall(const QString &)const;
    QStringList ids()const;
    Package readInstalled(const QString &id,const QString &hash)const;
    Package unpack(const QByteArray &bytes,const QString &id={});
    void record(QString id,const Package &pkg);
    void finish(const QString &text);
    void downloadNext();
    void request(const QString &file,int limit,std::function<void(const QByteArray &)> done);
    void begin();
    void activate();
    void persist();
};
