#include "dotglobe.h"
#include <QFile>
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
void DotGlobe::renew(){
    if(mixed<=0)coast.clear();
    else if(coast.isEmpty()){
        QFile file(":/ui/land.mask");
        if(file.open(QIODevice::ReadOnly))coast=qUncompress(file.readAll());
        if(coast.size()!=900*1800/8)coast.clear();
    }
    fresh=true;update();
}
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

// The globe stands beside the words of a wide card and below them on a tall one.
DotGlobe::Room DotGlobe::room(QSizeF size,double textEnd){
    const double width=size.width(),height=size.height();
    const double n=std::clamp((height/std::max(1.,width)-.62)/.42,0.,1.);
    Room out;
    out.tall=n<.5?4*n*n*n:1-std::pow(2-2*n,3)/2;
    const auto between=[&](double a,double b){return a+(b-a)*out.tall;};
    out.r=std::max(20.,between(std::min(height*.424,width*.36),std::min(width*.44,(height-150)*.5)));
    out.top=between(0,96);out.bottom=between(height,height-100);
    out.cx=between(width-out.r-17*ease(431,478,width)-26*ease(478,613,width)+44*ease(431,332,width),width*.5);
    out.cy=between(height*.5,96+out.r+std::max(0.,height-96-100-2*out.r)/2);
    out.fadeStart=between(std::min(textEnd,width-90),-60);
    return out;
}
DotGlobe::View DotGlobe::view(QSizeF size,double textEnd,double longitude,double latitude,double tilt,double zoom,double centred){
    const Room free=room(size,textEnd);
    View v;
    v.r=free.r*zoom;v.cx=free.cx;v.cy=free.cy;
    v.fadeStart=free.fadeStart;v.fadeEnd=v.fadeStart+49;
    if(centred>0)v.cx+=((std::max(v.fadeEnd,14*free.tall)+size.width()-14)/2-v.cx)*centred;
    const double angle=longitude*pi/180,pitch=latitude*pi/180;
    v.ca=std::cos(angle);v.sa=std::sin(angle);
    v.cb=std::cos(pitch);v.sb=std::sin(pitch);
    v.ct=std::cos(tilt);v.st=std::sin(tilt);
    return v;
}
QPointF DotGlobe::spot(QSizeF size,qreal textEnd,QPointF place,const QVariantMap &from){
    const auto part=[&](const char *name){return from.value(name).toDouble();};
    const auto v=view(size,textEnd,part("longitude"),part("latitude"),part("tilt"),part("zoom"),part("centred"));
    const double lon=place.x()*pi/180,lat=place.y()*pi/180,co=std::cos(lat);
    const double x=co*std::cos(lon),y=co*std::sin(lon),z=std::sin(lat);
    const double along=v.ca*x+v.sa*y,east=v.ca*y-v.sa*x,south=v.sb*along-v.cb*z;
    return {v.cx+v.r*(v.ct*east-v.st*south),v.cy+v.r*(v.ct*south+v.st*east)};
}
QVariantMap DotGlobe::frame(QSizeF size,qreal textEnd,QPointF place,QPointF other){
    struct Way{double x,y,z;};
    const auto way=[](QPointF p){const double lon=p.x()*pi/180,lat=p.y()*pi/180;return Way{std::cos(lat)*std::cos(lon),std::cos(lat)*std::sin(lon),std::sin(lat)};};
    const Way a=way(place),b=way(other);
    double x=a.x+b.x,y=a.y+b.y,z=a.z+b.z;
    // Opposite ends of the earth have no middle: look from the side.
    if(std::sqrt(x*x+y*y+z*z)<.05){x=-a.y;y=a.x;z=0;if(std::hypot(x,y)<.05)x=1;}
    const double lon=std::atan2(y,x),lat=std::atan2(z,std::hypot(x,y));
    const double along=std::cos(lon)*a.x+std::sin(lon)*a.y;
    const double east=std::abs(std::cos(lon)*a.y-std::sin(lon)*a.x),south=std::abs(std::sin(lat)*along-std::cos(lat)*a.z);
    // Half of what is free, less the names beside and below the places.
    const Room free=room(size,textEnd);
    const double left=std::max(free.fadeStart+49,14*free.tall),rest=free.r;
    const double wide=std::max(20.,(size.width()-14-left)/2-34),tall=std::max(20.,(free.bottom-free.top)/2-46);
    const double fit=std::min(wide/std::max(east,1e-6),tall/std::max(south,1e-6))/std::max(rest,1.);
    // One place for both ends: its surroundings are enough.
    const bool same=std::hypot(east,south)<1e-4;
    const double zoom=same?3.2:std::min(fit,9.);
    QVariantMap out{{"longitude",lon*180/pi},{"latitude",lat*180/pi}};
    // Very far apart, the whole globe is the map.
    const bool local=zoom>=1.3&&a.x*b.x+a.y*b.y+a.z*b.z>std::cos(100*pi/180);
    out["tilt"]=local?0.:-.19;out["zoom"]=local?zoom:1.;out["centred"]=local?1.:0.;out["blend"]=local?1.:0.;
    out["grain"]=local?std::clamp(4.5/std::max(rest*zoom,1.)*180/pi,.24,1.66):0.;
    return out;
}

