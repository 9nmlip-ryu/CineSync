// Exercise the actual Win32 file query and command exchange with two hidden,
// message-only endpoints. They never register the real player's class name.
#include "room.h"
#include "pot_seek.h"
#include <QBuffer>
#include <QTemporaryFile>
#include <windows.h>
#include <QDir>

namespace {
bool packetIndexTest(){
    auto field=[](QByteArray id,QByteArray data){
        return QByteArray::fromHex(id)+char(0x80|data.size())+data;
    };
    auto mkv=[&](QByteArray blocks){
        const auto track=field("ae",field("d7","\1")+field("83","\1"));
        return field("1a45dfa3",field("4282","matroska"))+
            field("18538067",field("1654ae6b",track)+field("1f43b675",blocks));
    };
    auto check=[](QByteArray b){
        QBuffer file(&b);
        return file.open(QIODevice::ReadOnly)&&PotSeek::detail::PacketIndex(file).matroska();
    };
    const auto frame=QByteArray::fromHex("8100008001");
    const auto simple=field("a3",frame);
    const auto grouped=field("a1",QByteArray::fromHex("8100000001"));
    if(!check(mkv(simple+field("a0",grouped)))||check(mkv(simple+field("a0",grouped+field("fb","\1"))))||
       check(mkv(simple+field("a3",QByteArray::fromHex("8100000001"))))||
       check(mkv(simple+field("a3",QByteArray::fromHex("8100008201"))))||
       check(mkv(simple).chopped(1))||check(mkv(simple)+mkv(simple))||check(mkv({})))return false;
    auto le=[](quint32 value){
        QByteArray data(4,0);
        qToLittleEndian(value,data.data());
        return data;
    };
    auto chunk=[&](QByteArray name,QByteArray data){return name+le(data.size())+data;};
    auto avi=[&](int flags,int off){
        const auto movi=chunk("LIST","movi"+chunk("00dc","xx"));
        return chunk("RIFF","AVI "+movi+chunk("idx1","00dc"+le(flags)+le(off)+le(2)));
    };
    auto indexed=[](QByteArray b){
        QBuffer file(&b);
        return file.open(QIODevice::ReadOnly)&&PotSeek::detail::PacketIndex(file).avi();
    };
    return indexed(avi(16,4))&&!indexed(avi(0,4))&&!indexed(avi(16,8))&&!indexed(avi(16,4).chopped(1));
}
bool seekIndexTest(){
    auto word=[](quint32 n){
        QByteArray b(4,0);
        qToBigEndian(n,b.data());
        return b;
    };
    auto box=[&](const char *name,const QByteArray &data){return word(data.size()+8)+name+data;};
    auto read=[](QByteArray data){
        QBuffer stream(&data);
        return stream.open(QIODevice::ReadOnly)&&PotSeek::detail::Index{stream}.inspect();
    };
    const auto media=box("mdat",QByteArray(32,'x'));
    const auto sizes=box("stsz",word(0)+word(16)+word(2));
    const auto times=box("stts",word(0)+word(1)+word(2)+word(1001));
    const auto handler=box("hdlr",word(0)+word(0)+"vide");
    auto track=[&](QByteArray tables){
        return box("trak",box("mdia",handler+box("minf",box("stbl",tables))));
    };
    auto file=[&](QByteArray tables){return media+box("moov",track(tables));};
    const auto table=times+sizes;
    QTemporaryFile index;
    if(!index.open()||index.write(file(table))!=file(table).size()||!index.flush())return false;
    const auto path=index.fileName();
    const auto length=index.size();
    index.close();
    if(!PotSeek::frameSeekable(path,0)||!PotSeek::frameSeekable(path,length)||
       PotSeek::frameSeekable(path,length+1)||PotSeek::frameSeekable("relative.mp4",0))return false;
    const auto full=box("stss",word(0)+word(2)+word(1)+word(2));
    if(!read(file(table))||!read(file(table+full)))return false;
    if(read(file(table+box("stss",word(0)+word(1)+word(1))))||
       read(file(table+box("stss",word(0)+word(2)+word(1)+word(1))))||
       read(file(table+full+full))||read(file(table+sizes))||read(file(times))||
       read(file(sizes+box("stts",word(0)+word(1)+word(3)+word(1001))))||
       read(file(table)+box("moof",{}))||read(media+box("moov",track(table)+track(table)))||
       read(word(1)+"moov"+QByteArray(8,char(255)))||read(file(table).chopped(1)))return false;
    return true;
}
struct Player {
    QString file;
    int status=1;
    int volume=64;
    qint64 position=5000;
    int changes=0;
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM op,LPARAM arg){
        auto *p=reinterpret_cast<Player*>(GetWindowLongPtrW(h,GWLP_USERDATA));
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
    if(!packetIndexTest()||!seekIndexTest())return false;
    Player a{"C:/测试/第一集.mkv"},b{"C:/Media/second.mp4"};
    auto first=a.create(),second=b.create();
    auto generation=std::make_shared<std::atomic_uint64_t>(1);
    if(!first.window||!second.window||first.window==second.window)return false;
    PotReading prior;
    prior.changed=0;prior.raw=a.position/1000.;
    if(potControlHint(first.window,prior,20)||potControlHint(0,prior,20))return false;
    prior.moving=true;
    if(!potControlHint(first.window,prior,20))return false;
    prior.moving=false;
    if(selectPlayer({first,second},0).window||selectPlayer({first,second},second.window).window!=second.window||
       selectPlayer({first},0).window!=first.window||selectPlayer({},first.window).window)return false;
    // A stopped player names its last film but cannot be followed.
    const auto read=[&](const PotTarget &p){return exchangePlayer(p,{},generation,1);};
    a.status=-1;
    const auto live=followable({first,second},read);
    if(live.size()!=1||live[0].window!=second.window||selectPlayer(live,first.window).window!=second.window)return false;
    a.status=1;
    if(followable({first,second},read).size()!=2)return false;
    if(qAbs(filteredPosition(5.,5.1)-5.008)>1e-6||filteredPosition(5.,6.)!=6.)return false;
    auto play=exchangePlayer(first,{true,true,90.25},generation,1);
    if(!potControlHint(first.window,prior,25))return false;
    prior.raw=90.25;prior.moving=true;
    if(potControlHint(first.window,prior,300)||!play.valid||!play.playing||a.position!=90250||b.changes||a.status!=2)return false;
    if(exchangePlayer({second.window,first.path},{true,true,33},generation,1).valid||b.changes)return false;
    auto state=exchangePlayer(first,{true,false,42.},generation,1);
    if(!state.valid||state.playing||a.position!=42000||a.status!=1)return false;
    if(!potControlHint(first.window,prior,420))return false;
    prior.moving=false;
    if(!potControlHint(first.window,prior,420))return false;
    prior.raw=42.;
    if(potControlHint(first.window,prior,420)||a.position!=42000||a.status!=1)return false;
    // Startup, duplicate play, and a rapid reversal with a stale status reply.
    Command toggle{true,true,42.031};
    toggle.intent=PotIntent::Toggle;
    QElapsedTimer clock;clock.start();
    toggle.issued=clock.msecsSinceReference()-70;
    const int before=a.changes;
    if(!exchangePlayer(first,toggle,generation,1).playing||a.position!=42000||a.changes!=before+1)return false;
    a.status=1;toggle.playing=false;
    if(exchangePlayer(first,toggle,generation,1).playing||a.changes!=before+2||a.position!=42000)return false;
    a.status=2;
    Command beat{true,true,42.072};
    beat.intent=PotIntent::Correction;
    const auto ignored=exchangePlayer(first,beat,generation,1);
    if(!ignored.skipped||ignored.located||a.changes!=before+2||a.position!=42000)return false;
    beat.position=46.;
    beat.observation={42.,clock.msecsSinceReference(),true};
    a.status=1;
    if(!exchangePlayer(first,beat,generation,1).skipped||a.position!=42000||a.status!=1)return false;
    a.status=2;
    a.position=95000;
    if(!exchangePlayer(first,beat,generation,1).skipped||a.position!=95000||a.changes!=before+2)return false;
    a.position=42000;
    auto corrected=exchangePlayer(first,beat,generation,1);
    if(!corrected.located||corrected.correction!=1||a.position!=46000)return false;
    exchangePlayer(first,{true,false,42.},generation,1);
    // The same 308 ms difference as the real direct-pause regression.
    Command pause{true,false,33.168};
    pause.intent=PotIntent::PeerToggle;
    a.position=33476;a.status=2;
    if(exchangePlayer(first,pause,generation,1).located||a.status!=1||a.position!=33476)return false;
    pause.observation.frameSeekable=true;
    a.status=2;
    auto stopped=exchangePlayer(first,pause,generation,1);
    if(!stopped.located||stopped.playing||a.position!=33168||a.status!=1)return false;
    if(exchangePlayer(first,pause,generation,1).located)return false;
    Command resume{true,true,33.199};resume.intent=PotIntent::PeerToggle;
    resume.observation.frameSeekable=true;
    if(exchangePlayer(first,resume,generation,1).located||a.status!=2||a.position!=33168)return false;
    pause.intent=PotIntent::Toggle;a.position=33476;
    if(exchangePlayer(first,pause,generation,1).located||a.status!=1||a.position!=33476)return false;
    exchangePlayer(first,{true,false,42.},generation,1);
    const auto edits=a.changes;
    if(state.localVolume!=64||exchangePlayer(first,{false,false,0,21},generation,1).localVolume!=21||
       a.changes!=edits||b.volume!=64||a.position!=42000)return false;
    if(exchangePlayer({second.window,first.path},{false,false,0,10},generation,1).valid||b.volume!=64)return false;
    // Which windows a new film closes: player_embed_tests.cpp.
    a.file="C:/测试/第三集.mkv";
    int count=a.changes;
    if(exchangePlayer(first,{true,true,50},generation,1).valid||a.changes!=count)return false;
    ++*generation;
    if(exchangePlayer(second,{true,true,20},generation,1).valid||b.changes)return false;
    return exchangePlayer(second,{},generation,2).valid&&!b.changes;
}
