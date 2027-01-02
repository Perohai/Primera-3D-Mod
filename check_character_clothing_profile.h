// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_clothing.h"
#include "character_presets.h"
#include "local_character_pose.h"
#include <cmath>
#include <stdexcept>

// Portable tests use composed native-sized alpha rows; they test the same
// cache-time profile and draw-time face paths as the live renderer.
using ShortSkirtSourceFrames = std::array<std::array<unsigned char,4096>,4>;
inline void checkCharacterClothingProfile(const std::vector<ShortSkirtSourceFrames>& additionalShortSkirts={}) {
    using namespace CharacterModel;
    using namespace CharacterLayers;
    using namespace CharacterClothing;
    auto require=[](bool b,const char *why){if(!b)throw std::runtime_error(why);};
    auto make=[](Role role) {
        Atlas a;a.rgba.resize(size_t(width)*height*4);
        a.roles=bit(role);
        return a;
    };
    auto set=[](Atlas &a,Role role,unsigned side,unsigned y,unsigned x,unsigned alpha=255) {
        auto p=a.rgba.data()+((size_t(row(role))*32+y)*width+side*32+x)*4;
        p[0]=55;p[1]=71;p[2]=87;p[3]=static_cast<unsigned char>(alpha);
    };
    auto validFace=[&](const Face& f) {
        for(unsigned i=0;i<4;++i){
            const auto p=f.p[i];const auto uv=f.uv[i];
            require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z),"clothing profile position invalid");
            require(uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,"clothing profile UV out of bounds");
        }
        auto area=[&](unsigned a,unsigned b,unsigned c){
            Point x{f.p[b].x-f.p[a].x,f.p[b].y-f.p[a].y,f.p[b].z-f.p[a].z};
            Point y{f.p[c].x-f.p[a].x,f.p[c].y-f.p[a].y,f.p[c].z-f.p[a].z};
            Point z{x.y*y.z-x.z*y.y,x.z*y.x-x.x*y.z,x.x*y.y-x.y*y.x};
            return z.x*z.x+z.y*z.y+z.z*z.z;
        };
        require(area(0,1,2)>1e-9f&&area(0,2,3)>1e-9f,"degenerate clothing profile face");
    };
    // Exact UV triangle/texel-cell intersection (including the deliberate
    // constant-row line UVs of source-shaped clothing), not merely a
    // bounding rectangle that could hide an omitted corner/pigment.
    auto sourceTexel=[](const Face&f,unsigned d,unsigned x,unsigned y) {
        if(atlasColumn(f.side)!=d)return false;
        constexpr unsigned triangles[][3]={{0,1,2},{0,2,3}};
        for(const auto &tri:triangles) {
            std::vector<UV> poly;
            for(unsigned i:tri)poly.push_back({f.uv[i].u*32.f,f.uv[i].v*32.f});
            for(unsigned edge=0;edge<4&&!poly.empty();++edge) {
                const bool u=edge<2, lower=(edge&1u)==0;
                const float limit=u?float(x)+ (lower?.00001f:.99999f):
                                    float(y)+ (lower?.00001f:.99999f);
                auto dist=[&](UV q){const float v=u?q.u:q.v;return lower?v-limit:limit-v;};
                std::vector<UV> clipped;UV prev=poly.back();float pd=dist(prev);
                for(const auto q:poly) {
                    const float qd=dist(q);
                    if((pd>=0)!=(qd>=0)) {
                        const float f=pd/(pd-qd);
                        clipped.push_back({prev.u+(q.u-prev.u)*f,prev.v+(q.v-prev.v)*f});
                    }
                    if(qd>=0)clipped.push_back(q);
                    prev=q;pd=qd;
                }
                poly.swap(clipped);
            }
            if(!poly.empty())return true;
        }
        return false;
    };
    auto a=make(Role::Headwear);
    // Exactly one tiny fin from every native direction; unlike the legacy
    // rectangular UV crown, this must not stretch a single texel into a cap.
    set(a,Role::Headwear,0,1,11);set(a,Role::Headwear,1,1,19);
    set(a,Role::Headwear,2,1,13);set(a,Role::Headwear,3,1,17);
    for(unsigned side=0;side<4;++side)for(unsigned y=2;y<11;++y)
        for(unsigned x=11;x<21;++x)set(a,Role::Headwear,side,y,x);
    const auto h=profile(Kind::Headwear,a);
    require(h.valid&&h.supported&&h.sides==15&&h.top==1&&h.bottom==11,"headwear contour failed");
    unsigned finFaces=0,full=0;
    emit(Kind::Headwear,h,allParts,[&](const Face& f) {
        ++full;validFace(f);
        float lo=100.f,hi=-100.f;
        bool fin=true;
        for(const auto&p:f.p){lo=std::min(lo,p.x);hi=std::max(hi,p.x);fin&=p.z>=31.27f;}
        if(fin){++finFaces;require(hi-lo<=.9f,"single helmet fin was stretched");}
    });
    require(finFaces==5&&full==h.faces.size()&&full<150,"crown fin/cache geometry invalid");
    unsigned visible=0;
    emit(Kind::Headwear,h,lowerBody,[&](const Face&){++visible;});
    require(visible==0,"headwear emitted into local eyes");
    set(a,Role::Headwear,0,30,15);
    require(!profile(Kind::Headwear,a).supported,"detached long costume must stay native");

    // Exact rear controls need actual N/E/W support: a few ambiguous front
    // clasp pixels are insufficient to synthesize a visible backpack.
    a=make(Role::Control);set(a,Role::Control,0,10,12);set(a,Role::Control,0,10,18);
    require(!profile(Kind::Control,a).supported,"front clasps invented rear control");
    for(unsigned y=10;y<22;++y){
        for(unsigned x=11;x<20;++x)set(a,Role::Control,1,y,x);
        for(unsigned x=7;x<13;++x)set(a,Role::Control,2,y,x);
        for(unsigned x=19;x<25;++x)set(a,Role::Control,3,y,x);
    }
    const auto c=profile(Kind::Control,a);
    require(c.valid&&c.supported&&c.faces.size()>20&&c.faces.size()<80,"backpack contour missing");
    bool attached=false,back=false;
    emit(Kind::Control,c,allParts,[&](const Face& f){
        validFace(f);require(f.part==Part::Torso,"control placed on wrong anatomy");
        for(auto p:f.p){require(p.z<24.f&&p.z>10.f,"control protruded beyond torso");back|=p.y<-3.f;attached|=p.y>=-2.8f&&p.y<0.f;}
    });
    require(back&&attached,"rear control not attached");
    emit(Kind::Control,c,lowerBody,[&](const Face&){++visible;});
    require(visible==0,"control emitted into local lower mask");

    // Fit only when every observed native skin pixel of that region row
    // is covered by exact opaque material; keep partial and guessed views.
    a=make(Role::Outer);
    const auto arm=unsigned(Region::LeftArm)-1;
    for(unsigned x=20;x<=22;++x)set(a,Role::Outer,0,12,x);
    a.bodySupport[arm][0][12]=(uint32_t(7)<<20);
    auto q=profile(Kind::Outer,a);
    CharacterClothing::detail::Range fit{};
    require(CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit)&&
        fit.lo==20.5f&&fit.hi==22.5f,"fully covered sleeve row not fitted");
    require(!q.faces.empty(),"ordinary cached clothing missing");
    for(auto &f:q.faces)validFace(f);
    a.bodySupport[arm][0][12]|=(uint32_t(1)<<23);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"visible bare skin stretched");
    a.bodySupport[arm][0][12]=(uint32_t(7)<<20);
    a.approximateRoles[0]=bit(Role::Outer);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"guessed directional UV fitted");
    a.approximateRoles[0]=0;
    a.approximateOpacityRoles[0]=bit(Role::Outer);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit)&&
        q.opaque[0][12]&(uint32_t(1)<<22),"bounded cover was used as exact fit or lost opaque union");
    a.approximateOpacityRoles[0]=0;
    set(a,Role::Outer,0,12,22,254);
    q=profile(Kind::Outer,a);
    require(!CharacterClothing::detail::fittedRange(q,Part::UpperArmL,Side::Front,12,fit),"fractional alpha counted as full opacity");

    // Neutral shared cuts use the same alpha/material projection for every
    // actual colour of their positively identified source. Do not bake RGB
    // into the geometry or mutate the already composed atlas.
    using Cut=CharacterPresets::Cut;
    a=make(Role::Uniform);
    for(unsigned side=0;side<4;++side)for(unsigned y=11;y<22;++y)
        for(unsigned x=8;x<24;++x)
            if(x!=15 || y!=15)set(a,Role::Uniform,side,y,x);
    const auto original=a.rgba;
    const auto generic=profile(Kind::Uniform,a);
    const auto tee=profile(Kind::Uniform,a,Cut::Tee);
    require(tee.valid&&tee.supported&&tee.cut==Cut::Tee&&!tee.faces.empty(),"positive tee preset missing");
    require(tee.faces.size()<generic.faces.size(),"cropped cut did not omit unused topology");
    require(a.rgba==original,"preset modified native atlas colours/alpha");
    for(const auto &f:tee.faces){
        validFace(f);
        require(f.part!=Part::ThighL&&f.part!=Part::ThighR&&f.part!=Part::ShinL&&f.part!=Part::ShinR,
            "tee preset drew trousers");
    }
    for(size_t i=0;i<a.rgba.size();i+=4)if(a.rgba[i+3]){
        a.rgba[i]=190;a.rgba[i+1]=43;a.rgba[i+2]=225;
    }
    const auto recoloured=profile(Kind::Uniform,a,Cut::Tee);
    require(recoloured.faces.size()==tee.faces.size(),"same alpha recolour changed face count");
    for(size_t i=0;i<tee.faces.size();++i){
        const auto &x=tee.faces[i],&y=recoloured.faces[i];
        require(x.part==y.part&&x.side==y.side&&x.shade==y.shade,"RGB changed neutral shade");
        for(unsigned j=0;j<4;++j)
            require(x.p[j].x==y.p[j].x&&x.p[j].y==y.p[j].y&&x.p[j].z==y.p[j].z&&
                    x.uv[j].u==y.uv[j].u&&x.uv[j].v==y.uv[j].v,"RGB changed geometry or UV");
    }
    require(profile(Kind::Uniform,a,Cut::Boots).cut==Cut::None,"wrong role accepted preset");
    a.approximateRoles[0]=bit(Role::Uniform);
    require(profile(Kind::Uniform,a,Cut::Tee).cut==Cut::None,"approximate direction promoted cut");
    a.approximateRoles[0]=0;
    set(a,Role::Uniform,0,23,14);
    const auto longTee=profile(Kind::Uniform,a,Cut::Tee);
    require(longTee.cut==Cut::Tee&&longTee.supported,"observed upper thigh shirt hem lost");
    require(presetCoverage(Kind::Uniform,Cut::Tee,24)&bit(Part::ThighL),"long tee omitted thigh hem");
    require(!(presetCoverage(Kind::Uniform,Cut::Tee,24)&bit(Part::ShinL)),"long tee invented leggings");
    set(a,Role::Uniform,0,26,14);
    require(profile(Kind::Uniform,a,Cut::Tee).cut==Cut::None,"extended garment incorrectly cropped to tee");
    a=make(Role::Uniform);
    for(unsigned side=0;side<4;++side)for(unsigned y=18;y<30;++y)
        for(unsigned x=11;x<21;++x)set(a,Role::Uniform,side,y,x);
    const auto pants=profile(Kind::Uniform,a,Cut::Trousers);
    require(pants.supported&&pants.cut==Cut::Trousers&&!pants.faces.empty(),"trousers missing");
    for(const auto &f:pants.faces)
        require(f.part!=Part::UpperArmL&&f.part!=Part::UpperArmR&&f.part!=Part::ForearmL&&
                f.part!=Part::ForearmR&&f.part!=Part::Neck,"trouser art repeated on arms/neck");
    // Two separate extra-wide source shoe silhouettes; ordinary five-pixel
    // foot UVs cannot retain the outer toe art. The new cut is conditional
    // on this actual supported worn-source shape, not an occupation.
    a=make(Role::Shoes);
    for(unsigned y=28;y<32;++y) {
        constexpr unsigned left[]={11,5,4,3}, right[]={19,25,26,27};
        constexpr unsigned east0[]={13,13,13,13},east1[]={17,23,24,25};
        for(unsigned d=0;d<2;++d)for(unsigned x=left[y-28];x<=right[y-28];++x) {
            if(x==15||(y==29&&(x==9||x==10||x==20||x==21)))continue;
            set(a,Role::Shoes,d,y,x);
        }
        for(unsigned x=east0[y-28];x<=east1[y-28];++x) {
            set(a,Role::Shoes,2,y,x);set(a,Role::Shoes,3,y,31-x);
        }
    }
    const auto shoeSource=a.rgba;
    const auto wide=profile(Kind::Shoes,a,Cut::OversizedShoes);
    require(wide.supported&&wide.cut==Cut::OversizedShoes&&wide.faces.size()==70,
            "oversized source shoe did not build two sole/ankle volumes");
    unsigned lfaces=0,rfaces=0;float xmax=0.f,ymax=0.f;
    for(const auto &f:wide.faces) {
        validFace(f);
        require(f.part==Part::FootL||f.part==Part::FootR,"oversized shoe placed on non-foot");
        (f.part==Part::FootL?lfaces:rfaces)++;
        for(const auto &q:f.p) {
            require(q.z>=0.f&&q.z<=2.65f&&
                    (f.part==Part::FootL?q.x>0.f:q.x<0.f),
                    "separate oversized source shoes intersect or sink");
            xmax=std::max(xmax,std::abs(q.x));ymax=std::max(ymax,q.y);
            const auto posed=LocalCharacterPose::point(f.part,q);
            require(posed.z==q.z&&posed.x==q.x,"extra shoe material left local pose");
        }
    }
    require(lfaces==35&&rfaces==35&&xmax>6.f&&ymax>4.f,"outer toe did not follow visible source contour");
    // Every actually opaque source texel on each cardinal is in a face UV
    // footprint; never trim the outer rainbow toe to the ordinary foot.
    for(unsigned d=0;d<4;++d)for(unsigned y=28;y<32;++y)for(unsigned x=0;x<32;++x) {
        if(!(wide.opaque[d][y]&(uint32_t(1)<<x)))continue;
        bool sampled=false;
        for(const auto &f:wide.faces)sampled|=sourceTexel(f,d,x,y);
        require(sampled,"oversized shoe omitted actual source material");
    }
    require(a.rgba==shoeSource,"oversized geometry changed actual RGBA");
    unsigned single=0;
    emit(Kind::Shoes,wide,bit(Part::FootL),[&](const Face&f){
        require(f.part==Part::FootL,"absent other foot invented");++single;
    });require(single==35,"left foot source geometry missing");
    // Check actual resting shoe/shin cross-sections against each closed
    // neutral shoe ring. The local affine stance preserves containment.
    for(bool left:{false,true})for(unsigned yi=0;yi<=40;++yi) {
        const unsigned q=std::min(yi/10,3u);const float f=(float(yi)-q*10.f)/10.f;
        const auto hi=CharacterClothing::detail::oversizedShoeRing(wide,28+q,left);
        const auto lo=CharacterClothing::detail::oversizedShoeRing(wide,29+q,left);
        Point ring[8];
        for(unsigned k=0;k<8;++k)ring[k]=CharacterClothing::detail::mix(hi.point(k),lo.point(k),f);
        const float z=ring[0].z;
        for(auto part:{left?Part::FootL:Part::FootR,left?Part::ShinL:Part::ShinR}) {
            const auto &shape=CharacterModel::detail::shapes[unsigned(part)];
            if(z<shape.rings[0].z||z>shape.rings[shape.n-1].z)continue;
            unsigned seg=0;while(seg+2<shape.n&&z>shape.rings[seg+1].z)++seg;
            const float t=(z-shape.rings[seg].z)/(shape.rings[seg+1].z-shape.rings[seg].z);
            for(unsigned j=0;j<(shape.chamfer?8u:4u);++j) {
                const auto x=CharacterModel::detail::ringPoint(shape,seg,j).p;
                const auto y=CharacterModel::detail::ringPoint(shape,seg+1,j).p;
                const auto body=CharacterClothing::detail::mix(x,y,t);
                for(unsigned k=0;k<8;++k) {
                    const auto a=ring[k],b=ring[(k+1)%8];
                    require((b.x-a.x)*(body.y-a.y)-(b.y-a.y)*(body.x-a.x)>-1e-4f,
                            "old foot protruded through actual oversized source silhouette");
                }
            }
        }
    }
    a.approximateOpacityRoles[1]=bit(Role::Shoes);
    require(!profile(Kind::Shoes,a,Cut::OversizedShoes).supported,
            "uncertain source shoe shape admitted opaque geometry");
    a.approximateOpacityRoles[1]=0;
    set(a,Role::Shoes,0,31,15);
    require(!profile(Kind::Shoes,a,Cut::OversizedShoes).supported,
            "connected source sole guessed as two independent shoes");
