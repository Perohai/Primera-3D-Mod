// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Actual art cases from pinned Primera 756b2da, extracted by prepare_facing_qa.py.
// The checkbox is a permission, not a source of native direction. All fixture
// cameras look at the same world position while the player moves around it.
struct FacingQaFrame {
    const wchar_t* name;
    uint64_t hash;
    unsigned w,h,dir;
    bool knownSingle,model,eligible;
};
static constexpr FacingQaFrame facingQaFrames[] = {
    {L"vendor",0xdd4185bfd8df4f07ull,32,32,0,true,true,true},
    {L"locker",0x6f77518c81d226cbull,32,48,0,true,true,true},
    {L"locker-open",0xc4b17f4d8080bcdcull,32,48,0,true,true,true},
    {L"locker-door",0x0c5f81d07ef716beaull,32,48,0,true,false,false},
    {L"microwave",0xa69d65dc10fb9d8full,32,32,0,true,true,true},
    {L"arcade-s",0x61a558e79a5d8d36ull,32,32,1,false,true,false},
    {L"arcade-n",0xb477730501a94d45ull,32,32,2,false,true,false},
    {L"arcade-e",0x0bfce6dd17b62768ull,32,32,3,false,true,false},
    {L"arcade-w",0x569f7b1076b277acull,32,32,4,false,true,false},
    {L"drink-e",0x5c6bbe90f1fec1d2ull,32,32,3,false,true,false},
    {L"cryo-w",0x878ea5a09bdaba41ull,32,32,4,false,true,false},
    {L"sleeper-sw",0x67e19b93f07dd04cull,32,32,0,false,true,false},
    {L"sleeper-ne",0xb702e3f3f5088430ull,32,32,0,false,true,false},
    {L"invaders",0x57dadb7c3201ebacull,32,32,0,false,false,false},
    {L"chair-e",0xcae938358a40dceaull,32,32,3,false,true,false},
    {L"wrench",0x065f7f4c2f161a10ull,32,32,0,true,true,false},
    {L"grille",0x4cbaa7d59e7306fcull,32,32,0,true,true,false},
    {L"door",0x63325d7e7b274b50ull,32,32,0,true,true,false},
    {L"barsign",0x4af9df7afb525669ull,64,32,0,true,true,false},
    {L"camera-se",0x5672f742594330a3ull,32,32,5,false,true,false},
    {L"pickaxe-se",0xdb7f16e14e6dc476ull,32,32,0,false,false,false},
};
static void checkModelFacingMetadata() {
    const auto& views=DirectionalViews::index();
    const auto& lib=StructureModels::library();
    assert(!views.single(0,32,32));
    for(const auto& f:facingQaFrames) {
        if(views.single(f.hash,f.w,f.h)!=f.knownSingle)
            printf("Facing metadata %ls expected single=%d; actual=%d\n",f.name,int(f.knownSingle),
                   int(views.single(f.hash,f.w,f.h)));
        assert(views.single(f.hash,f.w,f.h)==f.knownSingle);
        assert(!views.single(f.hash,f.w+1,f.h));
        const auto* model=lib.find(f.hash,f.w,f.h);
        assert(bool(model)==f.model);
        if(model) assert(model->facing==f.dir);
    }
    const auto* d4=views.find(facingQaFrames[7].hash,32,32);
    const auto* partial=views.find(facingQaFrames[11].hash,32,32);
    const auto* blank=views.find(facingQaFrames[13].hash,32,32);
    const auto* d8=views.find(facingQaFrames[19].hash,32,32);
    const auto* sparse8=views.find(facingQaFrames[20].hash,32,32);
    assert(d4 && d4->dirs==4 && d4->mask==4);
    assert(partial && partial->dirs==4 && partial->mask==9);
    assert(blank && blank->dirs==4 && views.offset(*blank,1)==0);
    assert(d8 && d8->dirs==8 && d8->mask==16);
    assert(sparse8 && sparse8->dirs==8 && sparse8->mask==16);
    assert(views.offset(*sparse8,5)==0 && views.offset(*sparse8,6)==0 && views.offset(*sparse8,7)==0);
    // Direct runtime guard: unknown false, fixed topology and nonobject false,
    // even if a synthetic caller asks for rotation. Native diagonal not clamped.
    const bool oldFace=modelPreference().facePlayer;
    modelPreference().facePlayer=true;
    unsigned char raw[stride]{};
    raw[12]=2;
    Sprite s{raw,-16,-16,-4,0,~0u,-1};
    s.model=lib.find(facingQaFrames[0].hash,32,32);
    Camera c{480,420};c.view={true,0,0};c.playerX=64;c.playerY=0;
    assert(facingForModel(s,c,0,0,2)==2);
    s.facePlayerEligible=true;
    assert(facingForModel(s,c,0,0,2)==3);
    c.view.enabled=false;
    assert(facingForModel(s,c,0,0,2)==2);
    c.view.enabled=true;
    raw[12]=1;
    assert(facingForModel(s,c,0,0,2)==2);
    raw[12]=2;
    auto guarded=*s.model; guarded.flags|=StructureModels::door;
    s.model=&guarded;
    assert(facingForModel(s,c,0,0,5)==5);
    modelPreference().facePlayer=oldFace;
    puts("Camera-facing metadata: exact dirs1, repeated-dir4, distinct-dir4/8, symmetric/blank directions and fixed topology OK");
}

