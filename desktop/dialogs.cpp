#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLayout>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QWindow>
#include <QBoxLayout>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <algorithm>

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
// Shared look for every dialog: roomy margins, one primary (default) button that
// Enter always triggers, styled by the :default rule in dark.qss / light.qss.
void polish(QDialog *dialog){
    if(dialog->inherits("QFileDialog"))return;
    if(auto layout=dialog->layout()){
        const auto m=layout->contentsMargins();
        if(m.left()<18||m.top()<16)layout->setContentsMargins(qMax(22,m.left()),qMax(20,m.top()),qMax(22,m.right()),qMax(18,m.bottom()));
        if(auto form=qobject_cast<QFormLayout*>(layout)){
            form->setVerticalSpacing(qMax(12,form->verticalSpacing()));
            form->setHorizontalSpacing(qMax(14,form->horizontalSpacing()));
            form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        }else if(qobject_cast<QBoxLayout*>(layout)&&layout->spacing()<10)layout->setSpacing(10);
    }
    if(qobject_cast<QMessageBox*>(dialog)||qobject_cast<QInputDialog*>(dialog))dialog->setMinimumWidth(qMax(dialog->minimumWidth(),380));
    for(auto box:dialog->findChildren<QDialogButtonBox*>()){
        // A dialog that names no default still gets one primary button.
        const auto buttons=box->buttons();
        const bool hasDefault=std::any_of(buttons.cbegin(),buttons.cend(),[](QAbstractButton *b){
            auto p=qobject_cast<QPushButton*>(b);return p&&p->isDefault();});
        if(!hasDefault)for(auto b:buttons){
            const auto role=box->buttonRole(b);
            if(role==QDialogButtonBox::AcceptRole||role==QDialogButtonBox::YesRole){
                if(auto p=qobject_cast<QPushButton*>(b))p->setDefault(true);
                break;
            }
        }
    }
    // Enter always means the primary action; focus no longer moves the default.
    const auto pushes=dialog->findChildren<QPushButton*>();
    const bool anyDefault=std::any_of(pushes.cbegin(),pushes.cend(),[](QPushButton *b){return b->isDefault();});
    for(auto b:pushes){
        if(!anyDefault&&b->objectName()=="brand"){b->setDefault(true);continue;}
        if(!b->isDefault())b->setAutoDefault(false);
    }
}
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
        polish(box);
        return false;
    }
};
}
void setupDialogs(QApplication &app){app.installEventFilter(new DialogStyle(&app));}
