#include "stage.h"

namespace fx {
namespace {
constexpr double Together=1.6,NameTime=1.7,CrowdTime=2,Drying=.4;
// Eight stains, and those still on their way or drying; the rest of the sprites
// is left to the popcorn. Together they stay below Sprites::Limit.
constexpr int Stains=8,Fruits=16,Corns=176;
}
void Sprites::trim(){
    for(int i=0,extra=list.size()-Limit;i<list.size()&&extra>0;)
        if(list[i].spare){list.removeAt(i);--extra;}else ++i;
    if(list.size()>Limit)list.remove(0,list.size()-Limit);
}
double Stage::seat(int index){
    constexpr double row[Seats]={.5,.39,.61,.28,.72,.17,.83,.06};
    return row[qBound(0,index,Seats-1)];
}
// The middle belongs to oneself, everybody else sits down in order of appearance.
int Stage::place(const QString &actor,bool mine){
    if(mine)return 0;
    auto it=seats.constFind(actor);
    if(it==seats.cend())it=seats.insert(actor,1+seats.size()%(Seats-1));
    return *it;
}
// Anywhere on the picture but where subtitles stand: away from other stains, on the
// thrower's side. A second one from the same hand lands close to the first.
QPointF Stage::aim(const QString &actor,double from,Dice &r){
    const auto last=aims.constFind(actor);
    const bool close=last!=aims.cend()&&now-last->when<Together;
    QPointF best(qBound(.09*aspect,from,.91*aspect),.3);double top=-1e9;
    for(int i=0;i<18;++i){
        const double x=close?last->at.x()+r(-.17,.17):r(.07,.93)*aspect;
        const double y=close?last->at.y()+r(-.12,.12):r(.17,.52);
        if(x<.09*aspect||x>.91*aspect||y<.15||y>.56)continue;
        double gap=.3;
        for(const auto &a:acts)if(a.kind==Tomatoes&&a.dry==qInf())gap=qMin(gap,std::hypot(a.to.x()-x,a.to.y()-y));
        const double value=gap*(close?3:7)-qAbs(x-from)/aspect*1.1+r()*.6;
        if(value>top){top=value;best={x,y};}
    }
    aims[actor]={best,now};
    return best;
}
void Stage::play(Kind kind,const QString &actor,const QString &name,bool mine,quint32 seed){
    const int index=place(actor,mine);
    const double from=seat(index)*aspect;
    Act act{kind,actor,now,{},nullptr};
    if(kind==Tomatoes){
        QList<Act*> wet;int all=0;
        for(auto &a:acts)if(a.kind==Tomatoes){++all;if(a.dry==qInf())wet<<&a;}
        if(all<Fruits){
            // One more than the picture holds: the oldest dries as the new one arrives.
            for(int i=0;i<=wet.size()-Stains;++i)wet[i]->dry=qMax(now+.2,wet[i]->born+wet[i]->landing+.35);
            Dice r(seed);
            const int n=wet.size();
            act.to=aim(actor,from,r);
            auto one=tomato(seed,from,act.to,aspect,n>5?.66:n>3?.76:n>1?.88:1);
            act.landing=one->landing();act.effect=std::move(one);
        }
    }else{
        int recent=0,corns=0;
        for(const auto &a:acts)if(a.kind==Popcorn){corns+=a.corns;recent+=now-a.born<Together;}
        act.corns=qMin(recent>7?5:recent>4?7:recent>1?11:22,Corns-corns);
        if(act.corns>0)act.effect=popcorn(seed,from,aspect,act.corns,subtitles);
    }
    if(act.effect)acts.push_back(std::move(act));

    auto &tag=tags[index];
    const bool again=tag.actor==actor&&tag.kind==kind&&now-tag.when<Together;
    tag={actor,name,kind,now,again?tag.times+1:1};
    auto &wave=waves[kind];
    if(now-wave.last>=Together)wave={};
    wave.last=now;++wave.times;wave.actors.insert(actor);
    words();
}
void Stage::step(double seconds){
    now+=seconds;
    std::erase_if(acts,[&](const Act &a){return now-a.born>=length(a)||now-a.dry>=Drying;});
    words();
}
void Stage::words(){
    talking=false;
    for(int i=0;i<Seats;++i){
        const auto &t=tags[i];const bool on=now-t.when<NameTime;
        talking|=on;
        shownNames[i]=!on||t.name.isEmpty()?QString():t.times>1?QString("%1 ×%2").arg(t.name).arg(t.times):t.name;
    }
    shownCrowd.clear();int most=2;
    for(int k=0;k<Kinds;++k){
        const auto &w=waves[k];if(now-w.last>=CrowdTime)continue;
        talking=true;
        if(w.actors.size()<=most)continue;
        most=w.actors.size();
        shownCrowd=QString(k==Tomatoes?"%1 人一起扔了 🍅 ×%2":"%1 人一起撒了 🍿 ×%2").arg(most).arg(w.times);
    }
}
void Stage::draw(Sprites &out)const{
    for(const auto &a:acts){
        const double age=now-a.born;
        out.fade=1-qBound(0.,(now-a.dry)/Drying,1.);
        if(still){
            const double all=a.effect->poseLength();
            out.fade*=ramp(0,.15,age)*(1-ramp(all-.4,all,age));
            a.effect->draw(out,a.effect->pose());
        }else a.effect->draw(out,age);
    }
    out.fade=1;out.trim();
}
void Stage::clear(){
    acts.clear();seats.clear();aims.clear();
    for(auto &t:tags)t={};
    for(auto &w:waves)w={};
    words();
}
}
