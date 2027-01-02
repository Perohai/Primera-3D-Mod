// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Included within CharacterClothing::detail after the existing source
// shoe-ring helpers. A linked cut has two individual shoe volumes and
// only the observed low bridge. The exact atlas is never modified.
inline Profile linkedFootSupport(const Profile&p) {
    Profile support;
    support.opaque=p.opaque;
    for(unsigned d=0;d<4;++d) support.opaque[d][31]&=~(uint32_t(1)<<linkedBridgeX[d]);
    return support;
}
inline Profile linkedFitReference(const Profile&feet) {
    auto support=feet;
    // S/N row 28 is intentionally blank. The first actual ankle span
    // (y29) locates the fitting reference ONLY; no wall or material is
    // emitted for those missing native front/back texels.
    support.opaque[0][28]=support.opaque[0][29];
    support.opaque[1][28]=support.opaque[1][29];
    return support;
}

inline UV linkedBridgeUV(unsigned side) {
    return {(linkedBridgeX[side]+.5f)/32.f,31.5f/32.f};
}

struct LinkedBridgeRing {
    float z,x0,x1,y0,y1;
    Point point(unsigned i) const {
        return {i==0||i==3?x0:x1,i<2?y0:y1,z};
    }
};
inline LinkedBridgeRing linkedBridgeRing(const Profile&support,unsigned row) {
    const auto right=oversizedShoeRing(support,row,false);
    const auto left=oversizedShoeRing(support,row,true);
    // The four extra opaque native pixels establish the bridge at the
    // sole between the feet, extending one source cell rearward in E/W.
    // Stay between the already fitted inner walls, with a tiny contact
    // overlap. Never extend the left/right shoe over the gap.
    const float touch=.025f;
    const float heel=std::min(right.y0,left.y0);
    const float contact=std::max(right.y0+.09f*(right.y1-right.y0),
                                 left.y0+.09f*(left.y1-left.y0))+.06f;
    return {shoeHeight(row),right.x1-touch,left.x0+touch,heel-.68f,contact};
}

template<class Emit>bool linkedFootwear(const Profile&p,Emit&&out) {
    if(!supportedLinkedFootwear(p))return false;
    const auto feet=linkedFootSupport(p);
    const auto support=linkedFitReference(feet);
    constexpr Side walls[]={Side::Back,Side::Back,Side::Left,Side::Front,
                           Side::Front,Side::Front,Side::Right,Side::Back};
    constexpr float shades[]={.80f,.80f,.91f,.98f,.98f,.98f,.86f,.80f};

    for(bool left:{false,true}) {
        const Part part=left?Part::FootL:Part::FootR;
        for(unsigned y=28;y<32;++y) {
            const auto hi=oversizedShoeRing(support,y,left),lo=oversizedShoeRing(support,y+1,left);
            if(hi.x0>=hi.x1||hi.y0>=hi.y1||lo.x0>=lo.x1||lo.y0>=lo.y1)return false;
            for(unsigned k=0;k<8;++k) {
                const unsigned j=(k+1)%8;
                const auto side=walls[k];
                const unsigned d=CharacterModel::atlasColumn(side);
                auto span=shoeComponent(feet,d,y,left);
                if(!span.visible())continue; // preserve actual source openings
                const bool outer=left?side==Side::Left:side==Side::Right;
                Face f{part,side,{lo.point(k),lo.point(j),hi.point(j),hi.point(k)}, {},shades[k]};
                if(y==28) {
                    // Only one authored side-ankle texel exists. Do not
                    // stretch it over the foot side or invent an inner cuff.
                    if(!outer || d<2 || span.count!=1)continue;
                    auto clip=[](Point a,Point b,bool end) {
                        const float target=.2f+((b.y>a.y)==end?.34f:-.34f);
                        const float t=bound((target-a.y)/(b.y-a.y),0.f,1.f);
                        return Point{lerp(a.x,b.x,t),lerp(a.y,b.y,t),lerp(a.z,b.z,t)};
                    };
                    f.p[0]=clip(lo.point(k),lo.point(j),false);
                    f.p[1]=clip(lo.point(k),lo.point(j),true);
                    f.p[2]=clip(hi.point(k),hi.point(j),true);
                    f.p[3]=clip(hi.point(k),hi.point(j),false);
                }
                if(y==30 && d>=2 && !outer) {
                    // The two lateral link pixels are on the visible
                    // outer shoe. Inner walls use actual adjoining boot
                    // material, never duplicate those ornaments onto the
                    // unobserved inward side of the other foot.
                    if(d==2)span.left=15;else span.right=17;
                }
                for(unsigned i=0;i<4;++i)f.uv[i]=oversizedShoeUV(i<2?lo:hi,f.p[i],side,span,y);
                out(f);
            }
        }
        // Keep independent feet and their original source sole stripes.
        const auto sole=oversizedShoeRing(support,32,left);
        const auto span=shoeComponent(feet,0,31,left);
        auto cap=[&](unsigned a,unsigned b,unsigned c,unsigned d) {
            Face f{part,Side::Bottom,{sole.point(d),sole.point(c),sole.point(b),sole.point(a)},{},.70f};
            for(unsigned j=0;j<4;++j)f.uv[j]=oversizedShoeUV(sole,f.p[j],Side::Front,span,31);
            out(f);
        };
        cap(0,1,2,3);cap(0,3,4,7);cap(4,5,6,7);
    }

    const auto low=linkedBridgeRing(support,32),high=linkedBridgeRing(support,31);
    if(low.x0>=low.x1||high.x0>=high.x1||low.y0>=low.y1||high.y0>=high.y1)return false;
    constexpr Side sides[]={Side::Back,Side::Left,Side::Front,Side::Right};
    constexpr float shadesBridge[]={.80f,.91f,.98f,.86f};
    // The six bridge faces are appended last. emission requires BOTH
    // confirmed feet; no central connector floats beside an amputated one.
    for(unsigned k=0;k<4;++k) {
        const unsigned j=(k+1)%4;
        const auto uv=linkedBridgeUV(CharacterModel::atlasColumn(sides[k]));
        out(Face{Part::FootL,sides[k],{low.point(k),low.point(j),high.point(j),high.point(k)},
                 {uv,uv,uv,uv},shadesBridge[k]});
    }
    // The real four bridge texels have identical RGBA (verified in profile).
    // Minimal neutral caps reuse that shared visible pigment; no unseen
    // chain pattern or extra texture from the preceding palette is used.
    const auto uv=linkedBridgeUV(0);
    out(Face{Part::FootL,Side::Top,{high.point(0),high.point(1),high.point(2),high.point(3)},
             {uv,uv,uv,uv},1.f});
    out(Face{Part::FootL,Side::Bottom,{low.point(3),low.point(2),low.point(1),low.point(0)},
             {uv,uv,uv,uv},.70f});
    return true;
}
