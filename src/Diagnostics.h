#pragma once
// Included by Plugin.cpp inside its private namespace.
enum class Event {
    Enter, Update, EnterResult, Positive, NoGame, Mode, StateType, StateId,
    Recorder, Playback, NoPlayer, NoMachine, Changed, MachineMode, Target, Override,
    Turning, Inactive, NoObject, OtherOwner, Locked, NoDef, Excluded, OtherKind,
    AiMissing, AiObject, AiMachine, NoMovement, NoLocomotor, InvalidOrder, GoalMismatch,
    Tracking, Collision, Full, Near, Invalid, OtherResult, PendingEnd, Waiting,
    Failed, Far, Stalled, Rejected, Limit, Progress, Interrupted, PendingStall,
    GoalEnter, GoalTick, TargetEnter, TargetTick, CreateEnter, CreateTick,
    PathEnter, PathTick, IdleEnter, Foreign, Missing, CreateFail, CreateOK,
    PathFail, PathNoRoute, GoalFail, GoalDone, GoalFar, IdleFail, IdleDone,
    ResumeFar, ResumeFail, ResumeHold, ResumeBusy, ResumeCap, ResumeRejected,
    ResumeProgress, ResumeNear, ResumeSkip, ResumeTimeout, Count
};
static const char* const labels[]={
    "move enter","move update","enter native result","positive update",
    "skip:no_game","skip:game_mode","skip:state_type","skip:state_id",
    "skip:no_recorder","skip:recorder_mode","skip:no_local_player","skip:no_machine",
    "skip:state_changed","skip:machine_mode","skip:object_target","skip:override",
    "skip:turning","skip:inactive","skip:no_object","skip:other_owner","skip:locked",
    "skip:no_definition","skip:excluded_kind","skip:unknown_kind","skip:no_ai",
    "skip:ai_object","skip:ai_machine","skip:no_movement","skip:no_locomotor",
    "skip:invalid_order","skip:goal_mismatch","tracking local skirmish moves",
    "slot collision resolved","slot pool full","near goal native exit","invalid coordinates",
    "other native result","pending path native exit","retry waiting",
    "failed path retry","far endpoint retry","stalled retry","route rejected",
    "retry limit, native exit","progress reset","tracking interrupted","stalled while path pending",
    "UnitAI goal enter","UnitAI goal update","UnitAI target enter","UnitAI target update",
    "UnitAI create enter","UnitAI create update","UnitAI path enter","UnitAI path update",
    "UnitAI idle enter","UnitAI nonlocal callback","UnitAI unknown owner",
    "UnitAI create failed","UnitAI create succeeded","UnitAI path failed","UnitAI path missing",
    "UnitAI goal failed","UnitAI goal completed","UnitAI completed far",
    "UnitAI idle after failure","UnitAI idle after completion",
    "UnitAI retry far","UnitAI retry failed goal","UnitAI retry cooldown","UnitAI retry pending",
    "UnitAI retry limit","UnitAI restart ended","UnitAI progress after retry",
    "UnitAI near after retry","UnitAI recovery skipped","UnitAI pending timeout"
};
constexpr unsigned eventCount=unsigned(Event::Count);
static_assert(sizeof(labels)/sizeof(labels[0])==eventCount,"event labels");
struct Detail {
    unsigned tick,unit;
    int result;
    unsigned tries,value,mode,stateId,record,kindId,busy,priorUnit;
    Point pos,goal,ordered;
    float moved2;
    unsigned owner,hasPath,phase,chain,goalTick;
};
struct Stat { unsigned total, start, samples; };
static Stat counts[eventCount];
static unsigned lines,summaryTick;
static bool haveTick;
static Ptr lastGame;

// Keep all formatting and disk access out of the hot path. No file handle kept
// across calls. Reserve capacity for summaries and failures late in a session.
__declspec(noinline) static void note(const char* what,const Detail& d={},bool summary=false) {
    if(lines>=6000 && !fault)return;
    HANDLE f=CreateFileW(logName,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return;
    SYSTEMTIME t; GetLocalTime(&t);
    char msg[3072];
    int n=sprintf_s(msg,"%04u-%02u-%02u %02u:%02u:%02u  %s  tick=%u",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,what,d.tick);
    if(summary){
        for(unsigned i=0;i<eventCount;++i)
            if(counts[i].total && n>0 && n<2800)
                n+=sprintf_s(msg+n,sizeof(msg)-n," | %s=%u",labels[i],counts[i].total);
    }else if(n>0){
        n+=sprintf_s(msg+n,sizeof(msg)-n,
            " unit=%u result=%d tries=%u value=%u mode=%u state=%u rec=%u kind=%u busy=%u"
            " priorUnit=%u pos=(%.1f,%.1f,%.1f) goal=(%.1f,%.1f,%.1f) ordered=(%.1f,%.1f,%.1f) moved2=%.1f MaxRetries=%u",
            d.unit,d.result,d.tries,d.value,d.mode,d.stateId,d.record,d.kindId,d.busy,
            d.priorUnit,d.pos.x,d.pos.y,d.pos.z,d.goal.x,d.goal.y,d.goal.z,d.ordered.x,d.ordered.y,d.ordered.z,d.moved2,cfg.limit);
        if(what==labels[unsigned(Event::Interrupted)] && d.value<eventCount && n>0)
            n+=sprintf_s(msg+n,sizeof(msg)-n," reason=%s",labels[d.value]);
        if(d.phase && n>0)
            n+=sprintf_s(msg+n,sizeof(msg)-n," owner=%u hasPath=%u phase=%u chain=%u goalTick=%u",
                d.owner,d.hasPath,d.phase,d.chain,d.goalTick);
    }
    DWORD written=0;
    if(n>0 && n<3070){
        msg[n++]='\r';msg[n++]='\n';
        if(WriteFile(f,msg,(DWORD)n,&written,nullptr) && written==(DWORD)n)++lines;
    }
    CloseHandle(f);
}
static void sample(Event ev,const Detail& d,unsigned value=0){
    Stat& stat=counts[unsigned(ev)];
    ++stat.total;
    if(lines>=5400)return;
    const bool retry=ev==Event::Failed || ev==Event::Far || ev==Event::Stalled ||
        ev==Event::CreateFail || ev==Event::GoalFail || ev==Event::IdleFail || ev==Event::GoalFar ||
        ev==Event::ResumeFar || ev==Event::ResumeFail || ev==Event::ResumeSkip;
    if(stat.total==1 || d.tick<stat.start || d.tick-stat.start>=(retry?150u:450u)){
        stat.start=d.tick;
        stat.samples=0;
    }
    if(stat.samples>=(retry?6u:2u))return;
    ++stat.samples;
    Detail out=d;
    out.value=value;
    note(labels[unsigned(ev)],out);
}
static void summarize(Ptr game,const Detail& d){
    if(!haveTick || lastGame!=game || d.tick<summaryTick){
        lastGame=game;
        haveTick=true;
        summaryTick=d.tick;
        note("simulation observed",d);
    }else if(d.tick-summaryTick>=450){
        summaryTick=d.tick;
        note("summary cumulative",d,true);
    }
}
