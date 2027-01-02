// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <string>

// Included by check_first_person.cpp after the real CPU renderer.  No
// captured scene, process, D3D device or server participates in this test.
static void checkCharacterRenderer() {
    const auto* oldCamera = activeCamera;
    const auto oldWidth=lightWidth,oldHeight=lightHeight;
    lightWidth=lightHeight=512;
    Camera cam = {640, 480};
    cam.view = {true, 0, 0}; cam.eyeX=0;cam.eyeY=0;cam.eyeZ=17;
    activeCamera=&cam;

    unsigned char raw[stride]{};
    constexpr uint64_t id=0x12300000001ull;
    memcpy(raw + 0xc, &id, sizeof(id));
    Sprite actor = {raw, -16, -96, -4, 0, ~0u, -1};
    actor.anchor = {raw,-16,-96};
    actor.level=currentLevel;
    CharacterAppearance appearance{};
    actor.character=&appearance;
    Texture native;native.w=native.h=32;native.alpha.assign(1024,255);actor.appearance=&native;
    auto &tex=appearance.texture;
    tex.w=CharacterLayers::width; tex.h=CharacterLayers::height;
    tex.alpha.assign(size_t(tex.w)*tex.h,255);
    appearance.ready=true;
    appearance.roles=~0u; appearance.regions=~0u;
    // Synthetic GPU-free geometry: only real garment rows with validated
    // support are emitted. Production adaptive shapes are exercised below
    // using exact worn DMI art, not a fictitious fully opaque 32x32 hat.
    CharacterLayers::Atlas synthetic;
    synthetic.rgba.assign(size_t(CharacterLayers::width)*CharacterLayers::height*4,0);
    synthetic.roles=CharacterLayers::bit(CharacterLayers::Role::Uniform)|
        CharacterLayers::bit(CharacterLayers::Role::Outer)|CharacterLayers::bit(CharacterLayers::Role::Shoes)|
        CharacterLayers::bit(CharacterLayers::Role::Gloves);
    for(auto kind:{CharacterClothing::Kind::Uniform,CharacterClothing::Kind::Outer,
                   CharacterClothing::Kind::Shoes,CharacterClothing::Kind::Gloves}){
        const unsigned row=unsigned(CharacterLayers::row(CharacterClothing::role(kind)));
        for(unsigned side=0;side<4;++side)for(unsigned y=11;y<31;++y)for(unsigned x=9;x<23;++x)
            synthetic.rgba[(size_t(row*32+y)*CharacterLayers::width+side*32+x)*4+3]=255;
        appearance.garmentProfiles[unsigned(kind)]=CharacterClothing::profile(kind,synthetic);
    }

    Batch batch={&tex,{}};
    auto render=[&](bool local) {
        batch.vertices.clear();
        drawCharacter(batch,actor,cam,local);
        assert(!batch.vertices.empty() && batch.vertices.size()%3 == 0);
        for (auto& v:batch.vertices) {
            assert(v.cameraVertex && std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.lu) && std::isfinite(v.lv));
            assert(v.cz>=1.249f && v.u>=0 && v.v>=0 && v.u<=1 && v.v<=1);
        }
    };
    auto pickCentre = [&]() {
        float distance=1e30f; AimHit hit{};
        pickTriangles(batch,0,actor,cam,hit,distance);
        return hit;
    };

    for(int direction=0;direction<8;++direction) {
        appearance.facing=static_cast<unsigned char>(direction);
        render(false);
        auto nearHit=pickCentre();
        assert(nearHit.cid==id);
        // Atlas UVs must not send native click coordinates into another
        // facing/garment's strip. Click remains inside this actor's tile.
        assert(nearHit.x>=actor.anchor.x && nearHit.x<actor.anchor.x+32);
        assert(nearHit.y>=actor.anchor.y && nearHit.y<actor.anchor.y+32);
    }
    appearance.facing=0;

    // Exact stock profile iris pixel collides with the existing speech-kind
    // geometry classifier. A canonical anchored pixel may use the anatomical
    // eye only with matching positive cardinal body evidence. Shifted or
    // different-facing status art must remain a native extra.
    Texture eye;eye.w=eye.h=32;eye.hasSourceAlpha=true;eye.kind=30;
    Sprite eyeLayer=actor;eyeLayer.kind=30;
    for(const auto pair:{std::pair{0x985521013b55bb41ull,4u},std::pair{0x7566310d65346a01ull,8u}}){
        eye.hash=pair.first;
        assert(nativeCharacterEye(eyeLayer,eye,actor.anchor,pair.second));
        assert(!extraCharacterLayer(eyeLayer,eye,actor.anchor,pair.second));
        assert(!nativeCharacterEye(eyeLayer,eye,actor.anchor,1));
        assert(extraCharacterLayer(eyeLayer,eye,actor.anchor,1));
        auto shifted=eyeLayer;shifted.x+=1;
        assert(!nativeCharacterEye(shifted,eye,actor.anchor,pair.second));
        assert(extraCharacterLayer(shifted,eye,actor.anchor,pair.second));
    }
    actor.appearance=nullptr;assert(!pickCentre().cid);actor.appearance=&native;
    std::fill(native.alpha.begin(),native.alpha.end(),uint8_t(0));
    assert(!pickCentre().cid);
    native.alpha[15*32+16]=255;
    auto nativeHit=pickCentre();assert(nativeHit.cid==id);
    assert(nativeHit.x==actor.anchor.x+16.5f && nativeHit.y==actor.anchor.y+15.5f);
    std::fill(tex.alpha.begin(),tex.alpha.end(),uint8_t(0));
    assert(!pickCentre().cid);
    std::fill(tex.alpha.begin(),tex.alpha.end(),uint8_t(255));
    render(false);
    float zmin=1e10f,zmax=-1e10f,dmin=1e10f,dmax=-1e10f;
    for(const auto& v:batch.vertices) {
        zmin=std::min(zmin,v.cy+cam.eyeZ); zmax=std::max(zmax,v.cy+cam.eyeZ);
        dmin=std::min(dmin,v.cz); dmax=std::max(dmax,v.cz);
    }
    assert(zmax-zmin>20 && dmax-dmin>3); // Not an upright two-triangle billboard.

    // Missing body regions and clothes must not get a default full mannequin.
    appearance.regions=CharacterLayers::bit(CharacterLayers::Region::Chest);
    appearance.roles=CharacterLayers::bit(CharacterLayers::Role::Body);
    render(false);
    for (const auto& v : batch.vertices) {
        assert(v.cy+cam.eyeZ>11 && v.cy+cam.eyeZ<24);
        assert(unsigned(v.v*CharacterLayers::height/CharacterLayers::cell)==CharacterLayers::bodyRow(CharacterLayers::Region::Chest));
    }
    appearance.regions=~0u; appearance.roles=~0u;

    // The local viewpoint leaves out the head and upper body. At steep downward
    // pitch, genuinely visible feet/garments remain after near/frustum clip.
    cam.view.pitch=-1.19f; cam.eyeZ=24; render(true);
    const float sp=std::sin(cam.view.pitch),cp=std::cos(cam.view.pitch);
    for(const auto& v:batch.vertices) {
        const float z=cam.eyeZ+v.cy*cp+v.cz*sp;
        assert(z<20.f && z>-.2f);
        const unsigned row=unsigned(v.v*CharacterLayers::height/CharacterLayers::cell);
        assert(row!=5 && row!=6 && row!=7 && row!=CharacterLayers::eyeRow &&
               row!=CharacterLayers::bodyRow(CharacterLayers::Region::Head));
        // No headwear or eye/control in front of the camera; low hands/gloves are legitimate.
    }
    // At the same smoothed eye, turning the camera cannot bring the waist
    // back across the aim ray. The boots remain pickable on a steep view.
    for (int i=0;i<8;++i) {
        cam.view.yaw=float(i)*.7853981634f;
        for (float viewPitch : {0.f, -.70f, -1.19f}) {
            cam.view.pitch=viewPitch;
            batch.vertices.clear();
            drawCharacter(batch,actor,cam,true);
            if (viewPitch > -1.f) {
                assert(!pickCentre().cid);
                continue;
            }
            const auto hit=pickCentre();
            assert(hit.cid==id && hit.x==nativeHit.x && hit.y==nativeHit.y);
            AimHit closer{};
            closer.cid=42;
            float nearerDepth=2.f;
            pickTriangles(batch,0,actor,cam,closer,nearerDepth);
            assert(closer.cid==42 && nearerDepth==2.f);
        }
    }
    lightWidth=oldWidth; lightHeight=oldHeight;
    activeCamera=oldCamera;
    puts("3D actor: eight facings, depth, atlas/click bounds, cutouts and own lower body OK");
}

