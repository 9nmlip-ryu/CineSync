#pragma once
#include <QMap>
#include <QPointF>
#include <array>

using Seats=QMap<quint32,QPointF>;
using StereoBlock=std::array<double,960>;
struct Spatializer{
    std::array<float,639> history{};
    int previous=-1;
    bool placed=false;
    QPointF smoothed;
    static bool available();
    void render(QPointF direction,bool hrtf,const std::array<float,960>& pcm,StereoBlock &left,StereoBlock &right);
};

// Listener and source measured in metres in an 8 x 10 x 4 m screening room.
struct Geometry {
    QPointF listener{4,5},source{4,5.7};
    bool operator==(const Geometry &) const=default;
};
using Positions=QMap<quint32,Geometry>;
struct Reflections {
    struct Tap {int l=0,r=0;float gl=0,gr=0;};
    std::array<Tap,6> paths{};
    std::array<float,1280> line{};
    Geometry geometry;
    bool placed=false;
    int cursor=0;
    void locate(Geometry room);
    void render(const std::array<float,960> &input,StereoBlock &l,StereoBlock &r,double wet);
};
struct Hall {
    void clear();
    void render(const StereoBlock &mono,StereoBlock &l,StereoBlock &r,double wet);
    int remaining=0;
private:
    std::array<std::array<float,3840>,8> buffer{};
    std::array<int,8> offset{};
    std::array<float,8> filter{};
};
enum class OutputStyle { Unknown, Headphone, Speaker };
constexpr OutputStyle outputStyle(unsigned form){
    // Windows EndpointFormFactor values, no assumptions for unknown/virtual devices.
    if(form==3||form==5)return OutputStyle::Headphone;
    if(form==1||form==2||form==9)return OutputStyle::Speaker;
    return OutputStyle::Unknown;
}
