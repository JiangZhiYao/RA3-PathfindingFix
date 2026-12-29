#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <wchar.h>
#include <initializer_list>
#include "Episodes.h"
#pragma comment(lib,"bcrypt.lib")
#pragma comment(linker, "/EXPORT:InitializeASI=_InitializeASI")
static_assert(sizeof(void*)==4, "Only RA3 retail 1.12 x86");
namespace {
using namespace pf;
using Ptr=uintptr_t;
using Method=int(__thiscall*)(Ptr);
using Route=unsigned char(__thiscall*)(Ptr);
constexpr Ptr enter=0x817ec0, update=0x8089f0, route=0x7f0460, vt=0xc55a10;
constexpr Ptr logic=0xcd8ce4, players=0xce8c9c, recorder=0xce2fd0;
constexpr Ptr enterSlot=vt+0x10, updateSlot=vt+0x14;
template<class T=Ptr> inline T get(Ptr p){return *reinterpret_cast<const T*>(p);}
static Settings cfg;
static Episodes<> slots;
static wchar_t logName[MAX_PATH],iniName[MAX_PATH];
static volatile LONG initialized, fault;
#include "Diagnostics.h"
static bool sameBuild(const wchar_t* name) {
    static const unsigned char digest[]={
        0xbb,0xb2,0x06,0x86,0x22,0x26,0x78,0x20,0x9d,0xd1,0x6f,0x11,0xfb,0xd8,0xf2,0x02,
        0x50,0x72,0xfe,0x3f,0x2d,0x85,0x1e,0xec,0xef,0xd8,0x36,0x39,0xc5,0xae,0xc0,0xfd};
    HANDLE f=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    HANDLE map=GetFileSize(f,nullptr)==9306112?CreateFileMappingW(f,nullptr,PAGE_READONLY,0,0,nullptr):nullptr;
    CloseHandle(f);
    if(!map)return false;
    auto data=(PUCHAR)MapViewOfFile(map,FILE_MAP_READ,0,0,0);
    UCHAR hash[32]={};
    bool ok=data && BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,data,9306112,hash,sizeof(hash))==0 &&
        memcmp(digest,hash,sizeof(hash))==0;
    if(data)UnmapViewOfFile(data);
    CloseHandle(map);
    return ok;
}
static bool kind(Ptr def,unsigned index) {
    return (get<unsigned>(def+0xc0+4*(index/32)) & (1u<<(index%32)))!=0;
}
static bool intact() {
    return get(vt+0x50)==route &&
        !memcmp((void*)route,"\x53\x56\x8b\xf1\x8b\x46\x18\x80\x78\x44",10) &&
        !memcmp((void*)0x7a9580,"\x83\xb9\x10\x02\x00\x00\x00\x74\x5d",9) &&
        !memcmp((void*)update,"\x83\xec\x20\x53\x56\x8b\xf1\x8b\x4e\x18",10) &&
        !memcmp((void*)enter,"\x51\x56\x8b\xf1\x8b\x4e\x18\xc6\x46\x4c",10) &&
        !memcmp((void*)0x8084b0,"\x83\xec\x2c\x55\x56\x8b\xf1\x80\x7e\x4f",10) &&
        !memcmp((void*)0x7f8ff0,"\x83\xec\x18\x53\x55\x56\x8b\xf1",8);
}
// Preserve v1.1's filter order. Stop reading the object graph at the first
// failed check. Missing fields in the diagnostic sample remain zero.
static Event inspect(Ptr state,Ptr game,Ptr& ai,Detail& d) {
    if(!game)return Event::NoGame;
    d.tick=get(game+0x50);
    d.mode=get(game+0x148);
    if(d.mode!=2)return Event::Mode;
    if(get(state)!=vt)return Event::StateType;
    d.stateId=get(state+4);
    if(d.stateId!=1)return Event::StateId;
    Ptr rec=get(recorder), pl=get(players);
    if(!rec)return Event::Recorder;
    d.record=get(rec+0x24);
    if(d.record==1 || d.record>2)return Event::Playback;
    if(!pl || !get(pl+0x28))return Event::NoPlayer;
    Ptr machine=get(state+0x18);
    if(!machine)return Event::NoMachine;
    if(get(machine+4)!=state)return Event::Changed;
    d.value=get(machine+0x6c);
    if(d.value!=1)return Event::MachineMode;
    d.value=0;
    if(get(machine+0x28))return Event::Target;
    if(get(machine+0x88))return Event::Override;
    if(get<unsigned char>(state+0x4f))return Event::Turning;
    if(!get<unsigned char>(state+0x4c))return Event::Inactive;
    Ptr obj=get(machine+0x24);
    if(!obj)return Event::NoObject;
    if(get(obj+0x418)!=get(pl+0x28))return Event::OtherOwner;
    d.unit=get(obj+0xdc);
    if(get(obj+0x84)&0x180000)return Event::Locked;
    Ptr def=get(obj+4);
    if(!def)return Event::NoDef;
    for(unsigned index:{4u,9u,14u,17u,26u}){
        if(kind(def,index)){d.kindId=index;return Event::Excluded;}
    }
    for(unsigned index:{181u,204u,10u,15u}){
        if(kind(def,index)){d.kindId=index;break;}
    }
    if(!d.kindId)return Event::OtherKind;
    ai=get(obj+0x374);
    if(!ai)return Event::AiMissing;
    if(get(ai+8)!=obj)return Event::AiObject;
    if(get(ai+0x3c)!=machine)return Event::AiMachine;
    if(!get(ai+0x210))return Event::NoMovement;
    if(!get(ai+0x21c))return Event::NoLocomotor;
    d.pos=get<Point>(obj+0x38);
    d.goal=get<Point>(state+0x20);
    d.ordered=get<Point>(machine+0x2c);
    if(!valid(d.ordered))return Event::InvalidOrder;
    if(!(distance2(d.goal,d.ordered)<=1.0f))return Event::GoalMismatch;
    d.busy=get<unsigned char>(ai+0x430)!=0;
    return Event::Tracking;
}
// No object pointer is dereferenced on a later frame from a saved order.
static int decide(Ptr state,int result) {
    Ptr game=get(logic),ai=0;
    Detail d={};
    d.result=result;
    Event check=inspect(state,game,ai,d);
    if(game)summarize(game,d);
    if(check!=Event::Tracking){
        d.tries=slots.erase(state,&d.priorUnit);
        sample(check,d,d.value);
        if(d.tries)sample(Event::Interrupted,d,unsigned(check));
        return result;
    }
    sample(Event::Tracking,d);
    bool collision;
    Episode* e=slots.acquire(state,game,d.tick,collision);
    if(!e){sample(Event::Full,d);return result;}
    if(collision)sample(Event::Collision,d);
    unsigned prev=e->retries;
    if(e->state)d.moved2=distance2(d.pos,e->anchor);
    Action a=e->step(cfg,state,game,d.unit,d.tick,d.pos,d.goal,result,d.busy!=0);
    if(!e->state){
        slots.erase(state);
        d.tries=prev;
        if(!valid(d.pos)||!valid(d.goal))sample(Event::Invalid,d);
        else if(result!=0)sample(distance2(d.pos,d.goal)<=sq(float(cfg.arrival))?Event::Near:Event::OtherResult,d);
        return result;
    }
    d.tries=e->retries;
    if(prev && e->since==d.tick && d.moved2>=sq(float(cfg.progress)))sample(Event::Progress,d,prev);
    if(a==Action::Wait){sample(Event::Waiting,d);return 0;}
    if(a==Action::Exhausted)sample(Event::Limit,d);
    if(a!=Action::Retry){
        if(d.busy && result<0)sample(Event::PendingEnd,d);
        else if(d.busy && d.tick-e->since>=cfg.stall)sample(Event::PendingStall,d,d.tick-e->since);
        return result;
    }
    if(!intact()){InterlockedExchange(&fault,1);note("movement code changed, disabled",d);return result;}
    // Keep the native route request. Never reset the command queue or teleport.
    const bool accepted=reinterpret_cast<Route>(route)(state)!=0;
    sample(result==-2?Event::Failed:result==-1?Event::Far:Event::Stalled,d,accepted?1u:0u);
    if(!accepted)sample(Event::Rejected,d);
    return accepted?0:result;
}
static int __fastcall onEnter(Ptr state,void*) {
    Detail d={};
    d.tries=slots.erase(state,&d.priorUnit);
    if(!fault)sample(Event::Enter,d);
    const int result=reinterpret_cast<Method>(enter)(state);
    if(!fault && result!=0){d.result=result;sample(Event::EnterResult,d);}
    return result;
}
static int __fastcall onUpdate(Ptr state,void*) {
    const int result=reinterpret_cast<Method>(update)(state);
    if(fault)return result;
    __try {
        Detail d={};
        d.result=result;
        sample(Event::Update,d);
        if(result>0){sample(Event::Positive,d);return result;}
        return decide(state,result);
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
        InterlockedExchange(&fault,1);
        note("state read failed, disabled for this session");
        return result;
    }
}
static unsigned option(const wchar_t* key,unsigned def,unsigned lo,unsigned hi) {
    UINT v=GetPrivateProfileIntW(L"Recovery",key,def,iniName);
    return v>=lo && v<=hi?v:def;
}
#include "UnitObserver.h"
#include "Bindings.h"
}
extern "C" void __cdecl InitializeASI() {
    if(InterlockedExchange(&initialized,1))return;
    wchar_t exe[MAX_PATH]={};
    DWORD n=GetModuleFileNameW(nullptr,exe,MAX_PATH);
    if(!n || n>=MAX_PATH-28)return;
    wchar_t* base=wcsrchr(exe,L'\\');
    if(!base || _wcsicmp(base+1,L"ra3_1.12.game"))return;
    wcsncpy_s(logName,exe,base+1-exe);
    wcscpy_s(iniName,logName);
    wcscat_s(logName,L"PathfindingFix.log");
    wcscat_s(iniName,L"PathfindingFix.ini");
    if(GetPrivateProfileIntW(L"Recovery",L"Enabled",0,iniName)!=1){note("disabled");return;}
    if((Ptr)GetModuleHandleW(nullptr)!=0x400000 || !sameBuild(exe)){note("build mismatch, inactive");return;}
    cfg.stall=option(L"StallTicks",30,15,150);
    cfg.interval=option(L"RetryTicks",18,10,90);
    cfg.limit=option(L"MaxRetries",retryLimit,1,retryLimit);
    cfg.arrival=option(L"ArrivalRadius",115,75,300);
    cfg.progress=option(L"ProgressDistance",12,5,50);
    installedMask=install();
    note(installedMask==allBindings?"v1.4 ready - UnitAI point move recovery":
        installedMask?"v1.4 partial - check audit":"v1.4 inactive - different movement code");
    startAudit();
}
