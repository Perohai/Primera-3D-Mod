// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_clothing.h"
#include "character_headset.h"
namespace CharacterMask {
using Frames=CharacterHeadset::Frames;
using namespace CharacterModel;
using CharacterClothing::Span;
using namespace CharacterClothing::detail;
inline bool puff(const unsigned char*p) {
 return p[3]&&((p[0]==242&&p[1]==127&&p[2]==24)||(p[0]==225&&p[1]==108&&p[2]==13));
}
inline bool pixel(const Frames&frames,unsigned side,unsigned x,unsigned y,bool orange) {
 const auto*p=frames[side].data()+4*(32*y+x);return p[3]&&puff(p)==orange;
}
inline Span span(const Frames&frames,unsigned side,unsigned y,bool orange,unsigned group=2) {
 Span s;for(unsigned x=0;x<32;++x)if(pixel(frames,side,x,y,orange)&&
  (group==2||side>=2||unsigned(x>=16)==(side==1?1-group:group))){
  s.left=std::min(s.left,uint8_t(x));s.right=std::max(s.right,uint8_t(x+1));++s.count;
 }
 return s;
}
struct Rect {float xl,xr,yr,yf,z;};
inline Rect rect(const Frames&frames,unsigned row,unsigned group) {
 auto s=span(frames,0,row,true,group),n=span(frames,1,row,true,group),e=span(frames,2,row,true),w=span(frames,3,row,true);
 float xl=((float(s.left)+float(31-n.right))*.5f-15.5f)*.89f;
 float xr=((float(s.right)+float(31-n.left))*.5f-15.5f)*.89f;
 float yr=((float(e.left)+float(32-w.right))*.5f-16.5f)*.87f;
 float yf=((float(e.right)+float(32-w.left))*.5f-16.5f)*.87f;
 return {xl,xr,yr,yf,hatHeight(float(row))};
}
inline Rect edge(const Frames&frames,unsigned row,unsigned group) {
 auto a=rect(frames,std::max(2u,row?row-1:0u),group),b=rect(frames,std::min(7u,row),group);
 return {(a.xl+b.xl)*.5f,(a.xr+b.xr)*.5f,(a.yr+b.yr)*.5f,(a.yf+b.yf)*.5f,hatHeight(float(row))};
}
inline Point point(Rect r,unsigned k) {
 constexpr float xs[]={.15f,.85f,1.f,1.f,.85f,.15f,0.f,0.f}, ys[]={0.f,0.f,.15f,.85f,1.f,1.f,.85f,.15f};
 return {r.xl+xs[k]*(r.xr-r.xl),r.yr+ys[k]*(r.yf-r.yr),r.z};
}
inline UV uv(Rect r,Point p,Side s,Span span,unsigned row) {
 const float ox=(p.x-r.xl)/(r.xr-r.xl),oy=(p.y-r.yr)/(r.yf-r.yr);
 float t=s==Side::Back?1-ox:s==Side::Right?(oy-.15f)/.70f:s==Side::Left?(1.f-oy-.15f)/.70f:ox;
 t=std::clamp(t,0.f,1.f);
 return {(span.left+.01f+t*(span.right-span.left-.02f))/32.f,(row+.5f)/32.f};
}
inline std::vector<Face> geometry(const Frames&frames) {
 std::vector<Face> out;
 // Fit only non-orange face and strap spans to head envelope, not the
 // external silhouette of the two orange tufts.
 CharacterClothing::Profile p;
 for(unsigned side=0;side<4;++side)for(unsigned y=0;y<32;++y) {
   auto s=span(frames,side,y,false);p.spans[side][y]=s;
   if(s.visible()){p.top=std::min(p.top,uint8_t(y));p.bottom=std::max(p.bottom,uint8_t(y+1));p.sides|=1u<<side;}
 }
 constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,Side::Front,Side::Front,Side::Right,Side::Back};
 for(unsigned y=p.top;y<p.bottom;++y) {
  auto hi=hatRing(p,y),lo=hatRing(p,y+1);
  for(unsigned k=0;k<8;++k) {
   auto s=walls[k];auto sp=p.spans[atlasColumn(s)][y];if(!sp.visible())continue;
   auto j=(k+1)%8;Face f{Part::Head,s,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},wallShade(s)};
   // Map the actual nonorange span (transparent intentional cutouts stay).
   for(unsigned i=0;i<4;++i){
    const auto &r=i<2?lo:hi;const auto v=f.p[i];
    const float hx=(v.x/r.width+1.f)*.5f,hy=(v.y+r.rear)/(r.rear+r.front);
    const float t=std::clamp(s==Side::Back?1.f-hx:s==Side::Right?(hy-.1f)/.8f:s==Side::Left?(1.f-hy-.1f)/.8f:hx,0.f,1.f);
    f.uv[i]={(sp.left+.01f+t*(sp.right-sp.left-.02f))/32.f,(y+.5f)/32.f};
   }
   out.push_back(f);
  }
 }
 // Two source-supported volumetric tufts; per-row edges shared. No
 // stamping face textures on caps. Both puffs share an actual S/N row,
 // profile orange source is the only available surface for E/W.
 for(unsigned group=0;group<2;++group) {
  for(unsigned y=2;y<=7;++y) {
   auto hi=edge(frames,y,group),lo=edge(frames,y+1,group);
   // Shrink top/bottom bounds to reduce boxiness, remain positive.
   for(unsigned k=0;k<8;++k) {
    auto s=walls[k];auto sp=span(frames,atlasColumn(s),y,true,group);if(!sp.visible())continue;
    auto j=(k+1)%8;Face f{Part::Head,s,{point(lo,k),point(lo,j),point(hi,j),point(hi,k)}, {},wallShade(s)};
    for(unsigned i=0;i<4;++i)f.uv[i]=uv(i<2?lo:hi,f.p[i],s,sp,y);
    out.push_back(f);
   }
  }
  // Only orange same-row material spans are used for caps.
  auto cap=[&](unsigned row,bool top) {
   auto r=edge(frames,top?row:row+1,group);
   auto sp=span(frames,0,row,true,group);
   auto add=[&](unsigned a,unsigned b,unsigned c,unsigned d){
    Face f{Part::Head,Side::Front,{point(r,a),point(r,b),point(r,c),point(r,d)}, {},1.f};
    for(unsigned i=0;i<4;++i)f.uv[i]=uv(r,f.p[i],Side::Front,sp,row);
    if(!top){std::swap(f.p[1],f.p[3]);std::swap(f.uv[1],f.uv[3]);}
    out.push_back(f);
   };
   add(0,1,2,3);add(0,3,4,7);add(4,5,6,7);
  };
  cap(2,true);cap(7,false);
 }
 // Attach a source-exact opaque inner mask shell at the head itself. The
 // separate outer geometry is the volume; this contact shell prevents
 // exposed skin through seams, without re-painting the body atlas. Partial
 // alpha belongs exclusively to the outer shell (no second blend).
 emitBody(bit(Part::Head)|bit(Part::Neck),[&](const Face&face){
    const unsigned side=atlasColumn(face.side);
    const auto&a=face.p[0],&b=face.p[1],&d=face.p[3];
    Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{d.x-a.x,d.y-a.y,d.z-a.z};
    Point normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    float len=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
    if(len<1e-5f)return;
    const float thickness=.0015f;
    normal={normal.x*thickness/len,normal.y*thickness/len,normal.z*thickness/len};
    struct V{Point p;float u,v;};
    auto vertex=[&](unsigned k){return V{face.p[k],face.uv[k].u*32.f,face.uv[k].v*32.f};};
    auto shift=[&](Point p){return Point{p.x+normal.x,p.y+normal.y,p.z+normal.z};};
    bool used[32][32]{};
    auto opaque=[&](unsigned x,unsigned y){return !used[y][x]&&frames[side][4*(32*y+x)+3]==255;};
    for(unsigned y=2;y<=10;++y)for(unsigned x=7;x<=23;++x) {
       if(!opaque(x,y))continue;
       unsigned endX=x+1,endY=y+1;
       while(endX<32&&opaque(endX,y))++endX;
       while(endY<32){bool full=true;for(unsigned k=x;k<endX;++k)full&=opaque(k,endY);if(!full)break;++endY;}
       for(unsigned yy=y;yy<endY;++yy)for(unsigned xx=x;xx<endX;++xx)used[yy][xx]=true;
       for(const auto tri:{std::array<unsigned,3>{0,1,2},std::array<unsigned,3>{0,2,3}}) {
         std::vector<V> poly{vertex(tri[0]),vertex(tri[1]),vertex(tri[2])},next;
         auto clip=[&](unsigned axis,float boundary,bool positive){
           if(poly.empty())return;
           auto dist=[&](const V&z){float d=(axis?z.v:z.u)-boundary;return positive?d:-d;};
           next.clear();V prev=poly.back();float pd=dist(prev);
           for(const auto&q:poly){float qd=dist(q);
             if((pd>=0)!=(qd>=0)){float t=pd/(pd-qd);auto blend=[&](float x,float y){return x+(y-x)*t;};next.push_back({{blend(prev.p.x,q.p.x),blend(prev.p.y,q.p.y),blend(prev.p.z,q.p.z)},blend(prev.u,q.u),blend(prev.v,q.v)});}
             if(qd>=0)next.push_back(q);
             prev=q;pd=qd;
           }poly.swap(next);
         };
         clip(0,float(x),true);clip(0,float(endX),false);clip(1,float(y),true);clip(1,float(endY),false);
         if(poly.size()<3)continue;
         auto tex=[&](const V&v){return UV{std::clamp(v.u,float(x)+.0001f,float(endX)-.0001f)/32.f,
                                                           std::clamp(v.v,float(y)+.0001f,float(endY)-.0001f)/32.f};};
         for(size_t j=1;j+1<poly.size();++j){
            const auto a=poly[0].p,b=poly[j].p,c=poly[j+1].p;
            const Point U{b.x-a.x,b.y-a.y,b.z-a.z},V{c.x-a.x,c.y-a.y,c.z-a.z};
            const float nx=U.y*V.z-U.z*V.y,ny=U.z*V.x-U.x*V.z,nz=U.x*V.y-U.y*V.x;
            if(nx*nx+ny*ny+nz*nz<1e-9f)continue;
            out.push_back({face.part,face.side,{shift(a),shift(b),shift(c),shift(c)},{tex(poly[0]),tex(poly[j]),tex(poly[j+1]),tex(poly[j+1])},face.shade});
         }
       }
    }
 });
 return out;
}

