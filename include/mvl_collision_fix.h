#pragma once

#include "GameLogPath.h"
#include "LogSwitch.h"
#include "plugin.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

// MVL 0.98e bug in its CCollision::ProcessColModels replacement.
//
// While filtering model B's spheres against model A's bounding box, MVL writes
// the transformed B sphere to [ebp-0xE8], then accidentally passes the A
// sphere table and B's own bounding box to TestBoxSphereOverlap. For a ped
// colliding with a vehicle, most vehicle body spheres are therefore discarded.
// The result is partial triangle-only contact: peds pass through, or catch on
// the sparse shell and end up inside the vehicle.
//
// Install redirects game 0x410970 to a wrapper that records model A, then fixes
// only the buggy B-sphere argument setup inside MVL at RVA 0x6C239.

extern "C" {
inline void* mvlfix_collision_model_a = nullptr;
inline void* mvlfix_collision_test_box_sphere = nullptr;
inline void* mvlfix_collision_resume = nullptr;
}

namespace mvlcollision {

using MvlProcessColModels = int(__cdecl*)(
    void*, void*, void*, void*, void*, void*, float*);

inline MvlProcessColModels mvlProcessColModels = nullptr;
inline bool installed = false;
inline unsigned rejectedReports = 0;

inline void Log(const char* message) {
    FILE* file = nullptr;
    if (!PluginLogFopenS(&file, GameLogPath("MVLFixes_Collision.log"), "a") && file) {
        std::fprintf(file, "%s\n", message);
        std::fclose(file);
    }
}

inline int __cdecl ProcessColModelsFixed(
    void* matrixA,
    void* modelA,
    void* matrixB,
    void* modelB,
    void* spherePoints,
    void* linePoints,
    float* lineDists) {
    // The corrected MVL instruction sequence reads this while filtering B
    // spheres. VC processes collision on the game thread.
    mvlfix_collision_model_a = modelA;
    return mvlProcessColModels(
        matrixA, modelA, matrixB, modelB, spherePoints, linePoints, lineDists);
}

// Entered by a five-byte jump at MVL RVA 0x6C239. The original block has just
// pushed and called TransformPoint, so clean those three arguments first.
// Then use the transformed B sphere, its radius and model A's bounding box.
// The original TestBoxSphereOverlap returns with AL and resumes at 0x6C252.
inline void __declspec(naked) BSphereFilterFixed() {
    __asm {
        add esp, 0Ch
        mov ecx, ebp
        sub ecx, 0E8h

        mov eax, dword ptr [mvlfix_collision_model_a]
        lea edx, [eax + 10h]

        mov eax, dword ptr [edi + 34h]
        movss xmm1, dword ptr [eax + ebx + 0Ch]

        push dword ptr [mvlfix_collision_resume]
        call dword ptr [mvlfix_collision_test_box_sphere]
        ret
    }
}

inline bool JumpTargets(const unsigned char* site, const void* target) {
    if (!site || site[0] != 0xE9) return false;
    int32_t displacement = 0;
    std::memcpy(&displacement, site + 1, sizeof(displacement));
    const auto actual =
        reinterpret_cast<uintptr_t>(site) + 5 + static_cast<intptr_t>(displacement);
    return actual == reinterpret_cast<uintptr_t>(target);
}

inline void Install() {
    if (installed) return;
    HMODULE module = GetModuleHandleW(L"vehmod_retail.dll");
    if (!module) return;

    auto* base = reinterpret_cast<unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        dos->e_lfanew > 0x1000) {
        return;
    }
    const auto* nt =
        reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->OptionalHeader.SizeOfImage != 0x1F8000) {
        return;
    }

    auto* gameEntry = reinterpret_cast<unsigned char*>(0x410970);
    auto* mvlEntry = base + 0x6C720;
    auto* bugSite = base + 0x6C239;
    unsigned char expectedBug[] = {
        0xF3, 0x0F, 0x10, 0x8B, 0x00, 0x00, 0x00, 0x00,
        0x8D, 0x8B, 0x00, 0x00, 0x00, 0x00, 0x83, 0xC4,
        0x0C, 0x8D, 0x57, 0x10, 0xE8, 0x9E, 0xFB, 0xFF, 0xFF
    };
    // Windows relocates both absolute addresses when loading the MVL DLL.
    const auto sphereTable = reinterpret_cast<std::uint32_t>(base + 0x1D2070);
    const auto sphereRadius = sphereTable + 0x0C;
    std::memcpy(expectedBug + 4, &sphereRadius, sizeof(sphereRadius));
    std::memcpy(expectedBug + 10, &sphereTable, sizeof(sphereTable));
    if (std::memcmp(bugSite, expectedBug, sizeof(expectedBug)) != 0) {
        if (rejectedReports++ == 0)
            Log("refused: MVL B-sphere filter signature mismatch");
        return;
    }

    const bool alreadyPatched = JumpTargets(gameEntry, &ProcessColModelsFixed);
    if (!alreadyPatched && !JumpTargets(gameEntry, mvlEntry)) {
        if (rejectedReports++ == 0)
            Log("refused: game CCollision entry is not the expected MVL jump");
        return;
    }

    mvlProcessColModels =
        reinterpret_cast<MvlProcessColModels>(mvlEntry);
    mvlfix_collision_test_box_sphere = base + 0x6BDF0;
    mvlfix_collision_resume = base + 0x6C252;

    DWORD gameOld = 0;
    DWORD bugOld = 0;
    if (!alreadyPatched) {
        if (!VirtualProtect(gameEntry, 5, PAGE_EXECUTE_READWRITE, &gameOld)) {
            Log("refused: could not protect game CCollision entry");
            return;
        }
        const int32_t gameRelative = static_cast<int32_t>(
            reinterpret_cast<uintptr_t>(&ProcessColModelsFixed) -
            reinterpret_cast<uintptr_t>(gameEntry + 5));
        gameEntry[0] = 0xE9;
        std::memcpy(gameEntry + 1, &gameRelative, sizeof(gameRelative));
        FlushInstructionCache(GetCurrentProcess(), gameEntry, 5);
        DWORD ignored = 0;
        VirtualProtect(gameEntry, 5, gameOld, &ignored);
    }

    if (!VirtualProtect(bugSite, 5, PAGE_EXECUTE_READWRITE, &bugOld)) {
        if (!alreadyPatched) {
            VirtualProtect(gameEntry, 5, PAGE_EXECUTE_READWRITE, &bugOld);
            const int32_t restoreRelative = static_cast<int32_t>(
                reinterpret_cast<uintptr_t>(mvlEntry) -
                reinterpret_cast<uintptr_t>(gameEntry + 5));
            gameEntry[0] = 0xE9;
            std::memcpy(gameEntry + 1, &restoreRelative, sizeof(restoreRelative));
            FlushInstructionCache(GetCurrentProcess(), gameEntry, 5);
            VirtualProtect(gameEntry, 5, gameOld, &bugOld);
        }
        Log("refused: could not protect MVL B-sphere filter");
        return;
    }
    const int32_t bugRelative = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&BSphereFilterFixed) -
        reinterpret_cast<uintptr_t>(bugSite + 5));
    bugSite[0] = 0xE9;
    std::memcpy(bugSite + 1, &bugRelative, sizeof(bugRelative));
    FlushInstructionCache(GetCurrentProcess(), bugSite, 5);
    DWORD ignored = 0;
    VirtualProtect(bugSite, 5, bugOld, &ignored);

    installed = true;
    char message[192];
    std::snprintf(message, sizeof(message),
        "installed: game=0x410970 MVL=%p filter=%08lX", mvlEntry,
        static_cast<unsigned long>(
            reinterpret_cast<uintptr_t>(&BSphereFilterFixed)));
    Log(message);
}

} // namespace mvlcollision
