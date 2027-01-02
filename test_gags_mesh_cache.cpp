// SPDX-License-Identifier: AGPL-3.0-only
// Source-independent CPU test. No BYOND world, D3D, device or game assets.
#include "character_clothing.h"
#include <cassert>

int main() {
    using namespace CharacterClothing;
    using CharacterPresets::Cut;
    const auto role=CharacterLayers::Role::Uniform;
    CharacterLayers::Atlas atlas;atlas.roles=CharacterLayers::bit(role);
    atlas.rgba.resize(size_t(CharacterLayers::width)*CharacterLayers::height*4);
    auto paint=[&](unsigned side,unsigned x,unsigned y,unsigned char r,unsigned char a) {
        const size_t p=((size_t(CharacterLayers::row(role))*32+y)*CharacterLayers::width+side*32+x)*4;
        atlas.rgba[p]=r;atlas.rgba[p+1]=255u-r;atlas.rgba[p+2]=r/2;atlas.rgba[p+3]=a;
    };
    auto recolour=[&](unsigned char r) {
        for(unsigned d=0;d<4;++d)for(unsigned y=10;y<21;++y)for(unsigned x=12;x<20;++x)
            paint(d,x,y,r,255);
    };
    PresetMeshCache cache;
    auto garment=[&](Cut cut){return profile(Kind::Uniform,atlas,cut,&cache);};
    recolour(179);const auto a=garment(Cut::Tee);
    recolour(101);auto b=garment(Cut::Tee);
    recolour(179);const auto back=garment(Cut::Tee);
    assert(a.supported && !a.faces.empty() && &a.faces[0]==&b.faces[0] && &a.faces[0]==&back.faces[0]);
    // Extra faces arise after fitting for one actor (e.g. a later draped
    // coat). The cache prototype and a different actor remain unmodified.
    const auto n=a.faces.size();const auto extra=b.faces[0];b.faces.push_back(extra);
    assert(b.faces.size()==n+1 && a.faces.size()==n && &a.faces[0]!=&b.faces[0]);
    const auto stillShared=garment(Cut::Tee);
    assert(stillShared.faces.size()==n && &a.faces[0]==&stillShared.faces[0]);
    const auto shirt=garment(Cut::Shirt);
    assert(shirt.supported && !shirt.faces.empty() && &a.faces[0]!=&shirt.faces[0]);
    // Alpha moves in the post-composition atlas without changing row spans.
    paint(0,14,15,179,180);const auto translucent=garment(Cut::Tee);
    assert(translucent.supported && !translucent.faces.empty() && &a.faces[0]!=&translucent.faces[0]);
    paint(0,14,15,179,255);const auto restored=garment(Cut::Tee);
    assert(&a.faces[0]==&restored.faces[0]);
    const auto generic=garment(Cut::None),other=garment(Cut::None);
    assert(!generic.faces.empty() && !other.faces.empty() && &generic.faces[0]!=&other.faces[0]);
}
