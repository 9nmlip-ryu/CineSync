#include "voice.h"
#include "mumble_wire.h"
#include <QApplication>
#include <QDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QComboBox>
#include <QPushButton>
#include <QLineEdit>
#include <QTextDocumentFragment>
#include <QFileDialog>
#include <QBuffer>
#include <QMenu>
#include <QPlainTextEdit>
using namespace mumble;
QImage decodedImage(QByteArray);
namespace {
enum Permission { Write=1,Mute=16,Move=32,Create=64,Link=128,Temp=1024,Kick=65536,Ban=131072,Register=262144,SelfRegister=524288 };
}
void Voice::detail(QString op,int id){
    const bool member=op=="person"||op=="volume";
    if(member&&!users.contains(id))return;
    const auto user=users.value(id);
    dialog.open(this,[this,op,id,member,stamp=generation,serial=user.serial,channel=user.channel]{
        if(stamp!=generation)return;
        if(member&&(!users.contains(id)||users[id].serial!=serial||users[id].channel!=channel))return;
        if(op=="volume")showMemberVolume(id);
        else showDetail(op,id);
    });
}
void Voice::showDetail(QString op,int id){
    const bool channel=op=="channel",server=op=="server",person=!server&&!channel;
    const auto stamp=generation,serial=users.value(id).serial;
    const int room=channel?id:users.value(id).channel;
    const auto title=channels.value(room);
    const bool me=!channel&&id==session;
    const auto valid=[&]{
        return online()&&!dataOnly&&generation==stamp&&channels.contains(room)&&channels[room]==title
            &&(channel||(users.contains(id)&&users[id].serial==serial&&users[id].channel==room));
    };
    if(!valid())return;
    QDialog box;box.setMinimumWidth(420);box.setMaximumWidth(540);
    box.setWindowTitle(server?"语音服务器":channel?"频道详情":"成员详情");
    QFormLayout l(&box);l.setContentsMargins(20,18,20,18);l.setVerticalSpacing(10);
    auto label=[&](int size=14){
        auto text=new QLabel;text->setTextFormat(Qt::PlainText);text->setWordWrap(true);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->setStyleSheet(QString("font-size:%1px").arg(size));l.addRow(text);return text;
    };
    auto heading=label(19);
    auto picture=new QLabel;picture->hide();l.addRow(picture);
    auto description=label(),stats=label(13);
    auto row=[&]{auto layout=new QHBoxLayout;l.addRow(layout);return layout;};
    auto button=[&](QHBoxLayout *layout,QString text,auto fn){
        auto b=new QPushButton(text);b->setAutoDefault(false);layout->addWidget(b);
        connect(b,&QPushButton::clicked,&box,[&,fn]{if(valid())fn();});return b;
    };
    QLineEdit *note=nullptr;
    if(person&&!me){
        note=new QLineEdit(users[id].note);note->setMaxLength(60);l.addRow("本地备注",note);
        auto r=row();
        button(r,"保存备注",[&]{action("note",id,note->text());});
        button(r,"切换好友",[&]{action("friend",id);});
        button(r,"跟随加入",[&]{box.accept();action("follow",id);});
    }
    if(channel){
        auto r=row();
        button(r,"复制链接",[&]{action("link",id);});
        button(r,"使用令牌加入",[&]{box.accept();action("temporary",id);});
        button(r,"向组喊话",[&]{
            bool ok=false;auto group=QInputDialog::getText(&box,"定向语音","权限组名称",QLineEdit::Normal,{},&ok).trimmed();
            if(ok&&valid()&&!group.isEmpty()){box.accept();action("shout",id,group);}
        });
        auto field=new QLineEdit;field->setMaxLength(1000);field->setPlaceholderText("仅向选定频道发送");l.addRow(field);
        auto sendRow=row();
        auto message=[&](bool all){
            if(field->text().trimmed().isEmpty()||guard)return;
            if(all&&QMessageBox::question(&box,"广播","向该频道及下属频道发送这条消息？")!=QMessageBox::Yes)return;
            if(valid()){box.accept();action(all?"broadcast":"text",id,field->text());}
        };
        button(sendRow,"发送至此频道",[&]{message(false);});
        button(sendRow,"广播至下属频道…",[&]{message(true);});
        if(metadata.value(id).hasDescription)send(23,num(3,id));
    }else{
        const auto u=users.value(id);
        if(u.hasAvatar||u.hasComment)send(23,(u.hasAvatar?num(1,id):QByteArray())+(u.hasComment?num(2,id):QByteArray()));
        send(22,num(1,id)+num(2,1));
        if(me){
            auto r=row();
            button(r,"访问令牌",[&]{action("token");});
            button(r,"编辑简介",[&]{
                bool ok=false;auto text=QInputDialog::getMultiLineText(&box,"个人简介","对服务器成员可见",users[id].comment,&ok);
                if(ok&&valid())send(9,num(1,id)+str(14,text.left(1000).toHtmlEscaped().replace("\n","<br/>")));
            });
            button(r,"更换头像",[&]{
                QFile f(QFileDialog::getOpenFileName(&box,"选择公开头像",{},"图片 (*.jpg *.jpeg *.png *.webp)"));
                if(!valid()||!f.open(QIODevice::ReadOnly)||f.size()>16*1024*1024)return;
                auto image=decodedImage(f.readAll());
                if(image.isNull())return;
                QByteArray data;QBuffer buffer(&data);buffer.open(QIODevice::WriteOnly);
                if(image.scaled(256,256,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(&buffer,"JPEG",85))
                    send(9,num(1,id)+bytes(11,data));
            });
        }
    }
    auto bottom=row();
    auto manage=button(bottom,"管理…",[&]{admin(op,id);});
    button(bottom,"完成",[&]{box.accept();});
    auto refresh=[&]{
        if(!valid()){box.reject();return;}
        auto mask=permissions.value(room),root=permissions.value(0);
        manage->setVisible(channel?(mask&(Write|Create|Temp|Link)):
            ((me?(root&(Register|SelfRegister|Ban)):((root&(Register|Kick|Ban))||(mask&(Mute|Move))))));
        if(channel){
            const auto c=metadata.value(id);
            QStringList names,linked;
            for(const auto &u:users)if(u.listening.contains(id))names<<u.name;
            for(int other:c.links)if(channels.contains(other))linked<<channels[other];
            heading->setText(title);
            description->setText(c.description);
            stats->setText(QString("%1 · %2 · %3\n关联频道  %4\n监听者  %5")
                .arg(c.temporary?"临时频道":"常驻频道",c.allowed?(c.restricted?"限制进入":"可进入"):"禁止进入",
                    c.capacity?QString("上限 %1 人").arg(c.capacity):"未单设人数上限",
                    linked.isEmpty()?"无":linked.mid(0,16).join("、"),
                    names.isEmpty()?(serverVersion>=0x010400?"暂无":"名单不可用"):names.mid(0,24).join("、")));
        }else{
            const auto u=users.value(id);
            heading->setText(server?host:u.name+(u.friendMark?"  ★":"")+(u.registration>=0?"  已注册":""));
            if(!u.avatar.isEmpty()&&!picture->isVisible()){
                QPixmap img;if(img.loadFromData(QByteArray::fromBase64(u.avatar.toLatin1()))){
                    picture->setPixmap(img.scaled(72,72,Qt::KeepAspectRatio,Qt::SmoothTransformation));picture->show();
                }
            }
            description->setText(server?QTextDocumentFragment::fromHtml(welcome).toPlainText().left(400):u.comment.left(400));
            stats->setText((server?QString("%1 · %2 / %3 人 · %4\n").arg(release).arg(users.size())
                .arg(maxUsers?QString::number(maxUsers):"—",maxBandwidth?QString("%1 kb/s").arg(maxBandwidth/1000):"未限带宽")+
                (suggested.isEmpty()?QString():"服务器建议  "+suggested+"\n"):QString())+
                title+" · "+u.name+(u.priority?" · 优先发言":"")+(u.recording?" · 对方报告正在录音":"")+
                (u.stats.isEmpty()?"":"\n"+u.stats)+(server?"\n"+qualitySummary:""));
        }
    };
    connect(this,&Voice::changed,&box,refresh);
    if(!permissions.contains(room))send(20,num(1,room));
    if(!permissions.contains(0)&&room)send(20,num(1,0));
    refresh();box.exec();
}
void Voice::admin(QString op,int id){
    const bool channel=op=="channel",self=!channel&&id==session;
    auto member=users.value(id);auto stamp=generation;
    const int room=channel?id:member.channel;
    const auto name=channels.value(room);
    auto mask=permissions.value(room),root=permissions.value(0);
    const auto valid=[&]{
        return stamp==generation&&online()&&!dataOnly&&channels.value(room)==name&&permissions.value(room)==mask&&permissions.value(0)==root
            &&(channel||(users.contains(id)&&users[id].serial==member.serial&&users[id].channel==room));
    };
    QMenu menu;
    auto add=[&](bool visible,QString key,QString title){if(visible)menu.addAction(title)->setData(key);};
    if(channel){
        add(mask&Write,"acl","权限与用户组…");
        add(mask&Temp,"temp","新建临时子频道");
        add(mask&Create,"create","新建永久子频道");
        add(mask&Write,"edit","编辑频道名称和描述");
        add((mask&Link)&&id!=current(),"link",metadata.value(id).links.contains(current())?"取消关联当前频道":"关联当前频道");
        add((mask&Write)&&id,"delete","删除频道…");
    }else{
        add(self&&(root&Register),"users","已注册用户…");
        add(self&&(root&Ban),"bans","封禁列表…");
        add(!self&&(mask&Mute),"mute",member.mute?"解除禁言":"服务器禁言");
        add(!self&&(mask&Mute),"deaf",member.deaf?"解除拒听":"服务器拒听");
        add(!self&&(mask&Mute),"priority",member.priority?"取消优先发言":"设为优先发言者");
        add(!self&&(mask&Move),"move","移动到频道…");
        add(member.registration<0&&((root&Register)||(self&&(root&SelfRegister))),"register","注册此账号…");
        add(!self&&(root&Kick),"kick","移出服务器…");
        add(!self&&(root&Ban),"ban","封禁成员…");
    }
    if(menu.isEmpty())return;
    auto selected=menu.exec(QCursor::pos());if(!selected||!valid())return;
    auto key=selected->data().toString();
    if(key=="acl"){accessEditor(id);return;}
    if(key=="users"||key=="bans"){registry(key=="users"?18:10);return;}
    if(key=="temp"||key=="create"||key=="edit"){
        QDialog d;d.setWindowTitle(selected->text());QFormLayout l(&d);
        auto title=new QLineEdit(key=="edit"?name:QString());title->setMaxLength(100);
        auto description=new QPlainTextEdit(key=="edit"?metadata[id].description:QString());
        l.addRow("频道名",title);l.addRow("描述",description);
        auto submit=new QPushButton("保存");submit->setObjectName("brand");l.addRow(submit);connect(submit,&QPushButton::clicked,&d,&QDialog::accept);
        if(d.exec()&&valid()&&!title->text().trimmed().isEmpty()){
            auto msg=key=="edit"?num(1,id):num(2,id)+num(8,key=="temp");
            send(7,msg+str(3,title->text().trimmed())+str(5,description->toPlainText().left(1000).toHtmlEscaped()));
        }
    }else if(key=="link"){
        send(7,num(1,id)+num(metadata[id].links.contains(current())?7:6,current()));
    }else if(key=="move"){
        QStringList names;QList<int> ids;
        for(auto i=channels.cbegin();i!=channels.cend();++i)if(i.key()!=room){names<<QString("#%1  %2").arg(i.key()).arg(i.value());ids<<i.key();}
        if(names.isEmpty())return;
        bool ok=false;auto choice=QInputDialog::getItem(nullptr,"移动成员","目标频道",names,0,false,&ok);
        int pos=names.indexOf(choice);
        if(ok&&pos>=0&&valid()&&channels.contains(ids[pos]))send(9,num(1,id)+num(5,ids[pos]));
    }else if(key=="mute"||key=="deaf"||key=="priority"){
        send(9,num(1,id)+(key=="mute"?num(6,!member.mute):key=="deaf"?num(7,!member.deaf):num(18,!member.priority)));
    }else{
        if(QMessageBox::warning(nullptr,"确认服务器操作",selected->text()+"\n"+(channel?name:member.name),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes||!valid())return;
        if(key=="delete")send(6,num(1,id));
        else if(key=="register")send(9,num(1,id)+num(4,0));
        else if(key=="kick"||key=="ban")send(8,num(1,id)+num(4,key=="ban"));
    }
}
