// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "character_model.h"
#include "character_layers.h"
#include "character_preset_types.h"
#include "character_preset_reference.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace CharacterClothing {

// These are *worn* sheets. An item on the ground or in a player's hands
// is not a glove, shoe, etc. The appearance classifier makes this decision;
// this geometry module never guesses equipment from a rendered RGB colour.
enum class Kind : unsigned char { Unknown, Uniform, Outer, Shoes, Gloves, Headwear, Control };

constexpr CharacterModel::Mask coverage(Kind kind) {
    using CharacterModel::bit;
    using P = CharacterModel::Part;
    constexpr auto trunk = bit(P::Torso) | bit(P::Pelvis);
    constexpr auto arms = bit(P::UpperArmL) | bit(P::UpperArmR) |
                          bit(P::ForearmL) | bit(P::ForearmR);
    constexpr auto legs = bit(P::ThighL) | bit(P::ThighR) | bit(P::ShinL) | bit(P::ShinR);
    switch (kind) {
    case Kind::Uniform:
    case Kind::Outer:
        // Both a short jacket and a long coat use this cut. The clothing
        // layer's own alpha, not a hard-coded item list, decides hem length.
        return trunk | arms | legs | bit(P::Neck);
    case Kind::Shoes:
        return bit(P::FootL) | bit(P::FootR) | bit(P::ShinL) | bit(P::ShinR);
    case Kind::Gloves:
        return bit(P::HandL) | bit(P::HandR) | bit(P::ForearmL) | bit(P::ForearmR);
    case Kind::Headwear:
        return bit(P::Head);
    case Kind::Control:
        return bit(P::Torso);
    default:
        return 0;
    }
}

// A positive source recipe chooses one common neutral cut; it never
// authorizes garment RGB, visibility, or a hidden body region. Materials
// remain the exact native atlas (including its existing shading, tint,
// patterns and alpha). Unmatched/ambiguous recipes use the Stage5 path.
inline constexpr bool compatiblePreset(Kind kind, CharacterPresets::Cut cut) {
    using C=CharacterPresets::Cut;
    switch(cut) {
    case C::None:return true;
    case C::Tee:case C::Shirt:return kind==Kind::Uniform||kind==Kind::Outer;
    case C::Trousers:case C::Uniform:case C::Skirt:return kind==Kind::Uniform;
    case C::Jacket:case C::Labcoat:return kind==Kind::Outer;
    case C::Gloves:return kind==Kind::Gloves;
    case C::Boots:return kind==Kind::Shoes;
    }
    return false;
}

inline constexpr CharacterModel::Mask presetCoverage(Kind kind,CharacterPresets::Cut cut,
                                                     unsigned bottom=23) {
    using P=CharacterModel::Part;
    using C=CharacterPresets::Cut;
    using CharacterModel::bit;
    using CharacterModel::Mask;
    constexpr Mask upper=bit(P::Torso)|bit(P::Pelvis)|bit(P::Neck)|
        bit(P::UpperArmL)|bit(P::UpperArmR)|bit(P::ForearmL)|bit(P::ForearmR);
    constexpr Mask trousers=bit(P::Torso)|bit(P::Pelvis)|
        bit(P::ThighL)|bit(P::ThighR)|bit(P::ShinL)|bit(P::ShinR);
    if(!compatiblePreset(kind,cut))return coverage(kind);
    switch(cut) {
    case C::Tee:case C::Shirt:
        // Actual well-worn T-shirt art reaches source row 24. A long tee
        // therefore needs the upper thigh hem, while a short Hawaiian
        // shirt ends at row 22. The shin starts at native row 26.5.
        return coverage(kind)&(upper|(bottom>23?(bit(P::ThighL)|bit(P::ThighR)):Mask(0)));
    case C::Trousers:return coverage(kind)&trousers;
    case C::Skirt:return coverage(kind)&(upper&~bit(P::Pelvis));
    // Jackets/labcoats can extend below the waist, and glove/boot hem heights
    // vary. Keep their shared topology; actual observed alpha decides which
    // sleeve, hem, cuff and toe faces are visible. No guessed fixed length.
    default:return coverage(kind);
    }
}