QImage DotGlobe::picture(QSizeF size,qreal ratio,qreal *left)const{
    const double width=size.width(),height=size.height();
    if(width<2||height<2||ratio<=0||dots.empty())return {};
    const auto [r,cx,cy,fadeStart,fadeEnd,ca,sa,cb,sb,ct,st]=view(size,reach,turned,leaning,rolled,closer,moved);
    const Room free=room(size,reach);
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
    const auto put=[&](const auto &dot,double weight,double swell){
        const double along=ca*dot.x+sa*dot.y,depth=along*cb+sb*dot.z;
        if(depth<.025)return;
        const double east=ca*dot.y-sa*dot.x,south=sb*along-cb*dot.z;
        const double xx=ct*east-st*south,yy=ct*south+st*east,px=cx+r*xx;
        if(px<fadeStart||px>width+2)return;
        const double shade=std::clamp(.52+.35*depth-.24*xx-.27*yy,0.,1.);
        double alpha=(dot.ground?.49+.45*shade:.19+.19*shade)*ease(.025,.235,depth)*ease(fadeStart,fadeEnd,px)*weight;
        // The zoomed map has no edge of its own and runs out before the card does.
        if(moved>0){const double py=cy+r*yy;alpha*=1-moved+moved*ease(2,26,py-free.top)*ease(2,26,free.bottom-py)*ease(2,26,width-px)*(1-free.tall+free.tall*ease(2,26,px));}
        if(alpha<.02)return;
        const double a=(dot.ground?1.09+.15*shade:.63+.10*shade)*(.53+.47*std::sqrt(depth))*ratio*swell;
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
    };
    const double fine=coast.isEmpty()||mesh<=0?0:std::clamp(mixed,0.,1.);
    if(fine<1)for(const auto &dot:dots)put(dot,1-fine,1);
    if(fine>0){
        // The same bands as above, closer together, and only around the middle of the view.
        const double rad=pi/180,reachable=std::hypot(std::max(cx-fadeStart,width+2-cx),std::max(cy,height-cy))/r;
        const double span=reachable<1?std::asin(reachable):pi/2,middle=std::atan2(sb,cb);
        const bool pole=std::abs(middle)+span>=pi/2-.01;
        const double aside=pole?pi:std::asin(std::min(1.,std::sin(span)/std::cos(middle)));
        const double swell=mesh*rad*r/2.9*.9,home=std::atan2(sa,ca);
        const auto *cell=reinterpret_cast<const uchar*>(coast.constData());
        const int first=std::max(0,int(((middle-span)/rad+90)/mesh)),last=int(((middle+span)/rad+90)/mesh);
        for(int row=first;row<=last;++row){
            const double degree=-90+(row+.5)*mesh;
            if(degree>=90)break;
            const double lat=degree*rad,co=std::cos(lat),si=std::sin(lat);
            const int count=std::max(1,int(std::floor(360/mesh*co+.5))),line=std::min(899,int((degree+90)*5))*1800;
            const int from=int(std::floor(((home-aside)/(2*pi)+.5)*count)),many=std::min(count,int(std::ceil(aside/pi*count))+2);
            for(int k=0;k<many;++k){
                const int j=((from+k)%count+count)%count;
                const double part=(j+.5)/count,lon=(part-.5)*2*pi;
                const int bit=line+std::min(1799,int(part*1800));
                put(Dot{float(co*std::cos(lon)),float(co*std::sin(lon)),float(si),bool(cell[bit>>3]&(128>>(bit&7)))},fine,swell);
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
