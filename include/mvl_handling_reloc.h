#pragma once

// Fixes two related water/Skimmer crashes when Maxo's Vehicle Loader (MVL)
// runs alongside Open Limit Adjuster (III.VC.SA.LimitAdjuster.asi):
//
// 1) MVLHandlingReloc:
//    Open Limit Adjuster relocates gHandlingDataMgr (vanilla 0x00978E58) to a
//    larger heap allocation and shifts cHandlingDataMgr::GetFlyingPointer
//    (0x005ABA70) from +0x5C6C to +0x107D4. However, MVL's CBoat::CBoat hook
//    at 0x005A656F overwrites `mov ecx, 0x00978E58` and replays a hardcoded
//    `mov ecx, 0x00978E58` inside vehmod_retail.dll (RVA 0x9368B) before
//    calling GetFlyingPointer. Because OLA cannot relocate immediates inside
//    vehmod_retail.dll, every CBoat receives m_pFlyingHandling =
//    0x00978E58 + 0x107D4 = 0x0098962C (unrelated .bss audio data full of
//    0xFFFFFFFF == NaN). Ordinary boats never read m_pFlyingHandling, but the
//    Skimmer (model 190) reads it immediately on control/flight, turning its
//    position/matrix into NaN and crashing in CWaterLevel::GetWaterLevel at
//    0x005C2D01 (reading 0x80864C70).
//    Fix: Read OLA's live relocated gHandlingDataMgr pointer from 0x005A657D
//    (cross-checked with 0x0059E7E8) and patch both hardcoded `mov ecx,
//    0x00978E58` sites in vehmod_retail.dll (RVA 0x9368C and RVA 0x7DF02)
//    in process memory.
//
// 2) WaterLevelGuard:
//    Lightweight safety net on CWaterLevel::GetWaterLevel (0x005C2C80) via
//    MinHook.x86.dll: rejects non-finite or out-of-grid coordinates before
//    vanilla x87 fistp produces 0x80000000 and reads 0x80864C70. Skips cleanly
//    if another plugin (e.g. MovementExVC) has already hooked 0x005C2C80.

#include "GameLogPath.h"

#include <windows.h>
#include <intrin.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace mvlhandlingreloc {

constexpr uint32_t kVanillaHandlingMgr = 0x00978E58u;
constexpr uintptr_t kBoatGetBoatMovEcx = 0x005A657Cu;   // B9 <gHandlingDataMgr>
constexpr uintptr_t kAutoGetFlyMovEcx  = 0x0059E7E7u;   // B9 <gHandlingDataMgr>
constexpr uintptr_t kGetWaterLevelAddr = 0x005C2C80u;

using FnGetWaterLevel_t = bool(__cdecl*)(float x, float y, float z, float* outZ, bool touching);

inline FILE* sharedLog = nullptr;
inline uint32_t appliedHandlingMgr = 0;
inline bool relocLogged = false;
inline char relocMsg[256] = {};

inline FnGetWaterLevel_t origGetWaterLevel = nullptr;
inline bool waterGuardAttempted = false;
inline bool waterGuardLogged = false;
inline unsigned waterGuardBlocked = 0;
inline char waterGuardMsg[224] = {};

inline void LogLine(const char* text) {
    if (!text || !text[0]) return;
    OutputDebugStringA(text);
    OutputDebugStringA("\n");
    if (sharedLog) {
        std::fprintf(sharedLog, "%s\n", text);
        std::fflush(sharedLog);
        return;
    }
    FILE* f = nullptr;
    if (fopen_s(&f, GameLogPath("MVLFixes.log"), "a") == 0 && f) {
        std::fprintf(f, "%s\n", text);
        std::fclose(f);
    }
}

inline void SetRelocStatus(const char* text) {
    if (!text) return;
    std::snprintf(relocMsg, sizeof(relocMsg), "%s", text);
    relocLogged = false;
    OutputDebugStringA(relocMsg);
    OutputDebugStringA("\n");
}

inline void SetWaterStatus(const char* text) {
    if (!text) return;
    std::snprintf(waterGuardMsg, sizeof(waterGuardMsg), "%s", text);
    waterGuardLogged = false;
    OutputDebugStringA(waterGuardMsg);
    OutputDebugStringA("\n");
}

inline bool PatchU32(unsigned char* addr, uint32_t value) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(addr, sizeof(uint32_t), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    std::memcpy(addr, &value, sizeof(uint32_t));
    FlushInstructionCache(GetCurrentProcess(), addr, sizeof(uint32_t));
    DWORD ignored = 0;
    VirtualProtect(addr, sizeof(uint32_t), oldProtect, &ignored);
    return true;
}

