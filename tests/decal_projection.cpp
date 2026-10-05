#include "../include/decal_projection.h"
#include <cassert>
#include <cmath>
#include <initializer_list>
using namespace decalprojection;
int main() {
    const Vec vertices[]={{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}};
    const Triangle triangles[]={{0,1,2,0},{0,2,3,0}};
    Vec r,u,n;
    for(float angle : {0.f,.5f,1.f,1.5f}) {
        assert(basis(triangles,2,vertices,4,{0,0,0},{10*std::sin(angle),0,10*std::cos(angle)},r,u,n));
        assert(std::abs(dot(r,r)-1)<1e-5f && std::abs(dot(u,u)-1)<1e-5f);
        assert(std::abs(dot(r,u))<1e-5f && n.z>.999f);
        // A 24 cm mark stays 24 cm even for a near-tangent incoming ray.
        assert(std::abs(std::sqrt(dot(mul(r,.24f),mul(r,.24f)))-.24f)<1e-5f);
    }
    assert(basis(triangles,2,vertices,4,{0,0,0},{0,0,-3},r,u,n) && n.z<-.999f);
    assert(!basis(triangles,2,vertices,4,{3,3,0},{0,0,3},r,u,n));
    assert(!basis(triangles,2,vertices,4,{0,0,.1f},{0,0,3},r,u,n));
    const Triangle invalid[]={{0,1,999,0}};
    assert(!basis(invalid,1,vertices,4,{0,0,0},{0,0,3},r,u,n));
    const Vec wall[]={{0,-1,-1},{0,1,-1},{0,1,1},{0,-1,1}};
    assert(basis(triangles,2,wall,4,{0,0,0},{2,0,0},r,u,n) && n.x>.999f);
}
