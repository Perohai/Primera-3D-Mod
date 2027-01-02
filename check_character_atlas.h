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
    require(atlas.rgba.size()==size_t(CharacterLayers::width)*CharacterLayers::height*4,"atlas dimensions changed");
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
    // A real Body region is opaque in its own material; transparent
    // source silhouette is not a hole through finished solid geometry.
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x) {
        require(at(bodyRow(Region::Chest),d,x,y,3)==255,"confirmed chest has a skin pore");
        require(at(bodyRow(Region::LeftArm),d,x,y,3)==0,"unobserved arm was reconstructed");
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

    // Hair coverage, per-direction and native layer-order occlusion.
    tex.resize(5);
    for(auto& l:tex) for(auto& d:l) d.fill(uint8_t(0));
    std::vector<Input> hair{
        {{Role::Body,Region::Chest,1},0,0,~0u,nullptr},
        {{Role::Body,Region::Head,1},0,0,~0u,nullptr},
        {{Role::Hair,Region::None,1},0,0,~0u,nullptr},
        {{Role::Headwear,Region::None,1},0,0,~0u,nullptr}};
    for(unsigned d=0;d<4;++d) {
        put(0,d,16,16,150,100,90,255);
        put(1,d,16,6,150,100,90,255);
        put(2,d,16,6,20,10,30,255);
        put(2,d,17,5,20,10,30,255);
        put(3,d,16,6,70,80,90,255);
    }
    require(buildAtlas(hair,resolve,atlas),"hair with visible head");
    auto h=hairExtent(atlas);
    require(h.sides==15 && h.top==5 && h.bottom==6 && h.left==17 && h.right==18,
            "opaque headwear didn't hide precisely intersecting hair");
    require(at(6,0,16,6,3)==0 && at(6,0,17,5,3)==255,"hair alpha masked incorrectly");
    hair[1].tint=0x00ffffffu;
    require(!buildAtlas(hair,resolve,atlas),"hair floating without a head");
    hair[1].tint=~0u;
    hair[2].tint=0x00ffffffu;
    require(buildAtlas(hair,resolve,atlas) && !(atlas.roles&bit(Role::Hair)) && !hairExtent(atlas).sides,
            "invisible hair minted geometry");

    // What the delivered sprite actually conceals must remain concealed
    // despite differences between the helmet and facial UV projections.
    tex.resize(7);
    std::vector<Input> helmet{
        {{Role::Body,Region::Chest,1},0,0,~0u,nullptr},
        {{Role::Body,Region::Head,1},0,0,~0u,nullptr},
        {{Role::Eyes,Region::None,1},0,0,~0u,nullptr},
        {{Role::FacialHair,Region::None,1},0,0,~0u,nullptr},
        {{Role::Lips,Region::None,1},0,0,~0u,nullptr},
        {{Role::Headwear,Region::None,1},0,0,~0u,nullptr}};
    for(auto& l:tex) for(auto& d:l) d.fill(uint8_t(0));
    for(unsigned d=0;d<4;++d) {
        put(0,d,16,16,170,120,100,255);
        put(1,d,16,6,170,120,100,255);
        put(1,d,16,8,170,120,100,255);
        put(1,d,16,9,170,120,100,255);
        put(2,d,16,6,50,170,240,255); // eyes
        put(3,d,16,8,30,40,20,255); // beard
        put(4,d,16,9,220,40,50,255); // lips
        put(5,d,16,6,60,60,60,d==0?255:(d==1?128:0));
        put(5,d,16,8,60,60,60,255);
        put(5,d,16,9,60,60,60,255);
        put(5,d,10,3,60,60,60,255); // Source-space outside all body art.
    }
    require(buildAtlas(helmet,resolve,atlas),"helmet atop real visible head");
    require(at(0,0,16,6,3)==255 && at(0,0,16,6,0)==60 && at(0,0,16,6,2)==60 &&
            at(0,0,16,8,0)==60 && at(0,0,16,9,0)==60,
            "closed helmet leaked eye, beard or lips through body UV");
    require(at(5,0,16,6,3)==255 && at(0,2,16,6,0)==50 && at(0,2,16,6,2)==240,
            "open face or helmet layer missing");
    require(at(0,1,16,6,3)==255 && at(5,1,16,6,3)==128,"fractional helmet erased underlying head");
    require(at(0,0,10,3,3)==0 && at(5,0,10,3,3)==255,"helmet minted previously invisible face pixels");
    // Isolated arm, head and eye source material. A profile may contain only
    // the exact visible hand from the same known limb datum; do not borrow the
    // other arm/torso pixels into this region when completing its opaque skin.
    tex.resize(6);
    for(auto& l:tex)for(auto& d:l)d.fill(uint8_t(0));
    std::vector<Input> limbs{
        {{Role::Body,Region::Chest,15},0,0,~0u,nullptr},
        {{Role::Body,Region::LeftArm,15},0,0,~0u,nullptr},
        {{Role::Body,Region::RightArm,15},0,0,~0u,nullptr}};
    for(unsigned d=0;d<4;++d)put(0,d,16,16,172,108,85,255);
    put(1,0,16,16,0,10,250,255);
    put(2,2,16,16,240,10,0,255);
    require(buildAtlas(limbs,resolve,atlas),"visible same-region skin should complete");
    for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        require(at(bodyRow(Region::LeftArm),d,x,y,2)==250 && at(bodyRow(Region::LeftArm),d,x,y,3)==255,
                "left arm borrowed another region or lost skin");
        require(at(bodyRow(Region::RightArm),d,x,y,0)==240 && at(bodyRow(Region::RightArm),d,x,y,3)==255,
                "right arm borrowed another region or lost skin");
    }
    limbs.pop_back();
    require(buildAtlas(limbs,resolve,atlas)&&!(atlas.regions&bit(Region::RightArm)) &&
            !at(bodyRow(Region::RightArm),0,16,16,3),"omitted arm minted a solid");
    put(1,0,16,16,0,10,250,128);
    require(!buildAtlas(limbs,resolve,atlas),"translucent native skin became opaque");

    for(auto& l:tex)for(auto& d:l)d.fill(uint8_t(0));
    std::vector<Input> eyes{
        {{Role::Body,Region::Chest,15},0,0,~0u,nullptr},
        {{Role::Body,Region::Head,15},0,0,~0u,nullptr},
        {{Role::Eyes,Region::None,5},0,0,~0u,nullptr,true},
        {{Role::Eyes,Region::None,9},0,0,~0u,nullptr,true},
        {{Role::Headwear,Region::None,15},0,0,~0u,nullptr}};
    for(unsigned d=0;d<4;++d) {
        put(0,d,16,16,172,108,85,255);
        for(int x:{13,14,16,18})put(1,d,x,6,172,108,85,255);
    }
    put(2,0,14,6,0,220,0,255);put(2,2,18,6,0,220,0,255);
    put(3,0,16,6,10,220,240,255);put(3,3,13,6,10,220,240,255);
    require(buildAtlas(eyes,resolve,atlas),"exact iris patches failed");
    require(at(eyeRow,0,14,6,1)==220 && at(eyeRow,0,16,6,2)==240 &&
            at(eyeRow,2,18,6,1)==220 && at(eyeRow,3,13,6,2)==240 && !at(eyeRow,1,14,6,3),
            "iris crossed sides or invented rear mark");
    require(at(bodyRow(Region::Head),0,14,6,1)==108 &&
            at(bodyRow(Region::Head),0,16,6,2)==85,"iris stretched over the solid head material");
    put(4,0,14,6,60,60,60,255);
    require(buildAtlas(eyes,resolve,atlas) && !at(eyeRow,0,14,6,3) &&
            at(eyeRow,0,16,6,3)==255 && at(eyeRow,2,18,6,3)==255,
            "closed visor did not remove only the exact hidden iris");

    // Bounded unseen opacity cover is independent from borrowed art
    // and color-only approximation. It preserves actual source visibility
    // while closing an uncertain hidden eye without granting anatomy.
    const auto exactEyeAtlas=atlas.rgba;
    eyes[4].hint.mask=1; // actual front
    eyes[4].approximateOpacitySides=4; // independently proved East union
    put(4,2,18,6,60,60,60,255);
    require(buildAtlas(eyes,resolve,atlas)&&atlas.approximateOpacityRoles[2]==bit(Role::Headwear)&&
            !atlas.approximateOpacityRoles[0]&&!atlas.approximateRoles[2]&&!atlas.approximateColorRoles[2],
            "bounded opacity evidence conflated with exact or borrowed material");
    require(!at(eyeRow,2,18,6,3)&&at(5,2,18,6,3)==255&&
            at(bodyRow(Region::Head),2,18,6,0)==60,
            "bounded unseen cover leaked hidden eye or skin");
    for(unsigned row=0;row<height;++row)
        require(std::equal(atlas.rgba.begin()+size_t(row)*width*4,
                           atlas.rgba.begin()+size_t(row)*width*4+32*4,
                           exactEyeAtlas.begin()+size_t(row)*width*4),
                "bounded hidden opacity altered received front pixels");
    eyes[4].approximateOpacitySides=1;
    require(!buildAtlas(eyes,resolve,atlas),"bounded opacity changed received cardinal");
    eyes[4].approximateOpacitySides=4;eyes[4].approximateSides=4;
    require(!buildAtlas(eyes,resolve,atlas),"unbounded borrowed art promoted to source union");
    eyes[4].approximateSides=0;eyes[4].hint.mask=3;
    require(!buildAtlas(eyes,resolve,atlas),"bounded opacity admitted ambiguous current cardinal");
    eyes[4].hint.mask=1;
    auto missingOpacity=[&](size_t layer,unsigned side,const unsigned char*& px) {
        if(layer==4&&side==2){px=nullptr;return true;}
        return resolve(layer,side,px);
    };
    require(!buildAtlas(eyes,missingOpacity,atlas),"bounded opacity union was absent");
    const auto unionSource=tex[4][2];tex[4][2].fill(0);
    require(!buildAtlas(eyes,resolve,atlas),"empty bounded opacity claimed as a model cover");
    tex[4][2]=unionSource;
    eyes[4].hint.role=Role::Hair;
    require(!buildAtlas(eyes,resolve,atlas),"unapproved hair opacity approximation accepted");
    eyes[4].hint.role=Role::Headwear;
    eyes[0].hint.mask=1;eyes[0].approximateOpacitySides=4;
    require(!buildAtlas(eyes,resolve,atlas),"bounded opacity minted anatomy");

    // Same-role evidence must agree before choosing a new cut. A preset
    // never trumps an already known native layer of different construction.
    using C=CharacterPresets::Cut;
    tex.resize(3);
    for(auto& l:tex)for(auto& d:l)d.fill(uint8_t(0));
    for(unsigned d=0;d<4;++d){
        put(0,d,16,16,170,120,90,255);
        put(1,d,15,16,12,34,56,255);
        put(2,d,16,16,90,80,70,255);
    }
    std::vector<Input> cuts{
        {{Role::Body,Region::Chest,15},0,0,~0u,nullptr},
        {{Role::Uniform,Region::None,15},0,0,~0u,nullptr}};
    cuts[1].presetCut=C::Uniform;
    require(buildAtlas(cuts,resolve,atlas)&&atlas.presetCuts[unsigned(Role::Uniform)]==C::Uniform,
            "single proven cut not retained");
    cuts.push_back({{Role::Uniform,Region::None,15},0,0,~0u,nullptr});
    require(buildAtlas(cuts,resolve,atlas)&&atlas.presetCuts[unsigned(Role::Uniform)]==C::None,
            "preset displaced exact native garment");
    cuts.back().presetCut=C::Trousers;
    require(buildAtlas(cuts,resolve,atlas)&&atlas.presetCuts[unsigned(Role::Uniform)]==C::None,
            "conflicting proven cuts were merged");
    cuts.back().hint.role=Role::Shoes;cuts.back().presetCut=C::Jacket;
    require(!buildAtlas(cuts,resolve,atlas),"incompatible worn role/cut accepted");

    // Native source order for the enlarged-uniform drape. Merely sharing
    // a colour/opaque texel does not authorize a later coat cover.
    tex.resize(3);
    for(auto &l:tex)for(auto &d:l)d.fill(0);
    for(unsigned d=0;d<4;++d) {
        put(0,d,16,16,170,108,85,255);
        put(1,d,16,20,150,30,50,255);
        put(2,d,16,20,10,110,43,255);
    }
    std::vector<Input> drape{
        {{Role::Body,Region::Chest,1},0,0,~0u,nullptr},
        {{Role::Uniform,Region::None,1},0,0,~0u,nullptr},
        {{Role::Outer,Region::None,1},0,0,~0u,nullptr}};
    require(buildAtlas(drape,resolve,atlas)&&
            (atlas.outerOverUniformOpaque[0][20]&(1u<<16)),
            "later exact opaque source coat overlap was lost");
    require(at(row(Role::Uniform),0,16,20,0)==150&&at(row(Role::Outer),0,16,20,0)==10,
            "source overlap destroyed the actual component atlas");
    put(2,0,16,20,10,110,43,128);
    require(buildAtlas(drape,resolve,atlas)&&!atlas.outerOverUniformOpaque[0][20],
            "fractional later source coat became opaque drape");
    put(2,0,16,20,10,110,43,255);
    drape[2].approximateSides=2;
    require(buildAtlas(drape,resolve,atlas)&&!atlas.outerOverUniformOpaque[1][20]&&
            (atlas.outerOverUniformOpaque[0][20]&(1u<<16)),
            "borrowed hidden coat promoted to actual source cover");
    drape[2].approximateSides=0;
    std::swap(drape[1],drape[2]);std::swap(tex[1],tex[2]);
    require(buildAtlas(drape,resolve,atlas)&&!atlas.outerOverUniformOpaque[0][20],
            "reverse-order coat incorrectly promoted to drape");

}
