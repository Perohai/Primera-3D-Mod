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
#ifdef PRIMERA_COLOR_RECIPES
// The generic mannequin intentionally flushes all caches between cases. Gather
// pinned samples, then exercise the *production* memo in ONE call with no flush.
// This is strictly test-only; no item name, actor history or inventory reaches
// the matcher. Preserve the fixture's normal cache while running the trace.
static void checkGagsMaterialCacheTrace(const std::string& name,unsigned native,const Texture& raw) {
    using F=std::array<unsigned char,4096>;
    static std::array<std::array<F,4>,2> actor{};
    static unsigned seen[2]{};
    static F positive{};static bool havePositive=false,done=false;
    if(done||raw.w!=32||raw.h!=32||raw.rgba.size()!=4096||native>=4)return;
    if(name.rfind("gags-shoes-mat-sneakers-m-blue-l",0)==0&&native==0) {
        std::copy(raw.rgba.begin(),raw.rgba.end(),positive.begin());havePositive=true;return;
    }
    const int who=name.rfind("gags-outer-mat-labcoat-m-back-a-l",0)==0?0:
                  name.rfind("gags-outer-mat-labcoat-m-back-b-l",0)==0?1:-1;
    if(who<0)return;
    std::copy(raw.rgba.begin(),raw.rgba.end(),actor[who][native].begin());seen[who]|=1u<<native;
    if(seen[0]!=15||seen[1]!=15)return;
    assert(havePositive);done=true;
    unsigned delta=0;
    for(unsigned d=0;d<4;++d) {
        if(d==1) {
            for(unsigned i=0;i<1024;++i)delta+=memcmp(actor[0][d].data()+4*i,actor[1][d].data()+4*i,4)!=0;
        } else assert(actor[0][d]==actor[1][d]);
    }
    assert(delta==24);
    decltype(characterPresetMemo) normal;normal.swap(characterPresetMemo);
    const auto hash=[](const F& f){return CharacterLayers::fingerprint32(f.data());};
    auto sample=[&](const F& f,uint64_t key,bool expectHit,bool forbiddenRear,bool expectPositive=false) {
        Texture t;t.w=t.h=32;t.hash=key;t.rgba.assign(f.begin(),f.end());
        const auto it=characterPresetMemo.find(key);
        assert((it!=characterPresetMemo.end()&&it->second.rgba==f)==expectHit);
        const auto ref=CharacterPresets::match(f.data(),32,32);
        auto m=characterPreset(t); // checks *full* received bytes even after hash hit
        assert((bool(ref)==bool(m))&&m.status==ref.status&&m.role==ref.role&&m.cut==ref.cut&&
               m.group==ref.group&&m.mask==ref.mask&&m.colors==ref.colors&&m.colorRecipe==ref.colorRecipe&&
               m.materialSides==ref.materialSides&&m.boundedFit==ref.boundedFit&&
               m.approximateOpacitySides==ref.approximateOpacitySides&&m.candidate==ref.candidate);
        assert(characterPresetMemo.at(key).rgba==f);
        if(expectPositive)assert(m&&m.colorRecipe);
        if(forbiddenRear) {
            F hidden{};assert(!(m.materialSides&2u)&&!CharacterPresets::knownMaterialSide(m,1,hidden.data()));
            assert(!CharacterPresets::alternate(m,1,hidden.data()));
        }
    };
    sample(actor[0][1],hash(actor[0][1]),false,false); // A back
    sample(actor[0][0],hash(actor[0][0]),false,true);  // A front
    sample(actor[1][1],hash(actor[1][1]),false,false); // B has different rear dye
    sample(actor[1][0],hash(actor[1][0]),true,true);   // identical front: real memo hit
    sample(actor[0][1],hash(actor[0][1]),true,false);  // restore A
    const auto forced=hash(positive);
    sample(positive,forced,false,false,true);
    sample(actor[1][0],forced,false,true);             // adversarial same key, different bytes
    sample(actor[0][0],forced,true,true);              // valid hit, still no rear colour
    sample(positive,forced,false,false,true);          // restore positive, not cached rejection
    normal.swap(characterPresetMemo);
    puts("GAGS MATCACHE PASS: production A/B/A; identical-front hit, rear dye hidden; hash collision and positive restore");
}
#endif
#ifdef PRIMERA_COLOR_RECIPES
// Stage-2 independent shared-cache trace with the actual four-channel
// buttondown_slacks. North is identical for A/B but the other three views
// differ in one buckle texel. Do NOT infer that slot from an actor's history.
static void checkBartenderCacheTrace(const std::string& name,unsigned native,const Texture& raw) {
    using F=std::array<unsigned char,4096>;
    static std::array<std::array<F,4>,2> art{};
    static unsigned got[2]{};
    static bool done=false;
    if(done||native>=4||raw.w!=32||raw.h!=32||raw.rgba.size()!=4096)return;
    const int who=name.rfind("gags-uniform-mat-bartender-m-uniform-buckle-a-l",0)==0?0:
                  name.rfind("gags-uniform-mat-bartender-m-uniform-buckle-b-l",0)==0?1:-1;
    if(who<0)return;
    std::copy(raw.rgba.begin(),raw.rgba.end(),art[who][native].begin());got[who]|=1u<<native;
    if(got[0]!=15||got[1]!=15)return;
    done=true;
    for(unsigned side=0;side<4;++side) {
        unsigned difference=0;
        for(unsigned i=0;i<1024;++i)difference+=memcmp(art[0][side].data()+4*i,art[1][side].data()+4*i,4)!=0;
        assert(difference==(side==1?0u:1u));
    }
    decltype(characterPresetMemo) saved;saved.swap(characterPresetMemo);
    const auto hash=[](const F& raw){return CharacterLayers::fingerprint32(raw.data());};
    auto sample=[&](unsigned who,unsigned d,uint64_t key,bool hit) {
        const auto& f=art[who][d];Texture t;t.w=t.h=32;t.hash=key;t.rgba.assign(f.begin(),f.end());
        const auto prev=characterPresetMemo.find(key);
        assert((prev!=characterPresetMemo.end()&&prev->second.rgba==f)==hit);
        const auto m=characterPreset(t);
        assert(characterPresetMemo.at(key).rgba==f);
        const auto ref=CharacterPresets::match(f.data(),32,32);
        assert(bool(m)==bool(ref)&&m.status==ref.status&&m.role==ref.role&&m.cut==ref.cut&&
               m.group==ref.group&&m.mask==ref.mask&&m.colors==ref.colors&&
               m.colorRecipe==ref.colorRecipe&&m.materialSides==ref.materialSides);
        if(d==1) {
            assert(!m&&!(m.materialSides&13u));
            F out{};
            for(unsigned side:{0u,2u,3u}) {
                assert(!CharacterPresets::knownMaterialSide(m,side,out.data()));
                assert(!CharacterPresets::alternate(m,side,out.data()));
            }
        } else {
            assert(m&&m.colorRecipe);
            for(unsigned side=0;side<4;++side) {
                F out{};
                assert(CharacterPresets::alternate(m,side,out.data())&&out==art[who][side]);
            }
        }
    };
    sample(0,0,hash(art[0][0]),false);
    sample(0,1,hash(art[0][1]),false);
    sample(1,0,hash(art[1][0]),false);
    sample(1,1,hash(art[1][1]),true);
    sample(0,0,hash(art[0][0]),true);
    const auto force=hash(art[0][0]);
    sample(1,1,force,false); // identical key cannot authorize hidden buckle
    sample(0,1,force,true);
    sample(1,0,force,false);
    sample(1,0,force,true);
    saved.swap(characterPresetMemo);
    puts("BARTENDER MATCACHE PASS: exact buckle A/B/A; north shared hit; full-byte forced collision");
}
#endif
// The stage-2 core fixture appends literal native shoes/vest after hands.
// GAGS evidence below measures Uniform; independently read the other two
// GPU rows on accepted bodies, so merely claiming their role bits is not
// enough. All three layers are white-tinted at receipt.
static void checkBartenderCoreGear(const std::string& name,unsigned native,const Sprite& actor) {
    if(name.rfind("gags-uniform-mat-bartender-",0)!=0||name.find("-core-")==std::string::npos||
       !actor.character)return;
    using R=CharacterLayers::Role;
    assert(mannequinPixels.size()>=3);
    const R roles[]={R::Shoes,R::Outer};
    for(unsigned i=0;i<2;++i) {
        const auto role=roles[i];
        const auto& raw=mannequinPixels[mannequinPixels.size()-2+i].rgba;
        assert(raw.size()==4096&&(actor.character->roles&CharacterLayers::bit(role)));
        assert(!actor.character->garmentProfiles[unsigned(gagsKind(role))].faces.empty());
        std::array<unsigned char,4096> received{};
        gagsNativeCell(*actor.character,role,native,received);
        assert(!gagsNativePixelMismatch(received,raw.data(),0xffffffffu));
    }
    printf("BARTENDER CORE ATLAS PASS: %s\n",name.c_str());
}
#ifdef PRIMERA_COLOR_RIVALS
// Stage-3 fit consensus: two native female source fits have identical S
// and N pixels but different E/W coverage. A shared front cache entry
// must not give either actor the other's unknown silhouette. Exercise the
// real memo, plus a deliberately coincident key from a proved raw skirt.
static void checkFemaleFitCacheTrace(const std::string& name,unsigned native,const Texture& raw) {
    using F=std::array<unsigned char,4096>;
    static std::array<std::array<F,4>,2> art{};
    static F positive{};
    static unsigned got[2]{};
    static bool havePositive=false,done=false;
    if(done||raw.w!=32||raw.h!=32||raw.rgba.size()!=4096||native>=4)return;
    if(name.rfind("gags-uniform-fit3-skirt-m-canonical-blue-l",0)==0&&native==0) {
        std::copy(raw.rgba.begin(),raw.rgba.end(),positive.begin());havePositive=true;
    }
    const int who=name.rfind("gags-uniform-fit3-jumpsuit-f-canonical-blue-l",0)==0?0:
                  name.rfind("gags-uniform-fit3-jumpsuit-f-female_no_breasts-blue-l",0)==0?1:-1;
    if(who>=0) {
        std::copy(raw.rgba.begin(),raw.rgba.end(),art[who][native].begin());got[who]|=1u<<native;
    }
    if(!havePositive||got[0]!=15||got[1]!=15)return;
    done=true;
    assert(art[0][0]==art[1][0]&&art[0][1]==art[1][1]&&art[0][2]!=art[1][2]&&art[0][3]!=art[1][3]);
    decltype(characterPresetMemo) saved;saved.swap(characterPresetMemo);
    const auto hash=[](const F& raw){return CharacterLayers::fingerprint32(raw.data());};
    auto sample=[&](const F& f,uint64_t key,bool hit,bool skirt) {
        Texture t;t.w=t.h=32;t.hash=key;t.rgba.assign(f.begin(),f.end());
        const auto prev=characterPresetMemo.find(key);
        assert((prev!=characterPresetMemo.end()&&prev->second.rgba==f)==hit);
        const auto m=characterPreset(t),ref=CharacterPresets::match(f.data(),32,32);
        assert(bool(m)==bool(ref)&&m.status==ref.status&&m.cut==ref.cut&&m.role==ref.role&&
               m.group==ref.group&&m.mask==ref.mask&&m.colors==ref.colors&&
               m.colorRecipe==ref.colorRecipe&&m.materialSides==ref.materialSides);
        assert(characterPresetMemo.at(key).rgba==f);
        if(skirt) {
            assert(m&&m.colorRecipe&&m.cut==CharacterPresets::Cut::Skirt);
            F out{};assert(CharacterPresets::alternate(m,0,out.data())&&out==positive);
        } else {
            assert(!m&&m.colorRecipe&&m.materialSides==3);
            F out{};
            for(unsigned side=0;side<4;++side) {
                bool known=CharacterPresets::knownMaterialSide(m,side,out.data());
                assert(known==(side<2));
                if(known)assert(out==art[0][side]&&out==art[1][side]);
                assert(!CharacterPresets::alternate(m,side,out.data()));
            }
        }
    };
    sample(art[0][0],hash(art[0][0]),false,false);
    sample(art[1][0],hash(art[1][0]),true,false);
    sample(art[0][1],hash(art[0][1]),false,false);
    sample(art[1][1],hash(art[1][1]),true,false);
    sample(art[0][0],hash(art[0][0]),true,false);
    const auto force=hash(positive);
    sample(positive,force,false,true);
    sample(art[0][0],force,false,false);
    sample(art[1][0],force,true,false);
    sample(positive,force,false,true);
    saved.swap(characterPresetMemo);
    puts("FIT MATCACHE PASS: shared S/N exact; divergent E/W withheld; full-byte collision/restoration");
}
#endif
#ifdef PRIMERA_COLOR_RECIPES
// General schema-driven fixture memo gate. A separate map survives the
// mannequin's between-case cleanup; inside each receipt it is swapped into
// the REAL production memo and restored afterwards. Works with arbitrary
// fixture chunks; no cache hits are invented across separate executables.
static void checkRecipeMatrixMemo(const std::string& name,const Texture& raw) {
    const auto recipe=name.find("-recipe");
    const bool recipeReceipt=recipe!=std::string::npos&&recipe+7<name.size()&&
                             name[recipe+7]>='0'&&name[recipe+7]<='9';
    if(!recipeReceipt&&name.find("-resid5-")==std::string::npos&&name.find("-mixed6-")==std::string::npos)return;
    if(raw.w!=32||raw.h!=32||raw.rgba.size()!=4096)return;
    using F=std::array<unsigned char,4096>;
    static decltype(characterPresetMemo) trace;
    static F first{};
    static uint64_t firstKey=0;
    static bool haveFirst=false,collisionDone=false;
    F current{};std::copy(raw.rgba.begin(),raw.rgba.end(),current.begin());
    trace.swap(characterPresetMemo);
    auto checked=[&](const F& bytes,uint64_t key) {
        Texture t;t.w=t.h=32;t.hash=key;t.rgba.assign(bytes.begin(),bytes.end());
        const auto was=characterPresetMemo.find(key);
        const bool hit=was!=characterPresetMemo.end()&&was->second.rgba==bytes;
        const auto a=characterPreset(t),b=CharacterPresets::match(bytes.data(),32,32);
        assert(bool(a)==bool(b)&&a.role==b.role&&a.cut==b.cut&&a.mask==b.mask&&a.group==b.group&&
               a.status==b.status&&a.colors==b.colors&&a.candidate==b.candidate&&a.colorRecipe==b.colorRecipe&&
               a.materialSides==b.materialSides&&a.boundedFit==b.boundedFit&&
               a.approximateOpacitySides==b.approximateOpacitySides);
        assert(characterPresetMemo.at(key).rgba==bytes&&characterPresetMemo.size()<=128);
        return hit;
    };
    const bool hit=checked(current,raw.hash);
    bool testedCollision=false;
    if(!haveFirst) {first=current;firstKey=raw.hash;haveFirst=true;}
    else if(!collisionDone&&first!=current) {
        // Retain the real first sample at a known key, then deliberately
        // substitute a different source under that same key. Reject stale
        // material even when shape or match status happens to be identical.
        checked(first,firstKey);
        assert(!checked(current,firstKey));
        assert(!checked(first,firstKey));
        assert(checked(first,firstKey));
        collisionDone=true;testedCollision=true;
    }
    trace.swap(characterPresetMemo);
    printf("RECIPE MATCACHE PASS: %s hit=%u collision=%u\n",name.c_str(),unsigned(hit),unsigned(testedCollision));
}
#endif
static void writeGagsEvidence(FILE* table,const std::string& name,unsigned native,
                            const Sprite& actor,const Sprite& target,const Texture& raw) {
    if(!table)return;
#ifdef PRIMERA_COLOR_RECIPES
    checkGagsMaterialCacheTrace(name,native,raw);
    checkBartenderCacheTrace(name,native,raw);
    checkRecipeMatrixMemo(name,raw);
#endif
    checkBartenderCoreGear(name,native,actor);
#ifdef PRIMERA_COLOR_RIVALS
    checkFemaleFitCacheTrace(name,native,raw);
#endif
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