namespace detail {
constexpr float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

// Signed distances in world pixels. The 32 px rig is shared by every item;
// separate shells, rather than camera-facing quads, give sleeves and trousers
// real side faces. Uniform is closest to the skin, outerwear farthest out.
constexpr float clearance(Kind kind, CharacterModel::Part p) {
    using P = CharacterModel::Part;
    switch (kind) {
    case Kind::Uniform:
        return p == P::Torso || p == P::Pelvis ? .29f : .23f;
    case Kind::Outer:
        if (p == P::Torso) return .66f;
        if (p == P::Neck) return .45f;
        if (p == P::UpperArmL || p == P::UpperArmR) return .55f;
        if (p == P::ForearmL || p == P::ForearmR || p == P::ShinL || p == P::ShinR) return .37f;
        return .52f;
    case Kind::Shoes:
        return p == P::FootL || p == P::FootR ? .73f : .54f;
    case Kind::Gloves:
        return p == P::HandL || p == P::HandR ? .55f : .43f;
    case Kind::Headwear:
        return .72f;
    default:
        return 0.f;
    }
}

inline void shape(Kind kind, CharacterModel::Part part, CharacterModel::Point &p) {
    using P = CharacterModel::Part;
    if (kind == Kind::Outer && (part == P::Torso || part == P::Pelvis)) {
        // A slightly flared coat hem instead of a second skintight shirt.
        float hem = clamp01((20.f - p.z) / 7.f);
        p.x *= 1.f + .04f * hem;
        p.y *= 1.f + .05f * hem;
    } else if (kind == Kind::Headwear) {
        // A shared crown above the scalp is needed for e.g. the top hat's
        // top three rows. Transparent texels cut this shell back for hoods
        // and low-profile caps. Only the crown rises; the brow stays put.
        float crown = clamp01((p.z - 26.f) * .25f);
        p.z += 2.75f * crown;
        p.x *= 1.10f + .22f * crown;
        p.y *= 1.08f + .17f * crown;
    } else if (kind == Kind::Shoes && (part == P::FootL || part == P::FootR)) {
        // Lengthen the toe in local +Y, never toward the observer. Do not
        // let the added sole sink under the floor at standing z == 0.
        p.y += .72f * clamp01(p.y * .45f);
        if (p.z < 0.f)
            p.z = 0.f;
    }
}
// Worn hats use a wider 32px canvas region than the 3..10 skin head.
// A crown/brim can be in row 0, and an opaque visor in row 11. Project
// polygon extents to that region, preserving the input sprite's clear pixels.
// This mapping is fixed per rig (no per-actor pixel scanning or readback).
inline void headwearUV(CharacterModel::Face &face) {
    using CharacterModel::Side;
    const bool profile = face.side == Side::Right || face.side == Side::Left;
    constexpr float fp = 1.f / 32.f;
    float center = face.side == Side::Right ? 16.5f : 15.5f;
    float bottom = profile ? 10.5f : 9.5f;
    for (auto &uv : face.uv) {
        float u = uv.u * 32.f, v = uv.v * 32.f;
        // Normalize to 0.5..11.5 px vertically and expand the lateral
        // span around the reference sprite, not around a camera direction.
        u = center + (u - center) * 1.53f;
        v = .5f + (v - 3.5f) * (11.f / (bottom - 3.5f));
        uv = {u * fp, v * fp};
    }
}
} // namespace detail

// The renderer supplies only an *observed* skinning layer: never substitute
// an opaque flat colour for a missing or transparent garment. 'parts' also
// clips first-person geometry and limbs absent from the native appearance.
// Most cuts keep the body's original per-side UVs: re-projecting grown
// vertices would lose narrow gloves/boots. Headgear uses a separate crown map.
template<class Emit>
void emit(Kind kind, CharacterModel::Mask parts, Emit &&callback) {
    using P = CharacterModel::Part;
    parts &= coverage(kind);
    if (!parts || kind == Kind::Control)
        return;
    for (unsigned i = 0; i < static_cast<unsigned>(P::Count); ++i) {
        auto part = static_cast<P>(i);
        if (!(parts & CharacterModel::bit(part)))
            continue;
        CharacterModel::emitPart(part, detail::clearance(kind, part), [&](CharacterModel::Face face) {
            if (kind == Kind::Headwear)
                detail::headwearUV(face);
            for (auto &point : face.p)
                detail::shape(kind, part, point);
            callback(face);
        }, kind == Kind::Headwear ? CharacterModel::UVProjection::Rectangular :
                                   CharacterModel::UVProjection::Body);
    }
}

// Profiles are built only when the assembled, post-tint native atlas changes.
// They contain silhouette evidence, never RGB guesses or a player's inventory.
// A source row may have gaps (e.g. visor opening, two helmet fins, two straps).
// We keep those gaps as alpha cutouts, not as opaque invented material.
struct Span {
    uint8_t left = 32, right = 0, count = 0;
    constexpr bool visible() const { return left < right && count; }
};
struct Profile {
    bool valid = false, supported = false;
    CharacterPresets::Cut cut = CharacterPresets::Cut::None;
    uint8_t sides = 0, top = 32, bottom = 0;
    std::array<std::array<Span,32>,4> spans{};
    // Exact opaque garment texels at each source row. Region coverage for
    // ordinary native clothes uses actual observed body support; positive
    // neutral presets use the fixed canonical m/f geometry reference only.
    // Neither completed skin nor a borrowed art frame grants coverage.
    std::array<std::array<uint32_t,32>,4> opaque{}, visible{};
    std::array<std::array<uint32_t,4>,CharacterLayers::regionCount> covered{};
    // Geometry is built once on atlas cache miss; each camera frame merely
    // walks immutable faces and filters the positively known body part mask.
    std::vector<CharacterModel::Face> faces;
};
inline void prepare(Profile &p, Kind kind);

inline CharacterLayers::Role role(Kind k) {
    using R = CharacterLayers::Role;
    switch (k) {
    case Kind::Uniform: return R::Uniform;
    case Kind::Outer: return R::Outer;
    case Kind::Shoes: return R::Shoes;
    case Kind::Gloves: return R::Gloves;
    case Kind::Headwear: return R::Headwear;
    case Kind::Control: return R::Control;
    default: return R::Unknown;
    }
}

// Short skirt is the exact conventional on-body jumpskirt profile,
// not the invisible fabric of two independent trouser legs. The waist
// starts at native y18 and the hem ends after y24 for this source family.
// Require all four observed contiguous opaque rows before fitting.
inline bool supportedShortSkirt(const Profile &p) {
    if(p.sides!=15u || p.top>=18 || p.bottom!=25)return false;
    for(unsigned side=0;side<4;++side)for(unsigned y=18;y<25;++y) {
        const auto &r=p.spans[side][y];
        if(!r.visible()||r.count!=r.right-r.left||r.count<5||r.count>16)return false;
        const uint32_t mask=((uint32_t(1)<<r.count)-1u)<<r.left;
        if(p.opaque[side][y]!=mask)return false;
    }
    return true;
}

