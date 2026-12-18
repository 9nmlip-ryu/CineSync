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
// The audition fixture consumes raw 48 kHz mono float blocks and writes
// interleaved stereo floats. No system audio device or network is opened.
static int exportAudio(QStringList args){
    QFile in(args[2]),out(args[3]);
    REQUIRE(in.open(QIODevice::ReadOnly)&&out.open(QIODevice::WriteOnly));
    const auto mode=args[4];const bool headphone=!mode.contains("speaker");
    int frames=int(in.size()/sizeof(Mono));
    for(double angle:{0.,30.,-30.,90.,-90.,180.,999.}){
        Spatializer space;Hall hall;Reflections early;
        in.seek(0);
        for(int k=0;k<frames+45;++k){
            Mono pcm{};StereoBlock l{},r{};
            if(k<frames)REQUIRE(in.read(reinterpret_cast<char*>(pcm.data()),sizeof(pcm))==sizeof(pcm));
            double a=angle==999.?90.-180.*std::min(1.,double(k)/frames):angle;
            space.render({a*pi/180,1},headphone,pcm,l,r);
            if(mode.contains("hall")){
                double wet=headphone?1.:.55;
                early.locate({{4,5},{4-.7*std::sin(a*pi/180.),5+.7*std::cos(a*pi/180.)}});
                early.render(pcm,l,r,wet);
                StereoBlock send{};std::copy(pcm.begin(),pcm.end(),send.begin());
                hall.render(send,l,r,wet);
            }
            std::array<float,1920> data{};
            for(int i=0;i<960;++i){data[i*2]=l[i];data[i*2+1]=r[i];}
            REQUIRE(out.write(reinterpret_cast<const char*>(data.data()),sizeof(data))==sizeof(data));
        }
    }
    return 0;
}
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
    if(argc==5&&app.arguments()[1]=="--render")return exportAudio(app.arguments());
    REQUIRE(diffuseField()==0);
    REQUIRE(outputStyle(3)==OutputStyle::Headphone&&outputStyle(5)==OutputStyle::Headphone);
    REQUIRE(outputStyle(1)==OutputStyle::Speaker&&outputStyle(2)==OutputStyle::Speaker&&outputStyle(9)==OutputStyle::Speaker);
    REQUIRE(outputStyle(0)==OutputStyle::Unknown);
    Reflections wall;wall.locate({{4,5},{4,6}});
    REQUIRE(wall.paths[0].l<wall.paths[0].r&&wall.paths[1].l==wall.paths[0].r);
    REQUIRE(wall.paths[0].l==std::lround((std::sqrt(65.)-1)*48000/343-15*8/std::sqrt(65.)));
    Hall hall;std::array<double,80> energy{};
    for(int frame=0;frame<80;++frame){
        StereoBlock send{},left{},right{};if(!frame)send[0]=1;
        hall.render(send,left,right,1);
        for(int i=0;i<960;++i)energy[frame]+=left[i]*left[i]+right[i]*right[i];
    }
    for(int i=78;i>=0;--i)energy[i]+=energy[i+1];
    REQUIRE(energy[0]>0&&energy.back()<energy[0]*1.e-10);
    int t5=0,t35=0;
    for(int i=0;i<80;++i){
        if(energy[i]>energy.front()*.31623)t5=i;
        if(energy[i]>energy.front()*.00031623)t35=i;
    }
    qInfo()<<"Hall RT60 estimate (s)"<<(t35-t5)*.04;
    REQUIRE((t35-t5)*.04>=.6&&(t35-t5)*.04<=.8);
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
