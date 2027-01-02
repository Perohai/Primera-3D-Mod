// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "character_model.h"
#include "character_layers.h"
#include "character_preset_types.h"
#include "character_preset_reference.h"
#include "character_wide_headwear.h"
#include "character_kitty_headwear.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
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
    case C::Trousers:case C::Uniform:case C::Skirt:case C::BalloonUniform:return kind==Kind::Uniform;
    case C::Jacket:case C::Labcoat:case C::DrapedCoat:return kind==Kind::Outer;
    case C::Gloves:return kind==Kind::Gloves;
    case C::Boots:case C::OversizedShoes:case C::LinkedFootwear:return kind==Kind::Shoes;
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
    case C::Skirt:case C::BalloonUniform:return coverage(kind)&(upper&~bit(P::Pelvis));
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
    constexpr bool operator==(const Span &s) const { return left==s.left && right==s.right && count==s.count; }
};

// A built mesh may be shared, but a later coat/balloon interaction must not
// append faces to any other actor's mesh or to the cached prototype.
class GarmentFaces {
    using Storage=std::vector<CharacterModel::Face>;
    std::shared_ptr<Storage> data_;
    const Storage &read() const { static const Storage empty; return data_?*data_:empty; }
public:
    auto begin() const { return read().cbegin(); }
    auto end() const { return read().cend(); }
    auto size() const { return read().size(); }
    bool empty() const { return read().empty(); }
    const CharacterModel::Face &operator[](std::size_t i) const { return read()[i]; }
    void push_back(const CharacterModel::Face &f) {
        if(!data_) data_=std::make_shared<Storage>();
        else if(!data_.unique()) data_=std::make_shared<Storage>(*data_);
        data_->push_back(f);
    }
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
    GarmentFaces faces;
    unsigned drapedFaces=0; // source-opaque outer patches over enlarged uniform
    bool wideHeadwear=false; // exact separately source-pinned profile, never a generic width relaxation
    bool kittyHeadwear=false; // exact phased two-component source and observed tint
};
inline void prepare(Profile &p, Kind kind);
inline bool fitKittyHeadwear(Profile&p,const CharacterLayers::Atlas&a);

// Owned by the renderer that owns its appearance cache. Bounded, no process-
// wide TLS and no lock on the draw path. Compare the actual masks (not a
// fingerprint). Only positive, supported cut geometry can enter. A source
// frame, palette, reconstructed RGBA, actor ID or picking ID never enters.
class PresetMeshCache {
    struct Entry { Kind kind=Kind::Unknown; Profile shape; };
    std::array<Entry,16> entries_{};
    unsigned next_=0;
public:
    bool reuse(Kind k,Profile &p) const {
        if(!p.supported || p.cut==CharacterPresets::Cut::None) return false;
        for(const auto &e:entries_) {
            const auto &s=e.shape;
            if(k!=e.kind || !s.supported || s.cut!=p.cut || s.sides!=p.sides ||
               s.top!=p.top || s.bottom!=p.bottom || s.opaque!=p.opaque ||
               s.visible!=p.visible || s.covered!=p.covered || s.spans!=p.spans) continue;
            p.faces=s.faces;
            return true;
        }
        return false;
    }
    void remember(Kind k,const Profile &p) {
        if(!p.supported || p.cut==CharacterPresets::Cut::None || p.drapedFaces || p.faces.empty())return;
        entries_[next_]={k,p};
        next_=(next_+1u)%unsigned(entries_.size());
    }
};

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

inline Span shoeComponent(const Profile &p,unsigned side,unsigned row,bool left) {
    Span out;
    unsigned first=0,last=32;
    if(side<2) {
        const bool rightHalf=(side==0)==left;
        if(rightHalf)first=16;
        else last=15;
    }
    for(unsigned x=first;x<last;++x)if(p.opaque[side][row]&(uint32_t(1)<<x)) {
        out.left=std::min(out.left,uint8_t(x));out.right=std::max(out.right,uint8_t(x+1));++out.count;
    }
    return out;
}
inline bool supportedOversizedShoes(const Profile &p) {
    if(p.sides!=15u||p.top!=28||p.bottom!=32)return false;
    for(unsigned side=0;side<4;++side)for(unsigned y=28;y<32;++y) {
        if(p.visible[side][y]!=p.opaque[side][y])return false;
        if(side<2 && (p.opaque[side][y]&(1u<<15)))return false;
        for(bool left:{false,true}) {
            const auto span=shoeComponent(p,side,y,left);
            if(!span.visible()||span.count<2)return false;
        }
    }
    return true;
}

// A separately proved linked footwear cut must keep exactly two S/N
// foot components above the single sole bridge and the authored side
// heel extension. Do not enlarge a generic boot to cover joined art.
inline constexpr unsigned linkedBridgeX[]={15,15,12,19};
inline constexpr uint32_t linkedRows[4][4]={
    {0x00000,0x1f7c00,0x3f7e00,0x3ffe00},
    {0x00000,0x1f7c00,0x3f7e00,0x3ffe00},
    {0x20000,0x07e000,0x0fe000,0x0ff000},
    {0x04000,0x07e000,0x07f000,0x0ff000},
};
inline bool supportedLinkedFootwear(const Profile&p) {
    if(p.sides!=15u||p.top!=28||p.bottom!=32)return false;
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y) {
        const auto expected=y<28?0u:linkedRows[d][y-28];
        if(p.visible[d][y]!=expected||p.opaque[d][y]!=expected)return false;
    }
    return true;
}
inline constexpr unsigned linkedBridgeFaceCount=6;

