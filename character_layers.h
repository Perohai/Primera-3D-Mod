// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>
#include "character_preset_types.h"

namespace CharacterLayers {
// Role and region come from the image that is already drawn, not from a mob type or inventory.
// Keep the old numeric roles stable (including Overlay); new face classes are
// distinct evidence for the renderer but do not mint body or garment parts.
enum class Role : uint8_t {
    Unknown, Body, Detail, Uniform, Outer, Shoes, Gloves, Headwear, Overlay,
    Hair, FacialHair, Eyes, Lips, Control, Backpack, Headset, Mask
};
enum class Region : uint8_t { None, Head, Chest, LeftArm, RightArm, LeftLeg, RightLeg };
struct Hint {
    Role role = Role::Unknown;
    Region region = Region::None;
    uint8_t mask = 0;  // Matching native DMI orientations: S,N,E,W,SE,SW,NE,NW.
    uint32_t group = 0;
};
inline constexpr uint64_t ambiguousView = ~uint64_t(0);
namespace Catalog {
struct Entry {
    uint64_t hash;
    Hint hint;
};
// Tests of the compositor may run without game assets. A full build always generates this table;
// a missing catalogue never promotes an unknown mob to a human.
#if __has_include("character_layers.generated.h")
#include "character_layers.generated.h"
#else
inline constexpr uint64_t viewHashes[][4] = {{0,0,0,0}};
inline constexpr Entry entries[] = {{0,{}}};
inline constexpr uint64_t largeOverlay64[] = {0};
inline constexpr uint64_t nativeOnlyOverlay[] = {0};
inline constexpr uint64_t neutralVestViews[][5] = {{0,0,0,0,0}};
inline constexpr uint64_t neutralGloveViews[][6] = {{0,0,0,0,0,0}};
inline constexpr uint64_t cardinalGarmentViews[][6] = {{0,0,0,0,0,0}};
#endif
} // namespace Catalog

inline Hint classify(uint64_t hash, unsigned w, unsigned h) {
    if (!hash)
        return {};
    if (w == 64 && h == 64 && std::binary_search(std::begin(Catalog::largeOverlay64),
                                                std::end(Catalog::largeOverlay64), hash))
        return {Role::Overlay, Region::None, 0xff, 0};
    if (w != 32 || h != 32)
        return {};
    auto end = std::end(Catalog::entries);
    auto it = std::lower_bound(std::begin(Catalog::entries), end, hash,
                               [](const Catalog::Entry &a, uint64_t b) { return a.hash < b; });
    return it != end && it->hash == hash ? it->hint : Hint{};
}
// Exact ambiguous candidate control overlays must stay as the received
// native artwork, not use an arbitrary aliased DMI family's camera view.
inline bool nativeOnlyOverlay(uint64_t hash,unsigned w,unsigned h) {
    return hash && w == 32 && h == 32 &&
           std::binary_search(std::begin(Catalog::nativeOnlyOverlay),
                              std::end(Catalog::nativeOnlyOverlay),hash);
}
// Exact, separately audited neutral vest directional source. Its alternative
// alpha masks agree across all aliases; uncertain unseen accent colours are
// omitted in favor of the observed neutral palette, never a sideways bitmap.
// A zero result grants no alternative proof for other garments.
inline uint64_t neutralVestView(uint64_t hash,unsigned w,unsigned h,unsigned side) {
    if(!hash||w!=32||h!=32||side>=4)return 0;
    auto end=std::end(Catalog::neutralVestViews);
    auto it=std::lower_bound(std::begin(Catalog::neutralVestViews),end,hash,
        [](const auto &entry,uint64_t key){return entry[0]<key;});
    return it!=end&&(*it)[0]==hash?(*it)[side+1]:0;
}
// Exact same-native-cardinal consensus on ordinary inherited-direction
// worn sprites. No row is emitted unless every source family compatible
// with this actual cardinal agrees on every alternative; a dirs8 or
// unknown-role alias vetoes it. Return Ambiguous for absence, not blank.
template<size_t N> inline uint64_t conditionedView(const uint64_t (&table)[N][6],
        uint64_t hash,unsigned w,unsigned h,unsigned nativeSide,unsigned side) {
    if(!hash||w!=32||h!=32||nativeSide>=4||side>=4)return ambiguousView;
    const auto key=std::make_pair(hash,uint64_t(nativeSide));
    auto end=std::end(table);
    auto it=std::lower_bound(std::begin(table),end,key,
        [](const auto &entry,const auto &k){return std::make_pair(entry[0],entry[1])<k;});
    return it!=end&&(*it)[0]==hash&&(*it)[1]==nativeSide?(*it)[2+side]:ambiguousView;
}
inline uint64_t cardinalGarmentView(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide,unsigned side) {
    return conditionedView(Catalog::cardinalGarmentViews,hash,w,h,nativeSide,side);
}
// Separately approved observed-palette neutral glove: exact alpha,
// only uncertain unseen accents omitted, not an exact directional claim.
inline uint64_t neutralGloveView(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide,unsigned side) {
    return conditionedView(Catalog::neutralGloveViews,hash,w,h,nativeSide,side);
}
// 0 = deliberately empty in that direction. Ambiguous = keep only the *observed* live art,
// e.g. the same front image belongs to two hairstyles with different side views.
inline uint64_t expectedViewHash(Hint hint, unsigned side) {
    if (!hint.group || hint.group >= std::size(Catalog::viewHashes) || side >= 4)
        return ambiguousView;
    return Catalog::viewHashes[hint.group][side];
}
// No implied phase from the common front or an observed hair pigment.
inline uint8_t kittyHeadwearPhase(Hint hint) {
#ifdef PRIMERA_KITTY_HEADWEAR_PROOF
    if(hint.role!=Role::Headwear || hint.region!=Region::None || !hint.mask ||
            (hint.mask&(hint.mask-1)) || hint.mask>8)return 255;
    for(unsigned p=0;p<5;++p){
        if(!(Catalog::kittyHeadwearNativeMask[p]&hint.mask))continue;
        bool same=true;
        for(unsigned d=0;d<4;++d)same&=expectedViewHash(hint,d)==Catalog::kittyHeadwearFrames[p][d];
        if(same)return uint8_t(p);
    }
#else
    (void)hint;
#endif
    return 255;
}
// Exact source RGB and actual opaque layer tint. Integer nearest agrees
// with the compositor's opaque round(x*c/255); no half-integer ties.
inline bool kittyHeadwearFrame(unsigned phase,unsigned side,const unsigned char*raw,uint32_t tint=0xffffffffu){
#ifdef PRIMERA_KITTY_HEADWEAR_PROOF
    if(phase>=5||side>=4||!raw||(tint>>24)!=255)return false;
    const auto &offsets=Catalog::kittyHeadwearPigmentOffsets[phase];
    const auto &colors=Catalog::kittyHeadwearPigments;
    unsigned index=offsets[side],end=offsets[side+1];
    if(index>end||end>std::size(colors))return false;
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        const auto*q=raw+4*(32*y+x);
        const bool opaque=Catalog::kittyHeadwearAlpha[phase][side][y]&(uint32_t(1)<<x);
        if(q[3]!=(opaque?255:0))return false;
        if(!opaque)continue;
        if(index>=end)return false;
        const uint32_t src=colors[index++];
        for(unsigned c=0;c<3;++c){
            const unsigned base=(src>>(8*c))&255u,mult=(tint>>(8*c))&255u;
            if(q[c]!=(base*mult+127u)/255u)return false;
        }
    }
    return index==end;
#else
    (void)phase;(void)side;(void)raw;(void)tint;return false;
#endif
}
// Exact static rainbow jumpskirt, a distinct on-mob family whose raw
// role and all four alternate frames were already accepted. Select the
// same short skirt cut as the authored GAGS source without granting a new
// role, a hidden palette, or a wardrobe/job-based exception.
inline constexpr uint64_t shortSkirtFrames[]={
    0x6af8d61672b0a616ull,0x4734c094d6ed16b2ull,
    0xfc14f77fa6902975ull,0x75e035fe982228e9ull};
