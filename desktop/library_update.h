#pragma once
#include <QObject>
#include <QMap>
#include <QSettings>
#include <QNetworkAccessManager>
#include <QJsonObject>

class LibraryUpdate final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString offer READ offer NOTIFY changed)
    Q_PROPERTY(bool pending READ pending NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    LibraryUpdate(QString profile,bool enabled,QObject *parent=nullptr,QNetworkAccessManager *mock=nullptr);
    QString version()const{return current;}
    QString status()const{return note;}
    bool busy()const{return working;}
    QString offer()const{return update.value("version").toString();}
    bool pending()const{return staged;}
    const QMap<QString,QByteArray> &assets()const{return files;}
    Q_INVOKABLE void check();
    Q_INVOKABLE void install();
    Q_INVOKABLE void loaded();
    Q_INVOKABLE void failed();
signals:
    void changed();
private:
    QString dir,current,note,trial;
    QSettings state;
    QNetworkAccessManager *net;
    bool working=false,staged=false;
    QMap<QString,QByteArray> files;
    QJsonObject update;
    void request(bool package);
    void say(QString message,bool active=false);
    void receive(QByteArray bytes,bool package);
    bool activate(QString digest);
};
