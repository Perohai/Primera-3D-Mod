// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_clothing.h"
#include <cmath>
#include <stdexcept>

// Portable tests use composed native-sized alpha rows; they test the same
// cache-time profile and draw-time face paths as the live renderer.
inline void checkCharacterClothingProfile() {
    using namespace CharacterModel;
    using namespace CharacterLayers;
    using namespace CharacterClothing;
    auto require=[](bool b,const char *why){if(!b)throw std::runtime_error(why);};
    auto make=[](Role role) {
        Atlas a;a.rgba.resize(size_t(width)*height*4);
        a.roles=bit(role);
        return a;
    };
    auto set=[](Atlas &a,Role role,unsigned side,unsigned y,unsigned x,unsigned alpha=255) {
        auto p=a.rgba.data()+((size_t(row(role))*32+y)*width+side*32+x)*4;
        p[0]=55;p[1]=71;p[2]=87;p[3]=static_cast<unsigned char>(alpha);
    };
    auto validFace=[&](const Face& f) {
        for(unsigned i=0;i<4;++i){
            const auto p=f.p[i];const auto uv=f.uv[i];
            require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z),"clothing profile position invalid");
            require(uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,"clothing profile UV out of bounds");
        }
        auto area=[&](unsigned a,unsigned b,unsigned c){
            Point x{f.p[b].x-f.p[a].x,f.p[b].y-f.p[a].y,f.p[b].z-f.p[a].z};
            Point y{f.p[c].x-f.p[a].x,f.p[c].y-f.p[a].y,f.p[c].z-f.p[a].z};
            Point z{x.y*y.z-x.z*y.y,x.z*y.x-x.x*y.z,x.x*y.y-x.y*y.x};
            return z.x*z.x+z.y*z.y+z.z*z.z;
        };
        require(area(0,1,2)>1e-9f&&area(0,2,3)>1e-9f,"degenerate clothing profile face");
    };
    auto a=make(Role::Headwear);
    // Exactly one tiny fin from every native direction; unlike the legacy
    // rectangular UV crown, this must not stretch a single texel into a cap.
    set(a,Role::Headwear,0,1,11);set(a,Role::Headwear,1,1,19);
    set(a,Role::Headwear,2,1,13);set(a,Role::Headwear,3,1,17);
    for(unsigned side=0;side<4;++side)for(unsigned y=2;y<11;++y)
        for(unsigned x=11;x<21;++x)set(a,Role::Headwear,side,y,x);
    const auto h=profile(Kind::Headwear,a);
    require(h.valid&&h.supported&&h.sides==15&&h.top==1&&h.bottom==11,"headwear contour failed");
    unsigned finFaces=0,full=0;
    emit(Kind::Headwear,h,allParts,[&](const Face& f) {
        ++full;validFace(f);
        float lo=100.f,hi=-100.f;
        bool fin=true;
        for(const auto&p:f.p){lo=std::min(lo,p.x);hi=std::max(hi,p.x);fin&=p.z>=31.27f;}
        if(fin){++finFaces;require(hi-lo<=.9f,"single helmet fin was stretched");}
    });
    require(finFaces==5&&full==h.faces.size()&&full<150,"crown fin/cache geometry invalid");
    unsigned visible=0;
    emit(Kind::Headwear,h,lowerBody,[&](const Face&){++visible;});
    require(visible==0,"headwear emitted into local eyes");
    set(a,Role::Headwear,0,30,15);
    require(!profile(Kind::Headwear,a).supported,"detached long costume must stay native");

    // Exact rear controls need actual N/E/W support: a few ambiguous front
    // clasp pixels are insufficient to synthesize a visible backpack.
    a=make(Role::Control);set(a,Role::Control,0,10,12);set(a,Role::Control,0,10,18);
    require(!profile(Kind::Control,a).supported,"front clasps invented rear control");
    for(unsigned y=10;y<22;++y){
        for(unsigned x=11;x<20;++x)set(a,Role::Control,1,y,x);
        for(unsigned x=7;x<13;++x)set(a,Role::Control,2,y,x);
        for(unsigned x=19;x<25;++x)set(a,Role::Control,3,y,x);
    }
    const auto c=profile(Kind::Control,a);
    require(c.valid&&c.supported&&c.faces.size()>20&&c.faces.size()<80,"backpack contour missing");
    bool attached=false,back=false;
    emit(Kind::Control,c,allParts,[&](const Face& f){
        validFace(f);require(f.part==Part::Torso,"control placed on wrong anatomy");
        for(auto p:f.p){require(p.z<24.f&&p.z>10.f,"control protruded beyond torso");back|=p.y<-3.f;attached|=p.y>=-2.8f&&p.y<0.f;}
    });
    require(back&&attached,"rear control not attached");
    emit(Kind::Control,c,lowerBody,[&](const Face&){++visible;});
    require(visible==0,"control emitted into local lower mask");

    // Fit only when every observed native skin pixel of that region row
    // is covered by exact opaque material; keep partial and guessed views.
    a=make(Role::Outer);
    const auto arm=unsigned(Region::LeftArm)-1;
    for(unsigned x=20;x<=22;++x)set(a,Role::Outer,0,12,x);
    a.bodySupport[arm][0][12]=(uint32_t(7)<<20);
    auto q=profile(Kind::Outer,a);
    CharacterClothing::detail::Range fit{};
    require(CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit)&&
        fit.lo==20.5f&&fit.hi==22.5f,"fully covered sleeve row not fitted");
    require(!q.faces.empty(),"ordinary cached clothing missing");
    for(auto &f:q.faces)validFace(f);
    a.bodySupport[arm][0][12]|=(uint32_t(1)<<23);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"visible bare skin stretched");
    a.bodySupport[arm][0][12]=(uint32_t(7)<<20);
    a.approximateRoles[0]=bit(Role::Outer);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"guessed directional UV fitted");
    a.approximateRoles[0]=0;
    set(a,Role::Outer,0,12,22,254);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"fractional alpha counted as full opacity");
}
