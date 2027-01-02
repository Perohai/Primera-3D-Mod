# SPDX-License-Identifier: AGPL-3.0-only
"""Portable tests for the comparison-only partial-logo alpha guard.

No game-art data and no binary crate execution. The independent forward
oracle uses the signed truncating integer equation from the checksum-pinned
IconForge source. It enumerates every byte of candidate top palette values
to test the runtime's interval inversion, then uses the real match/alternate
entry point on a minimal synthetic exact source catalogue.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parent

def fnv(data):
    h=14695981039346656037
    for b in data:h=((h^b)*1099511628211)&((1<<64)-1)
    return h

def generated():
    expr=[(0,0,0,0),(1,255,255,255),(2,255,255,255),(0,19,49,137)]
    pixels=[(0,0)];mixed_pixels=[(0,0,0,0,0,0,0)]
    positive=[];guard=[];entries=[];mixed=[]
    for d in range(4):
        p=20+10*d
        a=bytearray(1024);a[p:p+3]=b'\xff'*3;h=fnv(a)
        positive.append((len(pixels),3));pixels.extend([(p,0),(p+1,1),(p+2,2)])
        entries.append((h,1,d))
    for d in range(4):
        p=20+10*d
        a=bytearray(1024);a[p:p+3]=b'\xff'*3;h=fnv(a)
        guard.append((len(pixels),2));pixels.extend([(p,0),(p+2,2)])
        mixed.append((h,2,d,1,2,len(mixed_pixels),1))
        mixed_pixels.append((p+1,255,255,255,255,255,255))
    # Pathological comparison-only guard: black base constraint leaves
    # all background palette values feasible. 128 distinct easy equations
    # before one hard equation force the work cap before a solution.
    off=len(mixed_pixels)
    mixed_pixels.extend((p,0,0,0,p,p,p) for p in range(1,129))
    mixed_pixels.append((129,255,255,255,255,255,255))
    expr.append((1,0,0,0));bad_frame=len(pixels);pixels.append((0,0))
    a=bytearray(1024);a[:130]=b'\xff'*130
    mixed.append((fnv(a),3,0,1,2,off,129))
    desc=['{}','{Cut::Tee,4,1,3,{'+','.join('{%d,%d}'%v for v in positive)+'}}',
          '{Cut::None,0,1,3,{'+','.join('{%d,%d}'%v for v in guard)+'}}',
          '{Cut::None,0,4,1,{{%d,1},{0,0},{0,0},{0,0}}}'%bad_frame]
    def arr(t,n,x):return f'inline constexpr {t} {n}[]={{'+','.join(x)+'};\n'
    return (
        '#define PRIMERA_COLOR_RECIPES 1\n#define PRIMERA_COLOR_MIXED_GUARDS 1\n'
        +arr('Expr','expressions',['{%s}'%','.join(map(str,v)) for v in expr])
        +arr('Pixel','pixels',['{%s}'%','.join(map(str,v)) for v in pixels])
        +arr('Group','groups',desc)
        +arr('Entry','entries',['{}'])
        +arr('Entry','colorEntries',['{}']+['{%dull,%d,%d}'%v for v in sorted(entries)])
        +arr('Entry','colorGuards',['{}'])
        +arr('MixedGuard','colorMixedGuards',['{}']+['{%dull,%d,%d,%d,%d,%d,%d}'%v for v in sorted(mixed)])
        +arr('MixedPixel','colorMixedPixels',['{%s}'%','.join(map(str,v)) for v in mixed_pixels])
        +''.join(arr('uint64_t',n,['0']) for n in ('rawVeto','colorRawVeto','colorAlphaVeto'))
        +arr('uint64_t','alphaVeto',['0']+[f'{v[0]}ull' for v in sorted(entries)])
    )

DRIVER=r'''
#include "character_presets.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace CharacterPresets;
using namespace CharacterPresets::detail;
using Frame=std::array<unsigned char,4096>;

// Independent direct forward oracle, not the production inverse equations.
static unsigned forward(unsigned b,unsigned src,unsigned topPalette,unsigned a) {
    const int f=int(src*topPalette/255u);
    const int n=(f-int(b))*int(a);
    return unsigned(int(b)+(n<0?-((-n)/255):(n/255)));
}
static void inverseExact() {
    // Brute-force complete preimages over ALL 256 top palette values,
    // every background byte and a representative grid across the full
    // fractional alpha/source-shade range, including signed boundaries.
    for(unsigned a:{1u,2u,3u,17u,63u,64u,127u,128u,129u,191u,239u,253u,254u})
        for(unsigned b=0;b<256;++b)for(unsigned src:{0u,1u,31u,63u,127u,171u,238u,254u,255u}) {
            std::array<int,256> first,last;first.fill(-1);last.fill(-1);
            for(unsigned p=0;p<256;++p) {
                const auto o=forward(b,src,p,a);
                if(first[o]<0)first[o]=int(p);
                last[o]=int(p);
            }
            for(unsigned o=0;o<256;++o)for(bool clipped:{false,true}) {
                Range r=clipped?Range{13,201}:Range{};
                int lo=std::max(first[o],int(r.lo)),hi=std::min(last[o],int(r.hi));
                const bool expected=first[o]>=0&&lo<=hi;
                const bool ok=constrainMixed(r,b,src,o,a);
                assert(ok==expected);
                if(ok) {
                    // At src=0, every palette value gives the same black
                    // operand, so the original unconstrained interval stays.
                    assert(int(r.lo)==lo&&int(r.hi)==hi);
                }
            }
        }
}
static Frame make(unsigned d,unsigned b,unsigned f,unsigned a) {
    Frame raw{};const auto pos=20+10*d;
    auto pixel=[&](unsigned at,unsigned r,unsigned g,unsigned bl) {
        raw[at*4]=uint8_t(r);raw[at*4+1]=uint8_t(g);raw[at*4+2]=uint8_t(bl);raw[at*4+3]=255;
    };
    pixel(pos,b,b,b);
    unsigned out=forward(b,255,f,a);
    pixel(pos+1,out,out,out);
    pixel(pos+2,19,49,137);return raw;
}
static const Catalog::MixedGuard &guardFor(unsigned d) {
    for(const auto &g:Catalog::colorMixedGuards)if(g.group==2&&g.side==d)return g;
    std::abort();
}
int main(){
    inverseExact();
    for(unsigned cycle=0;cycle<3;++cycle)for(unsigned d=0;d<4;++d) {
        // Extreme contrast B=0,F=255 cannot attain opaque white with any
        // a<255. Conversely B=200,F=100 has equivalent partial operands.
        auto raw=make(d,0,255,255);
        auto m=match(raw.data(),32,32,4);
        assert(m&&m.colorRecipe&&m.materialSides==15);
        for(unsigned q=0;q<4;++q){Frame out{};assert(alternate(m,q,out.data()));assert(out==make(q,0,255,255));}
        for(unsigned a:{1u,127u,128u,254u,255u}) {
            auto ambiguous=make(d,200,100,a);
            auto other=match(ambiguous.data(),32,32,4);
            assert(!other&&other.candidate&&other.status==Status::Ambiguous);
            Frame out{};assert(!alternate(other,d,out.data())&&!knownMaterialSide(other,d,out.data()));
        }
        // A feasible guard must not go away on exhausted work budgets or
        // malformed catalogue rows; impossible guards alone may be excluded.
        const auto &g=guardFor(d);unsigned work=maxMixedGuardWork;
        assert(fitMixedGuard(g,raw.data(),3,work)==MixedFit::PossibleOrUncertain);
        work=0;auto malformed=g;malformed.count=0;
        assert(fitMixedGuard(malformed,raw.data(),3,work)==MixedFit::PossibleOrUncertain);
        malformed=g;malformed.topSlot=malformed.baseSlot;
        assert(fitMixedGuard(malformed,raw.data(),3,work)==MixedFit::PossibleOrUncertain);
        work=0;assert(fitMixedGuard(g,raw.data(),3,work)==MixedFit::Impossible);
        auto again=match(raw.data(),32,32,4);assert(again&&again.colors==m.colors);
    }
    // Worst-case synthetic guard pays at most the explicit row budget.
    Frame hard{};
    for(unsigned i=0;i<130;++i)hard[4*i+3]=255;
    for(unsigned c=0;c<3;++c)hard[4*129+c]=255;
    for(const auto &g:Catalog::colorMixedGuards)if(g.group==3) {
        unsigned work=0;
        const auto start=std::chrono::steady_clock::now();
        assert(fitMixedGuard(g,hard.data(),130,work)==MixedFit::PossibleOrUncertain&&work==maxMixedGuardWork);
        auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"budget_guard_rows="<<work<<" ns="<<ns<<"\n";
    }
    std::cout<<"mixed inverse/guard/alternate PASS\n";
}
'''

class MixedRuntime(unittest.TestCase):
    def test_exact_integer_inversion_and_comparison_only_route(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            for h in ('character_presets.h','character_preset_types.h','character_gags_material.h'):
                shutil.copy(ROOT/h,path/h)
            (path/'clothing_presets.generated.h').write_text(generated(),encoding='ascii')
            (path/'main.cpp').write_text(DRIVER,encoding='ascii')
            exe=path/'probe'
            subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror',str(path/'main.cpp'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

if __name__=='__main__':unittest.main()
