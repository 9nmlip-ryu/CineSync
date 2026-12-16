#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QTimer>
#include <QUuid>
#include <windows.h>

namespace upgrade {
inline QString eventName(const QString &nonce){
    return "Local\\CineSync-Ready-"+nonce;
}
// The old client only launches the path returned by the signed installer.
// The child receives a random event name, never a path to execute on failure.
inline bool launch(const QString &path,int timeout=30000,bool testing=false){
    QString nonce=QUuid::createUuid().toString(QUuid::Id128);
    auto name=eventName(nonce).toStdWString();
    HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,name.c_str());
    if(!ready)return false;
    auto exe=QDir::toNativeSeparators(path).toStdWString();
    auto args=L"\""+exe+L"\" --upgrade-start "+nonce.toStdWString();
    if(testing)args+=L" --probe-child";
    PROCESS_INFORMATION child{};
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    bool ok=false;
    if(CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&child)){
        HANDLE watches[]={child.hProcess,ready};
        DWORD result=WaitForMultipleObjects(2,watches,FALSE,timeout);
        ok=result==WAIT_OBJECT_0+1;
        if(result==WAIT_TIMEOUT){
            // Only the specific child we created can be stopped.
            if(WaitForSingleObject(ready,0)==WAIT_OBJECT_0)ok=true;
            else if(TerminateProcess(child.hProcess,12))WaitForSingleObject(child.hProcess,2500);
        }
        CloseHandle(child.hThread);CloseHandle(child.hProcess);
    }
    CloseHandle(ready);return ok;
}
inline void acknowledge(int delay=2500){
    auto args=QCoreApplication::arguments();
    if(args.value(1)!="--upgrade-start")return;
    auto nonce=args.value(2);
    if(nonce.size()!=32||QByteArray::fromHex(nonce.toLatin1()).toHex()!=nonce.toLatin1())return;
    QTimer::singleShot(delay,QCoreApplication::instance(),[nonce]{
        auto name=eventName(nonce).toStdWString();
        auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,name.c_str());
        if(event){SetEvent(event);CloseHandle(event);}
    });
}
}
