#include "../stinger_cleanup_policy.h"
#include <cassert>
#include <cstdio>
struct Segment { bool live; int freed; };
struct State { bool bIsDeployed; Segment* pSpikes[12]; };
int main() {
    Segment valid{true,0}, dead{false,0};
    State state{true,{nullptr,&valid,&dead,&valid}};
    auto clear = [&] { mvlstinger::ClearSegments(&state,
        [](Segment* p){return p->live;},
        [&](Segment* p){assert(!state.bIsDeployed);assert(p->live);p->live=false;++p->freed;}); };
    clear(); clear();
    assert(valid.freed==1 && dead.freed==0 && !state.bIsDeployed);
    for (auto p:state.pSpikes) assert(!p);
    // Undeployed constructors can have garbage in their segment array.
    state.pSpikes[0]=reinterpret_cast<Segment*>(1);
    clear(); assert(state.pSpikes[0]==reinterpret_cast<Segment*>(1));
    state.bIsDeployed=true; state.pSpikes[0]=nullptr;
    valid.live=true;state.pSpikes[11]=&valid;
    clear();assert(valid.freed==2);
    mvlstinger::ClearSegments<State>(nullptr,[](Segment*){return false;},[](Segment*){assert(false);});
    puts("PASS: null, stale, duplicate, repeated cleanup, undeployed, redeploy");
}