inline uint32_t ReadLiveHandlingMgr() {
    const auto* pBoat = reinterpret_cast<const unsigned char*>(kBoatGetBoatMovEcx);
    const auto* pAuto = reinterpret_cast<const unsigned char*>(kAutoGetFlyMovEcx);
    if (pBoat[0] != 0xB9 || pAuto[0] != 0xB9) return 0;

    uint32_t boatMgr = 0;
    uint32_t autoMgr = 0;
    std::memcpy(&boatMgr, pBoat + 1, sizeof(uint32_t));
    std::memcpy(&autoMgr, pAuto + 1, sizeof(uint32_t));
    if (boatMgr == 0 || boatMgr != autoMgr) return 0;
    return boatMgr;
}

inline void InstallReloc(const char* stage = "unknown") {
    const uint32_t liveMgr = ReadLiveHandlingMgr();
    if (liveMgr == 0 || liveMgr == kVanillaHandlingMgr) {
        return; // Vanilla layout (not relocated by OLA); nothing to patch.
    }
    if (appliedHandlingMgr == liveMgr) {
        return;
    }

    auto* module = reinterpret_cast<unsigned char*>(GetModuleHandleW(L"vehmod_retail.dll"));
    if (!module) return;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(module + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->OptionalHeader.SizeOfImage < 0x94000) {
        return;
    }

    // Site 1: CBoat::CBoat hook tail @ RVA 0x93688
    //   61                      popal
    //   8A C3                   mov al, bl
    //   B9 [58 8E 97 00]        mov ecx, gHandlingDataMgr   <-- patch @ +0x9368C
    //   C7 05 <reloc32> 76 65 5A 00   mov dword ptr [...], 0x005A6576
    //   FF 25 ...               jmp [...]
    bool patchedBoat = false;
    {
        unsigned char* site = module + 0x93688;
        uint32_t curImm = 0;
        uint32_t retAddr = 0;
        std::memcpy(&curImm, site + 4, sizeof(uint32_t));
        std::memcpy(&retAddr, site + 14, sizeof(uint32_t));
        const bool sigOk =
            site[0] == 0x61 && site[1] == 0x8A && site[2] == 0xC3 && site[3] == 0xB9 &&
            site[8] == 0xC7 && site[9] == 0x05 &&
            retAddr == 0x005A6576u &&
            site[18] == 0xFF && site[19] == 0x25 &&
            (curImm == kVanillaHandlingMgr || curImm == appliedHandlingMgr || curImm == liveMgr);
        if (sigOk) {
            patchedBoat = (curImm == liveMgr) || PatchU32(site + 4, liveMgr);
        }
    }

    // Site 2: MVL custom handling ConvertDataToGameUnits call @ RVA 0x7DEFE
    //   8D 46 18                lea eax, [esi + 0x18]
    //   B9 [58 8E 97 00]        mov ecx, gHandlingDataMgr   <-- patch @ +0x7DF02
    //   50                      push eax
    //   E8 <rel32 -> RVA 0x77170 (jmp 0x5ABAA0)>
    bool patchedConvert = false;
    {
        unsigned char* site = module + 0x7DEFE;
        uint32_t curImm = 0;
        int32_t callRel = 0;
        std::memcpy(&curImm, site + 4, sizeof(uint32_t));
        std::memcpy(&callRel, site + 10, sizeof(int32_t));
        const uintptr_t calleeRva = static_cast<uintptr_t>(0x7DF07 + 5 + callRel);
        const unsigned char* thunk = (calleeRva + 7 <= nt->OptionalHeader.SizeOfImage)
            ? (module + calleeRva)
            : nullptr;
        const unsigned char kConvertThunk[7] = { 0xB8, 0xA0, 0xBA, 0x5A, 0x00, 0xFF, 0xE0 };
        const bool sigOk =
            site[0] == 0x8D && site[1] == 0x46 && site[2] == 0x18 && site[3] == 0xB9 &&
            site[8] == 0x50 && site[9] == 0xE8 &&
            thunk && std::memcmp(thunk, kConvertThunk, sizeof(kConvertThunk)) == 0 &&
            (curImm == kVanillaHandlingMgr || curImm == appliedHandlingMgr || curImm == liveMgr);
        if (sigOk) {
            patchedConvert = (curImm == liveMgr) || PatchU32(site + 4, liveMgr);
        }
    }

    if (patchedBoat || patchedConvert) {
        appliedHandlingMgr = liveMgr;
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "MVLHandlingReloc[%s]: relocated vehmod_retail.dll gHandlingDataMgr 0x%08X -> 0x%08X "
            "(boatFly=%d convert=%d).",
            stage, kVanillaHandlingMgr, liveMgr, int(patchedBoat), int(patchedConvert));
        SetRelocStatus(buf);
    } else {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "MVLHandlingReloc[%s]: detected live gHandlingDataMgr=0x%08X but vehmod_retail.dll "
            "signature mismatch; skipped.",
            stage, liveMgr);
        SetRelocStatus(buf);
    }
}

