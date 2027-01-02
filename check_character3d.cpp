// SPDX-License-Identifier: AGPL-3.0-only
// Portable production-geometry check. No D3D, game installation or process is used.
#include "character_clothing.h"
#include "character_hair.h"
#include "character_model.h"
#include "character_layers.h"
#include "character_fallback.h"
#include "character_presets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using namespace CharacterModel;
using Kind = CharacterClothing::Kind;
using Faces = std::vector<Face>;

[[noreturn]] void fail(const char* message) { throw std::runtime_error(message); }
void require(bool condition, const char* message) { if (!condition) fail(message); }

Faces body(Mask mask) {
    Faces rows;
    emitBody(mask, [&](const Face& f) { rows.push_back(f); });
    return rows;
}
Faces eyes(Mask mask, EyeSource negativeX, EyeSource positiveX) {
    Faces rows;
    emitEyes(mask,negativeX,positiveX,[&](const Face& f) { rows.push_back(f); });
    return rows;
}
Faces nose(Mask mask,unsigned sides) {
    Faces rows;
    emitNose(mask,sides,[&](const Face& f){rows.push_back(f);});
    return rows;
}
Faces mouth(Mask mask,unsigned sides) {
    Faces rows;
    emitMouth(mask,sides,[&](const Face& f){rows.push_back(f);});
    return rows;
}
Faces garment(Kind kind, Mask mask) {
    Faces rows;
    CharacterClothing::emit(kind, mask, [&](const Face& f) { rows.push_back(f); });
    return rows;
}
Faces control(Mask mask) {
    // An intentionally synthetic rear control: back and both profiles,
    // with one front clasp. A frontal clasp alone is not a control model.
    using namespace CharacterLayers;
    Atlas atlas;
    atlas.roles=CharacterLayers::bit(Role::Control);
    atlas.rgba.assign(size_t(width)*height*4,0);
    auto paint = [&](unsigned side,unsigned y,unsigned x) {
        auto offset=(size_t(unsigned(row(Role::Control))*32+y)*width+side*32+x)*4;
        atlas.rgba[offset+3]=255;
    };
    for(unsigned y=10;y<20;++y)
        for(unsigned side=1;side<4;++side)
            for(unsigned x=12;x<(side==1?20u:17u);++x) paint(side,y,x);
    paint(0,10,14);paint(0,10,15);
    const auto profile=CharacterClothing::profile(Kind::Control,atlas);
    require(profile.valid&&profile.supported,"proven rear control profile rejected");
    Faces rows;
    CharacterClothing::emit(Kind::Control,profile,mask,[&](const Face& f){rows.push_back(f);});
    return rows;
}
struct Bounds {
    std::array<float,3> lo{1000,1000,1000}, hi{-1000,-1000,-1000};
    void add(float x, float y, float z) {
        const float c[3] = {x,y,z};
        for (int i=0;i<3;++i) { lo[i]=std::min(c[i],lo[i]); hi[i]=std::max(c[i],hi[i]); }
    }
};
float areaSquared(const Face& f, int a, int b, int c) {
    const auto &v=f.p[a], &w=f.p[b], &u=f.p[c];
    float x=w.x-v.x, y=w.y-v.y, z=w.z-v.z, i=u.x-v.x, j=u.y-v.y, k=u.z-v.z;
    float nx=y*k-z*j, ny=z*i-x*k, nz=x*j-y*i;
    return nx*nx+ny*ny+nz*nz;
}
Bounds checkFaces(const Faces& faces, Mask allowed, bool mustDraw) {
    require(!mustDraw || !faces.empty(), "expected visible geometry");
    Bounds b;
    for(const auto& f:faces) {
        require((allowed & bit(f.part))!=0, "mask leaked a hidden body part");
        require(std::isfinite(f.shade) && f.shade>0 && f.shade<=1.001f,"invalid shading");
        for(int j=0;j<4;++j) {
            const auto &p=f.p[j]; const auto &uv=f.uv[j];
            require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z), "non-finite point");
            require(std::isfinite(uv.u)&&std::isfinite(uv.v)&&uv.u>=0&&uv.u<=1&&uv.v>=0&&uv.v<=1,
                    "UV escaped its source sprite");
            b.add(p.x,p.y,p.z);
        }
        require(areaSquared(f,0,1,2)>1e-9f && areaSquared(f,0,2,3)>1e-9f, "zero-area triangle");
    }
    return b;
}
Mask parts(const Faces& faces) { Mask m{}; for(const auto& f:faces) m |= bit(f.part); return m; }