inline bool staticShortSkirt(Hint hint) {
    if(hint.role!=Role::Uniform||hint.region!=Region::None||!hint.mask||
            (hint.mask&(hint.mask-1))||hint.mask>8)return false;
    for(unsigned d=0;d<4;++d)
        if(expectedViewHash(hint,d)!=shortSkirtFrames[d])return false;
    return true;
}
// A complete source turnaround for the oversized twin footwear shape.
// The front/rear bytes coincide; actual body cardinal, not the shoe
// fingerprint or an occupation, selects the native orientation.
inline constexpr uint64_t oversizedShoeFrames[]={
    0x68e9af6e613c9625ull,0x68e9af6e613c9625ull,
    0x5c04ef05909d07dbull,0xa8f30da55e7cf48full};
inline bool staticOversizedShoes(Hint hint) {
    if(hint.role!=Role::Shoes||hint.region!=Region::None||!hint.mask||(hint.mask&~15u))return false;
    for(unsigned d=0;d<4;++d)
        if(expectedViewHash(hint,d)!=oversizedShoeFrames[d])return false;
    return true;
}
// Exact known balloon-cut uniform source turnarounds. Colour variants
// use the same reusable shape; no job/type identifier enters the resolver.
inline constexpr uint64_t balloonUniformFrames[][4]={
{0x1b875e982b156bb6ull,0x4ee0949e1c2e0a67ull,0xc2d795970854bc3aull,0x256396eb0aed6586ull}, // clown
{0x8065b2a438664e20ull,0x9123c13554cc2e4eull,0x720b0dcdb82b5c9bull,0x6206d17d53c4f29bull}, // blueclown
{0x6fc10752cc4cc48bull,0x103d3632d486aab4ull,0x1e9c952628b10964ull,0xc637a56ecb7f70f8ull}, // greenclown
{0x758ca19c0dd68157ull,0x3a28b44252b4c6a3ull,0xe8bf9d61e06da16full,0xfd124fa05d05f517ull}, // yellowclown
{0x9dbfa1f42395d449ull,0xccde5a7b173a3a28ull,0xdef2803b98a358bdull,0x492c84bf5e3ee771ull}, // purpleclown
{0xdd06bab95b2d6e02ull,0x8d7397290aa27e83ull,0x20b8813bc138c944ull,0x8d5e646bf4f7eaf4ull}, // orangeclown
{0x944031162306253cull,0xfc8d34e26490d715ull,0x8ff9c75441c9d232ull,0x016995331ab899e6ull}, // rainbowclown
};
inline bool staticBalloonUniform(Hint hint) {
    if(hint.role!=Role::Uniform||hint.region!=Region::None||!hint.mask||(hint.mask&~15u))return false;
    for(const auto &frames:balloonUniformFrames) {
        bool match=true;
        for(unsigned d=0;d<4;++d)match&=expectedViewHash(hint,d)==frames[d];
        if(match)return true;
    }
    return false;
}
// Must match asset_utils.fingerprint and the runtime texture hash: hidden RGB does not matter.
inline uint64_t fingerprint32(const unsigned char *rgba) {
    if (!rgba)
        return 0;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned i = 0; i < 32 * 32; ++i, rgba += 4)
        for (unsigned c = 0; c < 4; ++c) {
            unsigned char b = c == 3 || rgba[3] ? rgba[c] : 0;
            hash = (hash ^ b) * 1099511628211ull;
        }
    return hash;
}

// A few eye pixels can match several unrelated catalogue roles. When the caller
// has already positively identified a chest, retaining at most four native
// pixels verbatim as an unclassified detail is preferable to replacing a
// whole human with a card. This does not classify an actor or grant a garment
// slot. Never use for transformed, shifted or recolour-matrix layers.
inline bool tinyVisualDetail32(const unsigned char *rgba) {
    if (!rgba)
        return false;
    int xmin = 32, ymin = 32, xmax = -1, ymax = -1;
    unsigned count = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            if (!rgba[(y * 32 + x) * 4 + 3])
                continue;
            if (++count > 4)
                return false;
            xmin = std::min(xmin, x); ymin = std::min(ymin, y);
            xmax = std::max(xmax, x); ymax = std::max(ymax, y);
        }
    return count && xmax - xmin < 8 && ymax - ymin < 8;
}

// Do not enroll a live layer whose alpha matrix erased all of the *received*
// frame just because a different DMI side would have had visible colours.
inline bool visibleAfterMatrix32(const unsigned char *rgba, uint32_t tint, const float *matrix) {
    if (!rgba || !(tint >> 24) || !matrix)
        return false;
    for (unsigned i = 0; i < 32 * 32; ++i, rgba += 4) {
        float a = matrix[19];
        for (unsigned c = 0; c < 4; ++c)
            a += (rgba[c] / 255.f) * matrix[c * 4 + 3];
        if (std::isfinite(a) && std::clamp(a, 0.f, 1.f) * float(tint >> 24) >= .5f)
            return true;
    }
    return false;
}

