// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Evidence for independent real GAGS mannequin inputs. This checks actual
// production atlas upload, not merely the palette matcher or a copied sprite.
static bool gagsCase(const std::string& name) { return name.rfind("gags-",0)==0; }
static unsigned gagsTarget(const std::string& name) {
    const size_t p=name.rfind("-l");
    assert(p!=std::string::npos&&p+6==name.size()&&name[p+2]>='0'&&name[p+2]<='9'&&name[p+3]>='0'&&name[p+3]<='9');
    return unsigned(name[p+2]-'0')*10+unsigned(name[p+3]-'0');
}
static CharacterLayers::Role gagsRole(const std::string& name) {
    using R=CharacterLayers::Role;
    if(name.rfind("gags-uniform-",0)==0)return R::Uniform;
    if(name.rfind("gags-outer-",0)==0)return R::Outer;
    if(name.rfind("gags-shoes-",0)==0)return R::Shoes;
    if(name.rfind("gags-gloves-",0)==0)return R::Gloves;
    return R::Overlay;
}
static CharacterClothing::Kind gagsKind(CharacterLayers::Role role) {
    using R=CharacterLayers::Role;using K=CharacterClothing::Kind;
    switch(role){
    case R::Uniform:return K::Uniform;
    case R::Outer:return K::Outer;
    case R::Shoes:return K::Shoes;
    case R::Gloves:return K::Gloves;
    default:return K::Unknown;
    }
}
static void gagsNativeRow(const CharacterAppearance& model,int row,
                           unsigned side,std::array<unsigned char,4096>& out) {
    assert(row>=0&&side<4&&model.texture.gpu&&model.texture.w==CharacterLayers::width&&
           model.texture.h==CharacterLayers::height);
    D3DLOCKED_RECT lock{};
    assert(SUCCEEDED(model.texture.gpu->LockRect(0,&lock,nullptr,D3DLOCK_READONLY)));
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        const auto* src=static_cast<const unsigned char*>(lock.pBits)+(unsigned(row)*32+y)*lock.Pitch+
                        (side*32+x)*4;
        auto* dst=out.data()+(y*32+x)*4;
        dst[0]=src[2];dst[1]=src[1];dst[2]=src[0];dst[3]=src[3];
    }
    assert(SUCCEEDED(model.texture.gpu->UnlockRect(0)));
}
static void gagsNativeCell(const CharacterAppearance& model,CharacterLayers::Role role,
                           unsigned side,std::array<unsigned char,4096>& out) {
    gagsNativeRow(model,CharacterLayers::row(role),side,out);
}
#ifndef PRIMERA_GAGS_LEGACY_QA
// Independent source-space overlap check from received native body/garment
// RGBA, not a geometry/profile coverage guess. The worn outer layer occurs
// after all body parts. Verify opaque material backing in every true overlap
// of the final visible region, never require a hidden/blank body texel.
static void checkGagsOpaqueBacking(const Sprite& actor,const std::vector<Sprite>& received,
        unsigned target,unsigned side,CharacterLayers::Role role) {
    using namespace CharacterLayers;
    if(role!=Role::Outer || !(actor.character->presetRoles&bit(role)))return;
    std::array<Region,1024> owner{};
    for(unsigned i=0;i<target;++i){
        const auto& bytes=mannequinPixels[i].rgba;
        if(bytes.size()!=4096)continue;
        const auto hint=classify(fingerprint32(bytes.data()),32,32);
        if(hint.role!=Role::Body)continue;
        assert(received[i].color>>24==255);
        for(unsigned j=0;j<1024;++j)if(bytes[j*4+3]==255)owner[j]=hint.region;
    }
    unsigned proven=0;
    const auto tint=received[target].color;
    const auto& fabric=mannequinPixels[target].rgba;
    for(unsigned r=1;r<=regionCount;++r){
        std::array<unsigned char,4096> cell{};
        gagsNativeRow(*actor.character,int(bodyRow(Region(r))),side,cell);
        for(unsigned j=0;j<1024;++j){
            if(owner[j]!=Region(r)||(r==unsigned(Region::Head)&&j/32<9)||fabric[j*4+3]!=255)continue;
            ++proven;
            for(unsigned c=0;c<4;++c){
                const unsigned wanted=(unsigned(fabric[j*4+c])*((tint>>(8*c))&255)+127)/255;
                assert(cell[j*4+c]==wanted);
            }
        }
    }
    assert(proven>0);
}
#endif
static uint64_t gagsGeometryHash(const CharacterClothing::Profile& profile) {
    uint64_t hash=14695981039346656037ull;
    auto addFloat=[&](float value){
        uint32_t bits=0;memcpy(&bits,&value,4);hash=mixHash(hash,bits);
    };
    for(const auto& f:profile.faces){
        hash=mixHash(hash,unsigned(f.part));hash=mixHash(hash,unsigned(f.side));
        for(unsigned j=0;j<4;++j){
            addFloat(f.p[j].x);addFloat(f.p[j].y);addFloat(f.p[j].z);
            addFloat(f.uv[j].u);addFloat(f.uv[j].v);
        }
        addFloat(f.shade);
    }
    return hash;
}
// Compare every visible/native alpha+color byte. Straight-alpha source with
// one layer, raw GAGS tint before here, and optional native display tint.
// Half-up atlas conversion (not the earlier floor GAGS source product).
static unsigned gagsNativePixelMismatch(const std::array<unsigned char,4096>& cell,
                                     const unsigned char* source,DWORD tint,const float* matrix=nullptr) {
    unsigned mismatch=0;
    for(unsigned i=0;i<1024;++i){
        unsigned char expected[4]{};
        const auto* src=source+i*4;const auto* dst=cell.data()+i*4;
        for(unsigned c=0;c<4;++c){
            float value=src[c]/255.f;
            if(matrix){
                value=matrix[16+c];
                for(unsigned j=0;j<4;++j)value+=(src[j]/255.f)*matrix[j*4+c];
            }
            value=std::clamp(value,0.f,1.f)*float((tint>>(c*8))&255)/255.f;
            expected[c]=static_cast<unsigned char>(255.f*value+.5f);
        }
        bool same=expected[3]==dst[3];
        if(expected[3])for(unsigned c=0;c<3;++c)same &= expected[c]==dst[c];
        mismatch+=!same;
    }
    return mismatch;
}
static void writeGagsEvidence(FILE* table,const std::string& name,unsigned native,
                            const Sprite& actor,const Sprite& target,const Texture& raw) {
    if(!table)return;
    using R=CharacterLayers::Role;using K=CharacterClothing::Kind;
    const R role=gagsRole(name);const K kind=gagsKind(role);
    unsigned status=0,candidate=0,mask=0,matchCut=0,matchRole=0,presetRoles=0,cut=0,faces=0,mismatch=~0u;
    uint64_t geometry=0,alt[4]{},atlas[4]{};
#ifndef PRIMERA_GAGS_LEGACY_QA
    const auto proof=CharacterPresets::match(raw.rgba.data(),raw.w,raw.h);
    status=unsigned(proof.status);candidate=unsigned(proof.candidate);mask=proof.mask;
    matchCut=unsigned(proof.cut);matchRole=proof.role;
    if(proof){
        for(unsigned side=0;side<4;++side){
            std::array<unsigned char,4096> bytes{};
            assert(CharacterPresets::alternate(proof,side,bytes.data()));
            alt[side]=CharacterLayers::fingerprint32(bytes.data());
        }
    }
    assert(characterPresetMemo.size()<=128);
#endif
    if(actor.character&&kind!=K::Unknown){
        const auto& profile=actor.character->garmentProfiles[unsigned(kind)];
#ifndef PRIMERA_GAGS_LEGACY_QA
        presetRoles=actor.character->presetRoles;cut=unsigned(profile.cut);
        if(presetRoles&CharacterLayers::bit(role)){
            const auto it=characterPresetMemo.find(raw.hash);
            assert(it!=characterPresetMemo.end()&&it->second.match);
            assert(std::equal(raw.rgba.begin(),raw.rgba.end(),it->second.rgba.begin()));
        }
#endif
        faces=unsigned(profile.faces.size());geometry=gagsGeometryHash(profile);
        for(unsigned side=0;side<4;++side){
            std::array<unsigned char,4096> bytes{};
            gagsNativeCell(*actor.character,role,side,bytes);
            atlas[side]=CharacterLayers::fingerprint32(bytes.data());
            if(side==native)mismatch=gagsNativePixelMismatch(bytes,raw.rgba.data(),target.color);
        }
    }
    fprintf(table,"%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%016llx\t%016llx\t%u",
            name.c_str(),native,unsigned(raw.characterHint.role),unsigned(actor.character!=nullptr),
            status,candidate,mask,matchRole,matchCut,presetRoles,cut,
            static_cast<unsigned long long>(raw.hash),static_cast<unsigned long long>(geometry),faces);
    fprintf(table,"\t%u\t%016llx\t%016llx\t%016llx\t%016llx",
            mismatch,static_cast<unsigned long long>(alt[0]),static_cast<unsigned long long>(alt[1]),
            static_cast<unsigned long long>(alt[2]),static_cast<unsigned long long>(alt[3]));
    fprintf(table,"\t%016llx\t%016llx\t%016llx\t%016llx\n",
            static_cast<unsigned long long>(atlas[0]),static_cast<unsigned long long>(atlas[1]),
            static_cast<unsigned long long>(atlas[2]),static_cast<unsigned long long>(atlas[3]));
    fflush(table);
}
#ifndef PRIMERA_GAGS_LEGACY_QA
// Exercise the native matrix and F8/F9, without game, after capturing a real
// positively admitted raw GAGS case. No assumption about its inventory type.
static void checkGagsModeTransitions(IDirect3DDevice9* device,NativePixels pixels,
        const std::vector<Sprite>& received,unsigned layerIndex,unsigned native,
        CharacterLayers::Role role,const Sprite& actor,const Texture& raw) {
    assert(actor.character&&actor.character->presetRoles&CharacterLayers::bit(role));
    const auto originalRgba=actor.appearance->rgba;
    modelPreference().active=false;
    auto f9=received;assembleAppearances(device,nullptr,pixels,f9,0,20,0);
    assert(!f9.front().character&&f9.front().appearance->rgba==originalRgba);
    modelPreference().active=true;enabled=false;
    auto f8=received;assembleAppearances(device,nullptr,pixels,f8,0,20,0);
    assert(!f8.front().character&&f8.front().appearance->rgba==originalRgba);
    enabled=true;

    float matrix[20]{};matrix[0]=.5f;matrix[5]=.75f;matrix[10]=.25f;matrix[15]=1.f;
    const float* transform=matrix;
    std::array<unsigned char,stride> icon{};
    memcpy(icon.data(),received[layerIndex].data,stride);
    memcpy(icon.data()+0xa4,&transform,sizeof(transform));
    auto withMatrix=received;withMatrix[layerIndex].data=icon.data();
    assembleAppearances(device,nullptr,pixels,withMatrix,0,20,0);
    auto* model=withMatrix.front().character;
    assert(model&&model->presetRoles&CharacterLayers::bit(role));
    std::array<unsigned char,4096> cell{};
    gagsNativeCell(*model,role,native,cell);
    assert(!gagsNativePixelMismatch(cell,raw.rgba.data(),received[layerIndex].color,matrix));
    matrix[15]=.5f; // alpha-changing transform must remain native.
    auto faded=received;faded[layerIndex].data=icon.data();
    assembleAppearances(device,nullptr,pixels,faded,0,20,0);
    assert(!faded.front().character);
    puts("GAGS actual fixture: opaque RGB matrix once, alpha-changing native fallback, F8/F9 native appearance OK");
}
#endif
