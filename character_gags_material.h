// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Included after the catalogue and integer range operations in character_presets.h.
// All evidence is computed for the current receipt. No actor history, guessed
// item identity, camera-facing guess or finite list of allowed hues is used.
namespace CharacterPresets::detail {

struct MaterialConstraints {
    std::array<std::array<Range,3>,9> slots{};
    unsigned seenSlots=0;
    bool varied=false;
};
enum class ConstraintFit { Reject, Accept, BadData };

// A full entry describes a complete binary-alpha source frame. A guard
// describes only *necessary* constraints for a competing source/fit: the
// absence of other pixels in a guard proves nothing about them. In particular
// a guard with no constrained pixels is an unconditional veto for this mask.
inline ConstraintFit constrainFrame(const Catalog::Group &g,unsigned side,const unsigned char *rgba,
                                    unsigned opaque,bool guard,MaterialConstraints &out) {
    if(side>=4 || g.count>maxExpressions || size_t(g.offset)+g.count>std::size(Catalog::expressions))
        return ConstraintFit::BadData;
    const auto f=g.frame[side];
    if(f.count>1024 || size_t(f.offset)+f.count>std::size(Catalog::pixels))return ConstraintFit::BadData;
    if(!guard && f.count!=opaque)return ConstraintFit::Reject;
    uint32_t first=0;
    for(unsigned i=0;i<f.count;++i) {
        const auto p=Catalog::pixels[f.offset+i];
        if(p.pos>=1024 || p.expr>=g.count)return ConstraintFit::BadData;
        const auto *s=rgba+4u*p.pos;
        if(s[3]!=255)return ConstraintFit::Reject;
        const auto rgb=pack(s[0],s[1],s[2]);
        if(!i)first=rgb;
        else out.varied|=rgb!=first;
        const auto e=Catalog::expressions[g.offset+p.expr];
        if(e.slot>=out.slots.size())return ConstraintFit::BadData;
        if(!e.slot) {
            if(rgb!=pack(e.r,e.g,e.b))return ConstraintFit::Reject;
        } else {
            out.seenSlots|=1u<<e.slot;
            auto &r=out.slots[e.slot];
            if(!constrain(r[0],e.r,s[0]) || !constrain(r[1],e.g,s[1]) ||
               !constrain(r[2],e.b,s[2]))return ConstraintFit::Reject;
        }
    }
    return ConstraintFit::Accept;
}

using ExpressionColors=std::array<uint32_t,maxExpressions>;
using MaterialFrame=std::array<unsigned char,4096>;

// Project each exact interval through each ORIGINAL base RGB. A non-singleton
// palette interval can still produce one and the same shaded byte. A slot
// absent from this view cannot certify even opacity on a different view.
inline bool reconstructableSides(const Catalog::Group &g,const MaterialConstraints &m,
                                 ExpressionColors &colors,uint8_t &sides) {
    std::array<bool,maxExpressions> known{};
    for(unsigned i=0;i<g.count;++i) {
        const auto e=Catalog::expressions[g.offset+i];
        if(e.slot>=m.slots.size())return false;
        if(!e.slot){ known[i]=true;colors[i]=pack(e.r,e.g,e.b);continue; }
        if(!(m.seenSlots&(1u<<e.slot)))continue;
        const unsigned base[]={e.r,e.g,e.b};unsigned v[3]{};
        known[i]=true;
        for(unsigned c=0;c<3;++c) {
            const auto r=m.slots[e.slot][c];v[c]=base[c]*r.lo/255u;
            known[i]&=v[c]==base[c]*r.hi/255u;
        }
        if(known[i])colors[i]=pack(v[0],v[1],v[2]);
    }
    sides=0;
    for(unsigned side=0;side<4;++side) {
        const auto f=g.frame[side];
        if(f.count>1024 || size_t(f.offset)+f.count>std::size(Catalog::pixels))return false;
        bool exact=true;
        for(unsigned i=0;i<f.count;++i) {
            const auto p=Catalog::pixels[f.offset+i];
            if(p.pos>=1024 || p.expr>=g.count)return false;
            exact&=known[p.expr];
        }
        if(exact)sides|=uint8_t(1u<<side);
    }
    return true;
}

// Only call for a frame validated by reconstructableSides(). The caller has
// proved the requested side; unobserved expressions may never be painted.
inline void renderMaterial(const Catalog::Group &g,unsigned side,const ExpressionColors &colors,MaterialFrame &out) {
    out.fill(0);const auto f=g.frame[side];
    for(unsigned i=0;i<f.count;++i) {
        const auto p=Catalog::pixels[f.offset+i];const auto c=colors[p.expr];
        auto *d=out.data()+4u*p.pos;d[0]=uint8_t(c);d[1]=uint8_t(c>>8);d[2]=uint8_t(c>>16);d[3]=255;
    }
}
inline bool equalsReceived(const MaterialFrame &out,const unsigned char *rgba) {
    // Straight RGBA; the client may preserve irrelevant RGB under alpha=0.
    // Native atlas composition still receives the original untouched bytes.
    for(unsigned i=0;i<4096;i+=4)
        if(out[i+3]!=rgba[i+3] || (rgba[i+3] && std::memcmp(out.data()+i,rgba+i,3)))return false;
    return true;
}
template<class T> inline const Catalog::Entry *materialFirst(const T &a,uint64_t key) {
    return std::lower_bound(std::begin(a),std::end(a),key,
        [](const Catalog::Entry &e,uint64_t k){return e.alpha<k;});
}
template<class T> inline bool materialVeto(const T &a,uint64_t key) {
    return std::binary_search(std::begin(a),std::end(a),key);
}

// Cut/role and exact output alpha determine the neutral rig fit. Neither the
// source's label nor its palette slot numbering has geometric authority.
// Intersect only after the caller has compared the actual received frame.
inline bool intersectMaterial(Match &approved,const Catalog::Group &g,
                              const ExpressionColors &colors,uint8_t sides) {
    if(approved.cut!=g.cut||approved.role!=g.role)return false;
    approved.materialSides &= sides;
    const auto &first=Catalog::groups[approved.group];
    MaterialFrame a{},b{};
    for(unsigned s=0;s<4;++s)if(approved.materialSides&(1u<<s)) {
        renderMaterial(first,s,approved.colors,a);renderMaterial(g,s,colors,b);
        if(a!=b)approved.materialSides&=uint8_t(~(1u<<s));
    }
    return true;
}

// Exact pinned IconForge 1.0.3 (crate SHA-256
// 06d414053550f1f0612f9c7504ff2487ba9a3d8528562143d4b69aff6300b67a).
// Its opaque-background OVERLAY is B + trunc((F-B)*alpha/255),
// where truncation is toward zero, NOT a floor of the weighted average.
// For a multiply-tinted source pixel F=floor(baseF*topPalette/255).
constexpr int floorDiv(int n,int d) {
    return n/d-(n%d<0?1:0);
}
constexpr int ceilDiv(int n,int d) {
    return -floorDiv(-n,d);
}
inline bool constrainMixed(Range &top,unsigned base,unsigned topBase,unsigned observed,unsigned alpha) {
    if(!alpha || alpha>=255)return false;
    const int delta=int(observed)-int(base);
    const int low=255*delta-(delta<=0?254:0);
    const int high=255*delta+(delta>=0?254:0);
    const int fmin=std::max(0,int(base)+ceilDiv(low,int(alpha)));
    const int fmax=std::min(255,int(base)+floorDiv(high,int(alpha)));
    if(fmin>fmax)return false;
    if(!topBase)return fmin==0;
    // Invert both bounds of the exact integer multiply. Monotonicity
    // guarantees that this is the complete set of palette values, not
    // an approximation to an unknown fractional source RGB.
    const unsigned lo=(255u*unsigned(fmin)+topBase-1)/topBase;
    const unsigned hi=(255u*(unsigned(fmax)+1)-1)/topBase;
    top.lo=std::max(top.lo,lo);top.hi=std::min(top.hi,hi);
    return top.lo<=top.hi;
}
enum class MixedFit { Impossible, PossibleOrUncertain };
// A shared receipt-level cap. The actual six source families are much
// smaller; out-of-profile inputs may fall back, never become positive.
inline constexpr unsigned maxMixedGuardWork=16384;

// Comparison ONLY. A partial/unknown branch is a veto until all possible
// shared alpha and RGB palettes are disproved. No mixed result is drawable;
// the exact opaque-positive recipe still must pass all other rules.
inline MixedFit fitMixedGuard(const Catalog::MixedGuard &m,const unsigned char *rgba,
                              unsigned opaque,unsigned &work) {
    const auto uncertain=MixedFit::PossibleOrUncertain,impossible=MixedFit::Impossible;
    if(!m.group||m.group>=std::size(Catalog::groups)||m.side>=4||
       !m.baseSlot||m.baseSlot>8||!m.topSlot||m.topSlot>8||m.baseSlot==m.topSlot||
       !m.count||m.count>1024||size_t(m.offset)+m.count>std::size(Catalog::colorMixedPixels))
        return uncertain;
    const auto &g=Catalog::groups[m.group];
    if(g.role||g.cut!=Cut::None)return uncertain;
    // Compiler asserts a genuinely disjoint set of ordinary opaque-base
    // and fixed-source constraints and mixed pixels. Validate the entire
    // descriptor before deciding that any of its witnesses is impossible.
    // A malformed table must never grant a match by virtue of inconsistent
    // rows or a partially composited pixel treated as plain top material.
    const auto frame=g.frame[m.side];
    if(!g.count||g.count>maxExpressions||size_t(g.offset)+g.count>std::size(Catalog::expressions)||
       !frame.count||unsigned(frame.count)+m.count>opaque||
       size_t(frame.offset)+frame.count>std::size(Catalog::pixels))return uncertain;
    std::array<bool,1024> seen{};
    for(unsigned i=0;i<frame.count;++i) {
        const auto p=Catalog::pixels[frame.offset+i];
        if(p.pos>=1024||p.expr>=g.count||seen[p.pos])return uncertain;
        const auto e=Catalog::expressions[g.offset+p.expr];
        if(e.slot&&e.slot!=m.baseSlot)return uncertain;
        seen[p.pos]=true;
    }
    for(unsigned i=0;i<m.count;++i) {
        const auto p=Catalog::colorMixedPixels[m.offset+i];
        if(p.pos>=1024||seen[p.pos])return uncertain;
        seen[p.pos]=true;
    }
    MaterialConstraints ranges;
    const auto fit=constrainFrame(g,m.side,rgba,opaque,true,ranges);
    if(fit==ConstraintFit::Reject)return impossible;
    if(fit!=ConstraintFit::Accept || !(ranges.seenSlots&(1u<<m.baseSlot)))return uncertain;
    for(unsigned i=0;i<m.count;++i)
        if(rgba[4u*Catalog::colorMixedPixels[m.offset+i].pos+3]!=255)return impossible;
    // Equal original operand pairs have equal output for a shared alpha
    // and palette. First check this necessary relation and compact duplicate
    // equations. This is particularly effective for repeated logo shades.
    // A conflicting observation for an identical pair is a complete
    // negative witness without any search.
    std::array<std::array<uint32_t,1024>,3> equations{};
    std::array<unsigned,3> equationCount{};
    for(unsigned c=0;c<3;++c) {
        auto &eq=equations[c];
        for(unsigned i=0;i<m.count;++i) {
            const auto p=Catalog::colorMixedPixels[m.offset+i];
            const unsigned b[]={p.br,p.bg,p.bb},t[]={p.tr,p.tg,p.tb};
            eq[i]=(b[c]<<16)|(t[c]<<8)|rgba[p.pos*4u+c];
        }
        std::sort(eq.begin(),eq.begin()+m.count);
        unsigned n=0;
        for(unsigned i=0;i<m.count;++i) {
            if(n&&(eq[n-1]>>8)==(eq[i]>>8)) {
                if(eq[n-1]!=eq[i])return impossible;
                continue;
            }
            eq[n++]=eq[i];
        }
        equationCount[c]=n;
    }
    // A single budget covers ALL mixed hypotheses for this receipt, not
    // per candidate or per alpha. It cannot increase admissions on a slow
    // or degenerate input. Results live in the existing raw-appearance
    // cache; no per-frame rendering or shared hidden palette state.
    for(unsigned alpha=1;alpha<255;++alpha) {
        bool all=true;
        for(unsigned c=0;c<3;++c) {
            bool channel=false;
            const auto br=ranges.slots[m.baseSlot][c],tr=ranges.slots[m.topSlot][c];
            for(unsigned b=br.lo;b<=br.hi;++b) {
                Range top=tr;bool possible=true;
                for(unsigned i=0;i<equationCount[c];++i) {
                    if(work>=maxMixedGuardWork)return uncertain;
                    ++work;
                    const uint32_t eq=equations[c][i];
                    if(!constrainMixed(top,(eq>>16)*b/255u,(eq>>8)&255u,eq&255u,alpha)) {
                        possible=false;break;
                    }
                }
                if(possible){channel=true;break;}
            }
            if(!channel){all=false;break;}
        }
        if(all)return uncertain;
    }
    return impossible;
}

inline Match colorMatch(const unsigned char *rgba,unsigned w,unsigned h,unsigned nativeSide) {
    if(std::size(Catalog::colorEntries)<=1 || !rgba || w!=32 || h!=32 || nativeSide>4)return {};
    uint64_t alpha=14695981039346656037ull;unsigned opaque=0;
    for(unsigned i=0;i<1024;++i) {
        const auto a=rgba[4*i+3];if(a!=0 && a!=255)return {};
        alpha=addHash(alpha,a);opaque+=a==255;
    }
    const auto *it=materialFirst(Catalog::colorEntries,alpha),*end=std::end(Catalog::colorEntries);
    if(!opaque || it==end || it->alpha!=alpha)return {};
    const auto rejected=[](Status s){Match v;v.candidate=true;v.status=s;return v;};
    // First distinguish the actual positive pilot source from candidate
    // negatives. Mere alpha equality with a pilot must not intercept some
    // unrelated, otherwise supported legacy garment.
    Match out;bool negative=false;
    MaterialFrame reconstructed{};
    for(;it!=end && it->alpha==alpha;++it) {
        if(!it->group || it->group>=std::size(Catalog::groups) || it->side>=4)return rejected(Status::Ambiguous);
        if(nativeSide<4 && nativeSide!=it->side)continue;
        const auto &g=Catalog::groups[it->group];MaterialConstraints mc;
        const auto fit=constrainFrame(g,it->side,rgba,opaque,false,mc);
        if(fit==ConstraintFit::BadData)return rejected(Status::Ambiguous);
        if(fit==ConstraintFit::Reject)continue;
        if(g.cut==Cut::None){negative=true;continue;}
        if(!mc.varied || !mc.seenSlots){negative=true;continue;}
        ExpressionColors colors{};uint8_t sides=0;
        if(!reconstructableSides(g,mc,colors,sides) || !(sides&(1u<<it->side)))
            return rejected(Status::Incomplete);
        renderMaterial(g,it->side,colors,reconstructed);
        if(!equalsReceived(reconstructed,rgba))continue; // includes missing/extra opaque texels
        if(!out.candidate) {
            out.candidate=true;out.colorRecipe=true;out.cut=g.cut;out.role=g.role;out.group=it->group;
            out.colors=colors;out.materialSides=sides;
        } else if(!intersectMaterial(out,g,colors,sides))return rejected(Status::Ambiguous);
        out.mask|=uint8_t(1u<<it->side);
    }
    if(!out.candidate)return {};
    const auto raw=rawHash(rgba);
    if(materialVeto(Catalog::rawVeto,raw)||materialVeto(Catalog::colorRawVeto,raw)||
       materialVeto(Catalog::colorAlphaVeto,alpha))return rejected(Status::Ambiguous);
    if(negative)return rejected(Status::Ambiguous);
    auto *guard=materialFirst(Catalog::colorGuards,alpha);
    for(;guard!=std::end(Catalog::colorGuards) && guard->alpha==alpha;++guard) {
        if(!guard->group || guard->group>=std::size(Catalog::groups) || guard->side>=4)
            return rejected(Status::Ambiguous);
        // A guard can be deduplicated across S/N/E/W. Its side indexes the
        // stored constraint frame, NOT an independently proved actor facing.
        MaterialConstraints mc;
        if(constrainFrame(Catalog::groups[guard->group],guard->side,rgba,opaque,true,mc)!=ConstraintFit::Reject)
            return rejected(Status::Ambiguous);
    }
    unsigned mixedWork=0;
    auto *mixed=std::lower_bound(std::begin(Catalog::colorMixedGuards),std::end(Catalog::colorMixedGuards),alpha,
        [](const Catalog::MixedGuard &g,uint64_t key){return g.alpha<key;});
    for(;mixed!=std::end(Catalog::colorMixedGuards)&&mixed->alpha==alpha;++mixed)
        if(fitMixedGuard(*mixed,rgba,opaque,mixedWork)!=MixedFit::Impossible)
            return rejected(Status::Ambiguous);
    // A reviewed same-source fit or a compiler-proved exact binary residual
    // (e.g. a wholly transparent top with the complete original trousers
    // expressions remaining) can be represented by a *complete* opaque
    // recipe. Partial or unknown-alpha branches remain guards. Only
    // consider these after an independently approved positive and all hard
    // or partial-source guards. A rival never seeds `out`, never authorizes
    // a mesh by itself and never replaces the chosen source's palette.
    auto *rival=materialFirst(Catalog::colorRivals,alpha);
    for(;rival!=std::end(Catalog::colorRivals)&&rival->alpha==alpha;++rival) {
        if(!rival->group || rival->group>=std::size(Catalog::groups) || rival->side>=4)
            return rejected(Status::Ambiguous);
        if(nativeSide<4&&nativeSide!=rival->side)continue;
        const auto &g=Catalog::groups[rival->group];MaterialConstraints mc;
        const auto fit=constrainFrame(g,rival->side,rgba,opaque,false,mc);
        if(fit==ConstraintFit::BadData)return rejected(Status::Ambiguous);
        if(fit==ConstraintFit::Reject)continue;
        ExpressionColors colors{};uint8_t sides=0;
        if(!mc.varied || !mc.seenSlots || !reconstructableSides(g,mc,colors,sides) || !(sides&(1u<<rival->side)))
            return rejected(Status::Incomplete);
        renderMaterial(g,rival->side,colors,reconstructed);
        if(!equalsReceived(reconstructed,rgba))continue;
        // Exact source expressions and cardinal alpha are enough to test
        // common geometry as well as pigment: profile() depends on cut,
        // role and the actual composed alpha. Never sum mask bounds or
        // select the more likely female variant; compare actual RGBA.
        if(!intersectMaterial(out,g,colors,sides))return rejected(Status::Ambiguous);
        // Do not widen the approved facing mask on a negative hypothesis.
        // A production caller independently confirms body-facing against
        // it; any lost hidden material still prevents full 3D admission.
    }
    // A 4-view body can freely orbit in this renderer. A proven cut with
    // missing ink does not license a transparent back, opaque stand-in,
    // borrowed pigment, projected side or speculative geometry/picking.
    out.status=out.materialSides==15u?Status::Valid:Status::Incomplete;
    return out;
}
} // namespace CharacterPresets::detail