inline constexpr unsigned cell = 32, width = cell * 4;
inline constexpr unsigned eyeRow = 8, firstBodyRow = 9;
inline constexpr unsigned regionCount = static_cast<unsigned>(Region::RightLeg);
inline constexpr unsigned backpackRow = firstBodyRow + regionCount;
inline constexpr unsigned headsetRow = backpackRow+1;
inline constexpr unsigned maskRow = headsetRow+1;
inline constexpr unsigned height = cell * (maskRow+1);
inline constexpr unsigned bodyRow(Region region) {
    return firstBodyRow + static_cast<unsigned>(region) - 1;
}
// Exact standard human iris frames from the pinned on-body human_eyes.dmi.
// A hash can collide with a tiny unrelated mark. The caller additionally
// requires a proven native upright human, original 32px position and facing.
inline constexpr unsigned nativeEyeMask(uint64_t hash) {
    switch (hash) {
    case 0xfb07ee2cedbbf641ull: case 0xe03dcbb8d56064c1ull: return 1u;
    case 0x985521013b55bb41ull: return 4u;
    case 0x7566310d65346a01ull: return 8u;
    default: return 0u;
    }
}
enum class NativeIris : uint8_t { None, Left, Right };
// These pairs are exact pinned one-texel white source states. Only the
// same already observed anatomical iris may be projected into its other
// canonical view; the opposite/missing iris and rear remain absent.
inline constexpr NativeIris nativeIris(uint64_t hash) {
    switch (hash) {
    case 0xfb07ee2cedbbf641ull: case 0x985521013b55bb41ull: return NativeIris::Left;
    case 0xe03dcbb8d56064c1ull: case 0x7566310d65346a01ull: return NativeIris::Right;
    default: return NativeIris::None;
    }
}
inline constexpr int irisX(NativeIris iris,unsigned side) {
    return iris == NativeIris::Left ? (side == 0 ? 14 : side == 2 ? 18 : -1) :
           iris == NativeIris::Right ? (side == 0 ? 16 : side == 3 ? 13 : -1) : -1;
}
inline bool exactObservedIris(const unsigned char *rgba,uint64_t hash,unsigned nativeSide) {
    const int x = irisX(nativeIris(hash),nativeSide);
    if (!rgba || x < 0 || !(nativeEyeMask(hash)&(1u<<nativeSide))) return false;
    const unsigned at = 6*32+unsigned(x);
    for (unsigned i=0;i<1024;++i) {
        const auto *p=rgba+4*i;
        if (i == at) {
            if (p[0]!=255 || p[1]!=255 || p[2]!=255 || p[3]!=255) return false;
        } else if (p[3]) return false;
    }
    return true;
}
inline constexpr bool eyeTexel(unsigned side,int x,int y) {
    return y == 6 && (x == irisX(NativeIris::Left,side) ||
                     x == irisX(NativeIris::Right,side)) && x >= 0;
}
inline constexpr NativeIris irisAt(unsigned side,int x,int y) {
    if (!eyeTexel(side,x,y)) return NativeIris::None;
    return x == irisX(NativeIris::Left,side) ? NativeIris::Left : NativeIris::Right;
}
inline constexpr uint16_t eyeZoneBit(NativeIris iris,unsigned side,int x,int y) {
    const int ix=irisX(iris,side),dx=x-ix,dy=y-6;
    return ix>=0&&dx>=-1&&dx<=1&&dy>=-1&&dy<=1?uint16_t(1u<<((dy+1)*3+dx+1)):0;
}
inline constexpr uint16_t eyeCenterBit=1u<<4,allEyeZoneBits=0x1ffu;
inline constexpr bool eyeArtZone(unsigned side,int x,int y) {
    return eyeZoneBit(NativeIris::Left,side,x,y)||eyeZoneBit(NativeIris::Right,side,x,y);
}
enum FaceCover : uint8_t { NoseCover=1, MouthCover=2, AllFaceCover=3 };
// The fitted closed mouth is centered on native x15. Its actual
// three-texel support is x14..16; adjacent x17 collar pixels must not
// suppress an otherwise uncovered mouth.
inline constexpr uint8_t faceZone(unsigned side,int x,int y) {
    if(side==0)
        return uint8_t((x>=15&&x<=16&&y>=6&&y<=7?NoseCover:0)|
                       (x>=14&&x<=16&&y>=8&&y<=9?MouthCover:0));
    const bool profile=side==2?(x>=18&&x<=19):side==3?(x>=12&&x<=13):false;
    return profile?uint8_t((y==7?NoseCover:0)|(y>=8&&y<=9?MouthCover:0)):0;
}
inline constexpr int featureX(unsigned side) {
    return side==0?15:side==2?18:side==3?13:-1;
}
// The canonical one-texel receipt at y=6 remains untouched. The otherwise
// unused eye row has two 11x7 material glyphs for the fitted eye surfaces.
// These are artistic, not additional received game information.
inline constexpr unsigned eyeArtY = 12, eyeArtWidth = 11, eyeArtHeight = 7;
inline constexpr unsigned eyeArtX(NativeIris iris) {
    return iris == NativeIris::Left ? 1u : 17u;
}
using EyeRGBA = std::array<unsigned char,4>;
struct EyePalette {
    EyeRGBA sclera{{232,222,204,255}}, pupil{{28,24,22,255}}, outline{{96,68,56,255}};
    bool detailed = false;
};
inline constexpr EyeRGBA neutralIrisColor{{100,100,100,255}};
inline bool identityEyeMatrix(const float *matrix) {
    if (!matrix) return true;
    for(unsigned i=0;i<20;++i)
        if(matrix[i] != (i<16 && i%5==0 ? 1.f : 0.f)) return false;
    return true;
}
// Pinned _eyes.dm get_eyelid_overlays recolours the SAME canonical
// white iris sprite with HSL(head.draw_color), S *= .85, L *= .85.
// Native opaque Head tint gives that draw_color; conservative rounding
// tolerance avoids turning unconscious/fake-dead eyes into bright eyes.
inline EyeRGBA eyelidColor(uint32_t headTint) {
    const double r=(headTint&255u)/255., g=((headTint>>8)&255u)/255.,
                 b=((headTint>>16)&255u)/255.;
    const double hi=std::max({r,g,b}),lo=std::min({r,g,b}),d=hi-lo;
    double l=(hi+lo)*.5, h=0., sat=0.;
    if(d>0.) {
        sat=d/(1.-std::abs(2.*l-1.));
        if(hi==r) h=(g-b)/d;
        else if(hi==g) h=2.+(b-r)/d;
        else h=4.+(r-g)/d;
        if(h<0.) h+=6.;
    }
    l*=.85; sat*=.85;
    const double c=(1.-std::abs(2.*l-1.))*sat,
                 x=c*(1.-std::abs(std::fmod(h,2.)-1.)),m=l-c*.5;
    double cr=0.,cg=0.,cb=0.;
    if(h<1.) {cr=c;cg=x;}
    else if(h<2.) {cr=x;cg=c;}
    else if(h<3.) {cg=c;cb=x;}
    else if(h<4.) {cg=x;cb=c;}
    else if(h<5.) {cr=x;cb=c;}
    else {cr=c;cb=x;}
    auto byte=[&](double a){return static_cast<unsigned char>(std::clamp(a+m,0.,1.)*255.+.5);};
    return {{byte(cr),byte(cg),byte(cb),255}};
}
inline bool resemblesEyelid(uint32_t eyeTint,uint32_t headTint) {
    const auto lid=eyelidColor(headTint);
    bool derived=true, skin=true;
    for(unsigned n=0;n<3;++n) {
        const int received=int((eyeTint>>(n*8))&255u);
        if(std::abs(received-int(lid[n]))>3)derived=false;
        if(std::abs(received-int((headTint>>(n*8))&255u))>3)skin=false;
    }
    return derived||skin;
}
inline constexpr bool isFaceDetail(Role r) {
    return r == Role::FacialHair || r == Role::Eyes || r == Role::Lips;
}
inline constexpr bool isFlatDetail(Role r) {
    return r == Role::Detail || isFaceDetail(r);
}
inline constexpr bool boundedOpacityRole(Role role) {
    switch(role) {
    case Role::Uniform:case Role::Outer:case Role::Shoes:case Role::Gloves:
    case Role::Headwear:case Role::Control:case Role::Backpack:return true;
    default:return false;
    }
}
inline constexpr int row(Role role) {
    switch (role) {
    case Role::Body: case Role::Detail:
    case Role::FacialHair: case Role::Eyes: case Role::Lips: return 0;
    case Role::Uniform: return 1;
    case Role::Outer: return 2;
    case Role::Shoes: return 3;
    case Role::Gloves: return 4;
    case Role::Headwear: return 5;
    case Role::Hair: return 6;
    case Role::Control: return 7;
    case Role::Backpack: return backpackRow;
    case Role::Headset: return headsetRow;
    case Role::Mask: return maskRow;
    default: return -1;
    }
}
inline constexpr bool presetCompatible(Role role, CharacterPresets::Cut cut) {
    using Cut = CharacterPresets::Cut;
    switch (cut) {
    case Cut::None: return true;
    case Cut::Tee: case Cut::Shirt: return role == Role::Uniform || role == Role::Outer;
    case Cut::Trousers: case Cut::Uniform: case Cut::Skirt: case Cut::BalloonUniform: return role == Role::Uniform;
    case Cut::Jacket: case Cut::Labcoat: case Cut::DrapedCoat: return role == Role::Outer;
    case Cut::Gloves: return role == Role::Gloves;
    case Cut::Boots: case Cut::OversizedShoes: case Cut::LinkedFootwear: return role == Role::Shoes;
    default: return false;
    }
}
inline constexpr unsigned bit(Role r) { return 1u << static_cast<unsigned>(r); }
inline constexpr unsigned bit(Region r) { return 1u << static_cast<unsigned>(r); }
inline constexpr bool eligible(unsigned regions) { return (regions & bit(Region::Chest)) != 0; }
// Source-space coverage only. A backpack/control/flat detail must
// not tint an unrelated limb or supply opaque skin backing.
inline constexpr bool coversSkin(Role role,Region r,unsigned y) {
    switch (role) {
    case Role::Uniform: case Role::Outer:
        return r != Region::None && (r != Region::Head || y >= 9);
    case Role::Shoes: return r == Region::LeftLeg || r == Region::RightLeg;
    case Role::Gloves: return r == Region::LeftArm || r == Region::RightArm;
    case Role::Headwear: return r == Region::Head || (r == Region::Chest && y <= 11);
    default: return false;
    }
}