// Actual neutral atlas/mesh and the renderer's shared projected-vertex filter.
// CPU perspective-correct point samples at integer centres, not D3D9 readback.
static void checkMouthMinification(bool corrected=true) {
    using namespace CharacterLayers;
    const Face lip=mouth(allParts,1).at(0);
    Atlas atlas;
    atlas.rgba.assign(size_t(width)*height*4,0);
    constexpr unsigned char skin[]{180,145,110,255};
    writeMouthArtwork(atlas,skin);
    struct Projected {float x,y,cz,u,v; uint32_t color;};
    auto texelAlpha=[&](float u,float v) {
        const int x=int(std::floor(u*width)),y=int(std::floor(v*height));
        require(x>=11&&x<=21&&y>=int(eyeRow*32+22)&&y<=int(eyeRow*32+26),"mouth sample escaped glyph");
        return unsigned(atlas.rgba[(size_t(y)*width+x)*4+3]);
    };
    auto probe=[&](float radius,bool filtered,float w=480.f,float h=420.f) {
        const float focal=.5f*w/std::tan(.829031394f);
        Projected vertices[4];
        for(unsigned j=0;j<4;++j) {
            const auto &p=lip.p[j];const float d=radius-p.y;
            vertices[j]={w*.5f-.5f+p.x*focal/d,h*.5f-.5f-(p.z-16.f)*focal/d,d,
                32.f*lip.uv[j].u/width,(eyeRow*32.f+32.f*lip.uv[j].v)/height,0xffabcdefu};
        }
        Projected old[4];std::copy_n(vertices,4,old);
        if(filtered)filterNeutralMouth(vertices,true,height);
        for(unsigned j=0;j<4;++j) {
            const auto &v=vertices[j];const auto &o=old[j];
            require(v.x==o.x&&v.y==o.y&&v.cz==o.cz&&v.u==o.u&&
                (v.color&0xffffffu)==(o.color&0xffffffu),"mouth filter changed geometry/RGB/U");
            require((v.color>>24)>8u&&(v.color>>24)<=(o.color>>24),"invalid diffuse alpha");
        }
        const float y0=vertices[0].y,y1=vertices[3].y,d0=vertices[0].cz,d1=vertices[3].cz;
        unsigned samples=0,geo=0;
        for(int sy=int(std::ceil(y1));sy<=int(std::floor(y0));++sy) {
            const float t=(sy-y0)/(y1-y0);
            const float z=1.f/((1.f-t)/d0+t/d1);
            const float f=t*z/d1;
            const float v=(1.f-f)*vertices[0].v+f*vertices[3].v;
            const float dx=lip.p[0].x*focal/z,mid=w*.5f-.5f;
            for(int sx=int(std::ceil(mid-dx));sx<=int(std::floor(mid+dx));++sx) {
                const float tx=(sx-mid+dx)/(2.f*dx);
                const float u=(1.f-tx)*vertices[1].u+tx*vertices[0].u;
                const unsigned a=texelAlpha(u,v)*(vertices[0].color>>24)/255u;
                samples+=a>8u;++geo;
            }
        }
        return std::array<unsigned,2>{samples,geo};
    };
    constexpr int radii[]={32,36,38,40,44,48,52,56,60,62,64,68,72,76,80,84,
        88,92,94,96,98,99,100,101,102,104,106,108,110,112,116,120};
    unsigned correctedMissing=0;
    for(int r:radii) {
        const bool knownMissing=r==84||r==96||r==100||r==106;
        const auto b=probe(float(r),false),a=probe(float(r),corrected);
        require(b[1]>0&&a[1]==b[1],"measured regression must cover a screen sample");
        require((b[0]==0)==knownMissing,"control did not reproduce neutral glyph alias");
        if(knownMissing)std::printf("neutral mouth radius %d: %u -> %u point samples (quad %u)\n",r,b[0],a[0],a[1]);
        correctedMissing+=a[0]==0;
    }
    require(!correctedMissing,"neutral mouth disappeared at measured radius");
    require(probe(99,false)[0]==2 && probe(101,false)[0]==2,"mouth control sample phase changed");
    unsigned beforeZero=0,afterZero=0,remainingNoGeometry=0;
    for(int w:{320,480,960}) for(unsigned step=240;step<=1200;++step) {
        const float r=step*.125f,ww=float(w),hh=ww*.875f;
        const auto b=probe(r,false,ww,hh),a=probe(r,true,ww,hh);
        require(!b[0]||a[0],"filter lost formerly visible neutral glyph");
        beforeZero+=!b[0];afterZero+=!a[0];remainingNoGeometry+=!a[1];
    }
    require(afterZero==remainingNoGeometry,"minified neutral glyph remained absent inside projected quad");
    std::printf("neutral mouth 2883 continuous frontal probes: zero before=%u after=%u no geometry=%u, no new loss\n",beforeZero,afterZero,remainingNoGeometry);
    for(float h:{-1.f,0.f,1.55f,2.f,100.f})
        require(mouthMinification(h).trim==0.f&&mouthMinification(h).opacity==1.f,"unminified mouth changed");
    float oldTrim=1.f;
    // Every vertical texel bin (including exact boundaries) and horizontal
    // texel in the glyph, sampled through the actual atlas and production filter.
    for(int i=1;i<=2000;++i) {
        const auto filter=mouthMinification(i*.001f);
        const float k=filter.trim;
        require(k>=0.f&&k<=oldTrim&&oldTrim-k<.004f&&filter.opacity>=.71f&&filter.opacity<=1.00001f,
                "invalid/discontinuous neutral-mouth transition");
        const float ink=23.f-14.f*std::max(0.f,k-.5f);
        require(std::abs(ink*filter.opacity/(4.f-2.f*k)-23.f/4.f)<.00001f,"filtered glyph gained opacity");
        Projected p[4];for(unsigned j=0;j<4;++j)p[j]={0.f,j<2?i*.001f:0.f,8.f,
            32.f*lip.uv[j].u/width,(eyeRow*32.f+32.f*lip.uv[j].v)/height,0xffabcdefu};
        filterNeutralMouth(p,true,height);
        for(int x=11;x<=21;++x)for(int step=0;step<=64;++step) {
            const float t=step/64.f,u=(x+.5f)/width;
            const float original=(eyeRow*32.f+26.5f-4.f*t)/height;
            const float filtered=(1.f-t)*p[0].v+t*p[3].v;
            const unsigned before=texelAlpha(u,original),after=texelAlpha(u,filtered)*(p[0].color>>24)/255u;
            require(!before||after>8u,"UV contraction lost existing opaque glyph support");
        }
        oldTrim=k;
    }
    // Outside the existing authorized mouth path no UV or alpha may change.
    require(mouth(allParts,0).empty()&&mouth(lowerBody,1).empty()&&mouth(allParts,12).empty(),"hidden mouth emitted");
    // Production atlas composition: native lips/beard, hair, helmet/face
    // overlay and an unproved alternate all keep the pre-existing denial.
    // These are synthetic visible layer controls, not a native device test.
    using Pixels=std::array<unsigned char,32*32*4>;
    std::array<Pixels,3> receipts{};
    auto paint=[&](unsigned slot,int x,int y,unsigned alpha) {
        auto *v=receipts[slot].data()+(y*32+x)*4;
        v[0]=180;v[1]=145;v[2]=110;v[3]=static_cast<unsigned char>(alpha);
    };
    paint(0,16,16,255);paint(1,15,8,255);
    std::vector<Input> inputs{
        {{Role::Body,Region::Chest,1},0,0,~0u,nullptr},
        {{Role::Body,Region::Head,1},0,0,~0u,nullptr},
        {{Role::Lips,Region::None,1},0,0,~0u,nullptr}};
    auto resolve=[&](size_t i,unsigned side,const unsigned char*& media) {
        media=side==0?receipts[i].data():nullptr;return true;
    };
    Atlas cover;
    for(Role role:{Role::Lips,Role::FacialHair,Role::Hair,Role::Headwear,Role::Detail}) {
        inputs[2].hint.role=role;
        for(unsigned alpha:{1u,127u,255u}) {
            receipts[2].fill(0);paint(2,15,8,alpha);
            require(buildAtlas(inputs,resolve,cover)&&(cover.faceCover[0]&MouthCover),"visible face cover was not denied");
        }
    }
    receipts[2].fill(0);paint(2,17,8,255); // neighbouring collar, not mouth
    require(buildAtlas(inputs,resolve,cover)&&!(cover.faceCover[0]&MouthCover),"adjacent art falsely denied mouth");
    inputs[2].unprovenEyeSides=1;
    require(buildAtlas(inputs,resolve,cover)&&(cover.faceCover[0]&MouthCover),"unknown covering alternative was admitted");
    inputs[2].unprovenEyeSides=0;inputs[2].consensusCoverSides=1;inputs[2].consensusFaceCover[0]=MouthCover;
    require(buildAtlas(inputs,resolve,cover)&&(cover.faceCover[0]&MouthCover),"proven alternate cover was admitted");
    for(int mode=0;mode<3;++mode) {
        Projected p[4];for(unsigned j=0;j<4;++j)p[j]={0.f,j<2?1.f:0.f,8.f,
            32.f*lip.uv[j].u/width,(eyeRow*32.f+32.f*lip.uv[j].v)/height,0xffabcdefu};
        if(mode==1)p[2].cz=1.25f; // crossing near plane
        if(mode==2)p[1].color=0x7fabcdefu; // translucent actor
        Projected old[4];std::copy_n(p,4,old);
        filterNeutralMouth(p,mode!=0,height);
        for(unsigned j=0;j<4;++j)require(p[j].v==old[j].v&&p[j].color==old[j].color,"guarded mouth changed");
    }
}
// Same production gate used after native aggregate upload. A camera
// alternate can exist even for a rejected actor with missing far-side
// layers or ambiguous source art. Preserve source, not partial replays.
static void checkNativeActorFallback() {
    using CharacterFallback::cameraComposite;
    require(!cameraComposite(true,false,true,true,false),
        "rejected model-enabled mob body replayed partial camera layers");
    for (bool changed : {false,true}) for (bool hasModel : {false,true})
        for (bool modelsEnabled : {false,true}) for (bool mobBody : {false,true})
            for (bool strict : {false,true}) {
                const bool expected = changed && !hasModel && !strict &&
                    (!modelsEnabled || !mobBody);
                require(cameraComposite(changed,hasModel,modelsEnabled,mobBody,strict)==expected,
                    "camera composite source/legacy isolation changed");
            }
}

