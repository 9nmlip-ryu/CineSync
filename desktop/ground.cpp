#include "ground.h"
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <algorithm>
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
static void registerGround(){qmlRegisterType<GroundItem>("CineSync.Frames",1,0,"WindowGround");}
Q_COREAPP_STARTUP_FUNCTION(registerGround)