inline Profile profile(Kind kind, const CharacterLayers::Atlas &atlas,
                       CharacterPresets::Cut cut = CharacterPresets::Cut::None) {
    using namespace CharacterLayers;
    Profile p;
    const auto r = CharacterClothing::role(kind);
    bool exact=true;
    for(unsigned side=0;side<4;++side)
        exact &= !(atlas.approximateRoles[side]&bit(r));
    if(cut==CharacterPresets::Cut::Skirt && (!exact || !compatiblePreset(kind,cut)))return p;
    if(exact && compatiblePreset(kind,cut))p.cut=cut;
    const int rowIndex = row(r);
    if (rowIndex < 0 || !(atlas.roles & bit(r)) ||
        atlas.rgba.size() != size_t(width)*height*4)
        return p;
    p.valid = p.supported = false;
    unsigned widest = 0;
    for (unsigned side=0; side<4; ++side) {
        for (unsigned y=0; y<32; ++y) {
            auto &s = p.spans[side][y];
            for (unsigned x=0; x<32; ++x) {
                const size_t pos = (size_t(unsigned(rowIndex)*32+y)*width+side*32+x)*4;
                if (atlas.rgba[pos+3] <= 8) continue;
                s.left = std::min(s.left,uint8_t(x));
                s.right = std::max(s.right,uint8_t(x+1));
                ++s.count;
                if(p.cut!=CharacterPresets::Cut::None)p.visible[side][y] |= uint32_t(1)<<x;
                if (atlas.rgba[pos+3] == 255) p.opaque[side][y] |= uint32_t(1)<<x;
            }
            if (!s.visible()) continue;
            p.sides |= uint8_t(1u<<side);
            p.top = std::min(p.top,uint8_t(y));
            p.bottom = std::max(p.bottom,uint8_t(y+1));
            widest = std::max(widest,unsigned(s.right-s.left));

        }
    }
    p.valid = p.sides && p.top < p.bottom;
    // A head model is inappropriate for a detached long/costume sheet. Its
    // native actor/layer remains the caller's fallback; don't silently stretch.
    if (kind == Kind::Headwear)
        p.supported = p.valid && p.top < 12 && p.bottom <= 17 && widest <= 22;
    else if (kind == Kind::Control) {
        // Only exact registered rear-mounted controls use this profile. It
        // requires actually observed back and both profile views, not merely
        // the ambiguous four shoulder-clasp pixels in the front view.
        p.supported = p.valid && (p.sides&14u)==14u && p.top>=8 && p.bottom<=24 &&
                      widest<=13;
    } else p.supported = p.valid;
    // A supposedly cropped upper garment with observed art below its cut
    // is not safe to trim; retain the ordinary generic geometry instead.
    using C=CharacterPresets::Cut;
    if(((p.cut==C::Tee || p.cut==C::Shirt) && p.bottom>26) ||
       (p.cut==C::Trousers && p.top<16))
        p.cut=C::None;
    // The dynamic proof supplied all four exact garment frames and already
    // established a regular human rig. An E/W receipt may omit the far
    // arm's native source pixels, so its actual bodySupport cannot define
    // the same neutral garment mesh. The pinned union is ONLY a geometry
    // fit reference. It never enters atlas composition, region detection,
    // body skin completion, visibility, picking, or actual material backing.
    static_assert(CharacterLayers::regionCount==6,"preset reference region order");
    for(unsigned side=0;side<4;++side) {
        if((atlas.approximateRoles[side]|atlas.approximateOpacityRoles[side])&bit(r))continue;
        for(unsigned y=0;y<32;++y) {
            if(!p.opaque[side][y])continue;
            for(unsigned reg=0;reg<CharacterLayers::regionCount;++reg) {
                const uint32_t support=p.cut==C::None ? atlas.bodySupport[reg][side][y] :
                    CharacterPresets::referenceBodySupport[reg][side][y];
                if(support && (support&p.opaque[side][y])==support)
                    p.covered[reg][side] |= uint32_t(1)<<y;
            }
        }
    }
    if(p.cut==C::Skirt && !supportedShortSkirt(p))p.supported=false;
    if(p.supported)prepare(p,kind);
    return p;
}

