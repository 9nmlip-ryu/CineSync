#include "voiceline.h"
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGImageNode>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace {
constexpr double pi=std::numbers::pi,tau=2*pi;
double ease(double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);}
double ramp(double a,double b,double t){return ease((t-a)/(b-a));}
double mix(double a,double b,double f){return a+(b-a)*f;}

// The quiet line breathes a little.
double swell(double x,double t){
    return ease(std::min(x,1-x)/.24)*(.64*std::sin(tau*(1.15*x-t/3.6))+.36*std::sin(tau*(2.2*x+t/5.1)));
}
// The voice curve is sampled once. A picture needs only a phase shift and
// linear interpolation, even when four voices overlap.
const std::array<std::array<float,4>,769> &table(){
    static const auto made=[]{
        std::array<std::array<float,4>,769> t{};
        auto bell=[](double x){return std::exp(-x*x);};
        for(int i=0;i<=768;++i){
            const double z=i/512.-.25;
            t[i]={float(.55*bell((z-.169)/.074)-bell((z-.309)/.084)-.58*bell((z-.487)/.092)+.953*bell((z-.627)/.079)),
                  float(.74*bell((z-.24)/.078)-.79*bell((z-.399)/.106)+.78*bell((z-.55)/.082)-.59*bell((z-.71)/.077)),
                  float(std::sin(24*z)),float(std::cos(24*z))};
        }
        return t;
    }();
    return made;
}

// "tail" above zero: the stroke loses its ink from there to its end.
struct Stroke{std::vector<QPointF> line;double half=0;QColor color;double alpha=0,tail=0;};
double inkAt(double r,double tail){
    const double at[]={0,.42,tail,.855,1},ink[]={.94,1,.84,.52,0};
    if(r<=0)return ink[0];
    for(int i=1;i<5;++i)if(r<at[i])return mix(ink[i-1],ink[i],(r-at[i-1])/(at[i]-at[i-1]));
    return 0;
}

// How much of every pixel a shape covers. Its outline is added edge by edge and
// summed up from the top of a column to the bottom. A line touches only a few
// pixels of a column, so nothing else is looked at.
class Cover {
public:
    Cover(int across,int down):w(across),h(down),sums(size_t(across)*(down+2)),from(across,down),to(across,-1){}
    void edge(QPointF a,QPointF b){
        if(a.x()==b.x())return;
        const double sign=a.x()<b.x()?1:-1;
        if(sign<0)std::swap(a,b);
        if(b.x()<=0||a.x()>=w)return;
        const double slope=(b.y()-a.y())/(b.x()-a.x());
        double left=a.x(),y=a.y();
        if(left<0){y-=left*slope;left=0;}
        const double end=std::min(b.x(),double(w));
        for(int column=int(left);column<w&&column<end;++column){
            const double right=std::min(column+1.,end),part=right-std::max(double(column),left),next=y+slope*part;
            add(column,sign*part,std::clamp(std::min(y,next),0.,double(h)),std::clamp(std::max(y,next),0.,double(h)));
            y=next;
        }
    }
    template<class Lay> void lay(int first,int last,Lay lay){
        for(int column=0;column<w;++column){
            float *cell=sums.data()+size_t(column)*(h+2),sum=0;
            const int low=from[column],high=to[column];
            for(int y=low;y<=high;++y){
                sum+=cell[y];cell[y]=0;
                if(y<h&&column>=first&&column<last)lay(column,y,std::min(1.f,std::abs(sum)));
            }
            from[column]=h;to[column]=-1;
        }
    }
private:
    // An edge crosses this column between a and b. Below it everything counts.
    void add(int column,double weight,double a,double b){
        float *cell=sums.data()+size_t(column)*(h+2);
        const int first=int(a),end=std::max(first+1,int(std::ceil(b)));
        from[column]=std::min(from[column],first);to[column]=std::max(to[column],std::min(h+1,end));
        if(end==first+1){
            const double middle=(a+b)/2-first;
            cell[first]+=float(weight*(1-middle));cell[first+1]+=float(weight*middle);
            return;
        }
        double before=0;
        for(int y=first;y<end;++y){
            // The part of this pixel, and of all above it, that lies below the edge.
            const double p=std::max(a,double(y)),q=std::min(b,y+1.);
            const double all=((p-a)*(y+1-p)+(q-p)*(y+1-(p+q)/2))/(b-a);
            cell[y]+=float(weight*(all-before));before=all;
        }
        cell[end]+=float(weight*(1-before));
    }
    int w,h;
    std::vector<float> sums;
    std::vector<int> from,to;
};
}

