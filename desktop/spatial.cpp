#include "spatial.h"
#include <QFile>
#include <cmath>
#include <complex>
#include <algorithm>
#include <numbers>

namespace {
constexpr int length=2048,taps=640,block=960;
constexpr double pi=std::numbers::pi;
using Complex=std::complex<float>;
using Spectrum=std::array<Complex,length>;
static_assert(length>=taps-1+block);

// One overlap-save transform per speaker, shared by both ears. No allocation
// or trigonometry inside the FFT, no extra block of output latency.
struct Fourier {
    std::array<Complex,length/2> roots;
    Fourier(){
        for(int i=0;i<length/2;++i)roots[i]=std::polar(1.f,float(-2*pi*i/length));
    }
    void transform(Spectrum &v,bool inverse=false)const{
        for(int i=1,j=0;i<length;++i){
            int bit=length/2;
            for(;j&bit;bit>>=1)j^=bit;
            j^=bit;if(i<j)std::swap(v[i],v[j]);
        }
        for(int half=1;half<length;half*=2){
            const int stride=length/(2*half);
            for(int b=0;b<length;b+=2*half)for(int k=0;k<half;++k){
                const auto w=roots[k*stride];
                const auto a=v[b+k],c=v[b+k+half]*(inverse?std::conj(w):w);
                v[b+k]=a+c;v[b+k+half]=a-c;
            }
        }
    }
};
struct Kemar {
    Fourier fft;
    std::array<double,72> az;
    Spectrum bank[72][2]{};
    bool ready=false;
    Kemar(){
        QFile a(":/az.npy"),h(":/hrir.npy");
        if(!a.open(QIODevice::ReadOnly)||!h.open(QIODevice::ReadOnly))return;
        auto angles=a.readAll(),samples=h.readAll();
        if(angles.size()!=128+sizeof(az)||samples.size()!=128+72*taps*2*int(sizeof(float)))return;
        memcpy(az.data(),angles.constData()+128,sizeof(az));
        for(int i=0;i<72;++i)for(int ear=0;ear<2;++ear){
            auto &buf=bank[i][ear];
            for(int j=0;j<taps;++j){
                float v;memcpy(&v,samples.constData()+128+((i*taps+j)*2+ear)*sizeof(float),sizeof(v));
                if(!std::isfinite(v))return;
                buf[j]=v/length;
            }
            fft.transform(buf);
        }
        ready=true;
    }
};
const Kemar& model(){static const Kemar data;return data;}
}
bool Spatializer::available(){return model().ready;}
void Spatializer::render(QPointF d,bool hrtf,const std::array<float,block>& pcm,StereoBlock &left,StereoBlock &right){
    if(!placed){smoothed=d;placed=true;}
    smoothed.rx()+=.24*std::remainder(d.x()-smoothed.x(),2*pi);
    smoothed.ry()+=.24*(d.y()-smoothed.y());
    double angle=smoothed.x(),gain=smoothed.y();
    if(!hrtf||!available()){
        double t=(1-std::sin(angle))*pi/4;
        auto gl=std::cos(t)*gain,gr=std::sin(t)*gain;
        for(int i=0;i<block;++i){left[i]+=pcm[i]*gl;right[i]+=pcm[i]*gr;}
        history.fill(0);previous=-1;return;
    }
    auto &data=model();
    int index=0;double best=361;
    for(int i=0;i<72;i++){
        auto dist=std::abs(std::remainder(data.az[i]-angle*180/pi,360.));
        if(dist<best){best=dist;index=i;}
    }
    Spectrum input{},out;
    for(int i=0;i<taps-1;++i)input[i]=history[i];
    for(int i=0;i<block;++i)input[i+taps-1]=pcm[i];
    std::copy_n(pcm.end()-history.size(),history.size(),history.begin());
    data.fft.transform(input);
    const bool moving=previous>=0&&previous!=index;
    for(int ear=0;ear<2;++ear){
        auto convolve=[&](int dir){
            for(int i=0;i<length;++i)out[i]=input[i]*data.bank[dir][ear][i];
            data.fft.transform(out,true);
        };
        StereoBlock old;
        if(moving){
            convolve(previous);
            for(int i=0;i<block;++i)old[i]=out[i+taps-1].real();
        }
        convolve(index);
        auto &dest=ear?right:left;
        double cross=0,p1=0,p2=0;
        if(moving)for(int i=0;i<block;++i){
            double x=out[i+taps-1].real();cross+=x*old[i];p1+=x*x;p2+=old[i]*old[i];
        }
        // Equal-power fade, compensated for correlated neighbouring filters.
        double rho=std::clamp(cross/std::sqrt(p1*p2+1.e-25),0.,1.);
        for(int i=0;i<block;++i){
            double v=out[i+taps-1].real();
            if(moving){
                double t=pi*.5*i/(block-1),a=std::cos(t),b=std::sin(t);
                v=(old[i]*a+v*b)/std::sqrt(1+2*rho*a*b);
            }
            dest[i]+=v*gain;
        }
    }
    previous=index;
}
