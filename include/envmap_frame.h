#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <share.h>

// VC 1.0 / MVL 0.98e. Only reproduce MVL's effect-2 environment-frame
// assignment; never rerun SetEnvironmentMapCB (it also scales coefficients).
namespace mvlenv {
using U = uintptr_t;
template<class T> T& at(U p) { return *reinterpret_cast<T*>(p); }
using Callback = void* (__cdecl*)(void*, void*);
using Walk = void* (__cdecl*)(void*, Callback, void*);



FILE* logFile{};
unsigned repairs{}, visits{};
U previousFrame{};

struct Context { U frame; int offset; unsigned model, changed; };
using SetFrame = void* (__cdecl*)(void*,void*);
#ifdef ENVMAP_TEST
SetFrame setFrame{};
#else
const SetFrame setFrame=reinterpret_cast<SetFrame>(0x6574D0);
#endif
void* __cdecl Material(void* material, void* opaque) {
  auto& c=*static_cast<Context*>(opaque);
  const U m=reinterpret_cast<U>(material), fx=at<U>(m+c.offset);
  if (!fx || at<unsigned>(fx+48)!=2 || at<U>(fx)==c.frame) return material;
  const U old=at<U>(fx);
  // No access through 'old': it can point at freed/reused/unmapped memory.
  unsigned char saved[48]; std::memcpy(saved,reinterpret_cast<void*>(fx+4),48);
  const U texture=at<U>(m); const unsigned color=at<unsigned>(m+4);
  setFrame(material,reinterpret_cast<void*>(c.frame));
  const bool preserved=texture==at<U>(m) && color==at<unsigned>(m+4) &&
    !std::memcmp(saved,reinterpret_cast<void*>(fx+4),48);
  ++c.changed; ++repairs;
  if(logFile && repairs<=100) {
    std::fprintf(logFile,"repair model=%u material=%p old=%p current=%p preserved=%u\n",
      c.model,material,reinterpret_cast<void*>(old),reinterpret_cast<void*>(c.frame),preserved);
    std::fflush(logFile);
  }
  return material;
}
void* __cdecl Atomic(void* atomic,void* opaque) {
  const U geometry=at<U>(reinterpret_cast<U>(atomic)+0x18);
  if(geometry) reinterpret_cast<Walk>(0x64CC90)(reinterpret_cast<void*>(geometry),Material,opaque);
  return atomic;
}
void Before(void* vehicle) {
  const U module=reinterpret_cast<U>(GetModuleHandleW(L"vehmod_retail.dll"));
  if(!module || !vehicle) return;
  const auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(module+at<IMAGE_DOS_HEADER>(module).e_lfanew);
  if(nt->OptionalHeader.SizeOfImage!=0x1F8000) return;
  const U entity=reinterpret_cast<U>(vehicle);
  const unsigned model=at<unsigned short>(entity+0x5C);
  if(model>=6500) return;
  const U info=at<U>(0x92D4C8+model*4);
  // Exact MVL model-info vtable, rather than guessing based on model IDs.
  if(!info || at<U>(info)!=module+0x103C24) return;
  const U clump=at<U>(entity+0x4C), frame=at<U>(0x77EF78);
  const int offset=at<int>(0x7876CC);
  if(!clump || !frame || offset<0 || offset>256) return;
  // The current game-owned identity frame must be a valid root frame.
  MEMORY_BASIC_INFORMATION mbi{};
  if(!VirtualQuery(reinterpret_cast<void*>(frame),&mbi,sizeof(mbi)) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
     frame+0xA4>reinterpret_cast<U>(mbi.BaseAddress)+mbi.RegionSize ||
     at<U>(frame+0xA0)!=frame) return;
  if(logFile && frame!=previousFrame) {
    std::fprintf(logFile,"shared-frame previous=%p current=%p\n",reinterpret_cast<void*>(previousFrame),reinterpret_cast<void*>(frame));
    std::fflush(logFile); previousFrame=frame;
  }
  Context c{frame,offset,model,0};
  reinterpret_cast<Walk>(0x640D00)(reinterpret_cast<void*>(clump),Atomic,&c);
  if(logFile && visits++==0) { std::fprintf(logFile,"first MVL render model=%u corrected=%u\n",model,c.changed); std::fflush(logFile); }
}
#ifndef ENVMAP_TEST
// Called once from MVLFixes startup. Use its existing SDK event chain.
inline void Install() {
  static bool installed=false;
  if(installed) return;
  const unsigned char expected[]{0xA1,0xCC,0x76,0x78,0x00,0x53,0x56,0x57};
  if(std::memcmp(reinterpret_cast<void*>(0x6574D0),expected,sizeof(expected))) return;
  if(PluginLogEnabled()) logFile=_fsopen(GameLogPath("MVLFixes_EnvMap.log"),"w",_SH_DENYNO);
  plugin::Events::vehicleRenderEvent.before += [](CVehicle* vehicle) { Before(vehicle); };
  installed=true;
  if(logFile) { std::fputs("installed: MVLFixes effect-2 frame synchronization\n",logFile); std::fflush(logFile); }
}
#endif
} // namespace mvlenv
