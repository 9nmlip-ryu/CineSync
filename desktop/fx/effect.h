#pragma once
#include <QList>
#include <QPointF>
#include <QtMath>
#include <memory>

// What the motion of a reaction is made of. Lengths are in picture heights:
// x runs from 0 to width/height, y from 0 (top) to 1 (bottom). Time is in seconds.
namespace fx {
constexpr double Turn=2*M_PI;
// A rectangle of one of the two pictures, in pixels.
struct Cell {float x,y,w,h;int sheet;};
struct Sprite {
    Cell cell;
    float x,y,w,h;          // centre and size; a negative width is mirrored
    float angle,alpha,light;
    float red,green,blue;
    bool spare;             // a crumb or a splash, the first to go when there are too many
};
struct Sprites {
    static constexpr int Limit=512;
    QList<Sprite> list;
    double fade=1;
    void put(const Cell &cell,double x,double y,double w,double h,double angle,double alpha,double light=1,bool spare=false,
             float red=1,float green=1,float blue=1){
        alpha*=fade;
        if(alpha>.004)list.append({cell,float(x),float(y),float(w),float(h),float(angle),float(qMin(1.,alpha)),float(light),red,green,blue,spare});
    }
    void trim();
};
// The same numbers from the same seed on every system.
class Dice {
    quint32 s;
public:
    explicit Dice(quint32 seed):s(seed*2654435761u){if(!s)s=1;(*this)();(*this)();}
    double operator()(double a=0,double b=1){
        s^=s<<13;s^=s>>17;s^=s<<5;
        return a+(b-a)*(s/4294967296.);
    }
};
inline double mix(double a,double b,double k){return a+(b-a)*k;}
inline double ramp(double a,double b,double v){const double k=qBound(0.,(v-a)/(b-a),1.);return k*k*(3-2*k);}
inline int frame(int count,double turns){const int n=int(std::floor(turns*count))%count;return n<0?n+count:n;}

inline Cell fruit(int i){return {i%12*168.f,i/12*168.f,168,168,0};}
inline Cell fluff(int shape,int i){return {i*84.f,504+shape*84.f,84,84,0};}
inline Cell kernel(int i){return {i*84.f,840,84,84,0};}
inline Cell peel(int kind,int i){return {(8+kind*8+i)*84.f,840,84,84,0};}
constexpr Cell Drop{0,924,100,100,0},Shade{100,924,100,100,0},Glow{200,924,100,100,0},Ring{300,924,100,100,0},
    Trail{521,928,38,50,0},Bead{521,980,38,42,0};
inline Cell juice(int i){return {i*420.f,0,420,420,1};}
inline Cell foil(int kind,int i){return {1512+i*42.f,420+kind*42.f,42,42,1};}
constexpr Cell Glint{1512,588,84,84,1};
inline Cell curl(int i){return {i*84.f,672,84,168,1};}
inline Cell satin(int i){return {1260+i*84.f,672,84,168,1};}
// Pack all six 252px pulp cells contiguously. The party cells start at 1512.
inline Cell pulp(int i){return {i*252.f,420,252,252,1};}

// One reaction on the picture. Where everything is depends on its age alone, so
// late frames, a pause and a test at any moment all give the right picture.
struct Effect {
    virtual ~Effect()=default;
    virtual double length()const=0;
    virtual void draw(Sprites &out,double age)const=0;
    // The moment that stands for the whole when motion is reduced, and for how long.
    virtual double pose()const=0;
    virtual double poseLength()const=0;
};
struct Party:Effect {int count=0;};
struct Rain:Effect {double stop=1.6;};
std::unique_ptr<Party> party(quint32 seed,double from,double aspect,double share,bool subtitles);
std::unique_ptr<Rain> partyRain(quint32 seed,double aspect,bool subtitles);
struct Tomato:Effect {
    virtual double landing()const=0;
};
std::unique_ptr<Tomato> tomato(quint32 seed,double from,QPointF to,double aspect,double size);
std::unique_ptr<Effect> popcorn(quint32 seed,double from,double aspect,int count,bool subtitles);
}
