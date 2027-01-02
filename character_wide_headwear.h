// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_layers.h"
#include "character_model.h"
#include <array>
#include <algorithm>

namespace CharacterWideHeadwear {
// The independent source pin is required and every assembled cardinal
// must still match the exact role/material. A similarly wide silhouette,
// actual tint, later overlay, hidden approximation or unknown source may
// not authorize the special profile merely by looking like this hat.
inline bool proof(const CharacterLayers::Atlas& a) {
    using namespace CharacterLayers;
#ifdef PRIMERA_WIDE_HEADWEAR_PROOF
    constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
        bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
    if(a.rgba.size()!=size_t(width)*height*4 || !(a.roles&bit(Role::Headwear)) ||
            (a.regions&regular)!=regular)return false;
    std::array<unsigned char,4096> raw{};
    const auto &offsets=Catalog::wideHeadwearPigmentOffsets;
    const auto &pigments=Catalog::wideHeadwearPigments;
    if(offsets[0]||offsets[4]!=std::size(pigments))return false;
    for(unsigned d=0;d<4;++d){
        unsigned index=offsets[d],end=offsets[d+1];
        if(index>end||end>std::size(pigments))return false;
        if((a.approximateRoles[d]|a.approximateColorRoles[d]|a.approximateOpacityRoles[d])&bit(Role::Headwear))
            return false;
        for(unsigned y=0;y<32;++y){
            const auto*p=a.rgba.data()+4*((size_t(row(Role::Headwear))*32+y)*width+32*d);
            std::copy_n(p,128,raw.data()+y*128);
            uint32_t opaque=0;
            for(unsigned x=0;x<32;++x){
                const auto alpha=p[x*4+3];
                if(alpha&&alpha!=255)return false;
                if(alpha){
                    opaque|=uint32_t(1)<<x;
                    const auto*q=p+4*x;
                    const uint32_t rgba=uint32_t(q[0])|(uint32_t(q[1])<<8)|
                        (uint32_t(q[2])<<16)|(uint32_t(q[3])<<24);
                    if(index>=end||rgba!=pigments[index++])return false;
                }
            }
            if(opaque!=Catalog::wideHeadwearAlpha[d][y])return false;
        }
        if(index!=end||fingerprint32(raw.data())!=Catalog::wideHeadwearFrames[d])return false;
        const auto hint=classify(Catalog::wideHeadwearFrames[d],32,32);
        if(hint.role!=Role::Headwear || hint.mask!=(1u<<d))return false;
        for(unsigned v=0;v<4;++v)
            if(expectedViewHash(hint,v)!=Catalog::wideHeadwearFrames[v])return false;
    }
    return true;
#else
    (void)a;return false;
#endif
}

// Native source-projected source texels. Unlike stretching one broad UV
// span across a chamfer, each opaque input texel owns exactly its single
// cardinal wall patch. No patches for alpha holes. Opposite silhouettes
// remain their actual independently observed shapes; we do not infer a
// decorative underside or hidden material to close gaps between them.
inline constexpr float sourceX(unsigned side,float x){return (side==1?15.5f-x:x-15.5f)*.89f;}
inline constexpr float sourceY(unsigned side,float x){return (side==3?15.5f-x:x-16.5f)*.87f;}

template<class Profile,class RadiusAt,class HeightAt,class Emit>
inline void emit(const Profile& p,RadiusAt radius,HeightAt height,Emit&& out) {
    using namespace CharacterModel;
#ifdef PRIMERA_WIDE_HEADWEAR_PROOF
    constexpr Side sides[]{Side::Front,Side::Back,Side::Right,Side::Left};
    constexpr float shades[]{.98f,.80f,.86f,.91f};
    for(unsigned y=p.top;y<p.bottom;++y){
        const auto hi=radius(p,y),lo=radius(p,y+1);
        const float zHi=height(float(y)),zLo=height(float(y+1));
        auto pos=[](unsigned side,float x,float z,const auto&r)->Point{
            if(side==0)return {sourceX(side,x),r.front,z};
            if(side==1)return {sourceX(side,x),-r.rear,z};
            if(side==2)return {-r.width,sourceY(side,x),z};
            return {r.width,sourceY(side,x),z};
        };
        for(unsigned d=0;d<4;++d)for(unsigned x=0;x<32;++x){
            if(!(p.opaque[d][y]&(uint32_t(1)<<x)))continue;
            const UV uv{(x+.5f)/32.f,(y+.5f)/32.f};
            Face face{Part::Head,sides[d],
                {pos(d,float(x+1),zLo,lo),pos(d,float(x),zLo,lo),
                 pos(d,float(x),zHi,hi),pos(d,float(x+1),zHi,hi)},
                {uv,uv,uv,uv},shades[d]};
            out(face);
        }
    }
    // The four pinned topmost rows have the SAME projected contiguous
    // three-texel crown support. Use only its bounded rectangle and a
    // literal pigment present in every observed top row. This is a
    // neutral closing surface, not supposed exact overhead artwork.
    const auto&s=p.spans[0][0],&e=p.spans[2][0];
    const float x0=sourceX(0,float(s.left)),x1=sourceX(0,float(s.right));
    const float y0=sourceY(2,float(e.left)),y1=sourceY(2,float(e.right));
    const float z=height(0.f);
    const UV uv{(CharacterLayers::Catalog::wideHeadwearCapX+.5f)/32.f,.5f/32.f};
    Face cap{Part::Head,Side::Top,{{x0,y0,z},{x1,y0,z},{x1,y1,z},{x0,y1,z}},
             {uv,uv,uv,uv},1.f};
    out(cap);
#else
    (void)p;(void)radius;(void)height;(void)out;
#endif
}
} // namespace CharacterWideHeadwear
