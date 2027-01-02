// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_layers.h"
#include "character_model.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <utility>
namespace CharacterHeadset {
using Frame=std::array<unsigned char,4096>;
using Frames=std::array<Frame,4>;
struct Pixel{unsigned x,y;std::array<unsigned char,4> rgba;};
struct Source {
 bool left=false;
 unsigned family=0;
 std::array<std::vector<Pixel>,4> px{};
 Frames frames{};
 std::vector<CharacterModel::Face> faces;
 explicit operator bool() const {return family!=0&&!faces.empty();}
};
struct Proof{bool left;unsigned family;std::array<uint64_t,4> hashes;};
// Exact complete globally audited source groups. Standard headset alias
// and right/left forms, plus service headset (Clown/default service item).
// Blank opposite never supplies a positive source identity.
inline constexpr Proof proofs[]={
 {false,1,{0xd6ee80bc6eb43cf9ULL,0x3eeb9ab37a022999ULL,0x5a71d4c8a130acd9ULL,0}},
 {true,2,{0xf3e2bcbe11f1b579ULL,0x79fa58b762e6f959ULL,0,0xecb93ef0e9847319ULL}},
 {false,3,{0x77d81a2685298c8fULL,0xd2407d24908fe60fULL,0x487cc1cec25e420fULL,0}}
};
inline const Proof* identify(uint64_t h,unsigned side) {
 if(h&&side<4)for(const auto&p:proofs)if(p.hashes[side]==h)return &p;
 return nullptr;
}
inline bool candidate(uint64_t h) {
 if(!h)return false;
 for(const auto&p:proofs)for(uint64_t k:p.hashes)if(k==h)return true;
 return false;
}
inline constexpr bool pinnedCorpusVerified(){
#if defined(PRIMERA_HEADSET_CORPUS_VERIFIED) && PRIMERA_HEADSET_CORPUS_VERIFIED==1
 return true;
#else
 return false;
#endif
}
// Narrow exact-source geometry clearance for the two asymmetric shoulder
// cells of an already admitted ClownDuffel + service right headset pair.
// Caller must independently prove both complete source identities/owner;
// this does not grant a generic source/headwear clearance exception.
inline bool knownDuffelShoulderClear(const Frame&bag,const Frame&ear,unsigned side){
 if(side>=4)return false;
 for(unsigned y=0;y<=9;++y)for(unsigned x=0;x<32;++x){
  const auto alpha=bag[(y*32+x)*4+3];if(!alpha)continue;
  if(alpha!=255||y!=9||!((side==2&&x==7)||(side==3&&x==24)))return false;
  for(unsigned ey=0;ey<32;++ey)for(unsigned ex=0;ex<32;++ex)if(ear[(ey*32+ex)*4+3]){
   int dx=int(x)-int(ex),dy=int(y)-int(ey);if(dx*dx+dy*dy<37)return false;
  }
 }
 return true;
}
inline bool sameVisible(const unsigned char*a,const unsigned char*b){
 if(!a||!b)return false;
 for(unsigned i=0;i<4096;i+=4)if(a[i+3]!=b[i+3]||
     (a[i+3]&&std::memcmp(a+i,b+i,4)))return false;
 return true;
}
inline std::vector<CharacterModel::Face> geometry(const Source&e){
 using namespace CharacterModel;std::vector<Face> all;
 // Derive attached volumetric material directly from the exact UV domain
 // of production head mesh (same two triangles as drawCharacter). Only
 // source-proven ear texels are clipped/extruded; no guessed coordinates.
 struct V{Point p;float u,v;};
 constexpr float thickness=.07f;
 emitBody(bit(Part::Head)|bit(Part::Neck),[&](const Face&face){
   unsigned side=atlasColumn(face.side);
   const auto&a=face.p[0],&b=face.p[1],&d=face.p[3];Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{d.x-a.x,d.y-a.y,d.z-a.z};
   Point normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};float len=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);if(len<1e-5f)return;normal={normal.x*thickness/len,normal.y*thickness/len,normal.z*thickness/len};
   auto vertex=[&](unsigned k){return V{face.p[k],face.uv[k].u*32.f,face.uv[k].v*32.f};};
   auto shift=[&](Point p){return Point{p.x+normal.x,p.y+normal.y,p.z+normal.z};};
   for(const auto&p:e.px[side])for(const auto tri: {std::array<unsigned,3>{0,1,2},std::array<unsigned,3>{0,2,3}}){
     std::vector<V> poly{vertex(tri[0]),vertex(tri[1]),vertex(tri[2])},next;
     auto clip=[&](int axis,float boundary,bool positive){
       if(poly.empty())return;
       auto dist=[&](const V&z){float d=(axis?z.v:z.u)-boundary;return positive?d:-d;};
       next.clear();V prev=poly.back();float pd=dist(prev);
       for(const auto&q:poly){float qd=dist(q);if((pd>=0)!=(qd>=0)){float t=pd/(pd-qd);auto blend=[&](float x,float y){return x+(y-x)*t;};next.push_back({{blend(prev.p.x,q.p.x),blend(prev.p.y,q.p.y),blend(prev.p.z,q.p.z)},blend(prev.u,q.u),blend(prev.v,q.v)});}if(qd>=0)next.push_back(q);prev=q;pd=qd;}poly.swap(next);
     };
     clip(0,p.x,true);clip(0,p.x+1.f,false);clip(1,p.y,true);clip(1,p.y+1.f,false);if(poly.size()<3)continue;
     float area=0;for(size_t k=1;k+1<poly.size();++k){const auto&a=poly[0].p,&b=poly[k].p,&c=poly[k+1].p;Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};float nx=u.y*v.z-u.z*v.y,ny=u.z*v.x-u.x*v.z,nz=u.x*v.y-u.y*v.x;area+=std::sqrt(nx*nx+ny*ny+nz*nz);}if(area<1e-5f)continue;
     const UV tex{(p.x+.5f)/32.f,(p.y+.5f)/32.f};auto add=[&](Point a,Point b,Point c,Point d){all.push_back({Part::Head,face.side,{a,b,c,d},{tex,tex,tex,tex},face.shade});};
     for(size_t k=1;k+1<poly.size();++k)add(shift(poly[0].p),shift(poly[k].p),shift(poly[k+1].p),shift(poly[k+1].p));
     for(size_t k=0;k<poly.size();++k){size_t n=(k+1)%poly.size();add(poly[k].p,poly[n].p,shift(poly[n].p),shift(poly[k].p));}
   }
 });
 // For an observed radio pixel outside the head/neck UV silhouette,
 // build a small connected extension from the nearest proven same-cardinal
 // tangent mapping. Only actual known source cells, no hidden pixel color.
 // Cap translation toward existing contact is bounded and checked below.
 std::vector<Face> headFaces;
 emitBody(bit(Part::Head)|bit(Part::Neck),[&](const Face&f){headFaces.push_back(f);});
 auto represented=[&](unsigned side,const Pixel&p){for(const auto&f:all)if(atlasColumn(f.side)==side&&unsigned(f.uv[0].u*32)==p.x&&unsigned(f.uv[0].v*32)==p.y)return true;return false;};
 // Expand outward by source-neighbor order, all cardinal texel slots explicit.
 for(unsigned repeat=0;repeat<3;++repeat)for(unsigned side=0;side<4;++side)for(const auto&p:e.px[side]){
    if(represented(side,p))continue;
    struct Choice{const Face*f;std::array<unsigned,3> tri;float dist;};std::vector<Choice> choices;
    auto nearSegment=[&](float x,float y,float ax,float ay,float bx,float by){float dx=bx-ax,dy=by-ay,l=dx*dx+dy*dy,t=l>0?std::clamp(((x-ax)*dx+(y-ay)*dy)/l,0.f,1.f):0.f;dx=x-(ax+t*dx);dy=y-(ay+t*dy);return dx*dx+dy*dy;};
    for(const auto&f:headFaces)if(atlasColumn(f.side)==side)for(const auto tri:{std::array<unsigned,3>{0,1,2},std::array<unsigned,3>{0,2,3}}){
       const auto u=f.uv[tri[0]],v=f.uv[tri[1]],w=f.uv[tri[2]];
       const float ax=u.u*32,ay=u.v*32,bx=v.u*32,by=v.v*32,cx=w.u*32,cy=w.v*32,x=p.x+.5f,y=p.y+.5f;
       const float determinant=(bx-ax)*(cy-ay)-(cx-ax)*(by-ay);if(std::abs(determinant)<.001f)continue;
       const float dist=std::min({nearSegment(x,y,ax,ay,bx,by),nearSegment(x,y,bx,by,cx,cy),nearSegment(x,y,cx,cy,ax,ay)});
       if(dist<=9.f)choices.push_back({&f,tri,dist});
    }
    std::stable_sort(choices.begin(),choices.end(),[](const Choice&a,const Choice&b){return a.dist<b.dist;});
    for(const auto&choice:choices){
    const auto&f=*choice.f;const auto tri=choice.tri;
    const auto uv0=f.uv[tri[0]],uv1=f.uv[tri[1]],uv2=f.uv[tri[2]];
    const float ax=uv0.u*32,ay=uv0.v*32,bx=uv1.u*32,by=uv1.v*32,cx=uv2.u*32,cy=uv2.v*32,det=(bx-ax)*(cy-ay)-(cx-ax)*(by-ay);
    auto map=[&](float x,float y){float u=((x-ax)*(cy-ay)-(y-ay)*(cx-ax))/det,v=((bx-ax)*(y-ay)-(by-ay)*(x-ax))/det;const auto&a=f.p[tri[0]],&b=f.p[tri[1]],&c=f.p[tri[2]];return Point{a.x+(b.x-a.x)*u+(c.x-a.x)*v,a.y+(b.y-a.y)*u+(c.y-a.y)*v,a.z+(b.z-a.z)*u+(c.z-a.z)*v};};
    std::array<Point,4> q{map(p.x,p.y),map(p.x+1,p.y),map(p.x+1,p.y+1),map(p.x,p.y+1)};
    const auto&a=f.p[0],&b=f.p[1],&d=f.p[3];Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{d.x-a.x,d.y-a.y,d.z-a.z};Point normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};float len=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
    if(len<1e-4f)continue;
    normal={normal.x*thickness/len,normal.y*thickness/len,normal.z*thickness/len};
    // Require contact with an already proven piece on SAME source cardinal
    // (adjacent actual source cell). No detached microphone dots.
    Point shift{};float matchDist=1e9f;
    for(const auto&other:all){const unsigned otherSide=atlasColumn(other.side);
      int dx=int(other.uv[0].u*32)-int(p.x),dy=int(other.uv[0].v*32)-int(p.y);
      if(std::abs(dy)>1||(otherSide==side&&std::abs(dx)>1))continue;
      // Across the exact proven native views the matching row is the
      // same source earpiece band. Contact the actual supported side patch
      // even if its S/N texel lay outside the head UV silhouette.
      bool sameBand=false;for(const auto&actual:e.px[otherSide])if(actual.y==unsigned(other.uv[0].v*32)&&actual.rgba==p.rgba)sameBand=true;
      if(otherSide!=side&&!sameBand)continue;
      for(const auto&r:other.p)for(const auto&x:q){Point t{r.x-x.x,r.y-x.y,r.z-x.z};float sq=t.x*t.x+t.y*t.y+t.z*t.z;if(sq<matchDist){matchDist=sq;shift=t;}}}
    if(matchDist>1.5f*1.5f)continue;
    for(auto&x:q){x.x+=shift.x;x.y+=shift.y;x.z+=shift.z;}
    bool good=true;for(auto x:q)good&=x.z>=22.8f&&x.z<=29.f&&std::abs(x.x)<=6.5f&&std::abs(x.y)<=5.f&&(e.left?x.x>=-.1f:x.x<=.1f);
    for(unsigned k=0;k<4;++k){const auto&a=q[k],&b=q[(k+1)%4];float dx=a.x-b.x,dy=a.y-b.y,dz=a.z-b.z;good&=dx*dx+dy*dy+dz*dz<=1.75f*1.75f;}
    if(!good)continue;
    // Ensure outward winding as original local face.
    Point i{q[1].x-q[0].x,q[1].y-q[0].y,q[1].z-q[0].z},j{q[3].x-q[0].x,q[3].y-q[0].y,q[3].z-q[0].z};
    if((i.y*j.z-i.z*j.y)*normal.x+(i.z*j.x-i.x*j.z)*normal.y+(i.x*j.y-i.y*j.x)*normal.z<0)std::swap(q[1],q[3]);
    auto top=[&](Point x){return Point{x.x+normal.x,x.y+normal.y,x.z+normal.z};};
    UV tex{(p.x+.5f)/32.f,(p.y+.5f)/32.f};auto add=[&](Point a,Point b,Point c,Point d){all.push_back({Part::Head,f.side,{a,b,c,d},{tex,tex,tex,tex},f.shade});};
    add(top(q[0]),top(q[1]),top(q[2]),top(q[3]));add(q[3],q[2],q[1],q[0]);for(unsigned k=0;k<4;++k){unsigned n=(k+1)%4;add(q[k],q[n],top(q[n]),top(q[k]));}
    break;
    }
 }
 return all;
}