static void checkLocalViewerTie() {
    Camera cam={640,480};cam.view={true,0,0};
    unsigned char rawA[stride]{},rawB[stride]{};
    constexpr uint64_t a=0x919a00000001ull,b=0x919b00000001ull;
    memcpy(rawA+0xc,&a,8);memcpy(rawB+0xc,&b,8);
    Sprite s{rawA,304,224,-4,0,~0u,-1};s.anchor={rawA,s.x,s.y};s.level=currentLevel;
    Sprite t=s;t.data=rawB;t.anchor.icon=rawB;
    bool ambiguous=false;
    std::vector<Sprite> pair{s,t};
    locateViewer(cam,pair,0,true,&ambiguous);assert(ambiguous);
    assert(locateViewer(cam,pair,a,true,&ambiguous)==a&&!ambiguous);
    std::reverse(pair.begin(),pair.end());
    assert(locateViewer(cam,pair,a,true,&ambiguous)==a&&!ambiguous);
    pair={s,s};assert(locateViewer(cam,pair,0,true,&ambiguous)==a&&!ambiguous);
    t.kind=30;pair={s,t};
    assert(locateViewer(cam,pair,0,true,&ambiguous)==a&&!ambiguous);
    puts("Local viewer overlap: ambiguity, stable prior visible id and speech-only exclusion OK");
}

static void checkCharacterCameraOctants() {
    using namespace CharacterLayers;
    const auto* oldCamera=activeCamera;
    auto lw=lightWidth,lh=lightHeight;lightWidth=lightHeight=512;
    unsigned char raw[stride]{};
    const uint64_t id=0x731200000001ull;memcpy(raw+0xc,&id,sizeof(id));
    Sprite actor{raw,-16,-16,-4,0,~0u,-1};
    actor.anchor={raw,-16,-16};actor.level=currentLevel;
    CharacterAppearance model{};
    model.roles=bit(Role::Body);model.regions=bit(Region::Chest);model.ready=true;
    Texture native;native.w=native.h=32;native.alpha.assign(1024,255);
    actor.character=&model;actor.appearance=&native;
    auto &tex=model.texture;tex.w=width;tex.h=height;tex.alpha.assign(size_t(width)*height,255);
    Camera cam{640,480};cam.view={true,0,0};cam.eyeZ=17;activeCamera=&cam;
    constexpr float q=.70710678118f;
    constexpr float xs[]={0,q,1,q,0,-q,-1,-q},ys[]={1,q,0,-q,-1,-q,0,q};
    constexpr unsigned expect[]={1,1|8,8,2|8,2,2|4,4,1|4};
    constexpr float fx[]={0,0,1,-1},fy[]={1,-1,0,0};
    for(unsigned facing=0;facing<4;++facing) {
        model.facing=facing;
        for(unsigned view=0;view<8;++view) {
            cam.eyeX=64.f*(xs[view]*fy[facing]+ys[view]*fx[facing]);
            cam.eyeY=64.f*(-xs[view]*fx[facing]+ys[view]*fy[facing]);
            cam.view.yaw=std::atan2(-cam.eyeX,cam.eyeY);
            Batch batch{&tex,{}};drawCharacter(batch,actor,cam,false);
            assert(!batch.vertices.empty());
            unsigned columns=0;
            for(const auto& vertex:batch.vertices) columns|=1u<<std::min(3u,unsigned(vertex.u*4));
            assert((columns&expect[view])==expect[view]);
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)
                tex.alpha[size_t(y)*width+x]=(expect[view]&(1u<<(x/32)))?uint8_t(255):uint8_t(0);
            float dist=1e30f;AimHit hit{};
            pickTriangles(batch,0,actor,cam,hit,dist);
            assert(hit.cid==id);
            assert(model.facing==facing);
        }
    }
    activeCamera=oldCamera;lightWidth=lw;lightHeight=lh;
    puts("3D camera: eight observer octants for all delivered cardinal body facings OK");
}

