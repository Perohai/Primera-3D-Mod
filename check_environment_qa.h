// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Actual pinned source pixels fed through texture(), model admission, native
// compositing, placement and the production projection/picking path. Only
// deterministic fixtures: no user client's scene, hooks or network traffic.
struct EnvironmentPixels {
    std::string name;
    std::vector<unsigned char> rgba;
    uint32_t info[4]{};
    uint64_t hash=0;
};
static std::vector<EnvironmentPixels> environmentPixels;
static unsigned envIndex(const std::string& name) {
    for(unsigned i=0;i<environmentPixels.size();++i)if(environmentPixels[i].name==name)return i;
    fprintf(stderr,"Missing environment frame %s\n",name.c_str());assert(false);return 0;
}
static const void* __fastcall environmentProvider(void*,void*,uint32_t image) {
    constexpr unsigned first=58500;
    if(image<first||image-first>=environmentPixels.size())return nullptr;
    return environmentPixels[image-first].info;
}
static Texture* envTexture(IDirect3DDevice9* device,const std::string& name) {
    unsigned i=envIndex(name);
    auto* t=texture(device,nullptr,reinterpret_cast<NativePixels>(&environmentProvider),58500+i);
    assert(t&&t->hash==environmentPixels[i].hash&&t->w==environmentPixels[i].info[1]&&t->h==environmentPixels[i].info[2]);
    return t;
}
struct EnvironmentScene {
    IDirect3DDevice9* device;
    std::vector<std::array<unsigned char,stride>> raw;
    std::vector<Sprite> sprites;
    unsigned nextId=0;
    explicit EnvironmentScene(IDirect3DDevice9* d,unsigned id):device(d),nextId(id) {raw.reserve(40);sprites.reserve(40);}
    unsigned add(const std::string& name,float layer=3.f,int plane=-4,float dx=0,float dy=0,
                    unsigned cidId=0,DWORD color=~0u,unsigned padding=0) {
        assert(raw.size()<40);
        auto i=envIndex(name);auto* t=envTexture(device,name);
        raw.push_back({});auto* p=raw.back().data();
        unsigned image=58500+i;memcpy(p,&image,4);
        const uint16_t w=uint16_t(t->w),h=uint16_t(t->h);memcpy(p+4,&w,2);memcpy(p+6,&h,2);
        p[0xc]=2;unsigned id=cidId?cidId:++nextId;memcpy(p+0x10,&id,4);
        p[0xd]=uint8_t(padding);memcpy(p+0x14,&layer,4);memcpy(p+0x24,&plane,4);memcpy(p+0x2c,&color,4);
        Sprite s{p,-16.f+dx,-48.f+dy,plane,unsigned(sprites.size()),color,-1};
        s.anchor={p,s.x,s.y};s.level=currentLevel;s.appearance=t;s.kind=t->kind;s.axis=t->axis;
        if(s.kind==66){s.kind=30;s.stairMarker=true;}
        if(s.kind==65){s.stove=true;s.kind=18;}
        if(GetFirstPersonView().enabled&&StructureModelsEnabled()&&t->model&&portableItemCandidate(s,sprites,*t->model)&&StructureModels::object(p[0xc],plane,t->model->kind)) {
            s.model=t->model;s.kind=t->model->kind;s.axis=t->model->facing;
        }
        sprites.push_back(s);return unsigned(sprites.size()-1);
    }
    void assemble(const Camera& cam) {
        ++frames;
        assembleAppearances(device,nullptr,reinterpret_cast<NativePixels>(&environmentProvider),sprites,cam.eyeX,cam.eyeY,0);
    }
    void place(Camera& cam) {
        const TileOrigins origins={{currentLevel,{-16,-48}}};
        placeOnTables(sprites,origins,cam,0);
        placeLooseItems(sprites,origins,cam);
    }
    std::vector<Sprite> visible(unsigned focus) const {
        assert(focus<sprites.size()&&(sprites[focus].color>>24));
        std::vector<Sprite> out={sprites[focus]};
        for(unsigned i=0;i<sprites.size();++i)if(i!=focus&&(sprites[i].color>>24))out.push_back(sprites[i]);
        return out;
    }
};
static Camera environmentCamera(unsigned octant,float vertical=46,float radius=58,float targetZ=3) {
    Camera cam{480,420};const float angle=float(octant)*.7853981633974483f;
    cam.eyeX=radius*std::sin(angle);cam.eyeY=-32.f+radius*std::cos(angle);cam.eyeZ=vertical;
    cam.playerX=cam.eyeX;cam.playerY=cam.eyeY;
    cam.view={true,std::atan2(-cam.eyeX,cam.eyeY+32.f),std::atan2(targetZ-vertical,radius)};
    return cam;
}
struct EnvironmentBounds {float lowX=1e9f,highX=-1e9f,lowY=1e9f,highY=-1e9f,lowZ=1e9f,highZ=-1e9f;size_t vertices=0;};
static EnvironmentBounds environmentBounds(const Sprite& s,const Camera& camera) {
    const auto* old=activeCamera;activeCamera=&camera;
    Batch b{s.appearance,{}};::sprite(b,s,camera);EnvironmentBounds out;out.vertices=b.vertices.size();
    const float sy=std::sin(camera.view.yaw),cy=std::cos(camera.view.yaw),sp=std::sin(camera.view.pitch),cp=std::cos(camera.view.pitch);
    for(const auto& v:b.vertices){
        float ahead=v.cz*cp-v.cy*sp,x=camera.eyeX+v.cx*cy+ahead*sy,y=camera.eyeY+v.cx*sy-ahead*cy,z=camera.eyeZ+v.cy*cp+v.cz*sp;
        assert(std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z));
        out.lowX=std::min(out.lowX,x);out.highX=std::max(out.highX,x);out.lowY=std::min(out.lowY,y);out.highY=std::max(out.highY,y);
        out.lowZ=std::min(out.lowZ,z);out.highZ=std::max(out.highZ,z);
    }
    activeCamera=old;return out;
}
// The transparent 32x32 card quad is not the item's visible silhouette.
// Measure actually opaque UV cell centres through projected native triangles.
static EnvironmentBounds environmentOpaqueCardBounds(const Sprite& s,const Camera& camera) {
    const auto* old=activeCamera;activeCamera=&camera;Batch b{s.appearance,{}};::sprite(b,s,camera);
    auto* t=s.appearance;EnvironmentBounds out;out.vertices=b.vertices.size();
    const float sy=std::sin(camera.view.yaw),cy=std::cos(camera.view.yaw),sp=std::sin(camera.view.pitch),cp=std::cos(camera.view.pitch);
    for(size_t i=0;i+2<b.vertices.size();i+=3){
        const auto &a=b.vertices[i],&m=b.vertices[i+1],&c=b.vertices[i+2];
        const float det=(m.v-c.v)*(a.u-c.u)+(c.u-m.u)*(a.v-c.v);
        if(std::abs(det)<1e-8f)continue;
        for(unsigned yy=0;yy<t->h;++yy)for(unsigned xx=0;xx<t->w;++xx){
            if(t->alpha[size_t(yy)*t->w+xx]<=8)continue;
            const float u=t->u0+(t->u1-t->u0)*(float(xx)+.5f)/float(t->w),v=t->v0+(t->v1-t->v0)*(float(yy)+.5f)/float(t->h);
            const float wa=((m.v-c.v)*(u-c.u)+(c.u-m.u)*(v-c.v))/det,wm=((c.v-a.v)*(u-c.u)+(a.u-c.u)*(v-c.v))/det,wc=1-wa-wm;
            if(wa<-.0001f||wm<-.0001f||wc<-.0001f)continue;
            float cx=wa*a.cx+wm*m.cx+wc*c.cx,ccy=wa*a.cy+wm*m.cy+wc*c.cy,cz=wa*a.cz+wm*m.cz+wc*c.cz;
            float ahead=cz*cp-ccy*sp,x=camera.eyeX+cx*cy+ahead*sy,y=camera.eyeY+cx*sy-ahead*cy,z=camera.eyeZ+ccy*cp+cz*sp;
            out.lowX=std::min(out.lowX,x);out.highX=std::max(out.highX,x);out.lowY=std::min(out.lowY,y);out.highY=std::max(out.highY,y);
            out.lowZ=std::min(out.lowZ,z);out.highZ=std::max(out.highZ,z);
        }
    }
    activeCamera=old;return out;
}
static bool environmentPick(const Sprite& s,const Camera& camera,bool requireNativeAlpha=false) {
    const auto* old=activeCamera;activeCamera=&camera;Batch b{s.appearance,{}};::sprite(b,s,camera);
    const float sy=std::sin(camera.view.yaw),cy=std::cos(camera.view.yaw),sp=std::sin(camera.view.pitch),cp=std::cos(camera.view.pitch);
    for(size_t i=0;i+2<b.vertices.size();i+=3){
        const auto &a=b.vertices[i],&m=b.vertices[i+1],&c=b.vertices[i+2];
        float x=(a.cx+m.cx+c.cx)/3.f,y=(a.cy+m.cy+c.cy)/3.f,z=(a.cz+m.cz+c.cz)/3.f;
        float ahead=z*cp-y*sp,dz=y*cp+z*sp,dx=x*cy+ahead*sy,dy=x*sy-ahead*cy;
        Camera probe=camera;probe.view.yaw=std::atan2(dx,-dy);probe.view.pitch=std::atan2(dz,std::hypot(dx,dy));
        activeCamera=&probe;Batch p{s.appearance,{}};::sprite(p,s,probe);AimHit hit{};float depth=1e30f;pickTriangles(p,0,s,probe,hit,depth);
        if(hit.cid){
            assert(hit.cid==field<uint64_t>(s.data,0xc));
            if(requireNativeAlpha){
                int px=int(hit.x-s.x+s.visualOffsetX),py=int(hit.y-s.y+s.visualOffsetY);
                auto& art=*s.appearance;
                assert(px>=0&&py>=0&&unsigned(px)<art.w&&unsigned(py)<art.h);
                assert(art.alpha[size_t(py)*art.w+px]>8);
            }
            activeCamera=old;return true;
        }
    }
    activeCamera=old;return false;
}
static void environmentCapture(IDirect3DDevice9* device,const EnvironmentScene& scene,unsigned focus,const Camera& cam,const std::string& name) {
    const auto visible=scene.visible(focus);const std::wstring label(name.begin(),name.end());
    captureCharacterTarget(device,visible.front(),0,false,label.c_str(),-1.19f,&cam,&visible);
}
// Collect independent scene failures in one actual run; never turn failed
// checks into passes, and leave malformed input assertions fail-fast.
static unsigned environmentFailures=0;
#define ENV_CHECK(condition) do { if(!(condition)) { ++environmentFailures; fprintf(stderr,"ENV FAIL line %d: %s\n",__LINE__,#condition);fflush(stderr); } } while(0)
static void environmentReport(const char* name,const Sprite& s,const Camera& cam) {
    const auto b=environmentBounds(s,cam);const bool picked=b.vertices&&environmentPick(s,cam);
    printf("ENV %s kind=%u model=%u source=%016llx support=%.3f slot=%.3f allowed=%d flight=%d vertices=%zu bounds=(%.3f %.3f %.3f)-(%.3f %.3f %.3f) pick=%d\n",
        name,unsigned(s.kind),s.model?unsigned(s.model->kind):0,s.appearance->hash,s.supportZ,s.slot.size,int(s.slot.modelAllowed),int(s.flight),b.vertices,
        b.lowX,b.lowY,b.lowZ,b.highX,b.highY,b.highZ,int(picked));fflush(stdout);
    ENV_CHECK(b.vertices&&picked);
}
static void checkEnvironmentDevice(IDirect3DDevice9* device) {
    wchar_t input[MAX_PATH]{};DWORD n=GetEnvironmentVariableW(L"PRIMERA_ENVIRONMENT_QA_INPUT",input,MAX_PATH);
    if(!n||n>=MAX_PATH)return;
    auto bytes=readMannequinFile(input);MannequinReader rd{bytes};
    assert(!memcmp(rd.readBytes(4),"EQA1",4));unsigned count=rd.read<uint32_t>();assert(count>0&&count<200);
    environmentPixels.clear();environmentPixels.reserve(count);
    for(unsigned i=0;i<count;++i){
        unsigned len=rd.read<uint16_t>(),w=rd.read<uint16_t>(),h=rd.read<uint16_t>();uint64_t hash=rd.read<uint64_t>();
        assert(len&&len<=80&&w&&h&&w<=128&&h<=128);
        EnvironmentPixels f;const auto* name=rd.readBytes(len);f.name.assign(reinterpret_cast<const char*>(name),len);f.hash=hash;
        const auto* p=rd.readBytes(size_t(w)*h*4);f.rgba.assign(p,p+size_t(w)*h*4);f.info[1]=w;f.info[2]=h;f.info[3]=w*h;
        environmentPixels.push_back(std::move(f));environmentPixels.back().info[0]=uint32_t(reinterpret_cast<uintptr_t>(environmentPixels.back().rgba.data()));
    }
    assert(rd.pos==bytes.size());
    const bool previousEnabled=enabled.exchange(true),previousModels=modelPreference().active.exchange(true);
    const auto* previousCamera=activeCamera;const auto oldW=lightWidth,oldH=lightHeight;lightWidth=lightHeight=512;
    const bool previousFace=modelPreference().facePlayer;modelPreference().facePlayer=false;
    environmentFailures=0;
    unsigned serial=92000;
    auto scene=[&](){serial+=40;return EnvironmentScene(device,serial);};
    // Only complete empty-folder artwork is modeled: 5 appearances × 8
    // views on 2 supports, in groups of independent visible objects. The
    // original source coordinate of every accepted pick must be opaque.
    for (bool table : {false,true}) for (unsigned octant=0; octant<8; ++octant) {
        auto s=scene(); auto cam=environmentCamera(octant,35,54,table?12.f:1.f);
        if (table) s.add("table",2.8f);
        unsigned first=static_cast<unsigned>(s.sprites.size());
        for (auto name : {"folder","folder_red","folder_blue","folder_white","folder_yellow"}) s.add(name,3.1f);
        s.assemble(cam); s.place(cam);
        for(unsigned i=first; i<first+5; ++i) {
            const auto& item=s.sprites[i]; auto bounds=environmentBounds(item,cam);
            ENV_CHECK(item.model && item.kind==StructureModels::portableItem && item.slot.modelAllowed);
            ENV_CHECK(std::abs(item.supportZ-(table?12.25f:0.f))<.03f);
            ENV_CHECK(bounds.vertices && bounds.lowZ>=item.supportZ-.03f && bounds.highZ<item.supportZ+1.f);
            ENV_CHECK(environmentPick(item,cam,true));
        }
        environmentCapture(device,s,first,cam,std::string("env-folder-")+(table?"table-":"floor-")+std::to_string(octant));
    }
    for (std::string name : {"folder","folder_red","folder_blue","folder_white","folder_yellow"}) {
        auto cam=environmentCamera(0);
        const auto* reference=envTexture(device,name+"-with-paper");
        ENV_CHECK(!envTexture(device,"folder_paper")->model && !reference->model);
        for(bool flat : {false,true}) {
            auto s=scene(); auto i=s.add(flat?name+"-with-paper":name,3.1f,-4,0,0,serial+30);
            if(!flat) s.add("folder_paper",3.2f,-4,0,0,serial+30);
            s.assemble(cam); s.place(cam); const auto &item=s.sprites[i];
            ENV_CHECK(!item.model && item.kind==0);
            ENV_CHECK(item.appearance->alpha==reference->alpha);
            // Ignore RGB on fully transparent background texels.
            for(size_t p=0; p<reference->alpha.size(); ++p)
                if(reference->alpha[p]>8)
                    ENV_CHECK(!memcmp(&item.appearance->rgba[4*p],&reference->rgba[4*p],4));
            ENV_CHECK(environmentPick(item,cam,true));
        }
    }
    // Same 32x32 canvas with two registered portable owners: preserve the
    // whole native composite, not its colors wrapped onto the other mesh.
    // Compare both stacking orders +/- a visibly tinted source paper layer.
    for (bool reverse : {false,true}) for (bool paper : {false,true}) {
        std::vector<unsigned char> original, originalAlpha;
        for (bool models : {false,true}) {
            enabled.store(models); modelPreference().active.store(models); // native 2D reference, then F8/F9 on
            auto cam=environmentCamera(1);
            auto s=scene();const unsigned cid=serial+30;
            auto i=s.add(reverse?"battery":"folder",3.f,-4,0,0,cid);
            s.add(reverse?"folder":"battery",3.1f,-4,0,0,cid);
            if (paper) s.add("folder_paper",3.2f,-4,0,0,cid,0xff00ffffu);
            auto neighbor=s.add("battery",3.1f), table=s.add("table",2.8f);
            s.assemble(cam);
            const auto &item=s.sprites[i];
            ENV_CHECK(!item.model && !item.kind && !item.viewAppearance);
            if (!models) {original=item.appearance->rgba; originalAlpha=item.appearance->alpha;}
            else {
                ENV_CHECK(item.appearance->rgba==original && item.appearance->alpha==originalAlpha);
                ENV_CHECK(environmentPick(item,cam,true));
                ENV_CHECK(s.sprites[neighbor].model==envTexture(device,"battery")->model);
                ENV_CHECK(s.sprites[table].model==envTexture(device,"table")->model);
            }
        }
    }
    // A true non-portable structure is not a replacement portable owner.
    // Keep its usual support geometry even should it share this receipt.
    {
        auto cam=environmentCamera(1); auto s=scene(); const unsigned cid=serial+30;
        auto top=s.add("table",2.8f,-4,0,0,cid); s.add("folder",3.1f,-4,0,0,cid);
        s.assemble(cam);
        ENV_CHECK(s.sprites[top].model==envTexture(device,"table")->model && s.sprites[top].kind==3);
    }
    // Existing open-container and stove presentation stays a flat, native-
    // targetable item; a neighboring empty folder never becomes a support.
    for (bool stove : {false,true}) {
        auto s=scene(); auto cam=environmentCamera(1,35,56,14);
        auto fixture=s.add(stove?"folder-qa-stove":"folder-qa-locker",2.8f);
        auto body=s.add("folder",3.1f); s.assemble(cam); s.place(cam);
        ENV_CHECK(stove?s.sprites[fixture].stove:
                  (s.sprites[fixture].model && (s.sprites[fixture].model->flags&StructureModels::open)));
        const auto &item=s.sprites[body];
        ENV_CHECK(item.slot.size>0 && !item.slot.modelAllowed);
        ENV_CHECK(environmentPick(item,cam,true));
    }
    for (auto mode : {0,1}) { // F8-off / F9-off, independently
        enabled.store(mode!=0); modelPreference().active.store(mode==0);
        auto s=scene();auto i=s.add("folder");
        ENV_CHECK(!s.sprites[i].model && !s.sprites[i].kind);
        ENV_CHECK(s.sprites[i].appearance->rgba==envTexture(device,"folder")->rgba);
    }
    enabled.store(true); modelPreference().active.store(true);
    {
        auto s=scene(); auto cam=environmentCamera(0);
        auto hud=s.add("folder",3.f,40), body=s.add("folder",3.1f,-4,0,0,serial+30);
        auto label=s.add("folder_paper",3.2f,-4,0,0,serial+30,0xffddaa99u);
        s.assemble(cam);
        ENV_CHECK(!s.sprites[hud].model && !s.sprites[body].model);
        ENV_CHECK(!(s.sprites[label].color>>24)); // original full tinted composite
    }
    // The visible battery body is ordinary loose portable art, not a machine.
    auto* cell=envTexture(device,"battery");auto* big=envTexture(device,"battery-big");auto* charger=envTexture(device,"charger");
    ENV_CHECK(cell->hash==0x46faadde4f599022ull&&big->hash==0xcc356af94cdcc67dull);
    printf("ENV catalog battery old hint %u model %u large old hint %u model %u charger hint %u model %u\n",cell->kind,cell->model?cell->model->kind:0,big->kind,big->model?big->model->kind:0,charger->kind,charger->model?charger->model->kind:0);
    ENV_CHECK(!cell->kind&&!big->kind&&cell->model&&cell->model->kind==StructureModels::portableItem&&big->model&&big->model->kind==StructureModels::portableItem);
    ENV_CHECK(charger->model&&charger->model->kind!=StructureModels::portableItem);
    for(bool table:{false,true})for(bool wires:{false,true}){
        auto s=scene();auto cam=environmentCamera(1,32,67,table?12.f:2.f);if(table)s.add("table",2.8f);
        unsigned battery=s.add("battery",3.1f, -4,-2.f,0,serial+30);s.add(wires?"battery-wires":"charged",3.2f,-4,-2.f,0,serial+30);
        unsigned large=s.add("battery-big",3.3f,-4,3.f,2.f,serial+31);s.add("charged-big",3.4f,-4,3.f,2.f,serial+31);
        s.assemble(cam);s.place(cam);auto& a=s.sprites[battery];auto& b=s.sprites[large];
        printf("ENV battery state table=%d wires=%d a kind=%u support=%f b kind=%u support=%f\n",table,wires,a.kind,a.supportZ,b.kind,b.supportZ);
        ENV_CHECK(std::abs(a.supportZ-(table?12.25f:0.f))<.1f&&std::abs(b.supportZ-(table?12.25f:0.f))<.1f);
        ENV_CHECK(b.kind==StructureModels::portableItem&&b.model&&b.slot.modelAllowed);
        ENV_CHECK(wires?!a.model:(a.kind==StructureModels::portableItem&&a.model&&a.slot.modelAllowed));
        for(auto i:{battery,large}){auto& item=s.sprites[i];auto e=environmentBounds(item,cam);
            ENV_CHECK(e.lowZ>=item.supportZ-.03f&&e.highZ<=item.supportZ+std::max(item.slot.size,10.f)+.04f);
            environmentReport(i==battery?"battery":"battery-big",item,cam);}
        environmentCapture(device,s,battery,cam,std::string("env-battery-")+(table?"table":"floor")+(wires?"-wires":"-charged"));
    }
    // The same raw native tile holds floor/table items and unrelated high art.
    for(bool table:{false,true}){
        auto s=scene();auto cam=environmentCamera(1,54,82,table?16.f:8.f);
        if(table)s.add("table",2.8f);
        unsigned cuffFloor=s.add("cuff",2.4f,-4,-3.f,0,0,~0u,0x17);
        unsigned cuffTop=s.add("cuff",3.4f,-4,4.f,3.f,0,~0u,0x22);
        unsigned gate=s.add("gate",3.05f,-4,0,-12,0,~0u,0x31);
        unsigned lamp=s.add("floodlight",3.05f,-4,-11,1,0,~0u,0x33);
        s.assemble(cam);s.place(cam);
        ENV_CHECK(s.sprites[gate].supportZ==0);
        ENV_CHECK(s.sprites[cuffFloor].supportZ==0&&std::abs(s.sprites[cuffTop].supportZ-(table?12.25f:0.f))<.1f);
        for(auto i:{cuffFloor,cuffTop}){auto& item=s.sprites[i];auto b=environmentOpaqueCardBounds(item,cam);printf("ENV cuff opaque height %.3f..%.3f slot %.3f support %.3f\n",b.lowZ,b.highZ,item.slot.size,item.supportZ);fflush(stdout);ENV_CHECK(b.lowZ>=item.supportZ-.03f&&b.highZ<=item.supportZ+12.f);environmentReport(i==cuffFloor?"cuff-floor":"cuff-top",item,cam);}
        environmentReport("scangate",s.sprites[gate],cam);environmentReport("floodlight",s.sprites[lamp],cam);
        environmentCapture(device,s,cuffTop,cam,table?"env-cuff-table-tall":"env-cuff-floor-tall");
    }
    // Counter-sized authored roof remains available, but a shifted item does
    // not share that roof merely because its tile matches.
    {
        auto s=scene();auto cam=environmentCamera(1,48,72,18);s.add("table",2.8f);
        unsigned oven=s.add("microwave",3.05f);unsigned centered=s.add("cuff",3.3f);unsigned shifted=s.add("cuff",3.4f,-4,13.f,0);
        s.assemble(cam);s.place(cam);
        auto roof=counterRoof(s.sprites[oven]);ENV_CHECK(roof.radius>0&&roof.height>0);
        ENV_CHECK(s.sprites[centered].supportZ>12.25f+roof.height-.1f&&std::abs(s.sprites[shifted].supportZ-12.25f)<.1f);
        environmentReport("cuff-valid-counter-roof",s.sprites[centered],cam);environmentReport("cuff-shifted-table",s.sprites[shifted],cam);
        environmentCapture(device,s,centered,cam,"env-cuff-counter-roof");
    }
    // Actual square and round art, all native cardinals, on both DM planes.
    for(const std::string kind:{"vent","scrub"})for(const std::string dir:{"s","n","e","w"})for(int plane:{-6,-4}){
        auto s=scene();auto cam=environmentCamera(1,43,57,1.f);
        unsigned i=s.add(kind+"-"+dir,2.6f,plane);s.assemble(cam);auto& a=s.sprites[i];
        ENV_CHECK(a.model&&a.kind==StructureModels::floorDevice&&VentPlan::owns(a.model->hash));auto b=environmentBounds(a,cam);
        ENV_CHECK(b.lowZ>=-.03f&&b.highZ<2.1f&&b.highX-b.lowX<=19.04f&&b.highY-b.lowY<=19.04f);
        environmentReport((kind+"-"+dir+"-raw").c_str(),a,cam);
        if(dir=="s"||dir=="e")environmentCapture(device,s,i,cam,kind+"-"+dir+(plane==-6?"-plating-raw":"-floor-raw"));
    }
    for(const std::string kind:{"vent","scrub"})for(const std::string dir:{"s","n","e","w"})for(int plane:{-6,-4}){
        auto s=scene();auto cam=environmentCamera(1,43,57,1.f);
        unsigned p=s.add("pipe-exposed-"+dir,2.1f,-6,0,0,serial+30,0xffeeeeeeu);
        unsigned i=s.add(kind+"-"+dir,2.6f,plane,0,0,serial+30);
        unsigned c=s.add(kind+"-cap-"+dir,2.7f,plane,0,0,serial+30,0xffeeeeeeu);
        s.assemble(cam);auto& a=s.sprites[i];
        ENV_CHECK(a.model&&a.kind==StructureModels::floorDevice);
        auto b=environmentBounds(a,cam);ENV_CHECK(b.lowZ>=-.03f&&b.highZ<2.1f);
        if(plane==-4){
            ENV_CHECK(!(s.sprites[c].color>>24)&&a.floorPlanExtras&&!a.appearance->floorPlanRects.empty());
            const auto* owner=envTexture(device,kind+"-"+dir);
            unsigned drawn[32*32]{};
            for(const auto& r:a.appearance->floorPlanRects)for(unsigned y=r[1];y<r[3];++y)for(unsigned x=r[0];x<r[2];++x){
                ENV_CHECK(x<32&&y<32);++drawn[y*32+x];
            }
            for(unsigned p=0;p<32*32;++p)ENV_CHECK(drawn[p]==unsigned(a.appearance->alpha[p]>8&&owner->alpha[p]<=8));
        }
        else {ENV_CHECK(s.sprites[c].color>>24);auto cap=environmentBounds(s.sprites[c],cam);ENV_CHECK(cap.highZ<=1.1f);}
        ENV_CHECK(s.sprites[p].color>>24);auto pipe=environmentBounds(s.sprites[p],cam);ENV_CHECK(pipe.highZ<=1.1f);
        environmentReport((kind+"-"+dir+"-compound").c_str(),a,cam);
        if(dir=="s"||dir=="e")environmentCapture(device,s,i,cam,kind+"-"+dir+(plane==-6?"-plating-split":"-floor-split"));
    }
    for(const std::string kind:{"vent","scrub"})for(const std::string dir:{"s","n","e","w"})for(int plane:{-6,-4})for(bool pipe:{false,true}){
        auto s=scene();auto cam=environmentCamera(1,43,57,1.f);
        unsigned i=s.add(kind+(pipe?"-pipe-flat-":"-flat-")+dir,2.6f,plane);s.assemble(cam);
        auto& a=s.sprites[i];auto b=environmentBounds(a,cam);
        // Independently authored exact composite: known legacy horizontal
        // fallback, not a guessed new mesh from hidden pipe contents.
        ENV_CHECK(!a.model&&a.kind==17&&b.lowZ>=-.03f&&b.highZ<2.1f&&b.highZ-b.lowZ<.04f);
        environmentReport((kind+"-flattened-"+dir).c_str(),a,cam);
        if((dir=="s"||dir=="e")&&pipe)environmentCapture(device,s,i,cam,kind+"-"+dir+(plane==-6?"-plating-flat":"-floor-flat"));
    }
    // A known source phase does not stand upright during animation.
    for(const std::string kind:{"vent","scrub"})for(const std::string dir:{"s","n","e","w"}){
        auto s=scene();auto cam=environmentCamera(2,43,57,1.f);unsigned i=s.add(kind+"-"+dir+"-last",2.6f,-6);
        ENV_CHECK(s.sprites[i].model&&s.sprites[i].kind==StructureModels::floorDevice);
        auto b=environmentBounds(s.sprites[i],cam);ENV_CHECK(b.lowZ>=-.03f&&b.highZ<2.1f);
        environmentReport((kind+"-last-"+dir).c_str(),s.sprites[i],cam);
    }
    // Decorative solid stair art is the same native asset as a flight: lack
    // of level proof only permits a shallow tread, not 48px invented ascent.
    for(const std::string dir:{"s","n","e","w"})for(bool flight:{false,true}){
        auto s=scene();Camera inside{480,420};inside.eyeZ=24;inside.eyeX=0;inside.eyeY=-32;
        unsigned i=s.add("stairs-"+dir,1.9f,-6);auto& stair=s.sprites[i];
        ENV_CHECK(stair.model&&stair.kind==StructureModels::stairs&&stair.axis>=1&&stair.axis<=4);
        if(flight){unsigned marker=s.add("arrow",2.2f,-4,0,0,serial+30,0xb44a9644u);ENV_CHECK(s.sprites[marker].stairMarker);}
        auto cid=field<uint64_t>(stair.data,0xc);stairConnections.erase(cid);placeStairs(s.sprites,inside);
        ENV_CHECK(stair.flight==flight&&(!flight?inside.eyeZ==24:inside.eyeZ>24));
        ENV_CHECK((stairConnections.find(cid)!=stairConnections.end())==flight);
        auto cam=environmentCamera(1,80,95,flight?22.f:1.f);auto b=environmentBounds(stair,cam);
        ENV_CHECK(b.lowZ>=-.04f&&(flight?b.highZ>=40.f:(b.highZ>=1.6f&&b.highZ<=1.86f)));
        environmentReport(("stairs-"+dir+(flight?"-confirmed":"-decorative")).c_str(),stair,cam);
        // Indicator confirms level, but is not an additional mesh in this
        // fixture's beauty shot. Native actual arrow remains intact in game.
        if(dir=="s"||dir=="e")environmentCapture(device,s,i,cam,"env-stairs-"+dir+(flight?"-confirmed":"-decorative"));
        stairConnections.erase(cid);
    }
    for(const std::string state:{"stairs_wood","stairs-l","stairs-r","stairs-m","stairs_frame"})for(const std::string dir:{"s","e"}){
        auto s=scene();auto cam=environmentCamera(1,55,66,1.f);unsigned i=s.add(state+"-"+dir,1.9f,-6);
        auto& a=s.sprites[i];placeStairs(s.sprites,cam);ENV_CHECK(!a.flight);
        auto b=environmentBounds(a,cam);ENV_CHECK(b.highZ<2.0f);
        if(state=="stairs_frame")ENV_CHECK(b.highZ-b.lowZ<.05f);
        environmentReport((state+"-"+dir).c_str(),a,cam);
        if(dir=="s")environmentCapture(device,s,i,cam,"env-"+state+"-decorative");
    }
    // Cube barricades and thin plank closures retain exact different depth.
    for(const std::string state:{"woodenbarricade","woodenbarricade_snow","plankbarricade","plankbarricade_snow"}){
        auto s=scene();auto cam=environmentCamera(1,48,78,15.f);unsigned i=s.add(state);auto& a=s.sprites[i];
        ENV_CHECK(a.model&&a.model->kind==54&&!a.model->turnable);
        auto b=environmentBounds(a,cam);ENV_CHECK(b.lowZ>=-.04f&&b.highZ>=28.f&&b.highZ<=32.04f);
        const float width=b.highX-b.lowX,depth=b.highY-b.lowY;
        if(state.find("wooden")==0)ENV_CHECK(width>=31.8f&&depth>=31.8f);else ENV_CHECK(width>=31.8f&&depth<8.f);
        environmentReport(state.c_str(),a,cam);environmentCapture(device,s,i,cam,"env-"+state);
    }
    // Exact cabinet sources: normal contents+door overlay, wall offset with
    // actual mounted gate. Centered empty wall frame must not become a wall.
    for(const auto& state:{std::string("extinguisher"),std::string("extinguisher_default"),std::string("extinguisher_mini"),std::string("extinguisher_advanced"),std::string("extinguisher_crafted")}){
        for(bool open:{false,true}){
            auto s=scene();auto cam=environmentCamera(0,28,77,23.f);
            const auto door=open?"door_open":"door";unsigned i=s.add("cab-"+state,3.1f,-4,0,-29,serial+30);
            unsigned j=s.add(std::string("cab-")+door,3.2f,-4,0,-29,serial+30);
            s.assemble(cam);auto& a=s.sprites[i];ENV_CHECK(a.model&&a.kind==StructureModels::mounted&&!(s.sprites[j].color>>24));
            a.doorX=-16;a.doorY=-48;a.doorW=a.doorH=32;resolveMountedModel(a);ENV_CHECK(a.kind==14&&a.model);
            auto b=environmentBounds(a,cam);ENV_CHECK(b.highZ-b.lowZ>20.f&&b.highZ-b.lowZ<22.f);
            environmentReport(("cab-"+state+"-"+door).c_str(),a,cam);
            if(state=="extinguisher"||state=="extinguisher_default")environmentCapture(device,s,i,cam,"env-cab-"+state+"-"+door);
            // Independent actual composition must have exact authored binding
            // even where the producer supplies the flattened native frame.
            auto flat=scene();unsigned k=flat.add("cab-"+state+"-"+door,3.1f,-4,0,-29);auto& f=flat.sprites[k];
            ENV_CHECK(f.kind==StructureModels::mounted&&f.model);f.doorX=-16;f.doorY=-48;f.doorW=f.doorH=32;resolveMountedModel(f);ENV_CHECK(f.kind==14);
            environmentReport(("cab-flat-"+state+"-"+door).c_str(),f,cam);
        }
    }
    {
        auto s=scene();auto cam=environmentCamera(1,38,70,5.f);unsigned i=s.add("cab-extinguisher");
        auto& a=s.sprites[i];a.doorX=-16;a.doorY=-48;a.doorW=a.doorH=32;resolveMountedModel(a);ENV_CHECK(!a.model&&!a.kind);
        unsigned door=s.add("cab-door_open",3.2f,-4,3.f,0);ENV_CHECK(!s.sprites[door].model);
        environmentReport("cab-unmounted",a,cam);
    }
    // The three pinned open beakers have an actual lid overlay in the DM.
    // Verify exact native 2D pixels on floor/table; unsupported visible layers
    // must not be mapped to the open mesh. No new geometry entries.
    for (const std::string state : {"beaker","beakerlarge","beakerwhite"}) {
        const auto* reference=envTexture(device,state+"-closed");
        ENV_CHECK(envTexture(device,state)->model && !envTexture(device,state+"-lid")->model && !reference->model);
        for (bool table : {false,true}) for (bool flat : {false,true}) {
            auto s=scene();auto cam=environmentCamera(0,35,54,table?12.f:1.f);
            if (table) s.add("table",2.8f);
            unsigned i=s.add(flat?state+"-closed":state,3.1f,-4,0,0,serial+30);
            if (!flat) s.add(state+"-lid",3.2f,-4,0,0,serial+30);
            unsigned neighbor=s.add(state,3.1f,-4,9,0);
            s.assemble(cam); s.place(cam);
            const auto& item=s.sprites[i];
            ENV_CHECK(!item.model && item.kind==0 && !item.viewAppearance &&
                      item.appearance->alpha==reference->alpha);
            for (size_t k=0; k<reference->alpha.size(); ++k)
                if (reference->alpha[k]>8)
                    ENV_CHECK(!memcmp(&item.appearance->rgba[4*k],&reference->rgba[4*k],4));
            ENV_CHECK(environmentPick(item,cam,true));
            ENV_CHECK(s.sprites[neighbor].model==envTexture(device,state)->model);
        }
        // A full reagent layer also needs a liquid surface the bare mesh
        // does not provide. Compare exact white art and actual tinted 2D
        // composition (don't invent volume, material or colour matrix).
        const auto* filled=envTexture(device,state+"-filled");
        ENV_CHECK(!filled->model&&!envTexture(device,state+"-fill100")->model);
        for (DWORD tint : {0xffffffffu,0xffc0d0ffu}) {
            std::vector<unsigned char> nativeRgba,nativeAlpha;
            for (bool models : {false,true}) {
                enabled.store(models); modelPreference().active.store(models);
                auto s=scene();auto cam=environmentCamera(0);
                unsigned i=s.add(state,3.1f,-4,0,0,serial+30);
                s.add(state+"-fill100",3.2f,-4,0,0,serial+30,tint);
                s.assemble(cam);
                const auto& item=s.sprites[i];
                ENV_CHECK(!item.model&&!item.kind&&!item.viewAppearance);
                if (!models) {nativeRgba=item.appearance->rgba;nativeAlpha=item.appearance->alpha;}
                else {
                    ENV_CHECK(item.appearance->rgba==nativeRgba&&item.appearance->alpha==nativeAlpha);
                    if (tint==0xffffffffu) {
                        ENV_CHECK(item.appearance->alpha==filled->alpha);
                        // PIL and native float blend round a few translucent
                        // white-beaker RGB channels differently (<=1). Native
                        // F9 off/on remains a strict byte comparison above.
                        for (size_t k=0;k<filled->alpha.size();++k)
                            if (filled->alpha[k]>8)
                                for (unsigned c=0;c<3;++c)
                                    ENV_CHECK(std::abs(int(item.appearance->rgba[4*k+c])-int(filled->rgba[4*k+c]))<=1);
                    }
                    s.place(cam);ENV_CHECK(environmentPick(item,cam,true));
                }
            }
        }
        for (bool models : {false,true}) {
            enabled.store(models); modelPreference().active.store(models);
            auto s=scene();auto cam=environmentCamera(0);
            unsigned i=s.add(state,3.1f,-4,0,0,serial+30);
            s.add(state+"-lid",3.2f,-4,0,0,serial+30,0u); // invisible lid
            s.assemble(cam);s.place(cam);
            ENV_CHECK(bool(s.sprites[i].model)==models);
        }
        enabled.store(true); modelPreference().active.store(true);
    }
    modelPreference().facePlayer=previousFace;modelPreference().active=previousModels;enabled=previousEnabled;
    activeCamera=previousCamera;lightWidth=oldW;lightHeight=oldH;
    for(unsigned i=0;i<count;++i){auto it=textures.find(58500+i);if(it!=textures.end()){if(it->second.gpu)it->second.gpu->Release();textures.erase(it);}}
    environmentPixels.clear();
    printf("Environment actual source fixture: %u registered source/composite frames, %u gate failures\n",count,environmentFailures);fflush(stdout);
    assert(environmentFailures==0);
}

#undef ENV_CHECK
