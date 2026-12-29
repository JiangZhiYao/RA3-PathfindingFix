#pragma once
#include <stdint.h>

// RA3 simulation ticks. No wall-clock timers, background thread, or saved orders.
namespace pf {
struct Point { float x,y,z; };
inline float sq(float x){return x*x;}
inline float distance2(Point a,Point b){return sq(a.x-b.x)+sq(a.y-b.y);}
inline bool valid(Point p){
    return p.x>=-100000 && p.x<=100000 && p.y>=-100000 && p.y<=100000 &&
           p.z>=-100000 && p.z<=100000;
}
constexpr unsigned retryLimit=100;
struct Settings {
    unsigned stall=30, interval=18, limit=retryLimit, arrival=115, progress=12;
};
enum class Action { Native, Retry, Wait, Exhausted };
struct Episode {
    uintptr_t state, game;
    unsigned id, since, last, retries, sample;
    Point anchor, goal;
    int held=0; // Terminal result deferred while UnitAI waits for its next retry.
    unsigned heldSince=0;
    bool submitted=false;

    void clear(){*this={};}
    Action step(const Settings &c,uintptr_t key,uintptr_t match,unsigned unit,
                unsigned now,Point pos,Point dest,int result,bool finding) {
        if (!valid(pos)||!valid(dest)||distance2(pos,dest)<=sq(float(c.arrival))||
            (result!=0 && result!=-1 && result!=-2)){
            clear();return Action::Native;
        }
        if (state!=key || game!=match || id!=unit || now<sample ||
            distance2(dest,goal)>1 || sq(dest.z-goal.z)>1 ||
            distance2(pos,anchor)>=sq(float(c.progress))) {
            *this={key,match,unit,now,now,0,now,pos,dest};
        }
        sample=now;
        const bool ended=result<0;
        if (finding) return Action::Native;
        if (!ended && now-since<c.stall) return Action::Native;
        if (retries>=c.limit) return ended ? Action::Exhausted : Action::Native;
        unsigned wait=c.interval+(id%6);
        if (retries && now-last<wait) return ended ? Action::Wait : Action::Native;
        last=now;
        ++retries;

        return Action::Retry;
    }
};
}
