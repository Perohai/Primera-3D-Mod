// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_preset_types.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>

// Exact positive proof for a small pinned set of simple worn GAGS recipes.
// The received pixels, not the item's inventory, decide a match. A silhouette
// is only a shortlist; every opaque pixel must satisfy the source expression
// and same palette slot constraints. A competing source or an ambiguous
// quantized alternate is a native fallback. No guessed colour or item state.
namespace CharacterPresets {
enum class Status : uint8_t { NoMatch, Ambiguous, Incomplete, Valid };
// Literal source rainbow art has 162 distinct native pigments. The
// generic symbolic generator remains capped at 128; bounded literal
// groups can safely use a larger compact uint8_t expression index.
inline constexpr unsigned maxExpressions=192;
struct Match {
    Cut cut=Cut::None;
    uint8_t role=0, mask=0; // Stable CharacterLayers Role value; S/N/E/W bits.
    uint16_t group=0;
    std::array<uint32_t,maxExpressions> colors{};
    Status status=Status::NoMatch;
    bool candidate=false;
    // Separate known-source, upper-opacity envelope (unseen sides only).
    // The received raw bytes are exact, hidden opacity is NOT exact.
    uint16_t boundedFit=0;
    uint8_t approximateOpacitySides=0;
    // Only the symbolic-material route sets colorRecipe. Even a recognized
    // cut may have unobservable ink on an unseen side. These bits say which
    // complete cardinal *outputs* are proven, not that we know every RGB
    // palette input. An incomplete match is not drawable as a 4-view atlas.
    bool colorRecipe=false;
    uint8_t materialSides=0;
    explicit operator bool() const { return status==Status::Valid && cut!=Cut::None && group && mask; }
};
namespace Catalog {
struct Expr { uint8_t slot,r,g,b; };
struct Pixel { uint16_t pos; uint8_t expr; };
struct Frame { uint32_t offset; uint16_t count; };
struct Group { Cut cut; uint8_t role; uint16_t offset; uint8_t count; Frame frame[4]; };
struct Entry { uint64_t alpha; uint16_t group; uint8_t side; };
// A negative source hypothesis with exactly one fractional top palette
// alpha over an independently opaque base. The compiler supplies all
// ordinary necessary texels in a separate guard Group. These records encode
// the original RGB operands, not inferred visible or hidden colors.
struct MixedPixel { uint16_t pos; uint8_t br,bg,bb,tr,tg,tb; };
struct MixedGuard {
    uint64_t alpha; uint16_t group; uint8_t side,baseSlot,topSlot;
    uint32_t offset; uint16_t count;
};
// Finite authored recipe proof emitted only for the exact pinned corpus.
// Colors are RGB source palette slots, not per-view guessed materials.
struct FixedPalette { uint16_t group; uint8_t count; uint64_t views[4]; uint32_t slots[8]; };
struct FitMask { uint32_t keep[4][32]; };
struct BoundedPalette {
    uint16_t group, mask;
    uint8_t nativeSide, approximateOpacitySides, count;
    uint64_t views[4]; uint32_t slots[8];
};
#if __has_include("clothing_presets.generated.h")
#include "clothing_presets.generated.h"
#else
inline constexpr Expr expressions[]={{0,0,0,0}};
inline constexpr Pixel pixels[]={{0,0}};
inline constexpr Group groups[]={{}};
inline constexpr Entry entries[]={{0,0,0}};
inline constexpr uint64_t rawVeto[]={0};
inline constexpr uint64_t alphaVeto[]={0};
#endif
#ifndef PRIMERA_FIXED_AUTHORED_PALETTES
// An old or asset-free generated header remains strictly conservative.
inline constexpr FixedPalette fixedPalettes[]={{}};
#endif
#ifndef PRIMERA_BOUNDED_FIT_PALETTES
inline constexpr FitMask fitMasks[]={{}};
inline constexpr BoundedPalette boundedPalettes[]={{}};
#endif
#ifndef PRIMERA_COLOR_RECIPES
inline constexpr Entry colorEntries[]={{0,0,0}},colorGuards[]={{0,0,0}};
inline constexpr uint64_t colorAlphaVeto[]={0},colorRawVeto[]={0};
#endif
#ifndef PRIMERA_COLOR_RIVALS
inline constexpr Entry colorRivals[]={{0,0,0}};
#endif
#ifndef PRIMERA_COLOR_MIXED_GUARDS
inline constexpr MixedGuard colorMixedGuards[]={{}};
inline constexpr MixedPixel colorMixedPixels[]={{}};
#endif
}
namespace detail {
inline uint64_t addHash(uint64_t h,unsigned char b) { return (h^b)*1099511628211ull; }
inline uint64_t rawHash(const unsigned char *rgba) {
    uint64_t h=14695981039346656037ull;
    for(unsigned i=0;i<1024;++i,rgba+=4)
        for(unsigned c=0;c<4;++c)
            h=addHash(h,c==3 || rgba[3]?rgba[c]:uint8_t(0));
    return h;
}
struct Range { unsigned lo=0,hi=255; };
// Pinned rust-g 7.0.0 / iconforge 1.0.3 core/blending.rs is integer
// floor(base*palette/255), not an approximate RGB/tolerance distance.
// Intersection of the exact integer inequalities for every source pixel.
inline bool constrain(Range &r,unsigned base,unsigned observed) {
    if (!base) return !observed;
    unsigned lo=(255u*observed+base-1)/base;
    unsigned hi=(255u*(observed+1)+base-1)/base-1;
    r.lo=std::max(r.lo,lo); r.hi=std::min(r.hi,hi);
    return r.lo<=r.hi;
}
inline uint32_t pack(unsigned r,unsigned g,unsigned b) {
    return r|(g<<8)|(b<<16);
}
enum class Fit { Reject, Incomplete, Complete };
inline Fit fit(const Catalog::Group &g,unsigned side,const unsigned char *rgba,
               unsigned opaque,std::array<uint32_t,maxExpressions> &colors) {
    if (!g.count || g.count>maxExpressions || size_t(g.offset)+g.count>std::size(Catalog::expressions))
        return Fit::Reject;
    const auto frame=g.frame[side];
    if (frame.count!=opaque || frame.offset+frame.count>std::size(Catalog::pixels))
        return Fit::Reject;
    std::array<std::array<Range,3>,9> ranges{};
    bool haveColor=false,varied=false;
    uint32_t firstColor=0;
    for (unsigned i=0;i<frame.count;++i) {
        const auto p=Catalog::pixels[frame.offset+i];
        if(p.pos>=1024 || p.expr>=g.count) return Fit::Reject;
        const auto *src=rgba+4*p.pos;
        if(src[3]!=255) return Fit::Reject;
        const auto e=Catalog::expressions[g.offset+p.expr];
        if(e.slot>=ranges.size()) return Fit::Reject;
        if(!e.slot) {
            if(src[0]!=e.r || src[1]!=e.g || src[2]!=e.b) return Fit::Reject;
            continue;
        }
        const auto rgb=pack(src[0],src[1],src[2]);
        if(!haveColor) { firstColor=rgb; haveColor=true; }
        else varied|=rgb!=firstColor;
        auto &r=ranges[e.slot];
        if(!constrain(r[0],e.r,src[0]) || !constrain(r[1],e.g,src[1]) ||
           !constrain(r[2],e.b,src[2])) return Fit::Reject;
    }
    // A fully collapsed single-colour image has lost its palette partition;
    // it is not a proof of this specific template rather than a silhouette.
    if(!haveColor || !varied) return Fit::Incomplete;
    // Even an unobserved source shade may be used if *every* feasible input
    // value yields exactly the same native output byte. An absent palette
    // slot or quantization ambiguity otherwise prevents reconstructing views.
    for(unsigned i=0;i<g.count;++i) {
        const auto e=Catalog::expressions[g.offset+i];
        if(e.slot>=ranges.size()) return Fit::Reject;
        if(!e.slot) { colors[i]=pack(e.r,e.g,e.b); continue; }
        const unsigned base[]={e.r,e.g,e.b};
        unsigned v[3]{};
        for(unsigned c=0;c<3;++c) {
            const auto r=ranges[e.slot][c];
            v[c]=base[c]*r.lo/255u;
            if(v[c]!=base[c]*r.hi/255u) return Fit::Incomplete;
        }
        colors[i]=pack(v[0],v[1],v[2]);
    }
    return Fit::Complete;
}
} // namespace detail

// Internal nonrecursive single-view proof. Public match() also requires
// the entire native turnaround to identify this same source and palette.
namespace detail {
inline Match matchCore(const unsigned char *rgba,unsigned w,unsigned h,unsigned nativeSide) {
    Match result;
    if(!rgba || w!=32 || h!=32 || nativeSide>4) return result;
    unsigned opaque=0;
    uint64_t alpha=14695981039346656037ull;
    for(unsigned i=0;i<1024;++i) {
        const unsigned char a=rgba[4*i+3];
        if(a!=0 && a!=255) return result;
        opaque+=a==255;
        alpha=detail::addHash(alpha,a);
    }
    if(!opaque || !alpha) return result;
    const auto end=std::end(Catalog::entries);
    auto it=std::lower_bound(std::begin(Catalog::entries),end,alpha,
        [](const Catalog::Entry &e,uint64_t key){return e.alpha<key;});
    if(it==end || it->alpha!=alpha) return result;
    result.candidate=true;
    if(std::binary_search(std::begin(Catalog::alphaVeto),std::end(Catalog::alphaVeto),alpha) ||
       std::binary_search(std::begin(Catalog::rawVeto),std::end(Catalog::rawVeto),detail::rawHash(rgba))) {
        result.status=Status::Ambiguous;return result;
    }
    bool incomplete=false;
    uint16_t matchedGroup=0;
    for(;it!=end && it->alpha==alpha;++it) {
        if(!it->group || it->group>=std::size(Catalog::groups) || it->side>=4) continue;
        const auto &g=Catalog::groups[it->group];
        std::array<uint32_t,maxExpressions> colors{};
        const auto fitted=detail::fit(g,it->side,rgba,opaque,colors);
        if(fitted==detail::Fit::Reject) continue;
        // A plausible competing source matters even if its own hidden
        // palette cannot be reconstructed. It must not authorize a default.
        if(matchedGroup && matchedGroup!=it->group) {
            result.status=Status::Ambiguous;return result;
        }
        matchedGroup=it->group;
        if(fitted==detail::Fit::Incomplete) { incomplete=true; continue; }
        if(result.group && colors!=result.colors) {
            result.status=Status::Ambiguous;return result;
        }
        result.cut=g.cut;result.role=g.role;result.group=it->group;
        result.colors=colors;result.mask|=uint8_t(1u<<it->side);
    }
    if(incomplete) { result.status=Status::Incomplete;return result; }
    if(result.group && result.cut!=Cut::None && result.mask &&
            (nativeSide==4 || (result.mask&(1u<<nativeSide))))
        result.status=Status::Valid;
    return result;
}
} // namespace detail

// Render precisely the uniquely determined native alternate from the same
// reviewed source group. Every output is a proved exact byte, not an average
// tint sampled from the visible outfit. The renderer keeps the received side
// directly (including its transparency) and applies live tint/matrix normally.
inline bool alternate(const Match &m,unsigned side,unsigned char *rgba) {
    if(!m || !rgba || side>=4 || m.group>=std::size(Catalog::groups) ||
       (m.colorRecipe && (m.materialSides!=15u || m.boundedFit || m.approximateOpacitySides))) return false;
    const auto &g=Catalog::groups[m.group];
    if(g.cut!=m.cut || g.role!=m.role || g.count>maxExpressions) return false;
    const auto frame=g.frame[side];
    if(frame.offset+frame.count>std::size(Catalog::pixels)) return false;
    const Catalog::FitMask *fit=nullptr;
    if(m.boundedFit) {
        if(m.boundedFit>=std::size(Catalog::boundedPalettes))return false;
        const auto &p=Catalog::boundedPalettes[m.boundedFit];
        if(p.group!=m.group||!p.mask||p.mask>=std::size(Catalog::fitMasks)||p.nativeSide>=4||p.count>1||
                m.mask!=(1u<<p.nativeSide)||m.approximateOpacitySides!=p.approximateOpacitySides||
                size_t(g.offset)+g.count>std::size(Catalog::expressions))
            return false;
        for(unsigned i=0;i<g.count;++i) {
            const auto e=Catalog::expressions[g.offset+i];
            if(e.slot>p.count)return false;
            const auto c=e.slot?p.slots[e.slot-1]:0xffffffu;
            if(m.colors[i]!=detail::pack(e.r*(c&255u)/255u,e.g*((c>>8)&255u)/255u,e.b*((c>>16)&255u)/255u))
                return false;
        }
        fit=&Catalog::fitMasks[p.mask];
    } else if(m.approximateOpacitySides)return false;
    std::memset(rgba,0,4096);
    for(unsigned i=0;i<frame.count;++i) {
        const auto p=Catalog::pixels[frame.offset+i];
        if(p.pos>=1024 || p.expr>=g.count) return false;
        if(fit&&!(fit->keep[side][p.pos/32]&(uint32_t(1)<<(p.pos%32))))continue;
        const auto rgb=m.colors[p.expr];
        auto dst=rgba+4*p.pos;
        dst[0]=uint8_t(rgb);dst[1]=uint8_t(rgb>>8);dst[2]=uint8_t(rgb>>16);dst[3]=255;
    }
    // Validate the bound even when called from an already cached match.
    // A malformed keep mask or stale/tampered palette cannot paint unseen
    // material; this is only a cache-miss/atlas path, not per-frame draw.
    return !fit||detail::rawHash(rgba)==Catalog::boundedPalettes[m.boundedFit].views[side];
}

// Narrow exact-source route over the general silhouette veto. This is not
// a color heuristic: a finite source-authored palette and all four exact
// generated outputs were proved against the pinned source corpus at build
// time. Compare visible RGBA byte-for-byte after the hash shortlist; never
// override a received static/other-role raw veto or an absent cardinal.
inline Match fixedAuthored(const unsigned char *rgba,unsigned w,unsigned h,unsigned nativeSide) {
    if(!rgba||w!=32||h!=32||nativeSide>4||std::size(Catalog::fixedPalettes)<=1)return {};
    const auto raw=detail::rawHash(rgba);
    if(std::binary_search(std::begin(Catalog::rawVeto),std::end(Catalog::rawVeto),raw))return {};
    Match found;
    for(const auto &p:Catalog::fixedPalettes) {
        if(!p.group||p.group>=std::size(Catalog::groups)||!p.count||p.count>8)continue;
        unsigned mask=0;
        for(unsigned d=0;d<4;++d)if(p.views[d]==raw)mask|=1u<<d;
        // Reviewed authored frames are distinct and have one cardinal each.
        if(!mask||(mask&(mask-1))||(nativeSide<4&&!(mask&(1u<<nativeSide))))continue;
        const auto &g=Catalog::groups[p.group];
        const bool pilot=(g.role==3&&(g.cut==Cut::Uniform||g.cut==Cut::Skirt)&&p.count==1)||
                         (g.role==5&&g.cut==Cut::Boots&&p.count==2);
        if(!pilot||!g.count||g.count>maxExpressions||
                size_t(g.offset)+g.count>std::size(Catalog::expressions))continue;
        Match m;m.status=Status::Valid;m.candidate=true;m.group=p.group;m.role=g.role;m.cut=g.cut;m.mask=uint8_t(mask);
        bool valid=true;
        for(unsigned i=0;i<g.count;++i){
            const auto e=Catalog::expressions[g.offset+i];
            if(e.slot>p.count){valid=false;break;}
            const auto color=e.slot?p.slots[e.slot-1]:0xffffffu;
            m.colors[i]=detail::pack(e.r*(color&255u)/255u,e.g*((color>>8)&255u)/255u,e.b*((color>>16)&255u)/255u);
        }
        std::array<unsigned char,4096> pixels{};
        for(unsigned side=0;valid&&side<4;++side){
            if(!alternate(m,side,pixels.data())||detail::rawHash(pixels.data())!=p.views[side]||
                    std::binary_search(std::begin(Catalog::rawVeto),std::end(Catalog::rawVeto),p.views[side])){
                valid=false;break;
            }
            if(mask&(1u<<side))for(unsigned i=0;i<4096;i+=4) {
                if(rgba[i+3]!=pixels[i+3]||(rgba[i+3]&&std::memcmp(rgba+i,pixels.data()+i,4))){
                    valid=false;break;
                }
            }
        }
        if(!valid)continue;
        if(found)return {}; // defensive: a malformed duplicate grants nothing.
        found=m;
    }
    return found;
}

// A finite expected mask receipt is still compared byte for byte to the
// actual received native RGBA before use. All compatible source masks
// have this same role, palette/pigment and nominal cut. Their hidden
// direction union contains no pixel outside the proven source alternatives.
// Do not treat it as an exact reconstruction of the unobserved body fit.
inline Match boundedAuthored(const unsigned char *rgba,unsigned w,unsigned h,unsigned nativeSide) {
    if(!rgba||w!=32||h!=32||nativeSide>4||std::size(Catalog::boundedPalettes)<=1)return {};
    const auto raw=detail::rawHash(rgba);
    Match found; unsigned rawMatches=0;
    for(unsigned j=1;j<std::size(Catalog::boundedPalettes);++j) {
        const auto &p=Catalog::boundedPalettes[j];
        if(p.nativeSide>=4||p.views[p.nativeSide]!=raw)continue;
        ++rawMatches;
        if(rawMatches>1) {Match q;q.candidate=true;q.status=Status::Ambiguous;return q;}
        found.candidate=true;found.status=Status::Ambiguous;
        if(nativeSide<4&&nativeSide!=p.nativeSide)continue;
        if(!p.group||p.group>=std::size(Catalog::groups)||p.count>1||
                !p.mask||p.mask>=std::size(Catalog::fitMasks)||
                !p.approximateOpacitySides||(p.approximateOpacitySides&~15u)||
                (p.approximateOpacitySides&(1u<<p.nativeSide))||
                std::binary_search(std::begin(Catalog::rawVeto),std::end(Catalog::rawVeto),raw))
            continue;
        const auto &g=Catalog::groups[p.group];
        if(g.role!=3||(g.cut!=Cut::Uniform&&g.cut!=Cut::Skirt&&g.cut!=Cut::BalloonUniform)||
                (g.cut==Cut::BalloonUniform&&p.count!=0)||
                !g.count||g.count>maxExpressions||size_t(g.offset)+g.count>std::size(Catalog::expressions))
            continue;
        Match m;m.candidate=true;m.status=Status::Valid;m.group=p.group;m.role=g.role;m.cut=g.cut;
        m.mask=uint8_t(1u<<p.nativeSide);m.boundedFit=uint16_t(j);m.approximateOpacitySides=p.approximateOpacitySides;
        bool valid=true;
        for(unsigned i=0;i<g.count;++i) {
            const auto e=Catalog::expressions[g.offset+i];
            if(e.slot>p.count){valid=false;break;}
            const auto c=e.slot?p.slots[e.slot-1]:0xffffffu;
            m.colors[i]=detail::pack(e.r*(c&255u)/255u,e.g*((c>>8)&255u)/255u,e.b*((c>>16)&255u)/255u);
        }
        std::array<unsigned char,4096> pixels{};
        for(unsigned side=0;valid&&side<4;++side) {
            if(!alternate(m,side,pixels.data())||detail::rawHash(pixels.data())!=p.views[side]) {
                valid=false;break;
            }
            // No fabricated material: every recorded keep-bit corresponds
            // to an actual rendered opaque source expression.
            for(unsigned i=0;i<1024;++i) {
                const bool marked=Catalog::fitMasks[p.mask].keep[side][i/32]&(uint32_t(1)<<(i%32));
                if(marked!=(pixels[4*i+3]==255)) {valid=false;break;}
                if(side==p.nativeSide&&(pixels[4*i+3]!=rgba[4*i+3]||
                        (pixels[4*i+3]&&std::memcmp(pixels.data()+4*i,rgba+4*i,4)))) {
                    valid=false;break;
                }
            }
        }
        if(valid)found=m;
    }
    return found;
}


} // namespace CharacterPresets
#include "character_gags_material.h"
namespace CharacterPresets {

// For a consumer that can prove it needs only this exact local cardinal (e.g.
// a material inspection tool). Does not make an incomplete match drawable as
// an orbitable body. In particular the live alpha/occlusion/picking path must
// still use alternate(), which requires an entire proven turnaround.
inline bool knownMaterialSide(const Match &m,unsigned side,unsigned char *rgba) {
    if(!m.colorRecipe || !m.candidate || !rgba || side>=4 || !(m.materialSides&(1u<<side)) ||
       !m.group || m.group>=std::size(Catalog::groups) || m.boundedFit || m.approximateOpacitySides ||
       (m.status!=Status::Incomplete && m.status!=Status::Valid))return false;
    const auto &g=Catalog::groups[m.group];const auto f=g.frame[side];
    if(m.cut==Cut::None || g.cut!=m.cut || g.role!=m.role || g.count>maxExpressions ||
       f.count>1024 || size_t(f.offset)+f.count>std::size(Catalog::pixels))return false;
    for(unsigned n=0;n<f.count;++n) {
        const auto p=Catalog::pixels[f.offset+n];if(p.pos>=1024 || p.expr>=g.count)return false;
    }
    detail::MaterialFrame frame;detail::renderMaterial(g,side,m.colors,frame);
    std::memcpy(rgba,frame.data(),frame.size());return true;
}

// Call only after positively identifying an upright native human, on the
// received raw texture before live tint/matrix. A successful single view
// MUST NOT switch to a flat native sprite just because the actor turns on
// the map (e.g. a front logo that is ambiguous from its identical rear).
// Independently prove every exact reconstructed native frame using the
// same core, never recurse or use previous actor state. The renderer caches
// this bounded check per raw appearance, not per camera frame.
inline Match match(const unsigned char *rgba,unsigned w,unsigned h,unsigned nativeSide=4) {
    if(auto exact=fixedAuthored(rgba,w,h,nativeSide))return exact;
    if(auto bounded=boundedAuthored(rgba,w,h,nativeSide);bounded.candidate)return bounded;
    if(auto certified=detail::colorMatch(rgba,w,h,nativeSide);certified.candidate)return certified;
    Match result=detail::matchCore(rgba,w,h,nativeSide);
    if(!result) return result;
    std::array<unsigned char,4096> rendered{};
    for(unsigned side=0;side<4;++side) {
        if(!alternate(result,side,rendered.data())) {
            result.status=Status::Incomplete;return result;
        }
        const auto other=detail::matchCore(rendered.data(),32,32,side);
        if(!other || other.group!=result.group || other.role!=result.role ||
           other.cut!=result.cut || other.colors!=result.colors || !(other.mask&(1u<<side))) {
            result.status=other.status==Status::Incomplete ? Status::Incomplete : Status::Ambiguous;
            return result;
        }
    }
    return result;
}
} // namespace CharacterPresets
