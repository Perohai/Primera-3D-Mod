// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>

// A neutral low-poly SS13 body. All actors share this immutable topology: an
// outfit changes the sampled native artwork, not the skeleton. Local +Y points
// south (the character's front), +X towards its anatomical left, +Z upwards.
// Units are BYOND pixels: one tile is 32, the standing figure is 30 pixels tall.
namespace CharacterModel {
enum class Part : unsigned {
    Pelvis, Torso, Neck, Head, UpperArmL, UpperArmR, ForearmL, ForearmR,
    HandL, HandR, ThighL, ThighR, ShinL, ShinR, FootL, FootR, Count
};
enum class Side : unsigned { Front, Back, Right, Left, Top, Bottom };
using Mask = std::uint32_t;
constexpr unsigned partCount = static_cast<unsigned>(Part::Count);
constexpr Mask bit(Part p) {
    return static_cast<unsigned>(p) < partCount ? Mask(1) << static_cast<unsigned>(p) : 0;
}
constexpr Mask allParts = (Mask(1) << partCount) - 1;
constexpr Mask lowerBody = bit(Part::Pelvis) | bit(Part::ThighL) | bit(Part::ThighR) |
                           bit(Part::ShinL) | bit(Part::ShinR) | bit(Part::FootL) | bit(Part::FootR);

struct Point { float x, y, z; };
struct UV { float u, v; };
struct Face {
    Part part;
    Side side;
    Point p[4];
    UV uv[4]; // local [0,1] coordinates within ONE directional 32x32 frame
    float shade;
};

// DMI order S/N/E/W: a human viewed from their anatomical right shows the
// east-facing sprite (in Primera, human_r_arm is visible in E, blank in W).
constexpr unsigned atlasColumn(Side side) {
    return side == Side::Back ? 1u : side == Side::Right ? 2u : side == Side::Left ? 3u : 0u;
}

namespace detail {
constexpr float clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
struct Ring { float z, x, y, w, d; }; // centre plus half width/depth
struct Shape {
    Ring rings[4];
    unsigned n;
    float chamfer;
};
constexpr Shape form(Ring a, Ring b, float chamfer = 0) { return {{a,b,{},{}}, 2, chamfer}; }
constexpr Shape form(Ring a, Ring b, Ring c, float chamfer = 0) { return {{a,b,c,{}}, 3, chamfer}; }
constexpr Shape form(Ring a, Ring b, Ring c, Ring d, float chamfer = 0) { return {{a,b,c,d}, 4, chamfer}; }
constexpr Shape mirror(Shape s) {
    for (unsigned i = 0; i < s.n; ++i) s.rings[i].x = -s.rings[i].x;
    return s;
}
// Slight overlap at the joints keeps independent/missing limbs well-defined.
constexpr Shape upperArm = form({17.45f, 5.97f, 0, 1.28f, 1.47f}, {21.7f, 4.74f, -.05f, 1.48f, 1.69f});
constexpr Shape forearm = form({13.82f, 6.23f, .47f, 1.08f, 1.15f}, {17.76f, 5.94f, -.03f, 1.30f, 1.47f});
constexpr Shape hand = form({11.55f, 6.24f, .57f, .94f, .96f}, {14.06f, 6.25f, .49f, 1.13f, 1.18f});
constexpr Shape thigh = form({6.92f, 2.13f, .03f, 1.46f, 1.68f}, {12.85f, 2.04f, 0, 1.87f, 2.02f});
constexpr Shape shin = form({1.84f, 2.19f, -.32f, 1.11f, 1.16f},
                            {5.05f, 2.17f, -.28f, 1.37f, 1.55f}, {7.21f, 2.12f, 0, 1.46f, 1.66f});
constexpr Shape foot = form({0, 2.2f, .68f, 1.53f, 2.40f}, {2.16f, 2.19f, .20f, 1.31f, 1.81f}, .30f);
constexpr Shape shapes[] = {
    form({12.20f,0,0,3.64f,2.24f}, {15.72f,0,-.04f,3.37f,2.06f}, .24f),
    form({15.4f,0,-.03f,3.32f,2.02f}, {20.65f,0,0,4.76f,2.50f},
         {22.48f,0,-.02f,3.73f,1.98f}, .29f),
    form({22.23f,0,.02f,1.50f,1.38f}, {23.66f,0,.04f,1.53f,1.46f}),
    form({23.43f,0,.14f,2.17f,2.15f}, {25.15f,0,.23f,3.72f,3.00f},
         {27.76f,0,-.02f,3.93f,3.38f}, {30.f,0,-.18f,1.67f,1.93f}, .32f),
    upperArm, mirror(upperArm), forearm, mirror(forearm), hand, mirror(hand),
    thigh, mirror(thigh), shin, mirror(shin), foot, mirror(foot)
};
static_assert(sizeof(shapes) / sizeof(shapes[0]) == partCount, "one model piece per region");

// Locations on the standard top-down 32px worn-on-mob DMI canvas, not an
// inventory icon. Ranges use pixel centres. The stylised 3D proportions differ
// from the source silhouette (e.g. legs occupy only rows 23-31); each part
// deliberately maps its own interval, never the entire sprite per cube face.
struct Map {
    float front0, front1, east0, east1, west0, west1;
    float vTop, vBottom, profileTop, profileBottom;
};
constexpr Map maps[] = {
    {11.5f,19.5f,12.5f,19.5f,12.5f,19.5f,18.5f,23.5f,18.5f,22.5f}, // pelvis
    {10.5f,20.5f,11.5f,19.5f,12.5f,20.5f,10.5f,19.0f,10.5f,19.0f},
    {14.0f,17.0f,14.5f,17.5f,14.5f,17.5f, 9.5f,11.0f, 9.5f,11.0f},
    {11.5f,19.5f,12.5f,20.5f,11.5f,19.5f, 3.5f, 9.5f, 3.5f,10.5f},
    {20.5f,23.5f,17.5f,20.5f,17.5f,20.5f,11.75f,15.0f,13.5f,15.5f},
    { 7.5f,10.5f,11.5f,14.5f,11.5f,14.5f,11.75f,15.0f,13.5f,15.5f},
    {20.5f,23.5f,17.5f,20.5f,17.5f,20.5f,15.0f,17.5f,15.5f,17.5f},
    { 7.5f,10.5f,11.5f,14.5f,11.5f,14.5f,15.0f,17.5f,15.5f,17.5f},
    {20.5f,23.5f,19.5f,20.5f,16.5f,19.5f,18.5f,21.5f,18.5f,21.5f},
    { 7.5f,10.5f,12.5f,15.5f,11.5f,12.5f,18.5f,21.5f,18.5f,21.5f},
    {16.5f,19.5f,14.5f,17.5f,14.5f,18.5f,23.5f,26.5f,23.5f,26.5f},
    {11.5f,14.5f,13.5f,17.5f,14.5f,17.5f,23.5f,26.5f,23.5f,26.5f},
    {16.5f,19.5f,14.5f,17.5f,15.5f,18.5f,26.5f,29.5f,26.5f,29.5f},
    {11.5f,14.5f,13.5f,16.5f,14.5f,17.5f,26.5f,29.5f,26.5f,29.5f},
    {16.5f,21.5f,14.5f,19.5f,13.5f,18.5f,29.5f,31.5f,29.5f,31.5f},
    { 9.5f,14.5f,13.5f,18.5f,12.5f,17.5f,29.5f,31.5f,29.5f,31.5f}
};
static_assert(sizeof(maps) / sizeof(maps[0]) == partCount, "one DMI projection per region");

struct Extents { float x0,x1,y0,y1; };
constexpr Extents extent(Shape s) {
    Extents e{100,-100,100,-100};
    for (unsigned j = 0; j < s.n; ++j) {
        const Ring r = s.rings[j];
        if (e.x0 > r.x-r.w) e.x0 = r.x-r.w;
        if (e.x1 < r.x+r.w) e.x1 = r.x+r.w;
        if (e.y0 > r.y-r.d) e.y0 = r.y-r.d;
        if (e.y1 < r.y+r.d) e.y1 = r.y+r.d;
    }
    return e;
}
// A head's source sprite has a narrower crown and jaw than its cheeks. A
// single bounding rectangle projects transparent pixels onto solid geometry.
// Map the four rings to interior scanline intervals of the common m/f head
// silhouette. Values are DMI pixel centres, interpolated between the rings.
// Unlike a whole-face stretch, this keeps eyes (row 6) and short facial hair
// in their native directional artwork.
struct HeadBand { float frontLo, frontHi, eastLo, eastHi, westLo, westHi, row, profileRow; };
constexpr HeadBand headBands[] = {
    {13.5f,17.5f,14.5f,18.5f,13.5f,17.5f, 9.5f,10.5f},
    {11.5f,19.5f,12.5f,19.5f,12.5f,19.5f, 7.5f, 8.f},
    {12.5f,18.5f,12.5f,19.5f,12.5f,19.5f, 5.5f, 6.f},
    {14.5f,16.5f,14.5f,17.5f,14.5f,17.5f, 3.5f, 3.5f}
};
constexpr float lerp(float a, float b, float t) { return a + (b-a)*t; }
constexpr UV headUV(const Shape &s, Point p, Side side) {
    unsigned k = 0;
    while (k+2 < s.n && p.z > s.rings[k+1].z) ++k;
    const Ring &a = s.rings[k], &b = s.rings[k+1];
    const float t = clamp((p.z-a.z)/(b.z-a.z),0.f,1.f);
    const float x = clamp((p.x-lerp(a.x,b.x,t))/lerp(a.w,b.w,t),-1.f,1.f);
    const float y = clamp((p.y-lerp(a.y,b.y,t))/lerp(a.d,b.d,t),-1.f,1.f);
    const auto &p0 = headBands[k], &p1 = headBands[k+1];
    float horizontal = (x+1.f)*.5f;
    float lo = lerp(p0.frontLo,p1.frontLo,t), hi = lerp(p0.frontHi,p1.frontHi,t);
    float v = lerp(p0.row,p1.row,t);
    if (side == Side::Back)
        horizontal = 1.f-horizontal;
    else if (side == Side::Right || side == Side::Left) {
        const bool east = side == Side::Right;
        // Cardinal profile artwork belongs to the main side facet. Reserve
        // the chamfers for front/back texture; don't lose the eye near the
        // forward edge of the narrow profile face.
        horizontal = (1.f+clamp((east ? y : -y)/(1.f-s.chamfer),-1.f,1.f))*.5f;
        lo = east ? lerp(p0.eastLo,p1.eastLo,t) : lerp(p0.westLo,p1.westLo,t);
        hi = east ? lerp(p0.eastHi,p1.eastHi,t) : lerp(p0.westHi,p1.westHi,t);
        v = lerp(p0.profileRow,p1.profileRow,t);
    } else if (side == Side::Top || side == Side::Bottom) {
        // No eye/nose texture on caps: stick to the interior of crown/chin.
        lo = 14.5f;
        hi = 16.5f;
        v = side == Side::Top ? 3.5f+(y+1.f)*.25f : 9.5f;
    }
    return {lerp(lo,hi,horizontal)/32.f,v/32.f};
}

} // namespace detail

// Rectangular projection retained for hats/helmets, whose wider DMI frame is not a skin silhouette.
constexpr UV projectRectUV(Part part, Point p, Side side) {
    const unsigned i = static_cast<unsigned>(part);
    if (i >= partCount) return {.5f, .5f};
    const auto &s = detail::shapes[i];
    const auto &m = detail::maps[i];
    const auto e = detail::extent(s);
    const float x = detail::clamp((p.x-e.x0)/(e.x1-e.x0), 0, 1);
    const float y = detail::clamp((p.y-e.y0)/(e.y1-e.y0), 0, 1);
    const float z = detail::clamp((p.z-s.rings[0].z)/(s.rings[s.n-1].z-s.rings[0].z), 0, 1);
    const bool profile = side == Side::Right || side == Side::Left;
    const float top = profile ? m.profileTop : m.vTop, bottom = profile ? m.profileBottom : m.vBottom;
    float u = m.front0 + x * (m.front1-m.front0);
    float v = bottom + z * (top-bottom);
    if (side == Side::Back)
        // Front/back silhouettes mirror around x=15.5 on the native canvas.
        u = 31.f - u;
    else if (side == Side::Right)
        u = m.east0 + y * (m.east1-m.east0);
    else if (side == Side::Left)
        u = m.west1 - y * (m.west1-m.west0);
    else if (side == Side::Top || side == Side::Bottom) {
        // The DMI has no overhead/underfoot art. Reuse a narrow interior
        // band, never stamp a second full face or belt buckle on the caps.
        u = (m.front0+m.front1)*.5f + (x-.5f)*(m.front1-m.front0)*.50f;
        v = side == Side::Top ? top + (.25f + .5f*y) : bottom - (.25f + .5f*y);
    }
    return {u/32.f, v/32.f};
}

constexpr UV projectUV(Part part, Point p, Side side) {
    if (part == Part::Head)
        return detail::headUV(detail::shapes[static_cast<unsigned>(Part::Head)],p,side);
    return projectRectUV(part,p,side);
}
namespace detail {
// Skin uses its own regional atlas cells, not the silhouette cutout of all
// the overlapping limbs/clothes. Map each ring to the actual native scanline
// interval in bodyparts_greyscale.dmi (common m/f ranges, pixel centres).
// The opposite profile of a far arm is intentionally blank in BYOND; the
// regional compositor alone may back that face with the same proven limb's
// colour. These UVs never confer evidence for a missing body part.
struct SkinBand { float f0,f1,fv, e0,e1,ev, w0,w1,wv; };
struct SkinBands { SkinBand v[4]; };
constexpr SkinBand mirror(SkinBand s) {
    // The native S/N front silhouettes centre at x=15.5 in pixel-centre
    // coordinates, while E/W profile frames mirror about canvas x=16.
    return {31.f-s.f1,31.f-s.f0,s.fv,32.f-s.w1,32.f-s.w0,s.wv,
            32.f-s.e1,32.f-s.e0,s.ev};
}
constexpr SkinBands mirror(SkinBands b) {
    for (auto &s : b.v) s = mirror(s);
    return b;
}
constexpr SkinBands armBands = {{
    {20.5f,23.5f,15.5f, 17.5f,20.5f,15.5f, 17.5f,20.5f,15.5f},
    {20.5f,20.5f,11.5f, 19.5f,20.5f,13.5f, 19.5f,20.5f,13.5f}
}};
constexpr SkinBands forearmBands = {{
    {21.5f,23.5f,17.5f, 17.5f,20.5f,17.5f, 17.5f,20.5f,17.5f},
    {20.5f,23.5f,15.5f, 17.5f,20.5f,15.5f, 17.5f,20.5f,15.5f}
}};
constexpr SkinBands handBands = {{
    {21.5f,22.5f,21.5f, 20.5f,20.5f,20.5f, 17.5f,18.5f,21.5f},
    {20.5f,23.5f,18.5f, 20.5f,20.5f,18.5f, 16.5f,19.5f,18.5f}
}};
constexpr SkinBands thighBands = {{
    {16.5f,19.5f,26.5f, 14.5f,17.5f,26.5f, 15.5f,18.5f,26.5f},
    {16.5f,19.5f,23.5f, 14.5f,17.5f,23.5f, 14.5f,18.5f,23.5f}
}};
constexpr SkinBands shinBands = {{
    {16.5f,20.5f,29.5f, 14.5f,18.5f,29.5f, 14.5f,18.5f,29.5f},
    {16.5f,19.5f,28.5f, 14.5f,17.5f,28.5f, 15.5f,18.5f,28.5f},
    {16.5f,19.5f,26.5f, 14.5f,17.5f,26.5f, 15.5f,18.5f,26.5f}
}};
constexpr SkinBands footBands = {{
    {16.5f,21.5f,31.5f, 14.5f,19.5f,31.5f, 13.5f,18.5f,31.5f},
    {16.5f,20.5f,29.5f, 14.5f,18.5f,29.5f, 14.5f,18.5f,29.5f}
}};
constexpr SkinBands skinBands[] = {
    {{{12.5f,18.5f,22.5f, 13.5f,18.5f,22.5f, 14.5f,18.5f,22.5f},
      {11.5f,19.5f,18.5f, 12.5f,19.5f,18.5f, 12.5f,19.5f,18.5f}}}, // pelvis
    {{{12.5f,18.5f,18.5f, 12.5f,18.5f,18.5f, 13.5f,19.5f,18.5f},
      {10.5f,20.5f,12.5f, 11.5f,18.5f,12.5f, 13.5f,20.5f,12.5f},
      {11.5f,19.5f,10.5f, 13.5f,17.5f,11.5f, 14.5f,19.5f,11.5f}}}, // torso
    {{{14.5f,16.5f,9.5f, 15.5f,18.5f,10.5f, 13.5f,16.5f,10.5f},
      {13.5f,17.5f,9.5f, 14.5f,18.5f,9.5f, 13.5f,17.5f,9.5f}}}, // neck/chin
    {}, // head has its own tapered scanline map
    armBands, mirror(armBands), forearmBands, mirror(forearmBands),
    handBands, mirror(handBands), thighBands, mirror(thighBands),
    shinBands, mirror(shinBands), footBands, mirror(footBands)
};
static_assert(sizeof(skinBands)/sizeof(skinBands[0]) == partCount, "one skin map per part");
}

constexpr UV projectBodyUV(Part part, Point p, Side side) {
    const unsigned i = static_cast<unsigned>(part);
    if (i >= partCount) return {.5f,.5f};
    if (part == Part::Head) return projectUV(part,p,side);
    const auto &s = detail::shapes[i];
    unsigned k = 0;
    while (k+2 < s.n && p.z > s.rings[k+1].z) ++k;
    const auto &a = s.rings[k], &b = s.rings[k+1];
    const float t = detail::clamp((p.z-a.z)/(b.z-a.z),0.f,1.f);
    const float x = detail::clamp((p.x-detail::lerp(a.x,b.x,t))/detail::lerp(a.w,b.w,t),-1.f,1.f);
    const float y = detail::clamp((p.y-detail::lerp(a.y,b.y,t))/detail::lerp(a.d,b.d,t),-1.f,1.f);
    const auto &m = detail::skinBands[i].v[k], &n = detail::skinBands[i].v[k+1];
    auto lerp = detail::lerp;
    float u = lerp(lerp(m.f0,n.f0,t),lerp(m.f1,n.f1,t),.5f*(x+1.f));
    float v = lerp(m.fv,n.fv,t);
    if (side == Side::Back)
        u = 31.f-u;
    else if (side == Side::Right) {
        u = lerp(lerp(m.e0,n.e0,t),lerp(m.e1,n.e1,t),.5f*(y+1.f));
        v = lerp(m.ev,n.ev,t);
    } else if (side == Side::Left) {
        u = lerp(lerp(m.w0,n.w0,t),lerp(m.w1,n.w1,t),.5f*(1.f-y));
        v = lerp(m.wv,n.wv,t);
    } else if (side == Side::Top || side == Side::Bottom) {
        // Cap colours come from the centre of the same ring, not a distant
        // neighbouring limb, sleeve or face mark.
        u = lerp(lerp(m.f0,n.f0,t),lerp(m.f1,n.f1,t),.5f+.24f*x);
    }
    return {u/32.f,v/32.f};
}

// Body is the original native-canvas mapping shared by existing clothes.
// SolidBody is only for the isolated regional skin atlas; Rectangular is the
// wider original head projection used by headwear.
enum class UVProjection { Body, Rectangular, SolidBody };

namespace detail {
struct ShellPoint { Point p, grow; };
struct LocalFace { Face base; Point grow[4]; };
struct PartMesh { LocalFace faces[30]{}; unsigned count = 0; };
inline constexpr ShellPoint ringPoint(const Shape &s, unsigned ring, unsigned corner) {
    const Ring r = s.rings[ring];
    const float c = s.chamfer;
    const float x8[] = {-1+c, 1-c, 1, 1, 1-c, -1+c, -1, -1};
    const float y8[] = {-1, -1, -1+c, 1-c, 1, 1, 1-c, -1+c};
    const float x4[] = {-1, 1, 1, -1}, y4[] = {-1,-1,1,1};
    const float x = c ? x8[corner] : x4[corner], y = c ? y8[corner] : y4[corner];
    const float vertical = ring == 0 ? (r.z == 0 ? 0.f : -.30f) : ring+1 == s.n ? .30f : 0.f;
    return {{r.x+x*r.w, r.y+y*r.d, r.z}, {x,y,vertical}};
}
constexpr float shade(Side s) {
    return s == Side::Top ? 1.f : s == Side::Bottom ? .70f : s == Side::Front ? .98f :
           s == Side::Back ? .80f : s == Side::Left ? .91f : .86f;
}
constexpr PartMesh build(Part part, UVProjection projection = UVProjection::Body) {
    PartMesh mesh{};
    const Shape &s = shapes[static_cast<unsigned>(part)];
    const unsigned n = s.chamfer ? 8u : 4u;
    auto add = [&](Side side, float tint, ShellPoint a, ShellPoint b, ShellPoint c, ShellPoint d) {
        LocalFace &f = mesh.faces[mesh.count++];
        f.base.part = part;
        f.base.side = side;
        f.base.shade = tint;
        const ShellPoint corners[] = {a,b,c,d};
        for (unsigned k = 0; k < 4; ++k) {
            f.base.p[k] = corners[k].p;
            f.base.uv[k] = projection == UVProjection::Rectangular ?
                projectRectUV(part,corners[k].p,side) : projection == UVProjection::SolidBody ?
                projectBodyUV(part,corners[k].p,side) : projectUV(part,corners[k].p,side);
            f.grow[k] = corners[k].grow;
        }
    };
    constexpr Side walls8[] = {Side::Back, Side::Back, Side::Left, Side::Front,
                               Side::Front,Side::Front,Side::Right,Side::Back};
    constexpr Side walls4[] = {Side::Back,Side::Left,Side::Front,Side::Right};
    for (unsigned j = 1; j < s.n; ++j) {
        for (unsigned k = 0; k < n; ++k) {
            const Side side = n == 8 ? walls8[k] : walls4[k];
            const unsigned next = (k+1) % n;
            float t = shade(side);
            if (n == 8 && (k & 1u)) t = .5f*(t+shade(k < 4 ? Side::Left : Side::Right));
            add(side,t,ringPoint(s,j-1,k),ringPoint(s,j-1,next),ringPoint(s,j,next),ringPoint(s,j,k));
        }
    }
    for (unsigned cap = 0; cap < 2; ++cap) {
        const unsigned j = cap ? s.n-1 : 0;
        const Side side = cap ? Side::Top : Side::Bottom;
        auto end = [&](unsigned a, unsigned b, unsigned c, unsigned d) {
            if (cap) add(side,shade(side),ringPoint(s,j,a),ringPoint(s,j,b),ringPoint(s,j,c),ringPoint(s,j,d));
            else     add(side,shade(side),ringPoint(s,j,d),ringPoint(s,j,c),ringPoint(s,j,b),ringPoint(s,j,a));
        };
        if (n == 4) end(0,1,2,3);
        else { end(0,1,2,3); end(0,3,4,7); end(4,5,6,7); }
    }
    return mesh;
}

// Build each piece once, not a trigonometric mesh (or a texture readback) per
// actor per tick. Separate initialisers avoid MSVC's global constexpr-step cap.
inline constexpr PartMesh pieces[] = {
    build(Part::Pelvis), build(Part::Torso), build(Part::Neck), build(Part::Head),
    build(Part::UpperArmL), build(Part::UpperArmR), build(Part::ForearmL), build(Part::ForearmR),
    build(Part::HandL), build(Part::HandR), build(Part::ThighL), build(Part::ThighR),
    build(Part::ShinL), build(Part::ShinR), build(Part::FootL), build(Part::FootR)
};
inline constexpr PartMesh rectangularHead = build(Part::Head, UVProjection::Rectangular);
inline constexpr PartMesh solidPieces[] = {
    build(Part::Pelvis, UVProjection::SolidBody), build(Part::Torso, UVProjection::SolidBody),
    build(Part::Neck, UVProjection::SolidBody), build(Part::Head, UVProjection::SolidBody),
    build(Part::UpperArmL, UVProjection::SolidBody), build(Part::UpperArmR, UVProjection::SolidBody),
    build(Part::ForearmL, UVProjection::SolidBody), build(Part::ForearmR, UVProjection::SolidBody),
    build(Part::HandL, UVProjection::SolidBody), build(Part::HandR, UVProjection::SolidBody),
    build(Part::ThighL, UVProjection::SolidBody), build(Part::ThighR, UVProjection::SolidBody),
    build(Part::ShinL, UVProjection::SolidBody), build(Part::ShinR, UVProjection::SolidBody),
    build(Part::FootL, UVProjection::SolidBody), build(Part::FootR, UVProjection::SolidBody)
};
} // namespace detail

template <class Emit> inline void emitPart(Part part, float inflate, Emit &&emit,
                                           UVProjection projection = UVProjection::Body) {
    const unsigned i = static_cast<unsigned>(part);
    if (i >= partCount) return;
    const auto &mesh = projection == UVProjection::SolidBody ? detail::solidPieces[i] :
                       part == Part::Head && projection == UVProjection::Rectangular ?
                       detail::rectangularHead : detail::pieces[i];
    for (unsigned j = 0; j < mesh.count; ++j) {
        const auto &f = mesh.faces[j];
        if (!(inflate > 0)) { emit(f.base); continue; }
        Face out = f.base;
        for (unsigned k = 0; k < 4; ++k) {
            out.p[k].x += inflate*f.grow[k].x;
            out.p[k].y += inflate*f.grow[k].y;
            out.p[k].z += inflate*f.grow[k].z;
        }
        emit(out); // same native UVs on the outer clothing shell
    }
}
template <class Emit> inline void emitBody(Mask mask, Emit &&emit) {
    for (unsigned i = 0; i < partCount; ++i) {
        const Part part = static_cast<Part>(i);
        if (mask & bit(part)) emitPart(part, 0, emit, UVProjection::SolidBody);
    }
}

// Native eye proof still comes from the exact canonical 1px DMI state,
// but the visible eye is a detailed model material, not an enlarged pixel.
// Negative X uses S(14,6)/E(18,6); positive X uses S(16,6)/W(13,6).
// The generated detail occupies an otherwise unused eye atlas block:
// negative X cols 1..11, positive X cols 17..27, both rows 12..18.
// A neutral front-only companion never grants a side or rear eye.
enum class EyeSource : unsigned { None=0, Front=1, Right=2, Left=4 };
constexpr EyeSource operator|(EyeSource a, EyeSource b) {
    return static_cast<EyeSource>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}
constexpr bool has(EyeSource a, EyeSource b) {
    return (static_cast<unsigned>(a) & static_cast<unsigned>(b)) != 0;
}
template<class Emit> inline void emitEyes(Mask parts, EyeSource negativeX,
                                         EyeSource positiveX, Emit &&emit) {
    if (!(parts & bit(Part::Head))) return;
    constexpr float bottom = 26.24f, top = 27.36f;
    const auto &s = detail::shapes[static_cast<unsigned>(Part::Head)];
    // Fit every vertex to the actual tapered ring and front chamfer, with
    // only a tiny stand-off for Z-fighting. No detached eye boxes.
    auto point = [&](float z, float u, float depth, bool positive) {
        const auto &a = s.rings[1], &b = s.rings[2];
        const float t = (z-a.z)/(b.z-a.z);
        const float w = detail::lerp(a.w,b.w,t), d = detail::lerp(a.d,b.d,t);
        const float x = u*w;
        const float y = detail::lerp(a.y,b.y,t) + d -
                        d*detail::clamp(u-(1.f-s.chamfer),0.f,s.chamfer);
        return Point{positive?x:-x,y+depth,z};
    };
    auto patch = [&](Side side, bool positive, float lo,float hi,float d0,float d1,
                     float u0,float u1) {
        const float tex0 = positive ? 17.5f : 11.5f;
        auto texture = [&](float u,float v) { return UV{(tex0+(positive?u:-u))/32.f,v/32.f}; };
        const Face f{Part::Head,side,
            {point(bottom,positive?hi:lo,positive?d1:d0,positive),
             point(bottom,positive?lo:hi,positive?d0:d1,positive),
             point(top,positive?lo:hi,positive?d0:d1,positive),
             point(top,positive?hi:lo,positive?d1:d0,positive)},
            {texture(positive?u1:u0,18.5f),texture(positive?u0:u1,18.5f),
             texture(positive?u0:u1,12.5f),texture(positive?u1:u0,12.5f)},.98f};
        emit(f);
    };
    constexpr float inner=.22f, seam=.47f, bend=1.f-detail::shapes[static_cast<unsigned>(Part::Head)].chamfer, outer=.80f;
    auto eye = [&](bool positive, EyeSource source, Side profileSide, EyeSource profileBit) {
        const bool front=has(source,EyeSource::Front), profile=has(source,profileBit);
        if (front) {
            // Front proof and front+profile proof use *identical* fitted
            // surfaces and glyph proportions. A neutral front counterpart
            // must not appear smaller than the observed anatomical eye.
            // The three strips form one continuous iris across the shallow
            // bevels. Front-only strips all sample Front; the renderer
            // admits them only from the forward cone, not side/rear.
            const Side outerSource=profile?profileSide:Side::Front;
            patch(Side::Front,positive,inner,seam,.035f,.105f,0.f,5.f);
            patch(outerSource,positive,seam,bend,.105f,.025f,5.f,7.f);
            patch(outerSource,positive,bend,outer,.025f,.025f,7.f,10.f);
        } else if (profile) {
            // A real exposed profile remains visible even when its front
            // counterpart is unproved; fit it only on the true chamfer.
            patch(profileSide,positive,bend,.92f,.025f,.025f,0.f,10.f);
        }
    };
    eye(false,negativeX,Side::Right,EyeSource::Right);
    eye(true,positiveX,Side::Left,EyeSource::Left);
}
// Generic face surfaces belong to the same positively proven bare head.
// These are stylistic neutral features, never decoded hidden anatomy.
namespace detail {
constexpr Point facePoint(float x,float z,float offset) {
    const auto &head=shapes[static_cast<unsigned>(Part::Head)];
    unsigned k=0;
    while(k+2<head.n && z>head.rings[k+1].z) ++k;
    const auto &a=head.rings[k],&b=head.rings[k+1];
    const float t=clamp((z-a.z)/(b.z-a.z),0.f,1.f);
    // Features near the centre of the face are all within the flat front
    // of each tapered ring. Follow the same surface, not a detached box.
    return {x,lerp(a.y+a.d,b.y+b.d,t)+offset,z};
}
}
template<class Emit> inline void emitNose(Mask parts,unsigned sides,Emit &&emit) {
    if (!(parts&bit(Part::Head)) || !(sides&1u)) return;
    // Narrow neutral bridge, short rounded tip and underside. The native
    // actual regional head material supplies skin colour; no new nose tint.
    constexpr float top=26.64f,tip=25.72f,bottom=25.43f;
    auto p=[](float x,float z,float d){return detail::facePoint(x,z,d);};
    auto face=[&](Side side,Point a,Point b,Point c,Point d,float shade){
        const float u=side==Side::Right?18.5f:side==Side::Left?13.5f:15.5f;
        const UV uv{u/32.f,7.5f/32.f};
        emit(Face{Part::Head,side,{a,b,c,d},{uv,uv,uv,uv},shade});
    };
    constexpr float bridge=.18f,peak=.31f,base=.24f;
    constexpr float tipDepth=.39f;
    face(Side::Front,p(peak,tip,tipDepth),p(-peak,tip,tipDepth),
         p(-bridge,top,.035f),p(bridge,top,.035f),.99f);
    face(Side::Front,p(base,bottom,.05f),p(-base,bottom,.05f),
         p(-peak,tip,tipDepth),p(peak,tip,tipDepth),.84f);
    if(sides&4u) {
        face(Side::Right,p(-peak,tip,tipDepth),p(-.57f,tip,.025f),
             p(-.36f,top,.025f),p(-bridge,top,.035f),.88f);
        face(Side::Right,p(-base,bottom,.05f),p(-.42f,bottom,.025f),
             p(-.57f,tip,.025f),p(-peak,tip,tipDepth),.84f);
    }
    if(sides&8u) {
        face(Side::Left,p(.57f,tip,.025f),p(peak,tip,tipDepth),
             p(bridge,top,.035f),p(.36f,top,.025f),.91f);
        face(Side::Left,p(.42f,bottom,.025f),p(base,bottom,.05f),
             p(peak,tip,tipDepth),p(.57f,tip,.025f),.86f);
    }
}
// The approved neutral lip has five texel rows with coverage 0,7,9,7,0.
// With point sampling a ~one-screen-pixel-high quad may hit *only* the
// transparent padding. Smoothly trim vertical sampling at small screen sizes;
// geometry, palette, horizontal cutout and artwork in the atlas stay intact.
// Keep the mean alpha integral of the original [22.5,26.5] sampling window.
struct MouthMinification { float trim, opacity; };
constexpr MouthMinification mouthMinification(float screenHeight) {
    if (!(screenHeight > 0.f && screenHeight < 1.55f)) return {0.f,1.f};
    const float t=detail::clamp((1.55f-screenHeight)/.50f,0.f,1.f);
    const float trim=t*t*(3.f-2.f*t);
    const float ink=23.f-14.f*detail::clamp(trim-.5f,0.f,.5f);
    return {trim,(23.f/4.f)*(4.f-2.f*trim)/ink};
}
// Called only for the emitted, authorized neutral-mouth quad, after culling
// and projection. Keep all geometry, U, depth and RGB exactly unchanged.
// Contraction about glyph row 24.5 cannot lose an opaque point sample:
// rows 23/25 have narrower support than the central row 24.
template<class Vertex> inline void filterNeutralMouth(Vertex (&vertices)[4],bool perspective,float atlasHeight) {
    if (!perspective || !(atlasHeight>0.f)) return;
    for(const auto &v:vertices)
        if (!(v.cz>1.25f) || (v.color>>24)!=255u) return;
    const float h=(vertices[0].y-vertices[3].y+vertices[1].y-vertices[2].y)*.5f;
    const auto filter=mouthMinification(h<0.f?-h:h);
    if (filter.trim>0.f) for(unsigned j=0;j<4;++j) {
        vertices[j].v+=(j<2?-filter.trim:filter.trim)/atlasHeight;
        vertices[j].color=(vertices[j].color&0x00ffffffu)|(uint32_t(255.f*filter.opacity)<<24);
    }
}
template<class Emit> inline void emitMouth(Mask parts,unsigned sides,Emit &&emit) {
    if (!(parts&bit(Part::Head)) || !(sides&1u)) return;
    // A small, closed neutral lip line. The existing atlas carries a
    // skin-derived 11x5 neutral mouth glyph. Native lips remain separate.
    constexpr float w=.78f,lo=24.62f,hi=25.04f;
    const Face f{Part::Head,Side::Front,
        {detail::facePoint(w,lo,.035f),detail::facePoint(-w,lo,.035f),
         detail::facePoint(-w,hi,.035f),detail::facePoint(w,hi,.035f)},
        {{21.5f/32.f,26.5f/32.f},{11.5f/32.f,26.5f/32.f},
         {11.5f/32.f,22.5f/32.f},{21.5f/32.f,22.5f/32.f}},.98f};
    emit(f);
}
} // namespace CharacterModel
