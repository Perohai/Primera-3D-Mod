// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "local_character_pose.h"
#include "character_clothing.h"
#include <cmath>
#include <stdexcept>

inline void checkLocalCharacterPose() {
    using namespace CharacterModel;
    auto require=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);};
    using P=Part;
    require(LocalCharacterPose::parts(allParts)==LocalCharacterPose::visible,"local body leaked upper rig");
    require(LocalCharacterPose::parts(0)==0,"local pose invented unseen body");
    require(LocalCharacterPose::parts(bit(P::Head)|bit(P::Torso)|bit(P::UpperArmL))==0,
            "local pose drew proximal body regions");
    require(LocalCharacterPose::parts(bit(P::FootL))==bit(P::FootL),
            "local pose erased an observed limb");
    const auto check=[&](const Face &original){
        const Face posed=LocalCharacterPose::face(original);
        require(posed.part==original.part&&posed.side==original.side&&posed.shade==original.shade,
                "local pose changed geometry identity/material");
        for(unsigned i=0;i<4;++i){
            const auto &src=original.p[i],&dst=posed.p[i];
            const bool local=LocalCharacterPose::visible&bit(original.part);
            const float dy=local?7.5f-src.z-((LocalCharacterPose::arms&bit(original.part))?.5f:0.f):0.f;
            require(src.x==dst.x&&src.z==dst.z&&std::abs(dst.y-src.y-dy)<1e-5f,
                    "local pose changed x/height or affine translation");
            require(posed.uv[i].u==original.uv[i].u&&posed.uv[i].v==original.uv[i].v,
                    "local pose changed original native texture or picking UV");
            if(local)
                require(dst.x*dst.x+dst.y*dst.y<16.f*16.f,"local vertex crosses centered tile during yaw");
        }
        // For the affine shear Y'=Y-Z+C, plane normals transform by
        // inverse-transpose: (nx,ny,nz+ny). The same winding is kept
        // for correct native renderer culling; no face is cut or flipped.
        auto normal=[](const Face &f,unsigned b,unsigned c){
            const auto &p=f.p[0],&q=f.p[b],&r=f.p[c];
            const float ax=q.x-p.x,ay=q.y-p.y,az=q.z-p.z;
            const float bx=r.x-p.x,by=r.y-p.y,bz=r.z-p.z;
            return Point{ay*bz-az*by,az*bx-ax*bz,ax*by-ay*bx};
        };
        for(unsigned i=1;i<=2;++i){
            const auto a=normal(original,i,i+1),b=normal(posed,i,i+1);
            const bool local=LocalCharacterPose::visible&bit(original.part);
            const float z=local?a.z+a.y:a.z;
            require(std::abs(a.x-b.x)<.0001f&&std::abs(a.y-b.y)<.0001f&&std::abs(z-b.z)<.0001f,
                    "local pose changed face winding/planarity");
            require(b.x*b.x+b.y*b.y+b.z*b.z>1e-9f,"local pose collapsed a face");
        }
    };
    // Default rigid body and real garment-shell standard cuts. Actual
    // profile-specific source artwork is covered by the D3D fixture.
    emitBody(allParts,check);
    for(auto kind:{CharacterClothing::Kind::Uniform,CharacterClothing::Kind::Outer,
                   CharacterClothing::Kind::Shoes,CharacterClothing::Kind::Gloves})
        CharacterClothing::emit(kind,allParts,check);
    // Shared joint and sole remain connected without deleting caps.
    constexpr Point joint{2.f,0.f,7.f}, sole{2.f,3.f,0.f};
    const auto t=LocalCharacterPose::point(P::ThighL,joint),s=LocalCharacterPose::point(P::ShinL,joint);
    require(t.x==s.x&&t.y==s.y&&t.z==s.z,"local leg joint separated");
    const auto a=LocalCharacterPose::point(P::ForearmL,joint),b=LocalCharacterPose::point(P::HandL,joint);
    require(a.x==b.x&&a.y==b.y&&a.z==b.z,"local wrist joint separated");
    require(LocalCharacterPose::point(P::FootL,sole).z==0.f,"local sole penetrated floor");

}
