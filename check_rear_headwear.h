// SPDX-License-Identifier: AGPL-3.0-only
#include "directional_views.h"
#include "character_headwear_neutral.h"
#pragma once
#include <cassert>
#include <cstdio>
static bool rearHeadwearBytes(const DirectionalViews::Index&views,uint64_t key,std::vector<unsigned char>&out){
 auto q=views.find(key,32,32);if(!q)return false;
 for(unsigned d=0;d<q->dirs;++d)if(q->mask&(1u<<d))return views.decode(views.offset(*q,d),1024,out);
 return false;
}
static void checkRearHeadwearProof(){
 using namespace CharacterHeadwearNeutral;
 // Asset-free or changed source corpus must remain fail-closed, not a
 // positive proof. Full pinned build should contain exactly three keys.
 unsigned count=0;
#ifdef PRIMERA_REAR_HEADWEAR_PROOF
 for(const auto&r:CharacterLayers::Catalog::rearHeadwearProofs)count+=r[0]!=0;
#endif
 if(!count){
  assert(!find(0xcae0d33096dc4b61ULL,32,32,1));
  assert(!find(0x3996d81d73e1e861ULL,32,32,1));
  assert(!find(0xd03137cdd44065cdULL,32,32,1));
  return;
 }
 assert(count==3);
 const auto&views=DirectionalViews::index();assert(views.count);
 auto decode=[&](uint64_t key,std::vector<unsigned char>&out){return rearHeadwearBytes(views,key,out);};
 const uint64_t rears[]={0xcae0d33096dc4b61ULL,0x3996d81d73e1e861ULL,0xd03137cdd44065cdULL};
 unsigned valid=0,wrong=0,changedCoverage=0,changedColor=0,neg=0;
 for(uint64_t rear:rears){const auto proof=find(rear,32,32,1);assert(proof);std::vector<unsigned char> raw;assert(decode(rear,raw));assert(raw.size()==4096);
  const auto received=raw;
  for(unsigned d:{0u,2u,3u}){std::vector<unsigned char> out,a,b;assert(decode(proof.views[0][d],a)&&decode(proof.views[1][d],b));const auto r=alternate(proof,raw.data(),d,decode,out);assert(r.valid&&out.size()==4096&&raw==received);
   unsigned extra=0,color=0,common=0;for(unsigned i=0;i<4096;i+=4){assert(a[i+3]==0||a[i+3]==255);assert(b[i+3]==0||b[i+3]==255);assert(out[i+3]==std::max(a[i+3],b[i+3]));extra+=a[i+3]!=b[i+3];if(a[i+3]&&b[i+3]&&!std::memcmp(a.data()+i,b.data()+i,4)){assert(!std::memcmp(out.data()+i,a.data()+i,4));++common;}else if(out[i+3])++color;}
   assert(r.alphaApproximate==bool(extra)&&r.colorApproximate==bool(color));changedCoverage+=extra;changedColor+=color;++valid;
   std::printf("%016llx d=%u union_uncertain_alpha=%u neutral_uncertain_color=%u exact_common_opaque=%u\n",(unsigned long long)rear,d,extra,color,common);
   std::vector<unsigned char> failBuf{123};auto incomplete=[&](uint64_t k,std::vector<unsigned char>&outB){return k!=proof.views[1][d]&&decode(k,outB);};
   assert(!alternate(proof,raw.data(),d,incomplete,failBuf).valid&&failBuf==std::vector<unsigned char>{123});++neg;
   auto edited=raw;for(unsigned i=0;i<4096;i+=4)if(edited[i+3]){edited[i]^=1;break;}
   assert(!alternate(proof,edited.data(),d,decode,failBuf).valid);++neg;
   assert(!find(rear,32,32,d));++wrong;
  }
  std::vector<unsigned char> out;assert(!alternate(proof,raw.data(),1,decode,out).valid);++neg;
  assert(!find(rear,31,32,1)&&!find(rear,32,31,1)&&!find(rear,32,32,4));neg+=3;
 }
 assert(!find(0,32,32,1)&&!find(0x2e242746f7ea62e5ULL,32,32,1));
 std::printf("Rear headwear source proof: variants=%u union_uncertain=%u neutral_uncertain=%u wrong_native=%u negatives=%u\n",valid,changedCoverage,changedColor,wrong,neg+2);
}