struct Receipt {
 unsigned width=0,height=0,native=0,bodyRegions=0,count=0;
 int x=0,y=0;
 uint32_t tint=0xffffffffu;
 bool matrix=false,regular=false,aligned=false;
 const unsigned char *rgba=nullptr;
};
template<class Decode> inline bool prepare(const Receipt&r,Decode decode,Source&out){
 using namespace CharacterLayers;
 constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
 if(!pinnedCorpusVerified()||!r.rgba||r.width!=32||r.height!=32||
    r.native>=4||r.bodyRegions!=regular||r.count!=1||r.x||r.y||
    r.tint!=0xffffffffu||r.matrix||!r.regular||!r.aligned)return false;
 const auto key=fingerprint32(r.rgba);
 const auto *proof=identify(key,r.native);if(!proof)return false;
 Source source;source.left=proof->left;source.family=proof->family;
 const auto hint=classify(key,32,32);
 if(hint.role!=Role::Detail||hint.mask!=(1u<<r.native))return false;
 for(unsigned side=0;side<4;++side) {
    const auto h=proof->hashes[side];
    if(expectedViewHash(hint,side)!=h)return false;
    if(!h)continue;
    auto&raw=source.frames[side];
    if(!decode(h,raw)||fingerprint32(raw.data())!=h)return false;
    const auto current=classify(h,32,32);
    if(current.role!=Role::Detail||current.mask!=(1u<<side))return false;
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
      const auto*p=raw.data()+(y*32+x)*4;
      if(p[3]){
        if(p[3]!=255||y<6||y>9||faceZone(side,x,y)||eyeArtZone(side,x,y))return false;
        source.px[side].push_back({x,y,{p[0],p[1],p[2],p[3]}});
      }
    }
    if(source.px[side].size()!=4)return false;
    for(unsigned k=0;k<4;++k)if(source.px[side][k].y!=6+k)return false;
 }
 // Exact current raw normalized bytes, not hash alone.
 if(!sameVisible(r.rgba,source.frames[r.native].data()))return false;
 std::copy_n(r.rgba,4096,source.frames[r.native].data());
 source.faces=geometry(source);
 if(source.faces.empty()||source.faces.size()>160)return false;
 bool seen[4][1024]{};
 for(const auto&f:source.faces){
    const unsigned side=CharacterModel::atlasColumn(f.side);
    const unsigned x=unsigned(f.uv[0].u*32),y=unsigned(f.uv[0].v*32);
    if(side>=4||x>=32||y>=32||!source.frames[side][(y*32+x)*4+3])return false;
    for(unsigned k=0;k<4;++k){
      const auto&p=f.p[k];
      if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||
         std::abs(p.x)>6.6f||std::abs(p.y)>5.1f||p.z<22.6f||p.z>29.2f)return false;
      if(f.uv[k].u!=f.uv[0].u||f.uv[k].v!=f.uv[0].v)return false;
    }
    seen[side][y*32+x]=true;
 }
 for(unsigned side=0;side<4;++side)for(const auto&p:source.px[side])if(!seen[side][p.y*32+p.x])return false;
 out=std::move(source);
 return true;
}
inline bool visibleFrom(bool left,float eyeX,float eyeY){
 // The opposite cardinal source is completely blank. Source-supported
 // front/back/near-side geometry only; diagonal ties remain stable.
 return !((left?eyeX<0.f:eyeX>0.f)&&std::abs(eyeX)>std::abs(eyeY)*1.001f);
}
} // namespace CharacterHeadset