struct Input {
    Hint hint; // Material class, not authorization to emit geometry.
    int x = 0, y = 0; // Relative to the 32x32 native body anchor, not the cropped composite.
    uint32_t tint = 0xffffffffu; // Native RGBA, R in low byte, not D3DCOLOR.
    const float *matrix = nullptr; // Optional 4x5 BYOND colour transform in column order.
    bool eyePatch = false; // exact standard one-texel iris; dedicated anatomical patch, not stretched skin
    uint8_t approximateSides = 0; // optional native art reuse; does not prove directional coverage
    CharacterPresets::Cut presetCut = CharacterPresets::Cut::None;
    uint8_t unprovenEyeSides = 0; // a later potential face cover lacks exact alternate art
    uint8_t approximateColorSides = 0; // separately audited neutral accent omission, exact alpha
    bool detailedEye = false; // positively proven open-iris styling; otherwise native-colour crease
    uint8_t unresolvedAlternateSides = 0; // separate exact-art proof for neutral accessory gate
    // Approved all-source same-native hair alias consensus. These masks
    // contain the UNION of actual source alpha in the target face zones,
    // not a reconstructed hairstyle or invented alternate texture.
    uint8_t consensusCoverSides = 0;
    std::array<std::array<uint16_t,2>,4> consensusEyeCover{};
    std::array<uint8_t,4> consensusFaceCover{};
    // An independently bounded source-pixel alpha union on an UNOBSERVED
    // cardinal only. Distinct from borrowed art and RGB-only estimates.
    // May conservatively cover confirmed skin/eyes; never supplies anatomy
    // or proves exact directional material/UV fitting.
    uint8_t approximateOpacitySides = 0;
};
// Evidence for an opaque, untransformed Detail drawn onto one separately
// owned surface. Sparse and cold-cache only: unaffected actors allocate no
// entries. Keep the actual previous pixel AND the later source pixel, not
// just a flag authorizing arbitrary colour differences in the finished row.
struct FlatSurfacePaint {
    // For a bounded source union only, these bits identify pixels with
    // identical opaque RGBA in *every* decoded candidate. They authorize
    // only local late paint, never the entire approximate silhouette.
    using CommonOwners = std::array<std::array<uint32_t,cell>,4>;
    const CommonOwners *commonOwners = nullptr;
    struct Stroke {
        uint16_t texel; // four 32x32 native cardinal frames
        std::array<unsigned char,4> before, source;
    };
    size_t layer = 0;
    bool safe = false, requiresCommonOwners = false;
    std::vector<Stroke> strokes;
    bool exactOwner(size_t texel) const {
        return texel<4*cell*cell && (!requiresCommonOwners || commonOwners) &&
            (!commonOwners || ((*commonOwners)[texel/(cell*cell)][(texel/cell)%cell] &
                               (uint32_t(1)<<(texel%cell))));
    }
    void record(size_t texel,const unsigned char *before,const unsigned char *source) {
        // Even an unchanged RGB can hide disputed ownership: the opaque
        // Detail may have landed on a different material in a real variant.
        if (!exactOwner(texel)) {safe=false;return;}
        if (std::equal(before,before+4,source)) return;
        if (before[3]!=255 || source[3]!=255 || strokes.size()>=4*cell*cell) {safe=false;return;}
        Stroke s{};s.texel=uint16_t(texel);
        std::copy_n(before,4,s.before.begin());
        std::copy_n(source,4,s.source.begin());
        strokes.push_back(s);
    }
};
struct Atlas {
    std::vector<unsigned char> rgba; // top-down, straight alpha, not BGRA or premultiplied
    unsigned roles = 0, regions = 0; // only parts with pixels after tint and matrix
    // Exact native skin silhouette before completing its regional texture.
    // Garment fit can use true overlap evidence; never treat synthetic skin
    // coverage (or a reused ambiguous alternate) as native garment pixels.
    std::array<std::array<std::array<uint32_t,cell>,4>,regionCount> bodySupport{};
    std::array<unsigned,4> approximateRoles{}; // per-side material rows with borrowed, not exact art
    std::array<unsigned,4> approximateColorRoles{}; // proven mask, neutral unseen accents
    std::array<unsigned,4> approximateOpacityRoles{}; // proven upper envelope, not exact alpha
    // Later source-proved opaque outer material over existing uniform art.
    // A separately bounded hidden opacity/colour decision remains marked
    // in the corresponding approximate role arrays; this is rendered
    // upper cover, not hidden exactness. Unbounded borrowed art grants
    // nothing. Used only by enlarged uniform drape, never new anatomy.
    std::array<std::array<uint32_t,cell>,4> outerOverUniformOpaque{};
    std::array<uint8_t,4> detailedEyeSides{}; // actual detailed iris bits (Left=1, Right=2)
    bool eyeAreaCovered = false; // any actual material overlaps a possible eye zone
    std::array<std::array<uint16_t,2>,4> eyeCover{}; // any-alpha union for neutral art
    std::array<std::array<uint16_t,2>,4> eyeClip{}; // opaque or unresolved neighbor for observed iris
    std::array<uint8_t,4> faceCover{}; // exact or conservatively unproved nose/mouth cover
    // A generic cut is allowed only when all visible sources in that slot
    // independently agree. Exact old layers and conflicting cuts keep the
    // pre-existing generic geometry, never grant a new material or region.
    std::array<CharacterPresets::Cut,static_cast<unsigned>(Role::Mask)+1> presetCuts{};
    // Per-atlas receipt, after exact raw four-side validation. Actual tint.
    uint8_t kittySourcePhase=255;
    uint32_t kittySourceTint=0;
};

inline unsigned char *eyeArtPixel(Atlas &atlas,unsigned side,NativeIris iris,unsigned x,unsigned y) {
    return atlas.rgba.data() +
        (size_t(eyeRow*cell+eyeArtY+y)*width+side*cell+eyeArtX(iris)+x)*4;
}
inline bool hasEyeArtwork(const Atlas &atlas,unsigned side,NativeIris iris) {
    if(side>=4 || iris==NativeIris::None || atlas.rgba.size()!=size_t(width)*height*4) return false;
    return atlas.rgba[(size_t(eyeRow*cell+eyeArtY+3)*width+side*cell+eyeArtX(iris)+5)*4+3]>8;
}
inline void writeEyeArtwork(Atlas &atlas,unsigned side,NativeIris iris,
                            const unsigned char *color,const EyePalette &palette,uint16_t cover=0) {
    if(side>=4 || iris==NativeIris::None || !color || color[3]<=8) return;
    constexpr const char *glyph[eyeArtHeight] = {
        "...OOOOO...","..OWIIIWO..",".OWWIPIWWO.","OWWIIPIIWWO",
        ".OWWIPIWWO.","..OWIIIWO..","...OOOOO..."
    };
    for(unsigned y=0;y<eyeArtHeight;++y) for(unsigned x=0;x<eyeArtWidth;++x) {
        char ch=palette.detailed ? glyph[y][x] : (y==3 && x>=3 && x<=7 ? 'I' : '.');
        // The fitted glyph is wider than the single received texel. Outer
        // synthetic edge columns/rows may fall into an adjacent source
        // hair pixel; clip only that edge. The central received iris uses
        // its exact native cover/blend, never this approximation.
        const int dx=x<2?-1:x>=9?1:0,dy=y==0?-1:y==6?1:0;
        if((dx||dy)&&(cover&(1u<<((dy+1)*3+dx+1))))ch='.';
        const unsigned char *src = ch=='I' ? color : ch=='O' ? palette.outline.data() :
            ch=='W' ? palette.sclera.data() : ch=='P' ? palette.pupil.data() : nullptr;
        auto *dst=eyeArtPixel(atlas,side,iris,x,y);
        if(src)std::copy_n(src,4,dst);
        else std::fill_n(dst,4,uint8_t(0));
    }
}