static void checkPortableModels() {
    const auto& lib=StructureModels::library();
    const auto* wrench=lib.find(0x065f7f4c2f161a10ull,32,32);
    const auto* pack=lib.find(0x94808f4655b0b38dull,32,32);
    const auto* cola=lib.find(0xea897c14c3f39a92ull,32,32);
    assert(wrench && pack && cola);
    for(auto hint:{wrench,pack,cola}) {
        assert(hint->kind==StructureModels::portableItem && !hint->flags && !hint->turnable);
        assert(hint->count>6 && hint->count<=500);
        float radius=0,z0=1e10f,z1=-1e10f;
        auto faces=lib.faces+hint->first;
        for(unsigned i=0;i<hint->count;++i)for(const auto& point:faces[i].corners) {
            radius=std::max(radius,std::hypot(point[0]/64.f,point[1]/64.f));
            z0=std::min(z0,point[2]/64.f);z1=std::max(z1,point[2]/64.f);
        }
        for(float slot:{3.f,6.f,12.f,100.f}) {
            float scale=portableSlotScale(*hint,slot);
            assert(scale>0&&scale<=1);
            assert(2*radius*scale<=slot+.001f && (z1-z0)*scale<=slot+.001f);
        }
    }
    unsigned char raw[4][stride]{};
    auto make=[&](unsigned index,unsigned type,int plane=-4) {
        auto* a=raw[index];a[12]=uint8_t(type);a[16]=uint8_t(index+1);
        float layer=index?3.f:2.8f;memcpy(a+0x14,&layer,sizeof(layer));
        a[4]=a[6]=32;
        Sprite s{a,-16,-80,plane,0,~0u,-1};
        s.anchor={a,s.x,s.y};s.level=currentLevel;return s;
    };
    auto loose=make(1,2);
    std::vector<Sprite> none;
    assert(portableItemCandidate(loose,none,*wrench));
    auto actor=make(0,1);assert(!portableItemCandidate(actor,none,*wrench));
    auto hud=loose;hud.plane=40;assert(!portableItemCandidate(hud,none,*wrench));
    auto faded=loose;faded.color=0x80ffffff;assert(!portableItemCandidate(faded,none,*wrench));
    auto rotated=loose;rotated.quarterTurn=true;assert(!portableItemCandidate(rotated,none,*wrench));
    auto held=loose;held.parent=0;std::vector<Sprite> hierarchy{actor};
    assert(!portableItemCandidate(held,hierarchy,*wrench));
    hierarchy[0]=make(0,2);assert(!portableItemCandidate(held,hierarchy,*wrench));

    const auto* oldCamera=activeCamera;
    const auto lw=lightWidth,lh=lightHeight;lightWidth=lightHeight=512;
    Texture art;art.w=art.h=32;art.alpha.assign(1024,255);
    Camera cam{640,480};cam.view={true,0,0};cam.eyeZ=24;activeCamera=&cam;
    TileOrigins origins={{currentLevel,{-16,-80}}};
    loose.model=wrench;loose.kind=wrench->kind;loose.appearance=&art;
    auto drink=make(2,2);drink.model=cola;drink.kind=cola->kind;drink.appearance=&art;
    std::vector<Sprite> scene{loose,drink};
    placeLooseItems(scene,origins,cam);
    assert(scene[0].slot.modelAllowed && scene[1].slot.modelAllowed);
    assert(std::abs(scene[0].supportZ-scene[1].supportZ)<.01f);
    assert(scene[0].slot.x!=scene[1].slot.x || scene[0].slot.y!=scene[1].slot.y);
    const float flatSupport=scene[0].supportZ;
    auto table=make(0,2);table.kind=3;
    scene={table,loose,drink};placeOnTables(scene,origins,cam,0);placeLooseItems(scene,origins,cam);
    assert(scene[1].slot.modelAllowed && scene[2].slot.modelAllowed);
    assert(std::abs(scene[1].supportZ-12.25f)<.01f && scene[1].supportZ>flatSupport);
    assert(std::abs(scene[2].supportZ-scene[1].supportZ)<.01f);
    auto &item=scene[1];
    cam.view.yaw=std::atan2(item.slot.x-cam.eyeX,cam.eyeY-item.slot.y);
    cam.view.pitch=std::atan2(item.supportZ+item.slot.size*.15f-cam.eyeZ,
                             std::hypot(item.slot.x-cam.eyeX,item.slot.y-cam.eyeY));
    Batch batch{&art,{}};::sprite(batch,item,cam);assert(!batch.vertices.empty());
    // Aim is constrained to the visible mesh, not its entire native 32px tile.
    for(const auto& vertex:batch.vertices)assert(std::isfinite(vertex.x)&&std::isfinite(vertex.y));
    auto stove=make(0,2);stove.stove=true;stove.kind=15;stove.appearance=&art;
    scene={stove,loose};placeLooseItems(scene,origins,cam);
    assert(!scene[1].slot.modelAllowed);
    auto locker=make(0,2);locker.kind=21;locker.appearance=&art;
    auto lockerModel=lib.find(0x4cef21844267a5c6ull,32,32);
    assert(lockerModel);
    locker.model=lockerModel; // actual library faces rather than malformed synthetic count
    scene={locker,loose};placeLooseItems(scene,origins,cam);
    assert(!scene[1].slot.modelAllowed);
    activeCamera=oldCamera;lightWidth=lw;lightHeight=lh;
    puts("Portable world mesh admission, floor/table grouping and storage/stove fallback OK");
}


static bool characterTestOption(const wchar_t* key) {
    wchar_t val[4]{}; return GetEnvironmentVariableW(key,val,4)==1 && val[0]==L'1';
}

