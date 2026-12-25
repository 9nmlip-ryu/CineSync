#include "picture.h"
#include <QCache>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QThreadPool>
#include <QtQml/qqml.h>

namespace {
// Shared by all of them: going back to a wall does not read it again.
QCache<QString,QImage> &shelf(){static QCache<QString,QImage> c(48*1024);return c;}
QString place(const QUrl &url){return url.scheme()=="qrc"?":"+url.path():url.isLocalFile()?url.toLocalFile():QString();}
QImage fetch(const QUrl &url,QSize box){
    QImageReader reader(place(url));
    reader.setAutoTransform(true);
    const auto own=reader.size();
    if(own.isValid()&&box.width()>0&&(own.width()>box.width()&&own.height()>box.height()))
        reader.setScaledSize(own.scaled(box,Qt::KeepAspectRatioByExpanding));
    return reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
}

RoundPicture::RoundPicture(QQuickItem *parent):QQuickPaintedItem(parent){
    setAntialiasing(true);
    connect(this,&RoundPicture::lookChanged,this,[this]{update();});
}
void RoundPicture::enter(int value){if(state!=value){state=value;emit statusChanged();}update();}
void RoundPicture::setSource(const QUrl &url){
    if(address==url)return;
    address=url;picture={};asked={};++ticket;
    emit sourceChanged();
    read();
}
void RoundPicture::geometryChange(const QRectF &now,const QRectF &old){
    QQuickPaintedItem::geometryChange(now,old);
    if(now.size()!=old.size())read();
}
void RoundPicture::itemChange(ItemChange change,const ItemChangeData &value){
    QQuickPaintedItem::itemChange(change,value);
    if(change==ItemSceneChange||change==ItemVisibleHasChanged)read();
}
void RoundPicture::read(){
    if(address.isEmpty()||place(address).isEmpty()){enter(address.isEmpty()?0:3);return;}
    if(width()<1||height()<1||!window()||(!isVisible()&&state!=1))return;
    // Sizes go up in steps, so that a box that grows a little keeps its picture.
    if(state==1&&asked.width()>=width()*larger&&asked.height()>=height()*larger)return;
    if(state==2&&asked.width()>=width()*larger&&asked.height()>=height()*larger)return;
    const auto step=[&](qreal v){return qMax(48,(int(v*larger)+63)/64*64);};
    asked=QSizeF(step(width()),step(height()));
    const auto box=(asked*window()->effectiveDevicePixelRatio()).toSize();
    const auto key=QString("%1|%2x%3").arg(address.toString()).arg(box.width()).arg(box.height());
    if(auto *known=shelf().object(key)){picture=*known;++ticket;enter(1);return;}
    if(state!=1)enter(2);
    const int mine=++ticket;
    QPointer<RoundPicture> self(this);
    QThreadPool::globalInstance()->start([self,mine,key,box,url=address]{
        const auto image=fetch(url,box);
        QMetaObject::invokeMethod(qApp,[self,mine,key,image]{
            if(!image.isNull())shelf().insert(key,new QImage(image),qMax(1,int(image.sizeInBytes()/1024)));
            if(!self||self->ticket!=mine)return;
            if(image.isNull()){if(self->state!=1)self->enter(3);return;}
            self->picture=image;self->enter(1);
        });
    });
}
void RoundPicture::paint(QPainter *p){
    if(picture.isNull())return;
    const QRectF box(0,0,width(),height());
    const qreal share=qMax(box.width()/picture.width(),box.height()/picture.height())*qMax(1.,larger);
    const QSizeF full(picture.width()*share,picture.height()*share);
    const QImage image=colourless?picture.convertToFormat(QImage::Format_Grayscale8):picture;
    QBrush brush(image);
    brush.setTransform(QTransform::fromTranslate((box.width()-full.width())*(full.width()>box.width()+1?kept:.5),(box.height()-full.height())*kept).scale(share,share));
    p->setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    p->setPen(Qt::NoPen);p->setBrush(brush);
    if(round>0)p->drawRoundedRect(box,round,round);else p->drawRect(box);
    if(!melting)return;
    p->setCompositionMode(QPainter::CompositionMode_DestinationIn);
    QLinearGradient across(0,0,width(),0),down(0,0,0,height());
    across.setStops({{0,QColor(0,0,0,68)},{.45,QColor(0,0,0,170)},{1,Qt::black}});
    down.setStops({{.45,Qt::black},{.88,QColor(0,0,0,68)}});
    for(const auto &way:{across,down})p->fillRect(box,way);
}
static void registerPicture(){qmlRegisterType<RoundPicture>("CineSync.Frames",1,0,"RoundPicture");}
Q_COREAPP_STARTUP_FUNCTION(registerPicture)
