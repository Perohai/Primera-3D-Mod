// SPDX-License-Identifier: AGPL-3.0-only
// Independent CPU source-profile reachability audit, not D3D or admission.
#include "character_backpack.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <cmath>
using namespace CharacterLayers;using namespace CharacterModel;using namespace CharacterClothing;
static bool texel(const Face&f,unsigned d,unsigned x,unsigned y) {
 if(atlasColumn(f.side)!=d)return false;
 constexpr unsigned tris[][3]={{0,1,2},{0,2,3}};
 for(const auto&tri:tris){
  std::vector<UV> poly;
  for(unsigned i:tri)poly.push_back({f.uv[i].u*32.f,f.uv[i].v*32.f});
  for(unsigned edge=0;edge<4&&!poly.empty();++edge){
   const bool u=edge<2, lower=(edge&1)==0;
   const float limit=(float)(u?x:y)+(lower?.00001f:.99999f);
   auto dist=[&](UV q){float v=u?q.u:q.v;return lower?v-limit:limit-v;};
   std::vector<UV> clip;UV prev=poly.back();float pd=dist(prev);
   for(auto q:poly){float qd=dist(q);
    if((pd>=0)!=(qd>=0)){float t=pd/(pd-qd);clip.push_back({prev.u+(q.u-prev.u)*t,prev.v+(q.v-prev.v)*t});}
    if(qd>=0)clip.push_back(q);prev=q;pd=qd;
   }
   poly.swap(clip);
  }
  if(!poly.empty())return true;
 }
 return false;
}
static float area(const Face&f,unsigned a,unsigned b,unsigned c){
 const auto&p=f.p[a];const auto&q=f.p[b];const auto&r=f.p[c];
 float dx=q.x-p.x,dy=q.y-p.y,dz=q.z-p.z,ex=r.x-p.x,ey=r.y-p.y,ez=r.z-p.z;
 float x=dy*ez-dz*ey,y=dz*ex-dx*ez,z=dx*ey-dy*ex;return x*x+y*y+z*z;
}
int main(int argc,char**argv){
 if(argc!=4)return 1;
 std::ifstream labels(argv[1]),raw(argv[2],std::ios::binary);
 std::ofstream missed(argv[3]);missed<<"id\tdirection\tx\ty\n";
 std::cout<<"id\trole\trequested_cut\tactual_cut\tfaces\tprofile\talpha_pixels\tuv_covered\tmissing_pixels\tdegenerate\tbad_uv\tmissing_by_side\tfirst_missing\n";
 std::string label,record,px;unsigned role_,cut,slots;
 while(std::getline(labels,record)){
  std::istringstream fields(record);fields>>label>>role_>>cut>>slots>>px;
  CharacterBackpack::Frames frames{};if(!raw.read((char*)frames.data(),sizeof frames))return 2;
  auto role=Role(role_);auto kind=role==Role::Uniform?Kind::Uniform:role==Role::Outer?Kind::Outer:Kind::Shoes;
  Atlas a;a.rgba.assign(size_t(width)*height*4,0);a.roles=CharacterLayers::bit(role);
  for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)
   std::copy_n(frames[d].data()+128*y,128,a.rgba.data()+4*((size_t(row(role))*32+y)*width+32*d));
  const auto sourceAtlas=a.rgba;
  const auto p=profile(kind,a,CharacterPresets::Cut(cut));
  if(a.rgba!=sourceAtlas){std::cerr<<"profile changed source material: "<<label<<'\n';return 3;}
  unsigned n=0,gap=0,deg=0,bad=0,ms[4]={};std::string first;
  for(const auto&f:p.faces){
   if(area(f,0,1,2)<1e-9f||area(f,0,2,3)<1e-9f)++deg;
   for(unsigned i=0;i<4;++i)if(f.uv[i].u<0||f.uv[i].u>1||f.uv[i].v<0||f.uv[i].v>1||
      !std::isfinite(f.p[i].x)||!std::isfinite(f.p[i].y)||!std::isfinite(f.p[i].z))++bad;
  }
  for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)if(frames[d][4*(y*32+x)+3]>8){
   ++n;bool ok=false;for(const auto&f:p.faces)if(texel(f,d,x,y)){ok=true;break;}
   if(!ok){++gap;++ms[d];missed<<label<<'\t'<<d<<'\t'<<x<<'\t'<<y<<'\n';if(first.empty())first=std::to_string(d)+":"+std::to_string(x)+","+std::to_string(y);}
  }
  std::cout<<label<<'\t'<<role_<<'\t'<<cut<<'\t'<<int(p.cut)<<'\t'<<p.faces.size()<<'\t'<<p.supported<<'\t'
   <<n<<'\t'<<(n-gap)<<'\t'<<gap<<'\t'<<deg<<'\t'<<bad<<'\t'<<ms[0]<<','<<ms[1]<<','<<ms[2]<<','<<ms[3]<<'\t'<<first<<'\n';
 }
}
