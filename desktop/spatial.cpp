#include "spatial.h"
#include <QFile>

#include <cmath>

namespace {
struct Kemar {
    std::array<double,72> az;
    float impulse[72][512][2]{};
    bool ready=false;
    Kemar(){
        QFile a(":/az.npy"),h(":/hrir.npy");
        if(!a.open(QIODevice::ReadOnly)||!h.open(QIODevice::ReadOnly))return;
        auto angles=a.readAll(),samples=h.readAll();
        if(angles.size()!=128+sizeof(az)||samples.size()!=128+sizeof(impulse))return;
        memcpy(az.data(),angles.constData()+128,sizeof(az));
        memcpy(impulse,samples.constData()+128,sizeof(impulse));
        ready=true;
    }
};
const Kemar& model(){static Kemar data;return data;}
}
bool Spatializer::available(){return model().ready;}
void Spatializer::render(QPointF d,bool hrtf,const std::array<float,960>& pcm,StereoBlock &left,StereoBlock &right){
    if(!placed){smoothed=d;placed=true;}
    smoothed.rx()+=.24*std::remainder(d.x()-smoothed.x(),6.283185307179586);
    smoothed.ry()+=.24*(d.y()-smoothed.y());
    double angle=smoothed.x(),gain=smoothed.y();
    if(!hrtf||!available()){
        double t=(1-std::sin(angle))*.7853981634;
        auto gl=std::cos(t)*gain,gr=std::sin(t)*gain;
        for(int i=0;i<960;++i){left[i]+=pcm[i]*gl;right[i]+=pcm[i]*gr;}
        l.fill(0);r.fill(0);return;
    }
    auto &data=model();
    int index=0;double best=361;
    for(int i=0;i<72;i++){
        auto dist=std::abs(std::remainder(data.az[i]-angle*57.295779513,360.));
        if(dist<best){best=dist;index=i;}
    }
    std::array<float,1471> x{},y{};
    std::copy(l.begin(),l.end(),x.begin());std::copy(r.begin(),r.end(),y.begin());
    for(int i=0;i<960;++i)if(pcm[i]!=0){
        float v=pcm[i]*gain*.8;
        for(int k=0;k<512;k++){x[i+k]+=v*data.impulse[index][k][0];y[i+k]+=v*data.impulse[index][k][1];}
    }
    for(int i=0;i<960;++i){left[i]+=x[i];right[i]+=y[i];}
    std::copy(x.begin()+960,x.end(),l.begin());std::copy(y.begin()+960,y.end(),r.begin());
}
