#include "GameLogPath.h"
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

// VC 1.0 retail + MVL 0.99D. All changes are process-local.
// MVL's final init write must not re-enable the native 1000/maxFPS check
// after the new WidescreenFix has bypassed it (Off writes maxFPS = 0).
namespace mvlwidescreen {
constexpr uintptr_t kBranch = 0x60047E;
constexpr uintptr_t kIdleCall = 0x6004A2;
constexpr uintptr_t kWriterRva = 0x7C73C;
constexpr uint16_t kOriginal = 0x1C74;
constexpr uint16_t kBypass = 0x1CEB;
constexpr uint16_t kMvl = 0x9090;
unsigned char* mvlModule = nullptr;
unsigned char* wideModule = nullptr;
size_t wideSize = 0;
void* notificationCookie = nullptr;
bool installed = false;
bool modernWide = false;
volatile LONG outcome = 0;
LONG loggedOutcome = -1;

bool ImageInfo(unsigned char* image, size_t& size) {
    if (!image) return false;
    const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < sizeof(IMAGE_DOS_HEADER) || dos->e_lfanew > 0x1000) return false;
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC || nt->FileHeader.NumberOfSections > 96) return false;
    size = nt->OptionalHeader.SizeOfImage;
    return size >= 0x1000 && size <= 0x10000000;
}

bool ContainsText(unsigned char* image, size_t size, const char* text) {
    const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    auto section = IMAGE_FIRST_SECTION(nt);
    const size_t length = strlen(text);
    for (unsigned n = 0; n < nt->FileHeader.NumberOfSections; ++n, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_READ) || (section->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        const size_t start = section->VirtualAddress, count = section->Misc.VirtualSize;
        if (start > size || count > size - start || count < length) continue;
        for (size_t i = 0; i <= count - length; ++i)
            if (!memcmp(image + start + i, text, length)) return true;
    }
    return false;
}

bool SupportedGame() {
    // Validate the native calculation and idle dispatch without depending on
    // the five bytes at 60048C (MVL fixframewait may hook those separately).
    const unsigned char prefix[] = {0x80,0x3D,0x55,0x96,0x86,0,0};
    const unsigned char calculation[] = {0xDB,0x05,0xEC,0x48,0x9B,0,0xD8,0x3D,0xA4,0x5E,0x6D,0};
    const unsigned char idle[] = {0x6A,1,0x6A,0x1A,0xDD,0xD8,0xE8};
    return !memcmp(reinterpret_cast<void*>(kBranch - sizeof(prefix)), prefix, sizeof(prefix)) &&
        !memcmp(reinterpret_cast<void*>(kBranch + 2), calculation, sizeof(calculation)) &&
        !memcmp(reinterpret_cast<void*>(0x60049C), idle, sizeof(idle));
}

bool WriteBytes(void* target, const void* bytes, size_t count) {
    DWORD protection;
    if (!VirtualProtect(target, count, PAGE_EXECUTE_READWRITE, &protection)) return false;
    if (count == 2 && !(reinterpret_cast<uintptr_t>(target) & 1))
        *static_cast<volatile uint16_t*>(target) = *static_cast<const uint16_t*>(bytes);
    else
        memcpy(target, bytes, count);
    FlushInstructionCache(GetCurrentProcess(), target, count);
    DWORD ignored;
    VirtualProtect(target, count, protection, &ignored);
    return true;
}

bool WideOwnsIdleCall() {
    if (!modernWide || *reinterpret_cast<unsigned char*>(kIdleCall) != 0xE8) return false;
    const auto target = kIdleCall + 5 + *reinterpret_cast<int32_t*>(kIdleCall + 1);
    const auto base = reinterpret_cast<uintptr_t>(wideModule);
    return target >= base && target - base < wideSize;
}

void RepairAfterWideMapped() {
    if (!installed || !modernWide || !SupportedGame()) return;
    const uint16_t current = *reinterpret_cast<volatile uint16_t*>(kBranch);
    if (current != kMvl) return;
    // If WSF has not initialized yet, restore its ORIGINAL search signature.
    // Do not install EB early: its constructor still searches for 74 1C.
    const uint16_t desired = WideOwnsIdleCall() ? kBypass : kOriginal;
    if (WriteBytes(reinterpret_cast<void*>(kBranch), &desired, sizeof(desired)))
        InterlockedExchange(&outcome, desired == kBypass ? 3 : 2);
    else InterlockedExchange(&outcome, -3);
}

void ObserveWide(unsigned char* module) {
    size_t size;
    if (!ImageInfo(module, size)) return;
    // These literals distinguish the new implementation from old ASIs.
    if (!ContainsText(module, size, "HudAspectRatioConstraint") ||
        !ContainsText(module, size, "74 ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? DF E0 80 E4 ? 80 FC ? 0F 85 ? ? ? ? 6A")) return;
    wideModule = module;
    wideSize = size;
    modernWide = true;
    RepairAfterWideMapped();
}