using Frame=CharacterHeadset::Frame;
inline constexpr std::array<uint64_t,4> hashes={
  0x48f9487581208b62ULL,0xa993bb7eba908d04ULL,0x38a210212c4fdebeULL,0xa478ca2e6c2ad7feULL};
inline constexpr std::array<std::array<uint64_t,4>,2> headHashes={{
 {0xe3c3c3a1f50de8aeULL,0x040b38ec00afe474ULL,0xddcfdfb76c952522ULL,0xbb66315aa5b8795eULL},
 {0xe3c3c3a1f50de8aeULL,0x040b38ec00afe474ULL,0xad03a362257cc43dULL,0xf60c0baabaffe3f9ULL}}};
inline constexpr std::array<std::array<uint64_t,4>,2> chestHashes={{
 {0xcf28781e655e5327ULL,0xec3c225b6e2446f7ULL,0x8d7a792be8db407fULL,0x9938fab3d7eb3f5cULL},
 {0x84f447fc07ece4eeULL,0x38467d3691d3c2e5ULL,0xc6f99eb7824ff024ULL,0x6d6e8aed110f60cdULL}}};
inline constexpr bool pinnedCorpusVerified(){
#if defined(PRIMERA_MASK_CORPUS_VERIFIED) && PRIMERA_MASK_CORPUS_VERIFIED==1
    return true;
#else
    return false;
#endif
}
inline bool candidate(uint64_t key){return key&&std::find(hashes.begin(),hashes.end(),key)!=hashes.end();}
inline bool canonical(uint64_t key,unsigned side,const std::array<std::array<uint64_t,4>,2>&table) {
 return side<4&&key&&(table[0][side]==key||table[1][side]==key);
}
struct Receipt {
 unsigned width=0,height=0,native=0,regions=0,count=0;
 int x=0,y=0;uint32_t tint=0xffffffffu;bool matrix=false,aligned=false;
 const unsigned char *rgba=nullptr,*head=nullptr,*chest=nullptr;
};
struct Source {
 Frames frames{};
 std::vector<Face> faces;
 bool compatibleRear=false; // known ordinary human head route; not species identity
};
template<class Decode>bool prepare(const Receipt&r,Decode decode,Source&out) {
 using namespace CharacterLayers;
 constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
 if(!pinnedCorpusVerified()||r.width!=32||r.height!=32||r.native>=4||r.count!=1||
    r.regions!=regular||r.x||r.y||r.tint!=0xffffffffu||r.matrix||!r.aligned||
    !r.rgba||!r.head||!r.chest)return false;
 const auto raw=fingerprint32(r.rgba),head=fingerprint32(r.head),chest=fingerprint32(r.chest);
 if(raw!=hashes[r.native]||!canonical(head,r.native,headHashes)||!canonical(chest,r.native,chestHashes))return false;
 auto known=[&](uint64_t key,const unsigned char*p,Region region){
    const auto hint=classify(key,32,32);
    Frame bytes{};return hint.role==Role::Body&&hint.region==region&&hint.mask==(1u<<r.native)&&
      decode(key,bytes)&&fingerprint32(bytes.data())==key&&CharacterHeadset::sameVisible(bytes.data(),p);
 };
 // The rear mask itself is aliased by two differently shaped species masks.
 // Ordinary-human canonical head and torso source bytes, same native side
 // and actual full rig are positive compatibility evidence. Do not infer
 // species identity, or use the rear mask as proof of a hidden head.
 if(!known(head,r.head,Region::Head)||!known(chest,r.chest,Region::Chest))return false;
 Source s; s.compatibleRear=r.native==1;
 constexpr unsigned nonblank[]={97,63,54,54},partial[]={0,5,1,1};
 const auto h=classify(raw,32,32);
 if(h.role!=Role::Detail||h.mask!=(1u<<r.native))return false;
 for(unsigned side=0;side<4;++side) {
   auto &f=s.frames[side];
   if(expectedViewHash(h,side)!=hashes[side]||!decode(hashes[side],f)||fingerprint32(f.data())!=hashes[side])return false;
   const auto hint=classify(hashes[side],32,32);
   if(hint.role!=Role::Detail||hint.mask!=(1u<<side))return false;
   unsigned count=0,translucent=0;
   for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
      unsigned a=f[4*(32*y+x)+3];if(!a)continue;++count;
      if(x<7||x>23||y<2||y>10||(a!=255&&a!=66&&a!=171))return false;
      translucent+=a!=255;
   }
   if(count!=nonblank[side]||translucent!=partial[side])return false;
 }
 if(!CharacterHeadset::sameVisible(s.frames[r.native].data(),r.rgba))return false;
 std::copy_n(r.rgba,4096,s.frames[r.native].data());
 s.faces=geometry(s.frames);
 if(s.faces.size()<149||s.faces.size()>500)return false;
 for(const auto&f:s.faces){
   const auto&a=f.p[0],&b=f.p[1],&d=f.p[3];const Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{d.x-a.x,d.y-a.y,d.z-a.z};
   const float nx=u.y*v.z-u.z*v.y,ny=u.z*v.x-u.x*v.z,nz=u.x*v.y-u.y*v.x;
   if(nx*nx+ny*ny+nz*nz<1e-9f)return false;
   for(unsigned i=0;i<4;++i){const auto&p=f.p[i];const auto uv=f.uv[i];
     if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||
        std::abs(p.x)>7.6f||p.y<-4.8f||p.y>3.81f||p.z<22.1f||p.z>31.3f||
        !std::isfinite(uv.u)||!std::isfinite(uv.v)||uv.u<0||uv.u>1||uv.v<0||uv.v>1)return false;
   }
 }
 out=std::move(s);return true;
}
// Applied to the actual already-resolved per-layer image while building the
// trial atlas, not to inventory metadata or a guessed hidden composition.
inline bool compatibleLayer(const CharacterLayers::Input&l,const unsigned char*art,
                          const Source&s,unsigned side,bool maskAfter) {
 using namespace CharacterLayers;
 if(l.hint.role==Role::Body)return maskAfter;
 if(l.eyePatch)return maskAfter&&!l.x&&!l.y&&!l.matrix&&(l.tint>>24)==255;
 if(side>=4||l.x||l.y||l.matrix||(l.tint>>24)!=255||l.approximateSides||l.unresolvedAlternateSides)return false;
 const auto role=l.hint.role;
 const bool wearable=role==Role::Uniform||role==Role::Outer||role==Role::Shoes||
                     role==Role::Gloves||role==Role::Backpack;
 if(!wearable&&role!=Role::Detail)return false;
 if(!art)return true; // only after stock resolver proved absence
 for(unsigned y=0;y<=10;++y)for(unsigned x=0;x<32;++x){
   const unsigned i=(32*y+x)*4;if(!art[i+3])continue;
   // Generic flat head marks may be an ear, mask, blood or unknown cover.
   // Known ordinary clothing and bags can coexist only on disjoint source
   // cells, preserving actual layered occlusion and avoiding intersections.
   if(role==Role::Detail||s.frames[side][i+3])return false;
 }
 return true;
}
}
