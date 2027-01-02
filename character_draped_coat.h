// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Included within CharacterClothing::detail. The exact four-side native
// material stays untouched; this cut supplies a genuine hanging lower coat,
// not a stretch of the individual legs or an opaque skirt across a slit.
inline constexpr unsigned coatSeamRow=19;
inline constexpr unsigned coatSleeveEnd=20;
inline constexpr float coatSeamZ=skirtHeight(coatSeamRow);
// The last S/N sleeve row has separated outer sleeve tips at x7/x23,
// divided from the actual waist by transparent source cells. Its middle
// coat run belongs to the hem; the detached tips remain upper sleeves.
inline uint32_t coatPanelMask(const Profile&p,unsigned side,unsigned y){
    if(y<coatSeamRow)return 0;
    return p.opaque[side][y] & (y==coatSeamRow&&side<2?0xff800u:~uint32_t(0));
}
inline Span coatPanelSpan(const Profile&p,unsigned side,unsigned y){
    Span span;const uint32_t mask=coatPanelMask(p,side,y);
    for(unsigned x=0;x<32;++x)if(mask&(uint32_t(1)<<x)){
        span.left=std::min(span.left,uint8_t(x));span.right=std::max(span.right,uint8_t(x+1));++span.count;
    }
    return span;
}
inline constexpr float coatUpperHeight(unsigned row) {
    // Join the existing native y20 waist and lower envelope without
    // shifting the independently fitted sleeve pose.
    return controlHeight(float(row))+(coatSeamZ-controlHeight(float(coatSeamRow)))*
        (float(row)-9.f)/float(coatSeamRow-9);
}
inline bool coatArea(const Face&f) {
    auto area=[&](unsigned a,unsigned b,unsigned c){
        const auto&p=f.p[a],&q=f.p[b],&r=f.p[c];
        Point u{q.x-p.x,q.y-p.y,q.z-p.z},v{r.x-p.x,r.y-p.y,r.z-p.z};
        float x=u.y*v.z-u.z*v.y,y=u.z*v.x-u.x*v.z,z=u.x*v.y-u.y*v.x;
        return x*x+y*y+z*z;
    };
    return area(0,1,2)>1e-9f&&area(0,2,3)>1e-9f;
}
inline bool coatUpperFace(Face &f) {
    const bool trunk=f.part==Part::Pelvis||f.part==Part::Torso||f.part==Part::Neck||
        f.part==Part::ThighL||f.part==Part::ThighR||f.part==Part::ShinL||f.part==Part::ShinR;
    const float limit=float(trunk?coatSeamRow:coatSleeveEnd)/32.f;
    const float minZ=trunk?coatSeamZ:skirtHeight(coatSleeveEnd);
    // A sleeve UV can finish at the right source row yet its old rig
    // geometry hang into the next lower row. Respect the proved end of
    // the actual sleeve in world space as well, otherwise that near
    // silhouette would seal an explicitly open lower side panel.
    if(f.side==Side::Top||f.side==Side::Bottom) {
        for(unsigned i=0;i<4;++i)if(f.uv[i].v>=limit||f.p[i].z<minZ)return false;
        return true;
    }
    // Existing vertical wall edges run low -> high. Clip both to the
    // last authored upper row; cap-less lower panels own the rest.
    for(unsigned edge=0;edge<2;++edge) {
        const unsigned lo=edge,hi=3-edge;
        float t=0;
        if(f.uv[hi].v>=limit || f.p[hi].z<minZ)return false;
        if(f.uv[lo].v>=limit){
            const auto dv=f.uv[lo].v-f.uv[hi].v;if(dv<=0)return false;
            t=std::max(t,(f.uv[lo].v-limit+.00001f)/dv);
        }
        if(f.p[lo].z<minZ){
            const auto dz=f.p[hi].z-f.p[lo].z;if(dz<=0)return false;
            t=std::max(t,(minZ-f.p[lo].z)/dz);
        }
        if(t>=1.f)return false;
        f.p[lo]=mix(f.p[lo],f.p[hi],t);
        f.uv[lo]=mix(f.uv[lo],f.uv[hi],t);
    }
    return coatArea(f);
}

