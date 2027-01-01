// SPDX-License-Identifier: AGPL-3.0-only
#include "character_hair.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace CharacterModel;
using namespace CharacterHair;

static std::vector<Face> capture(Profile p, Mask mask=allParts) {
    std::vector<Face> result;
    CharacterHair::emit(p,mask,[&](const Face &f){result.push_back(f);});
    return result;
}
static void equalFaces(const std::vector<Face> &a,const std::vector<Face> &b) {
    assert(a.size()==b.size());
    for(size_t n=0;n<a.size();++n) {
        assert(a[n].part==b[n].part&&a[n].side==b[n].side&&a[n].shade==b[n].shade);
        for(unsigned i=0;i<4;++i) {
            assert(a[n].p[i].x==b[n].p[i].x&&a[n].p[i].y==b[n].p[i].y&&a[n].p[i].z==b[n].p[i].z);
            assert(a[n].uv[i].u==b[n].uv[i].u&&a[n].uv[i].v==b[n].uv[i].v);
        }
    }
}
int main() {
    namespace D=CharacterHair::detail;
    constexpr auto count=std::size(D::compactCuts);
    assert(count==19&&D::compactFaceLimit==107);
    assert(!compactCutFrames(0)&&!compactCutFrames(255));
    assert(!compactCutSource(0,32,32,0)&&!compactCutSource(0x1234,32,32,2));
    unsigned minFaces=D::compactFaceLimit,maxFaces=0;
    for(unsigned id=1;id<=count;++id) {
        const auto cut=uint8_t(id);
        const auto frames=compactCutFrames(cut);
        assert(frames);
        const auto &data=D::compactCuts[id-1];
        assert(data.top<data.bottom&&data.bottom<=13);
        for(unsigned s=0;s<4;++s) {
            assert(compactCutSource((*frames)[s],32,32,s)==cut);
            assert(!compactCutSource((*frames)[s],32,32,(s+1)%4));
            assert(!compactCutSource((*frames)[s],64,32,s));
            assert(!compactCutSource((*frames)[s],32,32,4));
        }
        Profile p;
        p.sides=15;p.top=data.top;p.bottom=data.bottom;
        for(unsigned y=data.top;y<data.bottom;++y)
            for(unsigned s=0;s<4;++s) {
                const auto &b=data.bounds[y-data.top][s];
                if(b[1]<=b[0])continue;
                p.leftBySide[s]=std::min(p.leftBySide[s],b[0]);
                p.rightBySide[s]=std::max(p.rightBySide[s],b[1]);
                p.topBySide[s]=std::min(p.topBySide[s],uint8_t(y));
                p.bottomBySide[s]=std::max(p.bottomBySide[s],uint8_t(y+1));
                p.left=std::min(p.left,b[0]);p.right=std::max(p.right,b[1]);
            }
        p.compactCut=cut;
        const auto fitted=capture(p);
        assert(!fitted.empty()&&fitted.size()<=D::compactFaceLimit);
        minFaces=std::min(minFaces,unsigned(fitted.size()));
        maxFaces=std::max(maxFaces,unsigned(fitted.size()));
        assert(capture(p,allParts&~bit(Part::Head)).empty());
        for(const auto &f:fitted) {
            assert(f.part==Part::Head);
            for(unsigned q=0;q<4;++q) {
                const auto &v=f.p[q];const auto &uv=f.uv[q];
                assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));
                assert(std::abs(v.x)<16.f&&std::abs(v.y)<16.f&&v.z>19.f&&v.z<34.f);
                assert(uv.u>=.5f/32.f&&uv.u<=31.5f/32.f&&uv.v>=.5f/32.f&&uv.v<=12.5f/32.f);
            }
            const Point a{f.p[1].x-f.p[0].x,f.p[1].y-f.p[0].y,f.p[1].z-f.p[0].z};
            const Point b{f.p[2].x-f.p[0].x,f.p[2].y-f.p[0].y,f.p[2].z-f.p[0].z};
            const Point c{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
            assert(c.x*c.x+c.y*c.y+c.z*c.z>1e-6f);
        }
        // Model tier/partial hair keep the old generic visible contour.
        p.sides=7;
        const auto partial=capture(p);
        p.compactCut=0;
        equalFaces(partial,capture(p));
        p.sides=15;p.compactCut=255;
        const auto invalid=capture(p);
        p.compactCut=0;
        equalFaces(invalid,capture(p));
        p.sides=0;p.compactCut=cut;
        assert(capture(p).empty());
    }
    // Exact messy_chop formerly caused two actual clear profile iris losses.
    // Keep all four native views on the unchanged generic path.
    constexpr uint64_t rejectedMessyChop[] = {0x8d88e1087e9aedecull, 0x55d09c48b11774fbull, 0xc38358a0391cbc9dull, 0x8324b231c972ce62ull};
    for(unsigned s=0;s<4;++s) {
        assert(!compactCutSource(coffeehouseFrames[s],32,32,s));
        assert(!compactCutSource(rejectedMessyChop[s],32,32,s));
    }
    std::printf("Compact exact hair: %u source groups, %u..%u quads; %zu bytes shared fixed mesh cache. Partial/unknown/local fallback pass.\n",
                unsigned(count),minFaces,maxFaces,sizeof(D::compactMeshes()));
}
