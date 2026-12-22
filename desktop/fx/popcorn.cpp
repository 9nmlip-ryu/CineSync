#include "effect.h"
#include <algorithm>

// 🍿: light, upward, towards us. Hard seeds burst into fluff on their way up.
namespace fx {
namespace {
constexpr double Floor=.985;
struct Tossed final:Effect {
    struct Crumb {double angle,speed,s;int frame;};
    struct Corn {
        double z,near,delay,vx,vy,burst,x0,x1,y1,wx,wy,fall,tau,land,hop;
        int shape;
        double phase,rate,size;
        int mirror;
        double angle,sway,beat,light;
        Crumb crumbs[2];
        double height(double t)const{return y1+fall*t+(wy-fall)*tau*(1-std::exp(-t/tau));}
    };
    static constexpr double Gravity=3;
    QList<Corn> corns;
    double aspect,last=0;
    bool subtitles;

    Tossed(quint32 seed,double from,double wide,int count,bool lines):aspect(wide),subtitles(lines){
        Dice r(seed);
        const double lean=qBound(-.5,(aspect/2-from)/aspect,.5)*.35;
        for(int i=0;i<count;++i){
            Corn p{};
            p.z=r()<.16?r(.36,.5):r(.56,1.1);
            p.near=qMin(1.9,1/p.z);p.delay=r(0,.1);
            p.vx=(r(-.42,.42)+lean)*std::sqrt(p.near);p.vy=-r(1.35,2.55);
            p.burst=r(.1,.26)-p.vy/Gravity*.36;
            p.x0=from+r(-.045,.045);p.x1=p.x0+p.vx*p.burst;
            p.y1=1.05+p.vy*p.burst+Gravity*p.burst*p.burst/2;
            const double a=r(-M_PI*.95,-M_PI*.05),kick=r(.2,.5);
            p.wx=p.vx*.55+std::cos(a)*kick;p.wy=(p.vy+Gravity*p.burst)*.4+std::sin(a)*kick;
            p.fall=r(.40,.58)*mix(1,p.near,.5);p.tau=r(.26,.4);
            double low=0,high=4;
            for(int k=0;k<24;++k){const double m=(low+high)/2;(p.height(m)<Floor?low:high)=m;}
            p.land=low;p.hop=r(.2,.34);p.shape=int(r(0,4));p.phase=r();
            p.rate=r(.45,1.05);if(r()<.5)p.rate=-p.rate;
            p.size=.06*p.near*r(.86,1.14);p.mirror=r()<.5?-1:1;p.angle=r(-.6,.6);
            p.sway=r(.006,.016);p.beat=r(5,8);p.light=mix(1,.84,qBound(0.,(p.z-.56)/.5,1.));
            for(auto &c:p.crumbs){c.angle=r(0,Turn);c.speed=r(.12,.3);c.s=r(.008,.014);c.frame=int(r(0,24));}
            last=qMax(last,p.delay+p.burst+p.land+.42);
            corns.append(p);
        }
        // Those close to us pass in front.
        std::stable_sort(corns.begin(),corns.end(),[](const Corn &a,const Corn &b){return a.z>b.z;});
    }
    double length()const override{return last;}
    double pose()const override{return .74;}
    double poseLength()const override{return 1.6;}
    void draw(Sprites &out,double age)const override{
        for(const auto &p:corns){
            const double a=age-p.delay;if(a<0)continue;
            if(a<p.burst){
                const double w=.027*p.near;
                out.put(kernel(frame(8,p.phase+a*3.2*p.mirror)),p.x0+p.vx*a,1.05+p.vy*a+Gravity*a*a/2,w,w,0,1,p.light);
                continue;
            }
            const double t=a-p.burst,over=t-p.land;
            const double puff=t<.055?mix(.4,1.2,1-(1-t/.055)*(1-t/.055)):mix(1.2,1,ramp(.055,.2,t));
            double y=p.height(qMin(t,p.land)),alpha=1;
            double x=p.x1+p.wx*p.tau*(1-std::exp(-t/p.tau))+p.sway*std::sin(p.beat*t)*ramp(.1,.6,t);
            if(over>0){
                y=Floor-(p.hop*over-1.25*over*over);x+=p.wx*.12*over;
                alpha=1-ramp(.16,.4,over);if(alpha<=0)continue;
            }
            // Lighter where the subtitles usually are.
            if(subtitles)alpha*=1-.55*ramp(.79,.83,y)*(1-ramp(.9,.94,y))*(1-ramp(.27,.34,qAbs(x/aspect-.5)));
            if(t<.09)out.put(Glow,p.x1,p.y1,.1*p.near,.1*p.near,0,.34*(1-t/.09),1,true);
            out.put(fluff(p.shape,frame(24,p.phase+t*p.rate)),x,y,p.size*puff*p.mirror,p.size*puff,
                p.angle+.5*std::sin(p.beat*.5*t),alpha,p.light);
            if(t<.42)for(const auto &c:p.crumbs)
                out.put(fluff(p.shape,c.frame),p.x1+std::cos(c.angle)*c.speed*t*p.near,
                    p.y1+(std::sin(c.angle)*c.speed-.12)*t*p.near+.8*t*t,c.s*p.near,c.s*p.near,0,1-ramp(.24,.42,t),p.light,true);
        }
    }
};
}
std::unique_ptr<Effect> popcorn(quint32 seed,double from,double aspect,int count,bool subtitles){
    return std::make_unique<Tossed>(seed,from,aspect,count,subtitles);
}
}
