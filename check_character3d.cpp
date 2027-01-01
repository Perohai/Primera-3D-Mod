// SPDX-License-Identifier: AGPL-3.0-only
// Portable production-geometry check. No D3D, game installation or process is used.
#include "character_clothing.h"
#include "character_hair.h"
#include "character_model.h"
#include "character_layers.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using namespace CharacterModel;
using Kind = CharacterClothing::Kind;
using Faces = std::vector<Face>;

[[noreturn]] void fail(const char* message) { throw std::runtime_error(message); }
void require(bool condition, const char* message) { if (!condition) fail(message); }

Faces body(Mask mask) {
    Faces rows;
    emitBody(mask, [&](const Face& f) { rows.push_back(f); });
    return rows;
}
Faces garment(Kind kind, Mask mask) {
    Faces rows;
    CharacterClothing::emit(kind, mask, [&](const Face& f) { rows.push_back(f); });
    return rows;
}
struct Bounds {
    std::array<float,3> lo{1000,1000,1000}, hi{-1000,-1000,-1000};
    void add(float x, float y, float z) {
        const float c[3] = {x,y,z};
        for (int i=0;i<3;++i) { lo[i]=std::min(c[i],lo[i]); hi[i]=std::max(c[i],hi[i]); }
    }
};
float areaSquared(const Face& f, int a, int b, int c) {
    const auto &v=f.p[a], &w=f.p[b], &u=f.p[c];
    float x=w.x-v.x, y=w.y-v.y, z=w.z-v.z, i=u.x-v.x, j=u.y-v.y, k=u.z-v.z;
    float nx=y*k-z*j, ny=z*i-x*k, nz=x*j-y*i;
    return nx*nx+ny*ny+nz*nz;
}
Bounds checkFaces(const Faces& faces, Mask allowed, bool mustDraw) {
    require(!mustDraw || !faces.empty(), "expected visible geometry");
    Bounds b;
    for(const auto& f:faces) {
        require((allowed & bit(f.part))!=0, "mask leaked a hidden body part");
        require(std::isfinite(f.shade) && f.shade>0 && f.shade<=1.001f,"invalid shading");
        for(int j=0;j<4;++j) {
            const auto &p=f.p[j]; const auto &uv=f.uv[j];
            require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z), "non-finite point");
            require(std::isfinite(uv.u)&&std::isfinite(uv.v)&&uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,
                    "UV escaped its source sprite");
            b.add(p.x,p.y,p.z);
        }
        require(areaSquared(f,0,1,2)>1e-9f && areaSquared(f,0,2,3)>1e-9f, "zero-area triangle");
    }
    return b;
}
Mask parts(const Faces& faces) { Mask m{}; for(const auto& f:faces) m |= bit(f.part); return m; }

