// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_headset.h"
#include "character_backpack.h"
#include "directional_views.h"
#include <cassert>
#include <cstdio>
static void checkHeadsetGeometry(){
 using namespace CharacterHeadset;
 using namespace CharacterLayers;
 // Geometry clearance helper is independently fail-closed for every
 // unexpected shoulder coordinate/alpha and nearby source ear pixel.
 Frame shoulder{},clearEar{};shoulder[(9*32+7)*4+3]=255;clearEar[(8*32+13)*4+3]=255;
 assert(knownDuffelShoulderClear(shoulder,clearEar,2));
 assert(!knownDuffelShoulderClear(shoulder,clearEar,0));
 auto wrong=shoulder;wrong[(8*32+7)*4+3]=255;assert(!knownDuffelShoulderClear(wrong,clearEar,2));
 wrong=shoulder;wrong[(9*32+7)*4+3]=78;assert(!knownDuffelShoulderClear(wrong,clearEar,2));
 auto near=clearEar;near[(9*32+13)*4+3]=255;assert(!knownDuffelShoulderClear(shoulder,near,2));
 assert(!knownDuffelShoulderClear(shoulder,clearEar,4));
 if(!pinnedCorpusVerified())return; // asset-free or changed corpus cannot promote
 const auto&views=DirectionalViews::index();
 auto decode=[&](uint64_t key,Frame&out){
   const auto*q=views.find(key,32,32);if(!q)return false;
   for(unsigned d=0;d<q->dirs;++d)if(q->mask&(1u<<d)){
     std::vector<unsigned char> b;
     if(!views.decode(views.offset(*q,d),1024,b)||b.size()!=out.size())return false;
     std::copy(b.begin(),b.end(),out.begin());return true;
   }return false;
 };
 constexpr unsigned body=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
 unsigned positive=0,negative=0;
 for(const auto&p:proofs)for(unsigned d=0;d<4;++d){
   const auto key=p.hashes[d];if(!key){assert(!identify(key,d));++negative;continue;}
   Frame raw{};assert(decode(key,raw));
   const Receipt r{32,32,d,body,1,0,0,0xffffffffu,false,true,true,raw.data()};
   Source source;assert(prepare(r,decode,source)&&source.family==p.family&&source.left==p.left);
   assert(source.faces.size()>0&&source.faces.size()<=160);
   bool seen[4][1024]{};for(const auto&f:source.faces){unsigned side=CharacterModel::atlasColumn(f.side),x=unsigned(f.uv[0].u*32),y=unsigned(f.uv[0].v*32);seen[side][y*32+x]=true;}
   unsigned texels=0;for(unsigned side=0;side<4;++side)for(const auto&x:source.px[side]){assert(seen[side][x.y*32+x.x]);++texels;}assert(texels==12);
   auto reject=[&](Receipt altered){Source denied;assert(!prepare(altered,decode,denied));++negative;};
   auto wrong=r;wrong.native=(d+1)%4;reject(wrong);wrong=r;wrong.x=1;reject(wrong);wrong=r;wrong.count=2;reject(wrong);wrong=r;wrong.matrix=true;reject(wrong);wrong=r;wrong.tint=0xff00ffffu;reject(wrong);wrong=r;wrong.bodyRegions=body&~bit(Region::Head);reject(wrong);
   wrong=r;auto changed=raw;for(unsigned i=0;i<4096;i+=4)if(changed[i+3]){changed[i]^=1;break;}wrong.rgba=changed.data();reject(wrong);
   auto incomplete=[&](uint64_t k,Frame&out){for(unsigned side=0;side<4;++side)if(side!=d&&p.hashes[side]&&p.hashes[side]==k)return false;return decode(k,out);};Source denied;assert(!prepare(r,incomplete,denied));++negative;
   assert(!visibleFrom(p.left,p.left?-10.f:10.f,0));assert(visibleFrom(p.left,p.left?10.f:-10.f,0));
   ++positive;
 }
 assert(positive==9);
 if(CharacterBackpack::pinnedCorpusVerified()) {
   const auto group=CharacterBackpack::groupForKind(CharacterBackpack::Kind::ClownDuffel);
   assert(group==8&&proofs[2].family==3&&!proofs[2].left);
   for(unsigned side=0;side<4;++side){
     Frame bag{},ear{};assert(decode(CharacterBackpack::views[group][side],bag));
     assert(CharacterLayers::fingerprint32(bag.data())==CharacterBackpack::views[group][side]);
     if(proofs[2].hashes[side]){assert(decode(proofs[2].hashes[side],ear));assert(CharacterLayers::fingerprint32(ear.data())==proofs[2].hashes[side]);}
     assert(knownDuffelShoulderClear(bag,ear,side));
   }
 }
 std::printf("Headset source proof: %u exact visible receipts, %u fail-closed controls, all 12 source texels represented\n",positive,negative);
}
