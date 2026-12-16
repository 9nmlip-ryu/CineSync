// Exercise the actual Win32 file query and command exchange with two hidden,
// message-only endpoints. They never register the real player's class name.
#include "room.h"
#include <windows.h>
#include <QDir>

namespace {
struct Player {
    QString file;
    int status=1;
    int volume=64;
    qint64 position=5000;
    int changes=0,closes=0;
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM op,LPARAM arg){
        auto *p=reinterpret_cast<Player*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(p&&msg==WM_CLOSE){++p->closes;return 0;}
        if(!p||msg!=WM_USER)return DefWindowProcW(h,msg,op,arg);
        switch(op){
        case 0x6020:{
            auto path=QDir::toNativeSeparators(p->file).toStdWString();
            COPYDATASTRUCT data{0x6020,DWORD((path.size()+1)*sizeof(wchar_t)),path.data()};
            return SendMessageW(reinterpret_cast<HWND>(arg),WM_COPYDATA,reinterpret_cast<WPARAM>(h),reinterpret_cast<LPARAM>(&data));
        }
        case 0x5006:return p->status;
        case 0x5000:return p->volume;
        case 0x5001:p->volume=int(arg);return 1;
        case 0x5007:++p->changes;p->status=int(arg);return 1;
        case 0x5004:return p->position;
        case 0x5005:++p->changes;p->position=arg;return 1;
        case 0x5002:return 7200000;
        default:return 0;
        }
    }
    HWND handle=nullptr;
    PotTarget create(){
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"CineSyncTestReceiver";wc.lpfnWndProc=proc;
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return {};
        handle=CreateWindowExW(0,wc.lpszClassName,nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,nullptr);
        if(handle)SetWindowLongPtrW(handle,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        return {reinterpret_cast<quintptr>(handle),file};
    }
    ~Player(){if(handle)DestroyWindow(handle);}
};
}
bool playerTest(){
    Player a{"C:/测试/第一集.mkv"},b{"C:/Media/second.mp4"};
    auto first=a.create(),second=b.create();
    auto generation=std::make_shared<std::atomic_uint64_t>(1);
    if(!first.window||!second.window||first.window==second.window)return false;
    if(selectPlayer({first,second},0).window||selectPlayer({first,second},second.window).window!=second.window||
       selectPlayer({first},0).window!=first.window||selectPlayer({},first.window).window)return false;
    if(qAbs(filteredPosition(5.,5.1)-5.008)>1e-6||filteredPosition(5.,6.)!=6.)return false;
    auto play=exchangePlayer(first,{true,true,90.25},generation,1);
    if(!play.valid||!play.playing||a.position!=90250||b.changes||a.status!=2)return false;
    if(exchangePlayer({second.window,first.path},{true,true,33},generation,1).valid||b.changes)return false;
    auto state=exchangePlayer(first,{true,false,42.},generation,1);
    if(!state.valid||state.playing||a.position!=42000||a.status!=1)return false;
    const auto edits=a.changes;
    if(state.localVolume!=64||exchangePlayer(first,{false,false,0,21},generation,1).localVolume!=21||
       a.changes!=edits||b.volume!=64||a.position!=42000)return false;
    if(exchangePlayer({second.window,first.path},{false,false,0,10},generation,1).valid||b.volume!=64)return false;
    if(closeReplacedPlayer(first,{})||closeReplacedPlayer(first,first)||
       closeReplacedPlayer(first,{second.window,first.path})||a.closes||b.closes)return false;
    if(!closeReplacedPlayer(first,second)||a.closes!=1||b.closes)return false;
    a.file="C:/测试/第三集.mkv";
    if(closeReplacedPlayer(first,second)||a.closes!=1||b.closes)return false;
    int count=a.changes;
    if(exchangePlayer(first,{true,true,50},generation,1).valid||a.changes!=count)return false;
    ++*generation;
    if(exchangePlayer(second,{true,true,20},generation,1).valid||b.changes)return false;
    return exchangePlayer(second,{},generation,2).valid&&!b.changes;
}
