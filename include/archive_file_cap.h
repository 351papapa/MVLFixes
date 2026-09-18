#include "GameLogPath.h"
#pragma once
#include "plugin.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace archivecap {
bool complete=false;
int lastReport=-1;
void* earlyPatchedModule=nullptr;
void* notificationCookie=nullptr;
void (*onMvlMapped)(unsigned char*)=nullptr;
void Report(int status,const char* stage,const char* message,void* base) {
    if(status==lastReport)return;
    lastReport=status;
    const wchar_t* path = GameLogPathW(L"MVLFixes_Archive.log");
    FILE* file=nullptr;
    if(!PluginLogWFopenS(&file,path,L"w")&&file){
        fprintf(file,"MVLFixes archive cap\nstage=%s\nmodule=%p\n%s\n",stage,base,message);
        fclose(file);
    }
}
void Install(const char* stage) {
    if(complete){
        if(earlyPatchedModule){Report(6,"DLL load notification","PASS: archive cap disabled before MVL DLL initialization",earlyPatchedModule);earlyPatchedModule=nullptr;}
        return;
    }
    auto module=reinterpret_cast<unsigned char*>(GetModuleHandleW(L"vehmod_retail.dll"));
    if(!module){Report(0,stage,"Waiting for vehmod_retail.dll",nullptr);return;}
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>0x1000)return;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(module+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||nt->OptionalHeader.SizeOfImage<0x80C19){
        Report(1,stage,"Unsupported MVL image; no patch applied",module);return;
    }
    // cmp ecx, 0x00C00000; jbe +0x23 (accept file).
    // The extractor allocates size+1 separately; this is a policy check,
    // not the size of a fixed buffer. Never enlarge an allocation constant.
    const unsigned char comparison[]={0x81,0xF9,0x00,0x00,0xC0,0x00};
    auto branch=module+0x80BF4;
    if(memcmp(branch-6,comparison,sizeof(comparison))||branch[1]!=0x23||
       (branch[0]!=0x76&&branch[0]!=0xEB)){
        Report(2,stage,"Unsupported archive check bytes; no patch applied",module);return;
    }
    if(branch[0]==0xEB){complete=true;Report(3,stage,"Archive file cap already disabled in memory",module);return;}
    DWORD old;
    if(!VirtualProtect(branch,1,PAGE_EXECUTE_READWRITE,&old)){
        Report(4,stage,"VirtualProtect failed; archive check unchanged",module);return;
    }
    *branch=0xEB;
    FlushInstructionCache(GetCurrentProcess(),branch,1);
    DWORD ignored;VirtualProtect(branch,1,old,&ignored);
    complete=true;
    Report(5,stage,"PASS: RVA 0x80BF4 changed 76 -> EB in process memory only",module);
}

// Called under the loader lock. Do only bounded memory checks and protection
// changes here; defer CRT logging to a normal plugin initialization event.
struct ModuleName {USHORT length,maximumLength;PWSTR buffer;};
struct LoadedModule {ULONG flags;const ModuleName* fullName;const ModuleName* baseName;PVOID base;ULONG size;};
void CALLBACK OnDllLoaded(ULONG reason,const LoadedModule* data,void*) {
    if(reason!=1||complete||!data||!data->baseName)return;
    const wchar_t expected[]=L"vehmod_retail.dll";
    const auto name=data->baseName;
    if(!name->buffer||name->length!=sizeof(expected)-sizeof(wchar_t))return;
    for(unsigned i=0;i<sizeof(expected)/sizeof(wchar_t)-1;++i){
        wchar_t c=name->buffer[i];if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
        if(c!=expected[i])return;
    }
    if(data->size<0x80C19)return;
    auto module=static_cast<unsigned char*>(data->base);
    const unsigned char signature[]={0x81,0xF9,0,0,0xC0,0,0x76,0x23};
    auto code=module+0x80BEE;
    for(unsigned i=0;i<sizeof(signature);++i){
        if(i==6&&code[i]==0xEB)continue;
        if(code[i]!=signature[i])return;
    }
    DWORD old;
    if(!VirtualProtect(code+6,1,PAGE_EXECUTE_READWRITE,&old))return;
    code[6]=0xEB;
    FlushInstructionCache(GetCurrentProcess(),code+6,1);
    DWORD ignored;VirtualProtect(code+6,1,old,&ignored);
    earlyPatchedModule=module;complete=true;
    if(onMvlMapped)onMvlMapped(module);
}
void WatchDllLoad(){
    if(notificationCookie)return;
    using Register=LONG(NTAPI*)(ULONG,decltype(&OnDllLoaded),void*,void**);
    auto reg=reinterpret_cast<Register>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"LdrRegisterDllNotification"));
    if(reg)reg(0,OnDllLoaded,nullptr,&notificationCookie);
}

}
