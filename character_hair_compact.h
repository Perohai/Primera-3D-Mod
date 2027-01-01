// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Included by character_hair.h after its common scalp rig and UV helpers.
#include <array>
#include <cstdint>
#include <iterator>

namespace CharacterHair::detail {

// Source-only descriptors, exact 4-cardinal groups whose geometry was
// independently reviewed at cardinal, diagonal, raised and lower views.
// Each row is source half-open x bounds; the actual atlas still decides
// coverage/colour, including holes inside a span.
struct CompactData {
    std::array<uint64_t,4> frames;
    uint8_t top, bottom;
    uint8_t bounds[13][4][2];
};
#include "character_hair_compact_catalog.h"
static_assert(std::size(compactCuts)<255,"Compact cut ID must fit in one byte");

struct CompactBound {
    float l=0,r=0;
    bool valid() const { return r>l; }
};
inline CompactBound compactBound(const CompactData &c,unsigned row,unsigned side) {
    const auto &b=c.bounds[row-c.top][side];
    return {float(b[0]),float(b[1])};
}
struct CompactRing {
    float row,l,r,rear,front;
    Point point(unsigned k) const {
        constexpr float xs[]={-.78f,.78f,1.f,1.f,.78f,-.78f,-1.f,-1.f};
        constexpr float ys[]={-1.f,-1.f,-.74f,.74f,1.f,1.f,.74f,-.74f};
        return {(r+l)*.5f+xs[k]*(r-l)*.5f,
                (front-rear)*.5f+ys[k]*(front+rear)*.5f,height(row)};
    }
};
inline bool compactHorizontal(const CompactData &c,unsigned row,CompactBound &b) {
    const auto s=compactBound(c,row,0), n=compactBound(c,row,1);
    if(!s.valid()&&!n.valid())return false;
    b={32,-32};
    if(s.valid()){b.l=std::min(b.l,s.l-15.5f);b.r=std::max(b.r,s.r-15.5f);}
    if(n.valid()){b.l=std::min(b.l,15.5f-n.r);b.r=std::max(b.r,15.5f-n.l);}
    return true;
}
inline bool compactDepth(const CompactData &c,unsigned row,CompactBound &b) {
    const auto e=compactBound(c,row,2), w=compactBound(c,row,3);
    if(!e.valid()&&!w.valid())return false;
    b={32,-32};
    if(e.valid()){b.l=std::min(b.l,e.l-16.5f);b.r=std::max(b.r,e.r-16.5f);}
    if(w.valid()){b.l=std::min(b.l,15.5f-w.r);b.r=std::max(b.r,15.5f-w.l);}
    return true;
}
inline CompactBound compactAxis(const CompactData &c,unsigned row,bool horizontal) {
    CompactBound b;
    const auto axis=horizontal?compactHorizontal:compactDepth;
    if(axis(c,row,b))return b;
    // A genuinely blank cardinal row emits no wall. Borrow the nearest
    // observed geometry extent only to join neighbouring rings, never
    // its pixels or opacity. Each reviewed cut has all four nonblank views.
    for(unsigned d=1;d<unsigned(c.bottom-c.top);++d) {
        if(row>=c.top+d&&axis(c,row-d,b))return b;
        if(row+d<c.bottom&&axis(c,row+d,b))return b;
    }
    return {-1,1}; // Unreachable for the source-proven catalogue.
}
inline CompactRing compactSourceRing(const CompactData &c,unsigned y) {
    const auto x=compactAxis(c,y,true),d=compactAxis(c,y,false);
    return {float(y)+.5f,x.l,x.r,-d.l,d.r};
}
inline CompactRing compactRing(const CompactData &c,float row,bool broad) {
    const unsigned i=unsigned(clamp(row-.5f,float(c.top),float(c.bottom-1)));
    const unsigned j=std::min(i+1,unsigned(c.bottom-1));
    const auto a=compactSourceRing(c,i),b=compactSourceRing(c,j);
    const float t=clamp(row-a.row,0,1);
    CompactRing r{row,lerp(a.l,b.l,t),lerp(a.r,b.r,t),
                  lerp(a.rear,b.rear,t),lerp(a.front,b.front,t)};
    // The broad cap fits closely to the neutral skull around the temples.
    // Narrow source shapes such as a mohawk never expand to the whole scalp.
    const auto &shape=CharacterModel::detail::shapes[unsigned(Part::Head)];
    const float z=height(row);
    if(broad&&row>4.2f&&row<7.8f&&z<=30.f) {
        for(unsigned k=1;k<shape.n;++k) {
            const auto &a2=shape.rings[k-1], &b2=shape.rings[k];
            if(z<a2.z||z>b2.z)continue;
            const float t2=(z-a2.z)/(b2.z-a2.z),blend=clamp((7.8f-row)/.55f,0,1);
            const float w=lerp(a2.w,b2.w,t2)+.18f;
            r.l=lerp(r.l,std::min(r.l,-w),blend);
            r.r=lerp(r.r,std::max(r.r,w),blend);
            r.front=lerp(r.front,std::max(r.front,lerp(a2.y+a2.d,b2.y+b2.d,t2)+.16f),blend);
            break;
        }
    }
    return r;
}
template<class Emit> void buildCompact(const CompactData &c,Emit &&cb) {
    if(c.bottom>13||c.top>=c.bottom)return;
    bool broad=false;
    for(unsigned y=c.top;y<c.bottom;++y) {
        const auto s=compactSourceRing(c,y);
        broad|=(s.r-s.l)>=5.f;
    }
    constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,
                             Side::Front,Side::Front,Side::Right,Side::Back};
    for(unsigned y=c.top;y<c.bottom;++y) {
        const float row=float(y);
        const auto hi=compactRing(c,row+(y==c.top?.15f:0.f),broad);
        const auto lo=compactRing(c,row+1.f-(y+1==c.bottom?.15f:0.f),broad);
        for(unsigned k=0;k<8;++k) {
            const Side side=walls[k];
            const auto col=CharacterModel::atlasColumn(side);
            const auto b=compactBound(c,y,col);
            if(!b.valid())continue;
            const unsigned next=(k+1)%8;
            Face f{Part::Head,side,{}, {},shade(side)};
            f.p[0]=lo.point(k);f.p[1]=lo.point(next);
            f.p[2]=hi.point(next);f.p[3]=hi.point(k);
            for(unsigned q=0;q<4;++q) {
                const auto &r=q<2?lo:hi;
                const auto pt=f.p[q];
                float fraction;
                if(side==Side::Front)fraction=(pt.x-r.l)/(r.r-r.l);
                else if(side==Side::Back)fraction=(r.r-pt.x)/(r.r-r.l);
                else if(side==Side::Right)fraction=(pt.y+r.rear)/(r.rear+r.front);
                else fraction=(r.front-pt.y)/(r.rear+r.front);
                float u=lerp(b.l+.5f,b.r-.5f,fraction);
                // Preserve actual lower profile texels, including native
                // gaps beneath locks. Only the upper cap fits row spans.
                if(y>=5&&(side==Side::Right||side==Side::Left))
                    u=side==Side::Right?16.5f+pt.y:15.5f-pt.y;
                f.uv[q]={clamp(u,.5f,31.5f)/32.f,(row+.5f)/32.f};
            }
            cb(f);
        }
    }
    const auto b=compactBound(c,c.top,0);
    if(b.valid()) {
        const auto top=compactRing(c,float(c.top)+.15f,broad);
        auto cap=[&](unsigned a,unsigned bb,unsigned cc,unsigned d) {
            Face f{Part::Head,Side::Top,{top.point(a),top.point(bb),top.point(cc),top.point(d)},{},1.f};
            for(unsigned i=0;i<4;++i) {
                const float fraction=(f.p[i].x-top.l)/(top.r-top.l);
                // Sample actual source apex band, not an opaque backing.
                f.uv[i]={lerp(b.l+.5f,b.r-.5f,fraction)/32.f,(float(c.top)+.5f)/32.f};
            }
            cb(f);
        };
        cap(0,1,2,3);cap(0,3,4,7);cap(4,5,6,7);
    }
}

