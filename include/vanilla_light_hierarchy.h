#include "GameLogPath.h"
#pragma once
// Capture regular IMG/modloader vehicles before VC collapses component frames.
// Reuse the same reference-counted clump metadata as archive-loaded vehicles.
namespace vanillaLightHierarchy {
using Preprocess=void(__thiscall*)(CVehicleModelInfo*);
static Preprocess original=nullptr;
static void Log(const char* message){FILE*f=nullptr;PluginLogFopenS(&f,GameLogPath("VehLights_VanillaHierarchy.log"),"a");if(f){fprintf(f,"%s\n",message);fclose(f);}}
static void __fastcall Process(CVehicleModelInfo* info,void*){
    auto clump=info?info->m_pClump:nullptr;
    auto data=mvltuning::Data(clump);
    // MVL-owned clumps already carry their original archive layout.
    if(data&&!data->model&&vehatomicnames::RefreshOffset()){
        vehatomicnames::CaptureClump(clump);
        auto model=std::make_shared<mvltuning::Model>();
        model->base=clump;
        model->originalMarkers=mvltuning::TagClump(clump,*model);
        data->model=model;data->ownsBase=true;
        char msg[160];sprintf_s(msg,"Vanilla layout captured: meshes=%zu empty-light-dummies=%zu",model->layouts.size(),model->originalMarkers.size());Log(msg);
    }
    vehatomicnames::AliasTaxiExtra(clump);
    original(info);
}
// VC copies only 23 name bytes without terminating the 24-byte field.
// A full-length name therefore inherits garbage from the destination frame.
static void* CopyName(void* dst,const void* src,RwInt32,RwInt32){
    char* target=GetFrameNodeName(static_cast<RwFrame*>(dst));
    const char* source=GetFrameNodeName((RwFrame*)src);
    if(target&&source){memmove(target,source,23);target[23]=0;}
    return dst;
}
static void Install(){
    static bool attempted=false;if(attempted)return;attempted=true;
    auto mh=GetModuleHandleA("MinHook.x86.dll");if(!mh)mh=LoadLibraryA("MinHook.x86.dll");
    if(!mh){Log("Capture hook unavailable: MinHook missing");return;}
    using Init=int(WINAPI*)();using Create=int(WINAPI*)(void*,void*,void**);using Enable=int(WINAPI*)(void*);
    auto init=reinterpret_cast<Init>(GetProcAddress(mh,"MH_Initialize"));auto create=reinterpret_cast<Create>(GetProcAddress(mh,"MH_CreateHook"));auto enable=reinterpret_cast<Enable>(GetProcAddress(mh,"MH_EnableHook"));
    if(!init||!create||!enable)return;int r=init();if(r!=0&&r!=1)return;
    const unsigned char copySignature[]={0x53,0x8B,0x5C,0x24,0x08};
    auto copyAddress=reinterpret_cast<void*>(0x580700);void* copyOriginal=nullptr;
    if(!memcmp(copyAddress,copySignature,sizeof(copySignature)) &&
       create(copyAddress,reinterpret_cast<void*>(&CopyName),&copyOriginal)==0 && enable(copyAddress)==0)
        Log("NodeNameCopy fixed: 23 characters plus explicit terminator");
    else Log("NodeNameCopy fix unavailable: incompatible or already hooked");
    void* trampoline=nullptr;auto address=reinterpret_cast<void*>(0x579B10);
    if(create(address,reinterpret_cast<void*>(&Process),&trampoline)!=0){Log("Capture hook unavailable: PreprocessHierarchy already hooked or unsupported");return;}
    original=reinterpret_cast<Preprocess>(trampoline);
    if(enable(address)!=0){Log("Capture hook enable failed");return;}
    Log("Vanilla PreprocessHierarchy light-layout capture installed");
}
}