inline bool coatUVTexel(const Face&f,unsigned side,unsigned x,unsigned y) {
    if(CharacterModel::atlasColumn(f.side)!=side)return false;
    constexpr unsigned tris[][3]={{0,1,2},{0,2,3}};
    for(const auto&tri:tris){
        std::vector<UV> poly;
        for(unsigned i:tri)poly.push_back({32.f*f.uv[i].u,32.f*f.uv[i].v});
        for(unsigned edge=0;edge<4&&!poly.empty();++edge){
            bool u=edge<2,lower=(edge&1u)==0;
            float limit=float(u?x:y)+(lower?.00001f:.99999f);
            auto dist=[&](UV q){float z=u?q.u:q.v;return lower?z-limit:limit-z;};
            std::vector<UV> next;UV prev=poly.back();float pd=dist(prev);
            for(auto q:poly){
                float qd=dist(q);
                if((pd>=0)!=(qd>=0)){float t=pd/(pd-qd);next.push_back({prev.u+(q.u-prev.u)*t,prev.v+(q.v-prev.v)*t});}
                if(qd>=0)next.push_back(q);
                prev=q;pd=qd;
            }
            poly.swap(next);
        }
        if(!poly.empty())return true;
    }
    return false;
}
struct CoatSupport {bool found=false;float depth=0;Part part=Part::Torso;};
inline CoatSupport coatSupportRay(const std::vector<Face>&shell,unsigned side,float horizontal,float z){
    CoatSupport best;
    for(const auto&f:shell){
        auto h=[&](unsigned i){return side<2?f.p[i].x:f.p[i].y;};
        auto dep=[&](unsigned i){return side<2?f.p[i].y:f.p[i].x;};
        constexpr unsigned tris[][3]={{0,1,2},{0,2,3}};
        for(const auto&v:tris){
            unsigned a=v[0],b=v[1],c=v[2];
            const float x1=h(a),x2=h(b),x3=h(c),y1=f.p[a].z,y2=f.p[b].z,y3=f.p[c].z;
            const float det=(y2-y3)*(x1-x3)+(x3-x2)*(y1-y3);
            if(std::abs(det)<1e-6f)continue;
            const float wa=((y2-y3)*(horizontal-x3)+(x3-x2)*(z-y3))/det;
            const float wb=((y3-y1)*(horizontal-x3)+(x1-x3)*(z-y3))/det,wc=1.f-wa-wb;
            if(std::min({wa,wb,wc})<-.0001f)continue;
            const float depth=wa*dep(a)+wb*dep(b)+wc*dep(c);
            if(!best.found||((side==0||side==3)?depth>best.depth:depth<best.depth))
                best={true,depth,f.part};
        }
    }
    return best;
}
inline float coatHorizontal(unsigned side,float x){
    // The source profile is anatomically narrower in depth than the
    // frontal sleeve span (same .60 depth/.82 width calibration as the
    // existing source-shaped drape). Do not extend the support search
    // for a side pixel merely because the frontal scale was too large.
    return (side==1||side==3?16.f-x:x-16.f)*(side<2?.82f:.60f);
}
inline CoatSupport boundedCoatSupport(const std::vector<Face>&shell,unsigned side,float h,float z) {
    auto q=coatSupportRay(shell,side,h,z);
    if(q.found)return q;
    // Exact source visible silhouette may project one texel beyond the
    // neutral articulated part. Use only immediately adjacent real
    // support, with a fixed one-cell bound; never build floating art.
    float dist=100.f;
    for(float dh:{-.82f,-.41f,0.f,.41f,.82f})for(float dz:{-.84f,-.42f,0.f,.42f,.84f}){
        const float d=dh*dh+dz*dz;
        if(d>.84f*.84f||d>=dist)continue;
        auto a=coatSupportRay(shell,side,h+dh,z+dz);
        if(a.found){q=a;dist=d;}
    }
    return q;
}
inline bool coatPatch(const std::vector<Face>&shell,unsigned side,unsigned x,unsigned y,Face&out) {
    const float hi=coatUpperHeight(y),lo=coatUpperHeight(y+1);
    const auto center=boundedCoatSupport(shell,side,coatHorizontal(side,x+.5f),(hi+lo)*.5f);
    if(!center.found)return false;
    Point vertices[4];
    const float xx[]={float(x+1),float(x),float(x),float(x+1)};
    const float zz[]={lo,lo,hi,hi};
    for(unsigned j=0;j<4;++j){
        const float h=coatHorizontal(side,xx[j]);
        const auto q=boundedCoatSupport(shell,side,h,zz[j]);
        if(!q.found)return false;
        const float depth=q.depth+((side==0||side==3)?.035f:-.035f);
        vertices[j]=side<2?Point{h,depth,zz[j]}:Point{depth,h,zz[j]};
    }
    constexpr Side sides[]={Side::Front,Side::Back,Side::Right,Side::Left};
    const UV uv={(x+.5f)/32.f,(y+.5f)/32.f};
    out={center.part,sides[side],{vertices[0],vertices[1],vertices[2],vertices[3]},
         {uv,uv,uv,uv},wallShade(sides[side])};
    return coatArea(out);
}
inline Radius coatSkinRadius(float z){
    auto r=skirtSkinRadius(z);
    for(auto part:{Part::ShinL,Part::ShinR}){
        const auto&s=CharacterModel::detail::shapes[unsigned(part)];
        if(z<s.rings[0].z||z>s.rings[s.n-1].z)continue;
        unsigned k=0;while(k+2<s.n&&z>s.rings[k+1].z)++k;
        const auto&a=s.rings[k],&b=s.rings[k+1];
        const float t=bound((z-a.z)/(b.z-a.z),0.f,1.f);
        r.width=std::max(r.width,std::abs(lerp(a.x,b.x,t))+lerp(a.w,b.w,t));
        float y=lerp(a.y,b.y,t),d=lerp(a.d,b.d,t);
        r.front=std::max(r.front,y+d);r.rear=std::max(r.rear,d-y);
    }
    return r;
}
inline Radius coatNativeRadius(const Profile&p,unsigned y) {
    const auto s=coatPanelSpan(p,0,y),n=coatPanelSpan(p,1,y),e=coatPanelSpan(p,2,y),w=coatPanelSpan(p,3,y);
    return {.83f*std::max({spanRadius(s,15.5f,true),spanRadius(s,15.5f,false),
                          spanRadius(n,15.5f,true),spanRadius(n,15.5f,false)}),
            .60f*std::max(spanRadius(e,15.5f,false),spanRadius(w,16.5f,true)),
            .60f*std::max(spanRadius(e,15.5f,true),spanRadius(w,16.5f,false))};
}
inline SkirtRing coatRing(const Profile&p,unsigned boundary){
    const float z=skirtHeight(boundary);
    const auto a=coatNativeRadius(p,std::max(coatSeamRow,boundary-1));
    const auto b=coatNativeRadius(p,std::min(27u,boundary));
    Radius skin{};
    for(float dz:{-.90f,0.f,.90f}){
        auto r=coatSkinRadius(std::max(skirtHeight(28),std::min(coatSeamZ,z+dz)));
        skin.width=std::max(skin.width,r.width);skin.front=std::max(skin.front,r.front);skin.rear=std::max(skin.rear,r.rear);
    }
    // Exact ordinary garment rig uses at most .29 px clearance around
    // these regions. Preserve an independent coat shell outside it.
    return {{z,std::max(skin.width*1.12f+.55f,(a.width+b.width)*.5f),
            std::max(skin.rear*1.12f+.55f,(a.rear+b.rear)*.5f),
            std::max(skin.front*1.12f+.55f,(a.front+b.front)*.5f)},.20f};
}
inline float coatNativeU(const SkirtRing&r,Point p,Side side,const Span&span) {
    const float x=bound((p.x/r.width+1.f)*.5f,0.f,1.f);
    const float y=bound((p.y+r.rear)/(r.rear+r.front),0.f,1.f);
    const float m=.5f*r.chamfer;
    const float s=bound((x-m)/(1.f-r.chamfer),0.f,1.f);
    const float t=bound((y-m)/(1.f-r.chamfer),0.f,1.f);
    const float u=side==Side::Back?1.f-s:side==Side::Right?t:side==Side::Left?1.f-t:s;
    return lerp(float(span.left),float(span.right),u);
}
template<class Emit>void coatHem(const Profile&p,Emit&&out){
    constexpr Side sides[]={Side::Back,Side::Back,Side::Left,Side::Front,
                            Side::Front,Side::Front,Side::Right,Side::Back};
    for(unsigned y=coatSeamRow;y<28;++y){
        const auto hi=coatRing(p,y),lo=coatRing(p,y+1);
        for(unsigned k=0;k<8;++k){
            const unsigned j=(k+1)%8;
            const auto side=sides[k];const unsigned d=CharacterModel::atlasColumn(side);
            const auto span=coatPanelSpan(p,d,y);if(!span.visible())continue;
            const uint32_t mask=coatPanelMask(p,d,y);
            const auto a=lo.point(k),b=lo.point(j),c=hi.point(j),e=hi.point(k);
            const float u=coatNativeU(lo,a,side,span),v=coatNativeU(lo,b,side,span);
            auto patch=[&](float f0,float f1,unsigned x){
                if(f1-f0<1e-5f)return;
                const UV uv{(x+.5f)/32.f,(y+.5f)/32.f};
                Face face{Part::Pelvis,side,{mix(a,b,f0),mix(a,b,f1),mix(e,c,f1),mix(e,c,f0)},
                          {uv,uv,uv,uv},wallShade(side)};
                out(face);
            };
            if(std::abs(v-u)<1e-5f){
                const unsigned x=unsigned(bound(u,float(span.left),float(span.right)-.0001f));
                if(mask&(uint32_t(1)<<x))patch(0,1,x);
                continue;
            }
            for(unsigned x=span.left;x<span.right;++x)if(mask&(uint32_t(1)<<x)){
                const float t0=(float(x)-u)/(v-u),t1=(float(x+1)-u)/(v-u);
                patch(bound(std::min(t0,t1),0.f,1.f),bound(std::max(t0,t1),0.f,1.f),x);
            }
        }
    }
    // No top/bottom cap: open coat fronts, side holes and hem are real.
}
template<class Emit>bool drapedCoat(const Profile&p,Emit&&out){
    if(!supportedDrapedCoat(p))return false;
    std::vector<Face> shell,upper;
    CharacterClothing::emit(Kind::Outer,coverage(Kind::Outer),[&](const Face&f){
        shell.push_back(f);
        fitFace(p,f,[&](Face q){if(coatUpperFace(q))upper.push_back(q);});
    });
    unsigned added=0;
    for(unsigned d=0;d<4;++d)for(unsigned y=9;y<coatSleeveEnd;++y)
        for(unsigned x=0;x<32;++x)if((p.opaque[d][y]&~coatPanelMask(p,d,y))&(uint32_t(1)<<x)){
            bool covered=false;
            for(const auto&f:upper)if(coatUVTexel(f,d,x,y)){covered=true;break;}
            if(covered)continue;
            Face q;
            if(++added>100||!coatPatch(shell,d,x,y,q))return false;
            upper.push_back(q);
        }
    for(const auto&f:upper)out(f);
    coatHem(p,out);
    return true;
}
