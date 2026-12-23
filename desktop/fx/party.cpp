#include "effect.h"
#include <algorithm>
#include <vector>

namespace fx {
namespace {
enum Kind {Curl,Satin,Foil,Dust};
struct Colour {float r,g,b;};
constexpr Colour gold{1,.77f,.30f};
constexpr Colour tones[]={gold,{1,.34f,.44f},{.32f,.70f,1},gold,
                          {.40f,.88f,.58f},{.74f,.52f,1},{1,.95f,.88f},{1,.58f,.74f}};

struct Piece {
    Kind kind;
    int tone,shape=0;
    double phase,rotation,roll,swing,mirror,omega,size,rate,amplitude,kick=0;
    bool shiny;
    double z,light,velocity,born;
    // Both effects use the same tumbling and lighting, but different paths.
    Piece(Kind k,Dice &r,double scale,double depth):kind(k),z(depth){
        // Keep samples in the order of the reference, including overwritten
        // defaults. Changing one draw would change every subsequent particle.
        tone=int(r(0,8));phase=r();rotation=r(0,Turn);roll=r(-.4,.4);
        swing=r(0,Turn);mirror=r()<.5?-1:1;omega=r(1.9,3.1);shiny=r()<.4;
        if(kind==Curl){
            size=.155*scale*r(.85,1.2);rate=r(.28,.5);amplitude=r(.012,.024);
        }else if(kind==Satin){
            size=.165*scale*r(.85,1.2);rate=r(.35,.6);amplitude=r(.016,.03);
        }else if(kind==Foil){
            const double u=r();
            shape=u<.45?0:u<.63?1:u<.86?2:3;
            size=.040*scale*r(.8,1.2);rate=r(.7,1.5);amplitude=r(.008,.02);
            omega=r(3.5,6);roll=r(-1.2,1.2);kick=r(.6,1.6);
        }else{
            if(r()<.62)tone=0;
            size=r(.008,.015)*scale;rate=r(.9,2.2);amplitude=r(.008,.03);
        }
        if(r()<.5)rate=-rate;
    }
    struct Sway {double dx,dy,tip;};
    Sway sway(double age)const{
        const double k=ramp(.15,.9,age),w=omega*age+swing;
        return {amplitude*std::sin(w)*k,amplitude*.22*std::cos(2*w)*k,.55*std::cos(w)*k};
    }
    void draw(Sprites &out,double a,double x,double y,double tip,double alpha)const{
        const auto colour=tones[tone];
        if(kind==Curl||kind==Satin){
            const auto cell=kind==Curl?curl:satin;
            const double turn=phase+a*rate,f=(turn-std::floor(turn))*15;
            const int i=int(f);
            const double open=mix(.35,1,1-std::exp(-a/.2));
            const double h=size*open*(1+.05*std::sin(omega*a*1.6));
            const double w=size*.5*mix(1.15,1,open)*mirror,q=rotation+tip*.5+a*roll;
            out.put(cell(i%15),x,y,w,h,q,alpha,light,false,colour.r,colour.g,colour.b);
            out.put(cell((i+1)%15),x,y,w,h,q,alpha*(f-i),light,false,colour.r,colour.g,colour.b);
            return;
        }
        const double f=phase+a*rate+.1*tip+(kind==Foil?kick*std::exp(-a/.4):0);
        if(kind==Foil){
            out.put(foil(shape,frame(24,f)),x,y,size*mirror,size,rotation+tip+a*roll,
                    alpha,light*1.12,false,colour.r,colour.g,colour.b);
            const double flash=1-std::abs(f-.5*std::floor(f*2)-.46)/.035;
            if(shiny&&flash>0)out.put(Glint,x,y,size*1.7,size*1.7,0,alpha*flash*.85,1,true,1,.96f,.86f);
        }else{
            const double g=.5+.5*std::cos(Turn*f),k=g*g*g*g*g;
            out.put(foil(1,frame(24,f*.5)),x,y,size,size,rotation,alpha*(.55+.45*g),
                    .85+.45*g,true,colour.r,colour.g,colour.b);
            if(k>.12){
                const double span=size*(1.6+3.4*k);
                const bool warm=tone==0||tone==3;
                out.put(Glint,x,y,span,span,0,alpha*k,1,true,1,warm?.93f:1,warm?.72f:1);
            }
        }
    }
};
double quiet(double x,double y,double aspect){
    return 1-.65*ramp(.76,.82,y)*(1-ramp(.9,.95,y))*(1-ramp(.27,.34,std::abs(x/aspect-.5)));
}
bool farther(const Piece &a,const Piece &b){return a.z>b.z;}

struct Burst final:Party {
    struct Bit:Piece {
        using Piece::Piece;
        double dx,dy,tau,life;
    };
    std::vector<Bit> bits;
    double from,aspect,wind,end=.5;
    bool subtitles;
    Burst(quint32 seed,double origin,double ratio,double share,bool protect)
        :from(origin),aspect(ratio),subtitles(protect){
        Dice r(seed);
        const double side=qBound(-.5,(aspect/2-from)/aspect,.5);
        const double lean=side*.62+r(-.07,.07);
        wind=r(-.022,.022)+side*.02;
        bits.reserve(int(85*share)+4);
        auto add=[&](Kind kind,int total){
            const int n=share>0?int(total*share+(share<1?r():0)):0;
            const bool band=kind==Curl||kind==Satin;
            for(int i=0;i<n;++i){
                const double u=band?std::fmod(((i+r(.15,.85))/n+(kind==Satin?.13:0))*2,2.)-1:r(-1,1);
                const double z=kind!=Dust&&r()<.14?r(.42,.6):r(.7,1.15);
                const double scale=qMin(1.6,1/z);
                auto &p=bits.emplace_back(kind,r,band?qMin(scale,1.3):scale,z);
                if(band)p.tone=(seed*3+i*2+(kind==Satin))%8;
                const double angle=lean+u*.80;
                const double distance=(band?r(.62,.92):std::sqrt(r(.2,1)))*(1-.18*std::abs(u));
                p.dx=std::sin(angle)*distance*mix(1,scale,.35);
                p.dy=std::cos(angle)*distance*mix(1,scale,.12);
                p.tau=band?r(.17,.25):r(.14,.24);
                const double speeds[]={r(.15,.22),r(.13,.19),r(.17,.29),r(.05,.13)};
                p.velocity=speeds[kind]*mix(1,scale,.4);
                p.born=r(0,band?.05:.10);
                const double lives[]={r(3.2,4.3),r(3.4,4.6),r(2.6,4.3),r(1.6,3.8)};
                p.life=lives[kind];
                p.light=mix(1,.86,qBound(0.,(z-.7)/.45,1.))*(band?1.14:1);
                if(band)p.rotation=angle+r(-.4,.4);
                end=qMax(end,p.born+p.life);
            }
        };
        add(Curl,4);add(Satin,3);add(Foil,36);add(Dust,42);
        count=int(bits.size());
        std::stable_sort(bits.begin(),bits.end(),farther);
    }
    double length()const override{return end;}
    double pose()const override{return .95;}
    double poseLength()const override{return 1.9;}
    void draw(Sprites &out,double age)const override{
        if(age<0||age>=end)return;
        for(const auto &p:bits){
            const double a=age-p.born;
            if(a<0||a>p.life)continue;
            const auto sway=p.sway(a);
            const double travel=1-std::exp(-a/p.tau);
            const double x=from+p.dx*travel+wind*a*a*.5+sway.dx;
            const double y=1.05-p.dy*travel+p.velocity*(a-.5*(1-std::exp(-a/.5)))+sway.dy;
            if(y>1.1)continue;
            const double alpha=1-ramp(p.life-.7,p.life,a);
            p.draw(out,a,x,y,sway.tip,subtitles?alpha*quiet(x,y,aspect):alpha);
        }
    }
};

struct Shower final:Rain {
    struct Flake:Piece {
        using Piece::Piece;
        double x,low,trip;
    };
    std::vector<Flake> flakes;
    double aspect;
    bool subtitles;
    Shower(quint32 seed,double ratio,bool protect):aspect(ratio),subtitles(protect){
        Dice r(seed);
        flakes.reserve(52);
        for(int i=0;i<52;++i){
            const Kind kind=i%20==3?Curl:i%20==13?Satin:i%5<2?Dust:Foil;
            const double z=i%9==0&&kind!=Dust?r(.45,.6):r(.75,1.5);
            const double scale=qMin(1.7,1/z);
            auto &p=flakes.emplace_back(kind,r,scale,z);
            p.x=std::fmod(i*.618034+r(0,.05),1.)*1.1-.05;
            p.born=r(0,3.4);
            p.velocity=(kind==Dust?r(.13,.2):r(.19,.29))*mix(1,scale,.7);
            p.low=r(.66,1);
            p.light=mix(1,.76,qBound(0.,(z-.75)/.75,1.));
            p.trip=1.15/p.velocity+.4;
        }
        std::stable_sort(flakes.begin(),flakes.end(),farther);
    }
    double length()const override{return stop+6;}
    double pose()const override{return 0;}
    double poseLength()const override{return 0;}
    void draw(Sprites &out,double age)const override{
        if(age<0||age>=length())return;
        for(const auto &p:flakes){
            if(age<p.born)continue;
            const double trip=std::floor((age-p.born)/p.trip),born=p.born+trip*p.trip;
            if(born>stop+1.2)continue;
            const double a=age-born;
            const auto sway=p.sway(a+1);
            const double y=-.1+p.velocity*a+sway.dy;
            const double alpha=1-ramp(p.low-.14,p.low,y);
            if(alpha<=0)continue;
            const double x=std::fmod(p.x+trip*.382,1.1)*aspect+.02*a+sway.dx;
            p.draw(out,a+1,x,y,sway.tip,subtitles?alpha*quiet(x,y,aspect):alpha);
        }
    }
};
}
std::unique_ptr<Party> party(quint32 seed,double from,double aspect,double share,bool subtitles){
    return std::make_unique<Burst>(seed,from,aspect,qBound(0.,share,1.),subtitles);
}
std::unique_ptr<Rain> partyRain(quint32 seed,double aspect,bool subtitles){
    return std::make_unique<Shower>(seed,aspect,subtitles);
}
}
