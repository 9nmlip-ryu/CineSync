#pragma once

#include <QtGlobal>
#include <cmath>

// Explicit seeks (including scheduled starts) must retain their exact target.
// Heartbeats and simple transport changes can be superseded by a fresh read.
enum class PotIntent { Position, Toggle, PeerToggle, Correction };

struct PotReading {
    double raw=0;
    qint64 changed=-1;
    bool moving=false;
    bool frameSeekable=false;
    static constexpr int cacheMs=750;

    // Fast reads only request a verified full poll. Normal playback can
    // report the same cached sample for ~500 ms, then step by that much.
    bool needsPoll(bool playing,double position,qint64 now)const {
        if(changed<0)return false;
        if(playing!=moving)return true;
        if(position==raw)return false;
        const double elapsed=moving?qBound(qint64(0),now-changed,qint64(cacheMs))/1000.:0.;
        return std::abs(position-raw-elapsed)>.55;
    }

    bool superseded(bool playing,double position,qint64 now)const {
        if(changed<0)return false;
        if(playing!=moving)return true;
        if(position==raw||now<changed||now-changed>cacheMs)return false;
        const auto prediction=raw+(moving?(now-changed)/1000.:0.);
        return std::abs(position-prediction)>.55;
    }

    // Small differences at rest do not accumulate. Re-seeking a long-GOP
    // file to improve a stopped frame can instead lose an entire GOP.
    bool keepPausedFrame(double error)const {
        return !frameSeekable&&std::abs(error)<=cacheMs/1000.;
    }

    bool issueSeek(PotIntent intent,bool playing,bool requested,double actual,double target,
                   double tolerance,qint64 now)const {
        if(intent==PotIntent::Position)return std::abs(actual-target)>.040;
        if(intent==PotIntent::Correction&&!playing&&!requested&&keepPausedFrame(actual-target))return false;
        // The worker sees the latest status, even when follow() saw a stale pause.
        // Project only a known, unchanged running sample. A new read wins.
        if(playing&&moving&&changed>=0&&actual==raw&&now>=changed&&now-changed<=cacheMs)
            actual+=(now-changed)/1000.;
        // Only a remote transport transition has an independent target.
        // The state is checked again against the actual player in the worker.
        // Local toggles, duplicate commands and heartbeats must not fine-seek.
        const bool peer=intent==PotIntent::PeerToggle;
        // The first post-pause read may still be a cached running value.
        // Only on a verified all-intra source, pin an explicit remote
        // playing -> paused transition to the leader's exact stop once.
        // The player is paused before seeking. Repeated pauses do not enter here.
        if(peer&&playing!=requested&&frameSeekable)
            return !requested||std::abs(actual-target)>.12;
        // An ordinary resume may be announced one cached status period late.
        // A GOP seek on this small delta loses more than waiting for motion.
        // Do not change explicit seeks, running corrections or frame-accurate transitions.
        if(!playing&&requested&&!frameSeekable&&intent!=PotIntent::Position)
            return std::abs(actual-target)>qMax(cacheMs/1000.,tolerance);
        const double limit=peer||intent==PotIntent::Toggle||playing!=requested?qMax(.60,tolerance):tolerance;
        return std::abs(actual-target)>limit;
    }
};

// One per bound PotPlayer. Clock values use the room's monotonic millisecond
// epoch. Only the GUI thread updates this state. The worker gets a reading copy.
struct PotSync : PotReading {
    enum class Event { Hold, Cached, Sample, Toggle, Seek, Timeout };
    struct Result { Event event; double position; };

