#pragma once
// Used only on a still-current outer UnitAIMoveToGoalState. Resume the
// existing inner MoveToGoalStateMachine just as its lost-path branch does.
// No retained object references, replay of input, or writes to world position.
constexpr Ptr unitGoalVT=0xc55598, innerVT=0xc58120;
constexpr Ptr copyMoveOrder=0x609a70, switchMoveState=0x60d8c0;
constexpr unsigned startMoving=0x53;
static volatile LONG recoveryFault;
static int __fastcall goalEnter(Ptr,void*);
static int __fastcall goalUpdate(Ptr,void*);
static int __fastcall createEnter(Ptr,void*);
static int __fastcall createUpdate(Ptr,void*);
static bool moveCodeOK(){
    return get(innerVT+0x20)==switchMoveState && get(0xc51c60)==0x820db0 &&
        get(unitGoalVT+0x10)==(Ptr)goalEnter && get(unitGoalVT+0x14)==(Ptr)goalUpdate &&
        get(0xc50f58)==(Ptr)createEnter && get(0xc50f5c)==(Ptr)createUpdate &&
        !memcmp((void*)0x7f49b0,"\x8b\x49\x20\x8b\x01\x8b",6) &&
        !memcmp((void*)0x7f6d00,"\x56\x8b\xf1\x8b\x06\x8b",6) &&
        !memcmp((void*)copyMoveOrder,"\x8a\x51\x78\x84\xd2\x56",6) &&
        !memcmp((void*)switchMoveState,"\x80\x79\x78\x00\x74\x05",6) &&
        !memcmp((void*)0x609b20,"\x51\x8b\x44\x24\x08\x56\x57",7) &&
        !memcmp((void*)0x820db0,"\x83\xec\x0c\x53\x56\x57",6) &&
        !memcmp((void*)0x801f90,"\x53\x56\x8b\xf1\x8b\x46",6) && intact();
}
// Reason numbers are logged in value. Validate the complete owner chain
// again AFTER the native method, including replacement, exit and order changes.
static unsigned checkMove(Ptr state,const Snapshot& s,Ptr& child,bool& finding){
    const Detail& d=s.d;
    if(!s.game || get(logic)!=s.game || d.mode!=2 || get(s.game+0x148)!=2)return 1;
    Ptr rec=get(recorder),pl=get(players);
    if(!rec || (get(rec+0x24)!=0 && get(rec+0x24)!=2))return 2;
    if(!pl || !get(pl+0x28) || !s.obj || get(s.obj+0x418)!=get(pl+0x28) ||
       get(s.obj+0xdc)!=d.unit)return 3;
    Ptr m=s.machine;
    if(!m || get(m+4)!=state || get(m+0x24)!=s.obj || get(state)!=unitGoalVT ||
       get(state+4)!=1 || get(state+0x18)!=m)return 4;
    if(get(m+0x6c)!=1 || get(m+0x28) || get<unsigned char>(m+0x78))return 5;
    if(get(s.obj+0x84)&0x180000)return 6;
    Ptr def=get(s.obj+4);
    if(!def || kind(def,4)||kind(def,9)||kind(def,14)||kind(def,17)||kind(def,26)||
       !(kind(def,181)||kind(def,204)||kind(def,10)||kind(def,15)))return 7;
    Ptr ai=get(s.obj+0x374);
    if(!ai || get(ai+8)!=s.obj || get(ai+0x3c)!=m || !get(ai+0x210) || !get(ai+0x21c))return 8;
    if(get(m+0x88))return 5;
    Point current=get<Point>(m+0x2c);
    if(!valid(current) || distance2(current,d.goal)!=0 || current.z!=d.goal.z)return 9;
    child=get(state+0x20);
    if(!child || get(child)!=innerVT || get(child+0x24)!=s.obj ||
       get(child+0x6c)!=1 || get(child+0x28) || get<unsigned char>(child+0x78))return 10;
    // A terminal child dispatch clears its current state. Never interrupt a
    // path that has already been replaced or resumed inside the native call.
    if(get(child+4))return 11;
    if(!moveCodeOK())return 12;
    finding=get<unsigned char>(ai+0x430)!=0;
    return 0;
}
static unsigned safelyCheckMove(Ptr state,const Snapshot& s,Ptr& child,bool& finding){
    __try {return checkMove(state,s,child,finding);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
        InterlockedExchange(&recoveryFault,1);
        note("UnitAI recovery read fault, recovery disabled",s.d);
        return 13;
    }
}
static int persistGoal(Ptr state,Snapshot& s){
    Detail& d=s.d;
    const int native=d.result;
    if(recoveryFault || fault || d.owner!=1 || d.stateId!=1 ||
       (d.kindId!=181 && d.kindId!=204 && d.kindId!=10 && d.kindId!=15)){
        slots.erase(state);
        return native;
    }
    Episode* e=slots.find(state);
    if(e && (e->game!=s.game || e->id!=d.unit || e->sample>d.tick)){
        slots.erase(state);
        e=nullptr;
    }
    if(e && (!valid(d.goal) || distance2(d.goal,e->goal)!=0 || d.goal.z!=e->goal.z)){
        slots.erase(state);
        return native;
    }
    if(!valid(d.pos) || !valid(d.goal) || distance2(d.pos,d.goal)<=sq(float(cfg.arrival))){
        if(e){
            d.tries=e->retries;
            if(valid(d.pos) && valid(d.goal))sample(Event::ResumeNear,d);
            slots.erase(state);
        }
        return native;
    }
    if(e){
        e->sample=d.tick;
        d.tries=e->retries;
        d.moved2=distance2(d.pos,e->anchor);
        if(d.moved2>=sq(float(cfg.progress)) && e->retries && !e->held){
            sample(Event::ResumeProgress,d);
            e->anchor=d.pos;
            e->retries=0;
        }
    }
    if(native!=-1 && native!=-2){
        if(e)e->held=0;
        return native;
    }
    Ptr child=0;
    bool finding=false;
    const unsigned why=safelyCheckMove(state,s,child,finding);
    if(why){
        sample(Event::ResumeSkip,d,why);
        slots.erase(state);
        return native;
    }
    if(!e){
        bool collision;
        e=slots.acquire(state,s.game,d.tick,collision);
        if(!e){sample(Event::Full,d);return native;}
        if(collision)sample(Event::Collision,d);
        *e={state,s.game,d.unit,d.tick,d.tick,0,d.tick,d.pos,d.goal};
    }
    if(!e->held){e->held=native;e->heldSince=d.tick;}
    // While the child is empty the native dispatcher returns -2. Keep the
    // first result so cooldown ticks don't turn a completion into a failure.
    const int terminal=e->held;
    d.result=terminal;
    d.tries=e->retries;
    if(e->retries>=cfg.limit){
        sample(Event::ResumeCap,d);
        slots.erase(state);
        return terminal;
    }
    if(finding){
        if(d.tick-e->heldSince>=90){
            sample(Event::ResumeTimeout,d);
            slots.erase(state);
            return terminal;
        }
        sample(Event::ResumeBusy,d);
        return 0;
    }
    if(e->submitted && d.tick-e->last<cfg.interval+(d.unit%6)){
        sample(Event::ResumeHold,d);
        return 0;
    }
    e->submitted=true;
    e->last=d.tick;
    e->held=0;
    d.tries=++e->retries;
    // Use the engine's own copy including angle/formation data. The child
    // goal may have been projected to a local waypoint, so use the parent.
    using Copy=void(__thiscall*)(Ptr,Ptr);
    using Change=int(__thiscall*)(Ptr,unsigned);
    reinterpret_cast<Copy>(copyMoveOrder)(child,s.machine);
    const int status=reinterpret_cast<Change>(switchMoveState)(child,startMoving);
    sample(terminal==-1?Event::ResumeFar:Event::ResumeFail,d,(unsigned)status);
    if(status>=0)return status;
    // A synchronous failure must not recursively dispatch more attempts.
    // Only keep an episode still owned by this exact order after reentry.
    e=slots.find(state);
    if(!e || e->id!=d.unit || e->game!=s.game || e->last!=d.tick || e->retries!=d.tries)
        return status;
    sample(Event::ResumeRejected,d,(unsigned)status);
    if(e->retries>=cfg.limit || (status!=-1 && status!=-2)){
        if(e->retries>=cfg.limit)sample(Event::ResumeCap,d);
        slots.erase(state);
        return status;
    }
    e->held=status;
    e->heldSince=d.tick;
    return 0;
}