namespace detail {
using CharacterModel::Face;
using CharacterModel::Part;
using CharacterModel::Point;
using CharacterModel::Side;
using CharacterModel::UV;

constexpr float bound(float v,float lo,float hi) {
    return v<lo?lo:v>hi?hi:v;
}
constexpr float lerp(float a,float b,float f) { return a+(b-a)*f; }
constexpr float hatHeight(float nativeRow) {
    // The shared neutral skull crown lies at native y=3.5, chin at
    // profile y=10.5. In particular, do not stretch every top texel up
    // to a giant identical crown regardless of the observed art.
    return nativeRow <= 3.5f ? 30.f + (3.5f-nativeRow)*.85f :
           30.f - (nativeRow-3.5f)*.94f;
}
constexpr float controlHeight(float nativeRow) {
    return nativeRow < 10.5f ? 22.48f+(10.5f-nativeRow)*.83f :
           nativeRow <= 19.f ? 22.48f-(nativeRow-10.5f)*(.83294118f) :
           15.4f-(nativeRow-19.f)*.72f;
}
struct Radius { float width, rear, front; };

inline Radius skinEnvelope(float z) {
    // Sample the same rig's actual skull cross-section with a small shell
    // clearance, not a rectangular minimum radius at the chin and crown.
    auto &shape = CharacterModel::detail::shapes[unsigned(Part::Head)];
    if (z < shape.rings[0].z || z > shape.rings[shape.n-1].z)
        return {.0f,.0f,.0f};
    unsigned k=0;
    while(k+2<shape.n && z>shape.rings[k+1].z) ++k;
    const auto &a=shape.rings[k], &b=shape.rings[k+1];
    const float f=bound((z-a.z)/(b.z-a.z),0.f,1.f);
    const float d=lerp(a.d,b.d,f)+.44f;
    const float y=lerp(a.y,b.y,f);
    return {lerp(a.w,b.w,f)+.44f,d-y,d+y};
}

inline float spanRadius(const Span &s,float center,bool positive) {
    if (!s.visible()) return 0.f;
    return std::max(0.f,positive ? float(s.right)-center : center-float(s.left));
}
inline Radius nativeHeadRadius(const Profile &p,unsigned row) {
    const auto &s=p.spans[0][row], &n=p.spans[1][row];
    const auto &e=p.spans[2][row], &w=p.spans[3][row];
    return { .89f*std::max({spanRadius(s,15.5f,true), spanRadius(s,15.5f,false),
                           spanRadius(n,15.5f,true), spanRadius(n,15.5f,false)}),
             .87f*std::max(spanRadius(e,16.5f,false),spanRadius(w,15.5f,true)),
             .87f*std::max(spanRadius(e,16.5f,true),spanRadius(w,15.5f,false)) };
}
struct Ring {
    float z, width, rear, front;
    Point point(unsigned k) const {
        constexpr float xs[] = {-.80f,.80f,1.f,1.f,.80f,-.80f,-1.f,-1.f};
        constexpr float ys[] = {-1.f,-1.f,-.80f,.80f,1.f,1.f,.80f,-.80f};
        return {xs[k]*width,(front-rear)*.5f+ys[k]*(front+rear)*.5f,z};
    }
};

// One continuous flared skirt envelope with an open hem, rather than
// projecting that same source row independently on two thigh meshes. The
// waist intersects the torso, and the silhouette of the four exact native
// cardinal scanlines controls every ring. No overhead/underside texture is
// available; do not create arbitrary opaque material across the opening.
constexpr float skirtHeight(unsigned row) {
    return 16.2f-(float(row)-18.f)*.90f;
}
inline Radius skirtNativeRadius(const Profile &p,unsigned y) {
    const auto &s=p.spans[0][y],&n=p.spans[1][y],&e=p.spans[2][y],&w=p.spans[3][y];
    return {.83f*std::max({spanRadius(s,15.5f,true),spanRadius(s,15.5f,false),
                          spanRadius(n,15.5f,true),spanRadius(n,15.5f,false)}),
            .60f*std::max(spanRadius(e,15.5f,false),spanRadius(w,16.5f,true)),
            .60f*std::max(spanRadius(e,15.5f,true),spanRadius(w,16.5f,false))};
}
// Neutral resting body cross-sections. All skirt vertices are in the
// same rig as the already admitted limbs. The torso/pelvis/thigh overlap
// is intentional; an opaque skirt must cover them from the side.
inline Radius skirtSkinRadius(float z) {
    Radius r{};
    constexpr Part parts[]={Part::Torso,Part::Pelvis,Part::ThighL,Part::ThighR};
    for(Part part:parts) {
        const auto &s=CharacterModel::detail::shapes[unsigned(part)];
        if(z<s.rings[0].z||z>s.rings[s.n-1].z)continue;
        unsigned k=0;while(k+2<s.n&&z>s.rings[k+1].z)++k;
        const auto &a=s.rings[k],&b=s.rings[k+1];
        const float f=bound((z-a.z)/(b.z-a.z),0.f,1.f);
        const float x=lerp(a.x,b.x,f),y=lerp(a.y,b.y,f);
        const float w=lerp(a.w,b.w,f),d=lerp(a.d,b.d,f);
        r.width=std::max(r.width,std::abs(x)+w);
        r.rear=std::max(r.rear,d-y);r.front=std::max(r.front,d+y);
    }
    return r;
}
struct SkirtRing : Ring {
    float chamfer=.20f;
    Point point(unsigned k) const {
        const float c=chamfer;
        const float xs[]={-1.f+c,1.f-c,1.f,1.f,1.f-c,-1.f+c,-1.f,-1.f};
        const float ys[]={-1.f,-1.f,-1.f+c,1.f-c,1.f,1.f,1.f-c,-1.f+c};
        return {xs[k]*width,(front-rear)*.5f+ys[k]*(front+rear)*.5f,z};
    }
};
inline SkirtRing skirtRing(const Profile &p,unsigned row) {
    const float z=skirtHeight(row);
    if(row==18) {
        // Attach the waist directly to the existing inflated lower torso
        // ring. No guessed horizontal cloth cap between disjoint shells.
        const auto &s=CharacterModel::detail::shapes[unsigned(Part::Torso)];
        const auto &a=s.rings[0],&b=s.rings[1];
        constexpr float grow=clearance(Kind::Uniform,Part::Torso);
        const float z0=a.z-grow*.30f;
        const float f=bound((z-z0)/(b.z-z0),0.f,1.f);
        const float w=lerp(a.w,b.w,f)+grow,d=lerp(a.d,b.d,f)+grow,y=lerp(a.y,b.y,f);
        return {{z,w,d-y,d+y},s.chamfer};
    }
    const auto a=skirtNativeRadius(p,row-1),b=skirtNativeRadius(p,std::min(24u,row));
    // Max the close rig cross-sections including any bend/overlap ring
    // inside the surrounding interval. 1.12 clears the .20 chamfer even
    // at the corner of the observed convex leg rectangle; .20 clearance
    // prevents equal-depth body/fabric seams on a standing neutral rig.
    Radius skin{};
    auto grow=[&](float t) {
        const auto q=skirtSkinRadius(t);
        skin.width=std::max(skin.width,q.width);
        skin.rear=std::max(skin.rear,q.rear);skin.front=std::max(skin.front,q.front);
    };
    const float lo=std::max(skirtHeight(25),z-.90f),hi=z+.90f;
    grow(lo);grow(z);grow(hi);
    constexpr Part parts[]={Part::Torso,Part::Pelvis,Part::ThighL,Part::ThighR};
    for(Part part:parts) {
        const auto &s=CharacterModel::detail::shapes[unsigned(part)];
        for(unsigned k=0;k<s.n;++k)if(s.rings[k].z>lo&&s.rings[k].z<hi)grow(s.rings[k].z);
    }
    return {{z,std::max(skin.width*1.12f+.20f,(a.width+b.width)*.5f),
            std::max(skin.rear*1.12f+.20f,(a.rear+b.rear)*.5f),
            std::max(skin.front*1.12f+.20f,(a.front+b.front)*.5f)},.20f};
}
inline UV skirtUV(const SkirtRing &r,Point q,Side side,const Span &span,unsigned row) {
    const float x=bound((q.x/r.width+1.f)*.5f,0.f,1.f);
    const float y=bound((q.y+r.rear)/(r.rear+r.front),0.f,1.f);
    // Stretch the exact source cardinal across that broad wall, not
    // merely a centre crop. Chamfers reuse edge texels, not new material.
    const float margin=.5f*r.chamfer;
    const float profile=bound((y-margin)/(1.f-r.chamfer),0.f,1.f);
    const float frontal=bound((x-margin)/(1.f-r.chamfer),0.f,1.f);
    const float u=side==Side::Back?1.f-frontal:side==Side::Right?profile:side==Side::Left?1.f-profile:frontal;
    return {lerp(float(span.left)+.5f,float(span.right)-.5f,u)/32.f,(float(row)+.5f)/32.f};
}
template<class Emit>void skirt(const Profile &p,Emit&&out) {
    constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,
                           Side::Front,Side::Front,Side::Right,Side::Back};
    constexpr float shade[]={.80f,.80f,.91f,.98f,.98f,.98f,.86f,.80f};
    for(unsigned y=18;y<p.bottom;++y) {
        const auto hi=skirtRing(p,y),lo=skirtRing(p,y+1);
        for(unsigned k=0;k<8;++k) {
            const unsigned j=(k+1)%8;const Side side=walls[k];
            const auto &span=p.spans[CharacterModel::atlasColumn(side)][y];
            Face f{Part::Pelvis,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},shade[k]};
            for(unsigned i=0;i<4;++i)f.uv[i]=skirtUV(i<2?lo:hi,f.p[i],side,span,y);
            out(f);
        }
    }
}