inline constexpr unsigned mouthArtX=11,mouthArtY=22,mouthArtWidth=11,mouthArtHeight=5;
inline void writeMouthArtwork(Atlas &atlas,const unsigned char *skin) {
    if(!skin||skin[3]<=8)return;
    // Generic closed mouth, no expression or guessed makeup. Derive its
    // small neutral shades entirely from actual observed visible head skin.
    EyeRGBA lip{{uint8_t(skin[0]*.84f),uint8_t(skin[1]*.73f),uint8_t(skin[2]*.70f),255}};
    EyeRGBA line{{uint8_t(skin[0]*.60f),uint8_t(skin[1]*.47f),uint8_t(skin[2]*.45f),255}};
    constexpr const char *glyph[mouthArtHeight] = {
        "...........","..SSSSSSS..",".SLLLLLLLS.","..SSSSSSS..","..........."
    };
    for(unsigned y=0;y<mouthArtHeight;++y)for(unsigned x=0;x<mouthArtWidth;++x) {
        auto *dst=atlas.rgba.data()+(size_t(eyeRow*cell+mouthArtY+y)*width+mouthArtX+x)*4;
        const char ch=glyph[y][x];
        if(ch=='L')std::copy_n(line.data(),4,dst);
        else if(ch=='S')std::copy_n(lip.data(),4,dst);
        else std::fill_n(dst,4,uint8_t(0));
    }
}

// Native top-down, 32x32 bounds of the assembled visible hair, not the
// player's hairstyle identifier or an assumption about hair under a helmet.
// right/bottom are exclusive; sides uses bits S,N,E,W. All fields remain
// empty/zero when no hair survives composition and the native alpha test.
struct HairExtent {
    uint8_t sides = 0, top = 32, bottom = 0, left = 32, right = 0;
    // Separate front/back and side silhouettes avoid widening a compact
    // scalp to the full depth of an observed ponytail in a profile view.
    std::array<uint8_t,4> leftBySide{{32,32,32,32}}, rightBySide{};
    std::array<uint8_t,4> topBySide{{32,32,32,32}}, bottomBySide{};
};
inline HairExtent hairExtent(const Atlas &atlas) {
    HairExtent result;
    if (!(atlas.roles & bit(Role::Hair)) || atlas.rgba.size() != size_t(width) * height * 4)
        return result;
    const unsigned first = unsigned(row(Role::Hair)) * cell;
    for (unsigned side = 0; side < 4; ++side)
        for (unsigned y = 0; y < cell; ++y)
            for (unsigned x = 0; x < cell; ++x) {
                size_t offset = (size_t(first + y) * width + side * cell + x) * 4;
                if (atlas.rgba[offset+3] <= 8)
                    continue;
                result.sides |= uint8_t(1u << side);
                result.top = std::min(result.top, uint8_t(y));
                result.bottom = std::max(result.bottom, uint8_t(y+1));
                result.left = std::min(result.left, uint8_t(x));
                result.right = std::max(result.right, uint8_t(x+1));
                result.leftBySide[side] = std::min(result.leftBySide[side], uint8_t(x));
                result.rightBySide[side] = std::max(result.rightBySide[side], uint8_t(x+1));
                result.topBySide[side] = std::min(result.topBySide[side], uint8_t(y));
                result.bottomBySide[side] = std::max(result.bottomBySide[side], uint8_t(y+1));
            }
    return result;
}

// Complete the *skin-only* 32px region from observed opaque texels. A native
// profile omits the far arm silhouette but still exposes the real hand (same
// BYOND arm datum and draw_colour); do not mistake that native occlusion for
// transparent 3D skin. Never run this on a blended eye/garment/detail pixel.
// Linear, deterministic multi-source BFS, only on an atlas cache miss.
inline bool completeSkin(std::vector<unsigned char> &rgba, unsigned row) {
    unsigned valid = 0;
    for (unsigned side = 0; side < 4; ++side) {
        auto pixel = [&](unsigned j) {
            return rgba.data() + (size_t(row * cell + j / cell) * width +
                                  side * cell + j % cell) * 4;
        };
        std::array<uint16_t,cell*cell> queue{};
        unsigned head = 0, tail = 0;
        for (unsigned j = 0; j < cell*cell; ++j) {
            auto p = pixel(j);
            if (p[3]) {
                if (p[3] != 255) return false; // not an ordinary opaque body
                queue[tail++] = static_cast<uint16_t>(j);
            }
        }
        if (!tail) continue;
        valid |= 1u << side;
        while (head < tail) {
            const unsigned j = queue[head++];
            auto visit = [&](unsigned k) {
                auto p = pixel(k);
                if (!p[3]) {
                    std::copy_n(pixel(j),4,p);
                    queue[tail++] = static_cast<uint16_t>(k);
                }
            };
            if (j % cell) visit(j-1);
            if (j % cell + 1 < cell) visit(j+1);
            if (j >= cell) visit(j-cell);
            if (j + cell < cell*cell) visit(j+cell);
        }
    }
    if (!valid) return false;
    // Intentionally blank side of an already positively proven region.
    // Borrow only completed skin from that SAME region; never another limb.
    unsigned source = 0;
    while (!(valid & (1u << source))) ++source;
    for (unsigned side = 0; side < 4; ++side) {
        if (valid & (1u << side)) continue;
        for (unsigned y = 0; y < cell; ++y) {
            auto p = rgba.data() + (size_t(row * cell+y)*width + source*cell)*4;
            auto dst = rgba.data() + (size_t(row * cell+y)*width + side*cell)*4;
            std::copy_n(p,cell*4,dst);
        }
    }
    return true;
}

