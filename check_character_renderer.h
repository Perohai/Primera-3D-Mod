// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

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
    auto &tex=appearance.texture;
    tex.w=128; tex.h=192;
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
    std::fill(tex.alpha.begin(),tex.alpha.end(),0);
    assert(!pickCentre().cid);
    std::fill(tex.alpha.begin(),tex.alpha.end(),255);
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
        assert(v.v<1.f/6);
    }
    appearance.regions=~0u; appearance.roles=~0u;

    // The local viewpoint leaves out the head and upper body. At steep downward
    // pitch, genuinely visible feet/garments remain after near/frustum clip.
    cam.view.pitch=-1.19f; cam.eyeZ=24; render(true);
    const float sp=std::sin(cam.view.pitch),cp=std::cos(cam.view.pitch);
    for(const auto& v:batch.vertices) {
        const float z=cam.eyeZ+v.cy*cp+v.cz*sp;
        assert(z<20.f && z>-.2f);
        const int row=std::min(5,int(v.v*6));
        assert(row!=5); // No headwear in front of the eye; low hands/gloves are legitimate.
    }
    lightWidth=oldWidth; lightHeight=oldHeight;
    activeCamera=oldCamera;
    puts("3D actor: eight facings, depth, atlas/click bounds, cutouts and own lower body OK");
}

static bool characterTestOption(const wchar_t* key) {
    wchar_t val[4]{}; return GetEnvironmentVariableW(key,val,4)==1 && val[0]==L'1';
}

// Optional isolated Windows D3D9 upload/readback from the actual DMI resources.
// Feed the *visible* scene layers at the texture-cache boundary; no hooks, live
// DreamSeeker, accounts or network. Only a private, never-shown test window.
static void checkCharacterDevice() {
    if (!characterTestOption(L"PRIMERA_TEST_CHARACTER_DEVICE")) return;
    using R=CharacterLayers::Role; using G=CharacterLayers::Region;
    // Human chest/head, captain's worn uniform, left iris, full beard and rockstar hair.
    // Keys are indexes into the game's DMI frames in the pinned, generated resources.
    const uint64_t hashes[] = {0xcf28781e655e5327ull,0xe3c3c3a1f50de8aeull,0x55fe4796c6011484ull,
                               0xfb07ee2cedbbf641ull,0x9319dbbe7287177eull,0x3c6ce093c12aa075ull};
    const unsigned colours[] = {~0u,~0u,~0u,0xffc02020u,0xff409040u,0xff4040e0u};
    const R expected[] = {R::Body,R::Body,R::Uniform,R::Detail,R::Detail,R::Detail};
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
    unsigned char icons[6][stride]{};
    constexpr uint64_t id=0x6eed00000001ull;
    for(unsigned i=0;i<6;++i) {
        unsigned image=55000+i; memcpy(icons[i],&image,4);
        memcpy(icons[i]+0xc,&id,sizeof(id));
        assert(!textures.count(image));
        auto &t=textures[image]; t.w=t.h=32;t.checked=frames;t.hash=hashes[i];
        t.characterHint=CharacterLayers::classify(t.hash,32,32); assert(t.characterHint.role==expected[i]);
        t.directions=views.find(t.hash,32,32); assert(t.directions);
        bool decoded=false;
        for(unsigned d=0;d<t.directions->dirs && !decoded;++d)
            if(t.directions->mask&(1u<<d))
                decoded=views.decode(views.offset(*t.directions,d),1024,t.rgba)
                       && CharacterLayers::fingerprint32(t.rgba.data())==t.hash;
        assert(decoded && t.rgba.size()==4096);
        t.hasSourceAlpha=true;
        assert(SUCCEEDED(device->CreateTexture(32,32,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t.gpu,nullptr)));
    }
    auto scene=[&](unsigned count,bool self,bool wantModel=true) {
        std::vector<Sprite> sprites;
        for(unsigned i=0;i<count;++i) {
            Sprite s{icons[i], -16, -96, -4, i, colours[i], -1};
            s.anchor={icons[0],s.x,s.y};
            sprites.push_back(s);
        }
        assembleAppearances(device,nullptr,nullptr,sprites,0,0,self?id:0);
        const auto& root=sprites.front();
        assert(root.appearance && root.appearance->gpu); // The original minimap/2D bitmap survives.
        assert(bool(root.character)==wantModel);
        return root.character;
    };
    auto read=[&](CharacterAppearance* a){
        assert(a && a->ready && a->texture.gpu && a->texture.w==128 && a->texture.h==192);
        assert((a->regions & CharacterLayers::bit(G::Chest)) && (a->regions & CharacterLayers::bit(G::Head)));
        assert(a->roles & CharacterLayers::bit(R::Uniform));
        D3DLOCKED_RECT rect{}; assert(SUCCEEDED(a->texture.gpu->LockRect(0,&rect,nullptr,D3DLOCK_READONLY)));
        std::vector<unsigned char> bytes(128*192*4);
        for(unsigned y=0;y<192;++y)
            memcpy(bytes.data()+y*128*4,static_cast<unsigned char*>(rect.pBits)+y*rect.Pitch,128*4);
        assert(SUCCEEDED(a->texture.gpu->UnlockRect(0)));
        return bytes;
    };
    auto prev=read(scene(3,false));
    for(unsigned n=4;n<=6;++n) {
        auto current=read(scene(n,n==6));
        unsigned front=0,back=0;
        for(unsigned y=0;y<32;++y) for(unsigned x=0;x<64;++x) {
            const size_t offset=(size_t(y)*128+x)*4;
            if(memcmp(prev.data()+offset,current.data()+offset,4))
                (x<32?front:back)++;
        }
        assert(front>0); // Real iris/beard/hair changed the head's native front texels.
        if(n==4||n==5) assert(!back); // No eyes/beard painted on the back of the head.
        else assert(back>0); // The hairstyle actually has separate rear art.
        prev=std::move(current);
    }
    modelPreference().active=false;
    scene(6,false,false); // F9 off, and the original composite is still drawable.
    modelPreference().active=savedModels; enabled=savedEnabled;
    for(unsigned i=0;i<6;++i){auto it=textures.find(55000+i);it->second.gpu->Release();textures.erase(it);}
    const uint64_t key=id^(uint64_t(uint16_t(-4))<<48);
    for(auto dict:{&appearances,&viewAppearances}) {
        auto it=dict->find(key);
        if(it!=dict->end()) {if(it->second.gpu)it->second.gpu->Release(); dict->erase(it);}
    }
    auto owned=characterAppearances.find(key); assert(owned!=characterAppearances.end());
    releaseCharacter(owned->second);characterAppearances.erase(owned);
    device->Release();d3d->Release();DestroyWindow(window);
    puts("D3D9 controlled actor: genuine chest, head, uniform, iris, beard, front/back hairstyle; self, F9 OK");
}

static void timeCharacterRenderer() {
    if (!characterTestOption(L"PRIMERA_BENCH_CHARACTERS")) return;
    const auto* oldCamera=activeCamera;
    const auto savedW=lightWidth,savedH=lightHeight;lightWidth=lightHeight=512;
    Camera cam={640,480};cam.view={true,0,0};cam.eyeZ=17;activeCamera=&cam;
    unsigned char raw[stride]{}; constexpr uint64_t id=0x6eee00000001ull;
    memcpy(raw+0xc,&id,8);
    CharacterAppearance a{};a.roles=a.regions=~0u;a.ready=true;
    auto& t=a.texture;t.w=128;t.h=192;t.alpha.assign(128*192,255);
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
