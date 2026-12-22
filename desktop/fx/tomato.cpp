#include "effect.h"

// 🍅: heavy, aimed, one hit, and a mess that stays for a moment.
namespace fx {
namespace {
constexpr double Wide=.088,Near=.3;
struct Thrown final:Tomato {
    struct Splash {double vx,vy,vz,s,life;};
    struct Peel {double vx,vy,vz,s;int kind;double spin,phase,angle;};
    struct Drip {double x,y,w,length,delay,tau;};
    double size,middle,flight,x0,y0,x1,y1,arc,rate,start,radius,tilt,push;
    QPointF to;
    int flip,look,mirror;
    Splash splashes[15];
    Peel peels[3];
    struct {double x,y,angle,s,off;int kind,frame;} stuck;
    Drip drips[5];

    Thrown(quint32 seed,double from,QPointF target,double aspect,double scale):size(scale),middle(aspect/2),to(target){
        Dice r(seed);
        flight=r(.47,.54);
        x0=(from-middle)*Near;y0=.7*Near;x1=to.x()-middle;y1=to.y()-.5;
        arc=r(.085,.115);rate=r(2.1,2.9);start=r();flip=r()<.5?-1:1;
        radius=.083*size*r(.93,1.1);look=int(r(0,6));tilt=r(-.5,.5);mirror=r()<.5?-1:1;
        push=qBound(-.3,(to.x()-from)*.35,.3);
        for(auto &p:splashes){
            const double a=r(0,Turn),q=r(.22,.75);
            p.vx=std::cos(a)*q+push;p.vy=std::sin(a)*q*.8-.22;p.vz=r(.1,.75);
            const double k=r();p.s=.006+.014*k*k;p.life=r(.34,.7);
        }
        for(int i=0;i<3;++i){
            auto &p=peels[i];
            p.vx=r(-.42,.42)+push;p.vy=r(-.62,-.2);p.vz=r(.15,.5);p.s=r(.026,.04);p.kind=i%2;
            p.spin=r(1.2,2.6);if(r()<.5)p.spin=-p.spin;
            p.phase=r();p.angle=r(0,Turn);
        }
        stuck.x=r(-.35,.35);stuck.y=r(-.3,.2);stuck.angle=r(0,Turn);stuck.s=r(.026,.034);
        stuck.off=r(.75,1.15);stuck.kind=int(r(0,2));stuck.frame=r()<.5?0:7;
        const int longest=int(r(0,5));
        for(int i=0;i<5;++i){
            auto &d=drips[i];
            d.x=(i-2)*.24+r(-.08,.08);d.y=.34-qAbs(i-2)*.09;d.w=r(.13,.22);
            d.length=r(.55,1.2);if(i==longest||i==2)d.length+=r(.7,1.7);
            d.delay=r(.06,.45);d.tau=r(.4,.85);
        }
    }
    double landing()const override{return flight;}
    double length()const override{return flight+3;}
    double pose()const override{return flight+.8;}
    double poseLength()const override{return 2.2;}

