// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Experimental, cloud-only. A separate actor-worn accessory mesh; not a
// portable inventory object, not a body texture or a runtime admission.
#include "character_clothing.h"
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
namespace CharacterBackpack {
using CharacterModel::Face;using CharacterModel::Part;using CharacterModel::Point;using CharacterModel::UV;using CharacterModel::Side;
using Frame=std::array<unsigned char,4096>;
using Frames=std::array<Frame,4>;
enum class Shape{Rear,SideSatchel,Messenger};
struct Span{int l=32,r=-1;bool valid()const{return l<=r;}};
struct Profile{std::array<std::array<Span,32>,4> spans{};};
inline bool opaque(const Frames&f,int side,int y,int x){return f[side][(y*32+x)*4+3]>8;}
inline Profile profile(const Frames&f){
 Profile p;
 for(int s=0;s<4;++s)for(int y=0;y<32;++y)for(int x=0;x<32;++x)
  if(opaque(f,s,y,x)){p.spans[s][y].l=std::min(p.spans[s][y].l,x);p.spans[s][y].r=std::max(p.spans[s][y].r,x);}
 return p;
}
inline float z(int y){return CharacterClothing::detail::controlHeight(float(y));}
struct Envelope {float wx,dy;};
inline Envelope envelope(float h){
 using namespace CharacterModel::detail;
 const auto& sh=shapes[unsigned(h>=15.4f?Part::Torso:Part::Pelvis)];
 const float cl=std::max(sh.rings[0].z,std::min(h,sh.rings[sh.n-1].z));
 unsigned i=0;while(i+2<sh.n&&cl>sh.rings[i+1].z)++i;
 auto a=sh.rings[i],b=sh.rings[i+1];float t=(cl-a.z)/(b.z-a.z);
 return {a.w+(b.w-a.w)*t,a.d+(b.d-a.d)*t};
}
inline Span nearest(const Profile&p,int side,int y){
 for(int d=0;d<=2;++d)for(int k:{-d,d}){
  int yy=y+k;if(yy>=0&&yy<32&&p.spans[side][yy].valid())return p.spans[side][yy];
 }
 return {};
}
inline float sourceX(int side,float x){return (side==1?16.f-x:x-16.f)*.82f;}
inline float sourceY(int side,float x){return (side==2?x-16.f:16.f-x)*.82f;}
struct Ring {float xl,xr,back,front;Envelope torso;};
struct FitSurface { bool present=false; float coordinate=0.f; };
inline Ring ring(const Profile&p,Shape shape,int y){
 const auto e=envelope(z(y));const auto n=nearest(p,1,y),s=nearest(p,0,y),east=nearest(p,2,y),west=nearest(p,3,y);
 // Geometry is an explicitly stylised visual fitting: extent/palette
 // from the source profile, torso metric from the game's existing 3D rig.
 // No real-world dimensions or unseen source-specific detail inferred.
 float xl= n.valid()?sourceX(1,float(n.r+1)):-e.wx;
 float xr= n.valid()?sourceX(1,float(n.l)):e.wx;
 if(shape==Shape::SideSatchel && y>=18 && s.valid()){xl=std::min(xl,sourceX(0,float(s.l)));xr=std::max(xr,sourceX(0,float(s.r+1)));}
 float ymin=-e.dy-.55f,ymax=-e.dy+.12f;
 if(east.valid()){ymin=std::min(ymin,sourceY(2,float(east.l)));if(shape==Shape::SideSatchel&&y>=18)ymax=std::max(ymax,sourceY(2,float(east.r+1)));}
 if(west.valid()){ymin=std::min(ymin,sourceY(3,float(west.r+1)));if(shape==Shape::SideSatchel&&y>=18)ymax=std::max(ymax,sourceY(3,float(west.l)));}
 if(shape==Shape::SideSatchel&&y>=18){
  // Shoulder satchels hang on the anatomical right hip, not a centred rear pack.
  // The pinned front/rear silhouettes agree on that side. Stretching a
  // generic backpack mesh to them is explicitly forbidden.
  xl=std::min(xl,-e.wx-.5f);xr=std::min(xr,-e.wx+.15f);
  if(xr-xl<1.f)xl=xr-1.f;
 }
 return {xl,xr,ymin,ymax,e};
}
inline Point position(const Profile&p,Shape shape,int side,int /*row*/,float x,float v){
 const Ring q=ring(p,shape,int(v));const float zz=z(int(v));const auto body=envelope(zz);
 const bool hip=shape==Shape::SideSatchel&&int(v)>=18;
 if(side==0){
  const float xx=sourceX(0,x);
  return {xx,hip?q.front:body.dy+.43f,zz};
 }
 if(side==1){
  const float xx=sourceX(1,x);
  const bool rear=!hip&&shape==Shape::SideSatchel;
  return {xx, rear?-body.dy-.43f:q.back,zz};
 }
 float yy=sourceY(side,x);
 float xx;
 if(hip){
  xx=side==2?q.xl:q.xr;
  yy=std::clamp(yy,q.back,q.front);
 }else if(shape==Shape::SideSatchel || yy>q.front){
  // Thin strap panels are attached to the outer shell of the torso.
  xx=(side==2?-1.f:1.f)*(body.wx+.43f);
 }else{
  xx=side==2?q.xl:q.xr;
  yy=std::clamp(yy,q.back,q.front);
 }
 return {xx,yy,zz};
}
template<class Support>
inline std::vector<Face> geometry(const Frames&shapeMask,const Frames&material,Shape shape,Support support){

 const auto p=profile(shapeMask);std::vector<Face> out;
 // Each nonzero source texel owns a fitted vertical surface patch on that
 // authored side only. No reprojecting a whole sheet onto every face, no
 // replacing an unseen view with frontal straps, no body-row painting.
 constexpr Side sides[]={Side::Front,Side::Back,Side::Right,Side::Left};
 for(int s=0;s<4;++s)for(int y=0;y<32;++y)for(int x=0;x<32;++x)if(opaque(material,s,y,x)){
  const float u=(x+.5f)/32.f,v=(y+.5f)/32.f;
  auto fit=[&](float x,float v){
   Point b=position(p,shape,s,y,x,v);
   // Actual existing rendered silhouette (body+ordinary clothing) determines
   // strap attachment. Native worn BACK is above suit; avoid burying source
   // pixels in a thicker garment profile. Source silhouette coordinates
   // remain fixed, only normal-depth offsets change. Adjacent rows share
   // boundary ring/projection samples at the same x and v.
   const auto f=support(s,b);
   if(f.present){
    constexpr float clearance=.11f;
    if(s==0)b.y=std::max(b.y,f.coordinate+clearance);
    else if(s==1)b.y=std::min(b.y,f.coordinate-clearance);
    else if(s==2)b.x=std::min(b.x,f.coordinate-clearance);
    else b.x=std::max(b.x,f.coordinate+clearance);
   }
   return b;
  };
  const auto lowL=fit(float(x),float(y+1));
  const auto lowR=fit(float(x+1),float(y+1));
  const auto hiL=fit(float(x),float(y));
  const auto hiR=fit(float(x+1),float(y));
  // S/N/E/W texel rows ordered screen-left to right; side map sign
  // chosen so every wall is outward-facing under production culling.
  Face face{shape==Shape::SideSatchel&&y>=18?Part::Pelvis:Part::Torso,sides[s],{lowR,lowL,hiL,hiR},{{u,v},{u,v},{u,v},{u,v}},1.f};
  out.push_back(face);
 }
 // Approximate top/bottom closure from the source-bounded bag bulk
 // only. It is not an additional exact native directional texture: use
 // dominant visible rear colour (actual authored texel), never invent
 // a label/variant. Both caps stay within the fitted source row envelope.
 // Hip satchels start below the diagonal strap at native row 18.
 int top=32,bottom=-1;
 for(int y=0;y<32;++y)if(p.spans[1][y].valid()&&
      (shape==Shape::SideSatchel?y>=18:p.spans[1][y].r-p.spans[1][y].l>=2)){
  top=std::min(top,y);bottom=std::max(bottom,y);
 }
 if(top<bottom){
  auto swatch=[&]{
   int ox=0,oy=0,best=-1;
   // Every Messenger ambiguity has exactly the same observed front
   // strap. Its modal actual texel is likewise shared by all controls;
   // never use hidden variant-specific color for approximated caps.
   int swatchSide=shape==Shape::Messenger?0:1;
   int lo=shape==Shape::Messenger?0:top,hi=shape==Shape::Messenger?31:bottom;
   for(int y=lo;y<=hi;++y)for(int x=0;x<32;++x)if(opaque(material,swatchSide,y,x)){
    const auto* px=&material[swatchSide][(y*32+x)*4];int n=0;
    for(int r=lo;r<=hi;++r)for(int c=0;c<32;++c)if(opaque(material,swatchSide,r,c)){
     const auto*q=&material[swatchSide][(r*32+c)*4];n+=px[0]==q[0]&&px[1]==q[1]&&px[2]==q[2]&&px[3]==q[3];
    }
    if(n>best){best=n;ox=x;oy=y;}
   }
   return UV{(ox+.5f)/32.f,(oy+.5f)/32.f};
  }();
  for(int edge:{top,bottom+1}){
   const auto q=ring(p,shape,edge);
   if(q.xr-q.xl<.25f||q.front-q.back<.25f)continue;
   Point a{q.xl,q.back,z(edge)},b{q.xr,q.back,z(edge)},c{q.xr,q.front,z(edge)},d{q.xl,q.front,z(edge)};
   // Texture Side::Back deliberately selects existing rear material.
   Face cap{shape==Shape::SideSatchel?Part::Pelvis:Part::Torso,shape==Shape::Messenger?Side::Front:Side::Back,{a,b,c,d},{swatch,swatch,swatch,swatch},.93f};
   if(edge!=top){std::swap(cap.p[0],cap.p[3]);std::swap(cap.p[1],cap.p[2]);}
   out.push_back(cap);
  }
 }
 return out;
}

struct Surface {Face f;unsigned row;};
inline CharacterLayers::Region region(Part p){
 using R=CharacterLayers::Region;
 switch(p){
 case Part::Pelvis:case Part::Torso:return R::Chest;
 case Part::Neck:case Part::Head:return R::Head;
 case Part::UpperArmL:case Part::ForearmL:case Part::HandL:return R::LeftArm;
 case Part::UpperArmR:case Part::ForearmR:case Part::HandR:return R::RightArm;
 case Part::ThighL:case Part::ShinL:case Part::FootL:return R::LeftLeg;
 case Part::ThighR:case Part::ShinR:case Part::FootR:return R::RightLeg;
 default:return R::None;
 }
}
inline FitSurface fitSurface(const CharacterLayers::Atlas&atlas,const std::vector<Surface>&surfaces,int side,Point p){
 // Cross-section against the actual emitted mesh at this projected point.
 // Only existing positive alpha texture contributes support; source texel
 // silhouette coordinates not shifted. This is the CPU equivalent of
 // taking the nearest outward face for the normal cardinal ray.
 bool found=false;float best=0.f;
 for(const auto&lf:surfaces){
  const auto&f=lf.f;
  float pp=side<2?p.x:p.y;
  auto horiz=[&](int i){return side<2?f.p[i].x:f.p[i].y;};
  auto depth=[&](int i){return side<2?f.p[i].y:f.p[i].x;};
  for(int k=0;k<2;++k){
   int a=0,b=k?2:1,c=k?3:2;
   float x1=horiz(a),x2=horiz(b),x3=horiz(c),y1=f.p[a].z,y2=f.p[b].z,y3=f.p[c].z;
   float det=(y2-y3)*(x1-x3)+(x3-x2)*(y1-y3);
   if(std::abs(det)<1e-6f)continue;
   float wa=((y2-y3)*(pp-x3)+(x3-x2)*(p.z-y3))/det;
   float wb=((y3-y1)*(pp-x3)+(x1-x3)*(p.z-y3))/det,wc=1-wa-wb;
   if(std::min({wa,wb,wc})<-.0001f)continue;
   int tx=unsigned(std::clamp(int((wa*f.uv[a].u+wb*f.uv[b].u+wc*f.uv[c].u)*32),0,31));
   int ty=unsigned(std::clamp(int((wa*f.uv[a].v+wb*f.uv[b].v+wc*f.uv[c].v)*32),0,31));
   unsigned col=CharacterModel::atlasColumn(f.side);
   if(atlas.rgba[((lf.row*32+ty)*CharacterLayers::width+col*32+tx)*4+3]<=8)continue;
   float d=wa*depth(a)+wb*depth(b)+wc*depth(c);
   if(!found || ((side==0||side==3)?d>best:d<best)){found=true;best=d;}
  }
 }
 return {found,best};
}


// An admitted backpack and a raised Control are mutually exclusive. On a
// proven material conflict only, its otherwise unused control strip can hold
// the final *wall* colour, at the same native UV. No extra texture/geometry,
// atlas height, click coordinate, cap colour or depth surface changes.
inline constexpr unsigned paintedWallRow=unsigned(CharacterLayers::row(CharacterLayers::Role::Control));
inline bool capFace(const Face&f){
 return f.p[0].z==f.p[1].z&&f.p[1].z==f.p[2].z&&f.p[2].z==f.p[3].z;
}
inline unsigned surfaceRow(const Face&f,bool separated){
 return separated&&!capFace(f)?paintedWallRow:CharacterLayers::backpackRow;
}
inline bool separateFlatPaint(CharacterLayers::Atlas&atlas,const Frames&material,
                              const CharacterLayers::FlatSurfacePaint&proof){
 using namespace CharacterLayers;
 if(!proof.safe||proof.strokes.empty()||atlas.rgba.size()!=size_t(width)*height*4||
        !(atlas.roles&bit(Role::Backpack))||(atlas.roles&bit(Role::Control)))return false;
 const size_t stride=size_t(cell)*width*4;
 auto*stock=atlas.rgba.data()+backpackRow*stride;
 auto*display=atlas.rgba.data()+paintedWallRow*stride;
 if(std::any_of(display,display+stride,[](unsigned char c){return c!=0;}))return false;
 // Unwind actual source-order writes. Every step must match the independently
 // recorded opaque source byte-for-byte, then restore its witnessed previous
 // value. A wrong alpha, unexplained pixel, or broken chain fails closed.
 std::array<unsigned char,4*cell*cell*4> isolated;
 std::copy_n(stock,stride,isolated.data());
 for(auto i=proof.strokes.rbegin();i!=proof.strokes.rend();++i){
  const unsigned side=i->texel/(cell*cell),pix=i->texel%(cell*cell);
  if(!proof.exactOwner(i->texel)||i->before[3]!=255||i->source[3]!=255)return false;
  auto*p=isolated.data()+4*(width*(pix/cell)+side*cell+pix%cell);
  if(!std::equal(i->source.begin(),i->source.end(),p))return false;
  std::copy(i->before.begin(),i->before.end(),p);
 }
 for(unsigned side=0;side<4;++side)for(unsigned j=0;j<cell*cell;++j){
  const auto*p=isolated.data()+4*(width*(j/cell)+side*cell+j%cell);
  const auto*q=material[side].data()+4*j;
  if(p[3]!=q[3]||(p[3]&&!std::equal(p,p+3,q)))return false;
 }
 // Commit only after proving the complete isolated cardinal material.
 // fittedGeometry still enforces its original independent RGBA check.
 std::copy_n(stock,stride,display);
 std::copy(isolated.begin(),isolated.end(),stock);
 return true;
}

template<class Profiles>
inline std::vector<Face> fittedGeometry(const CharacterLayers::Atlas&atlas,const Frames&material,Shape shape,const Profiles&profiles){
 using namespace CharacterLayers;
 std::vector<Surface> surfaces;
 CharacterModel::emitBody(CharacterModel::allParts,[&](const Face&face){
  surfaces.push_back({face,bodyRow(region(face.part))});
 });
 for(auto k:{CharacterClothing::Kind::Uniform,CharacterClothing::Kind::Outer,
             CharacterClothing::Kind::Shoes,CharacterClothing::Kind::Gloves}){
  if(!(atlas.roles&bit(CharacterClothing::role(k))))continue;
  CharacterClothing::emit(k,profiles[unsigned(k)],CharacterModel::allParts,[&](const Face&face){
   surfaces.push_back({face,unsigned(row(CharacterClothing::role(k)))});
  });
 }
 // Geometry uses the final composed row, not a second copy that could
 // miss a legitimate later exact detail. No old Body/Uniform pixels are
 // overwritten by the new standalone accessory material.
 Frames finalArt{};
 for(unsigned side=0;side<4;++side)for(unsigned y=0;y<32;++y)
  std::copy_n(atlas.rgba.data()+(size_t(backpackRow*cell+y)*width+side*cell)*4,cell*4,finalArt[side].data()+y*cell*4);
 // All known exact/neutral material pixels retain raw source alpha. A
 // differently covering/transformed later layer is a separate receipt
 // whose geometry isn't authorised by this single accessory gate.
 for(unsigned side=0;side<4;++side)for(unsigned i=0;i<4096;i+=4){
  if(finalArt[side][i+3]!=material[side][i+3])return {};
  if(finalArt[side][i+3]&&
      !std::equal(finalArt[side].begin()+i,finalArt[side].begin()+i+3,material[side].begin()+i))return {};
 }
 // Shared source-patch corners otherwise repeat the same support ray
 // up to four times. This memo is only cold-cache preparation, not per draw.
 std::array<std::unordered_map<uint64_t,FitSurface>,4> supportMemo;
 auto key=[](float a,float b){
  uint32_t x=0,y=0;std::memcpy(&x,&a,4);std::memcpy(&y,&b,4);return (uint64_t(x)<<32)|uint64_t(y);
 };
 auto result=geometry(finalArt,finalArt,shape,[&](int side,Point p){
  const auto k=key(side<2?p.x:p.y,p.z);auto&m=supportMemo[side];
  auto it=m.find(k);if(it!=m.end())return it->second;
  return m.emplace(k,fitSurface(atlas,surfaces,side,p)).first->second;
 });
 if(result.empty()||result.size()>320)return {};
 return result;
}
}