inline bool __cdecl HookedGetWaterLevel(float x, float y, float z, float* outZ, bool touching) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !outZ) {
        if (waterGuardBlocked < 8) {
            char buf[224];
            std::snprintf(buf, sizeof(buf),
                "WaterLevelGuard: blocked non-finite GetWaterLevel(%.3f, %.3f, %.3f) caller=%p",
                x, y, z, _ReturnAddress());
            LogLine(buf);
        }
        ++waterGuardBlocked;
        return false;
    }
    const float fx = (x + 2448.0f) * 0.03125f;
    const float fy = (y + 2048.0f) * 0.03125f;
    if (!(fx >= 0.0f && fx < 128.0f && fy >= 0.0f && fy < 128.0f)) {
        return false;
    }
    return origGetWaterLevel(x, y, z, outZ, touching);
}

inline void InstallWaterGuard() {
    if (waterGuardAttempted) return;
    waterGuardAttempted = true;

    // Retail VC 1.0 CWaterLevel::GetWaterLevel @ 0x005C2C80:
    //   53 D9 EE D9 EE D9 05 54 CC 69 00
    // If another plugin (such as MovementExVC) has already patched 0x5C2C80,
    // leave its guard untouched to avoid double-hooking.
    const unsigned char kExpected[11] = {
        0x53, 0xD9, 0xEE, 0xD9, 0xEE, 0xD9, 0x05, 0x54, 0xCC, 0x69, 0x00
    };
    const auto* entry = reinterpret_cast<const unsigned char*>(kGetWaterLevelAddr);
    if (std::memcmp(entry, kExpected, sizeof(kExpected)) != 0) {
        if (entry[0] == 0xE9) {
            SetWaterStatus("WaterLevelGuard: 0x5C2C80 already hooked by another plugin; skipped.");
        } else {
            SetWaterStatus("WaterLevelGuard: unsupported 0x5C2C80 signature; skipped.");
        }
        return;
    }

    HMODULE mh = GetModuleHandleA("MinHook.x86.dll");
    if (!mh) mh = LoadLibraryA("MinHook.x86.dll");
    if (!mh) {
        SetWaterStatus("WaterLevelGuard: MinHook.x86.dll unavailable; skipped.");
        return;
    }

    using MHInit_t   = int(WINAPI*)();
    using MHCreate_t = int(WINAPI*)(void*, void*, void**);
    using MHEnable_t = int(WINAPI*)(void*);
    auto mhInit   = reinterpret_cast<MHInit_t>(GetProcAddress(mh, "MH_Initialize"));
    auto mhCreate = reinterpret_cast<MHCreate_t>(GetProcAddress(mh, "MH_CreateHook"));
    auto mhEnable = reinterpret_cast<MHEnable_t>(GetProcAddress(mh, "MH_EnableHook"));
    if (!mhInit || !mhCreate || !mhEnable) {
        SetWaterStatus("WaterLevelGuard: MinHook exports missing; skipped.");
        return;
    }

    const int initStatus = mhInit();
    if (initStatus != 0 && initStatus != 1) {
        SetWaterStatus("WaterLevelGuard: MH_Initialize failed; skipped.");
        return;
    }

    void* orig = nullptr;
    const int c = mhCreate(reinterpret_cast<void*>(kGetWaterLevelAddr),
                           reinterpret_cast<void*>(&HookedGetWaterLevel), &orig);
    if (c != 0) {
        char buf[140];
        std::snprintf(buf, sizeof(buf), "WaterLevelGuard: MH_CreateHook(0x5C2C80) failed (%d).", c);
        SetWaterStatus(buf);
        return;
    }

    const int e = mhEnable(reinterpret_cast<void*>(kGetWaterLevelAddr));
    if (e != 0) {
        char buf[140];
        std::snprintf(buf, sizeof(buf), "WaterLevelGuard: MH_EnableHook(0x5C2C80) failed (%d).", e);
        SetWaterStatus(buf);
        return;
    }

    origGetWaterLevel = reinterpret_cast<FnGetWaterLevel_t>(orig);
    SetWaterStatus("WaterLevelGuard: hooked CWaterLevel::GetWaterLevel (0x5C2C80) via MinHook.");
}

inline void Install(const char* stage = "unknown", FILE* log = nullptr) {
    if (log) sharedLog = log;
    InstallReloc(stage);
    InstallWaterGuard();
}

inline void LogStatus(FILE* log) {
    if (log) sharedLog = log;
    if (!relocLogged && relocMsg[0]) {
        relocLogged = true;
        LogLine(relocMsg);
    }
    if (!waterGuardLogged && waterGuardMsg[0]) {
        waterGuardLogged = true;
        LogLine(waterGuardMsg);
    }
}

} // namespace mvlhandlingreloc