// The client API is __thiscall in its pinned x86 ABI. A __fastcall callback
// with an ignored EDX argument takes the same ECX 'this' and stack image index.
// This test supplies local RGBA only and never links or invokes BYOND.
struct FacingQaPixels {
    std::vector<unsigned char> rgba; uint32_t info[4]{};
};
static std::array<FacingQaPixels,std::size(facingQaFrames)+2> facingQaPixels;
static const void* __fastcall facingQaProvider(void*,void*,uint32_t image) {
    constexpr unsigned start=56000;
    if(image<start || image>=start+facingQaPixels.size())return nullptr;
    const auto& p=facingQaPixels[image-start];return p.rgba.empty()?nullptr:p.info;
}
static void checkModelFacingDevice(IDirect3DDevice9* device) {
    wchar_t directory[MAX_PATH]{};
    const DWORD n=GetEnvironmentVariableW(L"PRIMERA_FACING_QA_DIR",directory,MAX_PATH);
    if(!n||n>=MAX_PATH)return;
    constexpr unsigned start=56000, count=unsigned(std::size(facingQaFrames));
    const auto provider=reinterpret_cast<NativePixels>(&facingQaProvider);
    unsigned char raw[count+3][stride]{};
    auto define=[&](unsigned i,unsigned w,unsigned h){
        auto& p=facingQaPixels[i];
        p.info[0]=uint32_t(reinterpret_cast<uintptr_t>(p.rgba.data()));
        p.info[1]=w;p.info[2]=h;p.info[3]=w*h;
        assert(p.rgba.size()==size_t(w)*h*4);
        unsigned image=start+i;memcpy(raw[i],&image,4);
        raw[i][4]=static_cast<unsigned char>(w);raw[i][6]=static_cast<unsigned char>(h);
    };
    for(unsigned i=0;i<count;++i) {
        const auto& f=facingQaFrames[i];auto& p=facingQaPixels[i];
        p.rgba.resize(size_t(f.w)*f.h*4);
        const std::wstring path=std::wstring(directory)+L"\\"+f.name+L".rgba";
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        assert(file!=INVALID_HANDLE_VALUE);
        DWORD bytes=0;assert(ReadFile(file,p.rgba.data(),DWORD(p.rgba.size()),&bytes,nullptr)&&bytes==p.rgba.size());
        assert(GetFileSize(file,nullptr)==bytes);CloseHandle(file);
        uint64_t hash=14695981039346656037ull;
        for(size_t j=0;j<p.rgba.size();++j)hash=(hash^(p.rgba[j|3]?p.rgba[j]:uint8_t(0)))*1099511628211ull;
        assert(hash==f.hash);define(i,f.w,f.h);
        const auto* t=texture(device,nullptr,provider,start+i);
        assert(t&&t->hash==f.hash&&t->singleDirectionArt==f.knownSingle);
    }
    // Unknown but visibly nonempty native pixels, and a truly empty bitmap.
    facingQaPixels[count].rgba.assign(4096,0);
    facingQaPixels[count].rgba[0]=11;facingQaPixels[count].rgba[1]=37;
    facingQaPixels[count].rgba[2]=89;facingQaPixels[count].rgba[3]=255;
    define(count,32,32);
    facingQaPixels[count+1].rgba.assign(4096,0);define(count+1,32,32);
    unsigned badImage=65500;memcpy(raw[count+2],&badImage,4); // undecodable rather than invisible
    const bool oldEnabled=enabled.exchange(true);
    const bool oldActive=modelPreference().active.exchange(true);
    const bool oldFace=modelPreference().facePlayer;
    modelPreference().facePlayer=true;
    const auto* oldCamera=activeCamera;
    const auto oldWidth=lightWidth,oldHeight=lightHeight;lightWidth=lightHeight=512;

    // Separate fixture Cids avoid cache collisions. Multiple real source layers
    // of a single Cid exercise actual compose/visibility/ownership logic.
    uint64_t nextCid=0x7afe00000002ull;
    auto make=[&](unsigned i,uint64_t id,bool models,DWORD colour=~0u) {
        auto icon=raw[i];memcpy(icon+0xc,&id,8);
        const auto* t=texture(device,nullptr,provider,start+i);
        const float h=t?float(t->h):32.f,w=t?float(t->w):32.f;
        Sprite s{icon,-w*.5f,-h*.5f,-4,0,colour,-1};
        s.anchor={icon,s.x,s.y};s.level=currentLevel;
        if(t){
            s.kind=t->kind;s.axis=t->axis;
            if(models&&t->model){
                s.model=t->model;s.kind=s.model->kind;s.axis=s.model->facing;
                if(s.model->flags&StructureModels::door)s.axis=1;
            }
        }
        // Undecodable visual icon must be passed through to assemble's check.
        return s;
    };
    auto build=[&](unsigned base,int overlay=-1,DWORD colour=~0u,const float* matrix=nullptr,
                   bool models=true,int overlayPlane=-4) {
        const uint64_t id=nextCid;nextCid+=1ull<<32;
        std::vector<Sprite> group{make(base,id,models)};
        if(overlay>=0){
            // Use original data pointer for independent layers. Real fixture
            // uses different source frames, so no icon array index overlaps.
            auto second=make(unsigned(overlay),id,models,colour);
            memcpy(raw[overlay]+0xa4,&matrix,sizeof(matrix));second.anchor=group.front().anchor;second.plane=overlayPlane;
            group.push_back(second);
        }
        assembleAppearances(device,nullptr,provider,group,0,80,0);
        if(overlay>=0)memset(raw[overlay]+0xa4,0,sizeof(matrix));
        assert(group.front().appearance&&group.front().appearance->gpu);
        return group.front();
    };
    const auto& lib=StructureModels::library();
    const auto* vend=lib.find(facingQaFrames[0].hash,32,32);
    const auto* positiveTexture=texture(device,nullptr,provider,start);
    assert(vend&&vend->turnable&&positiveTexture&&positiveTexture->singleDirectionArt);
    const auto openLocker=build(1,2);
    assert(openLocker.facePlayerEligible && (openLocker.model->flags&StructureModels::open));
    assert(build(1,3).facePlayerEligible);                 // real locker + one-dir door overlay
    assert(build(0,13).facePlayerEligible==false);         // real directional screen; N direction blank
    assert(build(0,20).facePlayerEligible==false);         // real 8-dir detail; three blank directions
    assert(build(0,count).facePlayerEligible==false);      // unknown art
    assert(build(0,count,0x00ffffff).facePlayerEligible);  // native tint alpha zero, no effect
    assert(build(0,count+1).facePlayerEligible);           // truly blank art
    assert(build(0,count+2).facePlayerEligible==false);    // missing but declared image
    assert(build(0,13,0x00ffffff).facePlayerEligible);     // hidden directional overlay
    assert(!build(0,13,~0u,nullptr,true,-3).facePlayerEligible); // directional sibling on another plane
    assert(build(0,13,0x00ffffff,nullptr,true,-3).facePlayerEligible);
    assert(build(0,count+2,0x00ffffff,nullptr,true,-3).facePlayerEligible);
    assert(build(0,13,~0u,nullptr,true,40).facePlayerEligible); // HUD excluded
    assert(!build(1,3,~0u,nullptr,true,-2).facePlayerEligible); // separate physical single-art layer
    assert(build(1,3,0x00ffffff,nullptr,true,-2).facePlayerEligible);
    // Shifted model owner and tile anchor disagree across a diagonal. Shared
    // actual pivot must choose S (player 31,29 vs model 20,16), not E
    // (player vs original map tile 16,16).
    auto shifted=build(0);shifted.x=4;shifted.y=0;
    Camera diagonal{480,420};diagonal.view={true,0,0};diagonal.playerX=31;diagonal.playerY=29;
    assert(facingForModel(shifted,diagonal,16,16,1)==1);
    assert(modelFacing(shifted,diagonal,16,16)==1);
    float matrix[20]{};matrix[0]=matrix[5]=matrix[10]=1.f; // zero output alpha
    assert(build(0,13,~0u,matrix).facePlayerEligible);
    assert(build(0,count+2,~0u,matrix,true,-3).facePlayerEligible);
    matrix[19]=.5f; // alpha-producing transform
    assert(!build(0,count+1,~0u,matrix).facePlayerEligible);

    constexpr float twoPi=6.28318530718f;
    unsigned aBCount=0,pickCount=0,oldDefectCount=0,orientationCount=0;
    const auto cameraFor=[&](unsigned octant) {
        Camera c{480,420};
        const float a=octant*twoPi/8.f;
        c.eyeX=c.playerX=std::sin(a)*80;
        c.eyeY=c.playerY=std::cos(a)*80;
        c.eyeZ=28;c.view={true,std::atan2(-c.eyeX,c.eyeY),-.15f}; return c;
    };
    auto same=[&](const Batch& a,const Batch& b) {
        if(a.vertices.size()!=b.vertices.size())return false;
        for(size_t i=0;i<a.vertices.size();++i){
            const auto& v=a.vertices[i];const auto& w=b.vertices[i];
            if(std::abs(v.cx-w.cx)>1e-4f||std::abs(v.cy-w.cy)>1e-4f||
               std::abs(v.cz-w.cz)>1e-4f||v.u!=w.u||v.v!=w.v)return false;
        }
        return true;
    };
    auto pick=[&](Sprite& obj,const Camera& observer,const Batch& projected) {
        // Test a real visible triangle centroid, not necessarily the center
        // of a thin or hollow model. Preserve the player side when aiming.
        Camera probe=observer;
        const float sy=std::sin(probe.view.yaw),cy=std::cos(probe.view.yaw);
        const float sp=std::sin(probe.view.pitch),cp=std::cos(probe.view.pitch);
        for(size_t tri=0;tri+2<projected.vertices.size();tri+=3) {
            const auto &a=projected.vertices[tri],&b=projected.vertices[tri+1],&c=projected.vertices[tri+2];
            const float x=(a.cx+b.cx+c.cx)/3.f,y=(a.cy+b.cy+c.cy)/3.f,z=(a.cz+b.cz+c.cz)/3.f;
            const float ahead=z*cp-y*sp,dz=y*cp+z*sp;
            const float dx=x*cy+ahead*sy,dy=x*sy-ahead*cy;
            probe.view.yaw=std::atan2(dx,-dy);probe.view.pitch=std::atan2(dz,std::hypot(dx,dy));
            activeCamera=&probe;
            Batch aimed{obj.appearance,{}};::sprite(aimed,obj,probe);
            AimHit hit{};float depth=1e30f;pickTriangles(aimed,0,obj,probe,hit,depth);
            if(hit.cid) {
                assert(hit.cid==field<uint64_t>(obj.data,0xc));
                const int px=int(hit.x-obj.x),py=int(hit.y-obj.y);
                assert(px>=0&&py>=0&&px<int(obj.appearance->w)&&py<int(obj.appearance->h));
                assert(obj.appearance->alpha[size_t(py)*obj.appearance->w+px]>8);
                return true;
            }
        }
        return false;
    };
    for(unsigned i=0;i<count;++i) {
        const auto& f=facingQaFrames[i];
        if(!f.model)continue;
        modelPreference().facePlayer=true;
        auto obj=build(i);
        assert(obj.model&&obj.facePlayerEligible==f.eligible);
        if(obj.kind==StructureModels::portableItem){
            obj.slot.x=obj.slot.y=0;obj.slot.size=16;obj.slot.modelAllowed=true;
        }
        for(unsigned side=0;side<8;++side) {
            Camera cam=cameraFor(side);activeCamera=&cam;
            // Pose is fixed even if look yaw changes. Explicit native direction
            // and actual projection must agree on both checkbox states.
            modelPreference().facePlayer=false;
            assert(facingForModel(obj,cam,0,0,f.dir)==f.dir);
            Batch off{obj.appearance,{}};::sprite(off,obj,cam);
            modelPreference().facePlayer=true;
            const unsigned expected=f.eligible?cardinalFacing(cam.playerX,cam.playerY,f.dir):f.dir;
            assert(facingForModel(obj,cam,0,0,f.dir)==expected);
            auto look=cam;look.view.yaw+=.3f;look.eyeX+=2;look.eyeY-=2;
            assert(facingForModel(obj,look,0,0,f.dir)==expected);
            Batch on{obj.appearance,{}};::sprite(on,obj,cam);
            if(!f.eligible)assert(same(off,on));
            // Independently reconstruct the first actual model corner from
            // world coordinates: not just testing the same helper twice.
            if(i==0||i==4||i==7||i==9||i==11||i==19){
                constexpr float d=.70710678f;
                constexpr float forward[9][2]={{0,1},{0,1},{0,-1},{1,0},{-1,0},{d,d},{-d,d},{d,-d},{-d,-d}};
                const auto& pt=lib.faces[obj.model->first].corners[0];
                const auto pivot=modelRotationPivot(obj);
                auto verify=[&](const Batch& b,unsigned facing) {
                    assert(!b.vertices.empty());
                    const auto& v=b.vertices.front();
                    const float sy=std::sin(cam.view.yaw),cy=std::cos(cam.view.yaw);
                    const float sp=std::sin(cam.view.pitch),cp=std::cos(cam.view.pitch);
                    const float ahead=v.cz*cp-v.cy*sp;
                    const float wx=cam.eyeX+v.cx*cy+ahead*sy,wy=cam.eyeY+v.cx*sy-ahead*cy;
                    const float fx=forward[facing][0],fy=forward[facing][1];
                    const float x=pt[0]/64.f,y=pt[1]/64.f;
                    assert(std::abs(wx-(pivot.first+fy*x+fx*y))<.02f);
                    assert(std::abs(wy-(pivot.second-fx*x+fy*y))<.02f);
                };
                verify(off,f.dir);verify(on,expected);orientationCount+=2;
            }
            // Check actual GPU output for representative machines, locker and
            // native-oriented chair at S, SE, E and N. Byte-identical when
            // locked, different (away from default) for turnable fixtures.
            const bool capture=i==0||i==1||i==4||i==7||i==9||i==11||i==14;
            if(capture&&(side==0||side==1||side==2||side==4)){
                std::wstring prefix=L"stage4-"+std::wstring(f.name)+L"-side"+std::to_wstring(side);
                modelPreference().facePlayer=false;
                const auto a=captureCharacterTarget(device,obj,0,false,(prefix+L"-off").c_str(),-.15f,&cam);
                modelPreference().facePlayer=true;
                const auto b=captureCharacterTarget(device,obj,0,false,(prefix+L"-on").c_str(),-.15f,&cam);
                if(!f.eligible)assert(a==b);
                else if(side==2||side==4)assert(a!=b);
                ++aBCount;
                if(i==7&&side==0){
                    // Old fdc7a53 used exactly turnable && checkbox. Restore
                    // that predicate only for this fixture to reproduce the
                    // east-facing arcade incorrectly turning to a south viewer.
                    assert(obj.model->turnable);
                    auto baseline=obj;baseline.facePlayerEligible=true;
                    assert(facingForModel(baseline,cam,0,0,f.dir)==1);
                    const auto bad=captureCharacterTarget(device,baseline,0,false,
                        (prefix+L"-old-predicate").c_str(),-.15f,&cam);
                    assert(bad!=b);++oldDefectCount;
                }
                activeCamera=&cam;
                assert(pick(obj,cam,on));++pickCount;
            }
        }
    }
    // F9 removes model admission, F8's direct view guard above returns native
    // direction. Turning the setting must not reintroduce a model.
    enabled=true;modelPreference().active=false;
    const auto flat=build(7,-1,~0u,nullptr,false);
    assert(!flat.model&&!flat.facePlayerEligible&&!flat.character);
    assert(aBCount==28&&pickCount==28&&oldDefectCount==1&&orientationCount==96);
    modelPreference().active=oldActive;enabled=oldEnabled;modelPreference().facePlayer=oldFace;
    activeCamera=oldCamera;lightWidth=oldWidth;lightHeight=oldHeight;
    for(unsigned i=0;i<count+2;++i){
        const auto it=textures.find(start+i);
        if(it!=textures.end()){
            if(it->second.gpu)it->second.gpu->Release();
            textures.erase(it);
        }
        facingQaPixels[i].rgba.clear();
    }
    for(auto* dict:{&appearances,&viewAppearances})
        for(auto it=dict->begin();it!=dict->end();){
            if(it->second.gpu)it->second.gpu->Release();
            it=dict->erase(it);
        }
    printf("D3D9 model-facing: %u ON/OFF comparisons, %u native opaque picks, old predicate reproduced %u; %u world-corner checks and compound overlays OK\n",
           aBCount,pickCount,oldDefectCount,orientationCount);
}