// A real D3D9 offscreen colour+depth target shared by our A/B samples. The
// renderer's own pre-transformed vertices, alpha test and atlas textures feed
// Direct3D. This is not a DreamSeeker screen or a full map/lighting pass.
static std::vector<unsigned char> captureCharacterTarget(IDirect3DDevice9* device,
        Sprite actor, unsigned facing, bool local, const wchar_t* name, float localPitch=-1.19f, const Camera* supplied=nullptr,
        const std::vector<Sprite>* world=nullptr, bool requireNativeAim=true,
        bool* nativeAimOk=nullptr, bool writeCapture=true) {
    const unsigned w=480,h=420;
    const Camera* oldCamera=activeCamera;
    const auto sw=lightWidth,sh=lightHeight;lightWidth=lightHeight=512;
    Camera cam={float(w),float(h)};cam.view={true,0,local?localPitch:0.f};cam.eyeZ=local?24.f:17.f;
    cam.eyeX=cam.eyeY=0;if(supplied)cam=*supplied;activeCamera=&cam;
    if(actor.character) actor.character->facing=facing;
    if(!local&&!supplied) {
        const float ox=actor.x-actor.anchor.x,oy=actor.y-actor.anchor.y;
        actor.anchor.x=-16;actor.anchor.y=-64;actor.x=-16+ox;actor.y=-64+oy;
    }
    actor.level=currentLevel;actor.color=~0u;
    Texture* tex=actor.character?&actor.character->texture:(actor.viewAppearance?actor.viewAppearance:actor.appearance);
    assert(tex&&tex->gpu);
    Batch batch{tex,{}};
    if(actor.character) drawCharacter(batch,actor,cam,local);
    else ::sprite(batch,actor,cam);
    assert(!batch.vertices.empty());

    IDirect3DSurface9 *target=nullptr,*depth=nullptr,*readback=nullptr,*oldTarget=nullptr,*oldDepth=nullptr;
    device->GetRenderTarget(0,&oldTarget);device->GetDepthStencilSurface(&oldDepth);
    assert(SUCCEEDED(device->CreateRenderTarget(w,h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,nullptr)));
    assert(SUCCEEDED(device->CreateDepthStencilSurface(w,h,D3DFMT_D16,D3DMULTISAMPLE_NONE,0,TRUE,&depth,nullptr)));
    assert(SUCCEEDED(device->SetRenderTarget(0,target)));
    assert(SUCCEEDED(device->SetDepthStencilSurface(depth)));
    D3DVIEWPORT9 vp{0,0,w,h,0,1};assert(SUCCEEDED(device->SetViewport(&vp)));
    const DWORD bg=0xff23323e;
    assert(SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,bg,1,0)));
    assert(SUCCEEDED(device->SetFVF(fvf)));
    device->SetPixelShader(nullptr);
    device->SetVertexShader(nullptr);
    device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
    device->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);
    device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_ALPHATESTENABLE,TRUE);
    device->SetRenderState(D3DRS_ALPHAREF,8);
    device->SetRenderState(D3DRS_ALPHAFUNC,D3DCMP_GREATER);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_POINT);
    device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_POINT);
    device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
    device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    device->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);
    device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    device->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    device->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    device->SetTexture(0,tex->gpu);
    assert(SUCCEEDED(device->BeginScene()));
    assert(SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(batch.vertices.size()/3),
                              batch.vertices.data(),sizeof(Vertex))));
    if(actor.character&&actor.character->hasExtras&&!local){
        Batch extras{&actor.character->extras,{}};drawCharacterExtras(extras,actor,cam);
        assert(!extras.vertices.empty());device->SetTexture(0,extras.texture->gpu);
        assert(SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(extras.vertices.size()/3),extras.vertices.data(),sizeof(Vertex))));
    }
    if(world) {
        for(size_t i=1;i<world->size();++i) {
            const auto& prop=(*world)[i];
            Batch extra{prop.appearance,{}};
            ::sprite(extra,prop,cam);
            if(!extra.vertices.empty()){
                device->SetTexture(0,extra.texture->gpu);
                assert(SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(extra.vertices.size()/3),
                          extra.vertices.data(),sizeof(Vertex))));
            }
        }
    }
    assert(SUCCEEDED(device->EndScene()));
    device->SetTexture(0,nullptr);
    assert(SUCCEEDED(device->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&readback,nullptr)));
    assert(SUCCEEDED(device->GetRenderTargetData(target,readback)));
    D3DLOCKED_RECT lock{};
    assert(SUCCEEDED(readback->LockRect(&lock,nullptr,D3DLOCK_READONLY)));
    std::vector<unsigned char> bytes(w*h*4);unsigned coloured=0;
    for(unsigned y=0;y<h;++y) {
        memcpy(bytes.data()+y*w*4,static_cast<const unsigned char*>(lock.pBits)+y*lock.Pitch,w*4);
        for(unsigned x=0;x<w;++x) {
            const auto* px=bytes.data()+(size_t(y)*w+x)*4;
            if(px[0]!=(bg&255)||px[1]!=((bg>>8)&255)||px[2]!=((bg>>16)&255)) ++coloured;
        }
    }
    assert(coloured>100 && coloured<w*h*3/4); // neither blank nor clipping entire screen.
    readback->UnlockRect();
    device->SetRenderTarget(0,oldTarget);device->SetDepthStencilSurface(oldDepth);
    readback->Release();depth->Release();target->Release();if(oldTarget)oldTarget->Release();if(oldDepth)oldDepth->Release();

    if(actor.character && !local) {
        AimHit hit{};float dist=1e30f;pickTriangles(batch,0,actor,cam,hit,dist);
        const int px=int(hit.x-(actor.x-actor.visualOffsetX));
        const int py=int(hit.y-(actor.y-actor.visualOffsetY));
        const bool aimOk=hit.cid==field<uint64_t>(actor.data,0xc) && actor.appearance &&
            hit.x>=actor.anchor.x && hit.x<actor.anchor.x+32 && px>=0 && py>=0 &&
            px<int(actor.appearance->w) && py<int(actor.appearance->h) &&
            actor.appearance->alpha[size_t(py)*actor.appearance->w+px]>8;
        if(nativeAimOk)*nativeAimOk=aimOk;
        if(requireNativeAim)assert(aimOk);
    }
    wchar_t directory[MAX_PATH]{};
    DWORD pathLength=GetEnvironmentVariableW(L"PRIMERA_CHARACTER_CAPTURE_DIR",directory,MAX_PATH);
    if(writeCapture && pathLength && pathLength<MAX_PATH){
        std::wstring path=std::wstring(directory)+L"\\"+name+L".bmp";
        BITMAPFILEHEADER fh{};fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(BITMAPINFOHEADER);
        fh.bfSize=fh.bfOffBits+DWORD(bytes.size());
        BITMAPINFOHEADER ih{};ih.biSize=sizeof(ih);ih.biWidth=w;ih.biHeight=-LONG(h);ih.biPlanes=1;ih.biBitCount=32;
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(file!=INVALID_HANDLE_VALUE);
        DWORD written=0;assert(WriteFile(file,&fh,sizeof(fh),&written,nullptr)&&written==sizeof(fh));
        assert(WriteFile(file,&ih,sizeof(ih),&written,nullptr)&&written==sizeof(ih));
        assert(WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size());CloseHandle(file);
    }
    activeCamera=oldCamera;lightWidth=sw;lightHeight=sh;
    printf("D3D9 output: %ls, %u coloured pixels, %zu vertices\n",name,coloured,batch.vertices.size());
    return bytes;
}


