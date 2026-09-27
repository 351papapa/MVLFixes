#define ENVMAP_TEST
#include "../include/envmap_frame.h"
#include <cstdlib>
using namespace mvlenv;
static unsigned calls;
static void require(bool ok) { if(!ok) std::abort(); }
static void* __cdecl FakeSetter(void* material,void* frame) {
  ++calls; const U fx=at<U>(reinterpret_cast<U>(material)+28);
  at<U>(fx)=reinterpret_cast<U>(frame);return material;
}
int main() {
  static_assert(sizeof(U)==4,"Test the x86 runtime layout");
  alignas(4) unsigned char material[32]{},fx[52]{};
  for(unsigned i=0;i<sizeof(fx);++i) fx[i]=static_cast<unsigned char>(i*7);
  at<U>(reinterpret_cast<U>(material)+28)=reinterpret_cast<U>(fx);
  at<U>(reinterpret_cast<U>(material))=0x12345678;
  at<unsigned>(reinterpret_cast<U>(material)+4)=0xFF34AABB;
  setFrame=FakeSetter;
  Context context{0x18145650,28,4794,0};
  for(unsigned effect=0;effect<=6;++effect) {
    at<unsigned>(reinterpret_cast<U>(fx)+48)=effect;
    at<U>(reinterpret_cast<U>(fx))=0x7777DDDD; // Intentionally inaccessible.
    unsigned char original[52]; std::memcpy(original,fx,52);
    const unsigned before=calls;
    Material(material,&context);
    require(calls-before==(effect==2?1u:0u));
    require(at<U>(reinterpret_cast<U>(fx))==(effect==2?context.frame:0x7777DDDD));
    require(!std::memcmp(original+4,fx+4,48));
    require(at<U>(reinterpret_cast<U>(material))==0x12345678);
    require(at<unsigned>(reinterpret_cast<U>(material)+4)==0xFF34AABB);
  }
  at<unsigned>(reinterpret_cast<U>(fx)+48)=2;
  at<U>(reinterpret_cast<U>(fx))=context.frame;
  const auto before=calls;Material(material,&context);require(calls==before);
  at<U>(reinterpret_cast<U>(material)+28)=0;Material(material,&context);require(calls==before);
  require(context.changed==1);
  std::puts("PASS: invalid frame replaced without dereference; texture/color/MatFX payload unchanged; unrelated effects and current/null data untouched.");
}
