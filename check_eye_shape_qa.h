// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Test contract: four anatomically valid 11x7 patch rectangles and the
// existing exact one-texel iris source coordinates. No rear or opposite
// profile material, and no arbitrary part of the face may become an eye.
constexpr unsigned qaEyeW=11,qaEyeH=7,qaEyeY=12;
static int eyeQaPatchIndex(unsigned side,unsigned x,unsigned y) {
    if(y<qaEyeY||y>=qaEyeY+qaEyeH)return -1;
    if(x>=1&&x<1+qaEyeW){if(side==0)return 0;if(side==2)return 2;}
    if(x>=17&&x<17+qaEyeW){if(side==0)return 1;if(side==3)return 3;}
    return -1;
}
static unsigned eyeQaAnatomical(unsigned patch){return patch==0||patch==2?0:1;}
using EyeQaPatch=std::array<unsigned char,qaEyeW*qaEyeH*4>;
struct EyeQaAtlas {
    std::array<EyeQaPatch,4> patches{};
    std::array<uint32_t,4> raw{};
    unsigned other=0;
};
static EyeQaAtlas readEyeQaAtlas(const CharacterAppearance* actor) {
    EyeQaAtlas out{};if(!actor)return out;
    for(unsigned side=0;side<4;++side){
        std::array<unsigned char,4096> cell{};
        gagsNativeRow(*actor,int(CharacterLayers::eyeRow),side,cell);
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
            const auto* src=cell.data()+4*(y*32+x);uint32_t rgba=0;memcpy(&rgba,src,4);
            if(y==6&&side==0&&x==14)out.raw[0]=rgba;
            else if(y==6&&side==0&&x==16)out.raw[1]=rgba;
            else if(y==6&&side==2&&x==18)out.raw[2]=rgba;
            else if(y==6&&side==3&&x==13)out.raw[3]=rgba;
            else if(int patch=eyeQaPatchIndex(side,x,y);patch>=0){
                const unsigned start=eyeQaAnatomical(unsigned(patch))?17u:1u;
                const unsigned index=(y-qaEyeY)*qaEyeW+x-start;
                memcpy(out.patches[patch].data()+4*index,src,4);
            }else if((rgba>>24)&&!(side==0&&x>=11&&x<=21&&y>=22&&y<=26))++out.other;
        }
    }
    return out;
}
// Independently authored QA glyph labels, not a query of production UV data.
static constexpr const char* qaEyeGlyph[qaEyeH]={"...OOOOO...","..OWIIIWO..",".OWWIPIWWO.","OWWIIPIIWWO",".OWWIPIWWO.","..OWIIIWO..","...OOOOO..."};
struct EyeQaBounds {
    float l=1e10f,t=1e10f,r=-1e10f,b=-1e10f;
    unsigned count=0;
    void add(float x,float y){l=std::min(l,x);r=std::max(r,x);t=std::min(t,y);b=std::max(b,y);++count;}
    float w()const{return count?r-l+1.f:0.f;} float h()const{return count?b-t+1.f:0.f;}
};
static unsigned eyeQaCategory(const EyeQaPatch& patch,unsigned x,unsigned y){
    const auto* pixel=patch.data()+4*(y*qaEyeW+x);if(pixel[3]<=8)return 0;
    bool detailed=false;
    for(unsigned rr=0;rr<qaEyeH;++rr)if(rr!=3)
        for(unsigned c=0;c<qaEyeW;++c)detailed|=patch[(rr*qaEyeW+c)*4+3]>8;
    if(!detailed)return 2; // flat closed/lid tint, no invented sclera/pupil.
    switch(qaEyeGlyph[y][x]){case 'W':return 1;case 'I':return 2;case 'P':return 3;case 'O':return 4;default:return 0;}
}
static float eyeQaCross(float ax,float ay,float bx,float by){return ax*by-ay*bx;}
// Aim an actual test camera's center ray at a raster-confirmed eye pixel.
// Test production alpha-aware picking of the eye glyph alone and the whole
// actor; both must map to an opaque source pixel on the same native head.
static bool eyeQaFocusPick(const Sprite& actor,const Camera& source,int x,int y) {
    Camera focused=source;
    const float vx=(x+.5f-source.width*.5f)/source.focal(),vy=(source.height*.5f-.5f-y)/source.focal();
    const float sp=std::sin(source.view.pitch),cp=std::cos(source.view.pitch),
                sy=std::sin(source.view.yaw),cy=std::cos(source.view.yaw);
    const float forward=cp-vy*sp,dz=sp+vy*cp;
    const float dx=vx*cy+forward*sy,dy=vx*sy-forward*cy;
    focused.view.yaw=std::atan2(dx,-dy);focused.view.pitch=std::atan2(dz,std::sqrt(dx*dx+dy*dy));
    Sprite rendered=actor;rendered.color=~0u;rendered.level=currentLevel;
    const auto* old=activeCamera;activeCamera=&focused;
    Batch full{&actor.character->texture,{}};drawCharacter(full,rendered,focused,false);
    Batch eye{&actor.character->texture,{}};
    for(size_t i=0;i+2<full.vertices.size();i+=3){
        const auto& a=full.vertices[i];const auto& b=full.vertices[i+1];const auto& c=full.vertices[i+2];
        const unsigned tx=unsigned(std::max(0.f,(a.u+b.u+c.u)/3*CharacterLayers::width));
        const unsigned ty=unsigned(std::max(0.f,(a.v+b.v+c.v)/3*CharacterLayers::height));
        if(ty/32==CharacterLayers::eyeRow&&eyeQaPatchIndex(tx/32,tx%32,ty%32)>=0)
            eye.vertices.insert(eye.vertices.end(),full.vertices.begin()+i,full.vertices.begin()+i+3);
    }
    auto valid=[&](const Batch& batch){
        AimHit hit{};float depth=1e30f;pickTriangles(batch,0,rendered,focused,hit,depth);
        if(hit.cid!=field<uint64_t>(actor.data,0xc)||!actor.appearance)return false;
        const int nx=int(std::floor(hit.x-actor.anchor.x)),ny=int(std::floor(hit.y-actor.anchor.y));
        const int px=int(std::floor(hit.x-actor.x)),py=int(std::floor(hit.y-actor.y));
        if(nx<9||nx>22||ny<3||ny>10||px<0||py<0||px>=int(actor.appearance->w)||py>=int(actor.appearance->h))return false;
        return actor.appearance->alpha[size_t(py)*actor.appearance->w+px]>8;
    };
    const bool ok=valid(eye)&&valid(full);activeCamera=old;return ok;
}
// Measure actual D3D9 framebuffer pixels against projected real eye mesh UVs.
// Matching RGBA/shaded material is required; a merely submitted triangle is
// not evidence that a pupil is visible. Small sample-center alternatives
// account for D3D9's half-pixel raster convention and nearest-edge rounding.
static void writeEyeRasterQa(FILE* report,const std::string& name,unsigned elevation,unsigned observer,
        const Sprite& actor,const Camera& cam,const EyeQaAtlas& atlas,const std::vector<unsigned char>& pixels){
    if(!report)return;
    constexpr int w=480,h=420;assert(pixels.size()==w*h*4);
    EyeQaBounds head,projected[2],observed[2][5];
    std::vector<unsigned char> actual[2];
    if(actor.character){
        actual[0].assign(w*h,0);actual[1].assign(w*h,0);
        const auto* old=activeCamera;activeCamera=&cam;
        Sprite rendered=actor;rendered.color=~0u;rendered.level=currentLevel;
        Batch batch{&actor.character->texture,{}};drawCharacter(batch,rendered,cam,false);activeCamera=old;
        constexpr auto aw=CharacterLayers::width,ah=CharacterLayers::height;
        for(size_t i=0;i+2<batch.vertices.size();i+=3){
            const Vertex& a=batch.vertices[i],&b=batch.vertices[i+1],&c=batch.vertices[i+2];
            const float avgU=(a.u+b.u+c.u)/3,avgV=(a.v+b.v+c.v)/3;
            const unsigned ry=unsigned(std::max(0.f,avgV*ah)),col=unsigned(std::max(0.f,avgU*aw))/32;
            if(ry/32==CharacterLayers::bodyRow(CharacterLayers::Region::Head)){
                for(size_t j=i;j<i+3;++j)head.add(batch.vertices[j].x,batch.vertices[j].y);
                continue;
            }
            if(ry/32!=CharacterLayers::eyeRow||col>=4)continue;
            const unsigned xx=unsigned(std::max(0.f,avgU*aw))%32,yy=ry%32;
            int patch=eyeQaPatchIndex(col,xx,yy);if(patch<0)continue;
            const unsigned anatomical=eyeQaAnatomical(unsigned(patch));
            for(size_t j=i;j<i+3;++j)projected[anatomical].add(batch.vertices[j].x,batch.vertices[j].y);
            const float denominator=eyeQaCross(b.x-a.x,b.y-a.y,c.x-a.x,c.y-a.y);
            if(std::abs(denominator)<.00001f)continue;
            const int minx=std::max(0,int(std::floor(std::min({a.x,b.x,c.x})))-1),maxx=std::min(w-1,int(std::ceil(std::max({a.x,b.x,c.x})))+1);
            const int miny=std::max(0,int(std::floor(std::min({a.y,b.y,c.y})))-1),maxy=std::min(h-1,int(std::ceil(std::max({a.y,b.y,c.y})))+1);
            for(int y=miny;y<=maxy;++y)for(int x=minx;x<=maxx;++x){
                const auto* px=pixels.data()+4*(y*w+x);unsigned matched=0;
                for(float shift:{0.f,.5f,-.5f}){
                    float sx=x+shift-a.x,sy=y+shift-a.y;
                    const float z1=eyeQaCross(sx,sy,c.x-a.x,c.y-a.y)/denominator;
                    const float z2=eyeQaCross(b.x-a.x,b.y-a.y,sx,sy)/denominator;
                    const float z0=1-z1-z2;
                    if(z0<-.025f||z1<-.025f||z2<-.025f)continue;
                    const float rhw=z0*a.rhw+z1*b.rhw+z2*c.rhw;if(rhw<=0)continue;
                    const float u=(z0*a.u*a.rhw+z1*b.u*b.rhw+z2*c.u*c.rhw)/rhw*aw;
                    const float v=(z0*a.v*a.rhw+z1*b.v*b.rhw+z2*c.v*c.rhw)/rhw*ah;
                    const int tx=int(std::floor(u)),ty=int(std::floor(v));if(tx<0||ty<0||ty/32!=CharacterLayers::eyeRow||tx/32!=int(col))continue;
                    const int gx=tx%32-(anatomical?17:1),gy=ty%32-int(qaEyeY);
                    if(gx<0||gy<0||gx>=int(qaEyeW)||gy>=int(qaEyeH))continue;
                    const auto& art=atlas.patches[unsigned(patch)];const unsigned category=eyeQaCategory(art,unsigned(gx),unsigned(gy));
                    if(!category)continue;
                    const auto* rgba=art.data()+4*(gy*qaEyeW+gx);
                    const unsigned shadeR=(a.color>>16)&255,shadeG=(a.color>>8)&255,shadeB=a.color&255;
                    const int wantR=(rgba[0]*shadeR+127)/255,wantG=(rgba[1]*shadeG+127)/255,wantB=(rgba[2]*shadeB+127)/255;
                    if(std::abs(wantR-int(px[2]))<=3&&std::abs(wantG-int(px[1]))<=3&&std::abs(wantB-int(px[0]))<=3){matched=category;break;}
                }
                if(matched&&!actual[anatomical][y*w+x])actual[anatomical][y*w+x]=uint8_t(matched);
            }
        }
        for(unsigned eye=0;eye<2;++eye)if(projected[eye].count){
            const int minx=std::max(0,int(std::floor(projected[eye].l))-1),maxx=std::min(w-1,int(std::ceil(projected[eye].r))+1);
            const int miny=std::max(0,int(std::floor(projected[eye].t))-1),maxy=std::min(h-1,int(std::ceil(projected[eye].b))+1);
            for(int y=miny;y<=maxy;++y)for(int x=minx;x<=maxx;++x){
                const auto cat=actual[eye][y*w+x];if(cat){observed[eye][0].add(float(x),float(y));observed[eye][cat].add(float(x),float(y));}
            }
        }
    }
    fprintf(report,"%s\t%u\t%u\t%.2f\t%.2f",name.c_str(),elevation,observer,head.w(),head.h());
    for(unsigned eye=0;eye<2;++eye){
        const auto& all=observed[eye][0];const auto& sclera=observed[eye][1];const auto& iris=observed[eye][2];
        const auto& pupil=observed[eye][3];const auto& outline=observed[eye][4];
        bool nested=false;
        if(pupil.count&&iris.count&&sclera.count){
            const float cx=(pupil.l+pupil.r)*.5f,cy=(pupil.t+pupil.b)*.5f;
            nested=cx>=iris.l-1&&cx<=iris.r+1&&cy>=iris.t-1&&cy<=iris.b+1&&
                   cx>=sclera.l-1&&cx<=sclera.r+1&&cy>=sclera.t-1&&cy<=sclera.b+1;
        }
        const bool attached=projected[eye].count&&head.count&&projected[eye].l>=head.l-3&&projected[eye].r<=head.r+3&&
                projected[eye].t>=head.t-3&&projected[eye].b<=head.b+3;
        unsigned focusPick=0;
        constexpr unsigned frontOctants[]={0,4,2,6,1,7,3,5};
        if(actor.character&&elevation==0&&observer==frontOctants[actor.character->facing&7]&&all.count){
            focusPick=2;
            // Try center-near raster-confirmed pupil/iris first, then any
            // visible eye material, never a guessed head coordinate.
            const float cx=(all.l+all.r)*.5f,cy=(all.t+all.b)*.5f;
            std::vector<std::pair<float,std::pair<int,int>>> candidates;
            for(int yy=int(all.t);yy<=int(all.b);++yy)for(int xx=int(all.l);xx<=int(all.r);++xx){
                const unsigned material=actual[eye][yy*w+xx];if(!material)continue;
                const float d=(xx-cx)*(xx-cx)+(yy-cy)*(yy-cy)+(material==3||material==2?0.f:20.f);
                candidates.push_back({d,{xx,yy}});
            }
            std::sort(candidates.begin(),candidates.end());
            for(size_t i=0;i<std::min(size_t(12),candidates.size());++i){
                const auto xy=candidates[i].second;if(eyeQaFocusPick(actor,cam,xy.first,xy.second)){focusPick=1;break;}
            }
        }
        fprintf(report,"\t%u\t%u\t%u\t%u\t%u\t%.2f\t%.2f\t%.2f\t%.2f\t%u\t%u\t%u",
            all.count,sclera.count,iris.count,pupil.count,outline.count,all.w(),all.h(),
            projected[eye].w(),projected[eye].h(),unsigned(nested),unsigned(attached),focusPick);
    }
    fputc('\n',report);fflush(report);
}
