#pragma once
#include <QObject>
#include <QString>
class QQmlApplicationEngine;
class QWindow;
class QSystemTrayIcon;
namespace CineSync::Sdk {
inline constexpr int serviceApi=2;
using Create=QObject *(*)(const QString *data,const QString *package,QQmlApplicationEngine *engine,QObject *services,bool offline);
using Attach=void (*)(QObject *,QWindow *,QSystemTrayIcon *);
}
