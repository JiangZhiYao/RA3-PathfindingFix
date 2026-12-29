#pragma once
// Slots are checked against the exact retail build. Do not replace another mod's
// entries, and never re-install automatically if a later change is detected.
using Callback=int(__fastcall*)(Ptr,void*);
struct Binding {
    Ptr table,first,second;
    Callback before,step;
    const char* signature;
    const char* stepSignature;
};
static const Binding bindings[]={
    {vt,enter,update,onEnter,onUpdate,"\x51\x56\x8b\xf1\x8b\x4e","\x83\xec\x20\x53\x56\x8b"},
    {0xc55598,0x7f6d00,0x7f49b0,goalEnter,goalUpdate,"\x56\x8b\xf1\x8b\x06\x8b","\x8b\x49\x20\x8b\x01\x8b"},
    {0xc57ee8,0x7f6b40,0x820980,targetEnter,targetUpdate,"\x83\xec\x0c\x55\x56\x8b","\x83\xec\x0c\x56\x8b\xf1"},
    {0xc50f48,0x801f90,0x801fe0,createEnter,createUpdate,"\x53\x56\x8b\xf1\x8b\x46","\xe9\xfb\x31\xff\xff\xcc"},
    {0xc55360,0x8136b0,0x813800,pathEnter,pathUpdate,"\x51\x53\x8b\xd9\x8b\x0d","\x51\x55\x8b\xe9\x8b\x45"},
    {0xc51818,0x7eee50,0,idleEnter,nullptr,"\x8b\x41\x18\x8b\x48\x24",nullptr}
};
constexpr unsigned bindingCount=sizeof(bindings)/sizeof(bindings[0]);
constexpr unsigned allBindings=(1u<<bindingCount)-1;
static bool originalCode(const Binding& b){
    return !memcmp((void*)b.first,b.signature,6) &&
        (!b.step || !memcmp((void*)b.second,b.stepSignature,6));
}
static bool attach(const Binding& b){
    Ptr addr=b.table+0x10;
    if(get(addr)!=b.first || (b.step && get(addr+4)!=b.second) || !originalCode(b))return false;
    const DWORD size=b.step?8:4;
    DWORD old=0;
    if(!VirtualProtect((void*)addr,size,PAGE_READWRITE,&old))return false;
    bool ok;
    if(b.step){
        const LONG64 expected=((LONG64)b.second<<32)|b.first;
        const LONG64 replace=(LONG64)(((uint64_t)(Ptr)b.step<<32)|(Ptr)b.before);
        ok=InterlockedCompareExchange64((volatile LONG64*)addr,replace,expected)==expected;
    }else{
        ok=InterlockedCompareExchange((volatile LONG*)addr,(LONG)(Ptr)b.before,(LONG)b.first)==(LONG)b.first;
    }
    DWORD tmp;
    if(!VirtualProtect((void*)addr,size,old,&tmp))note("slot protection restore failed");
    return ok;
}
static unsigned install(){
    unsigned mask=0;
    for(unsigned i=0;i<bindingCount;++i)
        if((i!=0 || intact()) && attach(bindings[i]))mask|=1u<<i;
    return mask;
}
static unsigned installedMask;
static unsigned liveMask(){
    unsigned mask=0;
    for(unsigned i=0;i<bindingCount;++i){
        const Binding& b=bindings[i];
        auto entry=(volatile const Ptr*)(b.table+0x10);
        if(entry[0]==(Ptr)b.before && (!b.step || entry[1]==(Ptr)b.step) &&
            originalCode(b) && (i!=0 || intact()))mask|=1u<<i;
    }
    return mask;
}
// This audit has its own output and no access to unit pointers, counters or
// simulation timers. It works even when neither movement callback ever fires.
static void audit(unsigned seconds){
    unsigned mask=0;
    bool readable=true;
    __try { mask=liveMask(); }
    __except(EXCEPTION_EXECUTE_HANDLER){readable=false;}
    SYSTEMTIME t; GetLocalTime(&t);
    char msg[384];
    int n=sprintf_s(msg,"%04u-%02u-%02u %02u:%02u:%02u  v1.4 audit pid=%lu elapsed=%u installed=%02X live=%02X changed=%02X readable=%u legacy=%u goal=%u target=%u create=%u path=%u idle=%u\r\n",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,GetCurrentProcessId(),seconds,
        installedMask,mask,installedMask^mask,unsigned(readable),mask&1,(mask>>1)&1,(mask>>2)&1,
        (mask>>3)&1,(mask>>4)&1,(mask>>5)&1);
    HANDLE f=CreateFileW(logName,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){
        DWORD written;
        if(n>0)WriteFile(f,msg,(DWORD)n,&written,nullptr);
        CloseHandle(f);
    }
}
static DWORD WINAPI periodicAudit(void* module){
    const ULONGLONG start=GetTickCount64();
    for(unsigned i=0;i<123;++i){
        Sleep(i==0?5000:i==1?25000:i==2?30000:60000);
        audit((unsigned)((GetTickCount64()-start)/1000));
    }
    FreeLibraryAndExitThread((HMODULE)module,0);
}
static void startAudit(){
    audit(0);
    HMODULE self=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)&periodicAudit,&self)){
        HANDLE h=CreateThread(nullptr,0,periodicAudit,self,0,nullptr);
        if(h){CloseHandle(h);return;}
        FreeLibrary(self);
    }
    note("periodic audit unavailable");
}
