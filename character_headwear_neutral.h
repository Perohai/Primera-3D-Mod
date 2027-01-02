// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_layers.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
#include <utility>

namespace CharacterHeadwearNeutral {
// Positive proof generated only for the complete pinned DMI corpus. The
// actual received rear is retained. For the 3 reviewed two-variant source
// collisions only, hide the unknown visor/trim state behind a conservative
// union of exact opaque source coverage; never synthesize a new role.
struct Proof {
    uint64_t rear=0;
    std::array<std::array<uint64_t,4>,2> views{};
    CharacterLayers::Role role=CharacterLayers::Role::Headwear;
    explicit operator bool() const {return rear!=0;}
};
inline Proof find(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide) {
    if(!hash||w!=32||h!=32||nativeSide!=1)return {};
#ifdef PRIMERA_REAR_HEADWEAR_PROOF
    for(const auto&r:CharacterLayers::Catalog::rearHeadwearProofs)if(r[0]==hash){
        Proof p;p.rear=r[0];for(unsigned v=0;v<2;++v)for(unsigned d=0;d<4;++d)p.views[v][d]=r[1+v*4+d];
        if(p.views[0][1]!=hash||p.views[1][1]!=hash)return {};
        return p;
    }
#endif
    return {};
}
// A separate, exact rear alias proof for two known coat toggles.
// This is not a generic relaxation of Outer borrowed artwork.
inline Proof findOuter(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide) {
    if(!hash||w!=32||h!=32||nativeSide!=1)return {};
#ifdef PRIMERA_REAR_OUTER_PROOF
    for(const auto&r:CharacterLayers::Catalog::rearOuterProofs)if(r[0]==hash){
        Proof p;p.rear=r[0];p.role=CharacterLayers::Role::Outer;
        for(unsigned v=0;v<2;++v)for(unsigned d=0;d<4;++d)p.views[v][d]=r[1+v*4+d];
        if(p.views[0][1]!=hash||p.views[1][1]!=hash)return {};
        return p;
    }
#endif
    return {};
}
struct Result {bool valid=false,alphaApproximate=false,colorApproximate=false;};
inline bool rawEqual(const unsigned char*a,const unsigned char*b) {
    for(unsigned i=0;i<4096;i+=4)if(a[i+3]!=b[i+3]||(a[i+3]&&std::memcmp(a+i,b+i,4)))return false;
    return true;
}
inline uint32_t rgb(const unsigned char*p) {return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16);}
template<class Decode> inline Result alternate(const Proof&p,const unsigned char*received,unsigned side,Decode decode,std::vector<unsigned char>&out) {
    using namespace CharacterLayers;
    if(!p||!received||side>=4||side==1||fingerprint32(received)!=p.rear||
            (p.role!=Role::Headwear&&p.role!=Role::Outer))return {};
    std::vector<unsigned char> rear;
    auto exact=[&](uint64_t key,unsigned cardinal,std::vector<unsigned char>&bytes){
        if(!key||!decode(key,bytes)||bytes.size()!=4096||fingerprint32(bytes.data())!=key)return false;
        const auto hint=classify(key,32,32);
        if(hint.role!=p.role||!(hint.mask&(1u<<cardinal)))return false;
        for(unsigned i=3;i<4096;i+=4)if(bytes[i]&&bytes[i]!=255)return false;
        return true;
    };
    if(!exact(p.rear,1,rear)||!rawEqual(received,rear.data()))return {};
    // A common opaque color from the actual observed rear shell, not
    // a guessed visor state or a new palette sampled from someone else.
    std::map<uint32_t,unsigned> colors;
    for(unsigned i=0;i<4096;i+=4)if(rear[i+3]==255)++colors[rgb(rear.data()+i)];
    if(colors.empty())return {};
    uint32_t neutral=0;unsigned best=0;
    for(const auto&c:colors)if(c.second>best){neutral=c.first;best=c.second;}
    std::array<std::vector<unsigned char>,2> variants;
    for(unsigned k=0;k<2;++k)if(!exact(p.views[k][side],side,variants[k]))return {};
    Result result{true,false,false};std::vector<unsigned char> material(4096);
    for(unsigned i=0;i<4096;i+=4){
        const auto*a=variants[0].data()+i,*b=variants[1].data()+i;
        auto*q=material.data()+i;
        if(!a[3]&&!b[3])continue;
        if(a[3]==b[3]&&std::memcmp(a,b,4)==0){std::memcpy(q,a,4);continue;}
        result.alphaApproximate|=a[3]!=b[3];
        if(p.role==Role::Outer&&a[3]!=b[3]) {
            // Uncertain cover but only one possible opaque actual pigment:
            // preserve that source pigment rather than flatten it.
            std::memcpy(q,a[3]?a:b,4);continue;
        }
        result.colorApproximate=true;
        q[0]=uint8_t(neutral);q[1]=uint8_t(neutral>>8);q[2]=uint8_t(neutral>>16);q[3]=255;
    }
    // Every possible actual opaque source texel is covered; no opaque pixel
    // is manufactured outside both variants. All differing colors are neutral.
    out=std::move(material);
    return result;
}
}
