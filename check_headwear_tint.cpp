// SPDX-License-Identifier: AGPL-3.0-only
// Portable raw-byte regression. The source test writes each candidate S,N,E,W
// as 32x32 RGBA. Resolve through the real runtime implementation and compare
// against EVERY possible source. No Wine/D3D/game installation required.
#include <character_headwear_neutral.h>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
using namespace CharacterHeadwearNeutral;
int main(int argc,char**argv) {
    assert(argc==2);
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<unsigned char> data{std::istreambuf_iterator<char>(in),{}};
    assert(data.size()>=8*4096&&data.size()%(4*4096)==0);
    const size_t aliases=data.size()/(4*4096);
    auto src=[&](size_t group,unsigned side){return data.data()+4096*(4*group+side);};
    std::map<uint64_t,std::vector<unsigned char>> frames;
    for(size_t group=0;group<aliases;++group)for(unsigned d=0;d<4;++d){
        const auto *p=src(group,d);
        frames.emplace(CharacterLayers::fingerprint32(p),std::vector<unsigned char>(p,p+4096));
    }
    auto decode=[&](uint64_t h,std::vector<unsigned char>&out){
        const auto it=frames.find(h);if(it==frames.end())return false;out=it->second;return true;
    };
    const uint64_t rear=CharacterLayers::fingerprint32(src(0,1));
    const auto proof=find(rear,32,32,1);
    assert(proof&&proof.exactTintOnly);
    assert(!find(0x7f1a98fa99461b58ull,32,32,1)); // first registry row: ninja cross-role
    assert(!find(0xfec57d5ba36b177eull,32,32,1)); // visor state not in pixels
    if(rear==0xa49d8bb8ea5c2711ull||rear==0x7df27b757c0b5c01ull){
        using namespace CharacterLayers;
        assert(classify(0x7f1a98fa99461b58ull,32,32).role==Role::Unknown);
        assert(classify(0x106a406acfcac056ull,32,32).role==Role::Headwear);
        const auto visor=classify(0xfec57d5ba36b177eull,32,32);
        assert(visor.role==Role::Headwear&&visor.mask==2&&expectedViewHash(visor,0)==ambiguousView);
    }
    for(unsigned d:{0u,2u,3u})assert(!find(rear,32,32,d));
    assert(!find(rear,31,32,1)&&!find(rear,32,31,1));
    unsigned passed=0,refused=0;
    const std::vector<unsigned char> native(src(0,1),src(0,1)+4096);
    for(unsigned d:{0u,2u,3u}){
        const unsigned different=proof.disputedChannels[d];
        // All 8 channel support masks; exercise tiny non-zero and ordinary
        // white magnitudes so "close enough" cannot hide a disagreement.
        for(unsigned alive=0;alive<8;++alive)for(unsigned intensity:{1u,123u,255u}){
            uint32_t tint=0xff000000u;
            for(unsigned c=0;c<3;++c)if(alive&(1u<<c))tint|=intensity<<(8*c);
            std::vector<unsigned char> out{123};
            const auto r=alternate(proof,native.data(),d,decode,out,tint);
            if(alive&different){
                assert(!r.valid&&out==std::vector<unsigned char>{123});++refused;continue;
            }
            assert(r.valid&&r.exactThroughTint&&!r.alphaApproximate&&!r.colorApproximate&&out.size()==4096);
            for(size_t group=0;group<aliases;++group)for(unsigned i=0;i<4096;i+=4){
                const auto*q=src(group,d)+i;
                assert(q[3]==out[i+3]);
                for(unsigned c=0;c<3;++c){
                    if(alive&(1u<<c))assert(out[i+c]==q[c]);
                    if(different&(1u<<c))assert(out[i+c]==0);
                }
            }
            ++passed;
        }
        std::vector<unsigned char> unchanged{27};
        auto edited=native;for(unsigned i=0;i<4096;i+=4)if(edited[i+3]){edited[i]^=1;break;}
        auto missing=[&](uint64_t key,std::vector<unsigned char>&v){return key!=proof.views[0][d]&&decode(key,v);};
        assert(!alternate(proof,native.data(),d,missing,unchanged,0xff000000u).valid);
        assert(!alternate(proof,edited.data(),d,decode,unchanged,0xff000000u).valid);
        assert(!alternate(proof,native.data(),d,decode,unchanged,0xfe000000u).valid);
        assert(unchanged==std::vector<unsigned char>{27});
    }
    std::vector<unsigned char> unchanged{64};
    assert(!alternate(proof,native.data(),1,decode,unchanged,0xff000000u).valid);
    assert(passed&&refused&&rawEqual(native.data(),src(0,1)));
    std::printf("exact-after-tint aliases=%zu sides=3 passed=%u refused=%u; native unchanged\n",
                aliases,passed,refused);
}
