#include "../desktop.h"
#include <QApplication>
#include <QWidget>
#include <QFile>
#include <QTemporaryDir>
#include <QEventLoop>
#include <QTimer>
#include <QtConcurrentRun>

namespace {
// Synthetic silence only. No microphone, Keychain entries, real rooms or saved profiles.
bool writeFixture(QString path){
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly))return false;
    const int bytes=4*48000*2;
    QDataStream out(&f);out.setByteOrder(QDataStream::LittleEndian);
    f.write("RIFF");out<<quint32(bytes+36);
    f.write("WAVEfmt ");out<<quint32(16)<<quint16(1)<<quint16(1)<<quint32(48000)
        <<quint32(96000)<<quint16(2)<<quint16(16);
    f.write("data");out<<quint32(bytes);
    return f.write(QByteArray(bytes,0))==bytes;
}
LaunchResult openFixture(const QString &file){
    QEventLoop loop;
    QFutureWatcher<LaunchResult> watcher;
    QObject::connect(&watcher,&QFutureWatcher<LaunchResult>::finished,&loop,&QEventLoop::quit);
    QTimer::singleShot(15000,&loop,&QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run(launchAndVerify,QString{},QVariantMap{{"path",file}},PotTarget{}));
    loop.exec();
    if(!watcher.isFinished())return {"播放器线程超时"};
    return watcher.result();
}
}
int macChecks(){
    if(!QSslSocket::supportsSsl()){qCritical()<<"Missing TLS";return 41;}
    VoiceAudio audio(true);
    audio.configure({{"receiveFilter",1}});
    audio.start();audio.receive(1,VoiceAudio::testTone());
    if(!audio.decoded()||!audio.noiseAvailable()){qCritical()<<"Opus or RNNoise unavailable";return 42;}
    QTemporaryDir temp;
    const auto a=temp.filePath("片源 A.wav"),b=temp.filePath("片源 B.wav");
    if(!temp.isValid()||!writeFixture(a)||!writeFixture(b))return 43;
    auto first=openFixture(a);
    if(!first.window){qCritical()<<"Player open failed"<<first.message;return 44;}
    auto epoch=std::make_shared<std::atomic_uint64_t>(1);
    const PotTarget initial{first.window,a};
    exchangePlayer(initial,{true,false,1.75,36},epoch,1);
    auto sample=exchangePlayer(initial,{},epoch,1);
    if(!sample.valid||sample.playing||qAbs(sample.position-1.75)>.1||sample.localVolume!=36||qAbs(sample.duration-4)>.1){
        qCritical()<<"Unexpected timeline"<<sample.position<<sample.duration<<sample.localVolume;return 45;
    }
    ++*epoch;
    if(exchangePlayer(initial,{true,true,0},epoch,1).valid)return 46;
    const auto second=openFixture(b);
    if(!second.window||second.window==first.window||openPlayers().size()!=1||exchangePlayer(initial,{},epoch,2).valid)return 47;
    for(auto widget:QApplication::topLevelWidgets())widget->close();
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    qInfo()<<"TLS, simulated Opus and RNNoise, local playback, pause, seek, volume and file replacement passed";
    return 0;
}
