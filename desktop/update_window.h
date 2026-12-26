#pragma once
#include "brand.h"
#include <QApplication>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <atomic>
#include <functional>

// What the worker reports and the only thing the window may ask of it.
// Nothing here takes part in deciding whether a package can be trusted.
struct UpdateProgress {
    enum Step {Compare,Download,Verify,Probe};
    std::atomic_bool stop=false;
    std::function<void(Step,qint64,qint64)> tell;
    void report(Step step,qint64 done=0,qint64 total=0){if(tell&&!stop)tell(step,done,total);}
};
// One window from the check to the restart, so that every end is visible.
class UpdateWindow final:public QDialog {
    WaitingLine *headline;
    QLabel *detail;
    QProgressBar *bar;
    QPushButton *accept,*other;
    std::function<void()> onAccept,onOther,onClose;
    void press(std::function<void()> &which){
        // The action may put the next state, with new actions, in place.
        if(auto run=which)run();
    }
public:
    // Left behind when the program quits with this window open.
    std::function<void()> abandon;
    UpdateWindow(){
        setWindowTitle("M&C 更新");setMinimumWidth(430);
        setAttribute(Qt::WA_QuitOnClose,false);
        auto all=new QVBoxLayout(this);all->addWidget(new LogoLine);
        headline=new WaitingLine({});headline->words()->setObjectName("updateHeadline");headline->setStyleSheet("font-weight:600");headline->setMinimumHeight(24);all->addWidget(headline);
        detail=new QLabel;detail->setObjectName("updateDetail");
        detail->setTextFormat(Qt::PlainText);detail->setWordWrap(true);all->addWidget(detail);
        // Room for two lines, or the window would change height with every state.
        detail->setAlignment(Qt::AlignTop);detail->setMinimumHeight(detail->fontMetrics().lineSpacing()*2+6);
        bar=new QProgressBar;bar->setTextVisible(false);bar->setAccessibleName("更新进度");all->addWidget(bar);
        auto hold=bar->sizePolicy();hold.setRetainSizeWhenHidden(true);bar->setSizePolicy(hold);
        auto row=new QHBoxLayout;row->addStretch();
        other=new QPushButton;accept=new QPushButton;accept->setObjectName("brand");accept->setDefault(true);
        row->addWidget(other);row->addWidget(accept);all->addLayout(row);
        connect(accept,&QPushButton::clicked,this,[this]{press(onAccept);});
        connect(other,&QPushButton::clicked,this,[this]{press(onOther);});
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{if(abandon)abandon();hide();});
    }
    // A caption without text hides its button. Without onClose the window just hides.
    void actions(const QString &yes,std::function<void()> run,const QString &no,std::function<void()> decline,std::function<void()> closing={}){
        accept->setText(yes);accept->setVisible(!yes.isEmpty());onAccept=std::move(run);
        other->setText(no);other->setVisible(!no.isEmpty());onOther=std::move(decline);onClose=std::move(closing);
        (yes.isEmpty()?other:accept)->setFocus();
    }
    // value: 0 to 1000, -1 while the length is unknown: the & is written instead, -2 for no bar.
    void state(const QString &title,const QString &text,int value){
        headline->setText(title,value==-1);detail->setText(text);
        bar->setVisible(value>=0);
        if(value>=0){bar->setRange(0,1000);bar->setValue(value);}
    }
    void progress(UpdateProgress::Step step,qint64 done,qint64 total){
        const auto mb=[](qint64 bytes){return QString::number(bytes/1048576.,'f',1);};
        const auto part=[&](int from,int to){return from+(total>0?int((to-from)*qBound(0.,double(done)/total,1.)):0);};
        const QString calm="关闭此窗口不会停止下载，当前版本可以继续使用。";
        if(step==UpdateProgress::Compare)state("正在比对本机文件",calm,-1);
        else if(step==UpdateProgress::Download)state(QString("正在下载  %1 / %2 MB").arg(mb(done),mb(total)),calm,part(0,850));
        else if(step==UpdateProgress::Verify)state("正在校验并准备新版",calm,part(850,950));
        else state("新版正在自检","正在独立目录中试启动，通常需要几秒。当前版本没有改动。",970);
    }
    void bringForward(){show();raise();activateWindow();}
    void reject()override{
        if(auto run=onClose)run();
        else hide();
    }
};
