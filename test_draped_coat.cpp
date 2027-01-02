// SPDX-License-Identifier: AGPL-3.0-only
// Exact source and lower coat occlusion tests. CPU only; no game/D3D.
#include "character_backpack.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using namespace CharacterLayers;
using namespace CharacterClothing;
using namespace CharacterModel;
using CharacterPresets::Cut;
using CharacterBackpack::Frames;
using CharacterBackpack::Surface;
void require(bool q,const char*why){if(!q)throw std::runtime_error(why);}
unsigned outerRow(){return unsigned(row(Role::Outer));}
unsigned char* pixel(Atlas&a,unsigned d,unsigned x,unsigned y){
    return a.rgba.data()+4*((outerRow()*32+y)*width+d*32+x);
}
Atlas atlasOf(const Frames&f){
    Atlas a;a.roles=CharacterLayers::bit(Role::Outer);a.rgba.resize(size_t(width)*height*4);
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)
        std::copy_n(f[d].data()+128*y,128,pixel(a,d,0,y));
    return a;
}
Frames generated(unsigned shape){
    Frames f{};
    for(unsigned d=0;d<4;++d)for(unsigned y=9;y<28;++y)for(unsigned x=0;x<32;++x)
        if(drapedCoatRows[shape][d][y-9]&(uint32_t(1)<<x)){
            auto*p=f[d].data()+4*(32*y+x);p[0]=40+x;p[1]=70+y;p[2]=90+d;p[3]=255;
        }
    return f;
}
std::vector<Surface> conservativeCore(Atlas&a,const Profile&p){
    std::vector<Surface> surfaces;
    for(const auto&face:p.faces)surfaces.push_back({face,outerRow()});
    constexpr auto arms=CharacterModel::bit(Part::UpperArmL)|CharacterModel::bit(Part::UpperArmR)|
        CharacterModel::bit(Part::ForearmL)|CharacterModel::bit(Part::ForearmR)|
        CharacterModel::bit(Part::HandL)|CharacterModel::bit(Part::HandR);
    for(auto region:{Region::Head,Region::Chest,Region::LeftArm,Region::RightArm,Region::LeftLeg,Region::RightLeg})
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
            a.rgba[4*((bodyRow(region)*32+y)*width+d*32+x)+3]=255;
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
        a.rgba[4*((unsigned(row(Role::Uniform))*32+y)*width+d*32+x)+3]=255;
    // Test the lower hanging fabric against a fully opaque underlying
    // neutral torso/legs/uniform. Arm occlusion is physically valid and
    // tested separately by the diagnostic nearest-source comparison.
    emitBody(allParts&~arms,[&](const Face&face){surfaces.push_back({face,bodyRow(CharacterBackpack::region(face.part))});});
    CharacterClothing::emit(Kind::Uniform,allParts&~arms,[&](const Face&face){
        surfaces.push_back({face,unsigned(row(Role::Uniform))});
    });
    return surfaces;
}
bool nearest(const Atlas&a,const std::vector<Surface>&surfaces,const Profile&p,unsigned d,unsigned x,unsigned y){
    constexpr unsigned tris[][3]={{0,1,2},{0,2,3}};
    for(const auto&f:p.faces){
        if(atlasColumn(f.side)!=d||f.side==Side::Top||f.side==Side::Bottom||
                !CharacterClothing::detail::coatUVTexel(f,d,x,y))continue;
        bool constant=true;
        for(unsigned j=1;j<4;++j)constant &= f.uv[j].u==f.uv[0].u&&f.uv[j].v==f.uv[0].v;
        unsigned grid=constant?5:20;
        for(const auto&tri:tris)for(unsigned i=1;i<grid;++i)for(unsigned j=1;j+i<grid;++j){
            const float b=float(i)/grid,c=float(j)/grid,w=1-b-c;
            const auto&A=f.p[tri[0]],&B=f.p[tri[1]],&C=f.p[tri[2]];
            const auto&ua=f.uv[tri[0]],&ub=f.uv[tri[1]],&uc=f.uv[tri[2]];
            if(unsigned((w*ua.u+b*ub.u+c*uc.u)*32)!=x||unsigned((w*ua.v+b*ub.v+c*uc.v)*32)!=y)continue;
            const Point q{w*A.x+b*B.x+c*C.x,w*A.y+b*B.y+c*C.y,w*A.z+b*B.z+c*C.z};
            const auto h=CharacterBackpack::fitSurface(a,surfaces,int(d),q);
            if(h.present&&std::abs(h.coordinate-(d<2?q.y:q.x))<.0005f)return true;
        }
    }
    return false;
}