// Exact full native alpha envelopes of the two reviewed source toggles.
// Both layouts are neutral geometry proof only; no state is inferred from
// a single observed view, and the composed atlas remains the material.
inline constexpr uint32_t drapedCoatRows[2][4][19]={
    {
        {0x000000u,0x0e3800u,0x1e3c00u,0x3e3e00u,0x7e3f00u,0x7e3f00u,0xfe3f80u,0xee3b80u,0xee3b80u,0xee3b80u,0x8e3880u,0x0e3800u,0x0e3800u,0x1e3c00u,0x1e3c00u,0x1ebc00u,0x1ebc00u,0x0eb800u,0x02a000u},
        {0x03e000u,0x0ff800u,0x1ffc00u,0x3ffe00u,0x7fff00u,0x7fff00u,0xffff80u,0xeffb80u,0xeffb80u,0xeffb80u,0x8ff880u,0x0ff800u,0x0ff800u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x0ff800u,0x03e000u},
        {0x000000u,0x0be000u,0x0bf000u,0x0bf800u,0x03f800u,0x03f800u,0x03f800u,0x03f800u,0x03f800u,0x03f800u,0x031800u,0x030800u,0x0b9800u,0x0bf800u,0x0ff800u,0x0ff800u,0x05f800u,0x05f800u,0x00f000u},
        {0x000000u,0x07d000u,0x0fd000u,0x1fd000u,0x1fc000u,0x1fc000u,0x1fc000u,0x1fc000u,0x1fc000u,0x1fc000u,0x18c000u,0x10c000u,0x19d000u,0x1fd000u,0x1ff000u,0x1ff000u,0x1fa000u,0x1fa000u,0x0f0000u},
    },
    {
        {0x000000u,0x0e3800u,0x1e3c00u,0x3e3e00u,0x7e3f00u,0x7e3f00u,0xff7f80u,0xeffb80u,0xeffb80u,0xeffb80u,0x8ff880u,0x0ff800u,0x0ff800u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x0ff800u,0x07f000u},
        {0x03e000u,0x0ff800u,0x1ffc00u,0x3ffe00u,0x7fff00u,0x7fff00u,0xffff80u,0xeffb80u,0xeffb80u,0xeffb80u,0x8ff880u,0x0ff800u,0x0ff800u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x1ffc00u,0x0ff800u,0x03e000u},
        {0x000000u,0x0be000u,0x0bf000u,0x0bf800u,0x03f800u,0x07f800u,0x07f800u,0x0ff800u,0x0ff800u,0x0ff800u,0x0f1800u,0x0f0800u,0x0f9800u,0x0ff800u,0x0ff800u,0x0ff800u,0x0ff800u,0x07f800u,0x07f000u},
        {0x000000u,0x07d000u,0x0fd000u,0x1fd000u,0x1fc000u,0x1fe000u,0x1fe000u,0x1ff000u,0x1ff000u,0x1ff000u,0x18f000u,0x10f000u,0x19f000u,0x1ff000u,0x1ff000u,0x1ff000u,0x1ff000u,0x1fe000u,0x0fe000u},
    },
};
inline bool supportedDrapedCoat(const Profile&p) {
    if(p.sides!=15u||p.top!=9||p.bottom!=28)return false;
    for(const auto&variant:drapedCoatRows){
        bool exact=true;
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y){
            const uint32_t expected=y>=9&&y<28?variant[d][y-9]:0u;
            exact&=p.opaque[d][y]==expected&&p.visible[d][y]==expected;
        }
        if(exact)return true;
    }
    return false;
}

inline Span balloonLegComponent(const Profile &p,unsigned side,unsigned row,bool left) {
    Span out;unsigned first=0,last=32;
    if(side<2) {
        const bool rightHalf=(side==0)==left;
        if(rightHalf)first=16;else last=16;
    }
    for(unsigned x=first;x<last;++x)if(p.opaque[side][row]&(uint32_t(1)<<x)) {
        out.left=std::min(out.left,uint8_t(x));out.right=std::max(out.right,uint8_t(x+1));++out.count;
    }
    return out;
}
inline bool supportedBalloonUniform(const Profile&p) {
    if(p.sides!=15u||p.top>=12||p.bottom!=29)return false;
    for(unsigned side=0;side<4;++side) {
        for(unsigned y=18;y<28;++y) {
            const auto &r=p.spans[side][y];
            if(!r.visible()||r.count!=r.right-r.left||r.count<5||r.count>20)return false;
            if(p.opaque[side][y]!=(((uint32_t(1)<<r.count)-1u)<<r.left))return false;
        }
        if(side<2&&(p.opaque[side][28]&(1u<<15)))return false;
        for(bool left:{false,true})if(!balloonLegComponent(p,side,28,left).visible())return false;
    }
    return true;
}

