// SPDX-License-Identifier: AGPL-3.0-only
#include "decorative_stairs.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
int main(){
    using namespace DecorativeStairs;
    std::array<uint8_t,1024> alpha{};alpha.fill(255);
    assert(!eligible(0,32,32,alpha.data(),alpha.size()));
    assert(!eligible(5,32,32,alpha.data(),alpha.size()));
    assert(!eligible(1,31,32,alpha.data(),alpha.size()));
    alpha[4]=0;assert(!eligible(1,32,32,alpha.data(),alpha.size()));alpha[4]=255;
    for(unsigned side=1;side<=4;++side){
        assert(eligible(side,32,32,alpha.data(),alpha.size()));
        unsigned faces=0,tops=0;float topArea=0;
        assert(emit(side,[&](const Face& f){
            ++faces;bool horizontal=true;
            for(unsigned i=0;i<4;++i){
                const auto p=f.p[i];const auto uv=f.uv[i];
                assert(std::abs(p.x)<=16 && std::abs(p.y)<=16 && p.z>=baseZ && p.z<=maximum);
                assert(uv.u>=0 && uv.u<=1 && uv.v>=0 && uv.v<=1);
                horizontal&=p.z==f.p[0].z;
            }
            if(horizontal){
                ++tops;assert(f.shade==1.f);
                for(unsigned i=0;i<4;++i){
                    assert(std::abs(f.uv[i].u-(f.p[i].x+16)/32)<1e-5f);
                    assert(std::abs(f.uv[i].v-(f.p[i].y+16)/32)<1e-5f);
                }
                const auto a=f.p[1],b=f.p[0],d=f.p[3];
                topArea+=std::abs((a.x-b.x)*(d.y-b.y)-(a.y-b.y)*(d.x-b.x));
            }
        }));
        assert(faces==17 && tops==4 && topArea==1024.f);
    }
    assert(!emit(0,[](const Face&){assert(false);}));
    std::puts("Decorative stairs: four cardinal exact UVs, 4 treads/17 faces, shallow bounded relief, sparse frame rejected.");
}
