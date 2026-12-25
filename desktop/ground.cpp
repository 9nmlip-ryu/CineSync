#include "ground.h"
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <algorithm>
#include <array>
#include <cmath>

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
}

GroundItem::GroundItem(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&GroundItem::changed,this,&GroundItem::mix);
    mix();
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
        root->light->setRect(boundingRect());root->light->setSourceRect(0,0,picture.width(),picture.height());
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
    // Three passes with a box in both directions come close to a Gaussian blur.
    const int reach=std::array{3,5,10}[size_t(std::clamp(softness,0,2))],n=2*reach+1;
    for(int pass=0;pass<6;++pass){
        const auto from=image.copy();const bool across=pass%2==0;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            int r=0,g=0,b=0;
            for(int k=-reach;k<=reach;++k){
                const auto c=from.pixel(across?std::clamp(x+k,0,w-1):x,across?y:std::clamp(y+k,0,h-1));
                r+=qRed(c);g+=qGreen(c);b+=qBlue(c);
            }
            image.setPixel(x,y,qRgb(r/n,g/n,b/n));
        }
    }
    p->drawImage(all,image);
}
static void registerGround(){
    qmlRegisterType<DeskSample>("CineSync.Frames",1,0,"DeskSample");
    qmlRegisterType<GroundItem>("CineSync.Frames",1,0,"WindowGround");
}
Q_COREAPP_STARTUP_FUNCTION(registerGround)