void verify(const Frames&f,unsigned index,PresetMeshCache&cache,std::array<Profile,2>&ref,bool init){
    auto a=atlasOf(f);const auto raw=a.rgba;
    auto p=profile(Kind::Outer,a,Cut::DrapedCoat,&cache);
    require(p.supported&&p.cut==Cut::DrapedCoat&&a.rgba==raw,"exact draped cut refused or atlas changed");
    require(p.faces.size()==(index?507u:434u),"unexpected source drape face count");
    if(init)ref[index]=p;
    else require(&ref[index].faces[0]==&p.faces[0],"same coat shape recolor rebuilt geometry");
    if(index&&ref[0].supported)require(&ref[0].faces[0]!=&p.faces[0],"open and closed shapes shared face buffer");
    unsigned count=0,hem=0,holes=0;
    for(const auto&face:p.faces){
        require(CharacterClothing::detail::coatArea(face),"degenerate source drape face");
        for(unsigned j=0;j<4;++j){
            const auto&q=face.p[j];const auto&uv=face.uv[j];
            require(std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)&&uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,
                    "source coat invalid point or UV");
        }
    }
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        if(p.opaque[d][y]&(uint32_t(1)<<x)){
            bool covered=false;
            for(const auto&face:p.faces)covered|=CharacterClothing::detail::coatUVTexel(face,d,x,y);
            require(covered,"opaque source pigment not sampled");
            ++count;
        }else if(y>=20){
            // Exact lower panel geometry emits no triangles for a source
            // hole, including the slit and lateral gaps.
            for(const auto&face:p.faces)require(!CharacterClothing::detail::coatUVTexel(face,d,x,y),
                                               "fabric generated across native lower hole");
            ++holes;
        }
    }
    require(count==(index?695u:619u)&&holes>700,"wrong native source footprint");
    const auto surfaces=conservativeCore(a,p);
    for(unsigned d=0;d<4;++d)for(unsigned y=20;y<28;++y)for(unsigned x=0;x<32;++x)
        if(p.opaque[d][y]&(uint32_t(1)<<x)){
            require(nearest(a,surfaces,p,d,x,y),"lower drape clipped through ordinary underlying rig");
            ++hem;
        }
    require(hem==(index?280u:238u),"wrong lower panel source");
    // Probe every hole INSIDE the visible source span on the main lateral
    // wall, compared with its exact authored near surface depth. A torso/
    // back wall behind an open slit is allowed; no opaque drape in front.
    unsigned physicalHoles=0;
    constexpr unsigned mainWall[]={4,0,6,2};
    for(unsigned d=0;d<4;++d)for(unsigned y=20;y<28;++y){
        const auto lo=CharacterClothing::detail::coatRing(p,y+1),
                   hi=CharacterClothing::detail::coatRing(p,y);
        unsigned k=mainWall[d],j=(k+1)%8;
        constexpr Side side[]={Side::Front,Side::Back,Side::Right,Side::Left};
        const auto span=CharacterClothing::detail::coatPanelSpan(p,d,y);
        const float ua=CharacterClothing::detail::coatNativeU(lo,lo.point(k),side[d],span);
        const float ub=CharacterClothing::detail::coatNativeU(lo,lo.point(j),side[d],span);
        if(std::abs(ub-ua)<1e-5f)continue;
        for(unsigned x=span.left;x<span.right;++x)if(!(p.opaque[d][y]&(uint32_t(1)<<x))){
            const float t=(x+.5f-ua)/(ub-ua);
            if(t<0.f||t>1.f)continue;
            const Point ray=CharacterClothing::detail::mix(
                CharacterClothing::detail::mix(lo.point(k),lo.point(j),t),
                CharacterClothing::detail::mix(hi.point(k),hi.point(j),t),.5f);
            const auto hit=CharacterBackpack::fitSurface(a,surfaces,int(d),ray);
            const float depth=d<2?ray.y:ray.x;
            if(hit.present&&!((d==0||d==3)?hit.coordinate<depth-.001f:hit.coordinate>depth+.001f)){
                std::fprintf(stderr,"hole profile=%u side=%u x=%u y=%u expected depth=%f got=%f\n",index,d,x,y,depth,hit.coordinate);
                require(false,"source cutout closed by near coat geometry");
            }
            ++physicalHoles;
        }
    }
    require(physicalHoles>0,"no physical hole proof");
    auto ordinary=profile(Kind::Outer,a,Cut::Labcoat);
    require(ordinary.supported&&ordinary.cut==Cut::Labcoat,"legacy Labcoat unavailable");
    Profile uniform;uniform.valid=uniform.supported=true;uniform.cut=Cut::Uniform;
    const auto n=p.faces.size();
    require(drapeOuterOverBalloon(p,uniform,a)&&p.faces.size()==n,"ordinary underlay unexpectedly changed drape");
    uniform.cut=Cut::Skirt;
    require(!drapeOuterOverBalloon(p,uniform,a),"unsupported expanded skirt silently intersected");
    uniform.cut=Cut::BalloonUniform;
    require(!drapeOuterOverBalloon(p,uniform,a),"unsupported balloon silently intersected");
    uniform.cut=Cut::Uniform;a.approximateColorRoles[1]=CharacterLayers::bit(Role::Uniform);
    require(!drapeOuterOverBalloon(p,uniform,a),"uncertain underlying material admitted");

    auto bad=atlasOf(f);pixel(bad,0,15,20)[3]=42;
    require(!profile(Kind::Outer,bad,Cut::DrapedCoat).supported,"fractional source alpha admitted");
    bad=atlasOf(f);pixel(bad,0,11,20)[3]=0;
    require(!profile(Kind::Outer,bad,Cut::DrapedCoat).supported,"missing coat texel admitted");
    bad=atlasOf(f);pixel(bad,0,2,20)[3]=1;
    require(!profile(Kind::Outer,bad,Cut::DrapedCoat).supported,"tiny source alpha invented");
    bad=atlasOf(f);bad.approximateOpacityRoles[1]=CharacterLayers::bit(Role::Outer);
    require(!profile(Kind::Outer,bad,Cut::DrapedCoat).supported,"bounded but inexact coat profile");

    // Actual distinct visible-side inputs may not pick the opposite
    // state of the coat or stitch a hidden toggle from another receipt.
    auto mixed=f;mixed[index?2:0]=generated(index?0:1)[index?2:0];
    require(!profile(Kind::Outer,atlasOf(mixed),Cut::DrapedCoat).supported,"mixed coat toggle views admitted");
    std::array<Frames,6> body{};
    std::vector<Input> layers;
    for(unsigned r=0;r<body.size();++r){
        layers.push_back({{Role::Body,Region(r+1),1}});
        for(auto&frame:body[r]){auto*px=frame.data()+4*(32*(9+r)+15);px[0]=60;px[1]=70;px[2]=90;px[3]=255;}
    }
    layers.push_back({{Role::Outer,Region::None,1}});
    layers.back().presetCut=Cut::DrapedCoat;
    auto resolve=[&](size_t i,unsigned d,const unsigned char*&out){
        out=i<body.size()?body[i][d].data():f[d].data();return true;
    };
    Atlas composed;
    require(buildAtlas(layers,resolve,composed)&&composed.presetCuts[unsigned(Role::Outer)]==Cut::DrapedCoat,
            "regular composed source coat refused");
    layers[6].unresolvedAlternateSides=2;
    require(!buildAtlas(layers,resolve,composed),"unresolved coat alternate accepted");
    layers[6].unresolvedAlternateSides=0;
    layers.push_back(layers.back());layers.back().presetCut=Cut::Labcoat;
    require(!buildAtlas(layers,resolve,composed),"conflicting outer cut silently degraded");
}
}
int main(int argc,char**argv){
    try{
        PresetMeshCache cache;std::array<Profile,2> ref{};
        verify(generated(0),0,cache,ref,true);verify(generated(1),1,cache,ref,true);
        unsigned count=2;
        if(argc==2){
            std::ifstream in(argv[1],std::ios::binary);require(bool(in),"missing pinned source");
            for(Frames f{};in.read(reinterpret_cast<char*>(f.data()),sizeof f);++count)
                verify(f,count%2,cache,ref,false);
            require(in.eof()&&in.gcount()==0&&count>2&&count%2==0,"incomplete source fixture");
        }else require(argc==1,"usage: coat-test [fixture]");
        std::printf("PASS: %u turnarounds; exact opaque UV 619/695, all lower core rays 238/280, physical holes and underlay negatives. CPU only.\n",count);
    }catch(const std::exception&e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
