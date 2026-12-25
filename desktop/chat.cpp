#include "platform_paths.h"
#include "desktop.h"
#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QBuffer>
#include <QImageReader>
#include <QGuiApplication>
#include <QClipboard>
#include <QLabel>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QPushButton>
#include <QJsonDocument>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QDateTime>

namespace {
QString linkForShare(QString value){
    QUrl u(value,QUrl::StrictMode);
    if(!u.isValid()||!u.userInfo().isEmpty()||value.size()>8192)return {};
    auto query=QUrlQuery(u);
    if(u.scheme()=="magnet"){
        for(auto pair:query.queryItems())if(pair.first=="xt"&&QRegularExpression("^urn:bt(ih|mh):[a-zA-Z0-9]{32,80}$").match(pair.second).hasMatch())
            return "magnet:?xt="+pair.second;
        return {};
    }
    if(u.scheme()!="https"||u.port(443)!=443||!QStringList{"youtu.be","youtube.com","www.youtube.com","www.bilibili.com","bilibili.com","b23.tv"}.contains(u.host()))return {};
    QUrlQuery allowed;
    for(QString k:{"v","p","t"})if(query.hasQueryItem(k))allowed.addQueryItem(k,query.queryItemValue(k));
    u.setQuery(allowed);u.setFragment({});return u.toString();
}
bool validName(QString n){return !n.isEmpty()&&n.size()<=180&&n==safeFileName(n)&&QStringList{"ass","ssa","srt","vtt","torrent"}.contains(QFileInfo(n).suffix().toLower());}
}
QImage decodedImage(QByteArray bytes);
bool pictureDialog(QImage image,QString dest);
bool Desktop::picture(bool channel,bool paste,bool channelOnly,bool beside){
    QImage img;
    const auto place=[&]{return beside?voice.besideTarget():channelOnly?voice.channelTarget():channel?voice.destination():room.invitation();};
    const auto guard=place();
    const int peer=voice.beside();
    if(paste){img=QGuiApplication::clipboard()->image();if(img.isNull())return false;}
    else{
        auto file=QFileDialog::getOpenFileName(nullptr,"选择图片",{},"图片 (*.png *.jpg *.jpeg *.bmp *.gif *.webp)");
        if(file.isEmpty())return false;
        QFile f(file);
        if(f.open(QIODevice::ReadOnly)&&f.size()<24*1024*1024)img=decodedImage(f.readAll());
    }
    if(img.isNull()){QMessageBox::warning(nullptr,"图片","图片不可用或过大");return true;}
    QString jpeg;
    for(int side:{1600,1200,900,640,480,320,200}){
        auto scaled=img;
        if(img.height()>side||img.width()>side)scaled=img.scaled(side,side,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        QByteArray bytes;QBuffer target(&bytes);target.open(QIODevice::WriteOnly);
        if(!scaled.save(&target,"JPEG",side>640?83:72))continue;
        if(bytes.toBase64().size()+80<(channel?voice.imageLimit():2100000)){
            jpeg=QString::fromLatin1(bytes.toBase64());break;
        }
    }
    if(jpeg.isEmpty()){QMessageBox::warning(nullptr,"无法发送","图片过大或服务器未允许图片消息");return true;}
    auto destination=beside?"私信 · "+voice.nameOf(peer):channelOnly?QString("频道 · ")+voice.info()["room"].toString():channel?voice.info()["recipient"].toString():QString("影厅");
    if(pictureDialog(decodedImage(QByteArray::fromBase64(jpeg.toLatin1())),destination)&&guard==place()){
        if(beside)voice.sendImageTo(peer,jpeg);else if(channel)voice.sendImage(jpeg,channelOnly);else room.sendPicture(jpeg);
    }
    return true;
}
void Desktop::viewPicture(QString image){
    if(image.size()>2400000)return;
    QImage img=decodedImage(QByteArray::fromBase64(image.toLatin1()));if(img.isNull())return;
    pictureDialog(img,{});
}
void Desktop::shareResource(){
    const auto context=room.invitation();if(!room.online())return;
    QMenu menu;auto file=menu.addAction("字幕或公开种子");auto link=menu.addAction("磁力或视频链接");
    auto choice=menu.exec(QCursor::pos());
    QJsonObject data;QString desc;
    if(choice==file){
        auto path=QFileDialog::getOpenFileName(nullptr,"选择有权分享的资源",{},"资源 (*.ass *.ssa *.srt *.vtt *.torrent)");
        if(path.isEmpty())return;
        QFile f(path);auto fi=QFileInfo(path);
        if(!validName(fi.fileName())||!f.open(QIODevice::ReadOnly)||f.size()>1024000||f.size()<=0){QMessageBox::warning(nullptr,"无法分享","文件无效或大于 1000 KiB");return;}
        auto raw=f.readAll();desc=fi.fileName();
        if(fi.suffix().toLower()=="torrent"){
            raw.clear();
            if(workspace())QMetaObject::invokeMethod(workspace(),"sanitizeShare",Q_RETURN_ARG(QByteArray,raw),Q_ARG(QString,path));
            if(!raw.startsWith("d4:info")){
                QMessageBox::warning(nullptr,"无法分享","私有或无效的种子不能分享");return;
            }
            desc+="（已移除外部 Tracker）";
        }
        data={{"file",fi.fileName()},{"body",QString::fromLatin1(raw.toBase64())}};
    }else if(choice==link){
        desc=linkForShare(QInputDialog::getText(nullptr,"分享链接","磁力链接、B 站或 YouTube 网址").trimmed());
        if(desc.isEmpty())return;
        data={{"link",desc}};
    }else return;
    QMessageBox ask(QMessageBox::Question,"分享资源",{},QMessageBox::Ok|QMessageBox::Cancel);
    ask.setTextFormat(Qt::PlainText);ask.setText("将以下内容发送给当前影厅成员？\n"+desc);
    if(ask.exec()==QMessageBox::Ok&&room.invitation()==context)room.sendResource(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}
void Desktop::receiveResource(QString user,QString raw){
    auto obj=QJsonDocument::fromJson(raw.toUtf8()).object();
    if(obj.size()==1&&obj.contains("link")){
        auto l=linkForShare(obj["link"].toString());if(l.isEmpty())return;obj={{"link",l}};
    }else if(obj.size()==2&&validName(obj["file"].toString())){
        auto bytes=QByteArray::fromBase64(obj["body"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(bytes.isEmpty()||bytes.size()>1024000)return;
    }else return;
    attachments.prepend({user,obj});while(attachments.size()>12)attachments.removeLast();
    emit toast("收到 "+user+" 的资源，可在影厅操作里查看",true);
}
