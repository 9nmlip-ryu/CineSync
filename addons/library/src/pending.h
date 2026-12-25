#pragma once
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMetaType>
#include <QVBoxLayout>

// A window for work that has to be waited for: what is being done, and a way to stop it.
// The & that is written meanwhile belongs to the client. An older one shows the text alone.
class Pending final:public QDialog {
    Q_OBJECT
    QWidget *line=nullptr;
    QLabel *plain=nullptr;
public:
    Pending(const QString &title,const QString &text){
        setWindowTitle(title);setMinimumWidth(380);
        auto all=new QVBoxLayout(this);all->setSpacing(14);
        if(const auto type=QMetaType::fromName("WaitingLine*").metaObject())
            line=qobject_cast<QWidget*>(type->newInstance(Q_ARG(QString,text)));
        if(!line){line=plain=new QLabel(text);plain->setWordWrap(true);}
        line->setMinimumHeight(28);all->addWidget(line);
        auto keys=new QDialogButtonBox(QDialogButtonBox::Cancel);all->addWidget(keys);
        connect(keys,&QDialogButtonBox::rejected,this,&QDialog::reject);
    }
    void say(const QString &text){
        if(plain)plain->setText(text);
        else QMetaObject::invokeMethod(line,"setText",Q_ARG(QString,text),Q_ARG(bool,true));
    }
};
