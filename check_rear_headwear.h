// SPDX-License-Identifier: AGPL-3.0-only
#include "directional_views.h"
#include "character_headwear_neutral.h"
#include "character_clothing.h"
#pragma once
#include <cassert>
#include <cstdio>
static bool rearHeadwearBytes(const DirectionalViews::Index&views,uint64_t key,std::vector<unsigned char>&out){
 auto q=views.find(key,32,32);if(!q)return false;
 for(unsigned d=0;d<q->dirs;++d)if(q->mask&(1u<<d))return views.decode(views.offset(*q,d),1024,out);
 return false;
}
// Distinguish a first-registry raw role conflict from a known shell with an
// ambiguous hidden visor, and from a valid material with no supported mesh.
// No relaxed classifier or guessed visor is an acceptable fix.
static void checkTintedHeadwearProof(){
 using namespace CharacterHeadwearNeutral;
 constexpr uint64_t ninja=0x7f1a98fa99461b58ull,riot=0xfec57d5ba36b177eull,bio=0xa49d8bb8ea5c2711ull;
 assert(!find(ninja,32,32,1)&&!find(riot,32,32,1));
#ifdef PRIMERA_TINT_HEADWEAR_PROOF
 assert(CharacterLayers::classify(ninja,32,32).role==CharacterLayers::Role::Unknown);
 const auto riotHint=CharacterLayers::classify(riot,32,32);
 assert(riotHint.role==CharacterLayers::Role::Headwear&&riotHint.mask==2);
 assert(CharacterLayers::expectedViewHash(riotHint,0)==CharacterLayers::ambiguousView);
 const auto p=find(bio,32,32,1);assert(p&&p.exactTintOnly);
 const auto &index=DirectionalViews::index();
 auto decode=[&](uint64_t h,std::vector<unsigned char>&v){return rearHeadwearBytes(index,h,v);};
 std::vector<unsigned char> native;assert(decode(bio,native));
 // Five actual static DMI sources, sorted by source declaration; these are
 // checks, not runtime identities or a fixed list needed to support a tint.
 constexpr uint64_t other[][3]={
  {0xbd2562878e496fe0ull,0x2de4a0ab94ed1f81ull,0x4db9059e413f569dull},
  {0xe1d0fc079e695c68ull,0x5d2bb99172fd970full,0x0f6cd0358d3d6b5bull},
  {0xea45fd45a188514cull,0x0893c5cb3e75e857ull,0x3ce0f7d6edf52467ull},
  {0x863fdd429819eecaull,0x0286f02ff42f7575ull,0x164f55c1a5de5e41ull},
  {0x0a8dfa86a0050edeull,0x1f9fb29258d3ca04ull,0x3eb963c316dc56f0ull}};
 constexpr unsigned dirs[]{0,2,3};
 for(unsigned j=0;j<3;++j){
  const auto side=dirs[j];std::vector<unsigned char> out{81};
  assert(!alternate(p,native.data(),side,decode,out,0xffffffffu).valid&&out==std::vector<unsigned char>{81});
  assert(!alternate(p,native.data(),side,decode,out,0x00000000u).valid);
  const auto r=alternate(p,native.data(),side,decode,out,0xff000000u);
  assert(r.valid&&r.exactThroughTint&&!r.colorApproximate&&!r.alphaApproximate);
  for(const auto&candidate:other){
   std::vector<unsigned char> actual;assert(decode(candidate[j],actual));
   for(unsigned i=0;i<4096;i+=4)assert(out[i+3]==actual[i+3]);
  }
 }
#else
 assert(!find(bio,32,32,1));
#endif
}
static void checkWideHeadwearProof(){
#ifdef PRIMERA_WIDE_HEADWEAR_PROOF
 using namespace CharacterLayers;
 using namespace CharacterClothing;
 Atlas a;
 a.rgba.assign(size_t(width)*height*4,0);
 a.regions=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
 a.roles=bit(Role::Headwear);
 const auto &index=DirectionalViews::index();
 for(unsigned d=0;d<4;++d){
  std::vector<unsigned char> raw;
  assert(rearHeadwearBytes(index,Catalog::wideHeadwearFrames[d],raw)&&raw.size()==4096);
  for(unsigned y=0;y<32;++y)
   std::copy_n(raw.data()+y*128,128,a.rgba.data()+4*((size_t(row(Role::Headwear))*32+y)*width+32*d));
 }
 assert(CharacterWideHeadwear::proof(a));
 const auto received=a.rgba;const auto p=profile(Kind::Headwear,a);
 assert(p.supported&&p.wideHeadwear&&p.faces.size()==491&&a.rgba==received);
 // A different pigment on the same wide silhouette cannot invoke the proof.
 a.rgba[4*((size_t(row(Role::Headwear))*32)*width+14)]^=1;
 assert(!CharacterWideHeadwear::proof(a)&&!profile(Kind::Headwear,a).supported);
 std::puts("Wide headwear pinned directional art: 490 exact source walls, one bounded crown cap");
#endif
}
static void checkRearHeadwearProof(){
 using namespace CharacterHeadwearNeutral;
 checkTintedHeadwearProof();
 checkWideHeadwearProof();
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

// Same proof machinery for two exact known rear coat toggles. Hidden
// one-opaque source pigment is retained; only genuinely conflicting
// opaque pigments use an observed rear neutral. No unknown-role route.
static void checkRearOuterProof(){
 using namespace CharacterHeadwearNeutral;
 const uint64_t rears[]={0x66eea86584caa67cULL,0x662c62665f8468c6ULL};
 const uint64_t expected[][4]={{0x17eed954496848e5ULL,0,0x897b209365e507e0ULL,0x87a181bbcb075a34ULL},
                              {0xba576cd57248104cULL,0,0x21a9281b5d3f6aa4ULL,0x8c908e1a19de57a8ULL}};
 unsigned count=0,valid=0,alpha=0,color=0;
#ifdef PRIMERA_REAR_OUTER_PROOF
 for(const auto&r:CharacterLayers::Catalog::rearOuterProofs)count+=r[0]!=0;
#endif
 if(!count){for(auto rear:rears)assert(!findOuter(rear,32,32,1));return;}
 assert(count==2);
 const auto&views=DirectionalViews::index();assert(views.count);
 auto decode=[&](uint64_t key,std::vector<unsigned char>&out){return rearHeadwearBytes(views,key,out);};
 for(unsigned q=0;q<2;++q) {
  const auto p=findOuter(rears[q],32,32,1);
  assert(p&&p.role==CharacterLayers::Role::Outer&&!find(rears[q],32,32,1));
  std::vector<unsigned char> raw;assert(decode(rears[q],raw)&&raw.size()==4096);
  const auto source=raw;
  std::map<uint32_t,unsigned> colors;
  for(unsigned i=0;i<4096;i+=4)if(raw[i+3]==255)++colors[rgb(raw.data()+i)];
  uint32_t neutral=0;unsigned best=0;
  for(const auto&c:colors)if(c.second>best){neutral=c.first;best=c.second;}
  for(unsigned side:{0u,2u,3u}) {
   std::vector<unsigned char> one,two,out;
   assert(decode(p.views[0][side],one)&&decode(p.views[1][side],two));
   const auto r=alternate(p,raw.data(),side,decode,out);
   assert(r.valid&&out.size()==4096&&raw==source&&CharacterLayers::fingerprint32(out.data())==expected[q][side]);
   unsigned aDiff=0,cDiff=0;
   for(unsigned i=0;i<4096;i+=4) {
    const auto *a=one.data()+i,*b=two.data()+i,*c=out.data()+i;
    assert(c[3]==std::max(a[3],b[3]));
    if(!c[3])continue;
    if(a[3]!=b[3]){++aDiff;assert(!std::memcmp(c,a[3]?a:b,4));}
    else if(!std::memcmp(a,b,4))assert(!std::memcmp(c,a,4));
    else {++cDiff;assert(rgb(c)==neutral);}
   }
   assert(r.alphaApproximate==bool(aDiff)&&r.colorApproximate==bool(cDiff));
   alpha+=aDiff;color+=cDiff;++valid;
   assert(!findOuter(rears[q],32,32,side));
   auto bad=raw;for(unsigned i=0;i<4096;i+=4)if(bad[i+3]){bad[i]^=1;break;}
   std::vector<unsigned char> fail{7};
   assert(!alternate(p,bad.data(),side,decode,fail).valid&&fail==std::vector<unsigned char>{7});
   auto missing=[&](uint64_t k,std::vector<unsigned char>&v){return k!=p.views[1][side]&&decode(k,v);};
   assert(!alternate(p,raw.data(),side,missing,fail).valid);
  }
  assert(!findOuter(rears[q],31,32,1)&&!findOuter(rears[q],32,31,1));
 }
 assert(valid==6&&alpha==162&&color==72);
 std::puts("Rear outer source proof: six bounded material alternates, exact native rear preserved");
}
