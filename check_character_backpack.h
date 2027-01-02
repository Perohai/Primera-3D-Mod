// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_backpack.h"
#include "check_backpack_overprint.h"

// Synthetic material/layout/geometry regression; exact pinned positive
// source receipt and runtime projection tests are exercised by the separate
// pinned-accessory QA. No raw game assets in this portable test.
static void checkCharacterBackpack() {
    checkBackpackOverprint();
    using namespace CharacterLayers;
    static_assert(unsigned(Role::Control)==13 && unsigned(Role::Backpack)==14 && unsigned(Role::Headset)==15 && unsigned(Role::Mask)==16,
                  "append accessory roles without renumbering existing source catalog");
    static_assert(eyeRow==8&&firstBodyRow==9&&backpackRow==15&&headsetRow==16&&maskRow==17&&height==576,
                  "existing atlas rows must remain stable");
    static_assert(row(Role::Control)==7&&row(Role::Backpack)==int(backpackRow)&&row(Role::Headset)==int(headsetRow)&&row(Role::Mask)==int(maskRow));
    using namespace CharacterBackpack;
    static_assert(int(CharacterBackpack::Kind::MessengerConsensus)==7&&int(CharacterBackpack::Kind::ClownBackpack)==8&&int(CharacterBackpack::Kind::ClownDuffel)==9,
                  "old cache-facing accessory kinds must remain fixed");
    static_assert(groupForKind(CharacterBackpack::Kind::MessengerConsensus)==-1&&kindForGroup(9)==CharacterBackpack::Kind::Unknown);
    for(int group=0;group<int(std::size(views));++group){
        require(groupForKind(kindForGroup(group))==group,"exact source group/kind round trip");
        for(uint64_t key:views[group]){
            require(candidate(key),"source bag key absent from exact lookup");
            if(group>=7){
                unsigned hits=0;
                for(const auto&other:views)for(uint64_t hash:other)hits+=hash==key;
                require(hits==1,"additional rear bag source key aliases existing bag");
            }
        }
    }
    Frame partial{};partial[3]=partial[7]=78;
    require(exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::ClownBackpack),1),
            "exact Clown rear translucent-source count retained");
    require(!exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::ClownBackpack),0)&&
            !exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::ClownBackpack),2)&&
            !exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::ClownDuffel),1)&&
            !exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::Backpack),1),
            "wrong source group/side cannot gain translucent accessory material");
    partial[3]=77;
    require(!exactSourceAlpha(partial,groupForKind(CharacterBackpack::Kind::ClownBackpack),1),
            "unexpected alpha must not be normalized or widened");
    std::array<Frames,6> body{};
    std::vector<Input> inputs;
    for(unsigned r=0;r<6;++r){
        inputs.push_back({{Role::Body,Region(r+1),1}});
        for(auto&f:body[r]){
            auto *p=&f[((10+r)*32+15)*4];p[0]=80+int(r);p[1]=130;p[2]=90;p[3]=255;
        }
    }
    Frames synthetic{};
    for(unsigned side=0;side<4;++side)for(int y=11;y<18;++y)for(int x=12;x<20;++x){
        auto*p=&synthetic[side][(y*32+x)*4];p[0]=60;p[1]=50;p[2]=40;p[3]=255;
    }
    auto get=[&](size_t n,unsigned side,const unsigned char*&out){
        out=n<6?body[n][side].data():synthetic[side].data();return true;
    };
    Atlas base,bag;require(buildAtlas(inputs,get,base),"synthetic regular body");
    inputs.push_back({{Role::Backpack,Region::None,1}});
    require(buildAtlas(inputs,get,bag),"separate synthetic accessory row");
    require((bag.roles&bit(Role::Backpack))!=0 && bag.regions==base.regions,"bag must not grant anatomy");
    require(std::equal(base.rgba.begin(),base.rgba.begin()+size_t(backpackRow*cell)*width*4,bag.rgba.begin()),
            "backpack double-painted body/garments");
    for(unsigned side=0;side<4;++side)for(unsigned y=0;y<32;++y)
        require(std::equal(synthetic[side].begin()+y*cell*4,synthetic[side].begin()+(y+1)*cell*4,
            bag.rgba.begin()+(size_t(backpackRow*cell+y)*width+side*cell)*4),"exact separate bag material");
    require(std::all_of(bag.rgba.begin()+size_t(headsetRow*cell)*width*4,bag.rgba.end(),[](unsigned char c){return c==0;}),
            "reserved headset row not empty");
    inputs.back().approximateOpacitySides=14;
    inputs.back().approximateColorSides=14;
    require(buildAtlas(inputs,get,bag),"bounded hidden accessory coverage");
    require(!(bag.approximateOpacityRoles[0]&bit(Role::Backpack))&&
            (bag.approximateOpacityRoles[1]&bit(Role::Backpack))&&
            (bag.approximateOpacityRoles[2]&bit(Role::Backpack))&&
            (bag.approximateOpacityRoles[3]&bit(Role::Backpack)),"observed S cannot be marked approximate");
    inputs.back().approximateOpacitySides=1;
    require(!buildAtlas(inputs,get,bag),"declined approximation on received side");
    inputs.back().approximateOpacitySides=0;inputs.back().approximateColorSides=0;
    require(buildAtlas(inputs,get,bag),"restore ordinary bag input");
    std::array<CharacterClothing::Profile,7> profiles{};
    auto faces=fittedGeometry(bag,synthetic,Shape::Rear,profiles);
    require(faces.size()==4*7*8+2,"separate source wall patches plus bounded neutral caps");
    float skinBack=0.f,bagBack=0.f;
    CharacterModel::emitBody(CharacterModel::bit(CharacterModel::Part::Torso),[&](const CharacterModel::Face&f){
        for(const auto&p:f.p)skinBack=std::min(skinBack,p.y);
    });
    for(const auto&face:faces)for(const auto&point:face.p){
        require(std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z),"nonfinite accessory point");
        bagBack=std::min(bagBack,point.y);
    }
    require(bagBack<skinBack-.1f,"accessory flattened into torso");
    Receipt r{32,32,0,126,1,0,0,0xffffffffu,false,true,true,synthetic[0].data()};
    require(!admit(r),"unregistered synthetic raw image must not authorize bag");
}
