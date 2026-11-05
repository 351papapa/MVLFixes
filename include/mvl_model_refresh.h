#pragma once

#include "CStreaming.h"
#include "CWorld.h"
#include "GameLogPath.h"
#include "LogSwitch.h"
#include "CMenuManager.h"
#include "plugin.h"

#include <windows.h>
#include <cstdio>

namespace mvlmodelrefresh {

inline bool pending = false;
inline unsigned readyFrames = 0;
inline unsigned refreshCount = 0;
inline unsigned long long nextLogAttempt = 0;
inline FILE* logFile = nullptr;
inline unsigned lastGateMask = ~0u;

inline void Log(const char* message) {
    if (!logFile && GetTickCount64() >= nextLogAttempt) {
        fopen_s(&logFile, GameLogPath("MVLFixes_ModelRefresh.log"), "a");
        nextLogAttempt = GetTickCount64() + 5000;
    }
    if (logFile) {
        std::fprintf(logFile, "[%llu] ",
            static_cast<unsigned long long>(GetTickCount64()));
        std::fprintf(logFile, "%s\n", message);
        std::fflush(logFile);
    }
}

inline void Reset(const char* reason) {
    pending = true;
    readyFrames = 0;
    lastGateMask = ~0u;
    Log(reason);
}

inline unsigned WorldGateMask() {
    unsigned mask = 0;
    if (FrontEndMenuManager.m_bGameNotLoaded) mask |= 1u << 0;
    if (!CWorld::Players || !CWorld::Players[0].m_pPed) mask |= 1u << 1;
    if (CStreaming::ms_bLoadingBigModel) mask |= 1u << 2;
    if (CStreaming::ms_disableStreaming) mask |= 1u << 3;
    return mask;
}

inline bool WorldReady() {
    return WorldGateMask() == 0;
}

inline bool RegisterMvlModels() {
    HMODULE module = GetModuleHandleW(L"vehmod_retail.dll");
    if (!module) {
        Log("deferred: vehmod_retail.dll is not loaded");
        return false;
    }

    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        dos->e_lfanew > 0x1000) {
        Log("refused: invalid MVL image");
        return false;
    }
    const auto* nt =
        reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->OptionalHeader.SizeOfImage != 0x1F8000) {
        Log("refused: unsupported MVL image");
        return false;
    }

    // CMvlVehicle::RegisterModelInfos. It ignores the userpurge input value;
    // all state comes from MVL's archive and game model tables.
    using RegisterModelInfos = int(__cdecl*)();
    const auto registerModels =
        reinterpret_cast<RegisterModelInfos>(const_cast<unsigned char*>(base) + 0x7AE20);
    registerModels();

    // Restore mappings before consuming requests that may have been skipped
    // while the extended model slots were unavailable.
    CStreaming::LoadAllRequestedModels(false);
    ++refreshCount;

    char message[160];
    std::snprintf(message, sizeof(message),
        "restored MVL archive model slots after load (count=%u)", refreshCount);
    Log(message);
    return true;
}

inline void Install() {
    static bool installed = false;
    if (installed) return;
    installed = true;

    plugin::Events::restartGameEvent += [] {
        Reset("queued: game restart/save load");
    };

    // Drawing continues while a load overlay or a paused front-end is visible.
    // Checking here removes any dependency on the first gameplay input; the
    // one-shot refresh remains gated on a valid player, game and load state
    // through WorldReady().
    plugin::Events::drawingEvent.before += [] {
        if (!pending) return;
        if (!WorldReady()) {
            readyFrames = 0;
            const unsigned mask = WorldGateMask();
            if (mask != lastGateMask) {
                lastGateMask = mask;
                char message[160];
                std::snprintf(message, sizeof(message),
                    "deferred mask=%u gameNotLoaded=%d player=%d bigModel=%d disableStreaming=%d",
                    mask, (mask & (1u << 0)) != 0, (mask & (1u << 1)) != 0,
                    (mask & (1u << 2)) != 0, (mask & (1u << 3)) != 0);
                Log(message);
            }
            return;
        }
        if (++readyFrames < 2) return;
        if (RegisterMvlModels()) pending = false;
    };
}

} // namespace mvlmodelrefresh