    bool busy(qint64 at)const {
        return awaiting || (landing && at-started<1800 && (fresh<2 || at-started<850));
    }
    // A near-target heartbeat cannot distinguish keyframe landing from
    // sustained drift yet. Count consistent beats only after settling.
    // The landing estimate is evidence about this seek only. Never inflate
    // paused tolerance or a user's explicit seek threshold from GOP length.
    double landingRange()const {return qBound(2.5,landingGap+.45,12.0);}
    bool settling(qint64 at,double error)const {
        if(started<0)return false;
        return landing ? at-started<3000 && std::abs(error)<=landingRange()
                       : at-started<cacheMs && std::abs(error)<=cacheMs/1000.;
    }
    bool allowCorrection(qint64 at,int direction)const {
        return !busy(at) && (direction!=lastDirection || attempts<2 || at>=retryAt);
    }
    bool confirmedLanding(qint64 at)const{
        return landing && !awaiting && !timedOut && fresh>=2 && at-started<3000 && !busy(at);
    }
    bool delayed()const{
        return notified&&attempts>=2;
    }
    bool firstLimitNotice(){
        if(notified)return false;
        notified=true;
        return true;
    }
    void converged(){ retryAt=0;attempts=lastDirection=0;notified=false; }
    void start(qint64 at,double target,bool play,bool seek,int correction){
        if(!correction)converged();
        else if(seek){
            attempts=lastDirection==correction?qMin(attempts+1,4):1;
            retryAt=attempts<2?0:at+(30000LL<<(attempts-2));
            notified=false;
            lastDirection=correction;
        }
        lastRepeat=firstNew=-1;started=lastPoll=at;
        landingGap=0;
        timedOut=false;
        wanted=target;
        wantPlaying=play;
        awaiting=true;
        landing=seek;
        fresh=0;
        candidate=-1;
    }
    // A fast probe only narrows a refresh interval. Never treat it as an
    // authoritative transport sample or publish an unverified position.
    void edge(qint64 at,double value){
        if(at<=lastPoll||awaiting||!moving||value<0)return;
        if(value==raw){lastRepeat=at;firstNew=-1;}
        else if(firstNew<0){firstNew=at;newValue=value;}
    }
    Result observe(qint64 at,double value,bool play){
        if(candidate>=0&&at-candidate>900)candidate=-1;
        const auto pollGap=qBound(qint64(0),at-lastPoll,qint64(300));
        auto middle=lastPoll<0?at:at-pollGap/2;
        if(play&&moving&&!awaiting&&firstNew>lastPoll&&lastRepeat>lastPoll&&
           lastRepeat<firstNew&&firstNew<=at&&firstNew-lastRepeat<=70&&value==newValue&&
           std::abs(value-estimate(middle))<.4)
            middle=lastRepeat+(firstNew-lastRepeat)/2;
        lastRepeat=firstNew=-1;
        lastPoll=at;
        const bool known=changed>=0;
        const bool same=known&&value==raw&&play==moving;
        const qint64 elapsed=at-started;
        const auto expected=wanted+(wantPlaying?elapsed/1000.:0.);
        if(awaiting){
            // Transport and position are cached independently. Wait for the
            // requested state and a new landing, not merely a completed IPC call.
            const bool oldPosition=landing && (elapsed<110 ||
                (known&&std::abs(value-raw)<1.5&&std::abs(value-expected)>2.5) ||
                (same&&std::abs(value-expected)>.04));
            if(elapsed<900 && (play!=wantPlaying||oldPosition))return {Event::Hold,expected};
            awaiting=false;
            // A stale status after a command is not evidence of a gesture.
            // Establish the observed baseline; consume a late acknowledgement
            // only for this command. An explicit new command resets the guard.
            if(play!=wantPlaying){
                timedOut=true;landing=false;
                return accept(at,value,play,Event::Timeout,middle);
            }
            if(landing&&!same&&!frameSeekable)
                landingGap=qBound(0.,expected-value,11.55);
            return accept(at,value,play,Event::Sample,middle);
        }
        if(!known)return accept(at,value,play,Event::Sample,middle);
        if(play!=moving){
            const bool ack=timedOut&&elapsed<1650&&play==wantPlaying;
            timedOut=false;
            return accept(at,value,play,ack?Event::Sample:Event::Toggle,middle);
        }

        if(same)return {Event::Cached,estimate(at)};
        // The refresh occurred between the last poll and this one. Do not
        // re-anchor on duplicate reads or extrapolate a stalled file forever.
        const double delta=value-estimate(middle);
        if(std::abs(delta)>.55){
            // A seek can land on a preceding keyframe. During settling require
            // two distinct observations on the new trajectory for small drags.
            if(landing&&elapsed<3000&&std::abs(delta)<=2.5){
                if(candidate>=0&&play&&value==candidatePos)return {Event::Hold,estimate(at)};
                if(candidate<0 || std::abs(value-(candidatePos+(play?(middle-candidate)/1000.:0.)))>.4){
                    candidate=middle;candidatePos=value;
                    return {Event::Hold,estimate(at)};
                }
            }
            return accept(at,value,play,Event::Seek,middle);
        }
        candidate=-1;
        return accept(at,value,play,Event::Sample,middle);
    }
private:
    qint64 retryAt=0;
    qint64 lastRepeat=-1,firstNew=-1;
    double newValue=0;
    qint64 lastPoll=-1,started=-1,candidate=-1;
    double wanted=0,candidatePos=0,landingGap=0;
    bool timedOut=false;
    bool wantPlaying=false,awaiting=false,landing=false,notified=false;
    int fresh=0,attempts=0,lastDirection=0;
    double estimate(qint64 at)const {
        return raw+(moving?qBound(qint64(0),at-changed,qint64(cacheMs))/1000.:0.);
    }
    Result accept(qint64 at,double value,bool play,Event event,qint64 middle){
        if(event==Event::Toggle||event==Event::Seek){
            landing=timedOut=false;
            converged();
        }
        candidate=-1;
        raw=value;moving=play;changed=middle;
        fresh=qMin(2,fresh+1);
        return {event,estimate(at)};
    }
};