// Resolve(index, side, rgba) returns true with nullptr for a known blank view (e.g. the
// reverse of a face detail), false on decoding failure. The pointer must span 4096 bytes until
// the next callback. Four cardinal columns belong to the actor; rotating the camera does not
// change the atlas. This is called on a cache miss, not on each draw, pick or camera turn.
template <class Resolve> bool buildAtlas(const std::vector<Input> &inputs, Resolve resolve, Atlas &out,
                                         FlatSurfacePaint *paint=nullptr) {
    // Source ownership is local to this trial. Never keep receipts across
    // retries, appearance/actor changes or a failed compositor invocation.
    if (paint) {
        paint->strokes.clear();
        paint->requiresCommonOwners=false;
        paint->safe=paint->layer<inputs.size() && inputs[paint->layer].hint.role==Role::Backpack &&
            std::count_if(inputs.begin(),inputs.end(),[](const Input&l){return l.hint.role==Role::Backpack;})==1;
        if (paint->safe) {
            const Input &bag=inputs[paint->layer];
            paint->requiresCommonOwners=bag.approximateOpacitySides||bag.approximateColorSides;
            // A bounded union without exact per-pixel evidence cannot
            // authorize a new paint operation. The older unchanged
            // approximate bag path is unaffected.
            if (bag.approximateSides || bag.unresolvedAlternateSides ||
                    (paint->requiresCommonOwners && !paint->commonOwners)) paint->safe=false;
        }
    }
    if (inputs.empty() || inputs.size() > 96)
        return false;
    unsigned candidates = 0;
    for (const Input &l : inputs) {
        if (row(l.hint.role) < 0 || !presetCompatible(l.hint.role,l.presetCut) ||
            l.x < -31 || l.y < -31 || l.x > 31 || l.y > 31 ||
            static_cast<unsigned>(l.hint.region) > static_cast<unsigned>(Region::RightLeg))
            return false;
        if (l.matrix)
            for (unsigned i = 0; i < 20; ++i)
                if (!std::isfinite(l.matrix[i]))
                    return false;
        if (l.hint.role == Role::Body && (l.tint >> 24) != 0)
            candidates |= bit(l.hint.region);
    }
    if (!eligible(candidates))
        return false;

    Atlas result;
    result.rgba.assign(size_t(width) * height * 4, 0);
    size_t kittyLayer=inputs.size();unsigned heads=0;uint8_t kittyPhase=255;
    for(size_t i=0;i<inputs.size();++i)if(inputs[i].hint.role==Role::Headwear){
        ++heads;const auto &l=inputs[i];
        if(!l.x&&!l.y&&!l.matrix&&(l.tint>>24)==255){
            const auto phase=kittyHeadwearPhase(l.hint);
            if(phase!=255){kittyLayer=i;kittyPhase=phase;}
        }
    }
    if(heads!=1)kittyLayer=inputs.size();

    // Unmodelled cosmetic details (shirt markings, IDs, earrings) stay on the nearest
    // surface *already drawn at this texel* rather than disappearing behind an opaque shirt.
    std::array<uint8_t, width * cell> surface{}, owner{};
    std::array<std::array<EyePalette,2>,4> eyePalettes{};
    std::array<bool,static_cast<unsigned>(Role::Mask)+1> cutSeen{};
    bool skirtSeen=false, oversizedSeen=false, balloonSeen=false, linkedSeen=false, drapedSeen=false;
    // Keep marks separate until after skin completion. Only a true
    // source-space Body pixel grants a region; details never grant anatomy.
    std::vector<unsigned char> marks(size_t(width) * cell * regionCount * 4, 0);
    auto skinPixel = [&](Region region, size_t offset) {
        return result.rgba.data() + (size_t(bodyRow(region))*cell*width + offset)*4;
    };
    auto markPixel = [&](Region region, size_t offset) {
        return marks.data() + (size_t(static_cast<unsigned>(region)-1)*cell*width + offset)*4;
    };
    auto blend = [](unsigned char *dst, const float *color) {
        const float alpha = color[3], oldAlpha = dst[3] / 255.f;
        const float newAlpha = alpha + oldAlpha * (1.f - alpha);
        for (unsigned c = 0; c < 3; ++c) {
            const float channel = (color[c] * alpha + dst[c] / 255.f * oldAlpha * (1.f-alpha)) / newAlpha;
            dst[c] = static_cast<unsigned char>(255.f * std::clamp(channel,0.f,1.f)+.5f);
        }
        dst[3] = static_cast<unsigned char>(std::clamp(newAlpha,0.f,1.f)*255.f+.5f);
    };
    for (size_t i = 0; i < inputs.size(); ++i) {
        const Input &l = inputs[i];
        if ((l.tint >> 24) == 0)
            continue;
        const bool staticSkirt=staticShortSkirt(l.hint),staticShoes=staticOversizedShoes(l.hint),
                   staticBalloon=staticBalloonUniform(l.hint);
        const auto cut=staticSkirt?CharacterPresets::Cut::Skirt:
                       staticShoes?CharacterPresets::Cut::OversizedShoes:
                       staticBalloon?CharacterPresets::Cut::BalloonUniform:l.presetCut;
        if((staticSkirt||staticShoes||staticBalloon)&&(l.x||l.y||(l.tint>>24)!=255||l.approximateSides||
                         l.approximateColorSides||l.approximateOpacitySides||l.unresolvedAlternateSides||
                         l.presetCut!=CharacterPresets::Cut::None))return false;
        const unsigned baseRow = static_cast<unsigned>(row(l.hint.role));
        bool visible = false;
        float tint[4];
        for (unsigned c = 0; c < 4; ++c)
            tint[c] = ((l.tint >> (8 * c)) & 255) / 255.f;
        for (unsigned side = 0; side < 4; ++side) {
            const unsigned char *image = nullptr;
            if (!resolve(i, side, image))
                return false;
            if(i==kittyLayer && (!kittyHeadwearFrame(kittyPhase,side,image)||
                    l.approximateSides||l.approximateColorSides||l.approximateOpacitySides||
                    l.unresolvedAlternateSides||l.unprovenEyeSides||l.consensusCoverSides))
                return false; // no partial profile or guessed phase
            if((staticSkirt||staticShoes||staticBalloon)&&(!image||
                    fingerprint32(image)!=expectedViewHash(l.hint,side)))
                return false;
            // A real head-area covering layer whose alternate is unknown
            // cannot prove the iris is exposed on that side. Suppress only
            // the already enrolled eye texels for that alternate, never
            // manufacture an opaque cover or remove the actual native eye.
            if (l.unprovenEyeSides & (1u<<side)) {
                for (auto iris : {NativeIris::Left,NativeIris::Right}) {
                    const int x=irisX(iris,side);
                    if(x<0)continue;
                    std::fill_n(result.rgba.data()+
                        (size_t(eyeRow*cell+6)*width+side*cell+unsigned(x))*4,4,uint8_t(0));
                    if(l.hint.role!=Role::Body&&!l.eyePatch) {
                        result.eyeCover[side][unsigned(iris)-1]|=allEyeZoneBits;
                        result.eyeClip[side][unsigned(iris)-1]|=allEyeZoneBits;
                    }
                }
                if(l.hint.role!=Role::Body&&!l.eyePatch)result.faceCover[side]|=AllFaceCover;
            }
            if(l.consensusCoverSides&(1u<<side)) {
                for(auto iris:{NativeIris::Left,NativeIris::Right}) {
                    const int x=irisX(iris,side);
                    if(x<0)continue;
                    const auto mask=l.consensusEyeCover[side][unsigned(iris)-1];
                    result.eyeCover[side][unsigned(iris)-1]|=mask;
                    result.eyeClip[side][unsigned(iris)-1]|=mask;
                    if(mask&eyeCenterBit)
                        std::fill_n(result.rgba.data()+
                            (size_t(eyeRow*cell+6)*width+side*cell+unsigned(x))*4,4,uint8_t(0));
                    if(mask)result.eyeAreaCovered=true;
                }
                result.faceCover[side]|=l.consensusFaceCover[side];
            }
            if(l.approximateOpacitySides & (1u<<side)) {
                // Only source-proved alternate clothing/accessory cover;
                // neither the received side nor unbounded art nor anatomy.
                if(!image||!l.hint.mask||(l.hint.mask&(l.hint.mask-1))||l.hint.mask>8||
                    (l.hint.mask&(1u<<side))||(l.approximateSides&(1u<<side))||
                    !boundedOpacityRole(l.hint.role))return false;
                bool visibleEnvelope=false;
                for(unsigned p=0;p<32u*32u;++p)visibleEnvelope|=image[4*p+3]!=0;
                if(!visibleEnvelope)return false;
                result.approximateOpacityRoles[side] |= bit(l.hint.role);
            }
            if (!image)
                continue;
            if (l.approximateSides & (1u << side))
                result.approximateRoles[side] |= bit(l.hint.role);
            if (l.approximateColorSides & (1u << side))
                result.approximateColorRoles[side] |= bit(l.hint.role);
            for (int y = 0; y < int(cell); ++y)
                for (int x = 0; x < int(cell); ++x) {
                    const unsigned char *src = image + (cell * y + x) * 4;
                    if (!src[3] && !l.matrix)
                        continue;
                    float in[4], color[4];
                    for (unsigned c = 0; c < 4; ++c)
                        in[c] = src[c] / 255.f;
                    for (unsigned c = 0; c < 4; ++c) {
                        float v = in[c];
                        if (l.matrix) {
                            v = l.matrix[16 + c];
                            for (unsigned j = 0; j < 4; ++j)
                                v += in[j] * l.matrix[j * 4 + c];
                            if (!std::isfinite(v))
                                return false;
                        }
                        color[c] = std::clamp(v, 0.f, 1.f) * tint[c];
                    }
                    const float alpha = color[3];
                    if (alpha * 255.f < .5f)
                        continue;
                    int px = x + l.x, py = y + l.y;
                    if (px < 0 || py < 0 || px >= int(cell) || py >= int(cell))
                        return false; // Never silently lose extended/transformed art.
                    const size_t offset = size_t(py) * width + side * cell + unsigned(px);
                    if(!l.eyePatch && l.hint.role!=Role::Body) {
                        for(auto iris:{NativeIris::Left,NativeIris::Right}) {
                            const auto mask=eyeZoneBit(iris,side,px,py);
                            if(mask) {
                                result.eyeCover[side][unsigned(iris)-1]|=mask;
                                // A known translucent lens remains an exact
                                // source-over material (including white and
                                // pupil), not an opaque missing glyph edge.
                                if(alpha*255.f>=254.5f)
                                    result.eyeClip[side][unsigned(iris)-1]|=mask;
                                result.eyeAreaCovered=true;
                            }
                        }
                        result.faceCover[side]|=faceZone(side,px,py);
                    }
                    if(l.hint.role==Role::Uniform)
                        result.outerOverUniformOpaque[side][unsigned(py)]&=~(uint32_t(1)<<unsigned(px));
                    else if(l.hint.role==Role::Outer&&alpha*255.f>=254.5f&&
                            !(l.approximateSides&(1u<<side))&&
                            result.rgba[(size_t(row(Role::Uniform))*cell*width+offset)*4+3]==255)
                        result.outerOverUniformOpaque[side][unsigned(py)]|=uint32_t(1)<<unsigned(px);
                    unsigned target = baseRow;
                    if (isFlatDetail(l.hint.role))
                        target = surface[offset];
                    else
                        surface[offset] = static_cast<uint8_t>(target);
                    // Preserve native skin on its own region rather than sampling
                    // the overlapping 2D silhouette from another limb.
                    if (l.hint.role == Role::Body) {
                        if (l.hint.region == Region::None || alpha * 255.f < 254.5f)
                            return false; // body alpha is not a skin cutout
                        owner[offset] = static_cast<uint8_t>(l.hint.region);
                        if (!(l.approximateSides & (1u << side)))
                            result.bodySupport[owner[offset]-1][side][unsigned(py)] |= uint32_t(1) << unsigned(px);
                        blend(skinPixel(l.hint.region,offset),color);
                        std::fill_n(markPixel(l.hint.region,offset),4,uint8_t(0));
                    }
                    auto eye = result.rgba.data() + (size_t(eyeRow)*cell*width+offset)*4;
                    // A later exact flat lens/mask blends over an existing
                    // iris exactly as in the native sprite. Flat detail is
                    // part of the underlying material, not a second mesh:
                    // leaving a bright raw iris on top would ignore the
                    // observed translucent glass. Never mint an absent iris,
                    // and do not double-blend separate hair/helmet shells.
                    if (!l.eyePatch && isFlatDetail(l.hint.role) &&
                            !(l.unprovenEyeSides & (1u<<side)) &&
                            eye[3] > 8 && alpha*255.f < 254.5f) {
                        blend(eye,color);
                        const auto iris=irisAt(side,px,py);
                        if(iris!=NativeIris::None) {
                            auto &p=eyePalettes[side][unsigned(iris)-1];
                            if(p.detailed) {
                                blend(p.sclera.data(),color);
                                blend(p.pupil.data(),color);
                                blend(p.outline.data(),color);
                            }
                        }
                    }
                    // Hair is now on a separate enlarged shell. A later
                    // opaque native overlay (e.g. helmet) must occlude it at
                    // exactly the corresponding cardinal texel, rather than
                    // relying on approximate cap/helmet depth to hide it.
                    // Partial coverage is still blended by the renderer.
                    if (alpha * 255.f >= 254.5f) {
                        auto erase = [&](Role role) {
                            auto *hidden = result.rgba.data() +
                                (size_t(row(role)) * cell * width + offset) * 4;
                            std::fill_n(hidden, 4, uint8_t(0));
                        };
                        if (target != unsigned(row(Role::Hair)))
                            erase(Role::Hair);
                        if (!l.eyePatch)
                            std::fill_n(eye,4,uint8_t(0));
                        // Exact opaque hair can cover eyes/beard already
                        // painted into its native head pixel. Back only that
                        // confirmed overlapping head texel, never a blank
                        // native area or a translucent/open portion of hair.
                        if (l.hint.role == Role::Hair &&
                                (skinPixel(Region::Head,offset)[3] > 8 || markPixel(Region::Head,offset)[3] > 8))
                            blend(markPixel(Region::Head,offset),color);
                        // Skin backing is completed later from actual opaque
                        // material seeds. If an exact later worn layer really
                        // covers an exact native skin pixel of this same
                        // region, use that observed garment texel as backing.
                        // This keeps sealed armour closed at mesh seams while
                        // preserving native open collars/visors/short sleeves.
                        // A separately proved upper alpha envelope may only
                        // add conservative cover/backing on an unseen side;
                        // its role is marked non-exact above and cannot
                        // authorize a new skin region or exact UV fit.
                        const auto region = static_cast<Region>(owner[offset]);
                        if (region != Region::None && coversSkin(l.hint.role,region,unsigned(py)) &&
                                !(l.approximateSides & (1u << side)) &&
                                (result.bodySupport[owner[offset]-1][side][unsigned(py)] & (uint32_t(1) << unsigned(px)))) {
                            blend(skinPixel(region,offset),color);
                            std::fill_n(markPixel(region,offset),4,uint8_t(0));
                        }
                        // Back the separate helmet shell with the exact
                        // observed, tinted opaque helmet texel where the
                        // existing body was visible. Its approximate UVs
                        // can differ from the tapered face: don't let that
                        // expose a hidden eye/skin, or punch a head-shaped
                        // gap. Never add coverage in an empty body texel;
                        // open visors/partial-alpha native art remain intact.
                        if (l.hint.role == Role::Headwear && !(i==kittyLayer&&y>=8)) {
                            // Separated rear extension is not a visor and must
                            // not seed synthetic head backing outside the body.
                            auto *backing = result.rgba.data() + offset * 4; // body row 0
                            if (backing[3] > 8)
                                for (unsigned c = 0; c < 4; ++c)
                                    backing[c] = static_cast<uint8_t>(color[c] * 255.f + .5f);
                            // The solid head's UV can sample an area that had
                            // a blank native silhouette. Do not expose skin
                            // through a visor because of different shell UVs;
                            // use only an exact observed helmet texel as colour.
                            blend(markPixel(Region::Head,offset),color);
                        }
                    }
                    auto *dst = result.rgba.data() + (size_t(target) * cell * width + offset) * 4;
                    if (paint && paint->safe && i>paint->layer && target==backpackRow && isFlatDetail(l.hint.role)) {
                        // Only replay the exact raw source pixel on the already
                        // opaque surface that actually owned this coordinate.
                        // No alpha blending, tint/matrix, inferred alternate or
                        // eye glyph can authorize the added material path.
                        if (l.hint.role!=Role::Detail || l.eyePatch || l.tint!=0xffffffffu || l.matrix || l.x || l.y)
                            paint->safe=false;
                        else paint->record(side*cell*cell+unsigned(py)*cell+unsigned(px),dst,src);
                    }
                    blend(dst,color); // original native material row/ordering
                    if (isFlatDetail(l.hint.role) && target == 0) {
                        // Exact canonical eyes become tiny dedicated patches.
                        // Other flat art (including unusual multi-pixel face
                        // variants) stays at the original source coordinate.
                        if (l.eyePatch) {
                            const auto iris=irisAt(side,px,py);
                            if (iris!=NativeIris::None && owner[offset] == static_cast<unsigned>(Region::Head)) {
                                blend(eye,color);
                                // Every stylized material has the same
                                // visibility and later exact lens blending
                                // as its actual observed iris.
                                auto &p=eyePalettes[side][unsigned(iris)-1];
                                p=EyePalette{};
                                p.detailed=l.detailedEye;
                                p.sclera[3]=p.pupil[3]=p.outline[3]=eye[3];
                            }
                        } else if (isFaceDetail(l.hint.role) && l.hint.role != Role::Eyes) {
                            blend(markPixel(Region::Head,offset),color);
                        } else if (owner[offset]) {
                            blend(markPixel(static_cast<Region>(owner[offset]),offset),color);
                        }
                    }
                    visible = true;
                }
        }
        // resolve() can flag an unknown alternate AFTER it resolved an
        // earlier cardinal. Never treat an omitted/uncertain later flat
        // layer as proof of disjoint coverage, even if it supplied no ink.
        if(paint && paint->safe && i>paint->layer && isFlatDetail(l.hint.role) &&
                (l.unresolvedAlternateSides || l.unprovenEyeSides || l.consensusCoverSides ||
                 l.approximateSides || l.approximateColorSides || l.approximateOpacitySides))
            paint->safe=false;
        if(i==kittyLayer) {
            if(!visible||l.approximateSides||l.approximateColorSides||l.approximateOpacitySides||
                    l.unresolvedAlternateSides||l.unprovenEyeSides||l.consensusCoverSides)return false;
            result.kittySourcePhase=kittyPhase;
            result.kittySourceTint=l.tint;
        }
        if((l.approximateOpacitySides&~15u)||
                (l.approximateOpacitySides&l.hint.mask))return false;
        if((staticSkirt||staticShoes||staticBalloon)&&(l.approximateSides||l.approximateColorSides||
                l.approximateOpacitySides||l.unresolvedAlternateSides))return false;
        if((cut==CharacterPresets::Cut::LinkedFootwear||cut==CharacterPresets::Cut::DrapedCoat)&&
                (l.x||l.y||(l.tint>>24)!=255||
                l.approximateSides||l.approximateColorSides||l.approximateOpacitySides||l.unresolvedAlternateSides))return false;
        if (visible) {
            skirtSeen |= cut==CharacterPresets::Cut::Skirt;
            oversizedSeen |= cut==CharacterPresets::Cut::OversizedShoes;
            linkedSeen |= cut==CharacterPresets::Cut::LinkedFootwear;
            drapedSeen |= cut==CharacterPresets::Cut::DrapedCoat;
            balloonSeen |= cut==CharacterPresets::Cut::BalloonUniform;
            result.roles |= bit(l.hint.role);
            if (l.hint.role == Role::Body)
                result.regions |= bit(l.hint.region);
            const auto role = static_cast<unsigned>(l.hint.role);
            if (!cutSeen[role]) result.presetCuts[role] = cut;
            else if (result.presetCuts[role] != cut)
                result.presetCuts[role] = CharacterPresets::Cut::None;
            cutSeen[role] = true;
        }
    }
    if(skirtSeen) {
        constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        if((result.regions&regular)!=regular)return false;
        if(result.presetCuts[unsigned(Role::Uniform)]!=CharacterPresets::Cut::Skirt)return false;
        for(unsigned side=0;side<4;++side)if((result.approximateRoles[side]|result.approximateColorRoles[side])&bit(Role::Uniform))return false;
    }
    if(oversizedSeen) {
        constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        if((result.regions&regular)!=regular||
                result.presetCuts[unsigned(Role::Shoes)]!=CharacterPresets::Cut::OversizedShoes)return false;
        for(unsigned side=0;side<4;++side)if((result.approximateRoles[side]|
                result.approximateColorRoles[side]|result.approximateOpacityRoles[side])&bit(Role::Shoes))
            return false;
    }
    if(linkedSeen) {
        constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        if((result.regions&regular)!=regular||
                result.presetCuts[unsigned(Role::Shoes)]!=CharacterPresets::Cut::LinkedFootwear)return false;
        for(unsigned side=0;side<4;++side)if((result.approximateRoles[side]|
                result.approximateColorRoles[side]|result.approximateOpacityRoles[side])&bit(Role::Shoes))
            return false;
    }
    if(drapedSeen) {
        constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        if((result.regions&regular)!=regular||
                result.presetCuts[unsigned(Role::Outer)]!=CharacterPresets::Cut::DrapedCoat)return false;
        for(unsigned side=0;side<4;++side)if((result.approximateRoles[side]|
                result.approximateColorRoles[side]|result.approximateOpacityRoles[side])&bit(Role::Outer))
            return false;
    }
    if(balloonSeen) {
        constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        if((result.regions&regular)!=regular||
                result.presetCuts[unsigned(Role::Uniform)]!=CharacterPresets::Cut::BalloonUniform)return false;
        for(unsigned side=0;side<4;++side)if((result.approximateRoles[side]|
                result.approximateColorRoles[side])&bit(Role::Uniform))return false;
    }
    if (!eligible(result.regions))
        return false;
    // A helmet without any confirmed head cannot be projected onto an
    // invented part. Preserve the native complete appearance in that case.
    if ((result.roles & (bit(Role::Headwear)|bit(Role::Mask))) && !(result.regions & bit(Region::Head)))
        return false;
    for (unsigned r = 1; r <= regionCount; ++r) {
        const auto region = static_cast<Region>(r);
        if (!(result.regions & bit(region))) continue;
        // Prefer truly visible, exact same-region source seeds. A previous
        // limb can be hidden behind another opaque body layer in a 2D
        // profile; do not spread its hidden colour under sealed armour.
        // A side with no such seed borrows completed colour from another
        // proven side of the SAME region, not a guessed silhouette.
        unsigned provenSides = 0;
        for (unsigned side=0; side<4; ++side) {
            for (unsigned y=0; y<cell; ++y) {
                const uint32_t bits = result.bodySupport[r-1][side][y];
                for (unsigned x=0; x<cell; ++x) {
                    const size_t j = size_t(y)*width+side*cell+x;
                    if ((bits & (uint32_t(1)<<x)) && owner[j] == r)
                        provenSides |= 1u<<side;
                }
            }
        }
        if (!provenSides) return false;
        for (unsigned side=0; side<4; ++side) {
            for (unsigned y=0; y<cell; ++y) {
                const uint32_t bits = result.bodySupport[r-1][side][y];
                for (unsigned x=0; x<cell; ++x) {
                    const size_t j = size_t(y)*width+side*cell+x;
                    if (!(provenSides & (1u<<side)) || !(bits & (uint32_t(1)<<x)) || owner[j] != r)
                        std::fill_n(skinPixel(region,j),4,uint8_t(0));
                }
            }
        }
        if (!completeSkin(result.rgba,bodyRow(region))) return false;
        // Marks are exact source-space pixels, not nearest-filled data.
        for (size_t j = 0; j < size_t(width)*cell; ++j) {
            const auto m = markPixel(region,j);
            if (!m[3]) continue;
            float color[4];
            for (unsigned c=0;c<4;++c) color[c]=m[c]/255.f;
            blend(skinPixel(region,j),color);
        }
    }
    if (result.roles & bit(Role::Hair)) {
        auto extent = hairExtent(result);
        if (!extent.sides)
            result.roles &= ~bit(Role::Hair);
        else if (!(result.regions & bit(Region::Head)))
            return false; // Don't reconstruct hair floating above a missing/hidden head.
    }
    // Expand only still-visible exact canonical irises. Opaque source cover
    // or an unresolved potential covering alternate already erased the y6
    // texel, so no white/pupil can escape its native evidence. The neutral
    // stylized counterpart, if approved, is added separately by the caller.
    for(unsigned side=0;side<4;++side) for(auto iris:{NativeIris::Left,NativeIris::Right}) {
        const int x=irisX(iris,side);
        if(x<0)continue;
        const auto *color=result.rgba.data()+(size_t(eyeRow*cell+6)*width+side*cell+unsigned(x))*4;
        if(color[3]<=8)continue;
        const auto &p=eyePalettes[side][unsigned(iris)-1];
        writeEyeArtwork(result,side,iris,color,p,result.eyeClip[side][unsigned(iris)-1]);
        if(p.detailed)result.detailedEyeSides[side]|=uint8_t(iris);
    }
    if(balloonSeen) for(unsigned side=0;side<4;++side)for(unsigned y=0;y<cell;++y) {
        auto &bits=result.outerOverUniformOpaque[side][y];
        for(unsigned x=0;x<cell;++x)if(bits&(uint32_t(1)<<x)) {
            const unsigned off=y*width+side*cell+x;
            if(surface[off]!=row(Role::Outer)||
                    result.rgba[(size_t(row(Role::Outer))*cell*width+off)*4+3]!=255||
                    result.rgba[(size_t(row(Role::Uniform))*cell*width+off)*4+3]!=255)
                bits&=~(uint32_t(1)<<x);
        }
    }
    out = std::move(result); // atomic replacement; a rejected candidate cannot corrupt a prior atlas.
    return true;
}
} // namespace CharacterLayers
