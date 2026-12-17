#pragma once
#include <QMap>
#include <QPointF>
#include <array>

using Seats=QMap<quint32,QPointF>;
using StereoBlock=std::array<double,960>;
struct Spatializer{
    std::array<float,511> l{},r{};
    bool placed=false;
    QPointF smoothed;
    static bool available();
    void render(QPointF direction,bool hrtf,const std::array<float,960>& pcm,StereoBlock &left,StereoBlock &right);
};
