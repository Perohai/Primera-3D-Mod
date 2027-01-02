// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_backpack_geometry.h"
namespace CharacterBackpack {
enum class Kind:int {Unknown=-1,Backpack=0,Satchel,Leather,Duffel,Messenger,ClownMessenger,HydroMessenger,MessengerConsensus};
struct Receipt {
 unsigned width=0,height=0,nativeCardinal=0,bodyRegions=0,accessoryCount=0;
 int x=0,y=0;
 uint32_t tint=0xffffffffu;
 bool matrix=false,ordinaryHuman=false,sameOwner=false;
 const unsigned char *rgba=nullptr;
};
struct Match{Kind kind=Kind::Unknown;Shape shape=Shape::Rear;uint8_t approximateSides=0;explicit operator bool()const{return kind!=Kind::Unknown;}};
// Source identities only, separately globally raw-audited. This is not an
// item/type or job lookup. No body/slot/owner inference from a hash.
constexpr uint64_t views[][4]={
 {0xeecfc1c62a987bcdull,0xbc05d33d8ac047afull,0x8adc08082d0990a2ull,0x8c3bd6691bc743d2ull},
 {0x2d87d0149621dbbaull,0x042250372dc5fec8ull,0xf718f61cbee28fbfull,0x98119111332a33deull},
 {0x8726b5ea8ebd39adull,0x92236a1bb6ce9469ull,0x76489a6051db2accull,0xdac35fb86e683435ull},
 {0x97c2d30fc934a2a1ull,0xa24e60e5d67a7f0full,0x1bdf516a76b6126cull,0x562f55cde194021cull},
 {0x10904f0242e749f9ull,0xdcfaf47d83eaf6d2ull,0x3ef3138f64bf3871ull,0xaae3f0559c9c1845ull},
 {0x10904f0242e749f9ull,0x4cf93f013f308fc3ull,0x4e3d1e6cddb8e598ull,0xd79746bfd72a0d56ull},
 {0x10904f0242e749f9ull,0x3f0cf8cbb674275bull,0x742662e6089ad366ull,0x360663929a7ddc86ull}
};
inline bool candidate(uint64_t hash){
 for(const auto&group:views)for(uint64_t h:group)if(h==hash)return true;
 return false;
}
inline constexpr bool pinnedCorpusVerified(){
#if defined(PRIMERA_BACKPACK_CORPUS_VERIFIED) && PRIMERA_BACKPACK_CORPUS_VERIFIED==1
 return true;
#else
 return false;
#endif
}
inline Match admit(const Receipt&r){
 using namespace CharacterLayers;
 constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
 if(!pinnedCorpusVerified()||!r.rgba||r.width!=32||r.height!=32||r.nativeCardinal>=4||r.bodyRegions!=regular||
    r.accessoryCount!=1||r.x||r.y||r.tint!=0xffffffffu||r.matrix||!r.ordinaryHuman||!r.sameOwner)return {};
 uint64_t key=fingerprint32(r.rgba);int found=-1,count=0;
 for(int i=0;i<7;++i)if(views[i][r.nativeCardinal]==key){found=i;++count;}
 if(count==3&&r.nativeCardinal==0&&key==views[4][0])return {Kind::MessengerConsensus,Shape::Messenger,0x0e};
 if(count!=1)return {};
 return {Kind(found),found==1||found==2?Shape::SideSatchel:found>=4?Shape::Messenger:Shape::Rear,0};
}

struct PreparedMaterial{
 Frames frames{};
 Match match{};
};
inline bool sameVisible(const unsigned char*a,const unsigned char*b){
 if(!a||!b)return false;
 for(int i=0;i<4096;i+=4){
  if(a[i+3]!=b[i+3])return false;
  if(a[i+3]&&(a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+2]!=b[i+2]))return false;
 }
 return true;
}
inline void normalize(Frame&f){for(int i=0;i<4096;i+=4)if(!f[i+3])f[i]=f[i+1]=f[i+2]=0;}
template<class Decode> bool prepareMaterial(const Receipt&r,Decode decode,PreparedMaterial&out){
 auto m=admit(r);if(!m)return false;
 PreparedMaterial result;result.match=m;
 auto decodeGroup=[&](int id,Frames&fr){
  for(int s=0;s<4;++s){
   if(!decode(views[id][s],fr[s])||CharacterLayers::fingerprint32(fr[s].data())!=views[id][s])return false;
   normalize(fr[s]);
   for(int i=3;i<4096;i+=4)if(fr[s][i]&&fr[s][i]!=255)return false;
  }
  // Hash shortlist alone is never a source receipt: exact complete normalized
  // observed raw bytes must agree with the decoded source alternative.
  return sameVisible(r.rgba,fr[r.nativeCardinal].data());
 };
 if(m.kind!=Kind::MessengerConsensus){
  if(!decodeGroup(int(m.kind),result.frames))return false;
 }else{
  Frames all[3];for(int i=0;i<3;++i)if(!decodeGroup(4+i,all[i]))return false;
  // Dominant observed opaque RGB; stable ties use lexicographic RGB order,
  // never sample an unavailable hidden alternate palette.
  std::array<unsigned char,3> neutral{};int best=-1;
  for(int i=0;i<4096;i+=4)if(r.rgba[i+3]==255){
   std::array<unsigned char,3> c{r.rgba[i],r.rgba[i+1],r.rgba[i+2]};
   int n=0;for(int j=0;j<4096;j+=4)if(r.rgba[j+3]==255&&r.rgba[j]==c[0]&&r.rgba[j+1]==c[1]&&r.rgba[j+2]==c[2])++n;
   if(n>best||(n==best&&c<neutral)){best=n;neutral=c;}
  }
  if(best<1)return false;
  for(int s=0;s<4;++s){
   auto&dst=result.frames[s];for(int i=0;i<4096;i+=4){
    const auto&a=all[0][s];const auto&b=all[1][s];const auto&c=all[2][s];
    bool same=std::equal(a.begin()+i,a.begin()+i+4,b.begin()+i)&&std::equal(a.begin()+i,a.begin()+i+4,c.begin()+i);
    if(same){std::copy_n(a.begin()+i,4,dst.begin()+i);continue;}
    // Material colour is approximate, union alpha is conservative only on
    // known compatible Messenger hidden variants. No identity is inferred.
    unsigned alpha=std::max({a[i+3],b[i+3],c[i+3]});
    if(alpha){std::copy_n(neutral.begin(),3,dst.begin()+i);dst[i+3]=static_cast<unsigned char>(alpha);}
   }
  }
 }
 if(!sameVisible(r.rgba,result.frames[r.nativeCardinal].data()))return false;
 // Preserve actual received raw bytes including inert transparent RGB.
 std::copy_n(r.rgba,4096,result.frames[r.nativeCardinal].begin());
 out=std::move(result);return true;
}
}