#if __has_include("character_layers.generated.h")
    for(unsigned d=0;d<4;++d)require(staticOversizedShoes(classify(oversizedShoeFrames[d],32,32)),
            "oversized shoe source lost exact role/group");
#endif

    // The conventional short jumpskirt must be one joined garment and
    // not disconnected trouser legs. Test exact pinned generated palettes
    // when present, independent of the source matcher and live body colour.
    auto verifyShortSkirt=[&](Atlas &a) {
        const auto rawAtlas=a.rgba;
        const auto skirt=profile(Kind::Uniform,a,Cut::Skirt);
        require(skirt.valid&&skirt.supported&&skirt.cut==Cut::Skirt&&skirt.bottom==25,
                "source jumpskirt profile refused");
        require(a.rgba==rawAtlas,"skirt profile changed exact source pixels");
        unsigned n=0;
        std::array<std::array<const Face*,8>,7> rings{};
        for(const auto &f:skirt.faces) {
            validFace(f);
            require(f.part!=Part::ThighL&&f.part!=Part::ThighR&&f.part!=Part::ShinL&&f.part!=Part::ShinR,
                    "jumpskirt projected as trousers");
            if(f.part!=Part::Pelvis)continue;
            require(n<56,"skirt has arbitrary cap or duplicated wall");
            const unsigned y=18+n/8,k=n%8;
            rings[n/8][k]=&f;++n;
            const unsigned side=atlasColumn(f.side);
            for(unsigned j=0;j<4;++j) {
                const unsigned u=unsigned(f.uv[j].u*32.f),v=unsigned(f.uv[j].v*32.f);
                require(v==y&&u<32&&(skirt.opaque[side][y]&(uint32_t(1)<<u)),
                        "skirt sampled hidden or transparent source texel");
                // The local affine stance applies to both fabric and skin.
                const auto q=LocalCharacterPose::point(f.part,f.p[j]);
                require(q.x==f.p[j].x&&q.z==f.p[j].z&&std::abs(q.y-(f.p[j].y+7.5f-f.p[j].z))<1e-5f,
                        "skirt left the common local pose");
            }
        }
        require(n==56,"skirt not a full joined seven-row envelope");
        // Each lower source pixel must actually be sampled on a wall of
        // its own cardinal; a connected silhouette alone cannot prove
        // decorative edge strips or opaque hem material survive fitting.
        for(unsigned side=0;side<4;++side)for(unsigned y=18;y<25;++y)for(unsigned x=0;x<32;++x){
            if(!(skirt.opaque[side][y]&(uint32_t(1)<<x)))continue;
            bool found=false;
            for(const auto*f:rings[y-18])
                found|=sourceTexel(*f,side,x,y);
            require(found,"short skirt omitted a source hem/wall texel");
        }
        auto same=[](Point x,Point y){return x.x==y.x&&x.y==y.y&&x.z==y.z;};
        for(unsigned y=0;y<7;++y)for(unsigned k=0;k<8;++k) {
            const auto &x=*rings[y][k];const auto &next=*rings[y][(k+1)%8];
            require(same(x.p[1],next.p[0])&&same(x.p[2],next.p[3]),"skirt opened a side seam");
            if(y) {
                const auto &hi=*rings[y-1][k];
                require(same(x.p[2],hi.p[1])&&same(x.p[3],hi.p[0]),"skirt opened a horizontal seam");
            }
        }
        const auto waist=CharacterClothing::detail::skirtRing(skirt,18);
        const auto hem=CharacterClothing::detail::skirtRing(skirt,25);
        require(hem.width>waist.width&&hem.z<waist.z,"short skirt did not flare");
        // Verify actual resting body vertices through the garment, not just
        // its cardinal UVs. Any visible skin through the opaque ring fails.
        for(unsigned yi=0;yi<=70;++yi) {
            const unsigned q=std::min(yi/10,6u);const float f=(float(yi)-q*10.f)/10.f;
            const auto top=CharacterClothing::detail::skirtRing(skirt,18+q);
            const auto lower=CharacterClothing::detail::skirtRing(skirt,19+q);
            Point ring[8];
            for(unsigned k=0;k<8;++k)ring[k]=CharacterClothing::detail::mix(top.point(k),lower.point(k),f);
            const float z=ring[0].z;
            for(auto part:{Part::Torso,Part::Pelvis,Part::ThighL,Part::ThighR}) {
                const auto &shape=CharacterModel::detail::shapes[unsigned(part)];
                if(z<shape.rings[0].z||z>shape.rings[shape.n-1].z)continue;
                unsigned seg=0;
                while(seg+2<shape.n&&z>shape.rings[seg+1].z)++seg;
                const float t=(z-shape.rings[seg].z)/(shape.rings[seg+1].z-shape.rings[seg].z);
                for(unsigned v=0;v<(shape.chamfer?8u:4u);++v) {
                    const auto a=CharacterModel::detail::ringPoint(shape,seg,v).p;
                    const auto b=CharacterModel::detail::ringPoint(shape,seg+1,v).p;
                    const auto skin=CharacterClothing::detail::mix(a,b,t);
                    for(unsigned k=0;k<8;++k) {
                        const auto x=ring[k],y=ring[(k+1)%8];
                        require((y.x-x.x)*(skin.y-x.y)-(y.y-x.y)*(skin.x-x.x)>-1e-4f,
                                "opaque skirt wall leaked through resting body");
                    }
                }
            }
        }
        a.approximateRoles[1]=bit(Role::Uniform);
        require(!profile(Kind::Uniform,a,Cut::Skirt).supported,"skirt degraded into approximate trousers");
        a.approximateRoles[1]=0;
        // No whole dress is invented from a damaged/missing direction or
        // a partially opaque hem. Keep the same source geometry limits.
        set(a,Role::Uniform,0,20,15,78);
        require(!profile(Kind::Uniform,a,Cut::Skirt).supported,"partial skirt wall accepted");
        set(a,Role::Uniform,0,20,15,0);
        require(!profile(Kind::Uniform,a,Cut::Skirt).supported,"damaged skirt profile accepted");

    };
    // Independent fixture driver supplies source-composed palettes and the
    // exact female_top fit directly. Admission/colour inference is tested
    // separately; here the material must already be fully source-proved.
    for(const auto &frames:additionalShortSkirts){
        a=make(Role::Uniform);
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)
            std::copy_n(frames[d].data()+128*y,128,a.rgba.data()+
                (size_t(row(Role::Uniform)*32+y)*width+d*32)*4);
        verifyShortSkirt(a);
    }
    unsigned authoredSkirts=0;
    for(const auto &rp:CharacterPresets::Catalog::fixedPalettes) {
        using namespace CharacterPresets;
        if(!rp.group||rp.group>=std::size(CharacterPresets::Catalog::groups))continue;
        const auto &g=CharacterPresets::Catalog::groups[rp.group];
        if(g.cut!=Cut::Skirt)continue;
        ++authoredSkirts;
        require(g.role==unsigned(Role::Uniform)&&rp.count==1,"wrong skirt source class");
        Match seed;seed.status=Status::Valid;seed.group=rp.group;
        seed.cut=Cut::Skirt;seed.role=g.role;seed.mask=1;
        for(unsigned e=0;e<g.count;++e) {
            const auto q=CharacterPresets::Catalog::expressions[g.offset+e];
            const auto c=q.slot?rp.slots[q.slot-1]:0xffffffu;
            seed.colors[e]=CharacterPresets::detail::pack(q.r*(c&255u)/255u,
                q.g*((c>>8)&255u)/255u,q.b*((c>>16)&255u)/255u);
        }
        a=make(Role::Uniform);
        for(unsigned d=0;d<4;++d) {
            std::array<unsigned char,4096> raw{};
            require(alternate(seed,d,raw.data()),"skirt source generation failed");
            require(CharacterPresets::detail::rawHash(raw.data())==rp.views[d],"skirt source key changed");
            const auto m=match(raw.data(),32,32,d);
            require(m&&m.group==rp.group&&m.cut==Cut::Skirt,"exact skirt receipt refused");
            auto wrong=match(raw.data(),32,32,(d+1)%4);
            require(!wrong,"wrong skirt cardinal admitted");
            for(unsigned y=0;y<32;++y)
                std::copy_n(raw.data()+y*128,128,
                    a.rgba.data()+((size_t(row(Role::Uniform))*32+y)*width+32*d)*4);
        }
        verifyShortSkirt(a);
    }
    if(authoredSkirts)require(authoredSkirts==16,"incomplete finite skirt palette roster");
    auto verifyBalloon=[&](Atlas&a) {
        const auto original=a.rgba;
        const auto p=profile(Kind::Uniform,a,Cut::BalloonUniform);
        require(p.supported&&p.cut==Cut::BalloonUniform&&p.bottom==29,"balloon cut refused");
        require(a.rgba==original,"balloon source pixels changed");
        bool legs[2]={false,false},cuffs[2]={false,false};
        unsigned bloom=0;
        for(const auto&f:p.faces) {
            validFace(f);
            if(f.part==Part::Pelvis)++bloom;
            if(f.part==Part::ThighL)legs[0]=true;
            if(f.part==Part::ThighR)legs[1]=true;
            if(f.part==Part::ShinL)cuffs[0]=true;
            if(f.part==Part::ShinR)cuffs[1]=true;
            for(const auto&v:f.p) {
                const auto local=LocalCharacterPose::point(f.part,v);
                require(local.x==v.x&&local.z==v.z,"balloon pants left common body stance");
            }
        }
        require(bloom==40&&legs[0]&&legs[1]&&cuffs[0]&&cuffs[1],
                "balloon trousers became a skirt or lost two cuff volumes");
        // All visible garment pigments/texels, including upper yellow edge
        // trim and wide lower pants, occur in the actual texture UVs.
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x) {
            if(!(p.opaque[d][y]&(uint32_t(1)<<x)))continue;
            bool found=false;
            for(const auto&f:p.faces)found|=sourceTexel(f,d,x,y);
            require(found,"balloon omitted actual source texel");
        }
        auto near=[](Point a,Point b){
            return std::abs(a.x-b.x)<1e-5f&&std::abs(a.y-b.y)<1e-5f&&std::abs(a.z-b.z)<1e-5f;
        };
        const auto split=CharacterClothing::detail::balloonEnvelope(p,23);
        const auto left=CharacterClothing::detail::balloonLegRing(p,23,true);
        const auto right=CharacterClothing::detail::balloonLegRing(p,23,false);
        require(near(left.point(0),right.point(1))&&near(left.point(5),right.point(2)),
                "trouser branches detached from joined upper section");
        for(unsigned i=1;i<=4;++i)require(near(left.point(i),split.point(i)),"left branch opened outer seam");
        constexpr unsigned rmap[]={0,5,6,7},rp[]={0,3,4,5};
        for(unsigned i=0;i<4;++i)require(near(right.point(rp[i]),split.point(rmap[i])),
                "right branch opened outer seam");
        // Actual canonical footward leg body vertices must remain inside the
        // two inflated portions; no skin is allowed to protrude at the
        // pelvis/leg transition or near the visible cuff openings.
        for(bool lf:{false,true})for(unsigned yi=0;yi<=60;++yi) {
            const unsigned q=std::min(yi/10,5u);const float f=(float(yi)-10.f*q)/10.f;
            const auto hi=CharacterClothing::detail::balloonLegRing(p,23+q,lf);
            const auto lo=CharacterClothing::detail::balloonLegRing(p,24+q,lf);
            Point ring[6];
            for(unsigned k=0;k<6;++k)ring[k]=CharacterClothing::detail::mix(hi.point(k),lo.point(k),f);
            const float z=ring[0].z;
            for(auto part:{lf?Part::ThighL:Part::ThighR,lf?Part::ShinL:Part::ShinR}) {
                const auto&s=CharacterModel::detail::shapes[unsigned(part)];
                if(z<s.rings[0].z||z>s.rings[s.n-1].z)continue;
                unsigned k=0;while(k+2<s.n&&z>s.rings[k+1].z)++k;
                const float t=(z-s.rings[k].z)/(s.rings[k+1].z-s.rings[k].z);
                for(unsigned j=0;j<(s.chamfer?8u:4u);++j) {
                    const auto x=CharacterModel::detail::ringPoint(s,k,j).p;
                    const auto y=CharacterModel::detail::ringPoint(s,k+1,j).p;
                    const auto body=CharacterClothing::detail::mix(x,y,t);
                    for(unsigned k=0;k<6;++k) {
                        const auto a=ring[k],b=ring[(k+1)%6];
                        require((b.x-a.x)*(body.y-a.y)-(b.y-a.y)*(body.x-a.x)>-1e-4f,
                                "visible skin protruded through balloon trouser branch");
                    }
                }
            }
        }
        // A later native opaque coat over this source volume. Clip
        // geometry only to proven texels and compose any subpixel seam
        // backing in a separate render copy, never mutate raw source rows.
        Atlas mixed=a;mixed.roles|=bit(Role::Outer);
        unsigned covered=0;
        for(unsigned d=0;d<4;++d)for(unsigned x=11;x<=19;++x)if(p.opaque[d][21]&(uint32_t(1)<<x)) {
            set(mixed,Role::Outer,d,21,x);
            const size_t o=((size_t(row(Role::Outer))*32+21)*width+d*32+x)*4;
            mixed.rgba[o]=11;mixed.rgba[o+1]=93;mixed.rgba[o+2]=144;
            mixed.outerOverUniformOpaque[d][21]|=uint32_t(1)<<x;++covered;
        }
        require(covered>0,"balloon drape source control empty");
        const auto originalMixed=mixed.rgba;
        auto coat=profile(Kind::Outer,mixed);
        const auto initialFaces=coat.faces.size();
        require(drapeOuterOverBalloon(coat,p,mixed)&&coat.drapedFaces&&coat.faces.size()==initialFaces+coat.drapedFaces,
                "exact opaque coat did not drape over balloon volume");
        for(size_t i=initialFaces;i<coat.faces.size();++i) {
            const auto &f=coat.faces[i];validFace(f);
            const unsigned d=atlasColumn(f.side);
            float lo=32.f,hi=0.f;
            for(const auto uv:f.uv) {
                require(unsigned(uv.v*32.f)==21,"drape expanded outside source overlap row");
                lo=std::min(lo,uv.u*32.f);hi=std::max(hi,uv.u*32.f);
            }
            for(unsigned x=unsigned(lo);x<=unsigned(hi);++x)
                require(mixed.outerOverUniformOpaque[d][21]&(uint32_t(1)<<x),"drape expanded outside exact source overlap");
        }
        std::vector<unsigned char> render;
        require(backBalloonDrape(mixed,p,coat,render)&&render.size()==mixed.rgba.size()&&mixed.rgba==originalMixed,
                "composed drape corrupted original individual garment atlas");
        unsigned changes=0;
        for(size_t i=0;i<render.size();i+=4) {
            const unsigned x=unsigned(i/4)%width,y=unsigned(i/4)/width;
            const unsigned d=x/32,px=x%32,rr=y/32,py=y%32;
            if(rr==unsigned(row(Role::Uniform))&&py==21&&(mixed.outerOverUniformOpaque[d][py]&(uint32_t(1)<<px))) {
                const size_t o=((size_t(row(Role::Outer))*32+py)*width+x)*4;
                require(std::equal(render.data()+i,render.data()+i+4,mixed.rgba.data()+o),"drape seam backing lost exact visible outer material");
                ++changes;
            } else require(std::equal(render.data()+i,render.data()+i+4,mixed.rgba.data()+i),"drape seam backing changed unoccluded source");
            require(render[i+3]==mixed.rgba[i+3],"drape seam backing invented opacity");
        }
        require(changes==covered,"drape seam backing source mask changed");
    };
    unsigned boundedFits=0, boundedSkirts=0, boundedBalloons=0;
    for(unsigned j=1;j<std::size(CharacterPresets::Catalog::boundedPalettes);++j) {
        using namespace CharacterPresets;
        const auto &rp=CharacterPresets::Catalog::boundedPalettes[j];
        require(rp.group&&rp.group<std::size(CharacterPresets::Catalog::groups)&&rp.nativeSide<4,
                "invalid bounded fitted source receipt");
        const auto &g=CharacterPresets::Catalog::groups[rp.group];
        Match seed;seed.status=Status::Valid;seed.group=rp.group;seed.cut=g.cut;seed.role=g.role;
        seed.mask=uint8_t(1u<<rp.nativeSide);seed.boundedFit=uint16_t(j);seed.approximateOpacitySides=rp.approximateOpacitySides;
        for(unsigned e=0;e<g.count;++e) {
            const auto q=CharacterPresets::Catalog::expressions[g.offset+e];
            require(q.slot<=rp.count,"missing fitted authored pigment");
            const auto c=q.slot?rp.slots[q.slot-1]:0xffffffu;
            seed.colors[e]=CharacterPresets::detail::pack(q.r*(c&255u)/255u,
                q.g*((c>>8)&255u)/255u,q.b*((c>>16)&255u)/255u);
        }
        std::array<unsigned char,4096> actual{};
        require(alternate(seed,rp.nativeSide,actual.data()),"bounded observed source failed");
        const auto got=match(actual.data(),32,32,rp.nativeSide);
        require(got&&got.boundedFit==j&&got.cut==g.cut&&got.approximateOpacitySides==rp.approximateOpacitySides&&
                !(got.mask&got.approximateOpacitySides),"bounded receipt mislabeled exact or wrong facing");
        for(unsigned d=0;d<4;++d)
            if(d!=rp.nativeSide)require(!match(actual.data(),32,32,d),"bounded receipt accepted wrong side");
        unsigned opaque=0;while(opaque<4096&&!actual[opaque+3])opaque+=4;
        require(opaque<4096,"blank bounded observed receipt");
        auto bad=actual;bad[opaque]^=1;
        require(!boundedAuthored(bad.data(),32,32,rp.nativeSide),"bounded changed observed RGB accepted");
        bad=actual;bad[opaque+3]=128;
        require(!boundedAuthored(bad.data(),32,32,rp.nativeSide),"bounded fractional observed alpha accepted");
        require(!boundedAuthored(actual.data(),16,64,rp.nativeSide),"bounded invalid dimensions accepted");
        auto forged=got;forged.colors[0]^=1;
        std::array<unsigned char,4096> denied{};
        require(!alternate(forged,rp.nativeSide,denied.data()),"bounded alternate accepted tampered source pigment");
        a=make(Role::Uniform);
        for(unsigned d=0;d<4;++d) {
            std::array<unsigned char,4096> raw{};
            require(alternate(got,d,raw.data())&&CharacterPresets::detail::rawHash(raw.data())==rp.views[d],
                    "bounded alternate source envelope changed");
            if(d==rp.nativeSide)require(raw==actual,"bounded altered received native material");
            if(got.approximateOpacitySides&(1u<<d))a.approximateOpacityRoles[d]=bit(Role::Uniform);
            for(unsigned y=0;y<32;++y)
                std::copy_n(raw.data()+y*128,128,
                    a.rgba.data()+((size_t(row(Role::Uniform))*32+y)*width+32*d)*4);
        }
        const auto p=profile(Kind::Uniform,a,g.cut);
        require(p.valid&&p.supported&&p.cut==g.cut&&!p.faces.empty(),"bounded fitted profile refused");
        for(unsigned d=0;d<4;++d)if(got.approximateOpacitySides&(1u<<d))
            for(const auto &covered:p.covered)
                require(!covered[d],"bounded silhouette claimed exact native coverage");
        for(const auto &f:p.faces)validFace(f);
        if(g.cut==Cut::Skirt) {
            ++boundedSkirts;verifyShortSkirt(a);
#if __has_include("character_layers.generated.h")
            if(rp.count==0) {
                auto unmasked=seed;unmasked.boundedFit=0;unmasked.approximateOpacitySides=0;
                std::array<std::array<unsigned char,4096>,4> source{};
                for(unsigned d=0;d<4;++d) {
                    require(alternate(unmasked,d,source[d].data()),"static skirt source missing");
                    require(fingerprint32(source[d].data())==shortSkirtFrames[d]&&
                        staticShortSkirt(classify(shortSkirtFrames[d],32,32)),
                        "static rainbow skirt lost its existing exact role/group");
                }
            }
#endif
        }
        if(g.cut==Cut::BalloonUniform) {
            ++boundedBalloons;verifyBalloon(a);
#if __has_include("character_layers.generated.h")
            if(rp.nativeSide==0) {
                auto unmasked=seed;unmasked.boundedFit=0;unmasked.approximateOpacitySides=0;
                Atlas raw=make(Role::Uniform);
                for(unsigned d=0;d<4;++d) {
                    std::array<unsigned char,4096> source{};
                    require(alternate(unmasked,d,source.data()),"static balloon source missing");
                    const auto key=fingerprint32(source.data());
                    require(staticBalloonUniform(classify(key,32,32)),"balloon lost exact source role/group");
                    for(unsigned y=0;y<32;++y)
                        std::copy_n(source.data()+y*128,128,raw.rgba.data()+((size_t(row(Role::Uniform))*32+y)*width+32*d)*4);
                }
                verifyBalloon(raw);
            }
#endif
        }
        ++boundedFits;
    }
    if(boundedFits)require((boundedFits==136||boundedFits==164)&&boundedSkirts==68&&
        (!boundedBalloons||boundedBalloons==28),"partial bounded fit palette roster");
    a=make(Role::Outer);
    for(unsigned side=0;side<4;++side)for(unsigned y=11;y<22;++y)
        for(unsigned x=8;x<24;++x)set(a,Role::Outer,side,y,x);
    const auto outerTee=profile(Kind::Outer,a,Cut::Tee);
    require(outerTee.supported&&outerTee.cut==Cut::Tee&&!outerTee.faces.empty(),
            "positive outer T-shirt recipe denied");
    for(const auto &f:outerTee.faces)
        require(f.part!=Part::ThighL&&f.part!=Part::ThighR&&f.part!=Part::ShinL&&f.part!=Part::ShinR,
                "outer T-shirt drew lower-body trouser geometry");
    // Native S/N receives both arms, E/W can omit the far-side native
    // upper-arm layer while the full rig is positively established. The
    // same complete exact garment atlas must keep identical neutral mesh
    // faces even when source-space skin support differs. Keep the old
    // explicit native garment fit regression above intact.
    a=make(Role::Outer);
    for(unsigned side=0;side<4;++side)for(unsigned y=11;y<22;++y)
        for(unsigned x=9;x<23;++x)set(a,Role::Outer,side,y,x);
    a.bodySupport[arm][0][12]=uint32_t(7)<<20;
    const auto withSupport=profile(Kind::Outer,a,Cut::Jacket);
    require(CharacterClothing::detail::fittedRange(withSupport,Part::UpperArmL,Side::Front,12,fit),
            "stability fixture did not exercise a source-space UV fit");
    a.bodySupport[arm][0][12]=0;
    const auto withoutSupport=profile(Kind::Outer,a,Cut::Jacket);
    require(withSupport.supported&&withoutSupport.supported&&!withSupport.faces.empty()&&
        withSupport.faces.size()==withoutSupport.faces.size(),"native-facing body support changed preset topology");
    for(size_t i=0;i<withSupport.faces.size();++i){
        const auto &x=withSupport.faces[i],&y=withoutSupport.faces[i];
        require(x.part==y.part&&x.side==y.side&&x.shade==y.shade,"native-facing body changed neutral shade");
        for(unsigned j=0;j<4;++j)
            require(x.p[j].x==y.p[j].x&&x.p[j].y==y.p[j].y&&x.p[j].z==y.p[j].z&&
                    x.uv[j].u==y.uv[j].u&&x.uv[j].v==y.uv[j].v,"bodySupport changed preset UV or geometry");
    }
}
