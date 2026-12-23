#include "dotglobe.h"
#include <QQuickWindow>
#include <QSGImageNode>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
constexpr double pi=std::numbers::pi;
double ease(double a,double b,double n){
    const double t=std::clamp((n-a)/(b-a),0.,1.);
    return t*t*(3-2*t);
}
// All four channels times a/255, rounded.
inline QRgb share(QRgb c,uint a){
    uint low=(c&0xff00ff)*a,high=((c>>8)&0xff00ff)*a;
    low=((low+((low>>8)&0xff00ff)+0x800080)>>8)&0xff00ff;
    high=(high+((high>>8)&0xff00ff)+0x800080)&0xff00ff00;
    return low|high;
}
// One colour with an exact edge: "cover" is how much of the pixel it takes.
inline void lay(QRgb &pixel,QRgb ink,double cover){
    const uint part=uint(cover*255+.5);
    if(!part)return;
    const QRgb over=part>=255?ink:share(ink,part);
    pixel=over+share(pixel,255-qAlpha(over));
}
// The length of [a,b] that lies in the pixel starting at n.
inline double inside(double a,double b,int n){return std::max(0.,std::min(b,n+1.)-std::max(a,double(n)));}
}

DotGlobe::DotGlobe(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&DotGlobe::changed,this,&DotGlobe::renew);
}
void DotGlobe::setLongitude(qreal value){if(turned!=value){turned=value;emit changed();}}
void DotGlobe::setColor(const QColor &value){if(ink!=value){ink=value;emit changed();}}
void DotGlobe::setTextEnd(qreal value){if(reach!=value){reach=value;emit changed();}}
void DotGlobe::renew(){fresh=true;update();}
void DotGlobe::geometryChange(const QRectF &now,const QRectF &before){
    QQuickItem::geometryChange(now,before);
    if(now.size()!=before.size())renew();
}
void DotGlobe::itemChange(ItemChange change,const ItemChangeData &data){
    QQuickItem::itemChange(change,data);
    if(change==ItemVisibleHasChanged||change==ItemDevicePixelRatioHasChanged||change==ItemSceneChange)renew();
}

// Land.js holds only the land cells of a grid of equal-spaced latitude bands.
// The sea dots are restored on the same grid.
void DotGlobe::setLand(const QList<qreal> &value){
    cells=value;
    dots.clear();
    const double rad=pi/180,step=1.66;
    qsizetype next=0;
    for(int row=0;row<108;++row){
        const double lat=(-89.2+row*step)*rad,co=std::cos(lat),si=std::sin(lat);
        const int count=int(std::floor(360/step*co+.5));
        for(int j=0;j<count;++j){
            const double lon=((j+.5)/count-.5)*2*pi;
            const bool ground=next+1<cells.size()&&std::abs(lat-cells[next+1])<.0001&&std::abs(lon-cells[next])<.0001;
            if(ground)next+=2;
            dots.push_back({float(co*std::cos(lon)),float(co*std::sin(lon)),float(si),ground});
        }
    }
    emit changed();
}

QImage DotGlobe::picture(QSizeF size,qreal ratio,qreal *left)const{
    const double width=size.width(),height=size.height();
    if(width<2||height<2||ratio<=0||dots.empty())return {};
    const double r=height*.424,cy=height*.5;
    const double margin=17*ease(431,478,width)+26*ease(478,613,width);
    const double crop=44*ease(431,332,width);
    const double cx=width-r-margin+crop;
    const double fadeStart=std::min(reach,width-90),fadeEnd=fadeStart+49;
    const double angle=turned*pi/180,ca=std::cos(angle),sa=std::sin(angle);
    const double pitch=17*pi/180,cb=std::cos(pitch),sb=std::sin(pitch);
    const double ct=std::cos(-.19),st=std::sin(-.19);
    // Nothing is drawn left of the fade, so the picture starts there.
    const int skipped=std::max(0,int(std::floor((std::max(fadeStart,cx-r)-4)*ratio)));
    const int across=int(std::ceil(width*ratio))-skipped,down=int(std::ceil(height*ratio));
    if(across<=0)return {};
    if(left)*left=skipped/ratio;
    QImage out(across,down,QImage::Format_ARGB32_Premultiplied);
    if(out.isNull())return {};
    out.fill(0);
    auto line=[&](int y){return reinterpret_cast<QRgb*>(out.bits()+y*out.bytesPerLine());};
    // Front-facing dots have more weight. A soft fade at the limb gives the
    // sphere depth without latitude/longitude lines.
    for(const auto &dot:dots){
        const double along=ca*dot.x+sa*dot.y,depth=along*cb+sb*dot.z;
        if(depth<.025)continue;
        const double east=ca*dot.y-sa*dot.x,south=sb*along-cb*dot.z;
        const double xx=ct*east-st*south,yy=ct*south+st*east,px=cx+r*xx;
        if(px<fadeStart||px>width+2)continue;
        const double shade=std::clamp(.52+.35*depth-.24*xx-.27*yy,0.,1.);
        const double alpha=(dot.ground?.49+.45*shade:.19+.19*shade)*ease(.025,.235,depth)*ease(fadeStart,fadeEnd,px);
        if(alpha<.02)continue;
        const double a=(dot.ground?1.09+.15*shade:.63+.10*shade)*(.53+.47*std::sqrt(depth))*ratio;
        const double x=px*ratio-skipped,y=(cy+r*yy)*ratio;
        const QRgb colour=qPremultiply(qRgba(ink.red(),ink.green(),ink.blue(),qRound(ink.alpha()*alpha)));
        const double half=dot.ground?a:.85*a;
        // Qt's painter flattens circles of this size to eight sides. Rounder dots
        // would make the land a little brighter than it has always been.
        const bool octagon=a>ratio&&a<1.609;
        const int x0=std::max(0,int(std::floor(x-half))),x1=std::min(across-1,int(std::floor(x+half)));
        const int y0=std::max(0,int(std::floor(y-half))),y1=std::min(down-1,int(std::floor(y+half)));
        for(int row=y0;row<=y1;++row){
            QRgb *pixels=line(row);
            if(!dot.ground){
                const double part=inside(y-half,y+half,row);
                for(int n=x0;n<=x1;++n)lay(pixels[n],colour,part*inside(x-half,x+half,n));
                continue;
            }
            // A round dot is a pixel or two wide: measure it on a few thin strips.
            constexpr int strips=8;
            double from[strips],to[strips];
            for(int k=0;k<strips;++k){
                const double off=std::abs(row+(k+.5)/strips-y);
                const double wide=off>=a?0:octagon?std::min(a-off*.41421356,(a-off)*2.41421356):std::sqrt(a*a-off*off);
                from[k]=x-wide;to[k]=x+wide;
            }
            for(int n=x0;n<=x1;++n){
                double cover=0;
                for(int k=0;k<strips;++k)cover+=inside(from[k],to[k],n);
                lay(pixels[n],colour,cover/strips);
            }
        }
    }
    out.setDevicePixelRatio(ratio);
    return out;
}

// Runs once per change, just before the frame that shows it.
QSGNode *DotGlobe::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    auto node=static_cast<QSGImageNode*>(old);
    if(node&&!fresh)return node;
    fresh=false;
    qreal left=0;
    const auto image=picture(size(),window()->effectiveDevicePixelRatio(),&left);
    if(image.isNull()){delete node;return nullptr;}
    if(!node){
        node=window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    node->setTexture(window()->createTextureFromImage(image));
    node->setRect(QRectF(QPointF(left,0),image.deviceIndependentSize()));
    return node;
}
