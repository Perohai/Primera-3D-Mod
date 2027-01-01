// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Actual hair fixture records production cache admission, actual atlas rows
// and emitted geometry. No hairstyle identity inferred from layer name.
static bool hairSeamQaCase(const std::string& name){return name.rfind("eyeqa-hair-",0)==0;}
static void writeHairSeamQa(FILE* report,const std::string& name,unsigned native,const Sprite& actor){
    unsigned compact=0,coffee=0,valid=0,faces=0,sides=0;uint64_t geometry=14695981039346656037ull,hashes[4]{};
    bool finite=true;
    auto hashWord=[&](uint32_t value){for(unsigned i=0;i<4;++i)geometry=(geometry^uint8_t(value>>(i*8)))*1099511628211ull;};
    auto hashFloat=[&](float v){finite&=std::isfinite(v);uint32_t bits=0;memcpy(&bits,&v,4);hashWord(bits);};
    if(actor.character){
        const auto& profile=actor.character->hairProfile;
        compact=profile.compactCut;coffee=profile.coffeehouse;valid=profile.valid();sides=profile.sides;
        for(unsigned side=0;side<4;++side){std::array<unsigned char,4096> rgba{};
            gagsNativeRow(*actor.character,CharacterLayers::row(CharacterLayers::Role::Hair),side,rgba);
            hashes[side]=CharacterLayers::fingerprint32(rgba.data());}
        CharacterHair::emit(profile,characterParts(actor.character->regions),[&](const CharacterModel::Face& face){
            ++faces;hashWord(unsigned(face.part));hashWord(unsigned(face.side));hashFloat(face.shade);
            for(unsigned i=0;i<4;++i){hashFloat(face.p[i].x);hashFloat(face.p[i].y);hashFloat(face.p[i].z);hashFloat(face.uv[i].u);hashFloat(face.uv[i].v);
                finite &= face.uv[i].u>=0&&face.uv[i].u<=1&&face.uv[i].v>=0&&face.uv[i].v<=1&&face.p[i].z>=0&&face.p[i].z<=48;}
        });
    }
    assert(finite&&faces<=4096&&!(coffee&&compact));
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%016llx\t%016llx\t%016llx\t%016llx\t%016llx\n",name.c_str(),native,unsigned(actor.character!=nullptr),valid,coffee,compact,sides,faces,geometry,hashes[0],hashes[1],hashes[2],hashes[3]);fflush(report);
}

static void checkHairSeamModes(IDirect3DDevice9* device, NativePixels pixels,
                               const std::vector<Sprite>& received,const Sprite& actor) {
    assert(actor.character&&(actor.character->hairProfile.coffeehouse||actor.character->hairProfile.compactCut));
    const auto original=actor.appearance->rgba;
    const bool wasEnabled=enabled.load(),wasModel=modelPreference().active.load();
    modelPreference().active=false;
    auto f9=received;assembleAppearances(device,nullptr,pixels,f9,0,20,0);
    assert(!f9.front().character&&f9.front().appearance->rgba==original);
    modelPreference().active=true;enabled=false;
    auto f8=received;assembleAppearances(device,nullptr,pixels,f8,0,20,0);
    assert(!f8.front().character&&f8.front().appearance->rgba==original);
    enabled=wasEnabled;modelPreference().active=wasModel;
    puts("Hair exact model fixture: F9/F8 old native appearance unchanged");
}
