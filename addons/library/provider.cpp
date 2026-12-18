#include "native_provider.h"
#include "library.h"
#include <QQmlApplicationEngine>
#include <QSystemTrayIcon>
#include <QWindow>
bool prepareProfile(QString);
extern "C" __declspec(dllexport) QObject *cineCreateV2(const QString *data,const QString *package,QQmlApplicationEngine *,QObject *host,bool){
    try{if(!prepareProfile(*data))return nullptr;return new Library(*data,*package+"/addon/worker",host);}catch(...){return nullptr;}
}
extern "C" __declspec(dllexport) void cineAttachV1(QObject *,QWindow *,QSystemTrayIcon *){}
extern "C" __declspec(dllexport) int cineCheckV1(QObject *obj,QApplication *){return obj?0:1;}
static_assert(std::is_same_v<decltype(&cineCreateV2),CineSync::Sdk::Create>);
static_assert(std::is_same_v<decltype(&cineAttachV1),CineSync::Sdk::Attach>);