inline Ring hatRing(const Profile &p,unsigned boundaryRow) {
    const unsigned a=std::max(unsigned(p.top),boundaryRow?boundaryRow-1:0);
    const unsigned b=std::min(unsigned(p.bottom)-1,boundaryRow);
    const auto ra=nativeHeadRadius(p,a),rb=nativeHeadRadius(p,b);
    const float z=hatHeight(float(boundaryRow));
    const auto skin=skinEnvelope(z);
    // A real contour grows on exactly those source scanlines that have art.
    // Adjacent rows share the same geometry vertices, preventing seams.
    return {z,bound(std::max({skin.width,(ra.width+rb.width)*.5f,.28f}),.28f,10.f),
            bound(std::max({skin.rear,(ra.rear+rb.rear)*.5f,.28f}),.28f,9.f),
            bound(std::max({skin.front,(ra.front+rb.front)*.5f,.28f}),.28f,9.f)};
}
inline UV hatUV(const Ring &r, Point q, Side side, const Span &span, unsigned row) {
    const float hx=bound((q.x/r.width+1.f)*.5f,0.f,1.f);
    const float hy=bound((q.y+r.rear)/(r.rear+r.front),0.f,1.f);
    float u=side==Side::Back?1.f-hx:side==Side::Right?hy:side==Side::Left?1.f-hy:hx;
    // Extremely narrow artwork (medal, fin, tag) remains spatially narrow.
    // Rest of the row maps its actual source extent exactly once around its
    // cardinal wall, including intentional transparent cuts inside that span.
    if (span.right-span.left <= 3) {
        u=side==Side::Right?16.5f+q.y/.87f:side==Side::Left?15.5f-q.y/.87f:
          side==Side::Back?15.5f-q.x/.89f:15.5f+q.x/.89f;
    } else {
        const float lo=float(span.left)+.5f, hi=float(span.right)-.5f;
        u=lerp(lo,hi,u);
    }
    return {bound(u,.5f,31.5f)/32.f,(float(row)+.5f)/32.f};
}
constexpr float wallShade(Side side) {
    return side==Side::Front?.98f:side==Side::Back?.80f:side==Side::Right?.86f:.91f;
}


