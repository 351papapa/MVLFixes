#pragma once
#include "plugin.h"
#include "GameLogPath.h"
#include "envmap_restart_policy.h"
#include <cstdio>
#include <cstring>
#include <unordered_map>
namespace mvlenvmap {
struct MaterialState {
    RpMaterial* prev;
    RpMaterial* next;
    unsigned pending;
};
inline int offset = -1;
inline RpMaterial* head = nullptr;
inline bool hooksInstalled = false;
inline unsigned resets = 0, detached = 0, restored = 0;
inline constexpr RwUInt32 pluginId = 0x4D564546;
inline constexpr RwUInt32 framePluginId = 0x4D564547;
inline std::unordered_map<uint32_t, bool> frames;
inline MaterialState& State(void* object, int at) {
    return *reinterpret_cast<MaterialState*>(static_cast<unsigned char*>(object) + at);
}
inline void Log(const char* message) {
    FILE* f = nullptr;
    if (!PluginLogFopenS(&f, GameLogPath("MVLFixes_EnvMap.log"), "a") && f) {
        fprintf(f, "tick=%lu %s offset=%d resets=%u detached=%u restored=%u identity=%p\n",
            GetTickCount(), message, offset, resets, detached, restored,
            *reinterpret_cast<void**>(0x77EF78));
        fclose(f);
    }
}
inline void* Construct(void* object, RwInt32 at, RwInt32) {
    auto material = static_cast<RpMaterial*>(object);
    State(object, at) = {nullptr, head, 0};
    if (head) State(head, at).prev = material;
    head = material;
    return object;
}
inline void* Destroy(void* object, RwInt32 at, RwInt32) {
    auto& s = State(object, at);
    if (s.prev) State(s.prev, at).next = s.next;
    else head = s.next;
    if (s.next) State(s.next, at).prev = s.prev;
    s = {};
    return object;
}
inline void* Copy(void* dest, const void* source, RwInt32 at, RwInt32) {
    // Constructors already linked dest. Never copy intrusive list links.
    State(dest, at).pending = State(const_cast<void*>(source), at).pending;
    return dest;
}
inline EffectSlot* Effects(RpMaterial* material) {
    const auto at = *reinterpret_cast<int*>(0x7876CC);
    return *reinterpret_cast<EffectSlot**>(reinterpret_cast<unsigned char*>(material) + at);
}
inline void DetachFrame(uint32_t frame) {
    for (auto material = head; material; material = State(material, offset).next) {
        auto& s = State(material, offset);
        auto old = s.pending;
        s.pending = Retire(Effects(material), frame, s.pending);
        if (s.pending != old) ++detached;
    }
}
inline void* FrameConstruct(void* object, RwInt32, RwInt32) {
    frames[reinterpret_cast<uint32_t>(object)] = false;
    return object;
}
inline void* FrameDestroy(void* object, RwInt32, RwInt32) {
    const auto frame = reinterpret_cast<uint32_t>(object);
    auto it = frames.find(frame);
    if (it != frames.end()) {
        if (it->second && offset >= 0) {
            auto old = detached;
            DetachFrame(frame);
            if (detached != old) Log("FRAME destroyed: detached material references before memory reuse");
        }
        frames.erase(it);
    }
    return object;
}
inline void WatchMaterial(RpMaterial* material) {
    auto slots = Effects(material);
    if (!slots) return;
    for (unsigned i = 0; i < 2; ++i) {
        if (slots[i].type != 2 || !slots[i].frame) continue;
        auto it = frames.find(slots[i].frame);
        if (it != frames.end()) it->second = true;
        else {
            // A material may outlive the model/frame it was initially bound to.
            // Membership is checked without dereferencing stale frame memory.
            slots[i].frame = 0;
            State(material, offset).pending |= 1u << i;
            ++detached;
            if (detached == 1) Log("INVALID frame binding retired using frame lifetime registry");
        }
    }
}
inline void BeforeRestart() {
    if (offset < 0) return;
    ++resets;
    restored = detached = 0;
    // Include cached and currently invisible models before the world is cleared.
    for (auto material = head; material; material = State(material, offset).next)
        WatchMaterial(material);
    Log("BEFORE restart: cached material frame references watched");
}
inline void BeforeShutdown() {
    if (offset < 0) return;
    ++resets;
    restored = detached = 0;
    const auto identity = *reinterpret_cast<uint32_t*>(0x77EF78);
    DetachFrame(identity);
    Log("BEFORE shutdown: retired shared frame bindings cleared");
}
inline void BeforeRender(void* instance, int, int, RwTexture*, RwTexture*) {
    if (offset < 0 || !instance) return;
    auto material = *reinterpret_cast<RpMaterial**>(static_cast<unsigned char*>(instance) + 16);
    WatchMaterial(material);
    auto& s = State(material, offset);
    if (!s.pending) return;
    auto slots = Effects(material);
    auto identity = *reinterpret_cast<uint32_t*>(0x77EF78);
    if (frames.find(identity) == frames.end()) identity = 0;
    bool rebound = false;
    if (slots && identity) {
        for (unsigned i = 0; i < 2; ++i)
            rebound |= (s.pending & (1u << i)) && slots[i].type == 2 && !slots[i].frame;
    }
    s.pending = Restore(slots, identity, s.pending);
    if (rebound && ++restored == 1) Log("FIRST render: rebound retained material to new shared frame");
}
inline void Install() {
    if (!hooksInstalled) {
        const unsigned char shutdown[] = {0xE8,0x28,0x41,0x0D,0x00};
        const unsigned char env[] = {0xE8,0x13,0xE9,0xFF,0xFF};
        const unsigned char bumpEnv[] = {0xE8,0x1E,0xF4,0xFF,0xFF};
        const unsigned char restart[] = {0xE8,0x07,0x86,0xF8,0xFF};
        if (memcmp(reinterpret_cast<void*>(0x4A4AA3), shutdown, 5) ||
            memcmp(reinterpret_cast<void*>(0x6765C8), env, 5) ||
            memcmp(reinterpret_cast<void*>(0x675ABD), bumpEnv, 5) ||
            memcmp(reinterpret_cast<void*>(0x4A47F4), restart, 5)) {
            Log("UNSUPPORTED callsite signature; no environment repair installed");
            return;
        }
    }
    offset = _rwPluginRegistryGetPluginOffset(reinterpret_cast<RwPluginRegistry*>(0x6DDCC0), pluginId);
    if (offset < 0) {
        head = nullptr;
        offset = RpMaterialRegisterPlugin(sizeof(MaterialState), pluginId, Construct, Destroy, Copy);
    }
    if (offset < 0) { Log("FAILED material plugin registration"); return; }
    auto frameOffset = _rwPluginRegistryGetPluginOffset(reinterpret_cast<RwPluginRegistry*>(0x6DD638), framePluginId);
    if (frameOffset < 0) {
        frames.clear();
        frameOffset = RwFrameRegisterPlugin(0, framePluginId, FrameConstruct, FrameDestroy, nullptr);
    }
    if (frameOffset < 0) { offset = -1; Log("FAILED frame plugin registration"); return; }
    if (!hooksInstalled) {
        static plugin::CdeclEvent<plugin::AddressList<0x4A4AA3, plugin::H_CALL>,
            plugin::PRIORITY_BEFORE, plugin::ArgPickNone, int()> shutdown;
        static plugin::CdeclEvent<plugin::AddressList<0x6765C8, plugin::H_CALL, 0x675ABD, plugin::H_CALL>,
            plugin::PRIORITY_BEFORE, plugin::DefaultArgs,
            int(void*, int, int, RwTexture*, RwTexture*)> render;
        shutdown += BeforeShutdown;
        render += BeforeRender;
        static plugin::CdeclEvent<plugin::AddressList<0x4A47F4, plugin::H_CALL>,
            plugin::PRIORITY_BEFORE, plugin::ArgPickNone, void()> restart;
        restart += BeforeRestart;
        hooksInstalled = true;
    }
    Log("INSTALLED: shared environment frame lifecycle repair");
}
}
