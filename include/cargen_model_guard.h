#pragma once

// Guard against CCarGenerator spawning non-vehicle models (e.g. stale MVL
// vehicle IDs saved in .b files whose model slot was later reused by a
// CSimpleModelInfo such as VegetationIPL).
//
// Root cause:
// CCarGenerator::DoInternalProcessing (0x5A71C0) remembers a previously rolled
// random vehicle as negative m_nModelId (-modelId). On save reload, if that
// slot is no longer a vehicle (e.g. VegetationIPL allocated a CSimpleModelInfo
// there and marked it LOADSTATE_LOADED), vanilla VC bypasses ChooseCarModel()
// and passes the non-vehicle ID directly into CAutomobile::CAutomobile(),
// reading out-of-bounds handling/wheel fields and crashing. Similarly, a fixed
// generator (m_nModelId >= 0) pointing at a null or non-vehicle slot crashes
// in CheckIfWithinRangeOfAnyPlayers (0x5A6D00) or DoInternalProcessing.
//
// Fix:
// Hook CCarGenerator::Process (0x5A7130) and CCarGenerator::DoInternalProcessing
// (0x5A71C0) via MinHook.x86.dll. Dynamically read the relocated
// CModelInfo::ms_modelInfoPtrs table (from 0x5A73D5) and ms_modelInfoCount
// (from 0x40B818). If a random generator (m_nModelId < -1) points at an invalid
// or non-vehicle model, reset m_nModelId to -1 so vanilla safely re-rolls a
// valid vehicle. If a fixed generator (m_nModelId >= 0) points at an invalid or
// non-vehicle model, skip spawning safely and log once.

#include "GameLogPath.h"
#include "game_vc/CBaseModelInfo.h"
#include "game_vc/CCarGenerator.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_set>

