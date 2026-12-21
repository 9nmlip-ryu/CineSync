#pragma once
#include "room.h"
#include <QTimer>
#include <QtWebSockets/QWebSocketServer>
#include <QtWebSockets/QWebSocket>

class WebPlayer final: public QObject {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool selected READ selected NOTIFY changed)
    // The browser extension is connected to the local bridge.
    Q_PROPERTY(bool linked READ linked NOTIFY changed)
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY changed)
    Q_PROPERTY(QString extensionBrowser READ extensionBrowser NOTIFY changed)
    Q_PROPERTY(QString extensionVersion READ extensionVersion NOTIFY changed)
public:
    explicit WebPlayer(Room &room);
    ~WebPlayer() override;
    QString status()const{return note;}
    bool enabled()const{return server.isListening();}
    bool selected()const{return waitingForTab||!bound.isEmpty();}
    bool linked()const{return !peer.isNull();}
    bool interrupted()const{return lostSelection;}
    QString extensionBrowser()const{return browserName;}
    QString extensionVersion()const{return browserVersion;}
    Q_INVOKABLE void enable(bool on);
    Q_INVOKABLE void selectBrowser(bool on);
    Q_INVOKABLE void release();
    quint16 listenPort()const{return server.serverPort();}
    void listen(quint16 port);
    std::function<QString(QString,QString,bool)> enterRoom;
signals:
    void changed();
private:
    Room &room;
    QTimer frameDeadline;
    QWebSocketServer server{"CineSync",QWebSocketServer::NonSecureMode};
    QPointer<QWebSocket> peer;
    QString browserVersion,browserName;
    QString note="浏览器扩展未连接",bound,frame,pendingTab;
    bool waitingForTab=false,lostSelection=false;
    quint64 waitingGeneration=0;
    void bindTab(QString tab);
    void accept();
    void receive(QWebSocket *socket,const QString &data);
    void send(const QJsonObject &message);
    void sync();
};
