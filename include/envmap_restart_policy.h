#pragma once
#include <cstdint>
namespace mvlenvmap {
// VC MatFX stores two 24-byte effect slots before the aggregate effect type.
struct EffectSlot {
    uint32_t frame, texture, coefficient, alpha, unused, type;
};
static_assert(sizeof(EffectSlot) == 24);
inline unsigned Retire(EffectSlot* slots, uint32_t identity, unsigned pending) {
    if (!slots || !identity) return pending;
    for (unsigned i = 0; i < 2; ++i) {
        if (slots[i].type == 2 && slots[i].frame == identity) {
            slots[i].frame = 0;
            pending |= 1u << i;
        }
    }
    return pending;
}
inline unsigned Restore(EffectSlot* slots, uint32_t identity, unsigned pending) {
    if (!slots) return 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (!(pending & (1u << i))) continue;
        // A later explicit material edit takes precedence over our reset repair.
        if (slots[i].type != 2 || slots[i].frame) pending &= ~(1u << i);
        else if (identity) {
            slots[i].frame = identity;
            pending &= ~(1u << i);
        }
    }
    return pending;
}
}