VoiceLine::VoiceLine(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&VoiceLine::changed,this,&VoiceLine::renew);
}
void VoiceLine::renew(){fresh=true;update();}
void VoiceLine::geometryChange(const QRectF &now,const QRectF &before){
    QQuickItem::geometryChange(now,before);
    if(now!=before)renew();
}
void VoiceLine::itemChange(ItemChange change,const ItemChangeData &data){
    QQuickItem::itemChange(change,data);
    if(change==ItemVisibleHasChanged||change==ItemDevicePixelRatioHasChanged||change==ItemSceneChange)renew();
}
void VoiceLine::show(qreal now,qreal strength,qreal hush,const QVariantList &list){
    time=now;rest=strength;breath=hush;waiting=false;
    voices.clear();
    for(const auto &entry:list){
        const auto v=entry.toMap();
        voices.push_back({v.value("id").toInt(),v.value("at").toDouble(),v.value("level").toDouble(),v.value("share").toDouble(),v.value("color").value<QColor>()});
    }
    renew();
}
void VoiceLine::wait(qreal now){
    time=now;waiting=true;voices.clear();
    renew();
}

QImage VoiceLine::picture(QSizeF size,qreal ratio,qreal *top)const{
    const double width=area.width(),height=area.height();
    const int across=int(std::ceil(size.width()*ratio-1e-6)),down=int(std::ceil(size.height()*ratio-1e-6));
    if(width<4||height<2||ratio<=0||across<=0||down<=0)return {};
    // Scale the reach and amplitude up on the page without thickening the ink.
    const double unit=large?std::min(height/133,std::max(1.76,width/235)):std::min(1.,height/121);
    const double w=width/unit,h=height/unit,cy=h/2;
    const double thin=std::min(1.,1.26/unit),reach=large?1.22:1.;
    const double left=-x()*ratio,above=-y()*ratio,scale=unit*ratio;
    std::vector<Stroke> strokes;
    auto line=[&](std::vector<QPointF> points,const QColor &color,double thick,double alpha){
        if(alpha>=.002)strokes.push_back({std::move(points),thick*thin*scale/2,color,std::min(1.,alpha)});
    };
    auto point=[&](double x,double y){return QPointF(x*scale+left,y*scale+above);};
    if(waiting)for(int side:{-1,1}){
        const double phase=time*tau/7.2+(side<0?0:1.31),reach=.808+.013*std::sin(phase);
        const int n=std::clamp(int(std::ceil(reach*width/(large?9:6))),24,480);
        // What depends only on the place along a strand is worked out once for all thirteen.
        std::vector<std::array<double,9>> grid(n+1);
        for(int i=0;i<=n;++i){
            const double r=double(i)/n,spread=ramp(.37,.99,r),fan=r*r*spread,hump=std::sin(r*pi);
            const double bend=(43+1.4*std::sin(phase+1.7*r))*r*r/(1+1.809*(1-r)),a=phase*2+r*8,b=r*15-phase;
            grid[i]={bend,(.82+1.7*hump*hump+fan*11.2)/6,.67*std::sin(a)*r,.67*std::cos(a)*r,
                     .36*std::cos(b)*r,.36*std::sin(b)*r,1.38*fan,r*reach,r*spread};
        }
        for(int k=-6;k<=6;++k){
            const double turn=1+.022*std::sin((k*.668+phase)*2.67)+.014*std::cos(k*3.71+phase);
            const double c1=std::cos(.48*k),s1=std::sin(.48*k),c2=std::cos(.57*k),s2=std::sin(.57*k);
            const double s3=std::sin(k*2.1-phase),lean=.058*std::sin(.57*k+phase*.34);
            std::vector<QPointF> points;
            points.reserve(n+1);
            for(const auto &g:grid){
                const double x=(g[7]+lean*g[8])*w;
                points.push_back(point(side<0?x:w-x,cy+side*(turn*g[0]+k*g[1]+c1*g[2]+s1*g[3]+c2*g[4]-s2*g[5]+s3*g[6])));
            }
            const bool main=k==0,bold=std::abs(k)==2;
            line(std::move(points),side<0?warm:cool,main?1.65:bold?1.21:.77,main?.84:bold?.55:.27);
            strokes.back().tail=.69+.024*std::cos(k*2.12+phase);
        }
    }
    if(!waiting&&rest>=.002){
        std::vector<QPointF> points{point(0,cy)};
        if(breath<.002)points.push_back(point(w,cy));
        else for(int i=1;i<=72;++i)points.push_back(point(w*i/72,cy+breath*(large?1.15:1.7)*swell(i/72.,time)));
        line(std::move(points),calm,1.52,rest);
    }
    const int count=int(voices.size());
    const double shift=large?std::clamp(focusX-.5,-.24,.24):0.;
    const int n=std::min(480,int(std::ceil(width/4)));
    const auto &data=table();
    for(const auto &voice:voices){
        if(voice.level<.003)continue;
        const double front=voice.share;
        const double strength=ramp(.005,.2,voice.level)*mix(count>2?.51:.62,1,front);
        const int slot=std::abs(voice.id)%4;
        const double angle=(time-voice.at-.59)*(slot%2?3.96:4.32)+(slot==0?3.05:slot==1?1.88:slot==2?0.:4.85)+std::floor(voice.id/4.)*.73;
        const double drift=.029*std::sin(.75*angle)+.024*std::sin(.48*angle)+(slot==0?-.1:slot==1?.083:slot==2?-.013:.145);
        const double lift=std::min(h*.37,reach*39*voice.level)*gain;
        const double tall=lift*(.93+.07*std::cos(2.4*angle))*(.82+.18*front);
        // With several voices the quieter lines replace the single-voice wakes.
        for(int k=count==1?3:count==2?1:0;k>=0;--k){
            const double theta=angle+.17*k,amp=tall*(k==0?1:k==1?.86:k==2?.70:.53);
            const double co=std::cos(theta),si=std::sin(theta),a1=.105*std::sin(.6*theta);
            const double ac=a1*std::cos(1.48*theta),as=-a1*std::sin(1.48*theta);
            std::vector<QPointF> points{point(0,cy)};
            points.reserve(n+1);
            for(int i=1;i<n;++i){
                const double x=double(i)/n,u=shift?x-shift*std::sin(pi*x):x;
                const double r=std::clamp((u-drift+.037*k+.25)*512,0.,767.99);
                const int index=int(r);
                const auto &p=data[index],&q=data[index+1];
                const double v0=p[0]*co+p[1]*si+p[2]*ac+p[3]*as,v1=q[0]*co+q[1]*si+q[2]*ac+q[3]*as;
                const double mask=u<.14?ease(u/.14):u>.71?ease((1-u)/.29):1;
                points.push_back(point(w*x,cy+amp*mask*(v0+(r-index)*(v1-v0))));
            }
            points.push_back(point(w,cy));
            if(k)line(std::move(points),voice.color,.92,strength*(k==1?.29:k==2?.18:.10));
            else{
                if(front>.15)line(points,voice.color,5.2,strength*.078*front);
                line(std::move(points),voice.color,1.22+.93*front,strength*.98);
            }
        }
    }
    double low=down,high=0;
    for(const auto &stroke:strokes)for(const auto &p:stroke.line){low=std::min(low,p.y()-stroke.half);high=std::max(high,p.y()+stroke.half);}
    const int first=std::max(0,int(std::floor(low))-2),rows=std::min(down,int(std::ceil(high))+2)-first;
    if(rows<=0)return {};
    if(top)*top=first/ratio;
    QImage out(across,rows,QImage::Format_ARGB32_Premultiplied);
    if(out.isNull())return {};
    out.fill(0);
    // The line stays inside the one-pixel border of the card.
    const int begin=qRound(ratio+left),end=qRound((std::floor(width)-1)*ratio+left);
    std::vector<float> fade;
    if(taper>0){
        fade.resize(across,1);
        for(int i=0;i<across;++i)fade[i]=float(std::clamp((width-((i+.5)-left)/ratio)/taper,0.,1.));
    }
    Cover cover(across,rows);
    std::vector<float> ink;
    const auto bits=reinterpret_cast<QRgb*>(out.bits());
    const auto stride=out.bytesPerLine()/qsizetype(sizeof(QRgb));
    for(const auto &stroke:strokes){
        // Both sides of the line. The segments are short and turn only a little,
        // so the corners are simply met.
        QPointF up,below;
        const auto &p=stroke.line;
        for(size_t i=0;i<p.size();++i){
            QPointF a=i?p[i]-p[i-1]:p[1]-p[0],b=i+1<p.size()?p[i+1]-p[i]:a;
            a/=std::hypot(a.x(),a.y());b/=std::hypot(b.x(),b.y());
            const QPointF normal(-(a.y()+b.y()),a.x()+b.x());
            const QPointF side=normal*(2*stroke.half/QPointF::dotProduct(normal,normal));
            const QPointF at=p[i]-QPointF(0,first),over=at-side,under=at+side;
            if(i){cover.edge(up,over);cover.edge(under,below);}
            up=over;below=under;
        }
        const float alpha=float(stroke.alpha*stroke.color.alphaF());
        if(stroke.tail>0){
            const double from=p.front().x(),to=p.back().x();
            ink.resize(across);
            for(int i=0;i<across;++i)ink[i]=alpha*float(inkAt((i+.5-from)/(to-from),stroke.tail));
        }else ink.assign(across,alpha);
        const float red=float(stroke.color.redF())*255,green=float(stroke.color.greenF())*255,blue=float(stroke.color.blueF())*255;
        cover.lay(std::max(0,begin),std::min(across,end),[&](int column,int y,float part){
            const float a=part*ink[column],rest=1-a;
            if(a<.001f)return;
            QRgb &pixel=bits[y*stride+column];
            auto on=[&](float light,int under){return int(light*a+under*rest+.5f);};
            pixel=qRgba(on(red,qRed(pixel)),on(green,qGreen(pixel)),on(blue,qBlue(pixel)),on(255,qAlpha(pixel)));
        });
    }
    if(!fade.empty())for(int column=0;column<across;++column)if(const float f=fade[column];f<1)for(int y=0;y<rows;++y){
        QRgb &pixel=bits[y*stride+column];
        if(pixel)pixel=qRgba(int(qRed(pixel)*f+.5f),int(qGreen(pixel)*f+.5f),int(qBlue(pixel)*f+.5f),int(qAlpha(pixel)*f+.5f));
    }
    out.setDevicePixelRatio(ratio);
    return out;
}

