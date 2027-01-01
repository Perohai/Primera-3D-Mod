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
        assert(v.v<32.f/CharacterLayers::height);
    }
    appearance.regions=~0u; appearance.roles=~0u;

    // The local viewpoint leaves out the head and upper body. At steep downward
    // pitch, genuinely visible feet/garments remain after near/frustum clip.
    cam.view.pitch=-1.19f; cam.eyeZ=24; render(true);
    const float sp=std::sin(cam.view.pitch),cp=std::cos(cam.view.pitch);
    for(const auto& v:batch.vertices) {
        const float z=cam.eyeZ+v.cy*cp+v.cz*sp;
        assert(z<20.f && z>-.2f);
        const int row=std::min(6,int(v.v*7));
        assert(row!=5 && row!=6); // No headwear in front of the eye; low hands/gloves are legitimate.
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
static bool characterTestOption(const wchar_t* key) {
    wchar_t val[4]{}; return GetEnvironmentVariableW(key,val,4)==1 && val[0]==L'1';
}

// A real D3D9 offscreen colour+depth target shared by our A/B samples. The
// renderer's own pre-transformed vertices, alpha test and atlas textures feed
// Direct3D. This is not a DreamSeeker screen or a full map/lighting pass.
static std::vector<unsigned char> captureCharacterTarget(IDirect3DDevice9* device,
        Sprite actor, unsigned facing, bool local, const wchar_t* name, float localPitch=-1.19f) {
    const unsigned w=480,h=420;
    const Camera* oldCamera=activeCamera;
    const auto sw=lightWidth,sh=lightHeight;lightWidth=lightHeight=512;
    Camera cam={float(w),float(h)};cam.view={true,0,local?localPitch:0.f};cam.eyeZ=local?24.f:17.f;
    cam.eyeX=cam.eyeY=0;activeCamera=&cam;
    if(actor.character) actor.character->facing=facing;
    if(!local) { actor.x=actor.anchor.x=-16;actor.y=actor.anchor.y=-64; }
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
        assert(hit.cid==field<uint64_t>(actor.data,0xc));
        assert(actor.appearance&&hit.x>=actor.anchor.x && hit.x<actor.anchor.x+32);
        unsigned px=unsigned(hit.x-(actor.x-actor.visualOffsetX));
        unsigned py=unsigned(hit.y-(actor.y-actor.visualOffsetY));
        assert(px<actor.appearance->w && py<actor.appearance->h);
        assert(actor.appearance->alpha[size_t(py)*actor.appearance->w+px]>8);
    }
    wchar_t directory[MAX_PATH]{};
    DWORD pathLength=GetEnvironmentVariableW(L"PRIMERA_CHARACTER_CAPTURE_DIR",directory,MAX_PATH);
    if(pathLength && pathLength<MAX_PATH){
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
      0xfb07ee2cedbbf641ull,0x9319dbbe7287177eull,0x3c6ce093c12aa075ull,0x55fe4796c6011484ull,
      0xf4621b245fe60d71ull,0x70c39fb21436d9f4ull,0x7e7d3045ace43115ull,0x6619607dbdba00f9ull,
      0xd55fafa1c52ffbe1ull,0xc85bebe72dfed2b9ull};
    constexpr unsigned layerCount=unsigned(std::size(hashes));
    const R expected[]={R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,R::Body,
        R::Eyes,R::FacialHair,R::Hair,R::Uniform,R::Shoes,R::Outer,R::Gloves,R::Headwear,R::Headwear,R::Headwear};
    const unsigned skin=0xff8ac5e8u;
    const unsigned colours[]={skin,skin,skin,skin,skin,skin,skin,skin,
        0xffe0a050u,0xff254373u,0xff254373u,~0u,~0u,~0u,~0u,~0u,~0u,~0u};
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
    const bool savedEnabled=enabled.exchange(true);
    const bool savedModels=modelPreference().active.exchange(true);
    const auto& views=DirectionalViews::index();
    unsigned char icons[layerCount][stride]{};
    constexpr uint64_t id=0x6eed00000001ull;
    for(unsigned i=0;i<layerCount;++i) {
        unsigned image=55000+i; memcpy(icons[i],&image,4);
        memcpy(icons[i]+0xc,&id,sizeof(id));
        assert(!textures.count(image));
        auto &t=textures[image]; t.w=t.h=32;t.checked=frames;t.hash=hashes[i];
        t.characterHint=CharacterLayers::classify(t.hash,32,32);
        if(t.characterHint.role!=expected[i]) printf("Layer %u: actual %u, expected %u\n",i,unsigned(t.characterHint.role),unsigned(expected[i]));
        assert(t.characterHint.role==expected[i]);
        t.directions=views.find(t.hash,32,32); assert(t.directions);
        bool decoded=false;
        for(unsigned d=0;d<t.directions->dirs && !decoded;++d)
            if(t.directions->mask&(1u<<d))
                decoded=views.decode(views.offset(*t.directions,d),1024,t.rgba)
                       && CharacterLayers::fingerprint32(t.rgba.data())==t.hash;
        assert(decoded && t.rgba.size()==4096); t.hasSourceAlpha=true;
        t.alpha.resize(1024);for(unsigned j=0;j<1024;++j)t.alpha[j]=t.rgba[j*4+3];
        assert(SUCCEEDED(device->CreateTexture(32,32,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t.gpu,nullptr)));
    }
    auto scene=[&](unsigned count,bool self,bool wantModel=true,unsigned alpha=255,bool prone=false,int replacementHat=-1) {
        std::vector<Sprite> sprites;
        for(unsigned i=0;i<count;++i) {
            const unsigned source=i==15&&replacementHat>=0?unsigned(replacementHat):i;
            Sprite s{icons[source], -16, -64, -4, i, (colours[source]&0xffffffu) | (alpha<<24), -1};
            s.anchor={icons[0],s.x,s.y};s.level=currentLevel;
            s.lying=prone;
            sprites.push_back(s);
        }
        assembleAppearances(device,nullptr,nullptr,sprites,0,0,self?id:0);
        const auto& root=sprites.front();
        assert(root.appearance && root.appearance->gpu);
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
    captureCharacterTarget(device,capped,0,true,L"own-view");
    captureCharacterTarget(device,capped,0,true,L"own-shallow",-.70f);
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
    auto reused=scene(16,false);
    assert(reused.character==capped.character);
    // Recompose after visible gear changes; zero alpha and transformed images
    // must remain a native fallback rather than becoming solid mannequins.
    scene(16,false,false,64);
    scene(16,false,false,255,true);
    auto& unfamiliar=textures[55015];const auto classified=unfamiliar.characterHint;
    unfamiliar.characterHint={};unfamiliar.hash^=1;
    scene(16,false,false);
    unfamiliar.characterHint=classified;unfamiliar.hash^=1;
    modelPreference().active=false;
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
    CharacterAppearance a{};a.roles=a.regions=~0u;a.ready=true;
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
