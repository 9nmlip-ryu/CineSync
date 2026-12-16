#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLayout>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QWindow>

namespace {
// Keep the original dialog's layout, default button, tab order and reject logic.
class Heading final : public QWidget {
    QDialog *box;
    QLabel *text;
    QPushButton *close;
    QPropertyAnimation reveal;
    void arrange(){
        setGeometry(0,0,box->width(),48);
        text->setGeometry(19,9,qMax(0,width()-76),35);
        text->setText(text->fontMetrics().elidedText(box->windowTitle(),Qt::ElideRight,text->width()));
        close->setGeometry(width()-44,10,32,32);
    }
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton&&box->windowHandle())box->windowHandle()->startSystemMove();
    }
    bool eventFilter(QObject *obj,QEvent *event)override{
        if(obj!=box)return false;
        if(event->type()==QEvent::Resize||event->type()==QEvent::WindowTitleChange)arrange();
        if(event->type()==QEvent::Show){
            arrange();raise();show();
            if(qApp->platformName()=="windows"){reveal.stop();reveal.start();}
        }
        if(event->type()==QEvent::Hide){reveal.stop();box->setWindowOpacity(1);}
        return false;
    }
public:
    explicit Heading(QDialog *d):QWidget(d),box(d),text(new QLabel(this)),close(new QPushButton("×",this)),reveal(d,"windowOpacity"){
        setObjectName("dialogHeading");
        text->setAttribute(Qt::WA_TransparentForMouseEvents);
        text->setTextFormat(Qt::PlainText);
        text->setStyleSheet("font-size:19px;font-weight:600;background:transparent");
        close->setObjectName("flat");close->setAutoDefault(false);close->setFocusPolicy(Qt::NoFocus);
        close->setAccessibleName("关闭");close->setStyleSheet("font-size:20px;padding:0");
        connect(close,&QPushButton::clicked,d,&QWidget::close);
        reveal.setDuration(165);reveal.setStartValue(0.12);reveal.setEndValue(1.0);reveal.setEasingCurve(QEasingCurve::OutCubic);
        box->installEventFilter(this);
        arrange();
    }
};
class DialogStyle final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *obj,QEvent *e)override{
        if(e->type()!=QEvent::Polish)return false;
        auto box=qobject_cast<QDialog*>(obj);
        if(!box||!box->isWindow()||box->property("integrated").toBool())return false;
        box->setProperty("integrated",true);
        box->setWindowFlag(Qt::FramelessWindowHint);
        box->setContentsMargins(5,44,5,5);
        box->setMinimumWidth(qMax(300,box->minimumWidth()));
        if(box->objectName()=="pictureDialog"||box->inherits("QFileDialog"))
            box->setSizeGripEnabled(true);
        new Heading(box);
        return false;
    }
};
}
void setupDialogs(QApplication &app){app.installEventFilter(new DialogStyle(&app));}