// Runs once per change, just before the frame that shows it.
QSGNode *VoiceLine::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    auto node=static_cast<QSGImageNode*>(old);
    if(node&&!fresh)return node;
    fresh=false;
    qreal top=0;
    const auto image=picture(size(),window()->effectiveDevicePixelRatio(),&top);
    if(image.isNull()){delete node;return nullptr;}
    if(!node){
        node=window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    node->setTexture(window()->createTextureFromImage(image));
    node->setRect(QRectF(QPointF(0,top),image.deviceIndependentSize()));
    return node;
}

VoiceSign::VoiceSign(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&VoiceSign::changed,this,&VoiceSign::renew);
    connect(this,&VoiceSign::moved,this,[this]{if(opened>0)renew();});
}
void VoiceSign::geometryChange(const QRectF &now,const QRectF &before){
    QQuickItem::geometryChange(now,before);
    if(now.size()!=before.size())renew();
}
void VoiceSign::itemChange(ItemChange change,const ItemChangeData &data){
    QQuickItem::itemChange(change,data);
    if(change==ItemDevicePixelRatioHasChanged||change==ItemSceneChange)renew();
}
QImage VoiceSign::picture(QSizeF size,qreal ratio)const{
    QImage out((size*ratio).toSize(),QImage::Format_ARGB32_Premultiplied);
    if(out.isNull())return out;
    out.setDevicePixelRatio(ratio);out.fill(Qt::transparent);
    const double w=size.width(),u=w/24,cy=size.height()/2;
    const auto across=[&](double x){return w/2+(x-12)*u;};
    const double a=ramp(0,.5,opened),b=ramp(.35,.8,opened),open=ramp(.6,1,opened),v=voiced,tint=ramp(0,.6,opened);
    const QColor ink=QColor::fromRgbF(float(mix(off.redF(),on.redF(),tint)),float(mix(off.greenF(),on.greenF(),tint)),
                                      float(mix(off.blueF(),on.blueF(),tint)),float(mix(off.alphaF(),on.alphaF(),tint)));
    QPainter p(&out);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink,2.5*u,Qt::SolidLine,Qt::FlatCap));p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(w/2,cy),9.3*u,9.3*u);
    if(b<1){
        constexpr double at[]={8.2,12,15.8},tall[]={5.6,10.6,7.2};
        p.setPen(Qt::NoPen);p.setBrush(ink);
        for(int i=0;i<3;++i){
            const double bw=mix(2,4.3,b)*u,bh=mix(tall[i],1.5,a)*u,r=std::min({bw,bh,u})/2;
            p.drawRoundedRect(QRectF(across(mix(at[i],12+(i-1)*4.1,b))-bw/2,cy-bh/2,bw,bh),r,r);
        }
        return out;
    }
    if(lineless)return out;
    // Without a voice the line still swings a little: a dead straight one would read as "no entry".
    QPainterPath line;
    for(int i=0;i<=60;++i){
        const double x=i/60.,arch=std::sin(pi*x),lift=mix(1.7,4.8*(.28+.72*v*std::clamp(double(loud),0.,1.)),v);
        const QPointF at(across(6.4+x*11.2),cy+open*arch*arch*lift*u*(std::sin(x*7-clock*mix(2.2,8.5,v))*.75+std::sin(x*12-clock*mix(3,11,v))*.35));
        if(i)line.lineTo(at);else line.moveTo(at);
    }
    p.strokePath(line,QPen(ink,1.6*u,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    return out;
}
QSGNode *VoiceSign::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    auto node=static_cast<QSGImageNode*>(old);
    if(node&&!fresh)return node;
    fresh=false;
    const qreal ratio=window()->effectiveDevicePixelRatio();
    const auto image=picture(size(),ratio);
    if(image.isNull()){delete node;return nullptr;}
    if(!node){
        node=window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    node->setTexture(window()->createTextureFromImage(image));
    node->setRect(QRectF(QPointF(),image.deviceIndependentSize()));
    return node;
}