void run() {
    require(body(Mask{}).empty(), "empty mask emitted body");
    const auto full=body(allParts), local=body(lowerBody);
    const auto bounds=checkFaces(full,allParts,true);
    require(parts(full)==allParts, "one or more parts missing");
    const auto lbs=checkFaces(local,lowerBody,true);
    require(parts(local)==lowerBody && lbs.hi[2]<bounds.hi[2]-4, "local mask contains upper body");
    require(!(lowerBody & (bit(Part::Head)|bit(Part::Neck)|bit(Part::Torso))), "self blocks camera");
    require(bounds.lo[2]>=-.1f && bounds.hi[2]>22 && bounds.hi[2]<=34, "bad floor or body height");
    require(bounds.lo[0]<-3 && bounds.hi[0]>3 && bounds.lo[1]<-1 && bounds.hi[1]>1, "flat billboard geometry");
    for(unsigned p=0;p<unsigned(Part::Count);++p) {
        const Mask single=bit(static_cast<Part>(p)); const auto one=body(single);
        const auto bb=checkFaces(one,single,true);
        for(int k=0;k<3;++k) require(bb.hi[k]>bb.lo[k]+.1f,"flat individual body part");
    }
    const auto head=body(bit(Part::Head));
    Faces rectangular;
    emitPart(Part::Head,0,[&](const Face& f) {
        for(unsigned j=0;j<4;++j) {
            auto uv=projectRectUV(f.part,f.p[j],f.side);
            require(f.uv[j].u==uv.u && f.uv[j].v==uv.v,"rectangular UV no longer matches hat reference");
        }
        rectangular.push_back(f);
    },UVProjection::Rectangular);
    require(rectangular.size()==head.size(),"UV profile changed head topology");
    bool remapped=false;
    for(size_t i=0;i<head.size();++i)for(unsigned j=0;j<4;++j)
        remapped|=head[i].uv[j].u!=rectangular[i].uv[j].u || head[i].uv[j].v!=rectangular[i].uv[j].v;
    require(remapped,"face UV profile did not change");
    Faces hair;
    CharacterHair::Profile absent{};
    CharacterHair::emit(absent,allParts,[&](const Face& f){hair.push_back(f);});
    require(hair.empty(),"absent hair emitted");
    CharacterHair::Profile longHair{15,0,22,5,27,{5,5,5,5},{27,27,27,27},{0,0,0,0},{22,22,22,22}};
    CharacterHair::emit(longHair,lowerBody,[&](const Face& f){hair.push_back(f);});
    require(hair.empty(),"hair visible in own lower-only model");
    CharacterHair::emit(longHair,allParts,[&](const Face& f){hair.push_back(f);});
    auto hairBounds=checkFaces(hair,bit(Part::Head),true);
    require(hairBounds.hi[2]>bounds.hi[2] && hairBounds.lo[2]<20,"tall/long hair lost native silhouette");
    require(garment(Kind::Unknown,allParts).empty(),"unknown garment should use caller fallback");
    for(Kind k:{Kind::Uniform,Kind::Outer,Kind::Headwear,Kind::Shoes,Kind::Gloves}) {
        require(garment(k,Mask{}).empty(), "garment ignores empty mask");
        auto cloth=garment(k,allParts);
        checkFaces(cloth,allParts,true);
        auto own=garment(k,lowerBody);
        checkFaces(own,lowerBody,false);
        require(parts(own)==(parts(cloth)&lowerBody), "local garment mask differs from remote model");
        const auto active=parts(cloth);
        switch(k) {
        case Kind::Headwear:
            require(active==bit(Part::Head), "headwear leaked beyond head"); break;
        case Kind::Shoes: {
            auto feet=bit(Part::FootL)|bit(Part::FootR), shins=bit(Part::ShinL)|bit(Part::ShinR);
            require((active&feet)==feet && !(active&~(feet|shins)),"shoe coverage"); break; }
        case Kind::Gloves: {
            auto hands=bit(Part::HandL)|bit(Part::HandR), fore=bit(Part::ForearmL)|bit(Part::ForearmR);
            require((active&hands)==hands && !(active&~(hands|fore)),"glove coverage"); break; }
        case Kind::Uniform: case Kind::Outer:
            require((active&bit(Part::Torso)) && !(active & (bit(Part::FootL)|bit(Part::FootR))),
                    "uniform/outer should cover torso, not feet"); break;
        default: break;
        }
    }
    const auto skin=checkFaces(body(bit(Part::Torso)),bit(Part::Torso),true);
    const auto shirt=checkFaces(garment(Kind::Uniform,bit(Part::Torso)),bit(Part::Torso),true);
    const auto coat=checkFaces(garment(Kind::Outer,bit(Part::Torso)),bit(Part::Torso),true);
    require(shirt.hi[1]>skin.hi[1]+.01f && coat.hi[1]>shirt.hi[1]+.01f,
            "shirt and outer garment are coincident");
}

void dump(const char* layer,const Faces& fs) {
    for (const auto& f:fs) {
        std::printf("%s %u %u %.8g",layer,unsigned(f.part),unsigned(f.side),double(f.shade));
        for (unsigned i=0;i<4;++i)
            std::printf(" %.8g %.8g %.8g %.8g %.8g",double(f.p[i].x),double(f.p[i].y),double(f.p[i].z),
                        double(f.uv[i].u),double(f.uv[i].v));
        std::putchar('\n');
    }
}
}
#include "check_character_atlas.h"
#include "check_character_hair.h"
int main(int argc, char** argv) {
    try {
        run();
        checkActorAtlas();
        checkCharacterHair();
        if (argc==2 && std::strcmp(argv[1],"--dump")==0) {
            dump("body",body(allParts)); dump("uniform",garment(Kind::Uniform,allParts));
            dump("outer",garment(Kind::Outer,allParts)); dump("shoes",garment(Kind::Shoes,allParts));
            dump("gloves",garment(Kind::Gloves,allParts)); dump("headwear",garment(Kind::Headwear,allParts));
        } else if (argc==1) {
            std::puts("3D humanoid: body, separate garments, atlas colours and cutouts, nondegenerate faces, UV bounds and self masks OK");
        } else {
            std::fputs("Usage: check_character3d [--dump]\n",stderr); return 2;
        }
    } catch(const std::exception& ex) { std::fprintf(stderr,"character check failed: %s\n",ex.what()); return 1; }
    return 0;
}
