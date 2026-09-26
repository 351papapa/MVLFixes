#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

static_assert(sizeof(void*) == 4, "Vice City requires x86");
extern "C" __declspec(dllexport) volatile LONG RiotAnimFixCleared = 0;

// ClearWaitState only faded RIOT associations; UpdateBlend deletes them only
// when bit 4 is set. Keep the original destructor/callback path, including MVL.
extern "C" __declspec(naked) void RiotFadeAndDelete() {
    __asm {
        pushfd
        or word ptr [esi + 2Eh], 4
        mov dword ptr [esi + 1Ch], 0C47A0000h
        lock inc dword ptr [RiotAnimFixCleared]
        popfd
        ret
    }
}

static const unsigned char kOriginal[] = {0xC7, 0x46, 0x1C, 0x00, 0x00, 0x7A, 0xC4};
static bool Matches(const unsigned char* bytes) {
    return std::memcmp(bytes, kOriginal, sizeof(kOriginal)) == 0;
}

#ifndef RIOT_ANIM_FIX_TEST
static LONG attempted = 0;
static void Log(const char* message) {
    char path[MAX_PATH];
    if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) return;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return;
    *slash = 0;
    if (strcat_s(path, "\\rtx-remix\\logs\\MVLFixes_Riot.log")) return;
    FILE* file = nullptr;
    if (!fopen_s(&file, path, "a") && file) {
        std::fprintf(file, "tick=%lu %s\n", GetTickCount(), message);
        std::fclose(file);
    }
}

extern "C" void MVLFixes_InstallRiot() {
    if (InterlockedCompareExchange(&attempted, 1, 0)) return;
    auto base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<uintptr_t>(base) != 0x400000) return;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage < 0x100000) return;
    auto site = base + 0xF329B;
    // Check the RIOT branch as well as the exact seven displaced bytes.
    const unsigned char branch[] = {0x68, 0xC4, 0x1E, 0x69, 0x00, 0x8B, 0x73, 0x4C};
    if (!Matches(site) || std::memcmp(base + 0xF3252, branch, sizeof(branch))) {
        Log("REFUSED: unsupported ClearWaitState code or competing hook");
        return;
    }
    unsigned char patch[7] = {0xE8, 0, 0, 0, 0, 0x90, 0x90};
    const uint32_t displacement = reinterpret_cast<uintptr_t>(&RiotFadeAndDelete)
        - (reinterpret_cast<uintptr_t>(site) + 5);
    std::memcpy(patch + 1, &displacement, sizeof(displacement));
    DWORD protection;
    if (!VirtualProtect(site, sizeof(patch), PAGE_EXECUTE_READWRITE, &protection)) {
        Log("REFUSED: VirtualProtect failed");
        return;
    }
    std::memcpy(site, patch, sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(patch));
    DWORD ignored;
    VirtualProtect(site, sizeof(patch), protection, &ignored);
    Log("INSTALLED: Riot ClearWaitState marks fading associations for deletion (0x4F329B)");
}

#else
int main() {
    alignas(4) unsigned char association[60] = {};
    const unsigned short inputs[] = {0x001B, 0x001F, 0x0001, 0xFFFF};
    for (auto flags : inputs) {
        *reinterpret_cast<unsigned short*>(association + 0x2E) = flags;
        unsigned long before, after;
        unsigned char* target = association;
        __asm {
            push esi
            mov esi, target
            stc
            pushfd
            pop before
            call RiotFadeAndDelete
            pushfd
            pop after
            pop esi
        }
        if (*reinterpret_cast<unsigned short*>(association + 0x2E) != (flags | 4)) return 1;
        if (*reinterpret_cast<float*>(association + 0x1C) != -1000.0f) return 2;
        if ((before & 0xCD5) != (after & 0xCD5)) return 3;
    }
    auto count = RiotAnimFixCleared;
    unsigned char changed[7];
    std::memcpy(changed, kOriginal, 7);
    changed[6] ^= 1;
    if (count != 4 || !Matches(kOriginal) || Matches(changed)) return 4;
    std::puts("PASS: deletion flag, original fade rate, EFLAGS, counter and signature rejection");
    return 0;
}
#endif
