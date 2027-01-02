// SPDX-License-Identifier: AGPL-3.0-only
// The fixture contains only four exact pinned raw worn source frames.
// Independent source-space ray projection; no game or GPU.
#include "character_clothing.h"
#include <fstream>
#include <iostream>
#include <cmath>
#include <limits>
#include <stdexcept>

using namespace CharacterLayers;
using namespace CharacterModel;
using namespace CharacterClothing;
using Frames=std::array<std::array<unsigned char,4096>,4>;
void require(bool ok,const char*why){if(!ok)throw std::runtime_error(why);}
constexpr unsigned regular=CharacterLayers::bit(Region::Head)|CharacterLayers::bit(Region::Chest)|
    CharacterLayers::bit(Region::LeftArm)|CharacterLayers::bit(Region::RightArm)|
    CharacterLayers::bit(Region::LeftLeg)|CharacterLayers::bit(Region::RightLeg);
static unsigned char* texel(Atlas&a,Role role,unsigned d,unsigned x,unsigned y){
    return a.rgba.data()+4*((size_t(row(role))*32+y)*width+32*d+x);
}
static bool hitTriangle(const Face&f,unsigned side,float u,float z,unsigned a,unsigned b,unsigned c,float&depth){
    auto x=[&](unsigned k){return side<2?f.p[k].x:f.p[k].y;};
    auto outward=[&](unsigned k){const float v=side<2?f.p[k].y:f.p[k].x;return side==0||side==3?v:-v;};
    float x1=x(a),x2=x(b),x3=x(c),z1=f.p[a].z,z2=f.p[b].z,z3=f.p[c].z;
    const float det=(z2-z3)*(x1-x3)+(x3-x2)*(z1-z3);
    if(std::abs(det)<1e-6f)return false;
    const float wa=((z2-z3)*(u-x3)+(x3-x2)*(z-z3))/det;
    const float wb=((z3-z1)*(u-x3)+(x1-x3)*(z-z3))/det,wc=1-wa-wb;
    if(std::min({wa,wb,wc})<-.00001f)return false;
    depth=wa*outward(a)+wb*outward(b)+wc*outward(c);
    return true;
}
static bool ray(const Face&f,unsigned side,float u,float z,float&depth){
    float a=0,b=0;const bool l=hitTriangle(f,side,u,z,0,1,2,a),r=hitTriangle(f,side,u,z,0,2,3,b);
    if(l||r)depth=l&&r?std::max(a,b):l?a:b;
    return l||r;
}
static Point normal(const Face&f){
    Point a{f.p[1].x-f.p[0].x,f.p[1].y-f.p[0].y,f.p[1].z-f.p[0].z};
    Point b{f.p[2].x-f.p[0].x,f.p[2].y-f.p[0].y,f.p[2].z-f.p[0].z};
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static Atlas composite(const Frames&hat){
    // Real pinned hat with separate proven synthetic body region inputs.
    // Test exact source order and alpha where the hat touches hair and eyes.
    std::array<Frames,6> body{};
    Frames hair{},eyes{};
    std::vector<Input> layers;
    auto set=[](Frames&fs,unsigned d,unsigned x,unsigned y,uint8_t r,uint8_t g,uint8_t b){
        auto*p=fs[d].data()+4*(32*y+x);p[0]=r;p[1]=g;p[2]=b;p[3]=255;
    };
    for(unsigned r=1;r<=6;++r){
        layers.push_back({{Role::Body,Region(r),15}});
        for(unsigned d=0;d<4;++d){
            if(r==unsigned(Region::Head)){
                for(unsigned y=3;y<=10;++y)for(unsigned x=11;x<22;++x)set(body[r-1],d,x,y,170,120,90);
            } else {
                // Nonoverlapping region seeds ensure regular anatomy.
                set(body[r-1],d,8+r,13+r,170,120,90);
            }
        }
    }
    for(unsigned d=0;d<4;++d){
        for(unsigned y:{3u,4u})for(unsigned x=11;x<22;++x)set(hair,d,x,y,50,30,20);
        for(auto iris:{NativeIris::Left,NativeIris::Right}){
            const int x=irisX(iris,d);if(x>=0)set(eyes,d,unsigned(x),6,30,130,200);
        }
    }
    Input eye{{Role::Eyes,Region::None,15}};eye.eyePatch=true;
    layers.push_back(eye);
    layers.push_back({{Role::Hair,Region::None,15}});
    layers.push_back({{Role::Headwear,Region::None,15}});
    auto resolve=[&](size_t n,unsigned d,const unsigned char*&px){
        px=n<6?body[n][d].data():n==6?eyes[d].data():n==7?hair[d].data():hat[d].data();
        return true;
    };
    Atlas a;require(buildAtlas(layers,resolve,a),"source-order hat/hair/eye atlas failed");
    require((a.regions&regular)==regular,"regular body missing");
    unsigned visibleHair=0,clippedHair=0,openCentres=0,eyeEdges=0;
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        const auto*expected=hat[d].data()+4*(32*y+x);
        const auto*actual=texel(a,Role::Headwear,d,x,y);
        require(std::equal(expected,expected+4,actual),"source raw hat material changed in atlas");
        const auto*oldHair=hair[d].data()+4*(32*y+x);
        if(oldHair[3]){
            const auto*after=texel(a,Role::Hair,d,x,y);
            require(after[3]==(expected[3]?0:255),"incorrect source hair occlusion");
            if(expected[3])++clippedHair;else ++visibleHair;
        }
        for(auto iris:{NativeIris::Left,NativeIris::Right}){
            const auto bit=eyeZoneBit(iris,d,x,y);
            if(!bit)continue;
            require(bool(a.eyeClip[d][unsigned(iris)-1]&bit)==bool(expected[3]),
                    "hat source eye zone clipping disagrees");
            if(expected[3])++eyeEdges;
            if(bit==eyeCenterBit){
                // The specific pinned fancy hat's face openings expose
                // every canonical actual iris centre; do not obscure it
                // with a broad opaque brim.
                const auto*eye=a.rgba.data()+4*((size_t(eyeRow)*32+6)*width+32*d+x);
                require(!expected[3]&&eye[3]==255,"fancy hat blocked known open native iris");
                ++openCentres;
            }
        }
    }
    require(visibleHair&&clippedHair&&openCentres==4&&eyeEdges,"hair/eye controls did not exercise alpha");
    std::cout<<"hair visible/clipped "<<visibleHair<<"/"<<clippedHair<<" open eye centres "<<openCentres
             <<" opaque eye-zone edges "<<eyeEdges<<"\n";
    return a;
}
int main(int argc,char**argv){
    try{
        require(argc==2,"pinned raw fixture required");
        std::ifstream input(argv[1],std::ios::binary);
        Frames hat;
        require(bool(input.read(reinterpret_cast<char*>(hat.data()),sizeof hat))&&
                input.peek()==std::char_traits<char>::eof(),"invalid fixture");
        auto a=composite(hat);const auto original=a;
        require(CharacterWideHeadwear::proof(a),"missing exact pinned proof");
        auto p=profile(Kind::Headwear,a);
        require(p.valid&&p.supported&&p.wideHeadwear&&p.top==0&&p.bottom==12&&p.sides==15,
                "bounded wide profile was not selected");
        require(p.faces.size()==491&&a.rgba==original.rgba&&a.eyeClip==original.eyeClip&&
                a.eyeCover==original.eyeCover&&a.bodySupport==original.bodySupport&&a.faceCover==original.faceCover,
                "geometry mutated exact native/face/skin evidence");
        std::array<std::array<unsigned,1024>,4> use{};
        unsigned caps=0;
        for(const auto&f:p.faces){
            require(f.part==Part::Head,"non-head geometry or pick part");
            auto n=normal(f);
            for(auto&v:f.p)require(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&
                std::abs(v.x)<12.f&&std::abs(v.y)<12.f&&v.z>21.f&&v.z<34.f,"invalid extended brim geometry");
            unsigned d=atlasColumn(f.side),x=unsigned(f.uv[0].u*32),y=unsigned(f.uv[0].v*32);
            require(x<32&&y<32&&hat[d][4*(32*y+x)+3]==255,"sampled transparent or invented material");
            for(const auto&t:f.uv)require(t.u==f.uv[0].u&&t.v==f.uv[0].v,"texel assigned to multiple pigments");
            if(f.side==Side::Top){
                ++caps;require(n.z>.01f&&y==0&&x==Catalog::wideHeadwearCapX,"invalid bounded top closure");
                for(const auto&v:f.p)require(std::abs(v.x)<=1.336f&&std::abs(v.y)<=1.306f,
                    "top closure escaped common native projection");
                continue;
            }
            require((d==0?n.y:d==1?-n.y:d==2?-n.x:n.x)>.01f,"inward/degenerate wall");
            ++use[d][32*y+x];
        }
        require(caps==1,"unexpected unsupported underside or duplicated closure");
        std::vector<Face> skull;
        emitBody(CharacterModel::bit(Part::Head),[&](const Face&f){skull.push_back(f);});
        unsigned hits=0,blanks=0,depthChecks=0;
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
            const bool opaque=hat[d][4*(32*y+x)+3]==255;
            require(use[d][32*y+x]==unsigned(opaque),"lost or duplicate source texel");
            const float u=d<2?CharacterWideHeadwear::sourceX(d,x+.5f):CharacterWideHeadwear::sourceY(d,x+.5f);
            const float z=.5f*(CharacterClothing::detail::hatHeight(float(y))+CharacterClothing::detail::hatHeight(float(y+1)));
            unsigned covered=0;float shellDepth=-1e9f;
            for(const auto&f:p.faces){
                if(f.side==Side::Top||atlasColumn(f.side)!=d)continue;
                float depth=0;if(ray(f,d,u,z,depth)){++covered;shellDepth=std::max(shellDepth,depth);}
            }
            require(covered==unsigned(opaque),"native cardinal projection failed source alpha");
            if(opaque){
                ++hits;float skinDepth=-1e9f;
                for(const auto&f:skull){float depth=0;if(ray(f,d,u,z,depth))skinDepth=std::max(skinDepth,depth);}
                if(skinDepth>-1e8f){require(shellDepth>skinDepth+.05f,"opaque wall buried in skull");++depthChecks;}
            }else ++blanks;
        }
        require(hits==490&&blanks==3606&&depthChecks>0,"incorrect projected source coverage");
        unsigned local=0;
        emit(Kind::Headwear,p,lowerBody,[&](const Face&){++local;});
        require(local==0,"headwear leaked to head-hidden/other-part render");
        auto changed=original;
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
            if(texel(changed,Role::Headwear,d,x,y)[3]){texel(changed,Role::Headwear,d,x,y)[1]^=1;goto done;}
        done:
        require(!profile(Kind::Headwear,changed).supported,"same alpha, wrong raw color authorized special profile");
        changed=original;changed.approximateColorRoles[0]|=CharacterLayers::bit(Role::Headwear);
        require(!profile(Kind::Headwear,changed).supported,"approximate color granted exact source profile");
        changed=original;changed.approximateOpacityRoles[2]|=CharacterLayers::bit(Role::Headwear);
        require(!profile(Kind::Headwear,changed).supported,"approximate alpha granted exact source profile");
        changed=original;changed.regions&=~CharacterLayers::bit(Region::LeftLeg);
        require(!profile(Kind::Headwear,changed).supported,"incomplete body granted special profile");
        changed=original;texel(changed,Role::Headwear,1,0,15)[3]=255;
        require(!profile(Kind::Headwear,changed).supported,"unreviewed opaque shape authorized");
        std::cout<<"Exact pinned wide profile: "<<hits<<" source walls, "<<blanks<<" transparent misses, "
                 <<depthChecks<<" skull depth checks, "<<caps<<" bounded cap, 5 negative controls\n";
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
