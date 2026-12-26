#include "brand.h"
#include "brand_shapes.h"
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <vector>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace Brand {
namespace {
double lim(double x){return std::clamp(x,0.,1.);}
double at(double t,double a,double b){return lim((t-a)/(b-a));}
double soft(double u){return u*u*(3-2*u);}
// The one speed curve of all logo motion: cubic-bezier(0.6, 0, 0.1, 1).
double pace(double u){
    if(u<=0)return 0;
    if(u>=1)return 1;
    auto f=[](double p,double q,double t){return 3*p*t*(1-t)*(1-t)+3*q*t*t*(1-t)+t*t*t;};
    double lo=0,hi=1;
    for(int i=0;i<30;++i){const double m=(lo+hi)/2;(f(.6,.1,m)<u?lo:hi)=m;}
    return f(0,1,lo);
}

QPainterPath outline(const char *text){
    QPainterPath path;path.setFillRule(Qt::WindingFill);
    const char *s=text;
    while(*s){
        const char kind=*s++;
        if(kind=='Z'){path.closeSubpath();continue;}
        char *end;
        const double x=std::strtod(s,&end),y=std::strtod(end,&end);s=end;
        if(kind=='M')path.moveTo(x,y);else path.lineTo(x,y);
    }
    return path;
}
struct Art {
    QPainterPath greenRing=outline(Shapes::greenRing),blueRing=outline(Shapes::blueRing),
        bars=outline(Shapes::bars),play=outline(Shapes::play),
        m=outline(Shapes::letterM),c=outline(Shapes::letterC),
        green=outline(Shapes::ampGreen),blue=outline(Shapes::ampBlue),
        underGreen=outline(Shapes::underGreen),underBlue=outline(Shapes::underBlue),
        smallGreen=outline(Shapes::smallGreen),smallBlue=outline(Shapes::smallBlue);
};
const Art &art(){static const Art all;return all;}

// A line as points with their distance from the start.
struct Spot {double x,y,s;};
using Line=std::vector<Spot>;
Line measured(const std::vector<QPointF> &points){
    Line line;double s=0;
    for(size_t i=0;i<points.size();++i){
        if(i)s+=std::hypot(points[i].x()-points[i-1].x(),points[i].y()-points[i-1].y());
        line.push_back({points[i].x(),points[i].y(),s});
    }
    return line;
}
Line curved(const std::vector<QPointF> &q){
    constexpr double shift=113;     // where the & stands in the word
    std::vector<QPointF> out{q[0]};
    for(size_t i=1;i+2<q.size();i+=3)for(int j=1;j<=26;++j){
        const double u=j/26.,v=1-u;
        out.push_back(v*v*v*q[i-1]+3*v*v*u*q[i]+3*v*u*u*q[i+1]+u*u*u*q[i+2]);
    }
    for(auto &p:out)p.rx()+=shift;
    return measured(out);
}
struct Place {double x,y,angle;};
Place point(const Line &line,double s){
    size_t i=1;
    while(i<line.size()-1&&line[i].s<s)++i;
    const auto &a=line[i-1],&b=line[i];
    const double f=(s-a.s)/(b.s-a.s);
    return {a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,std::atan2(b.y-a.y,b.x-a.x)};
}
// The way of the pen: from the foot up the leg, over the bow, down to the bowl and out to the arm.
struct Way {
    Line leg=curved({{95,114},{75,91.3},{55,68.7},{35,46},{28.5,38.5},{23.5,32.5},{23.5,24.5},
                     {23.5,15},{31,8.5},{41.5,8.5},{41.8,8.5},{42.2,8.5},{42.5,8.5}});
    Line bow=curved({{42.4,8.5},{51,8.5},{58,13},{58,20.5},{58,29},{48,34},{34,41.5},{20,49},{9,55.5},{9,69},
                     {9,82},{20.5,91.5},{38,91.5},{61,91.5},{79,72},{81,47},{81.2,44},{81.4,41},{81.6,37}});
    double foot=17,first=leg.back().s,length=first-foot+bow.back().s;
};
const Way &way(){static const Way all;return all;}

struct Part {double from,to;};
using Parts=std::vector<Part>;
constexpr double overlap=.2,opening=introTime-firstRound;
// What is to be seen of the &: later rounds write it over the one before.
Parts written(double t){
    if(t<firstRound)return {{0,pace(t/firstRound)}};
    const double u=std::fmod(t-firstRound,laterRound)/laterRound;
    return {{0,pace(at(u,overlap,1))},{pace(at(u,0,1-overlap)),1}};
}
QLinearGradient shade(const QColor &blend,const QColor &end){
    QLinearGradient g(0,8,0,44);
    g.setColorAt(0,blend);g.setColorAt(.28,blend);g.setColorAt(1,end);
    return g;
}
// The piece of a line from a to b. Its moving ends are straight cuts with a
// small corner, like every end in the logo.
void piece(QPainter &p,const Line &line,double a,double b,double width,double tip,const QBrush &paint){
    const double n=line.back().s;
    a=std::clamp(a,0.,n);b=std::clamp(b,0.,n);
    if(b-a<.5)return;
    const double r=std::min(3.,(b-a)/2),start=a>0?a+r:a-3,stop=b<n?b-r:b+3;
    if(stop>start){
        const auto from=point(line,start),to=point(line,stop);
        QPainterPath path({from.x,from.y});
        for(const auto &q:line)if(q.s>start&&q.s<stop)path.lineTo(q.x,q.y);
        path.lineTo(to.x,to.y);
        p.strokePath(path,QPen(paint,width,Qt::SolidLine,Qt::FlatCap,Qt::MiterJoin));
    }
    auto end=[&](double s,bool head){
        const auto q=point(line,s);
        QTransform turn;turn.translate(q.x,q.y);turn.rotateRadians(q.angle);
        QPainterPath cap;
        // Rounded on the side the pen moves to, straight where the stroke goes on.
        const double x=head?-7:0,h=tip/2;
        if(head){cap.moveTo(x,-h);cap.lineTo(-r,-h);cap.quadTo(0,-h,0,-h+r);cap.lineTo(0,h-r);cap.quadTo(0,h,-r,h);cap.lineTo(x,h);}
        else{cap.moveTo(7,-h);cap.lineTo(r,-h);cap.quadTo(0,-h,0,-h+r);cap.lineTo(0,h-r);cap.quadTo(0,h,r,h);cap.lineTo(7,h);}
        cap.closeSubpath();
        p.fillPath(turn.map(cap),paint);
    };
    if(a>0)end(a,false);
    if(b<n)end(b,true);
}
// Letter units, with the & where it stands in the word.
void ampersand(QPainter &p,const Colors &c,const Parts &all){
    Parts parts;
    for(const auto &q:all)if(q.to-q.from>.002)parts.push_back(q);
    const bool whole=std::any_of(parts.begin(),parts.end(),[](const Part &q){return q.from<=0&&q.to>=1;});
    const auto &w=way();const auto &shape=art();
    const QBrush green=shade(c.blend,c.green),blue=shade(c.blend,c.blue);
    auto run=[&](const Line &line,double from,double width,double tip,const QBrush &paint,double more=0){
        for(const auto &q:parts)piece(p,line,q.from*w.length-from-(q.from<=0?99:more),
            q.to*w.length-from+(q.to>=1?99:more),width,tip,paint);
    };
    const double legFrom=-w.foot,bowFrom=w.first-w.foot;
    if(whole){p.fillPath(shape.blue,blue);p.fillPath(shape.green,green);}
    else{
        // A stroke is whole as long as nothing lies on it. The bit under the other
        // stroke is drawn first, then the upper stroke takes it away, a little
        // wider and ahead of its tip: that is how the gap opens.
        struct Under {const QPainterPath &bit;const Line &own;double ownFrom;const Line &top;double topFrom;QBrush paint;QPolygonF box;};
        const Under unders[]={
            {shape.underGreen,w.bow,bowFrom,w.leg,legFrom,green,{{100,59},{220,59},{220,120},{100,120}}},
            {shape.underBlue,w.leg,legFrom,w.bow,bowFrom,blue,{{100,19},{150,19},{175,45},{175,59},{100,59}}}};
        for(const auto &u:unders){
            QPainterPath box;box.addPolygon(u.box);box.closeSubpath();
            p.save();p.setClipPath(box,Qt::IntersectClip);
            p.save();p.setClipPath(u.bit,Qt::IntersectClip);run(u.own,u.ownFrom,24,18,u.paint);p.restore();
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            run(u.top,u.topFrom,18+8+2*3+2.6,18+8,Qt::black,5);
            p.restore();
        }
        p.save();p.setClipPath(shape.blue,Qt::IntersectClip);run(w.leg,legFrom,24,18,blue);p.restore();
        p.save();p.setClipPath(shape.green,Qt::IntersectClip);run(w.bow,bowFrom,24,18,green);p.restore();
    }
    // Close the hairline between the two outlines on top of the bow.
    const double seam=bowFrom/w.length;
    if(std::any_of(all.begin(),all.end(),[&](const Part &q){return q.from<seam-.01&&q.to>seam+.01;}))
        p.fillRect(QRectF(155.1,-.35,.6,17.8),c.blend);
}
// Takes away what lies behind the &, holes included, with a gap around it.
void hollow(QPainter &p){
    p.save();p.setCompositionMode(QPainter::CompositionMode_DestinationOut);p.setOpacity(1);
    const QPen pen(Qt::black,18+2*7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
    for(const auto *line:{&way().leg,&way().bow}){
        QPainterPath path({line->front().x,line->front().y});
        for(const auto &q:*line)path.lineTo(q.x,q.y);
        p.strokePath(path,pen);
        if(line==&way().bow)p.fillPath(path,Qt::black);
    }
    p.restore();
}
// Below 40 device pixels the icon has its own drawings: thicker rings, bars and
// key on the pixel grid.
struct Small {int sheet;double zoom,extra;std::vector<QRectF> bars;QRectF key;double round;};
const Small *small(double pixels){
    static const Small all[]={
        {16,.1375/16,2.6,{{3,6,1,4},{5,5,1,6},{7,6,1,4}},{9.3,5.6,3.5,4.8},.15},
        {20,.171/20,2,{{4,8,1,4},{6,6,1,8},{8,7,1,6}},{11.6,7.1,4.2,5.8},.2},
        {24,.205/24,1.8,{{4,10,2,4},{7,8,2,8},{10,9,2,6}},{13.9,8.5,4.8,7},.3},
        {32,.275/32,.9,{{6,13,2,6},{10,10,2,12},{14,12,2,8}},{18.4,11.3,6.6,9.4},.4}};
    return pixels<18?&all[0]:pixels<22?&all[1]:pixels<=28?&all[2]:pixels<40?&all[3]:nullptr;
}
}

void icon(QPainter &p,QPointF centre,double size,const Colors &c){
    // The scale of the painter already holds the scale of the screen.
    const auto *low=small(size*p.deviceTransform().m11());
    const double sheet=low?low->sheet:128;
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.translate(centre);p.scale(size/sheet,size/sheet);
    p.save();
    const double zoom=low?low->zoom*sheet:1.1079;
    p.scale(zoom,zoom);p.translate(-64,-64);
    auto ring=[&](const QPainterPath &path,double x,int side,const QColor &own,const QColor &other){
        const double turn=qDegreesToRadians(20.65);
        const QPointF middle(x,64),along(std::cos(turn)*side,std::sin(turn)*side);
        QLinearGradient g(middle-37*along,middle+40*along);
        g.setColorAt(.12,own);g.setColorAt(.62,c.blend);g.setColorAt(1,other);
        p.fillPath(path,g);
        if(low)p.strokePath(path,QPen(g,low->extra));
    };
    ring(art().greenRing,48.4,1,c.green,c.blue);
    ring(art().blueRing,79.6,-1,c.blue,c.green);
    if(!low){p.fillPath(art().bars,c.green);p.fillPath(art().play,c.blue);}
    p.restore();
    if(low){
        p.translate(-sheet/2,-sheet/2);
        p.setPen(Qt::NoPen);p.setBrush(c.green);
        for(const auto &bar:low->bars)p.drawRoundedRect(bar,low->round,low->round);
        const auto &k=low->key;
        p.setPen(QPen(c.blue,low->round*2,Qt::SolidLine,Qt::FlatCap,Qt::RoundJoin));p.setBrush(c.blue);
        p.drawPolygon(QPolygonF{k.topLeft(),{k.right(),k.center().y()},k.bottomLeft()});
    }
    p.restore();
}
void name(QPainter &p,QPointF topLeft,double letters,const Colors &c){
    // The gap of the & is full from 36 on and nearly closed for small letters. One colour always needs it.
    const bool full=letters>=27||c.green==c.blue;
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.translate(topLeft);p.scale(letters/100,letters/100);
    p.fillPath(art().m,c.ink);p.fillPath(art().c,c.ink);
    p.fillPath(full?art().blue:art().smallBlue,shade(c.blend,c.blue));
    p.fillPath(full?art().green:art().smallGreen,shade(c.blend,c.green));
    p.fillRect(QRectF(155.1,-.35,.6,17.8),c.blend);
    p.restore();
}
void writing(QPainter &p,QPointF centre,double letters,const QColor &ink,double seconds){
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.translate(centre);p.scale(letters/100,letters/100);p.translate(-158.5,-50);
    ampersand(p,{ink,ink,ink,ink},seconds<0?Parts{{0,1}}:written(seconds));
    p.restore();
}
double roundEnd(double seconds){
    return seconds<=firstRound?firstRound:firstRound+laterRound*std::ceil((seconds-firstRound)/laterRound-1e-6);
}
void sign(QPainter &p,QSizeF area,double letters,const Colors &c,double seconds){
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.translate(area.width()/2,area.height()/2);p.scale(letters/100,letters/100);p.translate(-158.5,-50);
    ampersand(p,c,seconds<0?Parts{{0,1}}:written(seconds));
    p.restore();
}
void intro(QPainter &p,QSizeF area,double letters,const Colors &c,double seconds,int sides){
    const bool rests=seconds<0||seconds>=introTime;
    const double go=rests?1:pace(at(seconds,firstRound,firstRound+opening));
    const bool alone=!rests&&seconds<firstRound;
    const double z=letters/100,side=letters*1.81,word=letters*3.145,all=side+letters*.2+word,right=(all-word)/2;
    const double shift=-(right+.015*letters)*(1-go);
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.translate(area.width()/2+right,area.height()/2);p.scale(z,z);p.translate(-157,-50);
    if(!alone&&sides&Round){
        const double u=at(go,.12,1),away=(1-u)*34;
        p.save();p.setOpacity(p.opacity()*soft(at(go,.12,.8)));
        icon(p,{157-(right+(all-side)/2)/z+away*1.5,50},side/z,c);
        p.fillPath(art().m.translated(away,0),c.ink);
        p.fillPath(art().c.translated(-away*.6,0),c.ink);
        p.restore();
    }
    p.translate(shift/z,0);
    if(!alone&&go<1)hollow(p);
    if(sides&Sign)ampersand(p,c,alone?written(seconds):Parts{{0,1}});
    p.restore();
}

namespace {constexpr double delay=.25,least=.35,fadeIn=.12,fadeOut=.18;}
void Waiting::step(double dt){
    if(!active())return;
    clock+=dt;
    if(wanted){if(begun<0&&clock>=delay)begun=clock;return;}
    if(ended<0&&clock>=begun+least)ended=clock;
    if(ended>=0&&clock>=ended+fadeOut)begun=ended=-1;
}
void Waiting::settle(){
    if(!wanted)begun=ended=-1;
    else if(begun<0){begun=clock;clock+=fadeIn;}
}
double Waiting::strength()const{
    if(begun<0)return 0;
    return std::min(1.,(clock-begun)/fadeIn)*(ended<0?1:1-lim((clock-ended)/fadeOut));
}
}

static void registerPictures(){
    qmlRegisterType<LogoItem>("CineSync.Frames",1,0,"LogoPicture");
    qmlRegisterType<WritingItem>("CineSync.Frames",1,0,"WritingSign");
    qRegisterMetaType<WaitingLine*>("WaitingLine*");
}
Q_COREAPP_STARTUP_FUNCTION(registerPictures)

LogoItem::LogoItem(QQuickItem *parent):QQuickPaintedItem(parent){
    connect(this,&LogoItem::changed,this,[this]{update();});
    connect(this,&LogoItem::lettersChanged,this,[this]{update();});
}
void LogoItem::paint(QPainter *p){
    const Brand::Colors c{green,blue,blend,ink};
    if(part=="intro"){Brand::intro(*p,size(),letters,c,seconds);return;}
    if(part=="sign"){Brand::sign(*p,size(),letters,c,seconds);return;}
    if(part=="round"){Brand::intro(*p,size(),letters,c,seconds,Brand::Round);return;}
    const double middle=height()/2;
    Brand::icon(*p,{icon/2,middle},icon,c);
    if(part=="both")Brand::name(*p,{icon+gap,middle-letters/2},letters,c);
}

WritingItem::WritingItem(QQuickItem *parent):QQuickPaintedItem(parent){}
void WritingItem::run(bool on){
    if(on==wait.on())return;
    wait.set(on);update();emit moved();
}
void WritingItem::advance(double dt){
    const double before=wait.strength();const bool was=wait.active();
    wait.step(dt);
    if(!still||wait.strength()!=before)update();
    if(wait.strength()!=before||wait.active()!=was)emit moved();
}
void WritingItem::settle(){
    const double before=wait.strength();const bool was=wait.active();
    wait.settle();update();
    if(wait.strength()!=before||wait.active()!=was)emit moved();
}
void WritingItem::paint(QPainter *p){
    const double strength=wait.strength();
    if(strength<=0)return;
    Brand::writing(*p,QPointF(width()/2,height()/2),height()*.84,ink,still?-1:wait.seconds());
    if(strength<1){
        p->setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p->fillRect(QRectF(0,0,width(),height()),QColor(0,0,0,qRound(255*strength)));
    }
}

LogoLine::LogoLine(QWidget *parent):QWidget(parent){
    setFixedHeight(34);setMinimumWidth(100);setAccessibleName("M&C");
}
void LogoLine::paintEvent(QPaintEvent *){
    // Drawn apart: the parts that cross take something away from the picture below them.
    const double ratio=devicePixelRatioF();
    QImage image((QSizeF(100,34)*ratio).toSize(),QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);image.fill(Qt::transparent);
    const bool dark=palette().color(QPalette::WindowText).lightnessF()>.5;
    const Brand::Colors c=dark?Brand::Colors{"#3fcf8e","#4f9cff","#48b7c4","#f4f6fa"}:Brand::Colors{"#18a866","#2f7ae5","#2391a6","#14181f"};
    {QPainter p(&image);Brand::icon(p,{15,17},30,c);Brand::name(p,{34,8},18,c);}
    QPainter(this).drawImage(QPointF(0,0),image);
}

class WaitingLine::Sign final:public QWidget {
public:
    explicit Sign(WaitingLine *line):QWidget(line),line(line){setFixedHeight(side);setFixedWidth(0);}
    static constexpr int side=24,gap=8;
    void follow(){setFixedWidth(qRound((side+gap)*line->wait.strength()));update();}
    void paintEvent(QPaintEvent *)override{
        const double strength=line->wait.strength();
        if(strength<=0)return;
        // Drawn apart: taking away what lies under a stroke must not touch the dialog.
        const double ratio=devicePixelRatioF();
        QImage image((QSizeF(side,side)*ratio).toSize(),QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);image.fill(Qt::transparent);
        const QColor ink=line->label->palette().color(QPalette::WindowText).lightnessF()>.5?QColor("#f4f6fa"):QColor("#14181f");
        {QPainter p(&image);Brand::writing(p,{side/2.,side/2.},side*.84,ink,line->still?-1:line->wait.seconds());}
        QPainter p(this);p.setOpacity(strength);p.drawImage(QPointF(0,0),image);
    }
private:
    WaitingLine *line;
};
WaitingLine::WaitingLine(const QString &text,QWidget *parent):QWidget(parent),sign(new Sign(this)),label(new QLabel){
#ifdef Q_OS_WIN
    BOOL animate=TRUE;
    still=SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0)&&!animate;
#endif
    auto row=new QHBoxLayout(this);row->setContentsMargins(0,0,0,0);row->setSpacing(0);
    label->setTextFormat(Qt::PlainText);label->setWordWrap(true);
    row->addWidget(sign);row->addWidget(label,1);
    timer.setInterval(16);timer.setTimerType(Qt::PreciseTimer);
    connect(&timer,&QTimer::timeout,this,&WaitingLine::tick);
    late.setSingleShot(true);late.setInterval(10000);
    connect(&late,&QTimer::timeout,this,[this]{
        if(!patience.isEmpty())label->setText(label->text()+"\n"+patience);
        emit slow();
    });
    setText(text,true);
}
void WaitingLine::setText(const QString &text,bool waiting){
    label->setText(text);
    if(waiting)late.start();else late.stop();
    wait.set(waiting);
    if(wait.active()&&!timer.isActive()){clock.start();timer.start();}
}
void WaitingLine::tick(){
    const double dt=std::min(.1,clock.restart()/1000.);
    if(isVisible()&&!window()->isMinimized())wait.step(dt);else wait.settle();
    sign->follow();
    if(!wait.active())timer.stop();
}
