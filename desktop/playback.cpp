#include "desktop.h"

#include <QCoreApplication>
#include <QDir>
#include <QThread>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QDateTime>
#include <QCryptographicHash>
#include <windows.h>

QString locatePlayer(const QString &configured) {
    if (QFileInfo(configured).isFile()) return configured;
    const QStringList roots={qEnvironmentVariable("ProgramFiles"),qEnvironmentVariable("ProgramFiles(x86)"),
                             QDir(QCoreApplication::applicationDirPath()).rootPath()+"Program Files"};
    for (auto drive: QDir::drives()) {
        if (GetDriveTypeW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(drive.absoluteFilePath()).utf16()))!=DRIVE_FIXED)
            continue;
        for (const auto &name : {"PotPlayerMini64.exe","PotPlayerMini.exe"}) {
            auto path=drive.absoluteFilePath()+"Program Files/DAUM/PotPlayer/"+name;
            if (QFileInfo(path).isFile()) return path;
        }
    }
    for (const auto &root : roots) {
        if (root.isEmpty()) continue;
        for (const auto &name : {"PotPlayerMini64.exe","PotPlayerMini.exe"}) {
            auto path=QDir(root).filePath(QString("DAUM/PotPlayer/")+name);
            if (QFileInfo(path).isFile()) return path;
        }
    }
    return {};
}

