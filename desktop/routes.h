#pragma once
#include <QTcpSocket>
#include <QJsonObject>
#include <functional>

QStringList invitationAddresses(const QUrl &url);
bool tailAddress(const QHostAddress &ip);
QString peerPath(const QJsonObject &data,const QString &address);
using RouteReady=std::function<void(QTcpSocket *,QString,bool)>;
QObject *startRace(QObject *owner,const QStringList &addresses,quint16 port,const QString &key,RouteReady finish);
