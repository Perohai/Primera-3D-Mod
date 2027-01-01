// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

static bool wardrobeQaCase(const std::string& name){return name.rfind("wardrobe-",0)==0;}
static CharacterLayers::Role wardrobeQaRole(const std::string& name){
    using R=CharacterLayers::Role;
    const std::pair<const char*,R> prefixes[]={{"uniform",R::Uniform},{"outer",R::Outer},{"shoes",R::Shoes},
        {"gloves",R::Gloves},{"headwear",R::Headwear},{"hair",R::Hair},{"control",R::Control},
        {"detail",R::Detail},{"eyes",R::Eyes},{"facialhair",R::FacialHair},{"lips",R::Lips},{"overlay",R::Overlay}};
    for(const auto& p:prefixes)if(name.rfind(std::string("wardrobe-")+p.first+"-",0)==0)return p.second;
    return R::Unknown;
}
static bool wardrobeSeparateRow(CharacterLayers::Role role){
    using R=CharacterLayers::Role;
    return role==R::Uniform||role==R::Outer||role==R::Shoes||role==R::Gloves||
           role==R::Headwear||role==R::Hair||role==R::Control;
}
static CharacterClothing::Kind wardrobeKind(CharacterLayers::Role role){
    using R=CharacterLayers::Role;using K=CharacterClothing::Kind;
    if(role==R::Headwear)return K::Headwear;
    if(role==R::Control)return K::Control;
    return gagsKind(role);
}
// Actual production texture/atlas readback. Separate garment rows can be
// compared byte-for-byte to an individual source target, not the flat merged
// face/extra rows. All cases still report whole-actor model admission, proof
// reason, body-part visibility, role, source fingerprint and eye row.
// Verify actual covered body material, not a silhouette guessed from the
// garment. A later native overlay can legitimately change that pixel; only
// test a source texel whose last visible Body owner preceded this target and
// no later source layer draws at the coordinate.
static std::pair<unsigned,unsigned> wardrobeOpaqueBacking(const Sprite& actor,
        const std::vector<Sprite>& received,unsigned target,unsigned native,CharacterLayers::Role role) {
    using namespace CharacterLayers;
    if(target>=received.size()||mannequinPixels[target].rgba.size()!=4096||
        !wardrobeSeparateRow(role)||role==Role::Hair||role==Role::Control||
        (received[target].color>>24)!=255)return {};
    struct Owner{Region region=Region::None;unsigned layer=0;};std::array<Owner,1024> owner{};
    for(unsigned i=0;i<received.size();++i){
        const auto& bytes=mannequinPixels[i].rgba;
        if(bytes.size()!=4096||(received[i].color>>24)!=255)continue;
        const auto hint=classify(fingerprint32(bytes.data()),32,32);
        if(hint.role!=Role::Body)continue;
        for(unsigned j=0;j<1024;++j)if(bytes[j*4+3]==255)owner[j]={hint.region,i};
    }
    unsigned checked=0,bad=0;
    for(unsigned r=1;r<=regionCount;++r){
        std::array<unsigned char,4096> cell{};gagsNativeRow(*actor.character,int(bodyRow(Region(r))),native,cell);
        const auto& fabric=mannequinPixels[target].rgba;
        for(unsigned j=0;j<1024;++j){
            if(owner[j].region!=Region(r)||owner[j].layer>=target||fabric[j*4+3]!=255||
                !coversSkin(role,Region(r),j/32))continue;
            bool later=false;
            for(unsigned i=target+1;i<received.size();++i){
                const auto& bytes=mannequinPixels[i].rgba;
                if(bytes.size()!=4096){later=true;break;} // no unsafe ownership assumption for extended art
                if((received[i].color>>24)&&bytes[j*4+3]){later=true;break;}
            }
            if(later)continue;
            ++checked;bool same=true;
            for(unsigned c=0;c<4;++c){
                const unsigned want=(unsigned(fabric[j*4+c])*((received[target].color>>(8*c))&255)+127)/255;
                same&=cell[j*4+c]==want;
            }
            bad+=!same;
        }
    }
    return {checked,bad};
}
static bool writeWardrobeQa(FILE* report,const std::string& name,unsigned native,
        CharacterResult reason,const Sprite& actor,const std::vector<Sprite>& received,unsigned targetIndex,const Texture* raw){
    const Sprite* target=targetIndex<received.size()?&received[targetIndex]:nullptr;
    using R=CharacterLayers::Role;using K=CharacterClothing::Kind;
    const R role=wardrobeQaRole(name);const K kind=wardrobeKind(role);
    const bool model=actor.character!=nullptr;
    unsigned rowValid=0,mismatch=~0u,faces=0;uint64_t geometry=0,atlas[4]{};uint32_t eyes[4]{};
    unsigned otherEye=0,neutralEye=0,detailEye[4]{};std::pair<unsigned,unsigned> backing{};unsigned approximateColor[4]{},borrowedGarment[4]{};
    if(model){
        neutralEye=unsigned(actor.character->neutralEye);
        for(unsigned side=0;side<4;++side)detailEye[side]=actor.character->detailedEyeSides[side];
#ifndef PRIMERA_WARDROBE_LEGACY_QA
        for(unsigned side=0;side<4;++side){
            approximateColor[side]=actor.character->approximateColorRoles[side];
            borrowedGarment[side]=actor.character->borrowedGarmentRoles[side];
        }
#endif
        backing=wardrobeOpaqueBacking(actor,received,targetIndex,native,role);
        if(wardrobeSeparateRow(role)){
            rowValid=1;
            for(unsigned side=0;side<4;++side){
                std::array<unsigned char,4096> bytes{};gagsNativeCell(*actor.character,role,side,bytes);
                atlas[side]=CharacterLayers::fingerprint32(bytes.data());
                if(side==native&&raw&&target&&raw->w==32&&raw->h==32)
                    mismatch=gagsNativePixelMismatch(bytes,raw->rgba.data(),target->color);
            }
        }
        if(kind!=K::Unknown){
            const auto& p=actor.character->garmentProfiles[unsigned(kind)];
            faces=unsigned(p.faces.size());geometry=gagsGeometryHash(p);
        }
        for(unsigned side=0;side<4;++side){
            std::array<unsigned char,4096> bytes{};gagsNativeRow(*actor.character,int(CharacterLayers::eyeRow),side,bytes);
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
                uint32_t v=0;memcpy(&v,bytes.data()+4*(y*32+x),4);
                if(y==6&&side==0&&x==14)eyes[0]=v;else if(y==6&&side==0&&x==16)eyes[1]=v;
                else if(y==6&&side==2&&x==18)eyes[2]=v;else if(y==6&&side==3&&x==13)eyes[3]=v;
                else if((v>>24)&&eyeQaPatchIndex(side,x,y)<0&&!faceQaMouthTexel(side,x,y))++otherEye;
            }
        }
    }
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%016llx\t%u\t%u\t%u\t%u",
        name.c_str(),native,unsigned(model),unsigned(reason),model?actor.character->facing:255,
        model?actor.character->regions:0,model?actor.character->roles:0,raw?unsigned(raw->characterHint.role):0,
        static_cast<unsigned long long>(raw?raw->hash:0),raw?raw->w:0,raw?raw->h:0,rowValid,mismatch);
    fprintf(report,"\t%016llx\t%016llx\t%016llx\t%016llx\t%u\t%016llx\t%08x\t%08x\t%08x\t%08x\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u",
        static_cast<unsigned long long>(atlas[0]),static_cast<unsigned long long>(atlas[1]),
        static_cast<unsigned long long>(atlas[2]),static_cast<unsigned long long>(atlas[3]),faces,
        static_cast<unsigned long long>(geometry),eyes[0],eyes[1],eyes[2],eyes[3],otherEye,backing.first,backing.second,approximateColor[0],approximateColor[1],approximateColor[2],approximateColor[3],
        borrowedGarment[0],borrowedGarment[1],borrowedGarment[2],borrowedGarment[3]);
    // Eye stylization is separate from actual native y6 material.
    fprintf(report,"\t%u\t%u\t%u\t%u\t%u\n",neutralEye,detailEye[0],detailEye[1],detailEye[2],detailEye[3]);fflush(report);
    bool borrowedTarget=false;
    for(unsigned mask:borrowedGarment)borrowedTarget|=(mask&CharacterLayers::bit(role))!=0;
    return model&&(!rowValid||mismatch==0||mismatch==~0u)&&!otherEye&&!backing.second&&
           !borrowedTarget&&actor.character->regions==126;
}
// Fast audit still exercises actual production draw geometry and native
// alpha-aware click rays for every observer octant, not only classify().
// It intentionally omits GPU framebuffer raster/readback and captures.
static unsigned projectWardrobeActor(const Sprite& actor,Camera& camera,bool& picked) {
    const auto* prev=activeCamera;activeCamera=&camera;
    Batch batch{actor.character?&actor.character->texture:(actor.viewAppearance?actor.viewAppearance:actor.appearance),{}};
    if(actor.character)drawCharacter(batch,actor,camera,false);else ::sprite(batch,actor,camera);
    AimHit hit{};float depth=1e30f;pickTriangles(batch,0,actor,camera,hit,depth);
    unsigned triangles=unsigned(batch.vertices.size()/3);
    if(actor.character&&actor.character->hasExtras){
        Batch extras{&actor.character->extras,{}};drawCharacterExtras(extras,actor,camera);
        pickTriangles(extras,0,actor,camera,hit,depth);triangles+=unsigned(extras.vertices.size()/3);
    }
    picked=hit.cid&&hit.cid==field<uint64_t>(actor.data,0xc);
    activeCamera=prev;return triangles;
}
