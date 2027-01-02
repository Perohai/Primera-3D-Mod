// SPDX-License-Identifier: AGPL-3.0-only
// Real source and synthetic linked-footwear geometry. CPU only.
#include "character_backpack.h"
#include "local_character_pose.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using namespace CharacterLayers;
using namespace CharacterModel;
using namespace CharacterClothing;
using CharacterPresets::Cut;
using CharacterBackpack::Frames;
void require(bool ok,const char*why){if(!ok)throw std::runtime_error(why);}
unsigned shoesRow(){return unsigned(row(Role::Shoes));}
unsigned char* pixel(Atlas&a,unsigned d,unsigned x,unsigned y) {
    return a.rgba.data()+4*((size_t(shoesRow())*32+y)*width+d*32+x);
}
Atlas atlasOf(const Frames&f){
    Atlas a;a.roles=CharacterLayers::bit(Role::Shoes);a.rgba.resize(size_t(width)*height*4);
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)
        std::copy_n(f[d].data()+128*y,128,pixel(a,d,0,y));
    return a;
}
Frames synthetic(){
    Frames f{};
    for(unsigned d=0;d<4;++d)for(unsigned y=28;y<32;++y)for(unsigned x=0;x<32;++x)
        if(linkedRows[d][y-28]&(uint32_t(1)<<x)){
            auto*p=f[d].data()+4*(32*y+x);p[0]=60+x;p[1]=90+y;p[2]=70+d;p[3]=255;
            if(y==31&&x==linkedBridgeX[d]){p[0]=24;p[1]=25;p[2]=30;}
        }
    return f;
}
float area2(const Face&f,unsigned a,unsigned b,unsigned c) {
    const auto&p=f.p[a],&q=f.p[b],&r=f.p[c];
    const Point u{q.x-p.x,q.y-p.y,q.z-p.z},v{r.x-p.x,r.y-p.y,r.z-p.z};
    const float x=u.y*v.z-u.z*v.y,y=u.z*v.x-u.x*v.z,z=u.x*v.y-u.y*v.x;
    return x*x+y*y+z*z;
}
bool sourceTexel(const Face&f,unsigned d,unsigned x,unsigned y){
    if(atlasColumn(f.side)!=d)return false;
    constexpr unsigned triangles[][3]={{0,1,2},{0,2,3}};
    for(const auto&tri:triangles){
        std::vector<UV> poly;
        for(unsigned i:tri)poly.push_back({f.uv[i].u*32.f,f.uv[i].v*32.f});
        for(unsigned edge=0;edge<4&&!poly.empty();++edge){
            const bool u=edge<2,lower=(edge&1u)==0;
            const float limit=float(u?x:y)+(lower?.00001f:.99999f);
            auto dist=[&](UV q){float v=u?q.u:q.v;return lower?v-limit:limit-v;};
            std::vector<UV> next;UV prev=poly.back();float pd=dist(prev);
            for(auto q:poly){
                float qd=dist(q);
                if((pd>=0)!=(qd>=0)){float t=pd/(pd-qd);next.push_back({prev.u+(q.u-prev.u)*t,prev.v+(q.v-prev.v)*t});}
                if(qd>=0)next.push_back(q);
                prev=q;pd=qd;
            }
            poly.swap(next);
        }
        if(!poly.empty())return true;
    }
    return false;
}

