#include "../desktop.h"
#include <QThread>
#include <optional>
#include <QApplication>
#include <QAudioOutput>
#include <QAudioDevice>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QBoxLayout>
#include <QComboBox>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QMediaMetaData>
#include <QPointer>
#include <QPushButton>
#include <QSemaphore>
#include <QShortcut>
#include <QSlider>
#include <QVideoWidget>

namespace {
// All player objects live on the UI thread. A bounded wait avoids blocking shutdown
// when the room is waiting for its last outstanding worker.
template<class T,class F> T onUi(F work,int timeout=500){
    if(QThread::currentThread()==qApp->thread())return work();
    struct Reply { QSemaphore done; T value{}; std::atomic_bool cancelled=false; };
    auto reply=std::make_shared<Reply>();
    QMetaObject::invokeMethod(qApp,[reply,work]{
        if(!reply->cancelled)reply->value=work();
        reply->done.release();
    },Qt::QueuedConnection);
    if(reply->done.tryAcquire(1,timeout))return reply->value;
    reply->cancelled=true;
    return {};
}
class Cinema final:public QWidget {
public:
    QString path;
    quintptr id=0;
    QMediaPlayer player;
    QAudioOutput audio;
    Cinema(){
        setAttribute(Qt::WA_DeleteOnClose);
        resize(940,575);
        auto layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,6);
        auto video=new QVideoWidget;
        layout->addWidget(video,1);
        auto row=new QHBoxLayout;
        layout->addLayout(row);
        auto toggle=new QPushButton("播放");
        auto time=new QSlider(Qt::Horizontal);
        auto volume=new QSlider(Qt::Horizontal);
        auto subtitles=new QComboBox;
        auto full=new QPushButton("全屏");
        volume->setFixedWidth(96);volume->setRange(0,100);volume->setValue(70);
        row->addWidget(toggle);row->addWidget(time,1);row->addWidget(subtitles);
        row->addWidget(volume);row->addWidget(full);
        if(!audio.device().isNull())player.setAudioOutput(&audio);
        player.setVideoOutput(video);audio.setVolume(.7f);
        auto play=[this]{if(player.isPlaying())player.pause();else player.play();};
        connect(toggle,&QPushButton::clicked,this,play);
        connect(new QShortcut(Qt::Key_Space,this),&QShortcut::activated,this,play);
        connect(full,&QPushButton::clicked,this,[this]{isFullScreen()?showNormal():showFullScreen();});
        connect(new QShortcut(Qt::Key_Escape,this),&QShortcut::activated,this,[this]{showNormal();});
        connect(&player,&QMediaPlayer::playbackStateChanged,this,[toggle,this]{toggle->setText(player.isPlaying()?"暂停":"播放");});
        connect(&player,&QMediaPlayer::durationChanged,this,[time](qint64 d){time->setRange(0,int(d));});
        connect(&player,&QMediaPlayer::positionChanged,this,[time](qint64 p){if(!time->isSliderDown())time->setValue(int(p));});
        connect(time,&QSlider::sliderReleased,this,[this,time]{player.setPosition(time->value());});
        connect(volume,&QSlider::valueChanged,this,[this](int v){audio.setVolume(v/100.f);});
        connect(&audio,&QAudioOutput::volumeChanged,this,[volume](float v){volume->setValue(qRound(v*100));});
        connect(&player,&QMediaPlayer::tracksChanged,this,[this,subtitles]{
            subtitles->clear();subtitles->addItem("关闭字幕");
            for(int i=0;i<player.subtitleTracks().size();i++)subtitles->addItem(QString("字幕 %1").arg(i+1));
            subtitles->setCurrentIndex(player.activeSubtitleTrack()+1);
        });
        connect(subtitles,&QComboBox::activated,this,[this](int i){player.setActiveSubtitleTrack(i-1);});
        connect(&player,&QMediaPlayer::errorOccurred,this,[this]{setWindowTitle("无法播放 · "+player.errorString());});
    }
};
QPointer<Cinema> current;
quintptr serial=0;
}
QString locatePlayer(const QString &){return QCoreApplication::applicationFilePath();}
QList<PotTarget> openPlayers(){
    return onUi<QList<PotTarget>>([]{
        QList<PotTarget> players;
        if(current&&current->isVisible())players.append(PotTarget{current->id,current->path});
        return players;
    });
}
QString playerTitle(quintptr id){
    for(const auto &item:openPlayers())if(item.window==id)return QFileInfo(item.path).fileName();
    return {};
}
LaunchResult launchAndVerify(const QString &,const QVariantMap &record,PotTarget){
    const auto path=record.value("path").toString();
    if(!QFileInfo(path).isFile())return {"本地文件不可用"};
    auto id=onUi<quintptr>([path]{
        if(!current||!current->isVisible())current=new Cinema;
        current->player.stop();
        current->path=path;current->id=++serial;
        current->setWindowTitle(QFileInfo(path).fileName());
        current->player.setSource(QUrl::fromLocalFile(path));
        current->show();current->raise();current->player.play();
        return current->id;
    },3000);
    if(!id)return {"播放器初始化超时"};
    QDeadlineTimer deadline(8000);
    while(!deadline.hasExpired()&&!QCoreApplication::closingDown()){
        auto ready=onUi<std::optional<LaunchResult>>([id]()->std::optional<LaunchResult>{
            if(!current||current->id!=id)return LaunchResult{"播放器已关闭或切换片源"};
            const auto &player=current->player;
            if(player.error()!=QMediaPlayer::NoError)
                return LaunchResult{"无法打开影片 · "+player.errorString()};
            if(player.duration()<=0)return std::nullopt;
            return LaunchResult{"已打开 · "+QFileInfo(current->path).fileName(),id};
        },1500);
        if(ready)return *ready;
        QThread::msleep(40);
    }
    return {"读取媒体时长超时，请重新打开文件"};
}
Transport exchangePlayer(const PotTarget &target,Command cmd,const Epoch &epoch,quint64 generation){
    return onUi<Transport>([=]()->Transport{
        if(epoch->load()!=generation||!current||current->id!=target.window||current->path!=target.path||!current->isVisible())return {};
        auto &p=current->player;
        if(p.error()!=QMediaPlayer::NoError)return {};
        // As with PotPlayer: stamp the read, and advance a playing target by the
        // time it took to reach the player.
        QElapsedTimer read;read.start();
        double at=cmd.position;
        if(cmd.active){
            if(cmd.playing&&cmd.issued>0)at+=qBound(qint64(0),read.msecsSinceReference()-cmd.issued,qint64(1000))/1000.;
            if(!cmd.playing)p.pause();
            auto pos=qRound64(at*1000);
            if(qAbs(p.position()-pos)>40)p.setPosition(pos);
            if(cmd.playing)p.play();
        }
        if(cmd.localVolume>=0)current->audio.setVolume(qBound(0,cmd.localVolume,100)/100.f);
        return {true,cmd.active?cmd.playing:p.isPlaying(),cmd.active?at:p.position()/1000.,
            p.duration()/1000.,qRound(current->audio.volume()*100),read.msecsSinceReference()};
    });
}
// System loopback is intentionally unavailable until ScreenCaptureKit permission is supported.
bool startLoopback(Room *){return false;}
void stopLoopback(Room *){}
