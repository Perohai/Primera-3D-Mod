// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_backpack.h"

// No source art or D3D required. Exercise the production compositor, undo
// proof, strict fitting and exact material-row selector used by drawCharacter.
static void checkBackpackOverprint() {
    using namespace CharacterLayers;
    using namespace CharacterBackpack;
    constexpr unsigned bagIndex=8,maskIndex=9;
    std::array<Frames,11> art{};
    std::vector<Input> in;
    auto put=[&](unsigned n,unsigned side,unsigned x,unsigned y,std::array<unsigned char,4> rgba){
        std::copy(rgba.begin(),rgba.end(),art[n][side].data()+4*(32*y+x));
    };
    auto get=[&](size_t n,unsigned side,const unsigned char*&p){p=art[n][side].data();return true;};
    auto pixel=[](Atlas& a,unsigned r,unsigned side,unsigned x,unsigned y){
        return a.rgba.data()+4*((size_t(r)*cell+y)*width+cell*side+x);
    };
    for(unsigned r=0;r<6;++r) {
        in.push_back({{Role::Body,Region(r+1),1}});
        for(unsigned s=0;s<4;++s)put(r,s,15,8+r,{90,145,110,255});
    }
    in.push_back({{Role::Eyes,Region::None,1}});
    in.back().eyePatch=in.back().detailedEye=true;
    in.push_back({{Role::Hair,Region::None,1}});
    in.push_back({{Role::Backpack,Region::None,1}});
    for(unsigned s=0;s<4;++s) {
        const int ex=irisX(NativeIris::Left,s);
        if(ex>=0){
            put(0,s,unsigned(ex),6,{90,145,110,255});put(6,s,unsigned(ex),6,{53,111,170,255});
            put(maskIndex,s,unsigned(ex),6,{180,30,42,255});
        }
        put(7,s,14,4,{40,50,55,255});put(7,s,15,4,{40,50,55,255});
        put(maskIndex,s,14,4,{180,30,42,255}); // cover one hair pixel
        for(unsigned y=10;y<17;++y)for(unsigned x=11;x<18;++x)
            put(bagIndex,s,x,y,{43,57,91,255}); // intentionally extends beyond skin
        put(bagIndex,s,17,16,{35,71,43,78});    // exact partial bag alpha elsewhere
        put(maskIndex,s,11,10,{180,30,42,255}); // observed failure coordinates, same owner
        put(10,s,11,10,{22,98,16,255});         // second later exact mark, same texel
    }

    FlatSurfacePaint proof;proof.layer=bagIndex;
    Atlas direct,coat;
    std::array<CharacterClothing::Profile,7> profiles{};
    require(buildAtlas(in,get,direct,&proof)&&proof.strokes.empty(),"compatible bag should not need a paint record");
    auto faces=fittedGeometry(direct,art[bagIndex],Shape::Rear,profiles);
    require(!faces.empty()&&hasEyeArtwork(direct,0,NativeIris::Left),"positive mesh and visible-eye controls");
    require(!separateFlatPaint(direct,art[bagIndex],proof),"no conflict must leave the normal bag alone");
    in.push_back({{Role::Detail,Region::None,1}});in.push_back({{Role::Detail,Region::None,1}});
    require(buildAtlas(in,get,coat,&proof)&&proof.safe&&proof.strokes.size()==8,"two exact strokes on four cardinals");
    require(fittedGeometry(coat,art[bagIndex],Shape::Rear,profiles).empty(),"strict raw material no longer rejected unproved visible paint");
    require(!hasEyeArtwork(coat,0,NativeIris::Left)&&pixel(coat,unsigned(row(Role::Hair)),0,14,4)[0]==180&&
            pixel(coat,unsigned(row(Role::Hair)),0,15,4)[0]==40,"mask eye/hair occlusion");
    const Atlas layered=coat;
    auto fails=[&](Atlas a,const FlatSurfacePaint&witness){
        const auto original=a.rgba;
        return !separateFlatPaint(a,art[bagIndex],witness)&&a.rgba==original;
    };
    auto broken=proof;broken.strokes[0].before[1]^=1;
    require(fails(coat,broken),"an unrelated original RGB cannot prove the isolated material");
    broken=proof;std::reverse(broken.strokes.begin(),broken.strokes.end());
    require(fails(coat,broken),"proof must unwind the exact source order");
    broken=proof;broken.safe=false;
    require(fails(coat,broken),"uncertain source must not authorize visible RGB");
    auto damaged=coat;pixel(damaged,backpackRow,3,17,16)[3]=77;
    require(fails(damaged,proof),"alpha mismatch on ANY side must keep strict fallback");
    damaged=coat;pixel(damaged,backpackRow,2,17,14)[0]^=1;
    require(fails(damaged,proof),"unexplained visible RGB is not late detail");
    damaged=coat;damaged.roles|=bit(Role::Control);
    require(fails(damaged,proof),"never reuse another Control's material row");
    damaged=coat;pixel(damaged,paintedWallRow,1,3,4)[2]=1;
    require(fails(damaged,proof),"only an unused material strip may be occupied");

    require(separateFlatPaint(coat,art[bagIndex],proof),"complete isolated RGBA proof");
    auto recovered=fittedGeometry(coat,art[bagIndex],Shape::Rear,profiles);
    require(!recovered.empty()&&recovered.size()==faces.size()&&coat.roles==layered.roles&&
            !(coat.roles&bit(Role::Control))&&coat.regions==layered.regions,"no fake role, anatomy or missing shell");
    for(unsigned r=0;r<height/cell;++r){
        if(r==paintedWallRow||r==backpackRow)continue;
        const auto off=size_t(r)*width*cell*4;
        require(std::equal(layered.rgba.begin()+off,layered.rgba.begin()+off+width*cell*4,
                           coat.rgba.begin()+off),"hair, eyes, marks and all non-bag rows must stay identical");
    }
    require(coat.eyeCover==layered.eyeCover&&coat.eyeClip==layered.eyeClip&&coat.faceCover==layered.faceCover&&
            coat.detailedEyeSides==layered.detailedEyeSides,"separation cannot newly reveal eyes or face");
    for(unsigned s=0;s<4;++s)for(unsigned j=0;j<1024;++j) {
        auto a=pixel(coat,backpackRow,s,j%32,j/32),b=pixel(coat,paintedWallRow,s,j%32,j/32);
        require(std::equal(a,a+4,art[bagIndex][s].data()+4*j),"strict original backpack material not retained");
        const auto off=4*((size_t(backpackRow)*cell+j/32)*width+cell*s+j%32);
        require(std::equal(b,b+4,layered.rgba.data()+off)&&b[3]==a[3],"exact final source-over including cutouts/alpha");
    }
    bool sawCap=false,sawWall=false;
    for(size_t i=0;i<faces.size();++i){
        const auto&a=faces[i],&b=recovered[i];
        require(a.part==b.part&&a.side==b.side&&a.shade==b.shade,"changed face ownership/order");
        for(unsigned j=0;j<4;++j) {
            require(a.p[j].x==b.p[j].x&&a.p[j].y==b.p[j].y&&a.p[j].z==b.p[j].z&&
                    a.uv[j].u==b.uv[j].u&&a.uv[j].v==b.uv[j].v,"depth or native click texel changed");
        }
        const bool cap=capFace(b);sawCap|=cap;sawWall|=!cap;
        require(surfaceRow(b,false)==backpackRow&&surfaceRow(b,true)==(cap?backpackRow:paintedWallRow),
                "overprint must not paint the cap or reroute the original native UV");
    }
    require(sawCap&&sawWall,"require real fitted walls AND closure");
    // Cardinal nearest-surface CPU rays sample the production fitted triangles
    // and their selected atlas alpha. Compare both hits and holes, including
    // overlapping a nearer/farther opaque plane. The Windows mannequin tests
    // separately exercise pickTriangles -> real actor Cid.
    std::vector<Surface> plainSurfaces,paintedSurfaces;
    for(const auto&f:faces)plainSurfaces.push_back({f,surfaceRow(f,false)});
    for(const auto&f:recovered)paintedSurfaces.push_back({f,surfaceRow(f,true)});
    unsigned hits=0,misses=0;
    for(int s=0;s<4;++s)for(int y=8;y<20;y+=2)for(int x=-10;x<=10;++x){
        Point ray={float(x)+.21f,float(x)+.21f,(z(y)+z(y+1))*.5f};
        auto oldHit=fitSurface(direct,plainSurfaces,s,ray),newHit=fitSurface(coat,paintedSurfaces,s,ray);
        require(oldHit.present==newHit.present,"cardinal hit miss or cutout changed");
        if(!oldHit.present){++misses;continue;}
        ++hits;
        require(oldHit.coordinate==newHit.coordinate,"nearest opaque depth changed");
        for(float dz:{-.5f,.5f}){
            const float other=oldHit.coordinate+dz;
            const bool front=s==0||s==3;
            require((front?oldHit.coordinate>other:oldHit.coordinate<other)==
                    (front?newHit.coordinate>other:newHit.coordinate<other),"near/far order changed");
        }
    }
    require(hits&&misses,"occlusion control must cover both silhouettes and empty space");
    // A locally exact opaque overprint may coexist with a pre-existing
    // bounded silhouette. Disputed material anywhere it touches cannot
    // be upgraded merely because the currently neutral RGB would match.
    FlatSurfacePaint::CommonOwners common{};
    for(unsigned side=0;side<4;++side)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
        if(art[bagIndex][side][4*(32*y+x)+3]==255)common[side][y]|=uint32_t(1)<<x;
    in[bagIndex].approximateOpacitySides=in[bagIndex].approximateColorSides=14;
    require(buildAtlas(in,get,damaged,&proof)&&!proof.safe&&fails(damaged,proof),
            "bounded material without local exact owner map");
    proof.commonOwners=&common;
    common[1][13]&=~(uint32_t(1)<<13); // a disputed pixel away from all late paint
    require(buildAtlas(in,get,damaged,&proof)&&proof.safe&&proof.requiresCommonOwners,
            "disjoint bounded silhouette must not prohibit exact late paint");
    const auto bounded=damaged;
    auto absent=proof;absent.commonOwners=nullptr;
    require(fails(bounded,absent),"removing required owner proof must fail");
    require(separateFlatPaint(damaged,art[bagIndex],proof)&&damaged.approximateOpacityRoles[1]&bit(Role::Backpack)&&
            damaged.approximateColorRoles[1]&bit(Role::Backpack)&&
            fittedGeometry(damaged,art[bagIndex],Shape::Rear,profiles).size()==faces.size(),
            "exact paint must not upgrade bounded material confidence or geometry");
    common[1][10]&=~(uint32_t(1)<<11);
    require(buildAtlas(in,get,damaged,&proof)&&!proof.safe&&fails(damaged,proof),
            "late paint on disputed ownership must fail");
    put(maskIndex,1,11,10,{43,57,91,255}); // same neutral RGB, still ambiguous
    put(10,1,11,10,{43,57,91,255});
    require(buildAtlas(in,get,damaged,&proof)&&!proof.safe&&fails(damaged,proof),
            "neutral colour coincidence cannot prove ownership");
    put(maskIndex,1,11,10,{180,30,42,255});put(10,1,11,10,{22,98,16,255});
    in[bagIndex].approximateOpacitySides=in[bagIndex].approximateColorSides=0;
    proof.commonOwners=nullptr;
    in[maskIndex].unresolvedAlternateSides=2;
    require(buildAtlas(in,get,damaged,&proof)&&!proof.safe&&fails(damaged,proof),"unresolved mask alternate must stay native");
    in[maskIndex].unresolvedAlternateSides=0;
    put(maskIndex,0,11,10,{180,30,42,110});
    require(buildAtlas(in,get,damaged,&proof)&&!proof.safe&&fails(damaged,proof),"unsupported translucent overprint was accepted");
    in.resize(bagIndex+1);
    require(buildAtlas(in,get,damaged,&proof)&&proof.safe&&proof.strokes.empty()&&
            !fittedGeometry(damaged,art[bagIndex],Shape::Rear,profiles).empty(),"stale trial paint must not contaminate new appearance");
}
