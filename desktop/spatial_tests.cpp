#include "spatial.h"
#include <QCoreApplication>
#include <QFile>
#include <QDebug>
#include <cmath>
#include <numbers>
#include <random>
#include <numeric>
#include <complex>
#define REQUIRE(c) do{if(!(c)){qWarning()<<__LINE__<<#c;return 1;}}while(false)
using Mono=std::array<float,960>;
constexpr auto pi=std::numbers::pi;
// Recover the transfer function from a finite white-noise input including
// the convolution tail. Measure the actual compiled bank over both ears.
static int diffuseField(){
    std::mt19937 rng(7);
    Mono white{};for(auto &v:white)v=std::uniform_real_distribution<float>(-1,1)(rng);
    auto power=[](const auto &signal,double f){
        std::complex<double> acc{},z=std::polar(1.,-2*pi*f/48000);
        for(auto v:signal)acc=acc*z+double(v);
        return std::norm(acc);
    };
    std::array<double,22> average{};
    for(int dir=0;dir<72;++dir){
        Spatializer s;StereoBlock l{},r{},u{},v{};
        QPointF point{dir*2*pi/72,1.};s.render(point,true,white,l,r);s.render(point,true,Mono{},u,v);
        std::array<float,1920> left{},right{};
        for(int i=0;i<960;++i){
            left[i]=l[i];left[i+960]=u[i];right[i]=r[i];right[i+960]=v[i];
        }
        for(int k=0;k<22;++k){
            const double center=k==21?12000.:100.*std::exp2(k/3.);
            for(int p=0;p<12;++p){
                double f=center*std::exp2(((p+.5)/12-.5)/3);
                average[k]+=(power(left,f)+power(right,f))/(144*12*power(white,f));
            }
        }
    }
    for(auto &v:average)v=10*std::log10(v);
    double mean=std::accumulate(average.begin(),average.end(),0.)/average.size();
    auto pair=std::minmax_element(average.begin(),average.end());
    qInfo()<<"Horizontal 1/3 octave relative dB"<<*pair.first-mean<<*pair.second-mean;
    for(auto v:average)REQUIRE(std::abs(v-mean)<=2.);
    return 0;
}
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    REQUIRE(Spatializer::available());
    REQUIRE(diffuseField()==0);
    Spatializer s;StereoBlock l{},r{};Mono pcm{};pcm[0]=1;
    s.render({pi/2,1},true,pcm,l,r);
    double ll=0,rr=0,peak=-1;int lag=0;
    for(int i=0;i<960;++i){ll+=l[i]*l[i];rr+=r[i]*r[i];}
    for(int j=0;j<90;++j){
        double z=0;for(int i=0;i+j<960;++i)z+=l[i]*r[i+j];
        if(z>peak){peak=z;lag=j;}
    }
    REQUIRE(ll>rr&&std::abs(lag-38)<=1);
    // Check the overlap-save boundary against the actual impulse response.
    Spatializer shifted;Mono delayed{};delayed.back()=1;StereoBlock a{},b{};
    shifted.render({pi/2,1},true,delayed,a,b);
    a={};b={};shifted.render({pi/2,1},true,Mono{},a,b);
    for(int i=0;i<639;++i)REQUIRE(std::abs(a[i]-l[i+1])<.00001);
    Spatializer front,motion;
    double dry=0,wet=0,last=0,jump=0;
    for(int k=0;k<80;++k){
        for(int j=0;j<960;++j){
            double t=(960*k+j)/48000.;
            pcm[j]=std::sin(2*pi*600*t);
        }
        a={};b={};motion.render({pi*.5*k/79,1},true,pcm,a,b);
        jump=std::max(jump,std::abs(a.front()-last));last=a.back();
        for(int j=0;j<960;++j){
            double t=(960*k+j)/48000.;
            pcm[j]=std::sin(2*pi*(300*t+3100*t*t/3.2));
            dry+=pcm[j]*pcm[j];
        }
        a={};b={};front.render({0,1},true,pcm,a,b);
        for(int j=0;j<960;++j)wet+=(a[j]*a[j]+b[j]*b[j])*.5;
    }
    qInfo()<<"ITD samples"<<lag<<"front dB"<<10*std::log10(wet/dry)<<"max boundary step"<<jump;
    REQUIRE(std::abs(10*std::log10(wet/dry))<.5&&jump<.25);
    return 0;
}
