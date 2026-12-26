#include "voice.h"
#include "brand.h"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
QLabel *label(const QString &text,int size,bool muted=false){
    auto w=new QLabel(text);
    w->setTextFormat(Qt::PlainText);
    w->setStyleSheet(QString("font-size:%1px;").arg(size)+(muted?"color:#969fae;":""));
    return w;
}
class Preview final:public QScrollArea{
    QImage image;
    QLabel *canvas=new QLabel;
    QLabel *amount;
    double factor=1;
    bool automatic=true;
public:
    Preview(QImage img,QLabel *percent):image(img),amount(percent){
        setObjectName("imageViewport");setWidget(canvas);setAlignment(Qt::AlignCenter);
        setFrameShape(QFrame::NoFrame);canvas->setScaledContents(true);
        canvas->setPixmap(QPixmap::fromImage(image));
    }
    void scaleBy(double step){
        automatic=step==0;
        double ratio=automatic?qMin(1.,qMin(double(maximumViewportSize().width())/image.width(),
                                             double(maximumViewportSize().height())/image.height())):
                                step<0?1.:qBound(.025,factor*step,6.);
        if(ratio<=0)return;
        auto old=factor;factor=ratio;
        auto center=[&](QScrollBar *bar){return qRound((bar->value()+bar->pageStep()/2.)*factor/old-bar->pageStep()/2.);};
        auto x=center(horizontalScrollBar()),y=center(verticalScrollBar());
        canvas->resize((image.size()*factor).expandedTo({1,1}));
        horizontalScrollBar()->setValue(x);verticalScrollBar()->setValue(y);
        amount->setText(QString::number(qRound(100*factor))+"%");
    }
    void resizeEvent(QResizeEvent *event)override{
        QScrollArea::resizeEvent(event);if(automatic)scaleBy(0);
    }
    void wheelEvent(QWheelEvent *event)override{
        if(event->modifiers()&Qt::ControlModifier){
            scaleBy(event->angleDelta().y()>0?1.25:.8);event->accept();
        }else QScrollArea::wheelEvent(event);
    }
};
qint64 change(const QVariantMap &a,const QVariantMap &b,QString field){
    return qMax<qint64>(0,b.value(field).toLongLong()-a.value(field).toLongLong());
}
class NetworkChart final:public QWidget{
public:
    QVariantList data;
    bool online=false,light=false;
    // Until there are two samples there is no line to draw.
    WaitingLine *first=new WaitingLine("正在采样…",this);
    void resizeEvent(QResizeEvent *)override{first->setGeometry(width()/2-60,height()/2-14,130,28);}
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);p.setBrush(QColor(light?"#eef1f5":"#1a1d24"));p.drawRoundedRect(rect(),10,10);
        QColor gray(light?"#546171":"#a7afbf"),green("#45be94"),blue("#599dfe"),orange("#ff9346");
        p.setPen(gray);
        if(data.size()<2){if(!online)p.drawText(rect(),Qt::AlignCenter,"连接语音后显示");return;}
        const double span=(width()-66)/60.,base=height()*.57;
        const auto now=data.last().toMap()["time"].toLongLong();
        int limit=100;double peak=1;
        QVariantMap prev;
        for(auto v:data){
            auto m=v.toMap();limit=qMax(limit,qMax(m["tcpMs"].toInt(),m["udpMs"].toInt()));
            if(!prev.isEmpty())peak=qMax(peak,double(qMax(change(prev,m,"sent"),change(prev,m,"received"))));
            prev=m;
        }
        p.drawText(10,20,QString::number(limit)+" ms");p.drawText(10,base,"0 ms");
        p.drawText(10,height()-10,"60 s");p.drawText(width()-43,height()-10,"现在");
        p.setPen(QColor(light?"#d0d5df":"#333945"));
        for(int j=0;j<=4;++j){auto y=16+(base-16)*j/4.;p.drawLine(54,y,width()-12,y);}
        prev.clear();double last=0;
        for(auto v:data){
            auto m=v.toMap();
            double x=width()-12-(now-m["time"].toLongLong())/1000.*span;
            p.fillRect(QRectF(x-span,base+10,span+1,6),m["udp"].toBool()?green:orange);
            if(!prev.isEmpty()){
                for(auto key:{"tcpMs","udpMs"}){
                    auto y=[&](double ms){return base-ms*(base-16)/limit;};
                    int a=prev[key].toInt(),b=m[key].toInt();
                    p.setPen(QPen(key==QString("tcpMs")?blue:green,2));
                    if(a>=0&&b>=0)p.drawLine(QPointF(last,y(a)),QPointF(x,y(b)));
                }
                for(int j=0;j<2;++j){
                    auto h=(height()-base-50)*change(prev,m,j?"received":"sent")/peak;
                    p.fillRect(QRectF(x-span+j*span/2,height()-24-h,span*.42,h),j?blue:orange);
                }
                if(change(prev,m,"upLost")+change(prev,m,"downLost")){
                    p.setPen(Qt::NoPen);p.setBrush(QColor("#ef6262"));p.drawEllipse(QPointF(x,base+23),3,3);
                }
            }
            prev=m;last=x;
        }
    }
};
}
bool pictureDialog(QImage image,QString dest){
    if(image.isNull())return false;
    QDialog d;d.setWindowTitle(dest.isEmpty()?"查看图片":"预览图片");d.setObjectName("pictureDialog");
    QVBoxLayout layout(&d);layout.setContentsMargins(14,14,14,14);layout.setSpacing(10);
    if(!dest.isEmpty())layout.addWidget(label("发送到 "+dest,15));
    auto percent=label("",13,true);percent->setMinimumWidth(42);percent->setAlignment(Qt::AlignCenter);
    auto view=new Preview(image,percent);layout.addWidget(view,1);
    auto bar=new QHBoxLayout;layout.addLayout(bar);
    auto button=[&](QString name,auto fn){
        auto b=new QPushButton(name);b->setAutoDefault(false);bar->addWidget(b);
        QObject::connect(b,&QPushButton::clicked,&d,fn);return b;
    };
    button("−",[=]{view->scaleBy(.8);})->setObjectName("zoomOut");bar->addWidget(percent);
    button("+",[=]{view->scaleBy(1.25);})->setObjectName("zoomIn");
    button("原大",[=]{view->scaleBy(-1);});button("适应",[=]{view->scaleBy(0);});bar->addStretch();
    if(dest.isEmpty()){
        button("复制",[&]{QApplication::clipboard()->setImage(image);});
        button("另存为",[&]{
            auto path=QFileDialog::getSaveFileName(&d,"保存图片","MnC.png","PNG (*.png)");
            if(!path.isEmpty()&&!image.save(path,"PNG"))QMessageBox::warning(&d,"保存失败","请检查目标目录");
        });
    }else button("取消",[&]{d.reject();});
    auto done=button(dest.isEmpty()?"关闭":"发送图片",[&]{d.accept();});done->setObjectName("brand");
    auto bounds=d.screen()->availableSize();d.resize(qMin(790,int(bounds.width()*.88)),qMin(570,int(bounds.height()*.86)));
    return d.exec()==QDialog::Accepted;
}
void showVoiceDiag(Voice &voice){
    QDialog d;d.setObjectName("voiceDiagnostics");d.setWindowTitle("语音网络诊断");d.resize(640,560);
    QVBoxLayout layout(&d);layout.setContentsMargins(20,20,20,20);layout.setSpacing(11);
    auto title=label("",18),hint=label("",13,true);
    layout.addWidget(title);layout.addWidget(hint);
    auto cards=new QGridLayout;layout.addLayout(cards);cards->setSpacing(8);
    bool light=d.palette().color(QPalette::Window).lightness()>130;
    if(qApp->styleSheet().contains("#101216"))light=false;
    QList<QLabel*> values;
    for(auto name:{"当前路径","TCP 往返","UDP 往返","上行丢包","下行丢包","切换","往返抖动","语音包抖动"}){
        auto tile=new QFrame;tile->setFixedHeight(51);
        tile->setObjectName("metric");tile->setStyleSheet(QString("QFrame#metric{border-radius:9px;background:%1}").arg(light?"#eef1f5":"#2b2e37"));
        auto box=new QVBoxLayout(tile);box->setContentsMargins(10,5,5,5);box->setSpacing(0);
        auto value=label("—",17);values<<value;
        box->addWidget(label(name,12,true));box->addWidget(value);int index=values.size()-1;cards->addWidget(tile,index/4,index%4);
        if(index==7)tile->setToolTip("最近 2 秒内各说话者的语音包到达抖动，显示其中的最大值");
    }
    layout.addWidget(label("线：蓝 TCP 往返、绿 UDP 往返    ·    色带：绿 UDP、橙 TCP    ·    柱：橙 发出、蓝 收到    ·    红点：有丢包",12,true));
    auto chart=new NetworkChart;chart->setMinimumHeight(165);chart->light=light;layout.addWidget(chart,1);
    layout.addWidget(label("最近事件",13));auto events=label("",12,true);layout.addWidget(events);
    events->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);events->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto row=new QHBoxLayout;layout.addLayout(row);row->addStretch();
    auto copy=new QPushButton("复制诊断摘要"),done=new QPushButton("完成");done->setObjectName("brand");
    row->addWidget(copy);row->addWidget(done);
    QObject::connect(done,&QPushButton::clicked,&d,&QDialog::accept);
    QObject::connect(copy,&QPushButton::clicked,&d,[&]{
        QApplication::clipboard()->setText(voice.summary());copy->setText("已复制");
        QTimer::singleShot(1600,copy,[copy]{copy->setText("复制诊断摘要");});
    });
    auto refresh=[&]{
        auto info=voice.info();bool live=voice.online()&&!info["demo"].toBool();
        title->setText(live?info["title"].toString()+"  ·  "+info["room"].toString():"语音未连接");
        hint->setText(!live?"连接语音服务器后，这里会显示实时线路情况。":
            info["udp"].toBool()?"正在使用 UDP 传输语音，显示最近 60 秒。":"正在使用 TCP 传输语音，显示最近 60 秒。");
        chart->online=live;chart->data=voice.networkHistory();chart->update();copy->setEnabled(live);
        events->setText(live?voice.networkEvents().mid(0,8).join("\n"):QString());
        for(auto w:values)w->setText("—");
        if(!live||chart->data.isEmpty())return;
        auto first=chart->data.first().toMap(),last=chart->data.last().toMap();
        values[0]->setText(last["udp"].toBool()?"UDP":"TCP");
        for(int j=0;j<2;++j){
            int ms=last[j?"udpMs":"tcpMs"].toInt();
            if(ms>=0)values[1+j]->setText(QString::number(ms)+" ms");
            auto lost=change(first,last,j?"downLost":"upLost"),total=lost+change(first,last,j?"downGood":"upGood");
            if(total>=20)values[3+j]->setText(QString::number(lost*100./total,'f',1)+"%");
        }
        values[5]->setText(QString::number(change(first,last,"switches")));
        if(last["jitter"].toInt()>=0)values[6]->setText(last["jitter"].toString()+" ms");
        if(last.value("audioJitter",-1).toInt()>=0)values[7]->setText(last["audioJitter"].toString()+" ms");
    };
    QTimer timer;QObject::connect(&timer,&QTimer::timeout,&d,refresh);timer.start(1000);refresh();d.exec();
}
