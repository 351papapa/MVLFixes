#pragma once
#include <array>
#include <initializer_list>
#include <memory>
#include <map>
#include <vector>

namespace mvllimits {
static unsigned char* module=nullptr;
static void* Hook(unsigned rva,void* replacement,std::initializer_list<unsigned char> expected){
    auto site=module+rva;auto n=expected.size();if(n<5||memcmp(site,expected.begin(),n))return nullptr;
    auto trampoline=(unsigned char*)VirtualAlloc(nullptr,n+5,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!trampoline)return nullptr;
    memcpy(trampoline,site,n);trampoline[n]=0xE9;int32_t rel=(int32_t)((uintptr_t)(site+n)-(uintptr_t)(trampoline+n+5));memcpy(trampoline+n+1,&rel,4);
    DWORD old;if(!VirtualProtect(trampoline,n+5,PAGE_EXECUTE_READ,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return nullptr;}
    if(!VirtualProtect(site,n,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return nullptr;}
    memset(site,0x90,n);site[0]=0xE9;rel=(int32_t)((uintptr_t)replacement-(uintptr_t)(site+5));memcpy(site+1,&rel,4);
    DWORD ignored;VirtualProtect(site,n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),trampoline,n+5);FlushInstructionCache(GetCurrentProcess(),site,n);return trampoline;
}
static void FreeBuffer(void* p){if(p)reinterpret_cast<void(__cdecl*)(void*)>(module+0xC1541)(p);}
struct Buffer {void* data=nullptr;unsigned size=0;Buffer()=default;Buffer(const Buffer&)=delete;Buffer& operator=(const Buffer&)=delete;Buffer(Buffer&& b)noexcept:data(b.data),size(b.size){b.data=nullptr;}~Buffer(){FreeBuffer(data);}void* Release(){auto p=data;data=nullptr;return p;}};
static std::map<void*,std::map<int,Buffer>> pending;
static int FileNumber(const char* name){
    if(!name||_strnicmp(name,"tuning",6))return -1;
    auto p=name+6;if(*p<'1'||*p>'9')return -1;int number=*p++-'0';
    if(*p>='0'&&*p<='9')number=number*10+*p++-'0';
    return !_stricmp(p,".dff")&&number<=99?number:-1;
}
using FileFn=bool(__thiscall*)(void*,const char*,void*,unsigned);
static FileFn fileOriginal=nullptr;
#ifdef VEH_TUNING99_AUDIT
static void (*auditFile)(void*,const char*,void*,unsigned)=nullptr;
#endif
static bool __fastcall File(void* record,void*,const char* name,void* data,unsigned size){
    int number=FileNumber(name);
    if(number>=10){
        if(!data||!size)return false;
        auto& files=pending[record];if(files.count(number))return false;
        auto& buffer=files[number];buffer.data=data;buffer.size=size;
        return true; // Ownership transferred, matching native file acceptance.
    }
#ifdef VEH_TUNING99_AUDIT
    if(auditFile)auditFile(record,name,data,size);
#endif
    return fileOriginal(record,name,data,size);
}

// The native arrays contain 124/120/30/30 pointers and physically abut.
// Keep their ABI intact; retain overflow materials in dynamically sized lists.
using MaterialRef=std::shared_ptr<RpMaterial>;
struct Paint {std::array<std::map<RpMaterial*,MaterialRef>,4> channel;};
static std::map<void*,Paint> paints;
static int PaintRole(const RwRGBA& c){
    if(c.red==60&&c.green==255&&c.blue==0)return 0;
    if(c.red==255&&c.green==0&&c.blue==175)return 1;
    if(c.red==0&&c.green==255&&c.blue==255)return 2;
    if(c.red==255&&c.green==0&&c.blue==255)return 3;
    return -1;
}
static RpMaterialCallBack materialOriginal=nullptr;
static RpMaterial* __cdecl Material(RpMaterial* material,void* record){
    auto result=materialOriginal(material,record);int role=PaintRole(material->color);
    if(role>=0){auto& list=paints[record].channel[role];if(!list.count(material)){RpMaterialAddRef(material);list.emplace(material,MaterialRef(material,[](RpMaterial* m){RpMaterialDestroy(m);}));}
        material->color={255,255,255,255};}
    return result;
}
static void PaintExtra(void* record,int primary,int secondary){
    auto it=paints.find(record);if(it==paints.end()||primary<0||primary>255||secondary<0||secondary>255)return;
    RwRGBA colors[4]={{255,255,255,255},{255,255,255,255},{255,255,255,255},{255,255,255,255}};
    auto palette=reinterpret_cast<const RwRGBA*>(0x939228);colors[0]=palette[primary];colors[1]=palette[secondary];
    auto bytes=static_cast<unsigned char*>(record);
    if(primary==255&&secondary<*reinterpret_cast<int*>(bytes+0x2D10))memcpy(colors,bytes+0x2C10+secondary*16,sizeof(colors));
    for(int channel=0;channel<4;++channel){colors[channel].alpha=255;for(auto& mat:it->second.channel[channel])mat.first->color=colors[channel];}
}
static void* paintOriginal=nullptr;
static __declspec(naked) void CallPaint(void*,int,int,void*){__asm {
    mov ecx,[esp+4]
    mov edx,[esp+8]
    push [esp+16]
    push [esp+16]
    call dword ptr [paintOriginal]
    add esp,8
    ret
}}
static void __cdecl PaintBody(void* modelInfo,int primary,int secondary,void* vehicle){
    CallPaint(modelInfo,primary,secondary,vehicle);
    auto index=*reinterpret_cast<unsigned short*>(static_cast<unsigned char*>(modelInfo)+0x46);
    auto record=reinterpret_cast<void*(__fastcall*)(int)>(module+0x901E0)(index);if(record)PaintExtra(record,primary,secondary);
}
static __declspec(naked) void PaintHook(){__asm {
    push [esp+8]
    push [esp+8]
    push edx
    push ecx
    call PaintBody
    add esp,16
    ret
}}
using UnloadFn=void(__thiscall*)(void*);
static UnloadFn unloadOriginal=nullptr;
static void __fastcall Unload(void* record,void*){pending.erase(record);unloadOriginal(record);paints.erase(record);}

// Native groups retain their original 0x15C ABI and ten physical slots.
// A bank option owns clones and copied matrices; one option is staged into
// a native slot only for the duration of the original synchronous swap.
using GroupBytes=std::array<unsigned char,0x15C>;
struct Option {
    GroupBytes header{};
    std::array<std::shared_ptr<RpAtomic>,6> atomic;
    std::array<std::shared_ptr<RwMatrix>,6> matrix;
};
struct LegacyGroup {std::string name,parent;int group=-1;std::vector<Option> options;};
static Option CaptureOption(unsigned char* group,int selection){
    Option out;memcpy(out.header.data(),group,out.header.size());memset(out.header.data()+0x54,0,0x108);
    for(int i=0;i<6;++i){
        auto a=*reinterpret_cast<RpAtomic**>(group+0x54+(selection*6+i)*4);
        if(a){auto copy=RpAtomicClone(a);if(!copy)throw std::bad_alloc();out.atomic[i]=std::shared_ptr<RpAtomic>(copy,[](RpAtomic* p){RpAtomicDestroy(p);});}
        auto matrix=*reinterpret_cast<RwMatrix**>(group+0x144+i*4);if(matrix)out.matrix[i]=std::make_shared<RwMatrix>(*matrix);
    }
    return out;
}
static void CaptureGroups(void* record,std::vector<LegacyGroup>& bank){
    auto bytes=static_cast<unsigned char*>(record);int count=*reinterpret_cast<int*>(bytes+0x800);
    for(int i=0;i<count&&i<20;++i){auto group=bytes+0x804+i*0x15C;int options=*reinterpret_cast<int*>(group+0x30);if(options<1||options>10)continue;
        std::string name(reinterpret_cast<char*>(group)),parent(reinterpret_cast<char*>(group+24));
        auto found=std::find_if(bank.begin(),bank.end(),[&](const LegacyGroup& g){return g.name==name&&g.parent==parent;});
        if(found==bank.end()){LegacyGroup next;next.name=name;next.parent=parent;next.group=(int)bank.size();bank.push_back(std::move(next));found=bank.end()-1;found->options.push_back(CaptureOption(group,0));}
        for(int choice=1;choice<options;++choice)found->options.push_back(CaptureOption(group,choice));
    }
}
static void FreeGroups(void* record){
    auto bytes=static_cast<unsigned char*>(record);
    for(int group=0;group<20;++group){auto p=bytes+0x804+group*0x15C;
        for(int i=0;i<60;++i){auto a=*reinterpret_cast<RpAtomic**>(p+0x54+i*4);if(a)RpAtomicDestroy(a);}
        for(int i=0;i<6;++i){auto m=*reinterpret_cast<RwMatrix**>(p+0x144+i*4);if(m)RwMatrixDestroy(m);}
    }
    memset(bytes+0x800,0,0x1B34);
}
static GroupBytes Stage(const Option& option){
    auto bytes=option.header;*reinterpret_cast<int*>(bytes.data()+0x30)=2;
    for(int i=0;i<6;++i){*reinterpret_cast<RpAtomic**>(bytes.data()+0x54+(6+i)*4)=option.atomic[i].get();*reinterpret_cast<RwMatrix**>(bytes.data()+0x144+i*4)=option.matrix[i].get();}
    return bytes;
}
static bool Install(unsigned char* base){
    module=base;
    if(!paintOriginal)paintOriginal=Hook(0x91980,(void*)PaintHook,{0x55,0x8B,0xEC,0x83,0xE4,0xF0});
    if(!unloadOriginal)unloadOriginal=reinterpret_cast<UnloadFn>(Hook(0x7DC10,(void*)Unload,{0x55,0x8B,0xEC,0x6A,0xFF}));
    if(paintOriginal&&unloadOriginal&&!materialOriginal)materialOriginal=reinterpret_cast<RpMaterialCallBack>(Hook(0x7EC20,(void*)Material,{0x55,0x8B,0xEC,0x51,0x8B,0x55,0x0C}));
    if(materialOriginal&&paintOriginal&&unloadOriginal&&!fileOriginal)fileOriginal=reinterpret_cast<FileFn>(Hook(0x80A50,(void*)File,{0x55,0x8B,0xEC,0x51,0x56}));
    return fileOriginal&&materialOriginal&&paintOriginal&&unloadOriginal;
}
}