static constexpr UINT fileRequest=0x6020;
static LRESULT CALLBACK receive(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_COPYDATA && lp) {
        auto data=reinterpret_cast<COPYDATASTRUCT*>(lp);
        auto value=reinterpret_cast<QString*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if (value && data->dwData==fileRequest && data->lpData && data->cbData>0 && data->cbData<=65536) {
            auto bytes=QByteArray(static_cast<char*>(data->lpData),data->cbData);
            if (bytes.size()>=4 && bytes.at(1)==0 && bytes.at(3)==0)
                *value=QString::fromUtf16(reinterpret_cast<const char16_t*>(bytes.constData()),bytes.size()/2);
            else *value=QString::fromUtf8(bytes);
            *value=value->section(QChar(0),0,0);
            return TRUE;
        }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

static QString queryPath(HWND reply,HWND hwnd,QString &actual) {
    actual.clear();
    DWORD_PTR out=0;
    if(!SendMessageTimeoutW(hwnd,WM_USER,fileRequest,reinterpret_cast<LPARAM>(reply),
                            SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,400,&out))return {};
    MSG msg;
    while (PeekMessageW(&msg,reply,0,0,PM_REMOVE)) DispatchMessageW(&msg);
    return QDir::fromNativeSeparators(actual);
}
static HWND receiver(QString &actual) {
    WNDCLASSW wc{};
    wc.lpfnWndProc=receive;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"CineSyncNativePotReply";
    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,nullptr);
    if (hwnd) SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&actual));
    return hwnd;
}
QString playerTitle(quintptr window){
    if(!window)return {};
    wchar_t text[1024]={};
    int n=GetWindowTextW(reinterpret_cast<HWND>(window),text,1024);
    return QString::fromWCharArray(text,n);
}
QList<PotTarget> openPlayers(){
    QList<PotTarget> result;
    QString actual;HWND reply=receiver(actual);if(!reply)return {};
    for(auto name:{L"PotPlayer64",L"PotPlayer",L"PotPlayerMini64",L"PotPlayerMini"}){
        HWND hwnd=nullptr;
        while((hwnd=FindWindowExW(nullptr,hwnd,name,nullptr))&&result.size()<12){
            auto path=queryPath(reply,hwnd,actual);
            if(path.size()>3&&path[1]==':'&&QFileInfo(path).isFile())
                result.append({reinterpret_cast<quintptr>(hwnd),path});
        }
    }
    DestroyWindow(reply);return result;
}
// Marks a player window as opened by this copy of CineSync, with the folder of its film.
// The mark lives and dies with the window, so it also survives a restart of CineSync.
constexpr auto openedFlag=L"CineSync.Opened.1";
static HANDLE openedToken(const QString &owner,const QString &path){
    const auto folder=QDir::fromNativeSeparators(path).section('/',0,-2).toCaseFolded();
    const auto digest=QCryptographicHash::hash((owner+QChar(0)+folder).toUtf8(),QCryptographicHash::Sha256);
    quintptr value=0;memcpy(&value,digest.constData(),sizeof(value));
    return reinterpret_cast<HANDLE>(value|1);
}
void markOpened(const PotTarget &player,const QString &owner){
    if(!owner.isEmpty())SetPropW(reinterpret_cast<HWND>(player.window),openedFlag,openedToken(owner,player.path));
}
// Earlier players of this app that the new one takes over from. The player moves on to other
// films of the same folder by itself, so those count too. A window in which the user has
// opened something from elsewhere, or that this app never opened, is left alone.
QList<quintptr> replacedPlayers(const PotTarget &next,const QString &owner){
    QList<quintptr> result;
    auto current=reinterpret_cast<HWND>(next.window);
    if(owner.isEmpty()||next.path.isEmpty()||!IsWindow(current))return result;
    QString actual;
    HWND reply=receiver(actual);
    if(!reply)return result;
    if(!queryPath(reply,current,actual).compare(next.path,Qt::CaseInsensitive)){
        for(auto name:{L"PotPlayer64",L"PotPlayer",L"PotPlayerMini64",L"PotPlayerMini"}){
            HWND hwnd=nullptr;
            while((hwnd=FindWindowExW(nullptr,hwnd,name,nullptr))&&result.size()<12){
                const auto mark=GetPropW(hwnd,openedFlag);
                if(hwnd==current||!mark||IsHungAppWindow(hwnd))continue;
                const auto path=queryPath(reply,hwnd,actual);
                bool ours=!path.isEmpty()&&mark==openedToken(owner,path);
                if(path.isEmpty()){
                    // Its film was closed and nothing took its place.
                    DWORD_PTR status=0;
                    ours=SendMessageTimeoutW(hwnd,WM_USER,0x5006,0,SMTO_ABORTIFHUNG,300,&status)&&status!=1&&status!=2;
                }
                if(ours)result<<reinterpret_cast<quintptr>(hwnd);
            }
        }
    }
    DestroyWindow(reply);
    return result;
}
// "hidden" was in the page and is out of sight already. If it doesn't close, for example
// because it asks something first, it must not play on where nobody can find it.
void closePlayers(const QList<quintptr> &windows,quintptr hidden){
    for(auto window:windows){
        auto old=reinterpret_cast<HWND>(window);
        DWORD_PTR result=0;
        if(GetPropW(old,openedFlag))SendMessageTimeoutW(old,WM_CLOSE,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,800,&result);
    }
    if(!windows.contains(hidden))return;
    auto old=reinterpret_cast<HWND>(hidden);
    QElapsedTimer wait;
    wait.start();
    while(GetPropW(old,openedFlag)&&wait.elapsed()<1500)QThread::msleep(50);
    if(!GetPropW(old,openedFlag)||IsWindowVisible(old))return;
    ShowWindowAsync(old,SW_SHOWNA);
    // One that closes to the tray now goes there by itself.
    if(IsWindowEnabled(old))PostMessageW(old,WM_CLOSE,0,0);
}
LaunchResult launchAndVerify(const QString &exe,const QVariantMap &record,PotTarget,Epoch epoch,quint64 generation) {
    const auto path=record["path"].toString();
    QFileInfo fi(path);
    if (!fi.isFile() || fi.isSymLink() || fi.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0)
        return {"文件已移动或不可用，请重扫目录"};
    if (fi.size()!=record["bytes"].toLongLong() || fi.lastModified().toMSecsSinceEpoch()!=record["modified"].toLongLong())
        return {"文件已改变，请重扫目录"};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {"无法读取本地文件"};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(fi.size()));
    qint64 previous=-1;
    for (auto pos:{qint64(0),qMax<qint64>(0,fi.size()/2-32768),qMax<qint64>(0,fi.size()-65536)}) {
        if (pos==previous) continue;
        if (!file.seek(pos)) return {"无法读取片源"};
        hash.addData(file.read(65536));
        previous=pos;
    }
    if (hash.result().toHex()!=record["sample"].toString().toLatin1()) return {"本地文件指纹已变化，请重新扫描"};
    QDir dir=fi.dir();
    do {
        if (dir.exists(".cinesync-incomplete")) return {"请等待文件完成校验"};
    } while (dir.cdUp());
    QString actual;
    HWND reply=receiver(actual);
    if (!reply) return {"无法创建回读窗口"};
    quintptr verified=0;
    if(!epoch){epoch=std::make_shared<std::atomic_uint64_t>(generation);}
    if(epoch->load()!=generation){DestroyWindow(reply);return {"选片已取消"};}
    const bool pause=record.value("_manualPause").toBool();
    Transport landing;
    QString result="播放器未在时限内打开指定文件，请检查弹窗或重选";
    const auto sub=record.value("subtitleFile").toString(),owner=record.value("_owner").toString();
    // Players that show this very film already. A player set to open every film in a new
    // window needs a moment to do so; one of these must not be mistaken for it. The started
    // program tells them apart: it ends after handing the film over, or stays for its window.
    QSet<quintptr> before;
    for(const auto &p:openPlayers())if(!p.path.compare(path,Qt::CaseInsensitive))before<<p.window;
    qint64 pid=0;
    if (QProcess::startDetached(exe,(QStringList{QDir::toNativeSeparators(path)}+(pause?QStringList{"/pause"}:QStringList{})+(sub.isEmpty()?QStringList{}:QStringList{"/sub="+QDir::toNativeSeparators(sub)})),QFileInfo(exe).absolutePath(),&pid)) {
        QElapsedTimer wait;
        wait.start();
        const std::unique_ptr<void,decltype(&CloseHandle)> started(OpenProcess(SYNCHRONIZE,FALSE,DWORD(pid)),&CloseHandle);
        qint64 settled=started?5000:GetLastError()==ERROR_INVALID_PARAMETER?500:1200;
        bool running=!!started;
        quintptr commanded=0;
        while(wait.elapsed()<12000&&epoch->load()==generation){
            HWND match=nullptr,earlier=nullptr;
            bool several=false;
            if(running&&WaitForSingleObject(started.get(),0)==WAIT_OBJECT_0){running=false;settled=qMin(settled,wait.elapsed()+500);}
            for(auto cls:{L"PotPlayer64",L"PotPlayer",L"PotPlayerMini64",L"PotPlayerMini"}){
                HWND hwnd=nullptr;
                while((hwnd=FindWindowExW(nullptr,hwnd,cls,nullptr))&&wait.elapsed()<12000){
                    DWORD pid=0;
                    GetWindowThreadProcessId(hwnd,&pid);
                    auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
                    if(!process)continue;
                    wchar_t name[32768];DWORD n=32768;
                    const bool same=QueryFullProcessImageNameW(process,0,name,&n)&&
                        !QFileInfo(QString::fromWCharArray(name,n)).canonicalFilePath().compare(QFileInfo(exe).canonicalFilePath(),Qt::CaseInsensitive);
                    CloseHandle(process);
                    if(!same||queryPath(reply,hwnd,actual).compare(path,Qt::CaseInsensitive))continue;
                    auto &slot=before.contains(reinterpret_cast<quintptr>(hwnd))?earlier:match;
                    if(slot&&!before.contains(reinterpret_cast<quintptr>(hwnd))){DestroyWindow(reply);return {"多个 PotPlayer 窗口打开了同一影片，请选择实例"};}
                    several|=slot!=nullptr;
                    slot=hwnd;
                }
            }
            if(!match&&wait.elapsed()>=settled){
                if(several){DestroyWindow(reply);return {"多个 PotPlayer 窗口打开了同一影片，请选择实例"};}
                match=earlier;
            }
            if(match){
                PotTarget candidate{reinterpret_cast<quintptr>(match),path};
                // A window that was there before keeps the mark it has. Without one it is the user's own.
                if(commanded!=candidate.window&&!before.contains(candidate.window))markOpened(candidate,owner);
                auto sample=exchangePlayer(candidate,{},epoch,generation);
                result=GetLastActivePopup(match)!=match?"播放器可能有弹窗，请处理后重试":"已找到影片，等待播放器响应超时，请重试";
                if(sample.valid&&sample.duration>0){
                    const double start=qBound(0.,record.value("resume").toDouble(),sample.duration);
                    if(commanded!=candidate.window){
                        commanded=candidate.window;
                        // Issue one absolute command. Only a subsequent read can confirm it.
                        if(pause||!sample.playing||record.value("fromStart").toBool())
                            exchangePlayer(candidate,{true,!pause,pause?start:0.},epoch,generation);
                    }else if(sample.playing!=pause&&(!pause||qAbs(sample.position-start)<1.5)){
                        verified=candidate.window;landing=sample;
                        result=pause?"已暂停，等待手动播放":"已确认 PotPlayer 播放";
                        break;
                    }
                }
            }
            QThread::msleep(100);
        }
    } else result="无法启动 PotPlayer，请在设置中指定程序";
    DestroyWindow(reply);
    if(epoch->load()!=generation)return {"选片请求已失效"};
    return {result,verified,landing.position,landing.duration,
            verified?replacedPlayers({verified,path},owner):QList<quintptr>{}};
}
// Read-only hint. dispatch() still verifies the bound window and file, and
// rereads both status and position before a change can be published.
PotHint potControlHint(quintptr window,PotReading last,qint64 now,bool readPosition){
    auto h=reinterpret_cast<HWND>(window);
    if(!h||last.changed<0)return {};
    constexpr UINT flags=SMTO_ABORTIFHUNG|SMTO_BLOCK;
    DWORD_PTR status=0,position=0;
    if(!SendMessageTimeoutW(h,WM_USER,0x5006,0,flags,12,&status)||(status!=1&&status!=2))return {};
    if((status==2)!=last.moving)return {true};
    if(!readPosition)return {};
    if(!SendMessageTimeoutW(h,WM_USER,0x5004,0,flags,12,&position)||qintptr(position)<0)return {};
    return {last.needsPoll(status==2,position/1000.,now),position/1000.,now};
}
Transport exchangePlayer(const PotTarget &target,Command cmd,const Epoch &epoch,quint64 generation) {
    auto hwnd=reinterpret_cast<HWND>(target.window);
    if (epoch->load()!=generation || !IsWindow(hwnd)) return {};
    // Keep a reply window on its owning pool thread. Verify the path on
    // every command and full poll, including when the HWND was reused.
    struct PathReceiver {
        QString path;
        HWND reply=receiver(path);
        ~PathReceiver(){if(reply)DestroyWindow(reply);}
    };
    thread_local PathReceiver channel;
    if(!channel.reply)channel.reply=receiver(channel.path);
    if(!channel.reply)return {};
    const auto path=queryPath(channel.reply,hwnd,channel.path);
    if(path.isEmpty()){
        // A late synchronous COPYDATA must never wait for an idle pool thread.
        DestroyWindow(channel.reply);
        channel.reply=nullptr;
        return {};
    }
    if(path.compare(target.path,Qt::CaseInsensitive)!=0)return {};
    bool ok=true;
    auto message=[&](WPARAM op,LPARAM param=0) {
        DWORD_PTR value=0;
        if (!ok || epoch->load()!=generation || !SendMessageTimeoutW(hwnd,WM_USER,op,param,SMTO_ABORTIFHUNG,300,&value))
            ok=false;
        return static_cast<qintptr>(value);
    };
    auto status=message(0x5006);
    if (!ok || (status!=1 && status!=2)) return {};
    // Stamp the position read itself. The room extrapolates from this moment,
    // not from when the result reaches the UI thread.
    QElapsedTimer read;read.start();
    double current=message(0x5004)/1000.;
    qint64 sampled=read.msecsSinceReference()+read.elapsed()/2;
    double duration=message(0x5002)/1000.;
    const double beforeSeek=current;
    bool located=false,skipped=false;
    int correction=0;
    if (cmd.active && ok) {
        // A playing target was computed on the UI thread; advance it by the
        // time spent getting here so the seek lands where the room is now.
        QElapsedTimer now;now.start();
        const auto at=now.msecsSinceReference();
        if (cmd.playing && status==2 && cmd.issued>0) cmd.position+=qBound(qint64(0),at-cmd.issued,qint64(1000))/1000.;
        located=cmd.observation.issueSeek(cmd.intent,status==2,cmd.playing,current,cmd.position,cmd.tolerance,at);
        // A manual pause/seek can race the heartbeat after it is queued.
        // Give the fresh observation back to ingest instead of undoing it.
        skipped=cmd.intent==PotIntent::Correction &&
                (cmd.observation.superseded(status==2,current,at) || (!located && (status==2)==cmd.playing));
        if(skipped)located=false;
        if(!skipped){
            // Absolute play/pause commands are idempotent. An immediate reversal
            // must reach the player even if its cached status already matches.
            const bool explicitToggle=cmd.intent==PotIntent::Toggle||cmd.intent==PotIntent::PeerToggle;
            if (!cmd.playing && (status==2||explicitToggle)) message(0x5007,1);
            if (located){
                if(cmd.intent==PotIntent::Correction)correction=cmd.position>current?1:-1;
                message(0x5005,qRound64(cmd.position*1000));
            }
            if (cmd.playing && (status==1||explicitToggle)) message(0x5007,2);
            status=cmd.playing?2:1;current=cmd.position;sampled=at;
        }
    }
    // Volume support is optional. A failed query must not disconnect the timeline.
    const bool valid=ok;
    if(cmd.localVolume>=0)message(0x5001,qBound(0,cmd.localVolume,100));
    const auto volume=message(0x5000);
    return {valid,status==2,current,duration,ok&&volume>=0&&volume<=100?int(volume):-1,valid?sampled:0,located,skipped,beforeSeek,correction};
}