void verify(const Frames&f,Profile&reference,PresetMeshCache&cache,bool first){
    auto a=atlasOf(f);const auto raw=a.rgba;
    auto p=profile(Kind::Shoes,a,Cut::LinkedFootwear,&cache);
    require(p.supported&&p.cut==Cut::LinkedFootwear&&p.faces.size()==62&&a.rgba==raw,"linked source profile wrong");
    if(first)reference=p;
    else require(&reference.faces[0]==&p.faces[0],"palette changed neutral linked mesh");
    const auto ordinary=profile(Kind::Shoes,a,Cut::Boots);
    require(ordinary.supported&&ordinary.cut==Cut::Boots,"old ordinary boots unavailable");
    unsigned n=0,l=0,r=0;
    std::vector<CharacterBackpack::Surface> surfaces;
    for(size_t i=0;i<p.faces.size();++i){
        const auto&face=p.faces[i];
        require(area2(face,0,1,2)>1e-9f&&area2(face,0,2,3)>1e-9f,"degenerate link geometry");
        const bool bridge=i+linkedBridgeFaceCount>=p.faces.size();
        for(unsigned v=0;v<4;++v){
            const auto&q=face.p[v];const auto&uv=face.uv[v];
            require(std::isfinite(q.x)&&std::isfinite(q.y)&&q.z>=0&&q.z<=2.65f&&uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,
                    "linked profile left foot/source bounds");
            if(!bridge)require(face.part==Part::FootL?q.x>0.f:q.x<0.f,"independent shoe crossed foot gap");
            const auto local=LocalCharacterPose::point(face.part,q);
            require(local.x==q.x&&local.z==q.z,"linked face leaves local pose");
            if(bridge){
                require(q.z<=.32f&&unsigned(uv.v*32)==31&&unsigned(uv.u*32)==linkedBridgeX[atlasColumn(face.side)],
                        "bridge uses unknown geometry or source pixel");
            }
        }
        if(!bridge)(face.part==Part::FootL?l:r)++;
        surfaces.push_back({face,shoesRow()});
    }
    require(l==28&&r==28,"two separate true shoe shells required");
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        const auto*px=pixel(a,d,x,y);const auto source=f[d][4*(32*y+x)+3];
        require(px[3]==source,"link alpha changed");
        if(!source)continue;
        bool touched=false;
        for(const auto&face:p.faces)touched|=sourceTexel(face,d,x,y);
        require(touched,"opaque shoe or chain source texel unsampled");
        ++n;
    }
    require(n==114,"unexpected fixed source support");
    unsigned single=0,both=0;
    emit(Kind::Shoes,p,CharacterModel::bit(Part::FootL),[&](const Face&face){
        require(face.part==Part::FootL,"left mask included right shell");++single;
    });
    emit(Kind::Shoes,p,CharacterModel::bit(Part::FootR)|CharacterModel::bit(Part::FootL),
         [&](const Face&){++both;});
    require(single==28&&both==62,"link visible with only one foot");
    // Underlying neutral skin at maximum opacity is the strongest depth
    // blocker. The source-derived shell still leaves the real gap open.
    for(auto region:{Region::LeftLeg,Region::RightLeg}){
        const unsigned row_=bodyRow(region);
        for(unsigned y=0;y<32;++y)for(unsigned d=0;d<4;++d)for(unsigned x=0;x<32;++x)
            a.rgba[4*((size_t(row_)*32+y)*width+d*32+x)+3]=255;
    }
    const auto mask=CharacterModel::bit(Part::FootL)|CharacterModel::bit(Part::FootR)|
                    CharacterModel::bit(Part::ShinL)|CharacterModel::bit(Part::ShinR);
    CharacterModel::emitBody(mask,[&](const Face&face){surfaces.push_back({face,
        bodyRow(CharacterBackpack::region(face.part))});});
    const auto feet=CharacterClothing::detail::linkedFootSupport(p);
    const auto support=CharacterClothing::detail::linkedFitReference(feet);
    const auto low=CharacterClothing::detail::linkedBridgeRing(support,32),
               high=CharacterClothing::detail::linkedBridgeRing(support,31);
    // Four outward, source-supported bridge walls, checked against
    // nearest opaque triangles rather than a UV-only reachability metric.
    for(unsigned i=0;i<4;++i){
        const auto&face=p.faces[p.faces.size()-linkedBridgeFaceCount+i];
        const unsigned d=atlasColumn(face.side);
        const float z=(low.z+high.z)*.5f;
        const float x=(low.x0+low.x1+high.x0+high.x1)*.25f;
        // At E/W, probe just inside the extra rear cell past both feet.
        const float y=(low.y0+high.y0)*.5f+.2f;
        const Point ray{x,y,z};
        const std::vector<CharacterBackpack::Surface> wall={{face,shoesRow()}};
        const auto want=CharacterBackpack::fitSurface(a,wall,int(d),ray);
        const auto actual=CharacterBackpack::fitSurface(a,surfaces,int(d),ray);
        require(want.present&&actual.present&&std::abs(want.coordinate-actual.coordinate)<.0001f,
                "real bridge wall hidden behind unrelated foot/body surface");
    }
    for(unsigned d:{0u,1u})for(float z:{.60f,1.20f,2.00f}){
        const auto hit=CharacterBackpack::fitSurface(a,surfaces,int(d),{0,0,z});
        require(!hit.present,"opaque footwear closed native upper gap");
    }
    // Every visible fixed-chain pixel (not only the four bridge texels)
    // needs an actual unoccluded opaque ray on its authored cardinal.
    // Search interior barycentric samples of source-mapped triangles;
    // merely lying in a face UV bounding box would not prove this.
    const std::array<std::vector<std::pair<unsigned,unsigned>>,4> ink={{
        {{13,29},{17,29},{14,30},{16,30},{15,31}},
        {{13,30},{14,30},{16,30},{17,30},{15,31}},
        {{13,30},{14,30},{12,31}},
        {{17,30},{18,30},{19,31}}
    }};
    constexpr unsigned triangles[][3]={{0,1,2},{0,2,3}};
    for(unsigned d=0;d<4;++d)for(auto xy:ink[d]){
        bool visible=false;
        for(const auto&face:p.faces){
            if(visible||atlasColumn(face.side)!=d||face.side==Side::Top||face.side==Side::Bottom)continue;
            for(const auto&tri:triangles)for(unsigned i=1;i<32&&!visible;++i)
                for(unsigned j=1;j+i<32&&!visible;++j){
                    const float b=float(i)/32.f,c=float(j)/32.f,w=1.f-b-c;
                    const auto&A=face.p[tri[0]],&B=face.p[tri[1]],&C=face.p[tri[2]];
                    const auto&ua=face.uv[tri[0]],&ub=face.uv[tri[1]],&uc=face.uv[tri[2]];
                    const float u=w*ua.u+b*ub.u+c*uc.u,v=w*ua.v+b*ub.v+c*uc.v;
                    if(unsigned(u*32)!=xy.first||unsigned(v*32)!=xy.second)continue;
                    Point ray{w*A.x+b*B.x+c*C.x,w*A.y+b*B.y+c*C.y,w*A.z+b*B.z+c*C.z};
                    const auto depth=CharacterBackpack::fitSurface(a,surfaces,int(d),ray);
                    visible=depth.present&&std::abs(depth.coordinate-(d<2?ray.y:ray.x))<.0002f;
                }
        }
        require(visible,"authored fixed chain ink occluded on cardinal");
    }
}

