#include "ground.h"
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <QtConcurrentRun>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {
constexpr int grainSide=256;

// White specks of one level hide the steps between two dark shades.
QImage grain(int levels,bool day){
    QImage tile(grainSide,grainSide,QImage::Format_ARGB32_Premultiplied);
    QRandomGenerator dice(20251225);
    for(int y=0;y<grainSide;++y){
        auto line=reinterpret_cast<QRgb*>(tile.scanLine(y));
        for(int x=0;x<grainSide;++x){const int a=dice.bounded(levels+1);line[x]=day?qRgba(0,0,0,a):qRgba(a,a,a,a);}
    }
    return tile;
}
// Three passes with a box in both directions come close to a Gaussian blur. A running sum:
// the reach costs nothing.
void soften(QImage &image,int reach){
    const int w=image.width(),h=image.height(),n=2*reach+1;
    if(reach<1||w<2||h<2)return;
    std::vector<QRgb> line(size_t(std::max(w,h)));
    const auto run=[&](int length,auto at){
        for(int i=0;i<length;++i)line[size_t(i)]=at(i);
        const auto pick=[&](int i){return line[size_t(std::clamp(i,0,length-1))];};
        int r=0,g=0,b=0;
        for(int k=-reach;k<=reach;++k){const auto c=pick(k);r+=qRed(c);g+=qGreen(c);b+=qBlue(c);}
        for(int i=0;i<length;++i){
            at(i)=qRgb((r+n/2)/n,(g+n/2)/n,(b+n/2)/n);
            const auto in=pick(i+reach+1),out=pick(i-reach);
            r+=qRed(in)-qRed(out);g+=qGreen(in)-qGreen(out);b+=qBlue(in)-qBlue(out);
        }
    };
    const auto bits=reinterpret_cast<QRgb*>(image.bits());const int stride=int(image.bytesPerLine()/4);
    for(int pass=0;pass<3;++pass){
        for(int y=0;y<h;++y)run(w,[&](int x)->QRgb&{return bits[y*stride+x];});
        for(int x=0;x<w;++x)run(h,[&](int y)->QRgb&{return bits[y*stride+x];});
    }
}
double light(const QColor &c){
    const auto one=[](double v){return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
    return .2126*one(c.redF())+.7152*one(c.greenF())+.0722*one(c.blueF());
}
double contrast(const QColor &a,const QColor &b){
    const double x=light(a)+.05,y=light(b)+.05;return std::max(x,y)/std::min(x,y);
}
}

GroundItem::GroundItem(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&GroundItem::changed,this,&GroundItem::mix);
    connect(&reading,&QFutureWatcherBase::finished,this,[this]{
        const bool was=ready();
        blurred=reading.future().resultCount()?reading.result():QImage();mix();
        if(was!=ready())emit readyChanged();
    });
    mix();
}
QImage GroundItem::blur(const QString &file,int softness){
    QImageReader reader(file);reader.setAutoTransform(true);
    const auto whole=reader.size();
    // The decoder does most of the shrinking.
    if(whole.isValid()&&whole.width()>640)reader.setScaledSize(whole.scaled(640,640,Qt::KeepAspectRatioByExpanding));
    auto image=reader.read();
    if(image.isNull())return {};
    image=image.scaled(160,90,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    if(image.height()>400||image.width()>600)return {};
    soften(image,std::array{3,5,9}[size_t(std::clamp(softness,0,2))]);
    return image;
}
void GroundItem::setArt(const QUrl &url){
    if(art==url)return;
    art=url;emit artChanged();
    if(!blurred.isNull()){blurred={};emit readyChanged();}
    read();
}
void GroundItem::setSoftness(int level){
    if(softness==level)return;
    softness=level;emit artChanged();read();
}
void GroundItem::read(){
    // An answer to an earlier question is dropped by the watcher.
    if(!art.isLocalFile()){
        reading.setFuture({});return;
    }
    reading.setFuture(QtConcurrent::run(blur,art.toLocalFile(),softness));
}
void GroundItem::geometryChange(const QRectF &now,const QRectF &before){
    QQuickItem::geometryChange(now,before);
    if(now.size()!=before.size())update();
}
void GroundItem::itemChange(ItemChange change,const ItemChangeData &data){
    if(change==ItemDevicePixelRatioHasChanged||change==ItemSceneChange)update();
    QQuickItem::itemChange(change,data);
}
void GroundItem::mix(){
    const double b[3]={base.redF()*255,base.greenF()*255,base.blueF()*255};
    const auto level=[](double v){return std::clamp(qRound(v),0,255);};
    QColor spot=base;
    if(glass){
        // Anything can stand behind the window: a white page, by day a black one.
        const double other=(day?0:255)*show;
        spot=QColor(level(b[0]*(1-show)+other),level(b[1]*(1-show)+other),level(b[2]*(1-show)+other));
        picture={};
    }else if(!blurred.isNull()){
        // As strong as the choice for the window behind allows, and as grey text can bear.
        picture=blurred;
        QRgb worstAt=blurred.pixel(0,0);double worse=-1;
        for(int y=0;y<blurred.height();++y){
            const auto line=reinterpret_cast<const QRgb*>(blurred.constScanLine(y));
            for(int x=0;x<blurred.width();++x){
                const double v=light(QColor(line[x])),d=day?1-v:v;
                if(d>worse){worse=d;worstAt=line[x];}
            }
        }
        const auto shaded=[&](QRgb c,double part){
            return qRgb(level(b[0]*(1-part)+qRed(c)*part),level(b[1]*(1-part)+qGreen(c)*part),level(b[2]*(1-part)+qBlue(c)*part));
        };
        double part=std::min(.75,show*2);
        while(part>.08&&contrast(ink,QColor(shaded(worstAt,part)))<4.5)part-=.02;
        for(int y=0;y<picture.height();++y){
            auto line=reinterpret_cast<QRgb*>(picture.scanLine(y));
            for(int x=0;x<picture.width();++x)line[x]=shaded(line[x],part);
        }
        spot=QColor(shaded(worstAt,part));
    }else{
        double worse=-1;
        const auto judge=[&](QRgb c){
            const double v=.21*qRed(c)+.72*qGreen(c)+.07*qBlue(c),d=day?255-v:v;
            if(d>worse){worse=d;spot=QColor(c);}
        };
        // A small, very soft picture. The graphics card stretches it.
        constexpr int side=96;
        picture=QImage(side,side,QImage::Format_RGB32);
        double across[side];
        for(int x=0;x<side;++x){const double u=(x+.5)/side-.5;across[x]=std::exp(-u*u/.32);}
        for(int y=0;y<side;++y){
            auto line=reinterpret_cast<QRgb*>(picture.scanLine(y));
            const double v=(y+.5)/side,a=1.3*std::exp(-v*v/.2),low=1.3*v*v*(3-2*v);
            for(int x=0;x<side;++x){
                const double o=across[x]*a;
                line[x]=qRgb(level(b[0]+7*o-3.2*low),level(b[1]+9*o-3.6*low),level(b[2]+13*o-4.4*low));
                judge(line[x]);
            }
        }
    }
    fresh=true;update();
    if(spot!=worst){worst=spot;emit extremeChanged();}
}
QSGNode *GroundItem::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    if(width()<=0||height()<=0||!window()){delete old;fresh=true;return nullptr;}
    struct Root final:QSGNode {
        QSGImageNode *light=nullptr;QSGRectangleNode *tint=nullptr;QSGNode *specks=nullptr;QSGTexture *tile=nullptr;QSize count;double ratio=0;bool day=false,glass=false;
        ~Root()override{delete tile;}
    };
    auto root=static_cast<Root*>(old);
    if(root&&root->glass!=glass){delete root;root=nullptr;}
    if(!root){
        root=new Root;root->glass=glass;
        if(glass){root->tint=window()->createRectangleNode();root->appendChildNode(root->tint);}
        else{
            root->light=window()->createImageNode();root->light->setOwnsTexture(true);root->light->setFiltering(QSGTexture::Linear);
            root->appendChildNode(root->light);
        }
        root->appendChildNode(root->specks=new QSGNode);
        fresh=true;
    }
    if(glass){
        auto colour=base;colour.setAlphaF(float(1-show));
        root->tint->setColor(colour);root->tint->setRect(boundingRect());
    }else{
        if(fresh)root->light->setTexture(window()->createTextureFromImage(picture,QQuickWindow::TextureIsOpaque));
        root->light->setRect(boundingRect());QRectF part(QPointF(),picture.size());
        if(!blurred.isNull()){
            // Fills the window and keeps its shape.
            const auto fit=boundingRect().size().scaled(part.size(),Qt::KeepAspectRatio);
            part=QRectF(QPointF((part.width()-fit.width())/2,(part.height()-fit.height())/2),fit);
        }
        root->light->setSourceRect(part);
    }
    fresh=false;
    const double ratio=window()->effectiveDevicePixelRatio(),step=grainSide/ratio;
    const QSize count(int(std::ceil(width()/step)),int(std::ceil(height()/step)));
    if(!root->tile||root->day!=day){
        while(auto child=root->specks->firstChild()){root->specks->removeChildNode(child);delete child;}
        delete root->tile;
        root->tile=window()->createTextureFromImage(grain(glass?2:1,day),QQuickWindow::TextureHasAlphaChannel);
        root->day=day;root->count={};
    }
    if(root->count!=count||root->ratio!=ratio){
        while(auto child=root->specks->firstChild()){root->specks->removeChildNode(child);delete child;}
        for(int y=0;y<count.height();++y)for(int x=0;x<count.width();++x){
            auto node=window()->createImageNode();
            node->setTexture(root->tile);node->setOwnsTexture(false);node->setFiltering(QSGTexture::Nearest);
            node->setRect(x*step,y*step,step,step);node->setSourceRect(0,0,grainSide,grainSide);
            root->specks->appendChildNode(node);
        }
        root->count=count;root->ratio=ratio;
    }
    return root;
}
DeskSample::DeskSample(QQuickItem *parent):QQuickPaintedItem(parent){
    connect(this,&DeskSample::changed,this,[this]{update();});
}
void DeskSample::paint(QPainter *p){
    // The whole desktop is one unit wide and high.
    const auto scene=[](QPainter &to){
        QLinearGradient sky(0,0,.35,1);
        sky.setColorAt(0,"#2d4f86");sky.setColorAt(.55,"#8a6aa3");sky.setColorAt(1,"#e08a5e");
        to.fillRect(QRectF(0,0,1,1),sky);
        const auto box=[&](QRectF r,const char *colour){to.fillRect(r,QColor(colour));};
        box({.46,.03,.47,.52},"#f4f5f7");box({.46,.03,.47,.06},"#dfe3e9");
        box({.5,.16,.3,.035},"#4f9cff");box({.5,.24,.38,.02},"#aab2bf");box({.5,.29,.34,.02},"#aab2bf");box({.5,.34,.37,.02},"#aab2bf");
        box({.05,.5,.36,.42},"#101216");box({.09,.58,.2,.03},"#3fcf8e");box({.09,.66,.26,.02},"#5d6675");box({.09,.72,.22,.02},"#5d6675");
    };
    const QRectF all(QPointF(),size());
    if(all.isEmpty()||part.isEmpty())return;
    p->setRenderHint(QPainter::Antialiasing);p->setRenderHint(QPainter::SmoothPixmapTransform);
    const auto draw=[&](QPainter &to,QSizeF area){to.scale(area.width()/part.width(),area.height()/part.height());to.translate(-part.topLeft());scene(to);};
    if(radius>0){QPainterPath edge;edge.addRoundedRect(all,radius,radius);p->setClipPath(edge);}
    if(softness<0){draw(*p,size());return;}
    constexpr int w=96,h=60;
    QImage image(w,h,QImage::Format_RGB32);
    {QPainter small(&image);small.setRenderHint(QPainter::Antialiasing);draw(small,QSizeF(w,h));}
    const int reach=std::array{3,5,10}[size_t(std::clamp(softness,0,2))];
    soften(image,reach);
    p->drawImage(all,image);
}
static void registerGround(){
    qmlRegisterType<DeskSample>("CineSync.Frames",1,0,"DeskSample");
    qmlRegisterType<GroundItem>("CineSync.Frames",1,0,"WindowGround");
}
Q_COREAPP_STARTUP_FUNCTION(registerGround)
