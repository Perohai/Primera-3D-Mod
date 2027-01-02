# SPDX-License-Identifier: AGPL-3.0-only
"""Portable CPU application-cache miss/hit benchmark of the production matcher.

Extract the actual self-contained characterPreset memo from each checkout's
volume.cpp. Same generated source inputs, same Linux compiler, no BYOND/game.
"cold" bypasses the application cache, not the CPU hardware cache; measured
values are not renderer frame times or FPS. Raw images are never printed.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

PRE=r'''
#include <character_presets.h>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
struct Texture { unsigned w=32,h=32; uint64_t hash=0;std::vector<unsigned char> rgba; };
static unsigned frames=0;
'''
POST=r'''
using namespace CharacterPresets;
using Clock=std::chrono::steady_clock;
using Raw=std::array<unsigned char,4096>;
static volatile unsigned sink=0;
static unsigned get(std::istream& in){int v=in.get();if(v<0)throw std::runtime_error("truncated");return unsigned(v);}
static bool same(const Match&a,const Match&b){
    return a.cut==b.cut&&a.role==b.role&&a.mask==b.mask&&a.group==b.group&&a.colors==b.colors&&
        a.status==b.status&&a.candidate==b.candidate&&a.boundedFit==b.boundedFit&&
        a.approximateOpacitySides==b.approximateOpacitySides&&a.colorRecipe==b.colorRecipe&&
        a.materialSides==b.materialSides;
}
int main(int argc,char**argv){
    if(argc!=2)return 1;
    std::ifstream in(argv[1],std::ios::binary);char signature[4];in.read(signature,4);
    if(std::string(signature,4)!="GPM1")return 2;
    unsigned lo=get(in),hi=get(in);unsigned count=lo|(hi<<8);
    std::map<Raw,std::string> distinct;
    for(unsigned i=0;i<count;++i){
        const auto len=get(in),d=get(in);(void)get(in);if(d>3||!len||len>110)return 2;
        std::string id(len,' ');in.read(id.data(),len);std::array<Raw,4> frames;
        for(auto &r:frames)if(!in.read((char*)r.data(),4096))return 2;
        if(id.find("gamer")==std::string::npos&&id.find("ian")==std::string::npos)continue;
        distinct.emplace(frames[d],id);
    }
    if(distinct.empty())return 2;
    std::cout<<"id\tcold_ns\twarm_ns\tmixed_work\tvalid\tstatus\n";
    for(const auto&[raw,id]:distinct) {
        Texture t;t.rgba.assign(raw.begin(),raw.end());t.hash=detail::rawHash(raw.data());
        auto direct=match(raw.data(),32,32);
        std::array<long long,9> cold{};
        for(auto &timing:cold) {
            const auto start=Clock::now();
            auto m=match(raw.data(),32,32);
            const auto end=Clock::now();
            timing=std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count();
            if(!same(m,direct))return 3;sink+=m.group;
        }
        std::sort(cold.begin(),cold.end());
        characterPresetMemo.clear();++frames;
        if(!same(characterPreset(t),direct))return 3;
        // True raw-cache hits, using the extracted implementation and
        // byte-equality guard. Force collision and restore another receipt
        // outside timing, proving no cached source/hidden material leaks.
        Texture collision=t;
        auto p=0u;while(p<1024&&collision.rgba[4*p+3]==0)++p;
        if(p==1024)return 2;
        collision.rgba[4*p]^=255; // same forced hash, different visible pigment
        auto collisionDirect=match(collision.rgba.data(),32,32);
        if(!same(characterPreset(collision),collisionDirect)||
           !std::equal(collision.rgba.begin(),collision.rgba.end(),characterPresetMemo.at(t.hash).rgba.begin())||
           !same(characterPreset(t),direct)||
           !std::equal(t.rgba.begin(),t.rgba.end(),characterPresetMemo.at(t.hash).rgba.begin()))return 3;
        const auto start=Clock::now();
        for(unsigned j=0;j<512;++j){++frames;auto m=characterPreset(t);sink+=m.group;}
        const auto end=Clock::now();
        const auto warm=std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count()/512;
        if(!same(characterPreset(t),direct))return 3;
        unsigned work=0;
#ifdef PRIMERA_COLOR_MIXED_GUARDS
        uint64_t alpha=14695981039346656037ull;unsigned opaque=0;bool binary=true;
        for(unsigned p=0;p<1024;++p){auto a=raw[p*4+3];alpha=detail::addHash(alpha,a);opaque+=a==255;binary&=(a==0||a==255);}
        if(binary)for(const auto &g:Catalog::colorMixedGuards)if(g.group&&g.alpha==alpha){
            if(detail::fitMixedGuard(g,raw.data(),opaque,work)!=detail::MixedFit::Impossible)break;
        }
#endif
        std::cout<<id<<'\t'<<cold[cold.size()/2]<<'\t'<<warm<<'\t'<<work<<'\t'<<bool(direct)<<'\t'<<unsigned(direct.status)<<'\n';
    }
}
'''

def memo(catalog):
    s=(catalog/'volume.cpp').read_text(encoding='utf-8')
    a=s.index('struct CharacterPresetMemo {');b=s.index('static CharacterPresets::Match characterPreset(',a)
    e=s.index('\n}',b)+2
    return s[a:e]

def summarize(rows):
    def stats(k):
        v=sorted(int(r[k]) for r in rows)
        return {'median':statistics.median(v),'p95':v[(95*len(v)+99)//100-1],'max':v[-1]}
    return {k:stats(k) for k in ('cold_ns','warm_ns','mixed_work')}

def run(catalog,fixture,out,cxx):
    source=memo(catalog)
    with tempfile.TemporaryDirectory() as tmp:
        td=Path(tmp);driver=td/'bench.cpp';exe=td/'bench'
        driver.write_text(PRE+source+'\n'+POST,encoding='utf-8')
        subprocess.run([cxx,'-std=c++17','-O2','-I',str(catalog.resolve()),str(driver),'-o',str(exe)],check=True)
        ret=subprocess.run([str(exe),str(fixture.resolve())],capture_output=True,text=True,check=True)
    rows=list(csv.DictReader(ret.stdout.splitlines(),delimiter='\t'))
    summary={'all':summarize(rows)}
    for label,predicate in [('accepted',lambda r:r['valid']=='1'),('negative',lambda r:r['valid']=='0'),
                            ('actual_partial',lambda r:'partial' in r['id'])]:
        subset=[r for r in rows if predicate(r)]
        if subset:summary[label]=summarize(subset)
    report={'fixture_sha256':hashlib.sha256(fixture.read_bytes()).hexdigest(),
            'memo_source_sha256':hashlib.sha256(source.encode()).hexdigest(),
            'distinct_receipts':len(rows),'summary':summary,
            'scope':__doc__,'rows':rows}
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2);f.write('\n')
    print(json.dumps(summary,sort_keys=True))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('catalog',type=Path);p.add_argument('fixture',type=Path);p.add_argument('out',type=Path)
    p.add_argument('--cxx',default=os.environ.get('CXX','g++'));a=p.parse_args()
    run(a.catalog,a.fixture,a.out,a.cxx)
