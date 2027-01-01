// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>

// Same exact plan artwork is used by real stairs and non-Z-changing fake
// stairs. This small relief is deliberately cosmetic: leave all flight,
// collision, support/camera/level decisions in the existing renderer.
namespace DecorativeStairs {
struct Point { float x,y,z; };
struct UV { float u,v; };
struct Face { Point p[4]; UV uv[4]; float shade; };
constexpr float baseZ = .08f, first = .32f, rise = .50f, maximum = first+3*rise;

inline bool eligible(unsigned facing,unsigned w,unsigned h,const uint8_t *alpha,size_t count) {
    if(facing<1||facing>4||w!=32||h!=32||count!=1024||!alpha)return false;
    // All actual pinned solid plan stairs have 1024 visible pixels.
    // Transparent construction frames and custom incomplete layers keep the
    // established native plan sprite, never become a solid invented tread.
    for(size_t i=0;i<count;++i)if(alpha[i]<=8)return false;
    return true;
}

// Facing is the same already-reversed StructureModel stair direction, local
// -Y is uphill. Output positions are **world tile-relative** around its centre;
// UVs are the original incoming native plan texture, not a rotated copy.
// With 4 treads we match the actual native stairs bands without changing any
// 48px flight mesh. All z are <=1.82px, never a fake platform or new deck.
template<class Emit> inline bool emit(unsigned facing,Emit&& callback) {
    if(facing<1||facing>4)return false;
    constexpr float forward[5][2]={{0,1},{0,1},{0,-1},{1,0},{-1,0}};
    const float fx=forward[facing][0],fy=forward[facing][1];
    auto position=[&](float x,float y,float z){return Point{fy*x+fx*y,-fx*x+fy*y,z};};
    auto uv=[&](float x,float y){const auto p=position(x,y,0);return UV{(p.x+16)/32,(p.y+16)/32};};
    auto quad=[&](const Point (&local)[4],const UV (&texture)[4],float shade) {
        Face f{};f.shade=shade;
        for(unsigned i=0;i<4;++i){f.p[i]=position(local[i].x,local[i].y,local[i].z);f.uv[i]=texture[i];}
        callback(f);
    };
    for(unsigned i=0;i<4;++i){
        const float high=first+rise*float(i), low=i?high-rise:baseZ;
        const float y1=16-8*float(i),y0=y1-8;
        const Point top[4]={{-16,y0,high},{16,y0,high},{16,y1,high},{-16,y1,high}};
        const UV topUV[4]={uv(-16,y0),uv(16,y0),uv(16,y1),uv(-16,y1)};
        quad(top,topUV,1.f);
        // Actual source riser colour is sampled one half texel inside the
        // upper band's edge, preserving current native material/tint.
        const Point riser[4]={{-16,y1,high},{16,y1,high},{16,y1,low},{-16,y1,low}};
        const UV riserUV[4]={uv(-16,y1-.5f),uv(16,y1-.5f),uv(16,y1-.5f),uv(-16,y1-.5f)};
        quad(riser,riserUV,.76f);
        // Thin edge walls are inset 1/64px so adjacent stair tiles cannot
        // produce coincident vertical faces/z-fighting. Top UVs touch exactly.
        constexpr float edge=16.f-1.f/64;
        const Point left[4]={{-edge,y0,high},{-edge,y1,high},{-edge,y1,baseZ},{-edge,y0,baseZ}};
        const UV leftUV[4]={uv(-15.5f,y0),uv(-15.5f,y1),uv(-15.5f,y1),uv(-15.5f,y0)};
        quad(left,leftUV,.82f);
        const Point right[4]={{edge,y1,high},{edge,y0,high},{edge,y0,baseZ},{edge,y1,baseZ}};
        const UV rightUV[4]={uv(15.5f,y1),uv(15.5f,y0),uv(15.5f,y0),uv(15.5f,y1)};
        quad(right,rightUV,.82f);
    }
    constexpr float end=-16.f+1.f/64;
    const Point back[4]={{16,end,maximum},{-16,end,maximum},{-16,end,baseZ},{16,end,baseZ}};
    const UV backUV[4]={uv(16,-15.5f),uv(-16,-15.5f),uv(-16,-15.5f),uv(16,-15.5f)};
    quad(back,backUV,.72f);
    return true;
}
} // namespace DecorativeStairs