void __cdecl ApplyMvlWrite(uint32_t originalSi) {
    // Called synchronously at the exact MVL init instruction, not from an
    // idle/gameProcess event which the broken limiter can prevent entirely.
    const uint16_t current = *reinterpret_cast<volatile uint16_t*>(kBranch);
    uint16_t desired = static_cast<uint16_t>(originalSi);
    if (modernWide && SupportedGame()) {
        if (current != kOriginal && current != kBypass && current != kMvl) {
            InterlockedExchange(&outcome, -2); // another plugin owns this site
            return;
        }
        desired = current == kMvl ? (WideOwnsIdleCall() ? kBypass : kOriginal) : current;
    }
    if (current != desired && !WriteBytes(reinterpret_cast<void*>(kBranch), &desired, sizeof(desired))) {
        InterlockedExchange(&outcome, -3);
        return;
    }
    InterlockedExchange(&outcome, modernWide ? (desired == kBypass ? 3 : 2) : 1);
}

__declspec(naked) void MvlWriteHook() {
    __asm {
        pushfd
        pushad
        mov eax, esp
        sub esp, 528
        and esp, 0FFFFFFF0h
        mov [esp + 512], eax
        fxsave [esp]
        push esi
        call ApplyMvlWrite
        add esp, 4
        fxrstor [esp]
        mov esp, [esp + 512]
        popad
        popfd
        ret
    }
}

void ObserveMvl(unsigned char* module) {
    if (installed) return;
    size_t size;
    if (!ImageInfo(module, size) || size < kWriterRva + 9 || !SupportedGame()) return;
    const unsigned char writer[] = {0x66,0x89,0x35,0x7E,0x04,0x60,0,0x5E,0xC3};
    const unsigned char value[] = {0xBE,0x90,0x90,0,0};
    if (memcmp(module + kWriterRva, writer, sizeof(writer)) || memcmp(module + 0x7C5BF, value, sizeof(value))) {
        InterlockedExchange(&outcome, -1);
        return;
    }
    unsigned char hook[] = {0xE8,0,0,0,0,0x90,0x90};
    *reinterpret_cast<int32_t*>(hook + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&MvlWriteHook) -
        (reinterpret_cast<uintptr_t>(module) + kWriterRva + 5));
    if (!WriteBytes(module + kWriterRva, hook, sizeof(hook))) { InterlockedExchange(&outcome, -3); return; }
    mvlModule = module;
    installed = true;
    RepairAfterWideMapped(); // also supports MVLFixes loaded after MVL init
}

struct ModuleName { USHORT length, maximumLength; PWSTR buffer; };
struct LoadedModule { ULONG flags; const ModuleName* fullName; const ModuleName* baseName; PVOID base; ULONG size; };
template<size_t N>
bool IsName(const ModuleName* name, const wchar_t (&expected)[N]) {
    constexpr size_t count = N - 1;
    if (!name || !name->buffer || name->length != count * sizeof(wchar_t)) return false;
    for (size_t n = 0; n < count; ++n) {
        wchar_t letter = name->buffer[n];
        if (letter >= L'A' && letter <= L'Z') letter += L'a' - L'A';
        if (letter != expected[n]) return false;
    }
    return true;
}
void CALLBACK OnDllLoaded(ULONG reason, const LoadedModule* data, void*) {
    if (reason != 1 || !data || !data->baseName) return;
    // No module loading, imports from the newly mapped DLL, or file logging
    // under the loader lock. Only bounded validation and memory patches.
    if (IsName(data->baseName, L"vehmod_retail.dll")) ObserveMvl(static_cast<unsigned char*>(data->base));
    else if (IsName(data->baseName, L"gtavc.widescreenfix.asi")) ObserveWide(static_cast<unsigned char*>(data->base));
}

void Start() {
    if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) != 0x400000) return;
    if (!SupportedGame()) return;
    ObserveWide(reinterpret_cast<unsigned char*>(GetModuleHandleW(L"GTAVC.WidescreenFix.asi")));
    ObserveMvl(reinterpret_cast<unsigned char*>(GetModuleHandleW(L"vehmod_retail.dll")));
    if (!notificationCookie) {
        using Register = LONG(NTAPI*)(ULONG, decltype(&OnDllLoaded), void*, void**);
        auto reg = reinterpret_cast<Register>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification"));
        if (reg) reg(0, OnDllLoaded, nullptr, &notificationCookie);
    }
}

void Report() {
    const LONG status = InterlockedCompareExchange(&outcome, 0, 0);
    if (status == loggedOutcome) return;
    loggedOutcome = status;
    const wchar_t* path = GameLogPathW(L"MVLFixes_Widescreen.log");
    FILE* file = nullptr;
    if (!PluginLogWFopenS(&file, path, L"w") && file) {
        fprintf(file, "MVLFixes WidescreenFix compatibility\ninstalled=%d modern_wsf=%d status=%ld\n", installed, modernWide, status);
        fprintf(file, "status: 0=waiting, 1=MVL-only behavior, 2=preserved original pattern before WSF init, 3=preserved WSF bypass, -1=unsupported MVL, -2=unknown game branch, -3=write failed\n");
        if (SupportedGame()) fprintf(file, "branch=%04X maxFPS=%d\n", *reinterpret_cast<uint16_t*>(kBranch), *reinterpret_cast<int*>(0x9B48EC));
        fclose(file);
    }
}
}
