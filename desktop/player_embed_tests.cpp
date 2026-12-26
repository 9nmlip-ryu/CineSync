// The picture in the watch page, with stand-in players of this process. No real player is
// opened, read for its position or commanded. Close PotPlayer first: one part of this test
// lets CineSync look for players by itself.
#include "desktop.h"
#include <QApplication>
#include <QDir>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <memory>
#include <windows.h>

QList<PotTarget> openPlayers();
void markOpened(const PotTarget &player,const QString &owner);
QList<quintptr> replacedPlayers(const PotTarget &next,const QString &owner);
void closePlayers(const QList<quintptr> &windows,quintptr hidden);

#define REQUIRE(x) do{if(!(x)){qCritical()<<"FAILED"<<__LINE__<<#x;return 1;}}while(false)
namespace {
constexpr auto controlName=L"CineSyncEmbedTestControl";
struct Player {
    QString file;
    int status=2;
    qint64 position=5000;
    int stripped=0,framed=0,closed=0;
    bool shownAtClose=false,framedAtClose=false,stubborn=false;
    QRect own,atClose;
    HWND h=nullptr;
    QRect rect()const{RECT r{};GetWindowRect(h,&r);return QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);}
    bool hasFrame()const{return GetWindowLongPtrW(h,GWL_STYLE)&WS_THICKFRAME;}
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM op,LPARAM arg){
        auto *p=reinterpret_cast<Player*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!p)return DefWindowProcW(h,msg,op,arg);
        if(msg==WM_STYLECHANGED&&op==WPARAM(GWL_STYLE)){
            const auto s=reinterpret_cast<STYLESTRUCT*>(arg);
            if((s->styleOld^s->styleNew)&WS_THICKFRAME)++(s->styleNew&WS_THICKFRAME?p->framed:p->stripped);
        }
        if(msg==WM_CLOSE){
            ++p->closed;p->shownAtClose=IsWindowVisible(h);p->framedAtClose=p->hasFrame();
            WINDOWPLACEMENT wp{};wp.length=sizeof(wp);GetWindowPlacement(h,&wp);
            const auto &r=wp.rcNormalPosition;p->atClose=QRect(r.left,r.top,r.right-r.left,r.bottom-r.top);
            if(p->stubborn)return 0;
            DestroyWindow(h);p->h=nullptr;return 0;
        }
        if(msg!=WM_USER)return DefWindowProcW(h,msg,op,arg);
        switch(op){
        case 0x6020:{
            auto path=QDir::toNativeSeparators(p->file).toStdWString();
            COPYDATASTRUCT data{0x6020,DWORD((path.size()+1)*sizeof(wchar_t)),path.data()};
            return SendMessageW(reinterpret_cast<HWND>(arg),WM_COPYDATA,reinterpret_cast<WPARAM>(h),reinterpret_cast<LPARAM>(&data));
        }
        case 0x5006:return p->status;
        case 0x5000:return 50;
        case 0x5007:p->status=int(arg);return 1;
        case 0x5004:return p->position;
        case 0x5005:p->position=arg;return 1;
        case 0x5002:return p->status>0?7200000:0;
        default:return 0;
        }
    }
    explicit Player(const QString &path,int state=2):file(path),status(state){
        WNDCLASSW type{};type.lpfnWndProc=proc;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"PotPlayer64";
        RegisterClassW(&type);
        h=CreateWindowExW(WS_EX_APPWINDOW,type.lpszClassName,L"CineSync stand-in",WS_OVERLAPPEDWINDOW,
            90,110,480,320,nullptr,nullptr,type.hInstance,nullptr);
        SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        ShowWindow(h,SW_SHOWNOACTIVATE);own=rect();
    }
    ~Player(){if(h)DestroyWindow(h);}
    PotTarget target()const{return {reinterpret_cast<quintptr>(h),file};}
};
// The "installed player": this program again. It asks the test for a window and ends,
// after as many milliseconds as "lingering" says.
std::function<void()> launched;
int lingering=0;
LRESULT CALLBACK control(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_APP){if(launched)launched();return 1+lingering;}
    return DefWindowProcW(h,msg,wp,lp);
}
}
struct SoloChecks {
    static int run(QWindow &window,const QString &base,const QStringList &films){
        Desktop desk(base+"/profile");
        desk.room.discoverPlayers=false;
        desk.primary=&window;
        const auto show=[&]{desk.embedPlayer(20,20,400,240);};
        const auto shown=[&]{return desk.embedding()["shown"].toBool();};

        // In a room, a stopped player still names its last film. It is no film to follow.
        desk.room.host("测试","127.0.0.1",0);
        REQUIRE(QTest::qWaitFor([&]{return desk.room.online();},3000));
        {
            Player player(films[0],-1);
            const auto open=openPlayers();
            if(open.size()!=1){qCritical()<<"Close PotPlayer before this test";return 1;}
            show();desk.room.discoverPlayers=true;
            QTest::qWait(3600);
            REQUIRE(!player.stripped&&!desk.room.activePlayer().window);
            player.status=2;
            REQUIRE(QTest::qWaitFor([&]{return shown();},4000));
            REQUIRE(player.stripped==1&&!player.framed&&!player.hasFrame());
            // It stops, stays in the page, and gets another film.
            player.status=-1;
            REQUIRE(QTest::qWaitFor([&]{return !desk.room.activePlayer().window;},4000));
            QTest::qWait(3600);
            REQUIRE(shown()&&player.stripped==1&&!player.framed&&!desk.room.activePlayer().window);
            player.file=films[1];player.status=2;
            REQUIRE(QTest::qWaitFor([&]{return desk.room.activePlayer().path==films[1];},4000));
            QTest::qWait(300);
            REQUIRE(shown()&&player.stripped==1&&!player.framed);
            // Another film while playing.
            player.file=films[0];
            REQUIRE(QTest::qWaitFor([&]{return desk.room.activePlayer().path==films[0];},5000));
            QTest::qWait(300);
            REQUIRE(shown()&&player.stripped==1&&!player.framed);
            desk.room.discoverPlayers=false;
            desk.releasePlayer();QTest::qWait(100);
            REQUIRE(player.hasFrame()&&player.rect()==player.own&&IsWindowVisible(player.h));
            qInfo()<<"stopped, changed and restarted films keep the picture in place OK";

            // Its own fullscreen ends with the size it had in the page.
            show();REQUIRE(QTest::qWaitFor([&]{return shown();},2000));
            const auto inside=player.rect();REQUIRE(inside!=player.own);
            MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
            REQUIRE(GetMonitorInfoW(MonitorFromWindow(player.h,MONITOR_DEFAULTTONEAREST),&monitor));
            const auto &m=monitor.rcMonitor;
            const auto place=[&](const QRect &r){SetWindowPos(player.h,nullptr,r.x(),r.y(),r.width(),r.height(),SWP_NOZORDER|SWP_NOACTIVATE);};
            place(QRect(m.left,m.top,m.right-m.left,m.bottom-m.top));
            REQUIRE(QTest::qWaitFor([&]{return desk.embedding()["fullscreen"].toBool();},1000));
            desk.releasePlayer();QTest::qWait(500);
            REQUIRE(player.hasFrame()&&player.rect().width()==m.right-m.left);
            place(inside);
            REQUIRE(QTest::qWaitFor([&]{return player.rect()==player.own;},2000));
            qInfo()<<"released in fullscreen, own size afterwards OK";
        }
        desk.room.leave();
        REQUIRE(QTest::qWaitFor([&]{return !desk.room.online();},2000));

        // Without a room: the player of this app stays in the page the same way.
        {
            Player player(films[0]);
            desk.watching=player.target();desk.remember.start(60);
            desk.soloWatch(true);show();
            REQUIRE(QTest::qWaitFor([&]{return shown()&&desk.solo()["ready"].toBool();},3000));
            player.file=films[1];
            REQUIRE(QTest::qWaitFor([&]{return desk.watching.path==films[1]&&desk.solo()["ready"].toBool();},6000));
            desk.remember.start(60);
            player.status=-1;QTest::qWait(2500);
            REQUIRE(!desk.remember.isActive());
            REQUIRE(shown()&&!desk.solo()["ready"].toBool()&&player.stripped==1&&!player.framed);
            player.status=2;
            REQUIRE(QTest::qWaitFor([&]{return desk.solo()["ready"].toBool();},3000));
            desk.remember.start(60);player.status=-1;QTest::qWait(2500);
            SendMessageW(player.h,WM_CLOSE,0,0);
            REQUIRE(QTest::qWaitFor([&]{return !desk.watching.window&&!desk.embedding()["available"].toBool();},3000));
            desk.releasePlayer();
            qInfo()<<"the same without a room OK";
        }
        // As a guest: the connection drops and comes back, then the room gets another film.
        {
            Room lead;lead.discoverPlayers=false;lead.host("主控","127.0.0.1",0);
            REQUIRE(QTest::qWaitFor([&]{return lead.online();},3000));
            Player player(films[0]);
            desk.watching=player.target();desk.remember.start(5000);show();
            REQUIRE(QTest::qWaitFor([&]{return shown();},3000));
            desk.room.discoverPlayers=true;desk.room.join("客人",lead.invitation());
            const auto bound=[&]{return desk.room.online()&&desk.room.activePlayer().window==player.target().window;};
            REQUIRE(QTest::qWaitFor(bound,6000));
            REQUIRE(shown()&&player.stripped==1&&!player.framed);
            // From here on only the room holds the player.
            desk.remember.stop();desk.watching={};
            const auto links=desk.room.findChildren<QTcpSocket*>();REQUIRE(!links.isEmpty());
            for(auto link:links)link->abort();
            REQUIRE(QTest::qWaitFor([&]{return desk.room.rejoining();},1000));
            QTest::qWait(700);REQUIRE(desk.room.rejoining()&&shown());
            REQUIRE(QTest::qWaitFor(bound,9000));
            QTest::qWait(300);
            REQUIRE(shown()&&player.stripped==1&&!player.framed);
            const auto before=desk.room.mediaGeneration();
            lead.useSimulator({true,true,40,1440});
            lead.opened(lead.beginOpen(),{{"path",films[1]},{"title","第二部"},{"year",""},{"ep",""},{"duration",1440},
                {"bytes",4096},{"sample",QString(64,'a')}},1,true);
            REQUIRE(QTest::qWaitFor([&]{return desk.room.mediaGeneration()!=before&&desk.room.info()["film"].toString()=="第二部";},3000));
            REQUIRE(QTest::qWaitFor(bound,6000));
            QTest::qWait(300);
            REQUIRE(shown()&&player.stripped==1&&!player.framed);
            // Leaving for good changes nothing in the page, whoever had opened the player:
            // it goes on without the room, and gets its frame back when it leaves the page.
            desk.room.discoverPlayers=false;desk.room.leave();
            REQUIRE(QTest::qWaitFor([&]{return !desk.room.online();},2000));
            QTest::qWait(700);
            REQUIRE(shown()&&player.stripped==1&&!player.framed&&!player.closed);
            REQUIRE(desk.watching.window==player.target().window&&desk.watching.path==player.file);
            desk.releasePlayer();
            REQUIRE(QTest::qWaitFor([&]{return player.hasFrame();},2000)&&!player.closed);
            desk.remember.stop();desk.watching={};
            qInfo()<<"joining, a dropped connection and a new film in the room OK";
        }
        // Which windows make way for a new film.
        {
            const auto owner=desk.home;
            Player next(films[1]),mine(films[0]),moved(films[1]),elsewhere(films[0]),foreign(films[0]),other(films[0]),empty(films[0]);
            markOpened(mine.target(),owner);markOpened(moved.target(),owner);markOpened(elsewhere.target(),owner);
            markOpened(other.target(),owner+"/other");markOpened(empty.target(),owner);markOpened(next.target(),owner);
            moved.file=films[0];elsewhere.file=films[2];empty.file.clear();empty.status=-1;
            auto list=replacedPlayers(next.target(),owner);
            REQUIRE(list.size()==3&&list.contains(mine.target().window)&&list.contains(moved.target().window)&&list.contains(empty.target().window));
            REQUIRE(replacedPlayers({next.target().window,films[0]},owner).isEmpty()&&replacedPlayers(next.target(),{}).isEmpty());
            closePlayers(list+QList<quintptr>{foreign.target().window},0);
            REQUIRE(mine.closed==1&&moved.closed==1&&empty.closed==1);
            REQUIRE(!next.closed&&!elsewhere.closed&&!foreign.closed&&!other.closed);
        }
        // Film after film from the library, each in a window of its own.
        std::vector<std::unique_ptr<Player>> players;
        QString asked;
        launched=[&]{players.push_back(std::make_unique<Player>(asked));};
        desk.prefs.setValue("player",QCoreApplication::applicationFilePath());
        const auto play=[&](const QString &film){
            asked=film;const auto count=players.size();
            desk.play(manualMedia(film));
            return QTest::qWaitFor([&]{
                return players.size()==count+1&&desk.watching.window==players.back()->target().window&&desk.opening.isEmpty();
            },9000);
        };
        for(bool embedded:{false,true}){
            players.clear();desk.watching={};
            Player bystander(films[2]);
            REQUIRE(play(films[0]));
            if(embedded){show();REQUIRE(QTest::qWaitFor([&]{return shown();},2000));}
            // Even when the position could no longer be read for a while.
            else desk.watching={};
            REQUIRE(play(films[1]));
            auto *a=players[0].get(),*b=players[1].get();
            REQUIRE(QTest::qWaitFor([&]{return a->closed==1;},2000));
            REQUIRE(a->framedAtClose&&a->atClose.size()==a->own.size()&&a->shownAtClose!=embedded);
            // The same film again, in a new window.
            REQUIRE(play(films[1]));
            auto *c=players[2].get();
            REQUIRE(QTest::qWaitFor([&]{return b->closed==1;},2000));
            REQUIRE(!c->closed&&!bystander.closed);
            if(embedded)REQUIRE(QTest::qWaitFor([&]{return shown()&&!c->hasFrame();},2000));
            desk.releasePlayer();
        }
        // An embedded one that doesn't close comes back into sight, with its own frame.
        {
            players.clear();desk.watching={};
            REQUIRE(play(films[0]));
            show();REQUIRE(QTest::qWaitFor([&]{return shown();},2000));
            auto *a=players[0].get();a->stubborn=true;
            REQUIRE(play(films[1]));
            REQUIRE(QTest::qWaitFor([&]{return a->closed&&IsWindowVisible(a->h);},4000));
            REQUIRE(a->hasFrame()&&a->rect().size()==a->own.size());
            desk.releasePlayer();
        }
        // The user has the film open already, and the player takes its time to open another
        // window. The user's window is neither taken over nor closed later.
        {
            players.clear();desk.watching={};
            Player user(films[0]);
            const auto open=launched;
            launched=[&]{QTimer::singleShot(2300,&desk,open);};lingering=6000;
            REQUIRE(play(films[0])&&desk.watching.window!=user.target().window);
            launched=open;lingering=0;
            REQUIRE(play(films[1]));
            REQUIRE(QTest::qWaitFor([&]{return players[0]->closed==1;},2000));
            REQUIRE(!user.closed);
            // Handed over to that window instead: used at once, and still the user's own.
            players.clear();desk.watching={};
            launched=[&]{};asked=films[0];
            QElapsedTimer wait;wait.start();
            desk.play(manualMedia(films[0]));
            REQUIRE(QTest::qWaitFor([&]{return desk.watching.window==user.target().window&&desk.opening.isEmpty();},9000));
            qInfo()<<"an open film is taken over after"<<wait.elapsed()<<"ms";
            launched=open;
            REQUIRE(play(films[1]));QTest::qWait(500);
            REQUIRE(!user.closed);
        }
        launched={};
        qInfo()<<"PASS a new film replaces the one before it, embedded or not";
        return 0;
    }
};
int main(int argc,char **argv){
    if(argc>1&&argv[1][0]!='-'){
        auto test=FindWindowExW(HWND_MESSAGE,nullptr,controlName,nullptr);
        const auto wait=test?SendMessageW(test,WM_APP,0,0):0;
        if(wait>1)Sleep(DWORD(wait-1));
        return wait?0:1;
    }
    QApplication app(argc,argv);
    WNDCLASSW type{};type.lpfnWndProc=control;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=controlName;
    REQUIRE(RegisterClassW(&type));
    REQUIRE(CreateWindowExW(0,controlName,nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,type.hInstance,nullptr));
    QTemporaryDir folder;REQUIRE(folder.isValid());
    const auto base=QFileInfo(folder.path()).canonicalFilePath();
    QStringList films;
    for(auto name:{"one/a.mkv","one/b.mkv","two/c.mkv"}){
        QFile file(base+"/"+name);
        REQUIRE(QDir().mkpath(QFileInfo(file).path())&&file.open(QIODevice::WriteOnly)&&file.write(QByteArray(4096,name[4]))==4096);
        films<<file.fileName();
    }
    QWindow window;window.setGeometry(120,140,640,420);window.show();
    REQUIRE(QTest::qWaitForWindowExposed(&window));
    return SoloChecks::run(window,base,films);
}
