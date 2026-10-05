#pragma once
#include <cmath>
#include <cstdint>

namespace decalprojection {
struct Vec { float x,y,z; };
inline Vec sub(Vec a,Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec mul(Vec a,float s) { return {a.x*s,a.y*s,a.z*s}; }
inline float dot(Vec a,Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec cross(Vec a,Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline bool unit(Vec& v) {
    const float length=std::sqrt(dot(v,v));
    if(!std::isfinite(length) || length<1e-6f)return false;
    v=mul(v,1.f/length);return true;
}
struct Triangle { uint16_t a,b,c,material; };
inline bool basis(const Triangle* triangles,int count,const Vec* vertices,int vertexCount,
    Vec hit,Vec source,Vec& right,Vec& up,Vec& normal) {
    if(!triangles || !vertices || count<=0 || count>200000 || vertexCount<=0 || vertexCount>65536)return false;
    float best=.025f;bool found=false;
    for(int i=0;i<count;++i) {
        const auto& t=triangles[i];
        if(t.a>=vertexCount || t.b>=vertexCount || t.c>=vertexCount)continue;
        const Vec a=vertices[t.a], ab=sub(vertices[t.b],a), ac=sub(vertices[t.c],a), ah=sub(hit,a);
        Vec n=cross(ab,ac);if(!unit(n))continue;
        const float distance=std::abs(dot(ah,n));if(distance>best)continue;
        const float aa=dot(ab,ab),bb=dot(ac,ac),abac=dot(ab,ac),denom=aa*bb-abac*abac;
        if(denom<1e-12f)continue;
        const float u=(dot(ah,ab)*bb-dot(ah,ac)*abac)/denom;
        const float v=(dot(ah,ac)*aa-dot(ah,ab)*abac)/denom;
        if(u<-.001f || v<-.001f || u+v>1.001f)continue;
        if(dot(n,sub(source,hit))<0)n=mul(n,-1);
        normal=n;best=distance;found=true;
    }
    if(!found)return false;
    right=cross(std::abs(normal.z)<.9f?Vec{0,0,1}:Vec{0,1,0},normal);
    if(!unit(right))return false;
    up=cross(normal,right);return unit(up);
}
}