// Bounded shared immutable topology. Build once for each reviewed cut,
// not per character or per frame. Profile retains only a one-byte cut ID.
inline constexpr unsigned compactFaceLimit=13*8+3;
struct CompactMesh {
    std::array<Face,compactFaceLimit> faces{};
    uint8_t count=0;
};
inline const auto &compactMeshes() {
    static const auto meshes=[] {
        std::array<CompactMesh,std::size(compactCuts)> result{};
        for(unsigned i=0;i<result.size();++i) {
            auto &m=result[i];
            buildCompact(compactCuts[i],[&](const Face &f) {
                if(m.count<m.faces.size())m.faces[m.count++]=f;
            });
        }
        return result;
    }();
    return meshes;
}
} // namespace CharacterHair::detail

namespace CharacterHair {
// One-based reviewed-cut ID; 0 means use existing generic geometry.
// Runtime must also prove complete source group, exact aligned native
// cardinal, sole Hair layer, unchanged final alpha and no headwear.
inline uint8_t compactCutSource(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide) {
    if(!hash||w!=32||h!=32||nativeSide>=4)return 0;
    for(unsigned i=0;i<std::size(detail::compactCuts);++i)
        if(detail::compactCuts[i].frames[nativeSide]==hash)return uint8_t(i+1);
    return 0;
}
inline const std::array<uint64_t,4> *compactCutFrames(uint8_t id) {
    return id&&id<=std::size(detail::compactCuts)?&detail::compactCuts[id-1].frames:nullptr;
}
template<class Emit> bool emitCompactCut(uint8_t id,Emit &&callback) {
    if(!compactCutFrames(id))return false;
    const auto &mesh=detail::compactMeshes()[id-1];
    for(unsigned i=0;i<mesh.count;++i)callback(mesh.faces[i]);
    return mesh.count!=0;
}
} // namespace CharacterHair
