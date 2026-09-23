#include "envmap_restart_policy.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace mvlenvmap;
int main() {
    EffectSlot slots[2]={{0x1000,0x2000,0x3e51eb85,1,0,2},{0x3000,0x4000,0x3f800000,0,0,1}};
    auto original=slots[0];auto other=slots[1];
    auto pending=Retire(slots,0x1000,0);
    assert(pending==1 && !slots[0].frame && !memcmp(&slots[1],&other,sizeof other));
    assert(slots[0].texture==original.texture && slots[0].coefficient==original.coefficient && slots[0].alpha==1);
    assert(Retire(slots,0x1000,pending)==pending);
    assert(Restore(slots,0,pending)==pending && !slots[0].frame);
    auto cloned=slots[0];EffectSlot copy[2]={cloned,{}};
    assert(Restore(copy,0x5000,pending)==0 && copy[0].frame==0x5000);
    pending=Restore(slots,0x5000,pending);
    assert(!pending && slots[0].frame==0x5000);
    pending=Retire(slots,0x5000,pending);
    assert(pending==1 && Restore(slots,0x6000,pending)==0 && slots[0].frame==0x6000);
    slots[1]={0x6000,0x9000,123,0,0,2};pending=Retire(slots,0x6000,0);
    assert(pending==3);slots[0].frame=0x7777;
    assert(Restore(slots,0x8000,pending)==0 && slots[0].frame==0x7777 && slots[1].frame==0x8000);
    slots[0].frame=0;slots[0].type=1;
    assert(Restore(slots,0x8888,1)==0 && !slots[0].frame);
    assert(Retire(nullptr,1,0)==0 && Restore(nullptr,1,3)==0);
    puts("PASS: retire, repeat reset, absent replacement, clone, both slots, explicit custom edit, coefficient preservation");
}
