#include "voice.h"
#include "brand.h"
#include "mumble_wire.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

using namespace mumble;
namespace {
void buttons(QDialog &d,QLayout &layout){
    auto ok=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    layout.addWidget(ok);
    QObject::connect(ok,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    QObject::connect(ok,&QDialogButtonBox::rejected,&d,&QDialog::reject);
}
QString joinIds(const QList<quint64> &list){
    QStringList ids;for(auto n:list)ids<<QString::number(n);return ids.join(", ");
}
QByteArray groupForm(QWidget *owner,const Packet &p){
    QDialog d(owner);d.setWindowTitle("用户组");QFormLayout l(&d);
    auto name=new QLineEdit(p.text(1));name->setMaxLength(64);name->setReadOnly(p.t.contains(1));
    auto inc=new QLineEdit(joinIds(p.numbers.value(5))),exc=new QLineEdit(joinIds(p.numbers.value(6)));
    auto inherit=new QCheckBox("继承上级成员"),children=new QCheckBox("允许下级继承");
    inherit->setChecked(p.n.value(3,1));children->setChecked(p.n.value(4,1));
    l.addRow("组名",name);l.addRow(inherit);l.addRow(children);
    l.addRow("添加用户 ID",inc);l.addRow("排除用户 ID",exc);
    l.addRow(new QLabel("用逗号分隔已注册用户的数字 ID"));
    if(p.n.contains(7))l.addRow("继承的成员",new QLabel(joinIds(p.numbers.value(7)).left(80)));
    buttons(d,l);
    while(d.exec()){
        bool valid=!name->text().trimmed().isEmpty();
        auto data=str(1,name->text().trimmed())+num(2,0)+num(3,inherit->isChecked())+num(4,children->isChecked());
        QSet<uint> used;
        for(auto field:{inc,exc})for(auto part:field->text().split(QRegularExpression("[,，\\s]+"),Qt::SkipEmptyParts)){
            bool ok=false;uint user=part.toUInt(&ok);
            if(!ok||used.contains(user)){valid=false;break;}
            used.insert(user);data+=num(field==inc?5:6,user);
        }
        if(valid)return data;
        QMessageBox::information(&d,"用户组","请检查组名和用户 ID，ID 不可重复。");
    }
    return {};
}
QByteArray ruleForm(QWidget *owner,const Packet &p,bool root){
    QDialog d(owner);d.setWindowTitle("频道权限规则");QGridLayout l(&d);
    auto who=new QComboBox;who->addItems({"用户组","注册用户 ID"});who->setCurrentIndex(p.n.contains(4));
    auto target=new QLineEdit(p.n.contains(4)?QString::number(p.n[4]):p.text(5));
    target->setMaxLength(128);
    auto here=new QCheckBox("应用于本频道"),subs=new QCheckBox("应用于子频道");
    here->setChecked(p.n.value(1,1));subs->setChecked(p.n.value(2,1));
    l.addWidget(who,0,0);l.addWidget(target,0,1);l.addWidget(here,1,0);l.addWidget(subs,1,1);
    static const QStringList names{"编辑频道","穿越","进入","发言","禁言与拒听","移动成员","创建频道","关联频道","密语","发送文字","创建临时频道","监听","移出服务器","封禁","注册成员","自助注册","清除用户资料"};
    QMap<int,QComboBox*> values;
    for(int i=0;i<(root?17:12);++i){
        int mask=1<<(i<12?i:i+4);
        auto choice=new QComboBox;choice->addItems({"未设置","允许","拒绝"});
        choice->setCurrentIndex((p.n[7]&mask)?2:(p.n[6]&mask)?1:0);values[mask]=choice;
        l.addWidget(new QLabel(names[i]),2+i/2,(i%2)*2);
        l.addWidget(choice,2+i/2,(i%2)*2+1);
    }
    buttons(d,l);
    while(d.exec()){
        bool ok=false;uint uid=target->text().trimmed().toUInt(&ok);
        if((who->currentIndex()&&!ok)||target->text().trimmed().isEmpty()){
            QMessageBox::information(&d,"权限规则","请填写用户组名称或有效的注册用户 ID。");continue;
        }
        quint64 grant=p.n[6],deny=p.n[7];
        for(auto i=values.cbegin();i!=values.cend();++i){
            grant&=~quint64(i.key());deny&=~quint64(i.key());
            if(i.value()->currentIndex()==1)grant|=i.key();
            if(i.value()->currentIndex()==2)deny|=i.key();
        }
        return num(1,here->isChecked())+num(2,subs->isChecked())+num(3,0)+
            (who->currentIndex()?num(4,uid):str(5,target->text().trimmed()))+num(6,grant)+num(7,deny);
    }
    return {};
}
}
void Voice::accessEditor(int room){
    const auto stamp=generation;
    auto valid=[&]{return stamp==generation&&online()&&!dataOnly&&channels.contains(room)&&(permissions.value(room)&1);};
    if(!valid())return;
    QDialog d;d.setMinimumWidth(480);d.setWindowTitle("频道权限与用户组");QVBoxLayout l(&d);
    auto state=new WaitingLine("正在读取权限…");l.addWidget(state);
    state->setPatience("比平时久一些，可以继续等，也可以关闭窗口");
    auto again=new QPushButton("重试");again->hide();l.addWidget(again);
    auto inherit=new QCheckBox("继承上级权限");l.addWidget(inherit);
    auto list=new QListWidget;l.addWidget(list);
    auto actions=new QHBoxLayout;l.addLayout(actions);
    auto save=new QPushButton("检查并保存");save->setObjectName("brand");l.addWidget(save);save->setEnabled(false);
    QByteArray original,pending;
    bool received=false;
    auto append=[&](int kind,const QByteArray &raw,QListWidgetItem *item=nullptr){
        Packet p;if(!p.parse(raw))return;
        bool inherited=kind==4&&p.n.value(3,1);
        QString name=kind==3?"用户组  "+p.text(1):QString("%1  %2   ·   允许 0x%3   拒绝 0x%4")
            .arg(inherited?"继承":"规则",p.n.contains(4)?"#"+QString::number(p.n[4]):p.text(5),
                 QString::number(p.n[6],16),QString::number(p.n[7],16));
        if(!item)item=new QListWidgetItem(list);
        item->setText(name);item->setData(Qt::UserRole,raw);item->setData(Qt::UserRole+1,kind);
        if(inherited)item->setFlags(Qt::NoItemFlags);
    };
    auto query=[&]{send(13,num(1,room)+num(5,1));};
    connect(state,&WaitingLine::slow,again,[&]{again->setVisible(!received);});
    connect(again,&QPushButton::clicked,&d,[&]{again->hide();state->setText("正在读取权限…",true);query();});
    connect(this,&Voice::administrativeReply,&d,[&](int type,QByteArray raw){
        if(type!=13||!valid())return;
        Packet p;if(!p.parse(raw)||!p.n.contains(1)||int(p.n[1])!=room)return;
        if(!pending.isEmpty()){
            if(raw==original){send(13,pending);notice="已提交权限更改，请重新打开核对";d.accept();}
            else{state->setText("资料已变化，未写入。请重新打开。");pending.clear();}
            return;
        }
        if(received)return;
        received=true;original=raw;again->hide();state->setText(channels.value(room)+"   ·   双击编辑，继承的规则只读");
        inherit->setChecked(p.n.value(2,1));
        for(int k:{3,4})for(auto field:p.fields.value(k))append(k,field);
        save->setEnabled(true);
    });
    auto edit=[&](int kind,QListWidgetItem *item){
        if(!received||!pending.isEmpty()||!valid())return;
        Packet p;if(item&&!p.parse(item->data(Qt::UserRole).toByteArray()))return;
        if(item&&kind==4&&p.n.value(3,1))return;
        auto raw=kind==3?groupForm(&d,p):ruleForm(&d,p,room==0);
        if(raw.isEmpty()||!valid())return;
        if(kind==3){
            Packet g;g.parse(raw);
            for(int i=0;i<list->count();i++){
                auto old=list->item(i);
                if(old==item||old->data(Qt::UserRole+1).toInt()!=3)continue;
                Packet oldGroup;oldGroup.parse(old->data(Qt::UserRole).toByteArray());
                if(oldGroup.text(1)==g.text(1)){state->setText("已存在同名组");return;}
            }
        }
        append(kind,raw,item);
    };
    connect(list,&QListWidget::itemDoubleClicked,&d,[&](QListWidgetItem *item){edit(item->data(Qt::UserRole+1).toInt(),item);});
    for(int k:{3,4}){
        auto add=new QPushButton(k==3?"添加组":"添加规则");actions->addWidget(add);
        connect(add,&QPushButton::clicked,&d,[&,k]{edit(k,nullptr);});
    }
    auto remove=new QPushButton("移除所选");actions->addWidget(remove);
    connect(remove,&QPushButton::clicked,&d,[&]{
        if(pending.isEmpty()&&list->currentItem()&&list->currentItem()->isSelected())delete list->takeItem(list->currentRow());
    });
    connect(save,&QPushButton::clicked,&d,[&]{
        if(!valid()||!received||!pending.isEmpty())return;
        if(QMessageBox::warning(&d,"写入频道权限","确认用当前列表更新频道权限和用户组？这可能改变你自己和他人的访问权限。",
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes||!valid())return;
        pending=num(1,room)+num(2,inherit->isChecked());
        for(int i=0;i<list->count();i++){
            auto item=list->item(i);int kind=item->data(Qt::UserRole+1).toInt();
            auto field=item->data(Qt::UserRole).toByteArray();Packet p;p.parse(field);
            if(kind==4&&p.n.value(3,1))continue;
            if(kind==3&&p.n.value(2,1)&&p.n.value(3,1)&&p.n.value(4,1)&&!p.n.contains(5)&&!p.n.contains(6))continue;
            pending+=bytes(kind,field);
        }
        save->setEnabled(false);state->setText("核对服务器最新权限…",true);query();
    });
    connect(this,&Voice::changed,&d,[&]{if(!valid())d.reject();});
    query();d.exec();
}
void Voice::registry(int type){
    auto stamp=generation;
    bool bans=type==10;
    auto valid=[&]{return online()&&!dataOnly&&stamp==generation&&(permissions.value(0)&(bans?0x20000:0x40000));};
    if(!valid())return;
    QDialog d;d.setMinimumWidth(440);d.setWindowTitle(bans?"封禁列表":"已注册用户");QVBoxLayout l(&d);
    auto list=new QListWidget;l.addWidget(list);
    auto label=new WaitingLine("正在读取…");l.addWidget(label);
    label->setPatience("比平时久一些，可以继续等，也可以关闭窗口");
    auto again=new QPushButton("重试");again->hide();l.addWidget(again);
    auto remove=new QPushButton(bans?"解除所选封禁…":"注销所选账号…");l.addWidget(remove);
    QList<QByteArray> entries;int pending=-1;
    auto query=[&]{send(type,bans?num(2,1):QByteArray());};
    connect(label,&WaitingLine::slow,again,[&]{again->setVisible(pending<0);});
    connect(again,&QPushButton::clicked,&d,[&]{again->hide();label->setText("正在读取…",true);query();});
    connect(this,&Voice::administrativeReply,&d,[&](int kind,QByteArray raw){
        if(kind!=type||!valid())return;
        Packet p;if(!p.parse(raw))return;
        if(pending>=0){
            if(entries==p.fields.value(1)){
                QByteArray msg;
                if(bans){for(int i=0;i<entries.size();i++)if(i!=pending)msg+=bytes(1,entries[i]);}
                else{Packet user;if(!user.parse(entries[pending])||!user.n.contains(1))return;msg=bytes(1,num(1,user.n[1]));}
                send(type,msg);notice="已提交变更，请重新打开核对";d.accept();
            }else label->setText("名单已变化，未写入。请重新打开。");
            return;
        }
        again->hide();entries=p.fields.value(1);list->clear();
        for(auto entry:entries){
            Packet e;e.parse(entry);list->addItem(bans?e.text(3)+"  "+e.text(5)+"  "+e.text(6):
                "#"+QString::number(e.n[1])+"  "+e.text(2)+"  "+e.text(3));
        }
        label->setText(QString("共 %1 项").arg(entries.size()));
    });
    connect(remove,&QPushButton::clicked,&d,[&]{
        int i=list->currentRow();if(i<0||i>=entries.size()||!valid())return;
        auto selected=entries[i];
        if(QMessageBox::warning(&d,"确认服务器操作",remove->text()+"\n"+list->item(i)->text(),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes||!valid()||entries.value(i)!=selected)return;
        pending=i;remove->setEnabled(false);label->setText("正在核对最新名单…",true);query();
    });
    connect(this,&Voice::changed,&d,[&]{if(!valid())d.reject();});
    query();d.exec();
}
