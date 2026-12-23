#pragma once
#include <QObject>
#include <QVariant>
#include <QSet>
#include <QPointer>
#include <QTimer>
#include <QNetworkReply>
#include <QJSEngine>

class Library;

class Tracker final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
public:
    explicit Tracker(Library *);
    // Shared Releases.js parser. No tracking rule or download state is involved.
    QVariantMap decode(QString name,QString author={},QString category={})const;
    QVariantMap state()const;
    bool working()const{return pending>0;}
    void start();
    void indexed(bool success){scanned=success;}
    void cancel();
    Q_INVOKABLE bool open(int fileId);
    Q_INVOKABLE bool select(QString key);
    Q_INVOKABLE void save(QVariantMap options);
    Q_INVOKABLE void enable(QString key,bool on);
    Q_INVOKABLE void remove(QString key);
    Q_INVOKABLE void lookup(QVariantMap options);
    Q_INVOKABLE void queue(QVariantList indexes);
    Q_INVOKABLE void close();
    void poll();
    void reconcile();
    Q_INVOKABLE void undoVersion(QString rule,int episode);
    Q_INVOKABLE void confirmResume(QString rule,int episode);
    Q_INVOKABLE void batchCheck();
    Q_INVOKABLE void ignore(int index);
    QVariantMap currentFile(const QVariantMap &rule,int episode)const;
    static QJsonArray safeSelection(const QVariantList &files,int episode);
signals:
    void changed();
private:
    Library *lib;
    mutable QJSEngine engine;
    QJSValue parse;
    QTimer timer;
    QVariantMap selected,job,plan;
    QVariantList offers,raw;
    QList<QPointer<QNetworkReply>> requests;
    int serial=0,pending=0,succeeded=0,added=0,errors=0;
    bool automatic=false,panel=false,scanned=false;
    QString message;
    QSet<int> reserved;
    QVariantMap optionsFor(QVariantMap opts)const;
    QVariantMap saved(QString key)const;
    void store(QVariantMap rule);
    QStringList keys()const;
    QSet<int> occupied(const QVariantMap &rule,bool tasks)const;
    bool allowed()const;
    void search(QVariantMap rule,bool background);
    void finishSearch();
    void enqueue(QVariantList indexes);
    void submit(QVariantMap item,QString torrentPath={});
    void done(QString note);
    void notify();
};