void negatives(const Frames&f){
    auto a=atlasOf(f);
    auto reject=[&](const Atlas&v){return !profile(Kind::Shoes,v,Cut::LinkedFootwear).supported;};
    auto bad=a;pixel(bad,0,15,31)[3]=0;require(reject(bad),"missing link admitted");
    bad=a;pixel(bad,0,15,30)[3]=255;require(reject(bad),"unexpected upper bridge admitted");
    bad=a;pixel(bad,0,15,30)[3]=1;require(reject(bad),"tiny unproved alpha accepted");
    bad=a;pixel(bad,1,15,31)[0]^=1;require(reject(bad),"unproved shared cap swatch");
    bad=a;bad.approximateRoles[1]=CharacterLayers::bit(Role::Shoes);require(reject(bad),"borrowed shape admitted");
    bad=a;bad.approximateColorRoles[1]=CharacterLayers::bit(Role::Shoes);require(reject(bad),"borrowed link pigment admitted");
    bad=a;bad.approximateOpacityRoles[1]=CharacterLayers::bit(Role::Shoes);require(reject(bad),"approximate chain opacity admitted");

    std::array<Frames,6> body{};
    std::vector<Input> layers;
    for(unsigned r=0;r<body.size();++r){
        layers.push_back({{Role::Body,Region(r+1),1}});
        for(auto&v:body[r]){auto*px=v.data()+4*(32*(9+r)+15);px[0]=60;px[1]=70;px[2]=90;px[3]=255;}
    }
    layers.push_back({{Role::Shoes,Region::None,1}});
    layers.back().presetCut=Cut::LinkedFootwear;
    auto resolve=[&](size_t i,unsigned d,const unsigned char*&p){
        p=i<body.size()?body[i][d].data():f[d].data();return true;
    };
    Atlas composed;
    require(buildAtlas(layers,resolve,composed)&&composed.presetCuts[unsigned(Role::Shoes)]==Cut::LinkedFootwear,
            "complete exact linked actor refused");
    layers[6].unresolvedAlternateSides=2;
    require(!buildAtlas(layers,resolve,composed),"unresolved linked alternate admitted");
    layers[6].unresolvedAlternateSides=0;
    layers.push_back(layers.back());layers.back().presetCut=Cut::Boots;
    require(!buildAtlas(layers,resolve,composed),"linked + competing shoes degraded silently");
}
} // namespace

int main(int argc,char**argv){
    try {
        const auto example=synthetic();
        Profile ref;PresetMeshCache cache;
        verify(example,ref,cache,true);negatives(example);
        unsigned n=1;
        unsigned ordinaryCount=0;
        if(argc==3){
            std::ifstream in(argv[1],std::ios::binary);
            require(bool(in),"missing pinned source fixture");
            for(Frames f{};in.read(reinterpret_cast<char*>(f.data()),sizeof f);++n){
                verify(f,ref,cache,false);negatives(f);
            }
            require(in.eof()&&in.gcount()==0&&n>1,"incomplete exact source frames");
            std::ifstream unlinked(argv[2],std::ios::binary);
            require(bool(unlinked),"missing ordinary source fixture");
            for(Frames f{};unlinked.read(reinterpret_cast<char*>(f.data()),sizeof f);++ordinaryCount){
                const auto a=atlasOf(f);
                const auto plain=profile(Kind::Shoes,a,Cut::Boots);
                require(plain.supported&&plain.cut==Cut::Boots&&plain.faces.size()==70,
                        "existing ordinary Boots geometry changed");
                require(!profile(Kind::Shoes,a,Cut::LinkedFootwear).supported,
                        "ordinary sneaker gained a bridge without source evidence");
            }
            require(unlinked.eof()&&unlinked.gcount()==0&&ordinaryCount>0,"invalid ordinary control file");
        }else require(argc==1,"usage: linked-test [linked-fixture ordinary-fixture]");
        std::printf("PASS: %u linked turnarounds, 114/114 opaque texels each, 56 shoe faces + 6 bridge, 4 bridge depth rays, all 16 fixed chain pixels nearest-visible and gap tests each; %u ordinary controls retain Boots cut and count. CPU only.\n",n,ordinaryCount);
    }catch(const std::exception&e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
