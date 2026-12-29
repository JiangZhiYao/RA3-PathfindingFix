#include "../src/Plugin.cpp"
#include <cassert>
static unsigned char reserved[0x940000];
static void testLog(){
    assert(GetTempFileNameW(L"work",L"pft",0,logName));
    Detail d={};
    d.unit=731;d.result=-2;d.tick=10;d.goal={123,456,0};
    summarize(1,d);
    for(unsigned j=0;j<1000;++j)sample(Event::GoalMismatch,d);
    assert(lines==3);
    d.tick+=450;
    summarize(1,d);
    sample(Event::GoalMismatch,d);
    assert(lines==5);
    d.priorUnit=730;
    sample(Event::Interrupted,d,unsigned(Event::Changed));
    FILE* f=nullptr;
    assert(!_wfopen_s(&f,logName,L"rb"));
    char contents[4096]={};
    assert(fread(contents,1,sizeof(contents)-1,f)>0);
    fclose(f);
    assert(strstr(contents,"skip:goal_mismatch  tick=10 unit=731 result=-2"));
    assert(strstr(contents,"goal=(123.0,456.0,0.0)") && strstr(contents,"MaxRetries=100"));
    assert(strstr(contents,"summary cumulative  tick=460 | skip:goal_mismatch=1000"));
    assert(strstr(contents,"priorUnit=730") && strstr(contents,"reason=skip:state_changed"));
    assert(DeleteFileW(logName));
    puts("Diagnostic file append, event fields, per-reason throttling and summary passed.");
}
int wmain(int argc,wchar_t** argv){
    assert(GetFullPathNameW(L"dist\\PathfindingFix.ini",MAX_PATH,iniName,nullptr));
    assert(option(L"MaxRetries",0,1,retryLimit)==100);
    assert(option(L"RetryTicks",0,10,90)==18);
    puts("INI read verified: 100 retries, 18 tick minimum interval");
    testLog();
    assert((Ptr)reserved<0x7a0000 && (Ptr)(reserved+sizeof(reserved))>=0xc60000);
    assert(!sameBuild(L"dist\\PathfindingFix.asi"));
    HMODULE plugin=LoadLibraryW(L"dist\\PathfindingFix.asi");
    assert(plugin && GetProcAddress(plugin,"InitializeASI"));
    assert(FreeLibrary(plugin));
    puts("x86 plugin load and InitializeASI export verified.");
    if(argc==1){
        puts("Game-dependent binding checks skipped (optional path not supplied).");
        return 0;
    }
    const wchar_t* path=argv[1];
    if(!sameBuild(path)){
        fputs("Expected a matching RA3 1.12 game file.\n",stderr);
        return 1;
    }
    FILE* f=nullptr;
    assert(_wfopen_s(&f,path,L"rb")==0);
    const Ptr regions[]={0x600000,0x7a0000,0x7e0000,0x7f0000,0x800000,0x810000,0x820000,0xc50000};
    for(Ptr a:regions){
        void* image=(void*)a;
        assert(!fseek(f,a-0x400000,SEEK_SET));
        assert(fread(image,1,65536,f)==65536);
        DWORD old;
        assert(VirtualProtect(image,65536,PAGE_READONLY,&old));
    }
    fclose(f);
    assert(get(enterSlot)==enter && get(updateSlot)==update && intact());
    assert(!liveMask());
    installedMask=install();
    assert(installedMask==allBindings && liveMask()==allBindings && moveCodeOK());
    assert(get(enterSlot)==(Ptr)onEnter && get(updateSlot)==(Ptr)onUpdate);
    assert(!install());
    MEMORY_BASIC_INFORMATION mbi{};
    assert(VirtualQuery((void*)enterSlot,&mbi,sizeof(mbi)) && mbi.Protect==PAGE_READONLY);
    assert(GetTempFileNameW(L"work",L"pfa",0,logName));
    audit(0);
    for(unsigned i=0;i<bindingCount;++i){
        const Binding& b=bindings[i];
        auto slot=(Ptr*)(b.table+0x10);
        DWORD old,tmp;
        assert(VirtualProtect(slot,8,PAGE_READWRITE,&old) && old==PAGE_READONLY);
        *slot=b.first;
        assert(liveMask()==(allBindings^(1u<<i)));
        if(i==1)audit(30);
        *slot=1;
        assert(!attach(b) && *slot==1);
        *slot=(Ptr)b.before;
        assert(VirtualProtect(slot,8,old,&tmp));
    }
    assert(liveMask()==allBindings);
    assert(!_wfopen_s(&f,logName,L"rb"));
    char contents[1024]={};
    assert(fread(contents,1,sizeof(contents)-1,f)>0);
    fclose(f);
    assert(strstr(contents,"installed=3F live=3F changed=00 readable=1 legacy=1 goal=1 target=1 create=1 path=1 idle=1"));
    assert(strstr(contents,"elapsed=30 installed=3F live=3D changed=02 readable=1 legacy=1 goal=0"));
    assert(DeleteFileW(logName));
    puts("Six binding groups, conflict protection and independent overwrite log passed.");

    puts("Local game SHA-256, clean slot checks, installation in non-executable test copy, protection restore and double-install guard passed");
    {
        assert(GetTempFileNameW(L"work",L"pft",0,logName));
        startAudit();
        Sleep(6200);
        assert(!_wfopen_s(&f,logName,L"rb"));
        char timed[1024]={};
        assert(fread(timed,1,sizeof(timed)-1,f)>0);
        fclose(f);
        assert(strstr(timed,"elapsed=0 installed=3F live=3F"));
        assert(strstr(timed,"elapsed=5 installed=3F live=3F") ||
               strstr(timed,"elapsed=6 installed=3F live=3F"));
        assert(DeleteFileW(logName));
        puts("Independent timed audit ran with no game or movement callback.");
    }
}
