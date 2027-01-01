// SPDX-License-Identifier: AGPL-3.0-only
#include "character_hair.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace CharacterHair;
using namespace CharacterModel;

static std::vector<Face> capture(Profile p, Mask mask=allParts) {
    std::vector<Face> result;
    CharacterHair::emit(p,mask,[&](const Face &f){result.push_back(f);});
    return result;
}
static void equalFaces(const std::vector<Face> &a,const std::vector<Face> &b) {
    assert(a.size()==b.size());
    for (size_t n=0;n<a.size();++n) {
        assert(a[n].part==b[n].part && a[n].side==b[n].side && a[n].shade==b[n].shade);
        for (unsigned i=0;i<4;++i) {
            assert(a[n].p[i].x==b[n].p[i].x && a[n].p[i].y==b[n].p[i].y &&
                   a[n].p[i].z==b[n].p[i].z);
            assert(a[n].uv[i].u==b[n].uv[i].u && a[n].uv[i].v==b[n].uv[i].v);
        }
    }
}
int main() {
    for (unsigned s=0;s<4;++s) {
        assert(coffeehouseSource(coffeehouseFrames[s],32,32,s));
        assert(!coffeehouseSource(coffeehouseFrames[s],32,32,(s+1)%4));
        assert(!coffeehouseSource(coffeehouseFrames[s],64,32,s));
        assert(!coffeehouseSource(coffeehouseFrames[s],32,32,4));
    }
    assert(!coffeehouseSource(0,32,32,0));
    assert(!coffeehouseSource(0x12345678,32,32,2));

    Profile p{15,1,10,11,20,{{11,11,12,12}},{{20,20,20,20}},{{1,2,1,1}},{{8,10,10,10}}};
    const auto regular=capture(p);
    p.coffeehouse=true;
    const auto fitted=capture(p);
    assert(!regular.empty() && fitted.size()==66);
    assert(capture(p,allParts & ~bit(Part::Head)).empty());
    for (const Face &f:fitted) {
        assert(f.part==Part::Head);
        for (unsigned q=0;q<4;++q) {
            const auto &v=f.p[q]; const auto &uv=f.uv[q];
            assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));
            assert(std::abs(v.x)<5.f&&std::abs(v.y)<5.f&&v.z>23.f&&v.z<33.f);
            assert(uv.u>=.5f/32.f&&uv.u<=31.5f/32.f&&uv.v>=1.5f/32.f&&uv.v<=9.5f/32.f);
        }
        // All quads have real nonzero geometry, including the source apex.
        const Point a{f.p[1].x-f.p[0].x,f.p[1].y-f.p[0].y,f.p[1].z-f.p[0].z};
        const Point b{f.p[2].x-f.p[0].x,f.p[2].y-f.p[0].y,f.p[2].z-f.p[0].z};
        const Point c{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        assert(c.x*c.x+c.y*c.y+c.z*c.z>1e-6f);
    }
    // Loss of a complete source direction must never activate the fixed cut.
    // Existing generic geometry remains bit-for-bit equivalent in this path.
    p.sides=7;
    const auto partial=capture(p);
    p.coffeehouse=false;
    equalFaces(partial,capture(p));
    p.sides=0;p.coffeehouse=true;
    assert(capture(p).empty());
    std::printf("Coffeehouse exact source compact cut: %zu fitted quads vs %zu generic; finite/bounded/native UV, local head mask, partial fallback pass.\n",
                fitted.size(),regular.size());
}
