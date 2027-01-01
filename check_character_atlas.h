// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_layers.h"

// Synthetic visible frames only. No game art, client or device is needed.
static void checkActorAtlas() {
    using namespace CharacterLayers;
    using Px = std::array<unsigned char,32*32*4>;
    std::vector<std::array<Px,4>> tex(3);
    auto put = [&](unsigned l,unsigned dir,int x,int y,int r,int g,int b,int a) {
        auto* p=tex[l][dir].data()+4*(32*y+x);
        p[0]=static_cast<unsigned char>(r); p[1]=static_cast<unsigned char>(g);
        p[2]=static_cast<unsigned char>(b); p[3]=static_cast<unsigned char>(a);
    };
    // A visible chest, a separate face/detail over it and a shirt in its own cell.
    std::vector<Input> sources{
        {{Role::Body,Region::Chest,1},0,0,0xffffffffu,nullptr},
        {{Role::Detail,Region::None,1},0,0,0xffffffffu,nullptr},
        {{Role::Uniform,Region::None,1},1,0,0xff7fffffu,nullptr}};
    for (unsigned d=0;d<4;++d) {
        put(0,d,16,16,100+int(d),20,30,255);
        put(0,d,15,16,100+int(d),20,30,255);
        put(1,d,16,16,56,67,78,255);
        put(2,d,16,16,100,100,200,128);
    }
    auto resolve=[&](size_t layer,unsigned side,const unsigned char*& pixels) {
        pixels=tex.at(layer).at(side).data(); return true;
    };
    Atlas atlas;
    require(buildAtlas(sources,resolve,atlas),"visible chest plus outfit should build");
    require(atlas.rgba.size()==size_t(128*192*4),"atlas dimensions changed");
    auto at=[&](int row,int dir,int x,int y,int c) {
        return atlas.rgba[size_t((row*32+y)*width+dir*32+x)*4+c];
    };
    for(int d=0;d<4;++d) {
        require(at(0,d,15,16,0)==100+d && at(0,d,15,16,3)==255,"S/N/E/W were swapped");
        require(at(0,d,16,16,0)==56 && at(0,d,16,16,1)==67,"detail draw order");
        require(at(1,d,16,16,3)==0 && at(1,d,17,16,3)==128,"shirt offset or alpha lost");
        require(std::abs(int(at(1,d,17,16,2))-100)<=1,"per-layer tint lost");
        require(at(2,d,16,16,3)==0,"an absent coat was fabricated");
    }
    auto same = sources;
    same[0].hint.role=Role::Unknown;
    require(!buildAtlas(same,resolve,atlas),"no verified torso: should fall back");
    same=sources;
    same[0].tint=0x00ffffffu;
    require(!buildAtlas(same,resolve,atlas),"invisible body was fabricated");
    // The source rectangle extends beyond the slot, with a real visible
    // pixel actually outside the canvas. Silently cutting it off is wrong.
    same=sources;
    same[2].x=24;
    require(!buildAtlas(same,resolve,atlas),"cropped visible pixels should fall back");
    same=sources;
    auto unavailable=[&](size_t l,unsigned side,const unsigned char*& px) {
        if(l==2 && side==1)return false;
        return resolve(l,side,px);
    };
    require(!buildAtlas(same,unavailable,atlas),"missing requested frame should fall back");
    auto transparent=[&](size_t l,unsigned side,const unsigned char*& px) {
        if(l==2 && side==1){px=nullptr;return true;}
        return resolve(l,side,px);
    };
    require(buildAtlas(same,transparent,atlas),"known empty facing is a valid directional cutout");
    require(at(1,1,17,16,3)==0 && at(1,0,17,16,3)==128, "blank facing borrowed another side");
}
