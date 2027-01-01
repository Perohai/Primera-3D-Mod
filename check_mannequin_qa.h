// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Reusable offscreen acceptance fixture for actual native DMI art. Binary input
// is produced by prepare_mannequin_qa.py. The fixture does not access BYOND,
// accounts, network or a player's camera. Every source pixel is hash-checked.
struct MannequinPixels {
    std::vector<unsigned char> rgba;
    uint32_t info[4]{};
};
static std::vector<MannequinPixels> mannequinPixels;
#include "check_gags_renderer.h"
#include "check_eye_qa.h"
#include "check_wardrobe_qa.h"
#include "check_hair_seam_qa.h"
static const void* __fastcall mannequinProvider(void*,void*,uint32_t image) {
    constexpr unsigned start=57000;
    if(image<start || image-start>=mannequinPixels.size())return nullptr;
    return mannequinPixels[image-start].info;
}
static std::vector<unsigned char> readMannequinFile(const wchar_t* path) {
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    assert(file!=INVALID_HANDLE_VALUE);
    LARGE_INTEGER length{};assert(GetFileSizeEx(file,&length)&&length.QuadPart>0&&length.QuadPart<512ll*1024*1024);
    std::vector<unsigned char> result(size_t(length.QuadPart));
    DWORD bytes=0;
    assert(ReadFile(file,result.data(),DWORD(result.size()),&bytes,nullptr)&&bytes==result.size());
    CloseHandle(file);return result;
}
struct MannequinReader {
    const std::vector<unsigned char>& data;size_t pos=0;
    template<class T> T read() {
        T value{};assert(pos+sizeof(T)<=data.size());memcpy(&value,data.data()+pos,sizeof(T));
        pos+=sizeof(T);return value;
    }
    const unsigned char* readBytes(size_t count) {
        assert(count<=data.size()-pos);auto* p=data.data()+pos;pos+=count;return p;
    }
};
struct MannequinMask {
    unsigned count=0,largest=0;int top=420,bottom=-1,left=480,right=-1;
};
static std::array<MannequinMask,5> mannequinMasks(const std::vector<unsigned char>& bytes,bool connected) {
    constexpr int w=480,h=420;
    assert(bytes.size()==w*h*4);
    std::array<MannequinMask,5> stats{};
    std::vector<uint8_t> labels(w*h,0);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const int i=y*w+x;const auto* p=bytes.data()+size_t(i)*4;
        const int b=p[0],g=p[1],r=p[2];
        if(b==0x3e&&g==0x32&&r==0x23)continue;
        auto update=[&](unsigned category){
            auto& v=stats[category];++v.count;v.top=std::min(v.top,y);v.bottom=std::max(v.bottom,y);
            v.left=std::min(v.left,x);v.right=std::max(v.right,x);
        };
        update(0);
        // Chroma of exact native diagnostic tints survives grayscale source
        // and scalar light. Don't confuse ordinary brown skin with red arm,
        // or SWAT's genuine teal visor material with a diagnostic cyan iris.
        const bool greenSkin=g>=32&&g>6*r&&g>6*b;
        const bool greenEye=g>=32&&std::abs(g-3*r)<=6&&std::abs(8*b-3*g)<=14;
        const bool cyanEye=g>=32&&b>=32&&std::abs(g-8*r)<=8&&std::abs(6*b-7*g)<=14;
        unsigned category=r>=32&&r>6*g&&r>6*b?1u:
                          b>=32&&b>6*r&&b>6*g?2u:
                          greenSkin||greenEye?3u:cyanEye?4u:0u;
        if(category){labels[i]=uint8_t(category);update(category);}
    }
    if(connected){
        std::vector<int> queue;
        queue.reserve(w*h/4);
        for(int i=0;i<w*h;++i){
            const unsigned cat=labels[i];if(!cat)continue;labels[i]=0;queue.clear();queue.push_back(i);
            for(size_t j=0;j<queue.size();++j){
                const int px=queue[j]%w,py=queue[j]/w;
                for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                    const int x=px+dx,y=py+dy;if(x<0||y<0||x>=w||y>=h)continue;
                    const int at=y*w+x;
                    if(labels[at]==cat){labels[at]=0;queue.push_back(at);}
                }
            }
            stats[cat].largest=std::max(stats[cat].largest,unsigned(queue.size()));
        }
    }
    return stats;
}
static void saveMannequinSheet(const std::wstring& path,const std::vector<unsigned char>& bytes,
                                unsigned width,unsigned height) {
    BITMAPFILEHEADER fh{};fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(BITMAPINFOHEADER);
    fh.bfSize=fh.bfOffBits+DWORD(bytes.size());
    BITMAPINFOHEADER ih{};ih.biSize=sizeof(ih);ih.biWidth=LONG(width);ih.biHeight=-LONG(height);
    ih.biPlanes=1;ih.biBitCount=32;
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    assert(file!=INVALID_HANDLE_VALUE);
    DWORD written=0;assert(WriteFile(file,&fh,sizeof(fh),&written,nullptr)&&written==sizeof(fh));
    assert(WriteFile(file,&ih,sizeof(ih),&written,nullptr)&&written==sizeof(ih));
    assert(WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size());
    CloseHandle(file);
}
// Same actual cached native fixture, same eye/anchor and independent center
// ray per repeated actor. Warmed CPU geometry emission + clipping + picking,
// including actual observed extras. No GPU submission, cache rebuild, game
// tick, IPC, FPS or server measurements. Matched old/new fixture source only.
static void timeMannequin(FILE* report,const std::string& name,Sprite actor) {
    if(!actor.character&&!gagsCase(name))return;
    const auto* previous=activeCamera;
    Camera cam{480,420};cam.eyeX=43.84062f;cam.eyeY=-4.15938f;cam.eyeZ=16;
    cam.playerX=cam.eyeX;cam.playerY=cam.eyeY;cam.view={true,-.7853981634f,0};
    activeCamera=&cam;
    Batch body{actor.character?&actor.character->texture:(actor.viewAppearance?actor.viewAppearance:actor.appearance),{}};
    Batch extras{actor.character?&actor.character->extras:nullptr,{}};
    LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
    for(unsigned count:{1u,10u,30u}){
        std::vector<double> times;unsigned triangles=0;
        for(unsigned repeat=0;repeat<35;++repeat){
            LARGE_INTEGER start{},end{};QueryPerformanceCounter(&start);
            unsigned submitted=0;
            for(unsigned i=0;i<count;++i){
                body.vertices.clear();extras.vertices.clear();
                if(actor.character)drawCharacter(body,actor,cam,false);
                else ::sprite(body,actor,cam);
                AimHit hit{};float depth=1e30f;pickTriangles(body,0,actor,cam,hit,depth);
                submitted+=unsigned(body.vertices.size()/3);
                if(actor.character&&actor.character->hasExtras) {
                    drawCharacterExtras(extras,actor,cam);
                    pickTriangles(extras,0,actor,cam,hit,depth);
                    submitted+=unsigned(extras.vertices.size()/3);
                }
            }
            QueryPerformanceCounter(&end);
            if(repeat>=5)times.push_back(1000.*double(end.QuadPart-start.QuadPart)/double(freq.QuadPart));
            if(!triangles)triangles=submitted/count;else assert(triangles==submitted/count);
        }
        std::sort(times.begin(),times.end());
        fprintf(report,"%s\t%u\t%u\t%.5f\t%.5f\n",name.c_str(),count,triangles,times[15],times[28]);
        printf("Mannequin CPU matched %s: %u actors, %u triangles/actor, p50 %.3f ms p95 %.3f ms\n",
               name.c_str(),count,triangles,times[15],times[28]);
    }
    fflush(report);activeCamera=previous;
}
static void checkMannequinDevice(IDirect3DDevice9* device) {
    wchar_t input[MAX_PATH]{},output[MAX_PATH]{};
    const DWORD a=GetEnvironmentVariableW(L"PRIMERA_MANNEQUIN_INPUT",input,MAX_PATH);
    if(!a||a>=MAX_PATH)return;
    const DWORD b=GetEnvironmentVariableW(L"PRIMERA_MANNEQUIN_OUTPUT",output,MAX_PATH);
    assert(b&&b<MAX_PATH);
    const auto bytes=readMannequinFile(input);MannequinReader reader{bytes};
    assert(!memcmp(reader.readBytes(4),"MNQ1",4));
    const unsigned total=reader.read<uint32_t>();assert(total&&total<20000);
    const std::wstring outputDir(output),reportPath=outputDir+L"\\metrics.tsv";
    FILE* report=nullptr;
    assert(GetFileAttributesW(reportPath.c_str())==INVALID_FILE_ATTRIBUTES);
    assert(_wfopen_s(&report,reportPath.c_str(),L"wb")==0&&report);
    fprintf(report,"case\tnative\televation\toctant\tmodel\treason\tactual_facing\tregions\troles\trequire_model\tpick\tvisible\t"
                   "red\tred_largest\tblue\tblue_largest\tgreen\tgreen_largest\tgreen_top\tgreen_bottom\tcyan\tcyan_top\tcyan_bottom\tbbox_top\tbbox_bottom\n");
    FILE* perf=nullptr; FILE* gags=nullptr; FILE* eyes=nullptr; FILE* eyeRaster=nullptr; FILE* wardrobe=nullptr; FILE* face=nullptr; FILE* faceRaster=nullptr; FILE* hairSeam=nullptr;
#ifndef PRIMERA_GAGS_LEGACY_QA
    bool testedGagsTransitions=false;
#endif
    if(characterTestOption(L"PRIMERA_MANNEQUIN_BENCH")) {
        const auto perfPath=outputDir+L"\\bench.tsv";
        assert(GetFileAttributesW(perfPath.c_str())==INVALID_FILE_ATTRIBUTES);
        assert(_wfopen_s(&perf,perfPath.c_str(),L"wb")==0&&perf);
        fprintf(perf,"case\tactors\ttriangles_per_actor\tp50_ms\tp95_ms\n");
    }
    const auto provider=reinterpret_cast<NativePixels>(&mannequinProvider);
    const bool oldEnabled=enabled.exchange(true),oldActive=modelPreference().active.exchange(true);
    const bool oldFace=modelPreference().facePlayer;modelPreference().facePlayer=false;
    const auto oldWidth=lightWidth,oldHeight=lightHeight;lightWidth=lightHeight=512;
    const auto* oldCamera=activeCamera;
    wchar_t radiusOption[16]{};
    float eyeRadius=62.f;
    if(GetEnvironmentVariableW(L"PRIMERA_EYE_QA_RADIUS",radiusOption,16)){
        const float requested=float(_wtof(radiusOption));
        assert(requested>=30.f&&requested<=150.f);eyeRadius=requested;
    }
    const bool wardrobeFast=characterTestOption(L"PRIMERA_WARDROBE_FAST");
    const bool wardrobeSave=characterTestOption(L"PRIMERA_WARDROBE_SAVE");
    unsigned wardrobeSaved=0;bool testedHairSeamModes=false;
    constexpr unsigned start=57000,cellW=160,cellH=204,sheetW=cellW*8;
    unsigned rendered=0,models=0,fallbacks=0;
    for(unsigned test=0;test<total;++test) {
        const unsigned nameLength=reader.read<uint16_t>(),native=reader.read<uint8_t>(),
                       elevations=reader.read<uint8_t>(),required=reader.read<uint8_t>(),layers=reader.read<uint8_t>();
        assert(nameLength&&nameLength<=90&&native<4&&(elevations==1||elevations==3)&&layers>0&&layers<=96);
        const auto* nameBytes=reader.readBytes(nameLength);
        const std::string name(reinterpret_cast<const char*>(nameBytes),nameLength);
        for(unsigned char c:name)assert((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_');
        const std::wstring wide(name.begin(),name.end());
        const bool isGags=gagsCase(name);
        const bool isEye=eyeQaCase(name);
        const bool isFace=faceQaCase(name);
        const bool isHairSeam=hairSeamQaCase(name)&&characterTestOption(L"PRIMERA_HAIR_SEAM_QA");
        const bool isWardrobe=wardrobeQaCase(name);
        const bool projectionOnly=isWardrobe&&wardrobeFast;
        if(isWardrobe&&!wardrobe){
            const auto path=outputDir+L"\\wardrobe.tsv";
            assert(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&wardrobe,path.c_str(),L"wb")==0&&wardrobe);
            fprintf(wardrobe,"case\tnative\tmodel\treason\tfacing\tregions\troles\texact_role\traw_hash\tw\th\trow_valid\tnative_mismatch\t"
                "atlas_s\tatlas_n\tatlas_e\tatlas_w\tfaces\tgeometry_hash\teye_sl\teye_sr\teye_el\teye_wr\teye_other\tbacking_pixels\tbacking_mismatch\tapprox_color_s\tapprox_color_n\tapprox_color_e\tapprox_color_w\tborrowed_garment_s\tborrowed_garment_n\tborrowed_garment_e\tborrowed_garment_w\teye_neutral\teye_detail_s\teye_detail_n\teye_detail_e\teye_detail_w\n");
            FILE* mode=nullptr;const auto note=outputDir+L"\\wardrobe-mode.txt";
            assert(_wfopen_s(&mode,note.c_str(),L"wb")==0&&mode);
            fputs(wardrobeFast?"projection-only: visible=triangle count; no framebuffer raster/readback\n":
                "full-D3D9: visible=rendered foreground pixels; selected captures\n",mode);fclose(mode);
        }

        if(isHairSeam&&!hairSeam){
            const auto path=outputDir+L"\\hair-seam.tsv";
            assert(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&hairSeam,path.c_str(),L"wb")==0&&hairSeam);
            fprintf(hairSeam,"case\tnative\tmodel\tvalid\tcoffeehouse\tcompact_cut\tprofile_sides\tfaces\tgeometry_hash\tatlas_s\tatlas_n\tatlas_e\tatlas_w\n");
        }
        if(isFace&&!face){
            const auto path=outputDir+L"\\face.tsv",raster=outputDir+L"\\face-raster.tsv";
            assert(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES&&GetFileAttributesW(raster.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&face,path.c_str(),L"wb")==0&&face&&_wfopen_s(&faceRaster,raster.c_str(),L"wb")==0&&faceRaster);
            fprintf(face,"case\tnative\tmodel\tnose_sides\tmouth_sides\tmouth_rgba\thead_rgba\n");
            fprintf(faceRaster,"case\televation\toctant\tnose_triangles\tmouth_triangles\tnose_width\tnose_height\tmouth_width\tmouth_height\traster_ab_measured\tnose_diff_pixels\tmouth_diff_pixels\tmouth_focus_pick\n");
        }
        if(isEye&&!eyes){
            const auto path=outputDir+L"\\eyes.tsv";
            assert(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&eyes,path.c_str(),L"wb")==0&&eyes);
            fprintf(eyes,"case\tnative\tmodel\tleft_flags\tright_flags\ts_left\ts_right\te_left\tw_right\tother_alpha\tneutral_eye\tdetail_s\tdetail_n\tdetail_e\tdetail_w\tpatch_s_left\tpatch_s_right\tpatch_e_left\tpatch_w_right\n");
            const auto rasterPath=outputDir+L"\\eye-raster.tsv";
            assert(GetFileAttributesW(rasterPath.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&eyeRaster,rasterPath.c_str(),L"wb")==0&&eyeRaster);
            fprintf(eyeRaster,"case\televation\toctant\thead_w\thead_h");
            for(const char* prefix:{"left","right"})for(const char* col:{"pixels","sclera","iris","pupil","outline","w","h","projected_w","projected_h","nested","attached","focus_pick"})
                fprintf(eyeRaster,"\t%s_%s",prefix,col);
            fputc('\n',eyeRaster);

        }

        const unsigned targetIndex=isGags||isWardrobe?gagsTarget(name):0;
        assert(!isGags||targetIndex<layers);assert(!isWardrobe||targetIndex<layers||targetIndex==99);
        if(isGags&&!gags){
            const std::wstring path=outputDir+L"\\gags.tsv";
            assert(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES);
            assert(_wfopen_s(&gags,path.c_str(),L"wb")==0&&gags);
            fprintf(gags,"case\tnative\texact_role\tmodel\tmatch_status\tcandidate\tmask\tmatch_role\tmatch_cut\tpreset_roles\tcut\traw_hash\tgeometry_hash\tfaces\tnative_mismatch\t"
                         "proof_s\tproof_n\tproof_e\tproof_w\tatlas_s\tatlas_n\tatlas_e\tatlas_w\n");
        }
        std::vector<std::array<unsigned char,stride>> raw(layers);
        std::vector<Sprite> scene;mannequinPixels.clear();mannequinPixels.resize(layers);
        const uint64_t cid=0x715300000001ull+(uint64_t(test)<<32);
        for(unsigned i=0;i<layers;++i) {
            const unsigned w=reader.read<uint16_t>(),h=reader.read<uint16_t>();
            const DWORD tint=reader.read<uint32_t>();const uint64_t expected=reader.read<uint64_t>();
            assert(w&&h&&w<=96&&h<=96);
            const size_t length=size_t(w)*h*4;
            const auto* rgba=reader.readBytes(length);auto& p=mannequinPixels[i];
            p.rgba.assign(rgba,rgba+length);
            uint64_t hash=14695981039346656037ull;
            for(size_t j=0;j<length;++j)hash=(hash^(rgba[j|3]?rgba[j]:uint8_t(0)))*1099511628211ull;
            assert(hash==expected);
            p.info[0]=uint32_t(reinterpret_cast<uintptr_t>(p.rgba.data()));
            p.info[1]=w;p.info[2]=h;p.info[3]=w*h;
            auto& icon=raw[i];const unsigned image=start+i;
            memcpy(icon.data(),&image,4);memcpy(icon.data()+0xc,&cid,8);icon[4]=uint8_t(w);icon[6]=uint8_t(h);
            const auto* art=texture(device,nullptr,provider,image);assert(art&&art->hash==expected);
            Sprite s{icon.data(),-16.f-(float(w)-32)*.5f,-64.f-(float(h)-32)*.5f,-4,i,tint,-1};
            s.anchor={raw[0].data(),-16,-64};s.level=currentLevel;s.kind=art->kind;s.axis=art->axis;
            if(isGags&&i==targetIndex&&name.find("-negative-shift-")!=std::string::npos)s.x+=1.f;
            if(isHairSeam&&name.find("-negative-shift-")!=std::string::npos&&i+1==layers)s.x+=1.f;
            scene.push_back(s);
        }
        const Texture* targetTexture=(isGags||isWardrobe)&&targetIndex<layers?texture(device,nullptr,provider,start+targetIndex):nullptr;
        // All visible source layers are delivered in the exact received native
        // actor direction. Never add an art layer for an entirely blank side.
        const auto received=scene;
        assembleAppearances(device,nullptr,provider,scene,0,20,0);
        auto actor=scene.front();assert(actor.appearance&&actor.appearance->gpu);
        const bool model=actor.character!=nullptr;
        const auto result=characterAppearances.empty()?CharacterResult::NoChest:characterAppearances.begin()->second.result;
#ifdef PRIMERA_MANNEQUIN_LEGACY_QA
        const bool exactFallback=false; // detached 85c39d4 has no new enum
#else
        const bool exactFallback=result==CharacterResult::ExactShell
#ifndef PRIMERA_GAGS_LEGACY_QA
            || result==CharacterResult::PresetProof
#ifndef PRIMERA_WARDROBE_LEGACY_QA
            || result==CharacterResult::GarmentView
#endif
#endif
            ;
#endif
        if(exactFallback)assert(!actor.viewAppearance);
        const auto observedHash=actor.appearance->hash;
        const unsigned facing=model?actor.character->facing:255,regions=model?actor.character->regions:0,
                       roles=model?actor.character->roles:0;
        model?++models:++fallbacks;
        printf("Mannequin %u/%u %s native=%u model=%u reason=%u facing=%u\n",
               test+1,total,name.c_str(),native,unsigned(model),unsigned(result),facing);
        fflush(stdout);
        bool wardrobeOk=true;
        if(isWardrobe)wardrobeOk=writeWardrobeQa(wardrobe,name,native,result,actor,received,targetIndex,targetTexture);
        const auto eyeAtlas=isEye?readEyeQaAtlas(actor.character):EyeQaAtlas{};
        if(isEye)writeEyeQa(eyes,name,native,actor,eyeAtlas);
        if(isFace)writeFaceQa(face,name,native,actor);
        if(isHairSeam)writeHairSeamQa(hairSeam,name,native,actor);
        if(isGags){
            assert(targetTexture);
            writeGagsEvidence(gags,name,native,actor,received[targetIndex],*targetTexture);
#ifndef PRIMERA_GAGS_LEGACY_QA
            if(actor.character)checkGagsOpaqueBacking(actor,received,targetIndex,native,gagsRole(name));
#endif
        }
        if(perf&&(name=="bare-m-s"||name=="labcoat-s"||name=="security-mod-sealed-e"||
                   (isGags&&name.find("-bench-")!=std::string::npos)))
            timeMannequin(perf,name,actor);
        const bool saveSheet=!projectionOnly&&(!isWardrobe||wardrobeSave||(!wardrobeOk&&wardrobeSaved<24));
        if(isWardrobe&&saveSheet)++wardrobeSaved;
        std::vector<unsigned char> sheet(saveSheet?size_t(sheetW)*cellH*elevations*4:0);
        for(unsigned elevation=0;elevation<elevations;++elevation)
            for(unsigned side=0;side<8;++side) {
                const float angle=side*0.7853981634f;
                const float radius=isEye?eyeRadius:62.f;
                Camera cam{480,420};cam.eyeX=std::sin(angle)*radius;cam.eyeY=-48+std::cos(angle)*radius;cam.eyeZ=16;
                if(elevation==1)cam.eyeZ=39;
                if(elevation==2)cam.eyeZ=6;
                cam.playerX=cam.eyeX;cam.playerY=cam.eyeY;
                cam.view={true,std::atan2(-cam.eyeX,cam.eyeY+48),std::atan2(16.f-cam.eyeZ,radius)};
                const std::wstring label=wide+L"-"+std::to_wstring(elevation)+L"-"+std::to_wstring(side);
                auto observerScene=received;
                assembleAppearances(device,nullptr,provider,observerScene,cam.eyeX,cam.eyeY,0);
                auto observed=observerScene.front();
                assert(bool(observed.character)==model);
                if(model) {
                    assert(observed.character->facing==facing);
                    if(isGags)assert(observed.character==actor.character);
                }
                if(exactFallback)assert(!observed.viewAppearance && observed.appearance->hash==observedHash);
                bool pick=false;std::array<MannequinMask,5> m{};
                if(projectionOnly){
                    m[0].count=projectWardrobeActor(observed,cam,pick);
                } else {
                    auto pixels=captureCharacterTarget(device,observed,model?facing:0,false,label.c_str(),0,&cam,nullptr,
                                                        false,&pick,false);
                    if(isEye)writeEyeRasterQa(eyeRaster,name,elevation,side,observed,cam,eyeAtlas,pixels);
                    if(isFace)writeFaceRasterQa(device,faceRaster,name,elevation,side,observed,cam,pixels);
                    m=mannequinMasks(pixels,name.rfind("diagnostic-",0)==0||
                        name.rfind("missing-",0)==0||name.rfind("hand-only",0)==0);
                    // Fixed framing, no per-silhouette zoom or crop.
                    if(saveSheet)for(unsigned y=0;y<cellH;++y)for(unsigned x=0;x<cellW;++x){
                        const unsigned sx=130+x*220/cellW,sy=70+y*280/cellH;
                        auto* dst=sheet.data()+((size_t(elevation)*cellH+y)*sheetW+side*cellW+x)*4;
                        memcpy(dst,pixels.data()+(size_t(sy)*480+sx)*4,4);
                    }
                }
                fprintf(report,"%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t"
                               "%u\t%u\t%u\t%u\t%u\t%u\t%d\t%d\t%u\t%d\t%d\t%d\t%d\n",
                        name.c_str(),native,elevation,side,unsigned(model),unsigned(result),facing,regions,roles,required,
                        unsigned(pick),m[0].count,m[1].count,m[1].largest,m[2].count,m[2].largest,m[3].count,
                        m[3].largest,m[3].top,m[3].bottom,m[4].count,m[4].top,m[4].bottom,m[0].top,m[0].bottom);
                ++rendered;
            }
        if(saveSheet)saveMannequinSheet(outputDir+L"\\"+wide+L".bmp",sheet,sheetW,cellH*elevations);
        fflush(report);
        if(isHairSeam&&!testedHairSeamModes&&actor.character&&(actor.character->hairProfile.compactCut||actor.character->hairProfile.coffeehouse)){
            checkHairSeamModes(device,provider,received,actor);testedHairSeamModes=true;
        }
#ifndef PRIMERA_GAGS_LEGACY_QA
        if(isGags&&!testedGagsTransitions&&actor.character&&
                (actor.character->presetRoles&CharacterLayers::bit(gagsRole(name)))) {
            checkGagsModeTransitions(device,provider,received,targetIndex,native,gagsRole(name),actor,*targetTexture);
            testedGagsTransitions=true;
        }
#endif
        trimCharacters(true);
        for(auto* dict:{&appearances,&viewAppearances})
            for(auto it=dict->begin();it!=dict->end();){
                if(it->second.gpu)it->second.gpu->Release();
                it=dict->erase(it);
            }
        for(unsigned i=0;i<layers;++i) {
            auto it=textures.find(start+i);
            if(it!=textures.end()){
                if(it->second.gpu)it->second.gpu->Release();
                textures.erase(it);
            }
        }
    }
    assert(reader.pos==bytes.size());fclose(report);if(perf)fclose(perf);if(gags)fclose(gags);if(eyes)fclose(eyes);if(eyeRaster)fclose(eyeRaster);if(wardrobe)fclose(wardrobe);if(face)fclose(face);if(faceRaster)fclose(faceRaster);if(hairSeam)fclose(hairSeam);
    mannequinPixels.clear();activeCamera=oldCamera;lightWidth=oldWidth;lightHeight=oldHeight;
    enabled=oldEnabled;modelPreference().active=oldActive;modelPreference().facePlayer=oldFace;
    printf("Mannequin QA rendered %u cases (%u 3D, %u native fallback), %u actual camera samples\n",
           total,models,fallbacks,rendered);
}
