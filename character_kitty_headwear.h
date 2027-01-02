// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_layers.h"
#include "character_model.h"
#include "character_wide_headwear.h"
#include <array>
#include <algorithm>
#include <vector>
#include <cmath>

namespace CharacterKittyHeadwear {
using namespace CharacterModel;
inline bool proof(const CharacterLayers::Atlas&a){
    using namespace CharacterLayers;
#ifdef PRIMERA_KITTY_HEADWEAR_PROOF
    constexpr unsigned regular=CharacterLayers::bit(Region::Head)|CharacterLayers::bit(Region::Chest)|
        CharacterLayers::bit(Region::LeftArm)|CharacterLayers::bit(Region::RightArm)|
        CharacterLayers::bit(Region::LeftLeg)|CharacterLayers::bit(Region::RightLeg);
    constexpr unsigned separate=CharacterLayers::bit(Role::Control)|CharacterLayers::bit(Role::Backpack)|
        CharacterLayers::bit(Role::Headset)|CharacterLayers::bit(Role::Mask);
    if(a.kittySourcePhase>=5||(a.kittySourceTint>>24)!=255||
            a.rgba.size()!=size_t(width)*height*4 || !(a.roles&CharacterLayers::bit(Role::Headwear))||
            (a.regions&regular)!=regular || (a.roles&separate) ||
            a.presetCuts[unsigned(Role::Uniform)]==CharacterPresets::Cut::BalloonUniform)return false;
    std::array<unsigned char,4096> raw{};
    for(unsigned d=0;d<4;++d){
        if(a.approximateRoles[d]||a.approximateColorRoles[d]||a.approximateOpacityRoles[d])return false;
        for(unsigned y=0;y<32;++y){
            const auto*p=a.rgba.data()+4*((size_t(row(Role::Headwear))*32+y)*width+32*d);
            std::copy_n(p,128,raw.data()+y*128);
            // Long hair is a competing independent geometry in this
            // detached rear extension lane. Unreviewed overlap stays native.
            if(y>=8&&(a.roles&CharacterLayers::bit(Role::Hair))){
                const auto*h=a.rgba.data()+4*((size_t(row(Role::Hair))*32+y)*width+32*d);
                for(unsigned x=0;x<32;++x)if(h[4*x+3])return false;
            }
        }
        if(!kittyHeadwearFrame(a.kittySourcePhase,d,raw.data(),a.kittySourceTint))return false;
    }
    return true;
#else
    (void)a;return false;
#endif
}
struct Hull {float minX=1e9f,maxX=-1e9f,minY=1e9f;bool valid=false;};
inline Hull clippedHull(const std::vector<Face>&surfaces,float lo,float hi){
    Hull h;
    // Conservative exact geometry bounds in this z interval. Ignore alpha
    // when proving clearance: an uncertain surface cannot reduce the hull.
    for(const auto&f:surfaces)for(auto tri: {std::array<unsigned,3>{0,1,2},std::array<unsigned,3>{0,2,3}}){
        std::vector<Point> polygon{f.p[tri[0]],f.p[tri[1]],f.p[tri[2]]};
        for(bool lower:{true,false}){
            if(polygon.empty())break;
            const float z=lower?lo:hi;
            auto distance=[&](Point q){return lower?q.z-z:z-q.z;};
            std::vector<Point> clipped;
            auto a=polygon.back();auto da=distance(a);
            for(auto b:polygon){
                const float db=distance(b);
                if((da>=0)!=(db>=0)){
                    float t=da/(da-db);
                    clipped.push_back({a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,z});
                }
                if(db>=0)clipped.push_back(b);
                a=b;da=db;
            }
            polygon.swap(clipped);
        }
        for(auto q:polygon){h.valid=true;h.minX=std::min(h.minX,q.x);h.maxX=std::max(h.maxX,q.x);h.minY=std::min(h.minY,q.y);}
    }
    return h;
}
struct RearBounds {float xl=1e9f,xr=-1e9f,back=1e9f,front=-1e9f;bool valid()const{return xl<xr&&back<front;}};
inline constexpr float tailX(unsigned side,float x,float s){return (side==1?15.5f-x:x-15.5f)*s;}
inline constexpr float tailY(unsigned side,float x){return (side==3?15.5f-x:x-16.5f)*.87f;}
template<class Profile,class RadiusAt,class HeightAt>
inline bool geometry(Profile&p,const CharacterLayers::Atlas&a,const std::vector<Face>&surfaces,
                     RadiusAt headRadius,HeightAt height) {
    using namespace CharacterLayers;
    constexpr Side sides[]{Side::Front,Side::Back,Side::Right,Side::Left};
    constexpr float shades[]{.98f,.80f,.86f,.91f};
    constexpr float clearance=.06f;
    std::array<Hull,19> hull{};
    std::array<float,19> scale{};
    scale.fill(.82f);
    // The uncommon front-visible lower component must be outside the actual
    // native body projection. Adapt its horizontal source scale only enough
    // to preserve that fact in the real geometric silhouette.
    for(unsigned y=8;y<19;++y){
        hull[y]=clippedHull(surfaces,height(float(y+1)),height(float(y)));
        if(!hull[y].valid)return false;
        for(unsigned x=0;x<32;++x)if(p.opaque[0][y]&(uint32_t(1)<<x)){
            for(unsigned r=0;r<regionCount;++r)if(a.bodySupport[r][0][y]&(uint32_t(1)<<x))return false;
            for(Role role:{Role::Uniform,Role::Outer,Role::Shoes,Role::Gloves}){
                const auto i=4*((size_t(row(role))*32+y)*width+x);
                if(a.rgba[i+3])return false;
            }
            if(x+1.f<15.5f)scale[y]=std::max(scale[y],(-hull[y].minX+clearance)/(15.5f-float(x+1)));
            else if(x>15.5f)scale[y]=std::max(scale[y],(hull[y].maxX+clearance)/(float(x)-15.5f));
            else return false;
        }
        if(scale[y]>1.75f)return false; // unsupported stretch
    }
    auto atBoundary=[&](unsigned y){return std::max(scale[std::max(8u,y?y-1:0u)],scale[std::min(y,18u)]);};
    auto rear=[&](unsigned y){
        RearBounds b;
        // Neighbor only within a single native row: at most one missing
        // first rear slice while side art remains visible. Do not invent
        // additional texture or opaque connecting sections.
        unsigned lo=std::max(8u,y?y-1:0u),hi=std::min(18u,y);
        if(lo>hi)lo=hi;
        const float s=atBoundary(y);
        for(unsigned d=0;d<4;++d){
            auto add=[&](unsigned r){const auto&v=p.spans[d][r];if(!v.visible())return false;
                if(d<2){float l=tailX(d,float(v.left),s),h=tailX(d,float(v.right),s);
                    b.xl=std::min(b.xl,std::min(l,h));b.xr=std::max(b.xr,std::max(l,h));}
                else {float l=tailY(d,float(v.left)),h=tailY(d,float(v.right));
                    b.back=std::min(b.back,std::min(l,h));b.front=std::max(b.front,std::max(l,h));}
                return true;};
            bool present=false;for(unsigned r=lo;r<=hi;++r)present|=add(r);
            if(!present&&d!=0){if(lo>8)present=add(lo-1);if(!present&&hi<18)add(hi+1);}
        }
        return b;
    };
    auto uv=[](unsigned x,unsigned y){return UV{(x+.5f)/32.f,(y+.5f)/32.f};};
    std::vector<Face> result;
    for(unsigned y=2;y<=6;++y){
        const auto hi=headRadius(p,y),lo=headRadius(p,y+1);
        auto pos=[](unsigned d,float x,float z,const auto&r)->Point{
            if(d==0)return {CharacterWideHeadwear::sourceX(d,x),r.front,z};
            if(d==1)return {CharacterWideHeadwear::sourceX(d,x),-r.rear,z};
            if(d==2)return {-r.width,CharacterWideHeadwear::sourceY(d,x),z};
            return {r.width,CharacterWideHeadwear::sourceY(d,x),z};};
        for(unsigned d=0;d<4;++d)for(unsigned x=0;x<32;++x)if(p.opaque[d][y]&(uint32_t(1)<<x)){
            const auto m=uv(x,y);
            result.push_back({Part::Head,sides[d],
                {pos(d,float(x+1),height(float(y+1)),lo),pos(d,float(x),height(float(y+1)),lo),
                 pos(d,float(x),height(float(y)),hi),pos(d,float(x+1),height(float(y)),hi)},
                {m,m,m,m},shades[d]});
        }
    }
    for(unsigned y=8;y<19;++y){
        bool occupied=false;for(unsigned d=0;d<4;++d)occupied|=p.opaque[d][y]!=0;
        if(!occupied)continue;
        const auto hi=rear(y),lo=rear(y+1);
        if(!hi.valid()||!lo.valid()||std::max(hi.front,lo.front)>hull[y].minY-clearance)return false;
        auto pos=[](unsigned d,float x,float z,const RearBounds&r,float s)->Point{
            if(d==0)return {tailX(d,x,s),r.front,z};
            if(d==1)return {tailX(d,x,s),r.back,z};
            if(d==2)return {r.xl,tailY(d,x),z};
            return {r.xr,tailY(d,x),z};};
        const float sh=atBoundary(y),sl=atBoundary(y+1);
        for(unsigned d=0;d<4;++d)for(unsigned x=0;x<32;++x)if(p.opaque[d][y]&(uint32_t(1)<<x)){
            const auto m=uv(x,y);
            Face f{Part::Torso,sides[d],
                {pos(d,float(x+1),height(float(y+1)),lo,sl),pos(d,float(x),height(float(y+1)),lo,sl),
                 pos(d,float(x),height(float(y)),hi,sh),pos(d,float(x+1),height(float(y)),hi,sh)},
                {m,m,m,m},shades[d]};
            for(const auto&v:f.p){
                if(v.y>hull[y].minY-clearance)return false;
                if(d==0&&v.x>hull[y].minX-clearance&&v.x<hull[y].maxX+clearance)return false;
            }
            result.push_back(f);
        }
    }
    if(result.empty())return false;
    for(const auto&f:result)p.faces.push_back(f);
    return true;
}
} // namespace CharacterKittyHeadwear