namespace cargenguard {

using CarGenVoidFn_t = void(__thiscall*)(CCarGenerator* self);

inline CarGenVoidFn_t origProcess = nullptr;
inline CarGenVoidFn_t origDoInternal = nullptr;
inline FILE* sharedLog = nullptr;
inline bool installed = false;
inline bool loggedInstall = false;
inline char installMsg[192] = {};
inline std::unordered_set<uintptr_t> loggedFixedGenerators;

inline void LogMsg(const char* text) {
    if (!text) return;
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

inline bool InspectModelSlot(int64_t modelId, int* outType) {
    if (outType) *outType = -999;

    // Read live relocated pointers directly from game code patched by MVL / limit adjusters.
    auto* const* const table = *reinterpret_cast<CBaseModelInfo* const* const*>(0x005A73D5);
    int count = *reinterpret_cast<const int*>(0x0040B818);
    if (!table) return false;
    if (count <= 0 || count > 1000000) count = 6500;

    if (modelId < 0 || modelId >= count) {
        if (outType) *outType = -2;
        return false;
    }

    const CBaseModelInfo* info = table[static_cast<size_t>(modelId)];
    if (!info) {
        if (outType) *outType = -1;
        return false;
    }

    const int type = static_cast<int>(info->m_nType);
    if (outType) *outType = type;
    return type == static_cast<int>(MODEL_INFO_VEHICLE);
}

// Returns true if the generator may proceed with spawning, false if it must be skipped.
inline bool SanitizeGenerator(CCarGenerator* self, const char* site) {
    if (!self) return true;
    const int32_t raw = self->m_nModelId;
    if (raw == -1) return true;

    if (raw < -1) {
        const int64_t mi = -static_cast<int64_t>(raw);
        int type = -999;
        if (!InspectModelSlot(mi, &type)) {
            char buf[224];
            std::snprintf(buf, sizeof(buf),
                "CarGenGuard[%s]: reset stale random generator %p modelId=%d (slot=%lld type=%d) "
                "at (%.1f, %.1f, %.1f) -> -1",
                site, static_cast<void*>(self), raw, static_cast<long long>(mi), type,
                self->m_vPos.x, self->m_vPos.y, self->m_vPos.z);
            LogMsg(buf);
            self->m_nModelId = -1;
        }
        return true;
    }

    // raw >= 0: fixed-model generator.
    int type = -999;
    if (!InspectModelSlot(static_cast<int64_t>(raw), &type)) {
        const uintptr_t key = reinterpret_cast<uintptr_t>(self);
        if (loggedFixedGenerators.insert(key).second) {
            char buf[224];
            std::snprintf(buf, sizeof(buf),
                "CarGenGuard[%s]: skipped invalid fixed generator %p modelId=%d (type=%d) "
                "at (%.1f, %.1f, %.1f)",
                site, static_cast<void*>(self), raw, type,
                self->m_vPos.x, self->m_vPos.y, self->m_vPos.z);
            LogMsg(buf);
        }
        return false;
    }
    return true;
}

inline void __fastcall HookedProcess(CCarGenerator* self, int /*edx*/) {
    if (self && self->m_nVehicleHandle == 0xFFFFFFFFu) {
        if (!SanitizeGenerator(self, "Process")) {
            return;
        }
    }
    if (origProcess) origProcess(self);
}

inline void __fastcall HookedDoInternalProcessing(CCarGenerator* self, int /*edx*/) {
    if (!SanitizeGenerator(self, "DoInternal")) {
        return;
    }
    if (origDoInternal) origDoInternal(self);
}

inline void SetStatus(const char* text) {
    if (!text) return;
    std::snprintf(installMsg, sizeof(installMsg), "%s", text);
    OutputDebugStringA(installMsg);
    OutputDebugStringA("\n");
}

inline void LogStatus(FILE* log) {
    if (log) sharedLog = log;
    if (loggedInstall || !installMsg[0]) return;
    loggedInstall = true;
    LogMsg(installMsg);
}

inline void Install(FILE* log = nullptr) {
    if (log) sharedLog = log;
    if (installed) return;

    static bool attempted = false;
    if (attempted) return;
    attempted = true;

    constexpr uintptr_t kProcessAddr = 0x005A7130;
    constexpr uintptr_t kDoInternalAddr = 0x005A71C0;

    // Retail VC 1.0 signatures:
    // 0x5A7130: 53 89 CB 83 7B 24 FF 75 2F
    // 0x5A71C0: 53 56 57 55 81 EC C0 00 00 00
    const unsigned char kProcHead[5] = {0x53, 0x89, 0xCB, 0x83, 0x7B};
    const unsigned char kProcBody[4] = {0x24, 0xFF, 0x75, 0x2F};
    const unsigned char kIntHead[5]  = {0x53, 0x56, 0x57, 0x55, 0x81};
    const unsigned char kIntBody[5]  = {0xEC, 0xC0, 0x00, 0x00, 0x00};

    const auto* pProc = reinterpret_cast<const unsigned char*>(kProcessAddr);
    const auto* pInt  = reinterpret_cast<const unsigned char*>(kDoInternalAddr);

    const bool procOk = ((std::memcmp(pProc, kProcHead, sizeof(kProcHead)) == 0) || pProc[0] == 0xE9)
                     && (std::memcmp(pProc + 5, kProcBody, sizeof(kProcBody)) == 0);
    const bool intOk  = ((std::memcmp(pInt, kIntHead, sizeof(kIntHead)) == 0) || pInt[0] == 0xE9)
                     && (std::memcmp(pInt + 5, kIntBody, sizeof(kIntBody)) == 0);
    if (!procOk || !intOk) {
        char buf[180];
        std::snprintf(buf, sizeof(buf),
            "CarGenGuard: unsupported VC 1.0 signature (procOk=%d intOk=%d); skipped.",
            int(procOk), int(intOk));
        SetStatus(buf);
        return;
    }

    HMODULE mh = GetModuleHandleA("MinHook.x86.dll");
    if (!mh) mh = LoadLibraryA("MinHook.x86.dll");
    if (!mh) {
        SetStatus("CarGenGuard: MinHook.x86.dll unavailable; skipped.");
        return;
    }

    using MHInit_t   = int(WINAPI*)();
    using MHCreate_t = int(WINAPI*)(void*, void*, void**);
    using MHEnable_t = int(WINAPI*)(void*);
    auto mhInit   = reinterpret_cast<MHInit_t>(GetProcAddress(mh, "MH_Initialize"));
    auto mhCreate = reinterpret_cast<MHCreate_t>(GetProcAddress(mh, "MH_CreateHook"));
    auto mhEnable = reinterpret_cast<MHEnable_t>(GetProcAddress(mh, "MH_EnableHook"));
    if (!mhInit || !mhCreate || !mhEnable) {
        SetStatus("CarGenGuard: MinHook exports missing; skipped.");
        return;
    }

    const int initStatus = mhInit();
    if (initStatus != 0 && initStatus != 1) {
        SetStatus("CarGenGuard: MH_Initialize failed; skipped.");
        return;
    }

    void* origP = nullptr;
    void* origI = nullptr;
    const int c1 = mhCreate(reinterpret_cast<void*>(kProcessAddr),
                            reinterpret_cast<void*>(&HookedProcess), &origP);
    const int c2 = mhCreate(reinterpret_cast<void*>(kDoInternalAddr),
                            reinterpret_cast<void*>(&HookedDoInternalProcessing), &origI);
    if (c1 != 0 || c2 != 0) {
        char buf[140];
        std::snprintf(buf, sizeof(buf), "CarGenGuard: MH_CreateHook failed (proc=%d int=%d).", c1, c2);
        SetStatus(buf);
        return;
    }

    const int e1 = mhEnable(reinterpret_cast<void*>(kProcessAddr));
    const int e2 = mhEnable(reinterpret_cast<void*>(kDoInternalAddr));
    if (e1 != 0 || e2 != 0) {
        char buf[140];
        std::snprintf(buf, sizeof(buf), "CarGenGuard: MH_EnableHook failed (proc=%d int=%d).", e1, e2);
        SetStatus(buf);
        return;
    }

    origProcess = reinterpret_cast<CarGenVoidFn_t>(origP);
    origDoInternal = reinterpret_cast<CarGenVoidFn_t>(origI);
    installed = true;
    SetStatus("CarGenGuard: hooked CCarGenerator::Process (0x5A7130) & DoInternalProcessing (0x5A71C0).");
}

} // namespace cargenguard