// The generated fixed-authored table is absent in the asset-free build.
// On the exact source pin, exercise the production match and every alternate
// using the independent group expressions, not a hash-only synthetic sprite.
static void checkFixedAuthoredGags() {
    namespace CP=CharacterPresets;
    unsigned cases=0;
    for(const auto &p:CP::Catalog::fixedPalettes) {
        if(!p.group)continue;
        const auto &g=CP::Catalog::groups[p.group];
        CP::Match src;src.group=p.group;src.role=g.role;src.cut=g.cut;src.mask=15;src.status=CP::Status::Valid;
        for(unsigned i=0;i<g.count;++i){
            const auto e=CP::Catalog::expressions[g.offset+i];
            const unsigned c=e.slot?p.slots[e.slot-1]:0xffffffu;
            src.colors[i]=(e.r*(c&255u)/255u)|((e.g*((c>>8)&255u)/255u)<<8)|((e.b*((c>>16)&255u)/255u)<<16);
        }
        using Pixels=std::array<unsigned char,4096>;
        std::array<Pixels,4> authored{};
        for(unsigned side=0;side<4;++side)
            require(CP::alternate(src,side,authored[side].data())&&
                CP::detail::rawHash(authored[side].data())==p.views[side],"authored palette fingerprint mismatch");
        for(unsigned side=0;side<4;++side){
            auto m=CP::match(authored[side].data(),32,32,side);
            require(m&&m.group==src.group&&m.role==src.role&&m.cut==src.cut&&m.mask==(1u<<side),"authored exact role/facing rejected");
            for(unsigned d=0;d<4;++d){
                Pixels replay{};
                require(CP::alternate(m,d,replay.data())&&replay==authored[d],"authored alternate changed pixels");
                if(d!=side)require(!CP::fixedAuthored(authored[side].data(),32,32,d)&&!CP::match(authored[side].data(),32,32,d),"authored wrong facing accepted");
            }
            auto altered=authored[side];unsigned at=0;
            while(at<4096&&!altered[at+3])at+=4;
            require(at<4096,"empty authored palette");
            altered[at]^=1;
            require(!CP::fixedAuthored(altered.data(),32,32,side),"authored changed color accepted");
            altered=authored[side];altered[at+3]=128;
            require(!CP::match(altered.data(),32,32,side),"authored partial alpha accepted");
            require(!CP::fixedAuthored(authored[side].data(),16,64,side),"authored wrong dimensions accepted");
            ++cases;
        }
    }
    require(cases==4*(std::size(CP::Catalog::fixedPalettes)-1),"unexpected authored palette count");
}

