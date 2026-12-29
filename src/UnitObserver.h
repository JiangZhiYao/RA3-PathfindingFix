#pragma once
// Only the primary point-goal wrapper may resume a finished native move.
// The remaining observers forward the original results unchanged.
struct Snapshot {
    Detail d;
    Ptr game,obj,machine;
};
struct LastGoal {
    Ptr game,obj,machine;
    unsigned unit,tick,flags;
    Point goal;
};
// Only used for matching log events, independent of the recovery budget.
// A collision can drop a correlation but cannot associate different units.
static LastGoal history[4096];
static volatile LONG observeFault;
static bool captureUnit(Ptr state,Snapshot& s){
    __try {
        Detail& d=s.d;
        s.game=get(logic);
        if(s.game){
            d.tick=get(s.game+0x50);
            d.mode=get(s.game+0x148);
        }
        d.stateId=get(state+4);
        s.machine=get(state+0x18);
        if(!s.machine)return true;
        s.obj=get(s.machine+0x24);
        if(!s.obj)return true;
        Ptr pl=get(players);
        if(!pl || !get(pl+0x28))return true;
        d.owner=get(s.obj+0x418)==get(pl+0x28)?1u:2u;
        if(d.owner!=1)return true;
        d.unit=get(s.obj+0xdc);
        d.pos=get<Point>(s.obj+0x38);
        d.goal=d.ordered=get<Point>(s.machine+0x2c);
        Ptr rec=get(recorder);
        if(rec)d.record=get(rec+0x24);
        Ptr def=get(s.obj+4);
        if(def){
            for(unsigned bit:{14u,17u,181u,204u,10u,15u}){
                if(kind(def,bit)){d.kindId=bit;break;}
            }
        }
        Ptr ai=get(s.obj+0x374);
        if(ai){
            d.busy=get<unsigned char>(ai+0x430)!=0;
            d.hasPath=get(ai+0x150)!=0;
        }
        return true;
    }__except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
        if(!InterlockedExchange(&observeFault,1))note("UnitAI snapshot fault, observation disabled");
        return false;
    }
}
static void observe(Event ev,Snapshot& s){
    Detail& d=s.d;
    d.phase=unsigned(ev)-unsigned(Event::GoalEnter)+1;
    if(s.game)summarize(s.game,d);
    if(d.owner!=1){
        sample(d.owner?Event::Foreign:Event::Missing,d,d.phase);
        return;
    }
    LastGoal& h=history[d.unit%4096];
    const bool same=h.obj==s.obj && h.game==s.game && h.unit==d.unit && d.tick>=h.tick;
    if(ev==Event::IdleEnter){
        sample(ev,d);
        if(same && h.machine==s.machine && d.tick-h.tick<=1 && (h.flags&24)){
            d.chain=h.flags;
            d.goalTick=h.tick;
            d.goal=h.goal;
            sample((h.flags&8)?Event::IdleFail:Event::IdleDone,d);
            h={};
        }
        return;
    }
    if(!same || d.tick!=h.tick)
        h={s.game,s.obj,0,d.unit,d.tick,0,{}};
    if(ev==Event::CreateEnter || ev==Event::CreateTick){
        if(d.result==-2){h.flags|=1;sample(Event::CreateFail,d);}
        if(d.result==-1)sample(Event::CreateOK,d);
    }else if(ev==Event::PathEnter || ev==Event::PathTick){
        if(d.result==-2){h.flags|=2;sample(Event::PathFail,d);}
        if(ev==Event::PathTick && !d.hasPath && !d.busy){
            h.flags|=4;
            sample(Event::PathNoRoute,d);
        }
    }else if(ev==Event::GoalEnter || ev==Event::GoalTick){
        if(d.result==-2 || d.result==-1){
            h.machine=s.machine;
            h.goal=d.goal;
            h.flags=(h.flags&7u)|(d.result==-2?8u:16u);
            const bool distant=d.result==-1 && valid(d.pos) && valid(d.goal) &&
                distance2(d.pos,d.goal)>sq(float(cfg.arrival));
            if(distant)h.flags|=32;
            d.chain=h.flags;
            d.goalTick=h.tick;
            sample(d.result==-2?Event::GoalFail:Event::GoalDone,d);
            if(distant)sample(Event::GoalFar,d);
        }else{
            h.flags=0;
            h.machine=0;
        }
    }
    sample(ev,d);
}
#include "UnitRecovery.h"
template<Event Ev,Ptr Original>
static int probe(Ptr state){
    if constexpr(Ev==Event::GoalEnter)slots.erase(state);
    if(observeFault)return reinterpret_cast<Method>(Original)(state);
    Snapshot s={};
    const bool ok=captureUnit(state,s);
    // Clear an earlier order BEFORE native entry. It can synchronously run
    // the inner create-path callback, whose same-tick result we need to keep.
    if constexpr(Ev==Event::GoalEnter || Ev==Event::TargetEnter){
        if(ok && s.d.owner==1)history[s.d.unit%4096]={};
    }
    const int result=reinterpret_cast<Method>(Original)(state);
    if(ok){
        s.d.result=result;
        if constexpr(Ev==Event::GoalTick || Ev==Event::GoalEnter){
            Episode* e=slots.find(state);
            if(!e || !e->held)observe(Ev,s);
            else s.d.phase=2;
            return persistGoal(state,s);
        }else observe(Ev,s);
    }
    return result;
}
#define PF_OBSERVER(name,ev,addr) \
    static int __fastcall name(Ptr state,void*) { return probe<Event::ev,addr>(state); }
PF_OBSERVER(goalEnter,GoalEnter,0x7f6d00)
PF_OBSERVER(goalUpdate,GoalTick,0x7f49b0)
PF_OBSERVER(targetEnter,TargetEnter,0x7f6b40)
PF_OBSERVER(targetUpdate,TargetTick,0x820980)
PF_OBSERVER(createEnter,CreateEnter,0x801f90)
PF_OBSERVER(createUpdate,CreateTick,0x801fe0)
PF_OBSERVER(pathEnter,PathEnter,0x8136b0)
PF_OBSERVER(pathUpdate,PathTick,0x813800)
PF_OBSERVER(idleEnter,IdleEnter,0x7eee50)
#undef PF_OBSERVER
