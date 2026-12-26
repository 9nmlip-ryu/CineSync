#include "platform_paths.h"
#include "desktop.h"
#include "brand.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDir>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QComboBox>
#include <QUdpSocket>
#include <QTimeZone>
#include <QRegularExpression>
#include <QtEndian>
#include <QtConcurrentRun>
#include <cmath>

namespace {
QString code(const QDateTime &at,int start){
    return at.toUTC().toString("'T-'yyyyMMdd-HHmmss'Z-'")+QString::number(start);
}
bool parse(QString s,QDateTime &at,int &start){
    auto m=QRegularExpression(R"(^T-(\d{8})-(\d{6})Z-(\d{1,7})$)").match(s.trimmed());
    if(!m.hasMatch())return false;
    QDateTime dt(QDate::fromString(m.captured(1),"yyyyMMdd"),QTime::fromString(m.captured(2),"HHmmss"),QTimeZone::UTC);
    if(!dt.isValid())return false;
    at=dt.toLocalTime();start=m.captured(3).toInt();return true;
}
qint64 clockMs(){return QDateTime::currentMSecsSinceEpoch();}
quint64 ntp(qint64 ms){
    return (quint64(ms/1000+2208988800LL)<<32)+((quint64(ms%1000)<<32)/1000);
}
qint64 fromNtp(quint64 t,qint64 nearMs){
    // Unfold the NTP era nearest to the local clock (the seconds field wraps in 2036).
    const auto seconds=qint32(quint32(t>>32)-quint32(nearMs/1000+2208988800LL));
    return (nearMs/1000+seconds)*1000+((quint64(quint32(t))*1000)>>32);
}
struct Correction {bool valid=false;qint64 offset=0,delay=0;};
Correction decode(QByteArray packet,qint64 t1,qint64 t4){
    if(packet.size()<48||(packet[0]&7)!=4||((uchar(packet[0])>>6)==3)||!packet[1]||uchar(packet[1])>15||
       qFromBigEndian<quint64>(packet.constData()+24)!=ntp(t1))return {};
    auto t2=fromNtp(qFromBigEndian<quint64>(packet.constData()+32),t1);
    auto t3=fromNtp(qFromBigEndian<quint64>(packet.constData()+40),t1);
    auto delay=t4-t1-(t3-t2),offset=(t2-t1+t3-t4)/2;
    if(t3<t2||delay<0||delay>2000||qAbs(offset)>300000)return {};
    return {true,offset,delay};
}
Correction measure(){
    for(const auto site:{"ntp.nict.jp","time.windows.com","pool.ntp.org"}){
        QUdpSocket socket;
        socket.connectToHost(site,123);
        if(!socket.waitForConnected(1400))continue;
        Correction best;
        for(int n=0;n<3;n++){
            QByteArray packet(48,0);packet[0]=0x23;
            auto t1=clockMs();
            qToBigEndian(ntp(t1),packet.data()+40);
            if(socket.write(packet)!=48||!socket.waitForReadyRead(1300))break;
            auto value=decode(socket.read(512),t1,clockMs());
            if(value.valid&&(!best.valid||value.delay<best.delay))best=value;
        }
        if(best.valid)return best;
    }
    return {};
}
}
void Desktop::networkClock(){
    if(clockReport=="正在校时…")return;
    clockReport="正在校时…";emit playbackChanged();
    auto job=new QFutureWatcher<Correction>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job]{
        job->deleteLater();
        const auto sample=job->result();
        if(sample.valid)room.updateNetworkClock(sample.offset);
        clockReport=sample.valid?QString("网络时差 %1 ms · 往返 %2 ms").arg(sample.offset).arg(sample.delay):"网络校时失败，保留当前时钟";
        emit room.event(clockReport);emit playbackChanged();
    });
    job->setFuture(QtConcurrent::run(measure));
}
bool scheduleTest(){
    QDateTime t;int start=0;
    if(!parse("T-20261216-110517Z-270",t,start)||start!=270||code(t,start)!="T-20261216-110517Z-270"||
       parse("T-20260230-120000Z-1",t,start)||parse("T-20260216-110517Z--2",t,start))return false;
    for(qint64 time:{1700000000000LL,2200000000000LL}){
        QByteArray p(48,0);p[0]=0x24;p[1]=2;
        for(int n:{24,32,40})qToBigEndian(ntp(time+(n==24?0:125)),p.data()+n);
        auto r=decode(p,time,time+50);
        if(!r.valid||r.offset!=100||decode(p,time+50,time+100).valid)return false;
    }
    return true;
}
void soloSchedule(Desktop &app){
    if(app.room.connected())return;
    extern QList<PotTarget> openPlayers();
    auto players=openPlayers();
    QDialog d;d.setWindowTitle("单机定时播放");d.setMinimumWidth(460);
    QFormLayout f(&d);
    auto selected=new QComboBox;selected->setMaximumWidth(380);
    for(auto p:players)selected->addItem(QString("窗口 %1  ·  ").arg(selected->count()+1)+QFileInfo(p.path).fileName()+"  ·  "+QFileInfo(p.path).dir().dirName());
    if(players.isEmpty())selected->addItem(QString("先在 %1 打开本地影片，再重新进入").arg(platform::player));
    auto at=new QDateTimeEdit(QDateTime::currentDateTime().addSecs(120));at->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    auto pos=new QSpinBox;pos->setRange(0,9999999);pos->setSuffix(" 秒");
    auto input=new QLineEdit;input->setMaxLength(40);input->setPlaceholderText("粘贴 T- 开头的约定码");
    auto fill=new QPushButton("填入约定码");auto copy=new QPushButton("复制约定码");
    auto sync=new QPushButton("网络校时");auto info=new WaitingLine({});info->setText("使用本机时间，不修改系统时钟");
    auto run=new QPushButton("暂停到起点并等待播放");run->setEnabled(!players.isEmpty());
    auto stop=new QPushButton("关闭");
    auto msg=new QLabel("双方使用同一约定码，保留这个窗口至开播。");msg->setWordWrap(true);
    f.addRow("播放器",selected);f.addRow("本机时间",at);f.addRow("起点",pos);
    f.addRow(input,fill);f.addRow(copy);f.addRow(sync,info);f.addRow(msg);f.addRow(run,stop);
    qint64 offset=qRound64(app.room.referenceOffset()*1000),due=0;
    auto probe=new QFutureWatcher<Correction>(&d);
    QTimer timer;timer.setTimerType(Qt::PreciseTimer);
    auto epoch=std::make_shared<std::atomic_uint64_t>(1);
    QObject::connect(sync,&QPushButton::clicked,&d,[&]{
        sync->setEnabled(false);run->setEnabled(false);info->setText("正在查询网络时间…",true);
        probe->setFuture(QtConcurrent::run(measure));
    });
    QObject::connect(probe,&QFutureWatcher<Correction>::finished,&d,[&]{
        auto result=probe->result();offset=result.offset;
        info->setText(result.valid?QString("时差 %1 ms，往返 %2 ms").arg(offset).arg(result.delay):"未能校时，使用本机时间");
        sync->setEnabled(true);run->setEnabled(!players.isEmpty());
    });
    QObject::connect(fill,&QPushButton::clicked,&d,[&]{
        QDateTime t;int p;
        if(!parse(input->text(),t,p)){msg->setText("约定码格式无效");return;}
        at->setDateTime(t);pos->setValue(p);msg->setText("已换算为本地时间，请确认起点和时间。");
    });
    QObject::connect(copy,&QPushButton::clicked,&d,[&]{
        QApplication::clipboard()->setText(code(at->dateTime(),pos->value()));msg->setText("已复制约定码");
    });
    QObject::connect(stop,&QPushButton::clicked,&d,&QDialog::reject);
    QObject::connect(run,&QPushButton::clicked,&d,[&]{
        if(app.room.connected()||players.isEmpty())return;
        due=at->dateTime().toSecsSinceEpoch()*1000-offset;
        if(due-clockMs()<2000){msg->setText("请设置至少两秒后的开播时间");return;}
        auto target=players.at(selected->currentIndex());
        auto state=exchangePlayer(target,{},epoch,1);
        if(!state.valid||pos->value()>=state.duration||!exchangePlayer(target,{true,false,double(pos->value())},epoch,1).valid){
            msg->setText("请核对起点和播放器中的影片");return;
        }
        for(QWidget *w:QList<QWidget*>{selected,at,pos,input,fill,sync,run})w->setEnabled(false);
        stop->setText("取消定时");timer.start(30);
    });
    QObject::connect(&timer,&QTimer::timeout,&d,[&]{
        qint64 ms=due-clockMs();
        if(ms>0&&!app.room.connected()){msg->setText(QString("距开播 %1 秒").arg((ms+999)/1000));return;}
        timer.stop();stop->setText("关闭");
        if(app.room.connected()||ms<-2000){msg->setText("已加入影厅或超过约定时间，任务取消");return;}
        auto result=exchangePlayer(players.at(selected->currentIndex()),{true,true,pos->value()-ms/1000.},epoch,1);
        msg->setText(result.valid?"已按计划播放":"播放器已关闭或已换片，定时已取消");
    });
    d.exec();timer.stop();++*epoch;
}
