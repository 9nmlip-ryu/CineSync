#pragma once
#include "effect.h"
#include <QHash>
#include <QSet>
#include <QStringList>
#include <vector>

// What is on the picture right now: who threw what, from which seat, how many at
// once, and the few words beside it. No clock and no drawing of its own.
namespace fx {
class Stage {
public:
    enum Kind {Tomatoes,Popcorn,Party,Kinds};
    static constexpr int Seats=8;
    double aspect=16/9.;
    bool subtitles=true,still=false;

    void play(Kind kind,const QString &actor,const QString &name,bool mine,quint32 seed);
    void step(double seconds);
    void draw(Sprites &out)const;
    void clear();
    bool busy()const{return !acts.empty()||rain||tail||talking;}
    bool raining()const{return rain||tail;}
    // By seat; empty where nobody sent anything lately.
    QStringList names()const{return shownNames;}
    QString crowd()const{return shownCrowd;}
    static double seat(int index);

    struct Act {
        Kind kind;QString actor;double born;QPointF to;
        std::unique_ptr<Effect> effect;
        double dry=qInf(),landing=0;int corns=0,confetti=0;
    };
    const std::vector<Act> &all()const{return acts;}
private:
    struct Aim {QPointF at;double when;};
    struct Tag {QString actor,name;Kind kind=Tomatoes;double when=-9;int times=0;};
    struct Wave {double last=-9,shown=-9;int times=0;QSet<QString> actors;};
    std::vector<Act> acts;
    std::unique_ptr<Rain> rain,tail;
    double rainStart=0,tailStart=0;
    // Before the third distinct participant, count just the rolling window.
    QList<QPair<double,QString>> waiting;
    QHash<QString,int> seats;
    QHash<QString,Aim> aims;
    Tag tags[Seats];
    Wave waves[Kinds];
    QStringList shownNames=QStringList(Seats,QString());
    QString shownCrowd;
    double now=0;
    bool talking=false;
    int place(const QString &actor,bool mine);
    QPointF aim(const QString &actor,double from,Dice &r);
    double length(const Act &a)const{return still?a.effect->poseLength():a.effect->length();}
    void words();
};
}