#include "check_model_facing.h"
#include "check_mannequin_qa.h"
#include "check_environment_qa.h"

static void checkPortableDevice(IDirect3DDevice9* device) {
    wchar_t directory[MAX_PATH]{};
    DWORD n=GetEnvironmentVariableW(L"PRIMERA_PORTABLE_QA_DIR",directory,MAX_PATH);
    if(!n||n>=MAX_PATH)return; // Optional pinned input; no fake replacement textures.
    const wchar_t* names[]={L"wrench",L"backpack",L"cola",L"table"};
    const uint64_t hashes[]={0x065f7f4c2f161a10ull,0x94808f4655b0b38dull,0xea897c14c3f39a92ull,0xce02fff5ed0ca811ull};
    Texture texturesForTest[4];
    unsigned char raw[4][stride]{};
    std::vector<Sprite> objects;
    for(unsigned i=0;i<4;++i) {
        auto& t=texturesForTest[i];t.w=t.h=32;t.rgba.resize(4096);t.alpha.resize(1024);
        std::wstring path=std::wstring(directory)+L"\\"+names[i]+L".rgba";
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        assert(file!=INVALID_HANDLE_VALUE);
        DWORD bytes=0;
        assert(ReadFile(file,t.rgba.data(),4096,&bytes,nullptr)&&bytes==4096);
        CloseHandle(file);
        assert(CharacterLayers::fingerprint32(t.rgba.data())==hashes[i]);
        assert(SUCCEEDED(device->CreateTexture(32,32,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t.gpu,nullptr)));
        D3DLOCKED_RECT lock{};assert(SUCCEEDED(t.gpu->LockRect(0,&lock,nullptr,0)));
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
            const auto* a=t.rgba.data()+(size_t(y)*32+x)*4;
            auto* b=static_cast<unsigned char*>(lock.pBits)+y*lock.Pitch+x*4;
            b[0]=a[2];b[1]=a[1];b[2]=a[0];t.alpha[y*32+x]=b[3]=a[3];
        }
        t.gpu->UnlockRect(0);
        auto* icon=raw[i];icon[12]=2;icon[16]=uint8_t(i+1);icon[4]=icon[6]=32;
        float layer=i==3?2.8f:3.f;memcpy(icon+0x14,&layer,4);
        Sprite obj{icon,-16,-48,-4,0,~0u,-1};
        obj.anchor={icon,obj.x,obj.y};obj.level=currentLevel;obj.appearance=&t;
        obj.model=StructureModels::library().find(hashes[i],32,32);assert(obj.model);
        obj.kind=obj.model->kind;assert(obj.kind==(i==3?3:StructureModels::portableItem));
        objects.push_back(obj);
    }
    const auto* oldCamera=activeCamera;
    const auto lw=lightWidth,lh=lightHeight;lightWidth=lightHeight=512;
    for(bool table:{false,true}) {
        Camera camera{480,420};camera.eyeX=-19;camera.eyeY=5;camera.eyeZ=24;
        camera.view={true,std::atan2(-camera.eyeX,camera.eyeY+32.f),table?-.27f:-.55f};
        activeCamera=&camera;
        TileOrigins origins={{currentLevel,{-16,-48}}};
        auto scene=objects;if(!table)scene.pop_back();
        if(table)placeOnTables(scene,origins,camera,0);
        placeLooseItems(scene,origins,camera);
        for(unsigned i=0;i<3;++i) {
            auto &obj=scene[i];
            assert(obj.slot.modelAllowed && std::abs(obj.supportZ-(table?12.25f:0.f))<.1f);
            // Seek a centre ray that hits actual opaque source material; a
            // thin diagonal tool may legitimately miss its nominal centre.
            Camera probe=camera;
            // Invert the camera transform of each visible triangle centroid,
            // so even a thin wrench/table slot is tested at its actual mesh,
            // not an guessed fraction of the visual allocation.
            bool picked=false;activeCamera=&camera;
            Batch projected{obj.appearance,{}};::sprite(projected,obj,camera);
            const float sy=std::sin(camera.view.yaw),cy=std::cos(camera.view.yaw);
            const float sp=std::sin(camera.view.pitch),cp=std::cos(camera.view.pitch);
            for(const auto& v:projected.vertices){
                const float worldZ=camera.eyeZ+v.cy*cp+v.cz*sp;
                assert(worldZ>=obj.supportZ-.02f && worldZ<=obj.supportZ+obj.slot.size+.02f);
            }
            for(size_t tri=0;tri+2<projected.vertices.size()&&!picked;tri+=3) {
                const auto &a=projected.vertices[tri],&b=projected.vertices[tri+1],&c=projected.vertices[tri+2];
                float x=(a.cx+b.cx+c.cx)/3.f,y=(a.cy+b.cy+c.cy)/3.f,z=(a.cz+b.cz+c.cz)/3.f;
                float ahead=z*cp-y*sp, dz=y*cp+z*sp;
                float dx=x*cy+ahead*sy,dy=x*sy-ahead*cy;
                probe.view.yaw=std::atan2(dx,-dy);
                probe.view.pitch=std::atan2(dz,std::hypot(dx,dy));
                activeCamera=&probe;
                Batch b2{obj.appearance,{}};::sprite(b2,obj,probe);
                AimHit hit{};float depth=1e30f;pickTriangles(b2,0,obj,probe,hit,depth);
                if(hit.cid){assert(hit.cid==field<uint64_t>(obj.data,0xc));picked=true;}
            }
            if(!picked){fprintf(stderr,"Portable pick failed: item %u, table=%d, vertices=%zu\n",i,int(table),projected.vertices.size());}
            assert(picked);
        }
        activeCamera=&camera;
        captureCharacterTarget(device,scene.front(),0,false,table?L"stage3-portable-table":L"stage3-portable-floor",
            -1.19f,&camera,&scene);
    }
    activeCamera=oldCamera;lightWidth=lw;lightHeight=lh;
    for(auto& t:texturesForTest)t.gpu->Release();
    puts("D3D9 controlled world props: real wrench/backpack/can floor+table geometry and opaque native picking OK");
}

