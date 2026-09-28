#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

// MVL 0.98e: a static CColModel can be destroyed with no game pool
// (e.g. exiting the frontend before loading a save). Only guard this
// destructor's membership query; preserve the non-pool cleanup branch.
namespace mvlcolpool {
inline bool installed=false;
using Contains=bool(__thiscall*)(void*,const void*);
inline Contains original=nullptr;
inline bool __fastcall ContainsSafe(void* pool,void*,const void* model) {
    return pool && original(pool,model);
}
inline void Install(unsigned char* module=nullptr) {
    if(installed)return;
    if(!module)module=reinterpret_cast<unsigned char*>(GetModuleHandleW(L"vehmod_retail.dll"));
    if(!module)return;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>0x1000)return;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(module+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.SizeOfImage!=0x1F8000)return;
    const unsigned char site[]={0x8A,0x5E,0x30,0x56,0x8B,0x09,0xE8,0x99,0x0B,0,0,0x84,0xC0,0x74,0x0B};
    const unsigned char callee[]={0x55,0x8B,0xEC,0xFF,0x75,0x08,0xE8,0x25,0,0,0};
    if(memcmp(module+0x6BC5C,site,sizeof(site))||memcmp(module+0x6C800,callee,sizeof(callee)))return;
    auto call=module+0x6BC62;
    DWORD old;
    if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&old))return;
    original=reinterpret_cast<Contains>(module+0x6C800);
    auto relative=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&ContainsSafe)-reinterpret_cast<uintptr_t>(call+5));
    memcpy(call+1,&relative,sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(),call,5);
    DWORD ignored;VirtualProtect(call,5,old,&ignored);
    installed=true;
}
}
