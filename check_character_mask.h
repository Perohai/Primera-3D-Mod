// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_mask.h"
#include "directional_views.h"
#include <cassert>
#include <cstdio>

// Source-only geometry and compositing assertions. The existing native
// controlled fixture must separately verify actual D3D9 depth, appearance
// cache reuse, F9 fallback and picking. No copied source textures here.
static void checkCharacterMask() {
    using namespace CharacterLayers;
    using namespace CharacterMask;
    static_assert(unsigned(Role::Mask)==16&&maskRow==17&&height==576);
    static_assert(unsigned(Role::Headset)==15&&headsetRow==16&&backpackRow==15&&eyeRow==8&&firstBodyRow==9);
    // Asset-free smoke: a separate mask row cannot grant body anatomy,
    // overwrite skin/old accessories or drop a fractional native strap.
    Frames paint{},bodyChest{},bodyHead{};
    std::vector<Input> inputs{{{Role::Body,Region::Chest,1}},{{Role::Body,Region::Head,1}}};
    for(unsigned side=0;side<4;++side) {
        bodyHead[side][4*(32*7+15)]=130;bodyHead[side][4*(32*7+15)+3]=255;
        bodyChest[side][4*(32*15+15)]=130;bodyChest[side][4*(32*15+15)+3]=255;
        paint[side][4*(32*7+15)]=65;paint[side][4*(32*7+15)+3]=66;
    }
    auto resolve=[&](size_t n,unsigned side,const unsigned char*&out){
        out=n==0?bodyChest[side].data():n==1?bodyHead[side].data():paint[side].data();return true;
    };
    Atlas plain,masked;
    assert(buildAtlas(inputs,resolve,plain));
    inputs.push_back({{Role::Mask,Region::None,1}});
    assert(buildAtlas(inputs,resolve,masked));
    assert((masked.roles&bit(Role::Mask))&&masked.regions==plain.regions&&masked.bodySupport==plain.bodySupport);
    assert(std::equal(plain.rgba.begin(),plain.rgba.begin()+size_t(maskRow)*32*width*4,masked.rgba.begin()));
    for(unsigned side=0;side<4;++side)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x) {
        auto*p=masked.rgba.data()+4*((size_t(maskRow)*32+y)*width+32*side+x);
        auto*q=paint[side].data()+4*(32*y+x);
        assert(std::memcmp(p,q,4)==0);
    }
    // No head and no prior mask row: fail closed, not a new body region.
    auto absent=inputs;absent.erase(absent.begin()+1);
    auto resolveAbsent=[&](size_t n,unsigned side,const unsigned char*&out){
        out=n==0?bodyChest[side].data():paint[side].data();return true;
    };
    Atlas rejected;assert(!buildAtlas(absent,resolveAbsent,rejected));

    if(!pinnedCorpusVerified())return;
    const auto&views=DirectionalViews::index();
    auto decode=[&](uint64_t key,Frame&out){
        const auto*q=views.find(key,32,32);if(!q)return false;
        for(unsigned d=0;d<q->dirs;++d)if(q->mask&(1u<<d)){
            std::vector<unsigned char>b;if(views.decode(views.offset(*q,d),1024,b)&&b.size()==out.size()&&
                    fingerprint32(b.data())==key){std::copy(b.begin(),b.end(),out.begin());return true;}
        }return false;
    };
    constexpr unsigned regular=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
    unsigned positive=0,negative=0;
    for(unsigned sex=0;sex<2;++sex)for(unsigned side=0;side<4;++side){
        Frame raw{},head{},chest{};
        assert(decode(hashes[side],raw)&&decode(headHashes[sex][side],head)&&decode(chestHashes[sex][side],chest));
        Receipt receipt{32,32,side,regular,1,0,0,0xffffffffu,false,true,raw.data(),head.data(),chest.data()};
        Source source;assert(prepare(receipt,decode,source)&&source.compatibleRear==(side==1));
        assert(source.faces.size()>=149&&source.faces.size()<=500);
        // The first 149 outer source scanline/cap faces cover every
        // nonblank texel center of the original four cardinal views.
        bool mapped[4][1024]{};
        for(size_t i=0;i<149;++i){
            const auto&f=source.faces[i];const unsigned d=CharacterModel::atlasColumn(f.side);
            float lo=32.f,hi=0.f,y=f.uv[0].v*32.f;
            for(auto uv:f.uv){lo=std::min(lo,uv.u*32.f);hi=std::max(hi,uv.u*32.f);assert(uv.v*32.f==y);}
            for(unsigned x=0;x<32;++x)if(x+.5f>=lo&&x+.5f<=hi)mapped[d][unsigned(y)*32+x]=true;
        }
        unsigned visible=0,partial=0;
        for(unsigned d=0;d<4;++d)for(unsigned i=0;i<1024;++i)if(source.frames[d][4*i+3]){
            assert(mapped[d][i]);++visible;partial+=source.frames[d][4*i+3]!=255;
        }
        assert(visible==268&&partial==7);
        // Inner contact is actual opaque cells, no duplicate translucent
        // strap or separate body backing. Convex clipped UV polygons remain
        // inside their source opaque rectangles.
        for(size_t i=149;i<source.faces.size();++i){
            const auto&f=source.faces[i];const unsigned d=CharacterModel::atlasColumn(f.side);
            for(auto uv:f.uv){
                unsigned x=std::min(31u,unsigned(uv.u*32)),y=std::min(31u,unsigned(uv.v*32));
                assert(source.frames[d][4*(32*y+x)+3]==255);
            }
        }
        auto reject=[&](Receipt r){Source bad;assert(!prepare(r,decode,bad));++negative;};
        auto bad=receipt;bad.x=1;reject(bad);bad=receipt;bad.matrix=true;reject(bad);
        bad=receipt;bad.tint=0xff00ffffu;reject(bad);bad=receipt;bad.count=2;reject(bad);
        bad=receipt;bad.native=(side+1)%4;reject(bad);bad=receipt;bad.aligned=false;reject(bad);
        bad=receipt;bad.regions=regular&~bit(Region::Head);reject(bad);
        bad=receipt;bad.head=nullptr;reject(bad);bad=receipt;bad.head=chest.data();reject(bad);
        bad=receipt;bad.chest=head.data();reject(bad);
        auto changed=raw;for(unsigned i=0;i<4096;i+=4)if(changed[i+3]){changed[i]^=1;break;}
        bad=receipt;bad.rgba=changed.data();reject(bad);
        auto missing=[&](uint64_t k,Frame&f){return k!=hashes[(side+1)%4]&&decode(k,f);};
        Source absentSide;assert(!prepare(receipt,missing,absentSide));++negative;
        Frame garment{};Input ordinary{{Role::Uniform,Region::None,1}};
        garment[4*(32*15+15)+3]=255;
        assert(compatibleLayer(ordinary,garment.data(),source,side,true));
        Frame clash=source.frames[side];
        assert(!compatibleLayer(ordinary,clash.data(),source,side,true));
        Input detail{{Role::Detail,Region::None,1}};
        assert(!compatibleLayer(detail,clash.data(),source,side,true));
        detail.hint.role=Role::Headwear;
        assert(!compatibleLayer(detail,garment.data(),source,side,true));
        ordinary.approximateSides=1;assert(!compatibleLayer(ordinary,garment.data(),source,side,true));
        Input bodyLayer{{Role::Body,Region::Head,1}};
        assert(!compatibleLayer(bodyLayer,head.data(),source,side,false));
        Input iris{{Role::Eyes,Region::None,1}};iris.eyePatch=true;
        assert(compatibleLayer(iris,nullptr,source,side,true));iris.x=1;
        assert(!compatibleLayer(iris,nullptr,source,side,true));
        ++positive;
    }
    assert(positive==8);
    std::printf("Default human-fit mask: %u exact native source receipts, %u fail-closed controls; 268 source texels, seven partial alpha, separate row\n",positive,negative);
}