// Optional isolated Windows D3D9 upload/readback from the actual DMI resources.
// No hooks, live DreamSeeker, accounts or network. A never-shown test window.
static void checkCharacterDevice() {
    if (!characterTestOption(L"PRIMERA_TEST_CHARACTER_DEVICE")) return;
    using R=CharacterLayers::Role; using G=CharacterLayers::Region;
    // Chest, head, both legs, arms, hands, eyes, beard, hair, uniform, shoes,
    // outerwear, gloves and headwear. All from pinned visible DMI source.
    const uint64_t hashes[] = {
      0xcf28781e655e5327ull,0xe3c3c3a1f50de8aeull,0xe0b18ce02b4b9173ull,0x49cc97970089504full,
      0x6583569726dfd9ccull,0x5cec33eb8eb21ef0ull,0x4f7e1544dfc1c0e4ull,0xfb004caec09c50ccull,
      0xfb07ee2cedbbf641ull,0x9319dbbe7287177eull,0xa4ae14a1eaa5aeacull,0x55fe4796c6011484ull,
      0xf4621b245fe60d71ull,0x70c39fb21436d9f4ull,0x7e7d3045ace43115ull,0x6619607dbdba00f9ull,
      0xd55fafa1c52ffbe1ull,0xc85bebe72dfed2b9ull,
      0xe56056e7861cae2aull,0xeecfc1c62a987bcdull,0xf5cd7dbdc5394106ull,0x9e8c020b8ead5e41ull,
      0xd61c1ce575eb9384ull,0xdb7f16e14e6dc476ull,0xcd1efbd8834a07dfull,0x3c6ce093c12aa075ull};
    constexpr unsigned layerCount=unsigned(std::size(hashes));
    const R expected[]={R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,
        R::Eyes,R::FacialHair,R::Hair,R::Uniform,R::Shoes,R::Outer,R::Gloves,R::Headwear,R::Headwear,R::Headwear,
        R::Detail,R::Detail,R::Detail,R::Overlay,R::Overlay,R::Detail,R::Unknown,R::Detail};
    const unsigned skin=0xff8ac5e8u;
    const unsigned colours[]={skin,skin,skin,skin,skin,skin,skin,skin,
        0xffe0a050u,0xff254373u,0xff254373u,~0u,~0u,~0u,~0u,~0u,~0u,~0u,
        ~0u,~0u,~0u,~0u,~0u,~0u,~0u,0xff254373u};
    auto d3d=Direct3DCreate9(D3D_SDK_VERSION); assert(d3d);
    HWND window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,48,48,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(window);
    D3DPRESENT_PARAMETERS pp{}; pp.BackBufferWidth=48; pp.BackBufferHeight=48;
    pp.BackBufferFormat=D3DFMT_UNKNOWN; pp.BackBufferCount=1;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD; pp.Windowed=TRUE; pp.hDeviceWindow=window;
    IDirect3DDevice9* device=nullptr;
    HRESULT result=d3d->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,
                                  D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&device);
    if(FAILED(result)) result=d3d->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_REF,window,
                                  D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&device);
    assert(SUCCEEDED(result)&&device);
    // Run an independently prepared source-driven mannequin batch on the
    // same offscreen device without the older embedded synthetic outfit.
    // The default canonical suite still exercises every existing assertion.
    if(characterTestOption(L"PRIMERA_MANNEQUIN_ONLY")) {
        checkMannequinDevice(device);
        device->Release();d3d->Release();DestroyWindow(window);return;
    }
    const bool savedEnabled=enabled.exchange(true);
    const bool savedModels=modelPreference().active.exchange(true);
    const auto& views=DirectionalViews::index();
    unsigned char icons[layerCount][stride]{};
    constexpr uint64_t id=0x6eed00000001ull;
    for(unsigned i=0;i<layerCount;++i) {
        unsigned image=55000+i; memcpy(icons[i],&image,4);
        memcpy(icons[i]+0xc,&id,sizeof(id));
        assert(!textures.count(image));
        auto &t=textures[image]; t.w=t.h=i==22?64u:32u;t.checked=frames;t.hash=hashes[i];
        t.characterHint=CharacterLayers::classify(t.hash,t.w,t.h);
        if(t.characterHint.role!=expected[i]) printf("Layer %u: actual %u, expected %u\n",i,unsigned(t.characterHint.role),unsigned(expected[i]));
        assert(t.characterHint.role==expected[i]);
        t.directions=views.find(t.hash,t.w,t.h); assert(t.directions);
        bool decoded=false;
        for(unsigned d=0;d<t.directions->dirs && !decoded;++d)
            if(t.directions->mask&(1u<<d))
                decoded=views.decode(views.offset(*t.directions,d),t.w*t.h,t.rgba);
        assert(decoded && t.rgba.size()==size_t(t.w)*t.h*4);
        uint64_t actualHash=14695981039346656037ull;
        for(size_t j=0;j<t.rgba.size();++j)actualHash=(actualHash^(t.rgba[j|3]?t.rgba[j]:uint8_t(0)))*1099511628211ull;
        assert(t.hash==actualHash);t.hasSourceAlpha=true;
        t.alpha.resize(size_t(t.w)*t.h);for(unsigned j=0;j<t.w*t.h;++j)t.alpha[j]=t.rgba[j*4+3];
        assert(SUCCEEDED(device->CreateTexture(t.w,t.h,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t.gpu,nullptr)));
    }
    auto scene=[&](unsigned count,bool self,bool wantModel=true,unsigned alpha=255,bool prone=false,int replacementHat=-1,const std::vector<unsigned>& additions={},
                   float observerX=0.f,float observerY=0.f,bool allowCharacterModels=true) {
        std::vector<Sprite> sprites;
        std::vector<unsigned> indexes;
        for(unsigned i=0;i<count;++i) indexes.push_back(i==15&&replacementHat>=0?unsigned(replacementHat):i);
        indexes.insert(indexes.end(),additions.begin(),additions.end());
        for(unsigned i=0;i<indexes.size();++i) {
            const unsigned source=indexes[i];
            Sprite s{icons[source], -16, -64, -4, i, (colours[source]&0xffffffu) | (alpha<<24), -1};
            s.anchor={icons[0],-16,-64};s.level=currentLevel;
            if(source==22){s.x-=16;s.y-=16;}
            s.lying=prone;
            sprites.push_back(s);
        }
        assembleAppearances(device,nullptr,nullptr,sprites,observerX,observerY,self?id:0,allowCharacterModels);
        const auto& root=sprites.front();
        assert(root.appearance && root.appearance->gpu);
        if(bool(root.character)!=wantModel){
            const unsigned reason=characterAppearances.empty()?255u:unsigned(characterAppearances.begin()->second.result);
            fprintf(stderr,"Embedded outfit mismatch count=%u hat=%d extras=%zu alpha=%u prone=%u expected=%u actual=%u reason=%u\n",
                    count,replacementHat,additions.size(),alpha,unsigned(prone),unsigned(wantModel),unsigned(root.character!=nullptr),reason);
            fflush(stderr);
        }
        assert(bool(root.character)==wantModel);
        return root;
    };
    auto read=[&](CharacterAppearance* a){
        assert(a && a->ready && a->texture.gpu && a->texture.w==CharacterLayers::width && a->texture.h==CharacterLayers::height);
        assert((a->regions&CharacterLayers::bit(G::Chest))&&(a->regions&CharacterLayers::bit(G::Head)));
        D3DLOCKED_RECT rect{}; assert(SUCCEEDED(a->texture.gpu->LockRect(0,&rect,nullptr,D3DLOCK_READONLY)));
        const size_t rowBytes=CharacterLayers::width*4;
        std::vector<unsigned char> bytes(size_t(CharacterLayers::height)*rowBytes);
        for(unsigned y=0;y<CharacterLayers::height;++y)
            memcpy(bytes.data()+y*rowBytes,static_cast<unsigned char*>(rect.pBits)+y*rect.Pitch,rowBytes);
        assert(SUCCEEDED(a->texture.gpu->UnlockRect(0)));
        return bytes;
    };
    auto prev=read(scene(8,false).character);
    for(unsigned n=9;n<=11;++n) {
        auto current=read(scene(n,n==11).character);
        unsigned front=0,back=0;
        unsigned oy=n==11?unsigned(CharacterLayers::row(R::Hair))*32:0;
        for(unsigned y=oy;y<oy+32;++y) for(unsigned x=0;x<64;++x) {
            const size_t offset=(size_t(y)*CharacterLayers::width+x)*4;
            if(memcmp(prev.data()+offset,current.data()+offset,4)) (x<32?front:back)++;
        }
        assert(front>0);
        if(n<=10)assert(!back);else assert(back>0);
        prev=std::move(current);
    }
    auto bare=scene(11,false);
    auto naked=captureCharacterTarget(device,bare,0,false,L"bare-front");
    captureCharacterTarget(device,bare,1,false,L"hair-rear");
    auto coat=scene(15,false);
    auto dressed=captureCharacterTarget(device,coat,0,false,L"dressed-front");assert(dressed!=naked);
    captureCharacterTarget(device,coat,5,false,L"dressed-quarter");
    auto capped=scene(16,false);
    auto hat=captureCharacterTarget(device,capped,0,false,L"hat-front");assert(hat!=dressed);
    const bool savedFace=modelPreference().facePlayer;
    modelPreference().facePlayer=true;
    auto faceOptionActor=scene(16,false);
    assert(faceOptionActor.character && !faceOptionActor.facePlayerEligible);
    const auto faceOptionImage=captureCharacterTarget(device,faceOptionActor,0,false,L"stage4-character-on");
    assert(hat==faceOptionImage);
    modelPreference().facePlayer=savedFace;
    // Fixed 480x420 local fixture. Protect both the open view at -40 deg
    // and the visible boots below it. The previous pose covered 9018 pixels
    // in this central third and let the waist hide most of the boots.
    auto centralCoverage=[](const std::vector<unsigned char>& pixels) {
        unsigned total=0;
        for (unsigned y=140;y<280;++y) for (unsigned x=160;x<320;++x) {
            const auto *p=pixels.data()+4*(480*y+x);
            total+=p[0]!=0x3e || p[1]!=0x32 || p[2]!=0x23;
        }
        return total;
    };
    const auto steep=centralCoverage(captureCharacterTarget(device,capped,0,true,L"own-view"));
    const auto shallow=centralCoverage(captureCharacterTarget(device,capped,0,true,L"own-shallow",-.70f));
    assert(steep>4000 && steep<12000 && shallow==0);
    auto bareHead=read(scene(15,false).character);
    auto swat=scene(16,false,true,255,false,16);
    auto closedAtlas=read(swat.character);
    auto closed=captureCharacterTarget(device,swat,0,false,L"swat-closed");
    auto roman=scene(16,false,true,255,false,17);
    auto openAtlas=read(roman.character);
    auto open=captureCharacterTarget(device,roman,0,false,L"roman-open");
    // The native left-eye pixel is preserved in the open helmet, but the
    // closed helmet must no longer present the original iris colour below.
    size_t eyeOffset=(size_t(6)*CharacterLayers::width+14)*4;
    if(!memcmp(bareHead.data()+eyeOffset,closedAtlas.data()+eyeOffset,4)) {
        eyeOffset=(size_t(6)*CharacterLayers::width+16)*4;
    }
    assert(memcmp(bareHead.data()+eyeOffset,closedAtlas.data()+eyeOffset,4));
    assert(!memcmp(bareHead.data()+eyeOffset,openAtlas.data()+eyeOffset,4));
    assert(closed!=open);
    // Representative actual character who wore a common uniform, a gas mask,
    // backpack, PDA and a normal/oversized held item. Only observed layers are
    // used; the held art stays a native extra, not an invented ground model.
    auto ordinary=scene(13,false,true,255,false,-1,{18,19,20,21});
    assert(ordinary.character && ordinary.character->hasExtras);
    captureCharacterTarget(device,ordinary,0,false,L"ordinary-mask-pack-pda-held");
    auto ordinaryWithoutHeld=scene(13,false,true,255,false,-1,{18,19,20});
    assert(ordinaryWithoutHeld.character && !ordinaryWithoutHeld.character->hasExtras);
    auto oversized=scene(13,false,true,255,false,-1,{18,19,20,22});
    assert(oversized.character && oversized.character->hasExtras && oversized.character->extras.w>=64);
    captureCharacterTarget(device,oversized,0,false,L"ordinary-large-held");
    auto complexHair=scene(10,false,true,255,false,-1,{25});
    assert(complexHair.character && !(complexHair.character->roles & CharacterLayers::bit(R::Hair)) && !complexHair.character->hairProfile.valid());
    captureCharacterTarget(device,complexHair,5,false,L"complex-hair-flat");
    auto ghost=scene(0,false,false,255,false,-1,{24});
    assert(!ghost.character);
    // The pickaxe overlay is genuine SE art with only five nonblank native
    // directions. A dirs4 torso remains cardinal; its detail is not evidence
    // to rotate the whole mannequin diagonally.
    auto diagonalDetail=scene(13,false,true,255,false,-1,{23});
    assert(diagonalDetail.character && diagonalDetail.character->facing==0);
    auto reused=scene(16,false);
    assert(reused.character==capped.character);
    // Recompose after visible gear changes; zero alpha and transformed images
    // must remain a native fallback rather than becoming solid mannequins.
    // A rejected actor must be the complete native aggregate at every
    // observer angle, not a partial directional replay. Exercise the actual
    // assembleAppearances path with pinned art, translucent/unknown/prone
    // rejection and the explicit viewer-ambiguity gate. The 64px attached
    // item and native pick coordinates must remain part of the receipt.
    auto rejected=[&](unsigned alpha,bool prone,bool allow,const std::vector<unsigned>& extras) {
        const auto native=scene(16,false,false,alpha,prone,-1,extras,0.f,0.f,allow);
        const auto rgba=native.appearance->rgba,mask=native.appearance->alpha;
        const unsigned w=native.appearance->w,h=native.appearance->h;
        for(unsigned angle=0;angle<8;++angle) {
            const float a=angle*.7853981634f;
            const auto seen=scene(16,false,false,alpha,prone,-1,extras,
                                  std::sin(a)*48.f,-48.f+std::cos(a)*48.f,allow);
            assert(!seen.viewAppearance && seen.appearance->rgba==rgba && seen.appearance->alpha==mask);
            assert(seen.appearance->w==w && seen.appearance->h==h && seen.x==native.x && seen.y==native.y);
            assert(field<uint64_t>(seen.data,0xc)==id);
        }
    };
    rejected(64,false,true,{22});
    rejected(255,true,true,{});
    rejected(255,false,false,{18,21});
    auto& unfamiliar=textures[55015];const auto classified=unfamiliar.characterHint;
    unfamiliar.characterHint={};unfamiliar.hash^=1;
    rejected(255,false,true,{});
    unfamiliar.characterHint=classified;unfamiliar.hash^=1;
    modelPreference().active=false;
    const auto f9Side=scene(16,false,false,255,false,-1,{},48.f,-48.f);
    assert(f9Side.viewAppearance && f9Side.viewAppearance!=f9Side.appearance); // legacy F9-off comparison
    auto f9=scene(16,false,false);
    auto flat=captureCharacterTarget(device,f9,0,false,L"f9-sprite");assert(flat!=hat);
    modelPreference().active=savedModels; enabled=savedEnabled;
    for(unsigned i=0;i<layerCount;++i){auto it=textures.find(55000+i);it->second.gpu->Release();textures.erase(it);}
    for(auto dict:{&appearances,&viewAppearances}) {
        for(auto it=dict->begin();it!=dict->end();) {
            if(it->second.gpu)it->second.gpu->Release();
            it=dict->erase(it);
        }
    }
    trimCharacters(true);
    checkPortableDevice(device);
    checkModelFacingDevice(device);
    checkEnvironmentDevice(device);
    checkMannequinDevice(device);
    device->Release();d3d->Release();DestroyWindow(window);
    puts("D3D9 controlled actor: real body/garments/face/hair, culling/depth/alpha, native click, local and F9, translucent/unknown/prone fallback OK");
}