inline bool sparseCrown(const Profile&p,unsigned row){
    if(row>=4)return false;
    for(unsigned side=0;side<4;++side){
        const auto &span=p.spans[side][row];
        if(!span.visible()||span.count>2)return false;
    }
    // Topmost tiny fin or pompom has explicit evidence from both dimensions.
    // If only a partial-alpha mark is present, do not infer opaque voxel art.
    return p.opaque[0][row] && p.opaque[1][row] && p.opaque[2][row] && p.opaque[3][row];
}
inline unsigned closestOpaque(uint32_t mask,int x) {
    unsigned best=0,distance=100u;
    for(unsigned i=0;i<32;++i)if(mask&(uint32_t(1)<<i)){
        const unsigned d=unsigned(std::abs(int(i)-x));
        if(d<distance){distance=d;best=i;}
    }
    return best;
}
template<class Emit>void crownFin(const Profile&p,unsigned row,Emit&&out){
    // Intersect the sparse S and E row supports: a single native small fin
    // becomes a small real prism at the correct head side/depth, not a black
    // bar stretched over the entire crown. N/W supply their actually observed
    // nearest texel (the stock DMI offsets these profiles by one pixel).
    for(unsigned x=0;x<32;++x)if(p.opaque[0][row]&(uint32_t(1)<<x))
    for(unsigned y=0;y<32;++y)if(p.opaque[2][row]&(uint32_t(1)<<y)){
        const float cx=(float(x)+.5f-15.5f)*.89f;
        const float cy=(float(y)+.5f-16.5f)*.87f;
        const float lo=hatHeight(float(row+1)),hi=hatHeight(float(row));
        const Point q[]={{cx-.44f,cy-.43f,lo},{cx+.44f,cy-.43f,lo},
                         {cx+.44f,cy+.43f,lo},{cx-.44f,cy+.43f,lo},
                         {cx-.44f,cy-.43f,hi},{cx+.44f,cy-.43f,hi},
                         {cx+.44f,cy+.43f,hi},{cx-.44f,cy+.43f,hi}};
        auto add=[&](Side side,unsigned col,unsigned a,unsigned b,unsigned c,unsigned d,float shade){
            Face f{Part::Head,side,{q[a],q[b],q[c],q[d]}, {},shade};
            const UV tex{(float(col)+.5f)/32.f,(float(row)+.5f)/32.f};
            for(auto &uv:f.uv)uv=tex;
            out(f);
        };
        add(Side::Back,closestOpaque(p.opaque[1][row],30-int(x)),0,1,5,4,.80f);
        add(Side::Left,closestOpaque(p.opaque[3][row],31-int(y)),1,2,6,5,.91f);
        add(Side::Front,x,2,3,7,6,.98f);
        add(Side::Right,y,3,0,4,7,.86f);
        add(Side::Top,x,4,5,6,7,1.f);
    }
}
template<class Emit> void hat(const Profile &p, Emit &&out) {
    // Use one strip per visible native scanline. Art is not repeated on
    // separate body parts/crown surfaces. All walls share ring boundaries.
    constexpr Side walls[] = {Side::Back,Side::Back,Side::Left,Side::Front,
                              Side::Front,Side::Front,Side::Right,Side::Back};
    for (unsigned row=p.top; row<p.bottom; ++row) {
        if(sparseCrown(p,row)){crownFin(p,row,out);continue;}
        const auto hi=hatRing(p,row), lo=hatRing(p,row+1);
        for (unsigned k=0;k<8;++k) {
            const auto side=walls[k];
            const auto &span=p.spans[CharacterModel::atlasColumn(side)][row];
            if (!span.visible()) continue; // strictly absent native wall
            const unsigned j=(k+1)%8;
            Face f{Part::Head,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},wallShade(side)};
            for(unsigned i=0;i<4;++i)
                f.uv[i]=hatUV(i<2?lo:hi,f.p[i],side,span,row);
            out(f);
        }
    }
    // Native DMI supplies no overhead art. Only an actually visible uppermost
    // frontal row above the eyes can close the crown; never duplicate visor
    // texture or paint an opaque top through an intentional split native row.
    const auto &span=p.spans[0][p.top];
    if (p.top<=4 && span.visible() && !sparseCrown(p,p.top)) {
        const auto ring=hatRing(p,p.top);
        auto cap=[&](unsigned a,unsigned b,unsigned c,unsigned d) {
            Face f{Part::Head,Side::Top,{ring.point(a),ring.point(b),ring.point(c),ring.point(d)}, {},1.f};
            for(unsigned i=0;i<4;++i) f.uv[i]=hatUV(ring,f.p[i],Side::Front,span,p.top);
            out(f);
        };
        cap(0,1,2,3);cap(0,3,4,7);cap(4,5,6,7);
    }
}

struct ControlRing {
    float z,halfWidth,back,front;
    Point point(unsigned k) const {
        constexpr float xs[]={-1.f,1.f,1.f,-1.f};
        return {xs[k]*halfWidth,k<2?back:front,z};
    }
};
inline ControlRing controlRing(const Profile &p,unsigned row) {
    float width=.45f,depth=.7f;
    for (unsigned y=std::max(unsigned(p.top),row?row-1:0);
         y<=std::min(row,unsigned(p.bottom)-1);++y) {
        const auto &back=p.spans[1][y];
        if(back.visible()) width=std::max(width,float(back.right-back.left)*.39f);
        for(unsigned side=2;side<4;++side){
            const auto &s=p.spans[side][y];
            if(s.visible()) depth=std::max(depth,float(s.right-s.left)*.57f);
        }
    }
    // Intersect the rear torso/armour slightly so a pack cannot float behind
    // its wearer. Source side-view extent controls its projected thickness.
    constexpr float attach=-2.75f;
    return {controlHeight(float(row)),bound(width,.45f,4.9f),
            attach-bound(depth,.7f,4.4f),attach};
}
inline UV controlUV(const ControlRing &ring, Point q, Side side,const Span &span,unsigned row) {
    const float x=bound((q.x/ring.halfWidth+1.f)*.5f,0.f,1.f);
    const float y=bound((q.y-ring.back)/(ring.front-ring.back),0.f,1.f);
    const float k=side==Side::Back?1.f-x:side==Side::Right?y:1.f-y;
    return {lerp(float(span.left)+.5f,float(span.right)-.5f,k)/32.f,(float(row)+.5f)/32.f};
}