    struct Place {double x,y,z,wx,wy;};
    Place at(double s)const{
        const double z=mix(Near,1,s),x=mix(x0,x1,s),y=mix(y0,y1,s)-arc*4*s*(1-s);
        return {middle+x/z,.5+y/z,z,x,y};
    }
    // Lit by the screen. Its shadow from the projector runs to meet it.
    void fly(Sprites &out,double a)const{
        const double s=a/flight,light=mix(.5,1,s*s);
        const auto p=at(s);const auto cell=fruit(frame(36,start+a*rate));
        const double k=2.6/(p.z+1.6),shade=Wide*k*mix(3.2,1.35,s);
        out.put(Shade,middle+p.wx*k,.5-.55+(p.wy+.55)*k+.012*(1-s),shade,shade,0,.12+.42*s*s);
        for(int i=0;i<2;++i){
            const double back=i?.026:.05;if(s<=back)continue;
            const auto g=at(s-back);const double w=Wide*size*1.32/g.z;
            out.put(cell,g.x,g.y,w*flip,w,0,(i?.24:.12)*ramp(0,.2,s),light);
        }
        const double w=Wide*size/p.z*1.32;
        out.put(cell,p.x,p.y,w*flip,w,0,1,light);
    }
    void draw(Sprites &out,double age)const override{
        if(age<0)return;
        if(age<flight){fly(out,age);return;}
        const double a=age-flight,tx=to.x(),ty=to.y(),R=radius;
        const double film=1-ramp(1.55,2.55,a),mass=1-ramp(1.9,2.95,a);
        const double grow=1-.74*std::exp(-a/.03),sag=1-std::exp(-a/.9),S=R*4.2*grow;
        if(a<.34){
            const double q=a/.34,w=mix(.12,.5,1-std::pow(1-q,3))*size;
            out.put(Ring,tx,ty,w,w,0,.1*(1-q)*(1-q),1,true);
        }
        for(const auto &d:drips){
            const double t=a-d.delay;if(t<=0)continue;
            const double L=d.length*R*(1-std::exp(-t/d.tau)),W=d.w*R*1.9*ramp(0,.12,t),head=W*42/38;
            const double x=tx+d.x*R*mirror,top=ty+(d.y+.06*sag)*R,end=top+L;
            if(L>head*.5)out.put(Trail,x,(top+end-head*.5)/2,W*mix(1,.72,ramp(.6,2.2,a)),end-head*.5-top,0,film*.96);
            out.put(Bead,x,end,W,head,0,film*.96);
        }
        out.put(juice(look),tx,ty+.1*R*sag,S*mirror,S*(1+.05*sag),tilt,film);
        const double slide=R*(.1*sag+.62*std::pow(qBound(0.,(a-.2)/2.4,1.),1.6));
        out.put(pulp(look),tx,ty+slide,S*.6*mirror,S*.6*(1+.1*sag),tilt,mass);
        const double u=a-stuck.off,fall=u>0?.02*u+.62*u*u:0;
        if(fall<.7){
            const double w=stuck.s*size*grow*1.2;
            out.put(peel(stuck.kind,u>0?frame(8,stuck.frame/8.+u*1.1):stuck.frame),tx+stuck.x*R,ty+stuck.y*R+slide*.7+fall,w,w,stuck.angle,1-ramp(.35,.7,fall));
        }
        if(a<.06){
            const double q=a/.06,w=Wide*size*1.32;
            out.put(fruit(frame(36,start+flight*rate)),tx,ty,w*flip*(1+.55*q),w*(1-.3*q),0,1-q*q);
        }
        for(const auto &p:splashes){
            if(a>p.life)continue;
            const double z=1-p.vz*a,vy=p.vy+1.9*a,speed=std::hypot(p.vx,vy);
            const double stretch=1+qMin(1.5,speed*1.3)*(1-a/p.life);
            out.put(Drop,tx+p.vx*a/z,ty+(p.vy*a+.95*a*a)/z,p.s*size*stretch/z,p.s*size/z/std::sqrt(stretch),
                std::atan2(vy,p.vx),1-ramp(.75,1,a/p.life),1,true);
        }
        for(const auto &p:peels){
            const double z=1-p.vz*qMin(a,.9),y=ty+(p.vy*a+1.05*a*a)/z;
            if(y>1.06||a>1.4)continue;
            out.put(peel(p.kind,frame(8,p.phase+a*p.spin)),tx+p.vx*a/z,y,p.s*size/z,p.s*size/z,p.angle+a*1.5,1,1,true);
        }
    }
};
}
std::unique_ptr<Tomato> tomato(quint32 seed,double from,QPointF to,double aspect,double size){
    return std::make_unique<Thrown>(seed,from,to,aspect,size);
}
}