inline Profile profile(Kind kind, const CharacterLayers::Atlas &atlas,
                       CharacterPresets::Cut cut = CharacterPresets::Cut::None,
                       PresetMeshCache *meshCache=nullptr) {
    using namespace CharacterLayers;
    Profile p;
    const auto r = CharacterClothing::role(kind);
    bool exact=true;
    for(unsigned side=0;side<4;++side)
        exact &= !(atlas.approximateRoles[side]&bit(r));
    if((cut==CharacterPresets::Cut::Skirt||cut==CharacterPresets::Cut::OversizedShoes||
            cut==CharacterPresets::Cut::BalloonUniform||cut==CharacterPresets::Cut::LinkedFootwear||
            cut==CharacterPresets::Cut::DrapedCoat)&&
            (!exact||!compatiblePreset(kind,cut)))return p;
    if(cut==CharacterPresets::Cut::OversizedShoes||cut==CharacterPresets::Cut::LinkedFootwear||
            cut==CharacterPresets::Cut::DrapedCoat)
        for(unsigned side=0;side<4;++side)
            if((atlas.approximateOpacityRoles[side]|atlas.approximateColorRoles[side])&bit(r))return p;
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
                // Do not treat an almost transparent unexpected linked
                // pixel as a proved gap. The new topology is fully binary.
                if((p.cut==CharacterPresets::Cut::LinkedFootwear||p.cut==CharacterPresets::Cut::DrapedCoat)&&
                        atlas.rgba[pos+3]&&atlas.rgba[pos+3]!=255)
                    return Profile{};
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
    if (kind == Kind::Headwear) {
        p.supported = p.valid && p.top < 12 && p.bottom <= 17 && widest <= 22;
        if(!p.supported && p.top==0 && p.bottom==12 && p.sides==15 && widest==23 &&
                CharacterWideHeadwear::proof(atlas)) {
            p.supported=true;
            p.wideHeadwear=true;
        }
        if(!p.supported&&p.top==2&&p.bottom==19&&p.sides==15&&widest==11&&
                CharacterKittyHeadwear::proof(atlas)) {
            p.supported=true;p.kittyHeadwear=true;
        }
    } else if (kind == Kind::Control) {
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
    if(p.cut==C::OversizedShoes&&!supportedOversizedShoes(p))p.supported=false;
    if(p.cut==C::LinkedFootwear) {
        if(!supportedLinkedFootwear(p))p.supported=false;
        // All observed sides show the same fixed bridge swatch. Only that
        // common real RGBA may be sampled by the neutral closure caps.
        const auto bridge=[&](unsigned side){
            return atlas.rgba.data()+4*((size_t(rowIndex)*32+31)*width+side*32+linkedBridgeX[side]);
        };
        for(unsigned side=1;side<4;++side)
            if(!std::equal(bridge(0),bridge(0)+4,bridge(side)))p.supported=false;
    }
    if(p.cut==C::BalloonUniform&&!supportedBalloonUniform(p))p.supported=false;
    if(p.cut==C::DrapedCoat&&!supportedDrapedCoat(p))p.supported=false;
    if(p.supported&&p.kittyHeadwear) {
        if(!fitKittyHeadwear(p,atlas))p.supported=false;
    } else if(p.supported && !(meshCache && meshCache->reuse(kind,p))) {
        prepare(p,kind);
        if(meshCache)meshCache->remember(kind,p);
    }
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

struct ShoeRing {
    float z,x0,x1,y0,y1;
    Point point(unsigned k) const {
        constexpr float xs[]={.09f,.91f,1.f,1.f,.91f,.09f,0.f,0.f};
        constexpr float ys[]={0.f,0.f,.09f,.91f,1.f,1.f,.91f,.09f};
        return {lerp(x0,x1,xs[k]),lerp(y0,y1,ys[k]),z};
    }
};
// Five boundaries cover the actual four opaque native footwear rows;
// the sole rests on the existing floor, never below it.
inline constexpr float shoeHeight(unsigned row) {
    constexpr float z[]={2.65f,1.80f,.95f,.32f,0.f};
    return z[row-28];
}
inline ShoeRing oversizedShoeRing(const Profile &p,unsigned row,bool left) {
    const auto foot=left?Part::FootL:Part::FootR,shin=left?Part::ShinL:Part::ShinR;
    const float cx=left?2.2f:-2.2f,z=shoeHeight(row);
    ShoeRing r{z,100.f,-100.f,100.f,-100.f};
    const unsigned lo=std::max(28u,row-1),hi=std::min(31u,row);
    // Each actual S/N half supplies its own component width; both profile
    // frames prove the enlarged toe depth. Anchor at its actual ankle
    // instead of stretching a standard five-pixel foot UV to a thin box.
    for(unsigned y=lo;y<=hi;++y)for(unsigned d=0;d<4;++d) {
        const auto span=shoeComponent(p,d,y,left),base=shoeComponent(p,d,28,left);
        const float center=.5f*(base.left+base.right);
        if(d<2) {
            const float f=d==0?1.f:-1.f;
            const float a=cx+f*.60f*(float(span.left)-center),b=cx+f*.60f*(float(span.right)-center);
            r.x0=std::min(r.x0,std::min(a,b));r.x1=std::max(r.x1,std::max(a,b));
        } else {
            const float f=d==2?1.f:-1.f;
            const float a=.2f+f*.68f*(float(span.left)-center),b=.2f+f*.68f*(float(span.right)-center);
            r.y0=std::min(r.y0,std::min(a,b));r.y1=std::max(r.y1,std::max(a,b));
        }
    }
    // Cover the real neutral foot/shin at this interval, not a
    // second guessed ankle. No connected sole across both actual limbs.
    auto skin=[&](Part part,float q) {
        const auto &s=CharacterModel::detail::shapes[unsigned(part)];
        if(q<s.rings[0].z||q>s.rings[s.n-1].z)return;
        unsigned k=0;while(k+2<s.n&&q>s.rings[k+1].z)++k;
        const auto &a=s.rings[k],&b=s.rings[k+1];
        const float t=bound((q-a.z)/(b.z-a.z),0.f,1.f),x=lerp(a.x,b.x,t),y=lerp(a.y,b.y,t);
        const float w=lerp(a.w,b.w,t)*1.12f+.27f,d=lerp(a.d,b.d,t)*1.12f+.27f;
        r.x0=std::min(r.x0,x-w);r.x1=std::max(r.x1,x+w);
        r.y0=std::min(r.y0,y-d);r.y1=std::max(r.y1,y+d);
    };
    const float bottom=shoeHeight(std::min(32u,row+1)),top=shoeHeight(std::max(28u,row-1));
    for(Part part:{foot,shin}) {
        skin(part,bottom);skin(part,z);skin(part,top);
        const auto &s=CharacterModel::detail::shapes[unsigned(part)];
        for(unsigned k=0;k<s.n;++k)if(s.rings[k].z>bottom&&s.rings[k].z<top)skin(part,s.rings[k].z);
    }
    if(left)r.x0=std::max(r.x0,.06f);else r.x1=std::min(r.x1,-.06f);
    return r;
}
inline UV oversizedShoeUV(const ShoeRing &r,Point q,Side side,const Span&span,unsigned row) {
    const float x=bound(((q.x-r.x0)/(r.x1-r.x0)-.09f)/.82f,0.f,1.f);
    const float y=bound(((q.y-r.y0)/(r.y1-r.y0)-.09f)/.82f,0.f,1.f);
    const float u=side==Side::Back?1.f-x:side==Side::Right?y:side==Side::Left?1.f-y:x;
    return {lerp(float(span.left)+.5f,float(span.right)-.5f,u)/32.f,(float(row)+.5f)/32.f};
}
template<class Emit>void oversizedShoes(const Profile &p,Emit&&out) {
    constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,
                           Side::Front,Side::Front,Side::Right,Side::Back};
    constexpr float shade[]={.80f,.80f,.91f,.98f,.98f,.98f,.86f,.80f};
    for(bool left:{false,true}) {
        const Part part=left?Part::FootL:Part::FootR;
        for(unsigned y=28;y<32;++y) {
            const auto hi=oversizedShoeRing(p,y,left),lo=oversizedShoeRing(p,y+1,left);
            for(unsigned k=0;k<8;++k) {
                const unsigned j=(k+1)%8;const auto side=walls[k];
                const auto span=shoeComponent(p,CharacterModel::atlasColumn(side),y,left);
                Face f{part,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},shade[k]};
                for(unsigned i=0;i<4;++i)f.uv[i]=oversizedShoeUV(i<2?lo:hi,f.p[i],side,span,y);
                out(f);
            }
        }
        // Actual opaque sole stripe, not a new hidden underside pattern.
        // Top remains an ankle opening; the sloping walls carry toe art.
        const auto sole=oversizedShoeRing(p,32,left);
        const auto span=shoeComponent(p,0,31,left);
        auto end=[&](unsigned a,unsigned b,unsigned c,unsigned d) {
            Face f{part,Side::Bottom,{sole.point(d),sole.point(c),sole.point(b),sole.point(a)}, {},.70f};
            for(unsigned j=0;j<4;++j)f.uv[j]=oversizedShoeUV(sole,f.p[j],Side::Front,span,31);
            out(f);
        };
        end(0,1,2,3);end(0,3,4,7);end(4,5,6,7);
    }
}

