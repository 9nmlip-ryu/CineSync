#include "desktop.h"
#include <QElapsedTimer>
#include <QFileInfo>
#include <QtConcurrentRun>

// Playback without a room. The watch page's controls act on the player this
// app opened, on this computer only. A room takes over completely: nothing
// here runs, reads or sends anything while one is joined.
namespace {
constexpr int pollMs=500;
qint64 monotonic(){QElapsedTimer now;now.start();return now.msecsSinceReference();}
}
QVariantMap Desktop::solo() const {
    const bool ready=alone.state.valid&&!room.online();
    return {{"ready",ready},{"playing",ready&&alone.state.playing},{"position",ready?alone.state.position:0.},
            {"duration",ready?alone.state.duration:0.},{"volume",ready?alone.state.localVolume:-1},
            {"name",ready?QFileInfo(alone.path).fileName():QString()}};
}
double Desktop::soloPosition() const {
    double at=alone.state.position;
    if(alone.state.playing&&alone.state.sampled>0)at+=qBound(qint64(0),monotonic()-alone.state.sampled,qint64(3*pollMs))/1000.;
    return qBound(0.,at,alone.state.duration>0?alone.state.duration:1e7);
}
void Desktop::playbackKey(int code){
    if(code<0||code>2)return;
    const auto offset=code==1?-10.:10.;
    if(room.online()){
        if(!code)room.toggle();else room.seek(room.timeline()["position"].toDouble()+offset);
    }else if(alone.on&&alone.state.valid&&watching.window&&watching.path==alone.path&&opening.isEmpty()){
        if(!code)soloToggle();else soloSeek(soloPosition()+offset);
    }
}
void Desktop::soloWatch(bool on){
    if(alone.on==on)return;
    alone.on=on;
    if(!alone.timer){
        alone.timer=new QTimer(this);
        alone.timer->setInterval(pollMs);
        connect(alone.timer,&QTimer::timeout,this,&Desktop::soloRun);
        connect(&alone.poll,&QFutureWatcher<Transport>::finished,this,&Desktop::soloRead);
    }
    if(on){alone.timer->start();soloRun();}
    else{
        alone.timer->stop();
        // exchangePlayer checks this generation before each native operation.
        // Never invalidate a newer film that is already being opened.
        if(alone.poll.isRunning()&&alone.reading==playbackEpoch->load()&&opening.isEmpty())
            ++*playbackEpoch;
        soloClear();
    }
}
void Desktop::soloClear(){
    alone.next={};alone.volume=-1;alone.failures=0;
    if(!alone.state.valid)return;
    alone.state={};alone.path.clear();
    emit soloChanged();
}
void Desktop::soloRun(){
    if(!alone.on||alone.poll.isRunning())return;
    if(room.online()||!watching.window||!opening.isEmpty()){soloClear();return;}
    auto command=alone.next;
    alone.next={};
    // PotPlayer accepts a seek before the first new frame is visible. A timer
    // tick in that interval would replace the next relative seek’s base with
    // the previous frame. Give each command a full poll interval to settle.
    if(command.active&&alone.timer)alone.timer->start();
    command.localVolume=alone.volume;alone.volume=-1;
    alone.reading=playbackEpoch->load();
    alone.poll.setFuture(QtConcurrent::run(exchangePlayer,watching,command,playbackEpoch,alone.reading));
}
void Desktop::soloRead(){
    // Another film or a room since then: this answer is about the old one.
    if(!alone.on||room.online()||alone.reading!=playbackEpoch->load()){soloClear();return;}
    // A newer click is waiting. Its state is already on screen.
    if(alone.next.active||alone.volume>=0){soloRun();return;}
    const auto result=alone.poll.result();
    if(!result.valid){
        // One missed answer is not the end of the film.
        if(++alone.failures>=3){soloClear();soloFollow();}
        return;
    }
    alone.failures=0;
    alone.state=result;alone.path=watching.path;
    // A film that had stopped in the page plays again.
    if(!remember.isActive()){failures=0;remember.start(5000);}
    emit soloChanged();
}
// The embedded player was given another film, from the Explorer or its own list. The
// controls follow the window. The library's record of the earlier film ends here.
void Desktop::soloFollow(){
    if(!holdsPicture(watching.window)||following.isRunning())return;
    following.disconnect(this);
    connect(&following,&QFutureWatcherBase::finished,this,[this,stamp=playbackEpoch->load()]{
        const auto next=following.result();
        if(!next.window||room.online()||!opening.isEmpty()||stamp!=playbackEpoch->load()||
           next.window!=watching.window)return;
        ++*playbackEpoch;
        watching=next;playbackIdentity.clear();playingPath=next.path;failures=0;
        if(remember.isActive())publish("media.closed");
        remember.start(5000);
        soloRun();
    });
    following.setFuture(QtConcurrent::run([now=watching,epoch=playbackEpoch,stamp=playbackEpoch->load()]{
        extern QList<PotTarget> openPlayers();
        for(const auto &p:openPlayers())
            if(p.window==now.window&&p.path.compare(now.path,Qt::CaseInsensitive)&&
               exchangePlayer(p,{},epoch,stamp).valid)return p;
        return PotTarget{};
    }));
}
void Desktop::soloSend(bool playing,double position,bool toggle){
    if(room.online()||!alone.state.valid)return;
    // A toggle after a queued seek must retain the requested position.
    const bool seeking=alone.next.active&&alone.next.intent==PotIntent::Position;
    alone.next={};
    alone.next.active=true;alone.next.playing=playing;alone.next.position=position;
    alone.next.issued=monotonic();
    if(toggle&&!seeking){
        // Pausing and resuming stays where the player is, however old the last reading.
        alone.next.intent=PotIntent::Toggle;alone.next.tolerance=1e9;
    }
    // Show the request at once. A second click then builds on it.
    alone.state.playing=playing;alone.state.position=position;alone.state.sampled=alone.next.issued;
    emit soloChanged();
    soloRun();
}
void Desktop::soloToggle(){soloSend(!alone.state.playing,soloPosition(),true);}
void Desktop::soloSeek(double seconds){
    if(!std::isfinite(seconds))return;
    soloSend(alone.state.playing,qBound(0.,seconds,alone.state.duration>0?alone.state.duration:1e7),false);
}
void Desktop::soloVolume(int percent){
    if(room.online()||!alone.state.valid||alone.state.localVolume<0)return;
    alone.volume=alone.state.localVolume=qBound(0,percent,100);
    emit soloChanged();
    soloRun();
}