void run() {
    checkFixedAuthoredGags();
    checkNativeActorFallback();
    require(body(Mask{}).empty(), "empty mask emitted body");
    const auto full=body(allParts), local=body(lowerBody);
    const auto bounds=checkFaces(full,allParts,true);
    require(parts(full)==allParts, "one or more parts missing");
    const auto lbs=checkFaces(local,lowerBody,true);
    require(parts(local)==lowerBody && lbs.hi[2]<bounds.hi[2]-4, "local mask contains upper body");
    require(!(lowerBody & (bit(Part::Head)|bit(Part::Neck)|bit(Part::Torso))), "self blocks camera");
    require(bounds.lo[2]>=-.1f && bounds.hi[2]>22 && bounds.hi[2]<=34, "bad floor or body height");
    require(bounds.lo[0]<-3 && bounds.hi[0]>3 && bounds.lo[1]<-1 && bounds.hi[1]>1, "flat billboard geometry");
    for(unsigned p=0;p<unsigned(Part::Count);++p) {
        const Mask single=bit(static_cast<Part>(p)); const auto one=body(single);
        const auto bb=checkFaces(one,single,true);
        for(int k=0;k<3;++k) require(bb.hi[k]>bb.lo[k]+.1f,"flat individual body part");
        // Regional skin UVs must not silently re-map shared garment mesh.
        Faces legacy;
        emitPart(static_cast<Part>(p),0,[&](const Face& f){ legacy.push_back(f); });
        require(legacy.size()==one.size(),"regional UV changed mesh topology");
        for(size_t i=0;i<one.size();++i) {
            require(one[i].side==legacy[i].side && one[i].part==legacy[i].part,"skin reordered a garment face");
            for(unsigned k=0;k<4;++k) {
                const auto &a=one[i].p[k], &b=legacy[i].p[k];
                require(a.x==b.x&&a.y==b.y&&a.z==b.z,"skin remesh changed garment fit");
                const auto q=projectUV(legacy[i].part,b,legacy[i].side);
                require(q.u==legacy[i].uv[k].u&&q.v==legacy[i].uv[k].v,"legacy garment projection changed");
            }
        }
    }
    const auto lr=EyeSource::Front|EyeSource::Right, rr=EyeSource::Front|EyeSource::Left;
    const auto ocular=eyes(allParts,lr,rr);
    checkFaces(ocular,bit(Part::Head),true);
    require(ocular.size()==6,"paired eyes need three contiguous fitted faces each");
    require(eyes(lowerBody,lr,rr).empty(),"own lower model drew eyes");
    require(eyes(allParts,EyeSource::None,EyeSource::None).empty(),"unseen eyes fabricated");
    require(eyes(allParts,EyeSource::Left,EyeSource::Right).empty(),"wrong-side eye source accepted");
    const auto frontOnly=eyes(allParts,EyeSource::Front,EyeSource::None);
    const auto profileOnly=eyes(allParts,EyeSource::Right,EyeSource::None);
    const auto neutralPair=eyes(allParts,lr,EyeSource::Front);
    require(frontOnly.size()==3 && profileOnly.size()==1 && neutralPair.size()==6 &&
            eyes(allParts,EyeSource::None,EyeSource::Left).size()==1,"eye directions are not independent");
    const Side expectedSide[]={Side::Front,Side::Right,Side::Right,Side::Front,Side::Left,Side::Left};
    for(size_t i=0;i<ocular.size();++i)
        require(ocular[i].side==expectedSide[i],"eye sampled wrong native direction");
    const auto &headShape=detail::shapes[unsigned(Part::Head)];
    auto checkEye = [&](const Face &f) {
        const auto &a=f.p[0],&b=f.p[1],&c=f.p[3];
        const float nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
        const float ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
        require(ny>std::abs(nx),"eye facet winding could expose a rear eye");
        const bool positive=a.x>0;
        require(f.side==Side::Front || (positive?f.side==Side::Left:f.side==Side::Right),"eye sampled other iris side");
        float uvLo=1.f,uvHi=0.f;
        for(unsigned j=0;j<4;++j) {
            const auto &p=f.p[j];const auto &uv=f.uv[j];
            const float texLo=positive?17.5f:1.5f, texHi=positive?27.5f:11.5f;
            require(uv.u>=texLo/32.f && uv.u<=texHi/32.f &&
                    (uv.v==12.5f/32.f||uv.v==18.5f/32.f),"eye sampled outside its own generated art block");
            uvLo=std::min(uvLo,uv.u);uvHi=std::max(uvHi,uv.u);
            require((p.x>0)==positive && std::abs(p.x)<3.7f && p.z>26.f && p.z<28.f,
                    "eye escaped compact facial bounds");
            const auto &lo=headShape.rings[1],&hi=headShape.rings[2];
            const float t=(p.z-lo.z)/(hi.z-lo.z),w=detail::lerp(lo.w,hi.w,t),d=detail::lerp(lo.d,hi.d,t);
            const float x=std::abs(p.x)/w;
            const float surface=detail::lerp(lo.y,hi.y,t)+d-d*std::max(0.f,x-(1.f-headShape.chamfer));
            require(p.y-surface>.01f && p.y-surface<.12f,"eye floats off or penetrates fitted face");
        }
        require(uvHi-uvLo>.015f,"eye detail collapsed to one texel");
    };
    for(const auto &f:ocular)checkEye(f);
    for(const auto &f:frontOnly)checkEye(f);
    for(const auto &f:profileOnly)checkEye(f);
    for(const auto &f:neutralPair)checkEye(f);
    // A one-sided proof paints a complete 11x7 detailed glyph. A paired
    // eye's three meshes must be edge-identical in positions and UVs,
    // with one continuous pupil rather than duplicate stamps.
    auto fullGlyph = [&](const Face &f) {
        require(std::abs(f.uv[1].u-f.uv[0].u)==10.f/32.f,"one-sided eye did not use full material glyph");
    };
    fullGlyph(profileOnly.front());
    // Front-only eyes (neutral or exact) differ solely in material source,
    // never geometry or UV footprint. Mirrors of the paired eye remain
    // exactly equal in the front projection apart from actual occlusion.
    for(unsigned i=0;i<3;++i) {
        require(frontOnly[i].side==Side::Front && neutralPair[3+i].side==Side::Front,
                "front-only eye gained another native direction");
        for(unsigned j=0;j<4;++j) {
            const auto &a=ocular[i].p[j],&b=frontOnly[i].p[j];
            const auto &c=ocular[3+i].p[j],&d=neutralPair[3+i].p[j];
            require(a.x==b.x&&a.y==b.y&&a.z==b.z&&c.x==d.x&&c.y==d.y&&c.z==d.z,
                    "neutral or exact front-only eye changed fitted footprint");
            require(ocular[i].uv[j].u==frontOnly[i].uv[j].u && ocular[i].uv[j].v==frontOnly[i].uv[j].v &&
                    ocular[3+i].uv[j].u==neutralPair[3+i].uv[j].u && ocular[3+i].uv[j].v==neutralPair[3+i].uv[j].v,
                    "front-only eye changed complete glyph proportions");
            // Winding is reversed on the mirrored eye.
            const unsigned k=(j==0?1:j==1?0:j==2?3:2);
            const auto &m=ocular[3+i].p[k];
            require(a.x==-m.x&&a.y==m.y&&a.z==m.z,"paired eye geometry not mirror symmetric");
        }
    }
    auto same = [](const Face &a,unsigned i,const Face &b,unsigned j) {
        return a.p[i].x==b.p[j].x && a.p[i].y==b.p[j].y && a.p[i].z==b.p[j].z &&
               a.uv[i].u==b.uv[j].u && a.uv[i].v==b.uv[j].v;
    };
    for(unsigned i=0;i<2;++i) {
        require(same(ocular[i],1,ocular[i+1],0) && same(ocular[i],2,ocular[i+1],3),"negative eye cracked at material seam");
        require(same(ocular[3+i],0,ocular[4+i],1) && same(ocular[3+i],3,ocular[4+i],2),"positive eye cracked at material seam");
    }
    const auto noseFaces=nose(allParts,13), mouthFaces=mouth(allParts,1);
    checkFaces(noseFaces,bit(Part::Head),true);
    checkFaces(mouthFaces,bit(Part::Head),true);
    require(noseFaces.size()==6 && mouthFaces.size()==1,"base face geometry not compact");
    require(nose(lowerBody,13).empty() && mouth(lowerBody,1).empty(),"self view drew face features");
    require(nose(allParts,12).empty() && mouth(allParts,12).empty(),"side-only source fabricated front face");
    require(nose(allParts,1).size()==2 && nose(allParts,5).size()==4 &&
            nose(allParts,9).size()==4,"nose sides not independently gated");
    for(const auto &f:noseFaces) {
        require(f.side==Side::Front||f.side==Side::Right||f.side==Side::Left,"nose exposed rear/cap");
        const float u=f.side==Side::Right?18.5f:f.side==Side::Left?13.5f:15.5f;
        for(unsigned j=0;j<4;++j) {
            const auto &q=f.p[j];const auto &uv=f.uv[j];
            const auto basePoint=detail::facePoint(q.x,q.z,0.f);
            require(std::abs(q.x)<.60f && q.z>25.40f && q.z<26.70f &&
                    q.y-basePoint.y>.01f && q.y-basePoint.y<.40f,"detached or oversize nose");
            require(uv.u==u/32.f && uv.v==7.5f/32.f,"nose sampled unrelated skin material");
        }
    }
    for(const auto &f:mouthFaces) {
        require(f.side==Side::Front,"synthetic mouth leaked side/rear");
        for(unsigned j=0;j<4;++j) {
            const auto &q=f.p[j];const auto &uv=f.uv[j];
            const auto basePoint=detail::facePoint(q.x,q.z,0.f);
            require(std::abs(q.x)<.80f && q.z>24.60f && q.z<25.06f &&
                    q.y-basePoint.y>.02f && q.y-basePoint.y<.05f,"detached or oversize mouth");
            require((uv.u==11.5f/32.f||uv.u==21.5f/32.f) &&
                    (uv.v==22.5f/32.f||uv.v==26.5f/32.f),"mouth escaped its own glyph");
        }
    }
    const auto head=body(bit(Part::Head));
    Faces rectangular;
    emitPart(Part::Head,0,[&](const Face& f) {
        for(unsigned j=0;j<4;++j) {
            auto uv=projectRectUV(f.part,f.p[j],f.side);
            require(f.uv[j].u==uv.u && f.uv[j].v==uv.v,"rectangular UV no longer matches hat reference");
        }
        rectangular.push_back(f);
    },UVProjection::Rectangular);
    require(rectangular.size()==head.size(),"UV profile changed head topology");
    bool remapped=false;
    for(size_t i=0;i<head.size();++i)for(unsigned j=0;j<4;++j)
        remapped|=head[i].uv[j].u!=rectangular[i].uv[j].u || head[i].uv[j].v!=rectangular[i].uv[j].v;
    require(remapped,"face UV profile did not change");
    Faces hair;
    CharacterHair::Profile absent{};
    CharacterHair::emit(absent,allParts,[&](const Face& f){hair.push_back(f);});
    require(hair.empty(),"absent hair emitted");
    CharacterHair::Profile longHair{15,0,22,5,27,{5,5,5,5},{27,27,27,27},{0,0,0,0},{22,22,22,22}};
    CharacterHair::emit(longHair,lowerBody,[&](const Face& f){hair.push_back(f);});
    require(hair.empty(),"hair visible in own lower-only model");
    CharacterHair::emit(longHair,allParts,[&](const Face& f){hair.push_back(f);});
    auto hairBounds=checkFaces(hair,bit(Part::Head),true);
    require(hairBounds.hi[2]>bounds.hi[2] && hairBounds.lo[2]<20,"tall/long hair lost native silhouette");
    require(garment(Kind::Unknown,allParts).empty(),"unknown garment should use caller fallback");
    for(Kind k:{Kind::Uniform,Kind::Outer,Kind::Headwear,Kind::Shoes,Kind::Gloves}) {
        require(garment(k,Mask{}).empty(), "garment ignores empty mask");
        auto cloth=garment(k,allParts);
        checkFaces(cloth,allParts,true);
        auto own=garment(k,lowerBody);
        checkFaces(own,lowerBody,false);
        require(parts(own)==(parts(cloth)&lowerBody), "local garment mask differs from remote model");
        const auto active=parts(cloth);
        switch(k) {
        case Kind::Headwear:
            require(active==bit(Part::Head), "headwear leaked beyond head"); break;
        case Kind::Shoes: {
            auto feet=bit(Part::FootL)|bit(Part::FootR), shins=bit(Part::ShinL)|bit(Part::ShinR);
            require((active&feet)==feet && !(active&~(feet|shins)),"shoe coverage"); break; }
        case Kind::Gloves: {
            auto hands=bit(Part::HandL)|bit(Part::HandR), fore=bit(Part::ForearmL)|bit(Part::ForearmR);
            require((active&hands)==hands && !(active&~(hands|fore)),"glove coverage"); break; }
        case Kind::Uniform: case Kind::Outer:
            require((active&bit(Part::Torso)) && !(active & (bit(Part::FootL)|bit(Part::FootR))),
                    "uniform/outer should cover torso, not feet"); break;
        default: break;
        }
    }
    const auto skin=checkFaces(body(bit(Part::Torso)),bit(Part::Torso),true);
    const auto shirt=checkFaces(garment(Kind::Uniform,bit(Part::Torso)),bit(Part::Torso),true);
    const auto coat=checkFaces(garment(Kind::Outer,bit(Part::Torso)),bit(Part::Torso),true);
    require(shirt.hi[1]>skin.hi[1]+.01f && coat.hi[1]>shirt.hi[1]+.01f,
            "shirt and outer garment are coincident");
    const auto pack=checkFaces(control(allParts),bit(Part::Torso),true);
    require(pack.lo[1]<skin.lo[1]-.4f,"rear control flattened into torso");
    require(control(lowerBody).empty() && control(Mask{}).empty(),"control floated without torso");
}

