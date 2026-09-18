#pragma once
namespace mvlstinger {
// Shared by the game adapter and the regression fixture. Never dereference a
// segment until the adapter has checked its live pool slot and concrete type.
template<class Stinger, class Valid, class Destroy>
void ClearSegments(Stinger* s, Valid valid, Destroy destroy) {
    if (!s || !s->bIsDeployed) return;
    s->bIsDeployed = false; // Destructor/reentrant cleanup must become a no-op.
    for (auto& slot : s->pSpikes) {
        auto p = slot;
        slot = nullptr;
        if (!p) continue;
        for (auto& duplicate : s->pSpikes)
            if (duplicate == p) duplicate = nullptr;
        if (valid(p)) destroy(p);
    }
}
}