#include "character_linked_footwear.h"

inline constexpr float balloonHeight(unsigned row) {
    constexpr float z[]={16.2f,15.5f,14.7f,13.85f,13.f,12.2f,10.4f,8.6f,6.9f,5.2f,3.5f,2.2f};
    return z[row-18];
}
inline SkirtRing balloonEnvelope(const Profile&p,unsigned row) {
    if(row==18)return skirtRing(p,18); // attach to the same lower torso
    const float z=balloonHeight(row);
    auto native=[&](unsigned y) {
        const auto &s=p.spans[0][y],&n=p.spans[1][y],&e=p.spans[2][y],&w=p.spans[3][y];
        return Radius{.76f*std::max({spanRadius(s,15.5f,true),spanRadius(s,15.5f,false),
                                   spanRadius(n,15.5f,true),spanRadius(n,15.5f,false)}),
             .68f*std::max(spanRadius(e,15.5f,false),spanRadius(w,16.5f,true)),
             .68f*std::max(spanRadius(e,15.5f,true),spanRadius(w,16.5f,false))};
    };
    const auto a=native(row-1),b=native(std::min(28u,row));
    Radius skin{};
    constexpr Part parts[]={Part::Torso,Part::Pelvis,Part::ThighL,Part::ThighR,Part::ShinL,Part::ShinR};
    const float lo=balloonHeight(std::min(29u,row+1)),hi=balloonHeight(std::max(18u,row-1));
    for(Part part:parts) {
        const auto&s=CharacterModel::detail::shapes[unsigned(part)];
        auto at=[&](float q) {
            if(q<s.rings[0].z||q>s.rings[s.n-1].z)return;
            unsigned k=0;while(k+2<s.n&&q>s.rings[k+1].z)++k;
            const auto&x=s.rings[k],&y=s.rings[k+1];
            const float f=bound((q-x.z)/(y.z-x.z),0.f,1.f),cx=lerp(x.x,y.x,f),cy=lerp(x.y,y.y,f);
            const float w=lerp(x.w,y.w,f),d=lerp(x.d,y.d,f);
            skin.width=std::max(skin.width,std::abs(cx)+w);
            skin.rear=std::max(skin.rear,d-cy);skin.front=std::max(skin.front,d+cy);
        };
        at(z);at(lo);at(hi);
        for(unsigned k=0;k<s.n;++k)if(s.rings[k].z>lo&&s.rings[k].z<hi)at(s.rings[k].z);
    }
    return {{z,std::max(skin.width*1.12f+.27f,(a.width+b.width)*.5f),
            std::max(skin.rear*1.12f+.27f,(a.rear+b.rear)*.5f),
            std::max(skin.front*1.12f+.27f,(a.front+b.front)*.5f)},.20f};
}
struct BalloonLegRing {
    SkirtRing envelope;float inner;bool left;
    Point point(unsigned k) const {
        const auto &r=envelope;
        const Point x=left?Point{inner,-r.rear,r.z}:r.point(0);
        if(left) {
            const Point pts[]={x,r.point(1),r.point(2),r.point(3),r.point(4),{inner,r.front,r.z}};
            return pts[k];
        }
        const Point pts[]={x,{-inner,-r.rear,r.z},{-inner,r.front,r.z},r.point(5),r.point(6),r.point(7)};
        return pts[k];
    }
};
inline BalloonLegRing balloonLegRing(const Profile&p,unsigned row,bool left) {
    // Above the actual ankle/cuff split the two leg panels meet at the
    // centre of the inflated waist, sharing the same outer ring. Only
    // below the actual source gap do they separate into two openings.
    const float inner=row<=27?0.f:row==28?.18f:.42f;
    return {balloonEnvelope(p,row),inner,left};
}
inline UV balloonLegUV(const BalloonLegRing &r,Point q,Side side,const Span&span,unsigned row) {
    const auto&e=r.envelope;const float top=e.width*(1.f-e.chamfer);
    const float x=r.left?(q.x-r.inner)/(top-r.inner):(q.x+top)/(top-r.inner);
    const float y=bound(((q.y+e.rear)/(e.rear+e.front)-.5f*e.chamfer)/(1.f-e.chamfer),0.f,1.f);
    const float f=side==Side::Back?1.f-bound(x,0.f,1.f):
                  side==Side::Right?y:side==Side::Left?1.f-y:bound(x,0.f,1.f);
    return {lerp(float(span.left)+.5f,float(span.right)-.5f,f)/32.f,(float(row)+.5f)/32.f};
}
template<class Emit>void balloonUniform(const Profile&p,Emit&&out) {
    constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,
                           Side::Front,Side::Front,Side::Right,Side::Back};
    for(unsigned y=18;y<23;++y) {
        const auto hi=balloonEnvelope(p,y),lo=balloonEnvelope(p,y+1);
        for(unsigned k=0;k<8;++k){
            const unsigned j=(k+1)%8;const auto side=walls[k];
            const auto&span=p.spans[CharacterModel::atlasColumn(side)][y];
            Face f{Part::Pelvis,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},CharacterModel::detail::shade(side)};
            for(unsigned i=0;i<4;++i)f.uv[i]=skirtUV(i<2?lo:hi,f.p[i],side,span,y);
            out(f);
        }
    }
    constexpr Side leftWalls[]={Side::Back,Side::Back,Side::Left,Side::Front,Side::Front,Side::Right};
    constexpr Side rightWalls[]={Side::Back,Side::Left,Side::Front,Side::Front,Side::Right,Side::Back};
    for(bool left:{false,true})for(unsigned y=23;y<29;++y) {
        const auto hi=balloonLegRing(p,y,left),lo=balloonLegRing(p,y+1,left);
        const Part part=y<27?(left?Part::ThighL:Part::ThighR):(left?Part::ShinL:Part::ShinR);
        for(unsigned k=0;k<6;++k){
            // Shared internal seam has no visible exterior fabric before the
            // actual source cuff gap. Do not draw coincident facing panels.
            if(y<27&&(left?k==5:k==1))continue;
            const unsigned j=(k+1)%6;const auto side=(left?leftWalls:rightWalls)[k];
            const auto span=balloonLegComponent(p,CharacterModel::atlasColumn(side),y,left);
            if(!span.visible())continue;
            Face f{part,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},CharacterModel::detail::shade(side)};
            for(unsigned i=0;i<4;++i)f.uv[i]=balloonLegUV(i<2?lo:hi,f.p[i],side,span,y);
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
inline Radius wideHeadwearRadius(const Profile&p,unsigned boundary) {
    const unsigned a=std::max(unsigned(p.top),boundary?boundary-1:0);
    const unsigned b=std::min(unsigned(p.bottom)-1,boundary);
    const auto ra=nativeHeadRadius(p,a),rb=nativeHeadRadius(p,b);
    Radius r{std::max(ra.width,rb.width),std::max(ra.rear,rb.rear),std::max(ra.front,rb.front)};
    const float z0=hatHeight(float(std::min(boundary+1,unsigned(p.bottom))));
    const float z1=hatHeight(float(std::max(boundary?boundary-1:0,unsigned(p.top))));
    // Every actual skull cross-section between adjacent patch boundaries,
    // including rings inside the source interval, clears the fitted shell.
    auto include=[&](float z){const auto skin=skinEnvelope(z);
        r.width=std::max(r.width,skin.width);r.rear=std::max(r.rear,skin.rear);r.front=std::max(r.front,skin.front);
    };
    include(z0);include(z1);
    const auto&shape=CharacterModel::detail::shapes[unsigned(Part::Head)];
    for(unsigned i=0;i<shape.n;++i)if(shape.rings[i].z>=z0&&shape.rings[i].z<=z1)include(shape.rings[i].z);
    return r;
}
template<class Emit> void hat(const Profile &p, Emit &&out) {
    if(p.wideHeadwear) {
        CharacterWideHeadwear::emit(p,wideHeadwearRadius,hatHeight,out);
        return;
    }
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


#include "character_draped_coat.h"

// The inflated costume torso has native edge trim outside the generic
// body UV after ordinary regional fitting. Resample only its actual trunk
// rows over its own chamfered cross-section; arms keep their independent
// source intervals. Do not stretch the whole shirt around each limb.
inline UV balloonTorsoUV(Point q,Side side,const Span&span,unsigned row) {
    const auto&s=CharacterModel::detail::shapes[unsigned(Part::Torso)];
    constexpr float grow=clearance(Kind::Uniform,Part::Torso);
    const float z[]={s.rings[0].z-grow*.30f,s.rings[1].z,s.rings[2].z+grow*.30f};
    const unsigned k=q.z>z[1]?1u:0u;
    const float t=bound((q.z-z[k])/(z[k+1]-z[k]),0.f,1.f);
    const auto &a=s.rings[k],&b=s.rings[k+1];
    const float w=lerp(a.w,b.w,t)+grow,d=lerp(a.d,b.d,t)+grow,c=lerp(a.y,b.y,t);
    const float x=bound((.5f*(q.x/w+1.f)-.5f*s.chamfer)/(1.f-s.chamfer),0.f,1.f);
    const float y=bound((.5f*((q.y-c)/d+1.f)-.5f*s.chamfer)/(1.f-s.chamfer),0.f,1.f);
    const float u=side==Side::Back?1.f-x:side==Side::Right?y:side==Side::Left?1.f-y:x;
    return {lerp(float(span.left)+.5f,float(span.right)-.5f,u)/32.f,(float(row)+.5f)/32.f};
}
template<class Emit>void balloonTorso(const Profile&p,const Face&f,Emit&&out) {
    if(f.side==Side::Top||f.side==Side::Bottom){fitFace(p,f,out);return;}
    const float bottom=f.uv[0].v*32.f,top=f.uv[3].v*32.f;
    if(bottom-top<1e-4f){fitFace(p,f,out);return;}
    const unsigned first=unsigned(bound(top,0.f,31.f)),last=unsigned(bound(bottom,0.f,31.f));
    const auto native=nativeRange(Part::Torso,f.side);
    const unsigned x0=unsigned(bound(native.lo,0.f,31.f)),x1=unsigned(bound(native.hi,0.f,31.f));
    for(unsigned row=first;row<=last;++row) {
        const float high=std::max(top,float(row)),low=std::min(bottom,float(row+1));
        if(low-high<1e-4f)continue;
        Span span;
        const auto bits=p.visible[CharacterModel::atlasColumn(f.side)][row];
        for(unsigned x=x0;x<=x1;++x)if(bits&(uint32_t(1)<<x)){
            span.left=std::min(span.left,uint8_t(x));span.right=std::max(span.right,uint8_t(x+1));++span.count;
        }
        if(!span.visible())continue;
        const float u=(bottom-low)/(bottom-top),v=(bottom-high)/(bottom-top);
        Face q=f;
        q.p[0]=mix(f.p[0],f.p[3],u);q.p[1]=mix(f.p[1],f.p[2],u);
        q.p[2]=mix(f.p[1],f.p[2],v);q.p[3]=mix(f.p[0],f.p[3],v);
        for(unsigned j=0;j<4;++j)q.uv[j]=balloonTorsoUV(q.p[j],q.side,span,row);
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
    else if(kind==Kind::Shoes&&p.cut==CharacterPresets::Cut::OversizedShoes)detail::oversizedShoes(p,push);
    else if(kind==Kind::Shoes&&p.cut==CharacterPresets::Cut::LinkedFootwear) {
        if(!detail::linkedFootwear(p,push)||p.faces.size()<=linkedBridgeFaceCount) {
            p.supported=false;p.faces=GarmentFaces{};
        }
    }
    else if(kind==Kind::Outer&&p.cut==CharacterPresets::Cut::DrapedCoat) {
        if(!detail::drapedCoat(p,push)||p.faces.empty()||p.faces.size()>1200) {
            p.supported=false;p.faces=GarmentFaces{};
        }
    }
    else if(kind==Kind::Control) detail::control(p,push);
    else emit(kind,presetCoverage(kind,p.cut,p.bottom),[&](const CharacterModel::Face&f){
        // The profile selected either the fixed preset reference coverage
        // or the existing actual native support. UV fitting itself is
        // identical and still samples only the exact garment atlas.
        if(p.cut==CharacterPresets::Cut::BalloonUniform&&f.part==CharacterModel::Part::Torso)
            detail::balloonTorso(p,f,push);
        else detail::fitFace(p,f,push);
    });
    if(p.cut==CharacterPresets::Cut::Skirt)detail::skirt(p,push);
    if(p.cut==CharacterPresets::Cut::BalloonUniform)detail::balloonUniform(p,push);
    if(preset && p.faces.empty()) {
        // A registered recipe can still be completely outside this rig after
        // native shifts or translucent composition. Refuse rather than make
        // its garment disappear.
        p.supported=false;
    }
}

// Separate lower rear extension only after proving its exact source
// material and clearance against actual supported body and garment meshes.
inline bool fitKittyHeadwear(Profile&p,const CharacterLayers::Atlas&a) {
    using namespace CharacterLayers;
    std::vector<CharacterModel::Face> support;
    CharacterModel::emitBody(CharacterModel::allParts,[&](const auto&f){support.push_back(f);});
    for(auto k:{Kind::Uniform,Kind::Outer,Kind::Shoes,Kind::Gloves}){
        const auto r=role(k);if(!(a.roles&bit(r)))continue;
        const auto g=profile(k,a,a.presetCuts[unsigned(r)]);
        if(!g.supported)return false;
        for(const auto&f:g.faces)support.push_back(f);
    }
    return CharacterKittyHeadwear::geometry(p,a,support,detail::wideHeadwearRadius,detail::hatHeight);
}

// A generic narrow overcoat cannot hide the enlarged volume by depth
// alone. Drape its later actual opaque source texels over corresponding
// native uniform UVs on the existing balloon surface. Other clothing
// profiles and all source alpha remain unchanged. Clip to the recorded
// source-over mask, not to a guessed coat silhouette or body identity.
inline bool drapeOuterOverBalloon(Profile&outer,const Profile&uniform,const CharacterLayers::Atlas&atlas) {
    using R=CharacterLayers::Role;
    using CharacterModel::Part;using CharacterModel::Face;using CharacterModel::Point;
    if(outer.supported&&outer.cut==CharacterPresets::Cut::DrapedCoat) {
        // This drape fits the actual regular rig and ordinary uniform
        // clearance. Expanded independent uniform shells need their own
        // source-order interaction proof before a coat can pass.
        if(uniform.valid&&(uniform.cut==CharacterPresets::Cut::Skirt||
                          uniform.cut==CharacterPresets::Cut::BalloonUniform))return false;
        for(unsigned d=0;d<4;++d)if((atlas.approximateRoles[d]|atlas.approximateColorRoles[d]|
                atlas.approximateOpacityRoles[d])&CharacterLayers::bit(R::Uniform))return false;
        return true;
    }
    if(uniform.cut!=CharacterPresets::Cut::BalloonUniform||!outer.supported)return true;
    auto outward=[](Point q,Part part) {
        float cx=0.f;
        if(part==Part::ThighL||part==Part::ShinL)cx=2.2f*detail::bound((12.2f-q.z)/1.8f,0.f,1.f);
        if(part==Part::ThighR||part==Part::ShinR)cx=-2.2f*detail::bound((12.2f-q.z)/1.8f,0.f,1.f);
        const float x=q.x-cx,y=q.y,n=std::sqrt(x*x+y*y);
        if(n>1e-5f){q.x+=.10f*x/n;q.y+=.10f*y/n;}
        return q;
    };
    // Borrowed whole alternate source art cannot prove this interaction.
    for(unsigned side=0;side<4;++side)
        if(atlas.approximateRoles[side]&CharacterLayers::bit(R::Outer)) {
            for(unsigned y=18;y<29;++y)if(uniform.opaque[side][y]&outer.opaque[side][y])return false;
        }
    for(const auto&f:uniform.faces) {
        if(f.part!=Part::Pelvis&&f.part!=Part::ThighL&&f.part!=Part::ThighR&&
                f.part!=Part::ShinL&&f.part!=Part::ShinR)continue;
        const unsigned side=CharacterModel::atlasColumn(f.side),y=unsigned(f.uv[0].v*32.f);
        if(y<18||y>=29)continue;
        const uint32_t mask=atlas.outerOverUniformOpaque[side][y];
        if(!mask)continue;
        // The source-shaped row walls use constant v and parallel u
        // edges. A future different shape must establish its own clipping
        // policy rather than paint material outside certified overlap.
        if(std::abs(f.uv[0].u-f.uv[3].u)>1e-5f||std::abs(f.uv[1].u-f.uv[2].u)>1e-5f||
                std::abs(f.uv[0].v-f.uv[1].v)>1e-5f||std::abs(f.uv[0].v-f.uv[2].v)>1e-5f||
                std::abs(f.uv[0].v-f.uv[3].v)>1e-5f)return false;
        const float ua=f.uv[0].u,ub=f.uv[1].u,l=std::min(ua,ub),r=std::max(ua,ub);
        auto emit=[&](float a,float b,float u0,float u1) {
            Face q=f;
            q.p[0]=outward(detail::mix(f.p[0],f.p[1],a),f.part);
            q.p[1]=outward(detail::mix(f.p[0],f.p[1],b),f.part);
            q.p[2]=outward(detail::mix(f.p[3],f.p[2],b),f.part);
            q.p[3]=outward(detail::mix(f.p[3],f.p[2],a),f.part);
            q.uv[0].u=q.uv[3].u=u0;q.uv[1].u=q.uv[2].u=u1;
            outer.faces.push_back(q);++outer.drapedFaces;
        };
        if(std::abs(ua-ub)<1e-6f) {
            const unsigned x=unsigned(detail::bound(ua*32.f,0.f,31.f));
            if(mask&(uint32_t(1)<<x))emit(0.f,1.f,ua,ub);
            continue;
        }
        for(unsigned x=0;x<32;) {
            if(!(mask&(uint32_t(1)<<x))){++x;continue;}
            const unsigned first=x;while(x<32&&(mask&(uint32_t(1)<<x)))++x;
            const float start=std::max(l,float(first)/32.f),end=std::min(r,float(x)/32.f);
            if(end-start<1e-6f)continue;
            const float a=(start-ua)/(ub-ua),b=(end-ua)/(ub-ua);
            const float us=std::max(start,(float(first)+.0001f)/32.f);
            const float ue=std::min(end,(float(x)-.0001f)/32.f);
            if(b>a)emit(a,b,us,ue);else emit(b,a,ue,us);
        }
    }
    return true;
}


// Conservative native source-over backing for a subpixel seam of the
// opaque drape. The profile and source mask have already been built from
// the untouched individual garment rows. Copy only the exact final later
// opaque Outer material over an exactly covered Uniform pixel, after
// accessory/geometry fitting and before GPU upload. This is NOT a new
// alpha, palette or hidden garment, and a different outfit rebuilds raw
// garment rows. Partial/borrowed cover never earns this backup.
inline bool backBalloonDrape(const CharacterLayers::Atlas &atlas,const Profile&uniform,
                             const Profile&outer,std::vector<unsigned char>&render) {
    using namespace CharacterLayers;
    render.clear();
    if(uniform.cut!=CharacterPresets::Cut::BalloonUniform||!outer.supported)return true;
    for(unsigned side=0;side<4;++side)for(unsigned y=18;y<29;++y) {
        const uint32_t mask=atlas.outerOverUniformOpaque[side][y];
        for(unsigned x=0;x<32;++x)if(mask&(uint32_t(1)<<x)) {
            const size_t u=((size_t(row(Role::Uniform))*cell+y)*width+side*cell+x)*4;
            const size_t o=((size_t(row(Role::Outer))*cell+y)*width+side*cell+x)*4;
            if(atlas.rgba[u+3]!=255||atlas.rgba[o+3]!=255)return false;
            if(render.empty())render=atlas.rgba; // preserve raw component atlas for evidence/fitting
            std::copy_n(atlas.rgba.data()+o,4,render.data()+u);
        }
    }
    return true;
}

template<class Emit>
void emit(Kind kind, const Profile &p, CharacterModel::Mask parts, Emit &&callback) {
    if(!p.valid || !(parts&coverage(kind)))return;
    if(!p.supported) {
        if(kind==Kind::Headwear)emit(kind,parts,callback); // legacy API; live caller falls back
        return;
    }
    for(size_t i=0;i<p.faces.size();++i) {
        const auto &f=p.faces[i];
        if(p.cut==CharacterPresets::Cut::LinkedFootwear&&i+linkedBridgeFaceCount>=p.faces.size()) {
            constexpr auto both=CharacterModel::bit(CharacterModel::Part::FootL)|CharacterModel::bit(CharacterModel::Part::FootR);
            if((parts&both)==both)callback(f);
        } else if(parts&CharacterModel::bit(f.part))callback(f);
    }
}

} // namespace CharacterClothing
