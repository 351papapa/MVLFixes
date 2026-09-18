#pragma once
#include <cstring>
#include <vector>
#include <cstdio>

// A name belongs to an RwFrame, not an RpAtomic. Keep a value copy before
// VC moves the atomic off that frame. RW's copy callback also covers MVL's
// RpAtomicClone path while its original DFF frame still exists.
namespace vehatomicnames {
struct Name { char text[24]; unsigned materialOwner; int tuningKey=-1, tuningLayout=-1; };
static int offset = -1;
static bool (*acceptName)(const char*) = nullptr;
static bool moveHookInstalled = false;
static unsigned captured = 0, recovered = 0;
static unsigned registrations = 0;
static unsigned rawClumps = 0;
static constexpr RwUInt32 pluginId = 0x564C4E4D;
static void (*rawObserver)(RpClump*) = nullptr;

static bool Stored(const Name& name) {
    return name.text[0] && memchr(name.text, 0, sizeof(name.text));
}

static bool Valid(const Name& name) {
    return name.text[0] && memchr(name.text, 0, sizeof(name.text)) &&
        acceptName && acceptName(name.text);
}
static bool RefreshOffset() {
#ifndef VEHLIGHTS_ATOMIC_NAMES_TEST
    // RW can be shut down and reattached during startup. Offsets from the
    // previous registry may now belong to MVL (0x5115), not this plugin.
    offset = RpAtomicGetPluginOffset(pluginId);
#endif
    return offset >= 0;
}

static Name* Data(void* object, int at) {
    return reinterpret_cast<Name*>(static_cast<unsigned char*>(object) + at);
}
static void Capture(Name& dest, const RpAtomic* atomic) {
    if (Stored(dest) || !atomic || !acceptName) return;
    dest = {};
    auto frame = RpAtomicGetFrame(atomic);
    if (!frame) return;
    const char* source = GetFrameNodeName(frame);
    // NodeName's VC allocation is 24 bytes. Never read beyond it, and do
    // not turn a truncated unrecognised name into another valid name.
    if (!source || !memchr(source, 0, sizeof(dest.text))) return;
    std::memcpy(dest.text, source, std::strlen(source) + 1);
    // Record ownership while the original hierarchy exists. A later tuning
    // replacement may reuse a light frame for an unrelated body mesh.
    int depth=0;
    for (auto f=frame; f && depth++<64; f=RwFrameGetParent(f)) {
        const char* n=GetFrameNodeName(f);
        if (n && (acceptName(n) || !strncmp(n,"siren_",6) ||
            !strncmp(n,"siren2_",7) || !strncmp(n,"engineon",8))) {
            dest.materialOwner=1;break;
        }
    }
    ++captured;
}
static bool AllowMaterialChange(RpAtomic* atomic) {
    if (!atomic || !RefreshOffset()) return true;
    const auto& name=*Data(atomic,offset);
    return !Stored(name) || name.materialOwner==1;
}
static const char* OriginalName(RpAtomic* atomic) {
    if (atomic && offset>=0) {
        const auto& name=*Data(atomic,offset);
        if (Stored(name)) return name.text;
    }
    auto frame=atomic?RpAtomicGetFrame(atomic):nullptr;
    return frame?GetFrameNodeName(frame):"";
}
static void* Construct(void* object, RwInt32 at, RwInt32) {
    *Data(object, at) = {};
    return object;
}
static void* Copy(void* dest, const void* source, RwInt32 at, RwInt32) {
    auto& name = *Data(dest, at);
    name = *Data(const_cast<void*>(source), at);
    Capture(name, static_cast<const RpAtomic*>(source));
    return dest;
}
static RpAtomic* CaptureAtomic(RpAtomic* atomic, void*) {
    if (offset >= 0) Capture(*Data(atomic, offset), atomic);
    return atomic;
}
// Preserve the semantic name in atomic metadata, then let the native
// component chooser handle this as its ordinary extra1 (including compRules).
static RpAtomic* TaxiExtraCB(RpAtomic* a,void* clump){
    auto f=RpAtomicGetFrame(a);const char* n=f?GetFrameNodeName(f):nullptr;
    if(n && strlen(n)==16 && !strncmp(n,"taxilight_extra",15) && n[15]>='1' && n[15]<='6'){
        char alias[]="extra1";alias[5]=n[15];
        // Check conflicts per slot, without disabling unrelated taxi extras.
        if(CClumpModelInfo::GetFrameFromName(static_cast<RpClump*>(clump),alias))return a;
        if(RefreshOffset())Capture(*Data(a,offset),a);
        strcpy_s(GetFrameNodeName(f),24,alias);
        CVehicleModelInfo::SetAtomicRendererCB(a,clump);
    }
    return a;
}
static void AliasTaxiExtra(RpClump* clump){
    if(!clump)return;
    // Two definitions of extra1 are ambiguous; preserve the authored model.

    RpClumpForAllAtomics(clump,TaxiExtraCB,clump);
}

static void CaptureClump(RpClump* clump) {
    if (clump && RefreshOffset()) {
        RpClumpForAllAtomics(clump, CaptureAtomic, nullptr);
        ++rawClumps;
    }
}
static RwObject* MoveObject(RwObject* object, void* parent) {
    if (RefreshOffset() && RwObjectGetType(object) == rpATOMIC)
        Capture(*Data(object, offset), reinterpret_cast<RpAtomic*>(object));
    // Exact original CVehicleModelInfo::MoveObjectsCB behaviour.
    RpAtomicSetFrame(reinterpret_cast<RpAtomic*>(object), static_cast<RwFrame*>(parent));
    return object;
}

struct RestoredFrame { RwFrame* parent; RwFrame* child; Name name; };
struct RestoreContext { std::vector<RestoredFrame> frames; };
static RpAtomic* RestoreAtomic(RpAtomic* atomic, void* data) {
    auto parent = RpAtomicGetFrame(atomic);
    if (offset < 0 || !parent) return atomic;
    const auto& name = *Data(atomic, offset);
    if (!Valid(name)) return atomic;
    const char* currentName = GetFrameNodeName(parent);
    if (currentName && std::strncmp(currentName, name.text, sizeof(name.text)) == 0)
        return atomic; // Original frame survived, or already restored.
    // A compensated geometry child already has its named emitter ancestor.
    for(auto f=RwFrameGetParent(parent);f;f=RwFrameGetParent(f))
        if(!strcmp(GetFrameNodeName(f),name.text))return atomic;
    auto& context = *static_cast<RestoreContext*>(data);
    RwFrame* child = nullptr;
    for (auto& item : context.frames)
        if (item.parent == parent && std::strcmp(item.name.text, name.text) == 0) {
            child = item.child;
            break;
        }
    if (!child) {
        child = RwFrameCreate();
        if (!child) return atomic;
        auto dest = GetFrameNodeName(child);
        if (!dest) { RwFrameDestroy(child); return atomic; }
        std::memcpy(dest, name.text, sizeof(name.text));
        // Identity is intentional: the atomic currently uses the collapsed
        // parent's coordinates. Reapplying its old DFF matrix moves the mesh.
        if (!RwFrameAddChild(parent, child)) { RwFrameDestroy(child); return atomic; }
        context.frames.push_back({parent, child, name});
    }
    RpAtomicSetFrame(atomic, child);
    ++recovered;
    return atomic;
}
static void Restore(RpClump* clump) {
    if (!clump || !RefreshOffset()) return;
    RestoreContext context;
    RpClumpForAllAtomics(clump, RestoreAtomic, &context);
    // Frames are owned by the vehicle clump. No model/vehicle pointers are
    // retained in a global map, so streaming and pool reuse need no cleanup.
}

#ifndef VEHLIGHTS_ATOMIC_NAMES_TEST
using MvlReadFn = RpClump* (__thiscall*)(void*);
static MvlReadFn mvlReadOriginal = nullptr;
static RpClump* __fastcall ReadMvlClump(void* stream, void*) {
    RpClump* clump = mvlReadOriginal(stream);
    CaptureClump(clump);
    if (clump && rawObserver) rawObserver(clump);
    AliasTaxiExtra(clump);
    return clump;
}
static void InstallMvlReader(unsigned char* module=nullptr) {
    if (mvlReadOriginal) return;
    if (!module) module = reinterpret_cast<unsigned char*>(GetModuleHandleA("vehmod_retail.dll"));
    if (!module) return;
    auto site = module + 0x75220;
    const unsigned char expected[] = {0x55,0x8B,0xEC,0x6A,0xFF};
    if (memcmp(site,expected,5) || module[0x810E3] != 0xE8) return;
    int32_t callRelative;
    memcpy(&callRelative,module+0x810E4,4);
    if (module+0x810E8+callRelative != site) return;
    auto trampoline = static_cast<unsigned char*>(VirtualAlloc(nullptr,16,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if (!trampoline) return;
    memcpy(trampoline,site,5);trampoline[5]=0xE9;
    int32_t relative=static_cast<int32_t>(reinterpret_cast<uintptr_t>(site+5)-reinterpret_cast<uintptr_t>(trampoline+10));
    memcpy(trampoline+6,&relative,4);
    DWORD old;
    if (!VirtualProtect(trampoline,16,PAGE_EXECUTE_READ,&old)) {VirtualFree(trampoline,0,MEM_RELEASE);return;}
    FlushInstructionCache(GetCurrentProcess(),trampoline,16);
    if (!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) {VirtualFree(trampoline,0,MEM_RELEASE);return;}
    mvlReadOriginal=reinterpret_cast<MvlReadFn>(trampoline);
    unsigned char patch[5]={0xE9};
    relative=static_cast<int32_t>(reinterpret_cast<uintptr_t>(ReadMvlClump)-reinterpret_cast<uintptr_t>(site+5));
    memcpy(patch+1,&relative,4);memcpy(site,patch,5);
    FlushInstructionCache(GetCurrentProcess(),site,5);
    DWORD unused;VirtualProtect(site,5,old,&unused);
}
static void Install(bool (*predicate)(const char*)) {
    acceptName = predicate;
    // Called during attachRwPluginsEvent, before RW creates its object pools.
    // Do not use a process-lifetime 'installed' flag: RW may attach again.
    offset = RpAtomicGetPluginOffset(pluginId);
    if (offset < 0) {
        offset = RpAtomicRegisterPlugin(sizeof(Name), pluginId, Construct, nullptr, Copy);
        if (offset >= 0) ++registrations;
    }
    if (offset < 0) return;
    InstallMvlReader();
    auto site = reinterpret_cast<unsigned char*>(0x57A640);
    const unsigned char expected[] = {0x8B,0x44,0x24,0x08,0x53,0x8B,0x5C,0x24,0x08,
        0x50,0x53,0xE8,0x70,0x7D,0x0C,0x00,0x89,0xD8,0x59,0x59,0x5B,0xC3};
    if (site[0] == 0xE9) {
        int32_t relative;
        std::memcpy(&relative, site + 1, 4);
        moveHookInstalled = site + 5 + relative == reinterpret_cast<unsigned char*>(MoveObject);
        return;
    }
    if (std::memcmp(site, expected, sizeof(expected))) return;
    DWORD old = 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    unsigned char patch[5] = {0xE9};
    int32_t relative = static_cast<int32_t>(reinterpret_cast<uintptr_t>(MoveObject) -
        reinterpret_cast<uintptr_t>(site) - 5);
    std::memcpy(patch + 1, &relative, 4);
    std::memcpy(site, patch, sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(patch));
    DWORD unused;
    VirtualProtect(site, 5, old, &unused);
    moveHookInstalled = true;
}
static void LogStatus(FILE* log) {
    static unsigned lastCaptured = ~0u, lastRecovered = ~0u;
    if (!log || (lastCaptured == captured && lastRecovered == recovered)) return;
    RefreshOffset();
    std::fprintf(log, "Atomic names v3: offset=%d registrations=%u collapseCapture=%d rawReader=%d rawClumps=%u captured=%u recovered=%u\n",
        offset, registrations, moveHookInstalled, mvlReadOriginal != nullptr, rawClumps, captured, recovered);
    std::fflush(log);
    lastCaptured = captured; lastRecovered = recovered;
}
#endif
}
