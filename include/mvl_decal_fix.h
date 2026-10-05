#pragma once
#include "decal_projection.h"
#include "GameLogPath.h"
#include <cstdio>

namespace mvldecalfix {
inline void Log(const char* message) {
    FILE* file=nullptr;
    if(!fopen_s(&file,GameLogPath("MVLBulletDecals.log"),"a") && file) {fprintf(file,"%s\n",message);fclose(file);}
}
inline void* originalBuild=nullptr;
struct Arguments {
    int triangleCount;
    const decalprojection::Vec* vertices;
    int vertexCount;
    RwMatrix* projector;
    float halfSize;
    const decalprojection::Vec* source;
};
static_assert(sizeof(Arguments)==24,"Retail MVL caller-cleaned stack arguments");
inline void __cdecl Correct(const decalprojection::Triangle* triangles,const Arguments* args) {
    if(!args || !args->projector || !args->source)return;
    auto& m=*args->projector;
    decalprojection::Vec right,up,normal;
    if(!decalprojection::basis(triangles,args->triangleCount,args->vertices,args->vertexCount,
        {m.pos.x,m.pos.y,m.pos.z},*args->source,right,up,normal))return;
    m.right={right.x,right.y,right.z};m.up={up.x,up.y,up.z};m.at={normal.x,normal.y,normal.z};
    RwMatrixUpdate(&m);
    static bool logged=false;
    if(!logged) {logged=true;Log("MVL bullet decal: hit-normal projection applied; native clipping and attachment retained.");}
}
// Retail MVL uses ECX/EDX plus CALLER-cleaned stack arguments, not MSVC
// __fastcall. Preserve that ABI and tail-call its original mesh builder.
__declspec(naked) inline void Build() {
    __asm {
        pushad
        lea eax,[esp+36]
        push eax
        push edx
        call Correct
        add esp,8
        popad
        jmp dword ptr [originalBuild]
    }
}
inline void Install() {
    static bool attempted=false;
    if(attempted)return;
    const auto module=GetModuleHandleA("vehmod_retail.dll");
    if(!module)return;
    attempted=true;
    auto minHook=GetModuleHandleA("MinHook.x86.dll");
    if(!minHook)minHook=LoadLibraryA("MinHook.x86.dll");
    if(!minHook)return;
    auto init=reinterpret_cast<int(WINAPI*)()>(GetProcAddress(minHook,"MH_Initialize"));
    if(!init)return;
    const int status=init();if(status!=0 && status!=1)return;
    auto* address=reinterpret_cast<unsigned char*>(module)+0x42c40;
    // Stop before the relocated SEH handler immediate.
    const unsigned char signature[]={0x55,0x8b,0xec,0x6a,0xff,0x68};
    const unsigned char tail[]={0x8b,0xe5,0x5d,0xc3};
    if(memcmp(address,signature,sizeof(signature)) || memcmp(address+0x3de,tail,sizeof(tail))) {
        Log("MVL decal fix: unsupported builder signature; retained original.");return;
    }
    auto create=reinterpret_cast<int(WINAPI*)(void*,void*,void**)>(GetProcAddress(minHook,"MH_CreateHook"));
    auto enable=reinterpret_cast<int(WINAPI*)(void*)>(GetProcAddress(minHook,"MH_EnableHook"));
    if(create && enable && create(address,(void*)&Build,&originalBuild)==0 && enable(address)==0)
        Log("MVL bullet decal hit-normal projection hook installed.");
}
}