template<class Emit> void control(const Profile &p, Emit &&out) {
    constexpr Side wall[]={Side::Back,Side::Left,Side::Front,Side::Right};
    for(unsigned row=p.top;row<p.bottom;++row){
        const auto hi=controlRing(p,row),lo=controlRing(p,row+1);
        for(unsigned k=0;k<4;++k){
            const Side side=wall[k];
            if(side==Side::Front) continue; // front of pack is inside torso
            const auto &span=p.spans[CharacterModel::atlasColumn(side)][row];
            if(!span.visible())continue;
            const unsigned j=(k+1)%4;
            Face f{Part::Torso,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {}, wallShade(side)};
            for(unsigned i=0;i<4;++i)f.uv[i]=controlUV(i<2?lo:hi,f.p[i],side,span,row);
            out(f);
        }
    }
    // Front clasp art is not a whole red backpack projected at the neck.
    // For these explicitly registered controls it is a small native band
    // on the front of the chest; preserve its actual alpha and unscaled row.
    for(unsigned row=p.top;row<p.bottom && row<=11;++row){
        const auto &span=p.spans[0][row];
        if(!span.visible())continue;
        const float left=(float(span.left)-15.5f)*.88f, right=(float(span.right)-15.5f)*.88f;
        const float lo=controlHeight(float(row+1)),hi=controlHeight(float(row));
        const float y=2.95f;
        Face f{Part::Torso,Side::Front,{{right,y,lo},{left,y,lo},{left,y,hi},{right,y,hi}},
               {{(span.right-.5f)/32.f,(row+.5f)/32.f},{(span.left+.5f)/32.f,(row+.5f)/32.f},
                {(span.left+.5f)/32.f,(row+.5f)/32.f},{(span.right-.5f)/32.f,(row+.5f)/32.f}},.98f};
        out(f);
    }
    // Cover the real exposed pack crown using its existing back row; no
    // texture from a different side or arbitrary sampled colour is created.
    const auto &span=p.spans[1][p.top];
    if(span.visible()){
        const auto ring=controlRing(p,p.top);
        Face f{Part::Torso,Side::Back,{ring.point(0),ring.point(1),ring.point(2),ring.point(3)}, {},1.f};
        for(unsigned i=0;i<4;++i)f.uv[i]=controlUV(ring,f.p[i],Side::Back,span,p.top);
        out(f);
    }
}

constexpr CharacterLayers::Region bodyRegion(Part p) {
    using R=CharacterLayers::Region;
    switch(p) {
    case Part::UpperArmL:case Part::ForearmL:case Part::HandL:return R::LeftArm;
    case Part::UpperArmR:case Part::ForearmR:case Part::HandR:return R::RightArm;
    case Part::ThighL:case Part::ShinL:case Part::FootL:return R::LeftLeg;
    case Part::ThighR:case Part::ShinR:case Part::FootR:return R::RightLeg;
    case Part::Head:return R::Head;
    default:return R::Chest;
    }
}
struct Range {float lo,hi;};
inline Range nativeRange(Part part,Side side) {
    const auto &m=CharacterModel::detail::maps[unsigned(part)];
    if(side==Side::Right)return {m.east0,m.east1};
    if(side==Side::Left)return {m.west0,m.west1};
    if(side==Side::Back)return {31.f-m.front1,31.f-m.front0};
    return {m.front0,m.front1};
}
inline bool coveredRow(const Profile&p,Part part,Side side,unsigned row) {
    const unsigned reg=unsigned(bodyRegion(part))-1;
    return p.covered[reg][CharacterModel::atlasColumn(side)]&(uint32_t(1)<<row);
}
// Exact opaque garment over a complete native skin row (ordinary clothes)
// or a complete fixed regular-human reference row (proved neutral preset)
// allows fitting those existing garment pixels to the region shell. The
// fitted interval must remain opaque and contiguous; native alpha is never
// changed, nor may a missing limb/unknown garment be established here.
inline bool fittedRange(const Profile&p,Part part,Side side,unsigned row,Range &fit) {
    if(!coveredRow(p,part,side,row))return false;
    const auto r=nativeRange(part,side);
    const uint32_t solid=p.opaque[CharacterModel::atlasColumn(side)][row];
    const unsigned a=unsigned(bound(r.lo,0.f,31.f)),b=unsigned(bound(r.hi,0.f,31.f));
    unsigned left=32,right=0,n=0;
    for(unsigned x=a;x<=b;++x)if(solid&(uint32_t(1)<<x)){
        left=std::min(left,x);right=std::max(right,x+1);++n;
    }
    // Only shrink to a continuous observed material span. Interior alpha
    // gaps must survive under the original mapping, even if no skin behind.
    if(!n || n!=right-left || (left==a&&right==b+1))return false;
    fit={float(left)+.5f,float(right)-.5f};return true;
}
inline UV fitUV(const Profile&p,Part part,Side side,UV uv,unsigned row) {
    Range fit{};
    if(fittedRange(p,part,side,row,fit)) {
        auto r=nativeRange(part,side);
        const float t=bound((uv.u*32.f-r.lo)/(r.hi-r.lo),0.f,1.f);
        uv.u=lerp(fit.lo,fit.hi,t)/32.f;
    }
    return uv;
}
inline Point mix(Point a,Point b,float t) {
    return {lerp(a.x,b.x,t),lerp(a.y,b.y,t),lerp(a.z,b.z,t)};
}
inline UV mix(UV a,UV b,float t) {return{lerp(a.u,b.u,t),lerp(a.v,b.v,t)};}