static void timeCharacterRenderer() {
    if (!characterTestOption(L"PRIMERA_BENCH_CHARACTERS")) return;
    const auto* oldCamera=activeCamera;
    const auto savedW=lightWidth,savedH=lightHeight;lightWidth=lightHeight=512;
    Camera cam={640,480};cam.view={true,0,0};cam.eyeZ=17;activeCamera=&cam;
    unsigned char raw[stride]{}; constexpr uint64_t id=0x6eee00000001ull;
    memcpy(raw+0xc,&id,8);
    CharacterAppearance a{};a.roles=CharacterLayers::bit(CharacterLayers::Role::Body);a.regions=~0u;a.ready=true;
    auto& t=a.texture;t.w=CharacterLayers::width;t.h=CharacterLayers::height;t.alpha.assign(size_t(t.w)*t.h,255);
    Batch b={&t,{}}; Sprite s={raw,-16,-96,-4,0,~0u,-1};s.level=currentLevel;s.character=&a;
    LARGE_INTEGER freq{}; QueryPerformanceFrequency(&freq);
    // Warmed emitter + clipper + CPU picker; isolated repeated actors, not DrawPrimitive, a server or FPS.
    for(unsigned count:{1u,10u,30u}) {
        std::vector<double> ms; double vertices=0;
        for(unsigned repeat=0;repeat<53;++repeat) {
            LARGE_INTEGER start{},stop{};QueryPerformanceCounter(&start);
            AimHit hit{}; float nearDepth=1e30f; size_t n=0;
            for(unsigned i=0;i<count;++i) {
                a.facing=(i+repeat)%8;
                s.anchor={raw,float(int(i%5)-2)*15.f-16.f,-96.f-float(i/5)*14.f};
                s.x=s.anchor.x;s.y=s.anchor.y;b.vertices.clear();
                drawCharacter(b,s,cam,false);pickTriangles(b,0,s,cam,hit,nearDepth);
                n+=b.vertices.size();
            }
            QueryPerformanceCounter(&stop);
            if(repeat>=3){ms.push_back(1000.*double(stop.QuadPart-start.QuadPart)/double(freq.QuadPart));vertices+=n;}
        }
        std::sort(ms.begin(),ms.end());
        printf("Character CPU fixture: %u actors, %.0f vertices; p50 %.3f ms, p95 %.3f ms (50 repeats; no GPU/frame pacing)\n",
            count,vertices/ms.size(),ms[24],ms[47]);
    }
    activeCamera=oldCamera;lightWidth=savedW;lightHeight=savedH;
}
