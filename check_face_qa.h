// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Face-specific proof for actual offscreen D3D output. Count the new feature
// geometry by removing only nose/mouth from the same cached actual actor and
// comparing production draw output, not by assuming a pixel of a skin hue is
// an independently visible nose. Actual framebuffer A/B is measured at the
// frontal observer, and the changed mouth pixels are tested for native pick.
static bool faceQaCase(const std::string& name){return name.rfind("eyeqa-face-",0)==0;}
static bool faceQaMouthTexel(unsigned side,unsigned x,unsigned y){return side==0&&x>=11&&x<=21&&y>=22&&y<=26;}
static void faceQaHex(FILE* out,const unsigned char* data,size_t size){
    static constexpr char hex[]="0123456789abcdef";for(size_t i=0;i<size;++i){fputc(hex[data[i]>>4],out);fputc(hex[data[i]&15],out);}
}
static void writeFaceQa(FILE* report,const std::string& name,unsigned native,const Sprite& actor){
    std::array<unsigned char,4096> cell{},head{};std::array<unsigned char,11*5*4> mouth{};
    unsigned nose=0,lips=0;
    if(actor.character){
        nose=actor.character->noseSides;lips=actor.character->mouthSides;
        gagsNativeRow(*actor.character,int(CharacterLayers::eyeRow),0,cell);
        gagsNativeRow(*actor.character,int(CharacterLayers::bodyRow(CharacterLayers::Region::Head)),native,head);
        for(unsigned y=0;y<5;++y)memcpy(mouth.data()+y*11*4,cell.data()+((22+y)*32+11)*4,11*4);
    }
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t",name.c_str(),native,unsigned(actor.character!=nullptr),nose,lips);
    faceQaHex(report,mouth.data(),mouth.size());fputc('\t',report);faceQaHex(report,head.data(),head.size());fputc('\n',report);fflush(report);
}
static bool faceQaVertexEqual(const Vertex&a,const Vertex&b){
    return a.x==b.x&&a.y==b.y&&a.z==b.z&&a.rhw==b.rhw&&a.color==b.color&&a.u==b.u&&a.v==b.v&&a.lu==b.lu&&a.lv==b.lv&&a.cx==b.cx&&a.cy==b.cy&&a.cz==b.cz;
}
static std::vector<Vertex> faceQaDifference(const Batch& full,const Batch& without){
    assert(full.vertices.size()>=without.vertices.size());const size_t extra=full.vertices.size()-without.vertices.size();
    if(!extra)return {};
    size_t first=0;while(first<without.vertices.size()&&faceQaVertexEqual(full.vertices[first],without.vertices[first]))++first;
    for(size_t i=first;i<without.vertices.size();++i)assert(faceQaVertexEqual(full.vertices[i+extra],without.vertices[i]));
    assert(extra%3==0);return {full.vertices.begin()+first,full.vertices.begin()+first+extra};
}
static bool faceQaFocusPick(const Sprite& actor,const Camera& source,int x,int y){
    Camera focused=source;
    const float vx=(x+.5f-source.width*.5f)/source.focal(),vy=(source.height*.5f-.5f-y)/source.focal();
    const float sp=std::sin(source.view.pitch),cp=std::cos(source.view.pitch),sy=std::sin(source.view.yaw),cy=std::cos(source.view.yaw);
    const float forward=cp-vy*sp,dz=sp+vy*cp,dx=vx*cy+forward*sy,dy=vx*sy-forward*cy;
    focused.view.yaw=std::atan2(dx,-dy);focused.view.pitch=std::atan2(dz,std::hypot(dx,dy));
    const auto* old=activeCamera;activeCamera=&focused;Batch full{&actor.character->texture,{}};drawCharacter(full,actor,focused,false);
    Batch mouth{&actor.character->texture,{}};
    for(size_t i=0;i+2<full.vertices.size();i+=3){const auto&a=full.vertices[i],&b=full.vertices[i+1],&c=full.vertices[i+2];
        const unsigned tx=unsigned(std::max(0.f,(a.u+b.u+c.u)/3*CharacterLayers::width)),ty=unsigned(std::max(0.f,(a.v+b.v+c.v)/3*CharacterLayers::height));
        if(ty/32==CharacterLayers::eyeRow&&faceQaMouthTexel(tx/32,tx%32,ty%32))mouth.vertices.insert(mouth.vertices.end(),full.vertices.begin()+i,full.vertices.begin()+i+3);
    }
    auto valid=[&](const Batch& b){AimHit hit{};float depth=1e30f;pickTriangles(b,0,actor,focused,hit,depth);
        if(hit.cid!=field<uint64_t>(actor.data,0xc)||!actor.appearance)return false;
        const int nx=int(std::floor(hit.x-actor.anchor.x)),ny=int(std::floor(hit.y-actor.anchor.y));
        const int px=int(std::floor(hit.x-actor.x)),py=int(std::floor(hit.y-actor.y));
        return nx>=9&&nx<=22&&ny>=4&&ny<=11&&px>=0&&py>=0&&px<int(actor.appearance->w)&&py<int(actor.appearance->h)&&actor.appearance->alpha[size_t(py)*actor.appearance->w+px]>8;};
    const bool ok=valid(mouth)&&valid(full);activeCamera=old;return ok;
}
static unsigned faceQaDiffPixels(const std::vector<unsigned char>& a,const std::vector<unsigned char>& b,const EyeQaBounds& bounds,std::vector<std::pair<int,int>>& changed){
    if(!bounds.count)return 0;assert(a.size()==b.size()&&a.size()==480*420*4);unsigned count=0;
    const int l=std::max(0,int(std::floor(bounds.l))-1),r=std::min(479,int(std::ceil(bounds.r))+1),t=std::max(0,int(std::floor(bounds.t))-1),bottom=std::min(419,int(std::ceil(bounds.b))+1);
    for(int y=t;y<=bottom;++y)for(int x=l;x<=r;++x){size_t i=(size_t(y)*480+x)*4;
        if(std::max({std::abs(int(a[i])-int(b[i])),std::abs(int(a[i+1])-int(b[i+1])),std::abs(int(a[i+2])-int(b[i+2]))})>2){++count;changed.push_back({x,y});}}
    return count;
}
static void writeFaceRasterQa(IDirect3DDevice9* device,FILE* report,const std::string& name,unsigned elevation,unsigned observer,const Sprite& actor,const Camera& cam,const std::vector<unsigned char>& pixels){
    EyeQaBounds nose,mouth;unsigned noseTriangles=0,mouthTriangles=0,nosePixels=0,mouthPixels=0,mouthPick=0,measured=0;
    if(actor.character){
        const auto* previous=activeCamera;activeCamera=&cam;
        Batch full{&actor.character->texture,{}};drawCharacter(full,actor,cam,false);
        CharacterAppearance modified=*actor.character;Sprite filtered=actor;filtered.character=&modified;
        modified.noseSides=0;Batch noNose{&modified.texture,{}};drawCharacter(noNose,filtered,cam,false);
        modified.noseSides=actor.character->noseSides;modified.mouthSides=0;Batch noMouth{&modified.texture,{}};drawCharacter(noMouth,filtered,cam,false);
        const auto nv=faceQaDifference(full,noNose),mv=faceQaDifference(full,noMouth);
        for(const auto& v:nv)nose.add(v.x,v.y);for(const auto& v:mv)mouth.add(v.x,v.y);
        noseTriangles=unsigned(nv.size()/3);mouthTriangles=unsigned(mv.size()/3);
        constexpr unsigned frontOctants[]={0,4,2,6,1,7,3,5};
        if(elevation==0&&observer==frontOctants[actor.character->facing&7]){
            measured=1;std::vector<std::pair<int,int>> changed;
            if(noseTriangles){modified.noseSides=0;modified.mouthSides=actor.character->mouthSides;
                auto image=captureCharacterTarget(device,filtered,modified.facing,false,L"face-qa-no-nose",-1.19f,&cam,nullptr,false,nullptr,false);
                nosePixels=faceQaDiffPixels(pixels,image,nose,changed);changed.clear();}
            if(mouthTriangles){modified.noseSides=actor.character->noseSides;modified.mouthSides=0;
                auto image=captureCharacterTarget(device,filtered,modified.facing,false,L"face-qa-no-mouth",-1.19f,&cam,nullptr,false,nullptr,false);
                mouthPixels=faceQaDiffPixels(pixels,image,mouth,changed);
                if(mouthPixels){mouthPick=2;for(auto xy:changed)if(faceQaFocusPick(actor,cam,xy.first,xy.second)){mouthPick=1;break;}}}
        }
        activeCamera=previous;
    }
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t%.2f\t%.2f\t%.2f\t%.2f\t%u\t%u\t%u\t%u\n",name.c_str(),elevation,observer,noseTriangles,mouthTriangles,nose.w(),nose.h(),mouth.w(),mouth.h(),measured,nosePixels,mouthPixels,mouthPick);fflush(report);
}