void dump(const char* layer,const Faces& fs) {
    for (const auto& f:fs) {
        std::printf("%s %u %u %.8g",layer,unsigned(f.part),unsigned(f.side),double(f.shade));
        for (unsigned i=0;i<4;++i)
            std::printf(" %.8g %.8g %.8g %.8g %.8g",double(f.p[i].x),double(f.p[i].y),double(f.p[i].z),
                        double(f.uv[i].u),double(f.uv[i].v));
        std::putchar('\n');
    }
}
}
#include "check_character_atlas.h"
#include "check_character_hair.h"
#include "check_character_clothing_profile.h"
#include "check_character_backpack.h"
#include "check_local_character_pose.h"
int main(int argc, char** argv) {
    try {
        if (argc==2 && std::strcmp(argv[1],"--mouth-before")==0) {checkMouthMinification(false);return 0;}
        if (argc!=2 || std::strcmp(argv[1],"--dump")!=0)checkMouthMinification();
        run();
        checkActorAtlas();
        checkCharacterHair();
        checkCharacterClothingProfile();
        checkCharacterBackpack();
        checkLocalCharacterPose();
        if (argc==2 && std::strcmp(argv[1],"--dump")==0) {
            dump("body",body(allParts));
            dump("eyes",eyes(allParts,EyeSource::Front|EyeSource::Right,EyeSource::Front|EyeSource::Left));
            dump("nose",nose(allParts,13)); dump("mouth",mouth(allParts,1));
            dump("uniform",garment(Kind::Uniform,allParts));
            dump("outer",garment(Kind::Outer,allParts)); dump("shoes",garment(Kind::Shoes,allParts));
            dump("gloves",garment(Kind::Gloves,allParts)); dump("headwear",garment(Kind::Headwear,allParts));
            dump("control",control(allParts));
        } else if (argc==1) {
            std::puts("3D humanoid: regional body, native eyes and neutral face, garments and control, atlas colours and cutouts, nondegenerate faces, UV bounds and self masks OK");
        } else {
            std::fputs("Usage: check_character3d [--dump|--mouth-before (expected failure)]\n",stderr); return 2;
        }
    } catch(const std::exception& ex) { std::fprintf(stderr,"character check failed: %s\n",ex.what()); return 1; }
    return 0;
}
