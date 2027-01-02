// SPDX-License-Identifier: AGPL-3.0-only
// Real pinned DMI source frames + actual standard m/f body source stack.
#include "character_clothing.h"
#include <fstream>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace CharacterLayers;
using namespace CharacterModel;
using namespace CharacterClothing;
using Frames=std::array<std::array<unsigned char,4096>,4>;
static void req(bool x,const char*msg){if(!x)throw std::runtime_error(msg);}
static unsigned char*at(Atlas&a,Role r,unsigned d,unsigned x,unsigned y){
 return a.rgba.data()+4*((size_t(row(r))*32+y)*width+d*32+x);
}
using Bodies=std::array<Frames,10>;
static std::vector<Input> inputs(unsigned native,const Frames&hat,uint32_t tint){
 std::vector<Input> ls;
 constexpr Region regions[]{Region::Chest,Region::Head,Region::RightArm,Region::RightArm,Region::RightLeg,
   Region::LeftArm,Region::LeftArm,Region::LeftLeg};
 for(unsigned r=0;r<8;++r)ls.push_back({{Role::Body,regions[r],15},0,0,0xff8ac5e8u});
 for(uint32_t eyeTint:{0xff48c040u,0xffe0c018u}){
   Input eye{{Role::Eyes,Region::None,15},0,0,eyeTint};
   eye.eyePatch=true;ls.push_back(eye);
 }
 ls.push_back({classify(fingerprint32(hat[native].data()),32,32),0,0,tint});
 return ls;
}
static bool compose(const Bodies&body,const Frames&hat,std::vector<Input> ls,Atlas&a){
 auto dec=[&](size_t n,unsigned d,const unsigned char*&out){
   if(n<10)out=body[n][d].data();else out=hat[d].data(); return true;
 };
 return buildAtlas(ls,dec,a);
}
static float depthRay(const Face&f,unsigned d,float u,float z){
 auto x=[&](unsigned n){return d<2?f.p[n].x:f.p[n].y;};
 auto outward=[&](unsigned n){const float t=d<2?f.p[n].y:f.p[n].x;return (d==0||d==3)?t:-t;};
 float highest=-1e9f;
 for(auto t:{std::array<unsigned,3>{0,1,2},std::array<unsigned,3>{0,2,3}}){
   unsigned a=t[0],b=t[1],c=t[2];
   float x1=x(a),x2=x(b),x3=x(c),z1=f.p[a].z,z2=f.p[b].z,z3=f.p[c].z;
   float det=(z2-z3)*(x1-x3)+(x3-x2)*(z1-z3);
   if(std::abs(det)<1e-6f)continue;
   float i=((z2-z3)*(u-x3)+(x3-x2)*(z-z3))/det;
   float j=((z3-z1)*(u-x3)+(x1-x3)*(z-z3))/det,k=1-i-j;
   if(std::min({i,j,k})>=-.00001f)highest=std::max(highest,i*outward(a)+j*outward(b)+k*outward(c));
 }
 return highest;
}
static void verifyGeometry(const Profile&p,const Frames&hat,unsigned&depthChecks){
 std::array<std::array<unsigned,1024>,4> count{};
 std::vector<Face> body;
 emitBody(allParts,[&](const Face&f){body.push_back(f);});
 for(const auto&f:p.faces){
   const auto d=atlasColumn(f.side);
   req(f.side!=Side::Top&&f.side!=Side::Bottom,"invented closure");
   const unsigned x=unsigned(f.uv[0].u*32),y=unsigned(f.uv[0].v*32);
   req(x<32&&y<32&&hat[d][4*(32*y+x)+3]==255,"invented or transparent texture");
   req(f.part==(y<=6?Part::Head:Part::Torso),"wrong split geometry region");
   for(const auto&uv:f.uv)req(uv.u==f.uv[0].u&&uv.v==f.uv[0].v,"nonliteral source UV");
   ++count[d][32*y+x];
   for(float v:{.25f,.5f,.75f})for(float h:{.25f,.5f,.75f}){
     Point q;
     auto interp=[&](auto get){return (1-v)*(h*get(f.p[0])+(1-h)*get(f.p[1]))+
                               v*((1-h)*get(f.p[2])+h*get(f.p[3]));};
     q={interp([](Point p){return p.x;}),interp([](Point p){return p.y;}),interp([](Point p){return p.z;})};
     req(std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)&&std::abs(q.x)<12&&std::abs(q.y)<12&&q.z>=15&&q.z<33,
         "nonfinite or unbounded geometry");
     const float u=d<2?q.x:q.y,z=q.z;
     float bodyDepth=-1e9f;
     for(const auto&m:body)bodyDepth=std::max(bodyDepth,depthRay(m,d,u,z));
     float shellDepth=depthRay(f,d,u,z);
     req(shellDepth>-1e8f,"own surface did not project");
     if(bodyDepth>-1e8f){req(shellDepth>bodyDepth+.025f,"source opaque patch occluded by anatomy");++depthChecks;}
   }
 }
 for(unsigned d=0;d<4;++d)for(unsigned i=0;i<1024;++i)
    req(count[d][i]==unsigned(hat[d][4*i+3]==255),"lost or duplicate opaque source texel");
 unsigned n=0;emit(Kind::Headwear,p,lowerBody,[&](const Face&){++n;});req(!n,"headwear visible in head-hidden mode");
}
int main(int argc,char**argv){
 try{
  req(argc==2,"expected source bank");
  std::ifstream f(argv[1],std::ios::binary);
  std::array<Frames,5> hats{};std::array<Bodies,2> bodies{};
  req(bool(f.read(reinterpret_cast<char*>(hats.data()),sizeof hats))&&
      bool(f.read(reinterpret_cast<char*>(bodies.data()),sizeof bodies))&&f.peek()==std::char_traits<char>::eof(),"fixture incomplete");
  unsigned accepted=0,depth=0;
  constexpr uint32_t colors[]{0xffffffffu,0xff999999u,0xffe5b865u,0xff000000u};
  for(unsigned phase=0;phase<5;++phase)for(unsigned native=0;native<4;++native){
   if(!(Catalog::kittyHeadwearNativeMask[phase]&(1u<<native))){
     req(kittyHeadwearPhase(classify(fingerprint32(hats[phase][native].data()),32,32))==255,
         "ambiguous common front admitted"); continue;
   }
   for(unsigned sex=0;sex<2;++sex)for(uint32_t tint:colors){
     auto ls=inputs(native,hats[phase],tint);
     Atlas a;
     if(!compose(bodies[sex],hats[phase],ls,a))throw std::runtime_error("exact source failed atlas phase="+std::to_string(phase)+" dir="+std::to_string(native)+" sex="+std::to_string(sex));
     req(a.kittySourcePhase==phase&&a.kittySourceTint==tint,"actual receipt/tint lost");
     req(CharacterKittyHeadwear::proof(a),"exact final tinted source proof failed");
     auto p=profile(Kind::Headwear,a);
     if(!p.supported||!p.kittyHeadwear)throw std::runtime_error("geometry gate phase="+std::to_string(phase)+" dir="+std::to_string(native)+" sex="+std::to_string(sex));
     verifyGeometry(p,hats[phase],depth);++accepted;
   }
  }
  Atlas a;
  auto ls=inputs(1,hats[0],0xffe5b865u);
  req(compose(bodies[0],hats[0],ls,a),"base negative controls");
  const auto p=profile(Kind::Headwear,a);req(p.kittyHeadwear&&p.supported,"negative control base");
  auto changed=a;auto*pixel=at(changed,Role::Headwear,1,10,2);req(pixel[3],"fixture texel");pixel[0]^=1;
  req(!profile(Kind::Headwear,changed).supported,"same alpha altered RGB admitted");
  changed=a;changed.kittySourceTint^=0x40;req(!profile(Kind::Headwear,changed).supported,"wrong observed tint admitted");
  changed=a;changed.roles|=CharacterLayers::bit(Role::Backpack);req(!profile(Kind::Headwear,changed).supported,"unknown competing geometry");
  changed=a;changed.roles|=CharacterLayers::bit(Role::Hair);at(changed,Role::Hair,1,15,14)[3]=255;
  req(!profile(Kind::Headwear,changed).supported,"long uncertain hairstyle admitted");
  auto wrong=ls;wrong.back().x=1;
  if(compose(bodies[0],hats[0],wrong,changed))req(changed.kittySourcePhase==255&&!profile(Kind::Headwear,changed).kittyHeadwear,"shifted source claimed exact split");
  float m[20]{};for(unsigned i:{0u,5u,10u,15u})m[i]=1.f;
  wrong=ls;wrong.back().matrix=m;
  if(compose(bodies[0],hats[0],wrong,changed))req(changed.kittySourcePhase==255&&!profile(Kind::Headwear,changed).kittyHeadwear,"matrix source claimed exact split");
  auto bad=hats[0];bad[3]=hats[1][3];
  req(!compose(bodies[0],bad,ls,changed),"different hidden animation phase accepted");
  // Real S/N standard heads are the same RGBA for m/f, but their
  // hidden E/W have one alpha and one RGB difference at row10 each.
  // The existing renderer explicitly borrows a native body view for
  // these unresolved head alternates. Exact kitty material alone must
  // never authorize an allegedly exact whole body with that ambiguity.
  unsigned hiddenBodyRejected=0;
  for(unsigned native=0;native<2;++native){
    req(bodies[0][1][native]==bodies[1][1][native],"front/rear head alias changed");
    auto h=classify(fingerprint32(bodies[0][1][native].data()),32,32);
    req(h.role==Role::Body&&h.region==Region::Head&&h.mask==(1u<<native)&&
        expectedViewHash(h,2)==ambiguousView&&expectedViewHash(h,3)==ambiguousView,
        "actual head alternate uncertainty changed");
    for(unsigned side:{2u,3u}){
      unsigned alpha=0,rgb=0;
      for(unsigned i=0;i<1024;++i){
        const auto*x=bodies[0][1][side].data()+4*i;
        const auto*y=bodies[1][1][side].data()+4*i;
        if(x[3]!=y[3])++alpha;
        else if(x[3]&&std::memcmp(x,y,4))++rgb;
      }
      req(alpha==1&&rgb==1,"source m/f hidden neck differences changed");
    }
    auto borrowed=bodies[0];
    borrowed[1][2]=borrowed[1][native];
    borrowed[1][3]=borrowed[1][native];
    for(unsigned phase=0;phase<5;++phase){
      if(!(Catalog::kittyHeadwearNativeMask[phase]&(1u<<native)))continue;
      // No kitty phase covers either of the actual disputed profile
      // head texels, even if someone wished to reason through overlay.
      for(unsigned side:{2u,3u})for(unsigned x:{13u,18u})
          req(!hats[phase][side][4*(10*32+x)+3],"kitty covers disputed native neck");
      for(unsigned tint:{0xffffffffu,0xff999999u,0xffe5b865u}){
        auto nativeLs=inputs(native,hats[phase],tint);
        nativeLs[1].hint=h;nativeLs[1].approximateSides=12;
        req(compose(borrowed,hats[phase],nativeLs,changed),"native borrowed body should preserve atlas fallback path");
        req(changed.kittySourcePhase==phase&&
            (changed.approximateRoles[2]&bit(Role::Body))&&
            (changed.approximateRoles[3]&bit(Role::Body)),
            "source kitty receipt or actual body borrowed role not recorded");
        req(!CharacterKittyHeadwear::proof(changed)&&!profile(Kind::Headwear,changed).supported,
            "borrowed S/N hidden body admitted as exact kitty");
        ++hiddenBodyRejected;
      }
    }
  }
  req(hiddenBodyRejected==18,"incomplete S/N body-dependent negative matrix");
  req(accepted==128&&depth>0,"incomplete CPU source matrix");
  std::cout<<accepted<<" exact body/source/tint CPU profiles, 7 negatives, "<<depth<<" positive skull/body depth ray checks; "<<hiddenBodyRejected<<" S/N body-ambiguity negatives\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
