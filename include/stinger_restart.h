#include "GameLogPath.h"
#pragma once
#include "plugin.h"
#include "CStinger.h"
#include "CPools.h"
#include "CWorld.h"
#include "stinger_cleanup_policy.h"
#include <cstdio>
#include <cstring>
namespace mvlstinger {
inline unsigned char* installedModule = nullptr;
inline bool attempted = false;
inline unsigned removed = 0, rejected = 0, resets = 0;
inline void Log(const char* message) {
    FILE* f = nullptr;
    if (!PluginLogFopenS(&f, GameLogPath("MVLFixes_Stinger.log"), "a") && f) {
        fprintf(f, "tick=%lu %s module=%p resets=%u removed=%u rejected=%u\n",
            GetTickCount(), message, installedModule, resets, removed, rejected);
        fclose(f);
    }
}
inline bool ValidSegment(CObject* object) {
    auto pool = CPools::ms_pObjectPool;
    if (!pool || !pool->m_pObjects || !pool->m_byteMap || pool->m_nSize <= 0) return false;
    auto p = reinterpret_cast<uintptr_t>(object);
    auto base = reinterpret_cast<uintptr_t>(pool->m_pObjects);
    if (p < base) return false;
    auto offset = p - base;
    if (offset % sizeof(CCutsceneObject)) return false;
    auto index = offset / sizeof(CCutsceneObject);
    if (index >= static_cast<size_t>(pool->m_nSize) || pool->IsFreeSlotAtIndex(static_cast<int>(index))) return false;
    // VC 1.0 CStingerSegment vtable, verified against its native destructor.
    return *reinterpret_cast<uintptr_t*>(object) == 0x6DBAF0;
}
inline void __fastcall Remove(CStinger* s, void*) {
    auto oldRejected = rejected;
    ClearSegments(s, [](CObject* p) {
        if (ValidSegment(p)) return true;
        ++rejected; return false;
    }, [](CObject* p) {
        // Same immediate unlink/delete policy as reVC's FIX_BUGS branch.
        CWorld::Remove(p);
        auto vtable = *reinterpret_cast<uintptr_t**>(p);
        reinterpret_cast<void(__thiscall*)(CObject*, int)>(vtable[2])(p, 1);
        ++removed;
    });
    if (rejected != oldRejected) Log("Remove: skipped non-live/non-stinger segment");
}
inline void BeforeWorldClear() {
    if (!installedModule || GetModuleHandleW(L"vehmod_retail.dll") != reinterpret_cast<HMODULE>(installedModule)) return;
    auto cache = reinterpret_cast<CStinger**>(installedModule + 0x1DCA1C);
    for (unsigned i = 0; i < 10; ++i) {
        auto s = cache[i];
        if (!s) continue;
        Remove(s, nullptr);
        // Undeployed native constructors leave the segment array uninitialized.
        // Clear it without reading it. Keep MVL-owned heap allocations in its
        // cache so MVL can destroy/free them using its own allocator next time.
        for (auto& p : s->pSpikes) p = nullptr;
        s->pOwner = nullptr;
        s->m_nSpikeState = 0;
    }
    ++resets;
    Log("Before CWorld::ClearForRestart: MVL stinger state reset");
}
inline void Install() {
    if (attempted) return;
    auto module = reinterpret_cast<unsigned char*>(GetModuleHandleW(L"vehmod_retail.dll"));
    if (!module) return;
    attempted = true;
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) return;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(module + dos->e_lfanew);
    const unsigned char wrapper[] = {0xB8,0x80,0x98,0x62,0,0xFF,0xE0};
    const unsigned char removeCall[] = {0xE8,0x55,0x30,0xFD,0xFF};
    const unsigned char worldCall[] = {0xE8,0x98,0x6C,0x03,0};
    // Fail closed for unknown MVL/game layouts or a competing hook here.
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage != 0x1F8000 ||
        memcmp(module + 0x6FCC0, wrapper, sizeof wrapper) ||
        memcmp(module + 0x9CC66, removeCall, sizeof removeCall) ||
        *reinterpret_cast<uintptr_t*>(module + 0x9CCA2) != reinterpret_cast<uintptr_t>(module + 0x1DCA1C) ||
        memcmp(reinterpret_cast<void*>(0x4A4803), worldCall, sizeof worldCall)) {
        Log("UNSUPPORTED signature; no stinger patch applied"); return;
    }
    auto code = module + 0x6FCC0;
    DWORD old;
    if (!VirtualProtect(code, 7, PAGE_EXECUTE_READWRITE, &old)) { Log("VirtualProtect failed"); return; }
    code[0] = 0xE9;
    *reinterpret_cast<int32_t*>(code + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Remove) - reinterpret_cast<uintptr_t>(code + 5));
    code[5] = code[6] = 0x90;
    FlushInstructionCache(GetCurrentProcess(), code, 7);
    DWORD ignored; VirtualProtect(code, 7, old, &ignored);
    installedModule = module;
    static plugin::CdeclEvent<plugin::AddressList<0x4A4803, plugin::H_CALL>, plugin::PRIORITY_BEFORE, plugin::ArgPickNone, void()> beforeWorldClear;
    beforeWorldClear += BeforeWorldClear;
    Log("INSTALLED: MVL Remove guard + pre-world-clear lifecycle reset");
}
}