template<class Emit>void fitFace(const Profile&p,const Face&f,Emit&&out){
    // Legacy rig UVs of the vertical sleeve/coat/boot walls use one native
    // scalar v for a ring edge. For a proved coverage correction subdivide
    // only that face, preserving exact original positions and actual rows.
    // Unchanged faces and horizontal sole/shoulder caps remain one quad.
    if(f.side==Side::Top || f.side==Side::Bottom) {
        Face q=f;
        for(unsigned i=0;i<4;++i){
            unsigned r=unsigned(bound(q.uv[i].v*32.f,0.f,31.f));
            q.uv[i]=fitUV(p,q.part,q.side,q.uv[i],r);
        }
        out(q);return;
    }
    const float bottom=f.uv[0].v*32.f,top=f.uv[3].v*32.f;
    if(bottom-top<1e-4f) {out(f);return;}
    const unsigned first=unsigned(bound(top,0.f,31.f)),last=unsigned(bound(bottom,0.f,31.f));
    bool any=false;
    Range fit{};
    for(unsigned r=first;r<=last;++r)any|=fittedRange(p,f.part,f.side,r,fit);
    if(!any){out(f);return;}
    for(unsigned r=first;r<=last;++r){
        const float high=std::max(top,float(r)),low=std::min(bottom,float(r+1));
        if(low-high<1e-4f)continue;
        const float u=(bottom-low)/(bottom-top),v=(bottom-high)/(bottom-top);
        Face q=f;
        q.p[0]=mix(f.p[0],f.p[3],u);q.p[1]=mix(f.p[1],f.p[2],u);
        q.p[2]=mix(f.p[1],f.p[2],v);q.p[3]=mix(f.p[0],f.p[3],v);
        q.uv[0]=mix(f.uv[0],f.uv[3],u);q.uv[1]=mix(f.uv[1],f.uv[2],u);
        q.uv[2]=mix(f.uv[1],f.uv[2],v);q.uv[3]=mix(f.uv[0],f.uv[3],v);
        for(unsigned i=0;i<4;++i){
            q.uv[i]=fitUV(p,q.part,q.side,q.uv[i],r);
            q.uv[i].v=(float(r)+.5f)/32.f;
        }
        out(q);
    }
}


// The mesh is neutral. Completely transparent native texture rectangles
// cannot produce a visible face regardless of the actual recolour palette.
// Use a conservative one-texel guard around the UV bounding rectangle so
// even a sampler at cell edges cannot make a pruned triangle visible.
inline bool visiblePresetFace(const Profile &p,const Face &f) {
    const unsigned side=CharacterModel::atlasColumn(f.side);
    float xmin=32.f,ymin=32.f,xmax=0.f,ymax=0.f;
    for(const auto &uv:f.uv){
        xmin=std::min(xmin,uv.u*32.f);xmax=std::max(xmax,uv.u*32.f);
        ymin=std::min(ymin,uv.v*32.f);ymax=std::max(ymax,uv.v*32.f);
    }
    const unsigned x0=unsigned(bound(xmin-1.f,0.f,31.f)),x1=unsigned(bound(xmax+1.f,0.f,31.f));
    const unsigned y0=unsigned(bound(ymin-1.f,0.f,31.f)),y1=unsigned(bound(ymax+1.f,0.f,31.f));
    const uint32_t range=(~uint32_t(0)<<x0)&(~uint32_t(0)>>(31u-x1));
    for(unsigned y=y0;y<=y1;++y)
        if(p.visible[side][y]&range)return true;
    return false;
}

} // namespace detail

inline void prepare(Profile &p, Kind kind) {
    if(!p.supported)return;
    // Different accepted colours of the same cut share the same positions,
    // UVs and neutral shade values. Keep palette data in the atlas; applying
    // the recipe colours here would double-tint already composed art.
    const bool preset=p.cut!=CharacterPresets::Cut::None;
    auto push=[&](const CharacterModel::Face&f){
        if(!preset || detail::visiblePresetFace(p,f))p.faces.push_back(f);
    };
    if(kind==Kind::Headwear) detail::hat(p,push);
    else if(kind==Kind::Control) detail::control(p,push);
    else emit(kind,presetCoverage(kind,p.cut,p.bottom),[&](const CharacterModel::Face&f){
        // The profile selected either the fixed preset reference coverage
        // or the existing actual native support. UV fitting itself is
        // identical and still samples only the exact garment atlas.
        detail::fitFace(p,f,push);
    });
    if(p.cut==CharacterPresets::Cut::Skirt)detail::skirt(p,push);
    if(preset && p.faces.empty()) {
        // A registered recipe can still be completely outside this rig after
        // native shifts or translucent composition. Refuse rather than make
        // its garment disappear.
        p.supported=false;
    }
}

template<class Emit>
void emit(Kind kind, const Profile &p, CharacterModel::Mask parts, Emit &&callback) {
    if(!p.valid || !(parts&coverage(kind)))return;
    if(!p.supported) {
        if(kind==Kind::Headwear)emit(kind,parts,callback); // legacy API; live caller falls back
        return;
    }
    for(const auto &f:p.faces)
        if(parts&CharacterModel::bit(f.part))callback(f);
}

} // namespace CharacterClothing
