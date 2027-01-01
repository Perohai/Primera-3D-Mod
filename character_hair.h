// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include "character_model.h"

namespace CharacterHair {

// Contour of the visible, already composited hair row (not a character's
// saved hairstyle). Sides are the S,N,E,W bits. Bounds are half-open, in
// pixels within a 32x32 directional frame. No pixels means no geometry.
struct Profile {
    uint8_t sides = 0, top = 32, bottom = 0, left = 32, right = 0;
    std::array<uint8_t,4> leftBySide{{32,32,32,32}}, rightBySide{},
                          topBySide{{32,32,32,32}}, bottomBySide{};
    constexpr bool valid() const {
        return (sides & 15u) && top < bottom && left < right &&
               bottom <= 32 && right <= 32;
    }
};

namespace detail {
using CharacterModel::Face;
using CharacterModel::Part;
using CharacterModel::Point;
using CharacterModel::Side;
using CharacterModel::UV;

constexpr float clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
constexpr float lerp(float a, float b, float f) { return a + (b - a) * f; }

// Hair sits on the neutral head rig: z=30 at native row 3.5, chin/head
// bottom z~23.4 at row 10.5. Native waist rows 23..24 fall near the rig's
// pelvis. Tall hair and long locks may extend beyond the head skin itself.
constexpr float height(float r) {
    if (r <= 3.5f) return 30.30f + (3.5f - r) * .85f;
    if (r <= 10.5f) return 30.30f - (r - 3.5f);
    if (r <= 14.5f) return 23.30f - (r - 10.5f) * 1.08f;
    if (r <= 23.5f) return 18.98f - (r - 14.5f) * .77f;
    return 12.05f - (r - 23.5f) * .78f;
}

struct Ring {
    float row, width, rear, front;
    Point point(unsigned k) const {
        // Chamfered octagon, same clockwise-in-screen convention as the rig.
        constexpr float xs[] = {-.78f, .78f, 1.f, 1.f, .78f, -.78f, -1.f, -1.f};
        constexpr float ys[] = {-1.f, -1.f, -.74f, .74f, 1.f, 1.f, .74f, -.74f};
        return {xs[k] * width, (front - rear) * .5f + ys[k] * (front + rear) * .5f,
                height(row)};
    }
};

inline Ring ring(float row, float width, float rearDepth, float frontDepth, bool longHair) {
    // A compact cap for normal hair, an expanded cap for voluminous hair.
    // A longer observed contour follows the nape and rear shoulders. The
    // texture's real alpha decides where strands/beams exist on this shell.
    float w, rear, front;
    if (row < 5.5f) {
        const float f = clamp((row - .5f) / 5.f, 0.f, 1.f);
        w = width * lerp(.76f, 1.f, f);
        rear = rearDepth * lerp(.77f, 1.f, f);
        front = frontDepth * lerp(.71f, 1.f, f);
    } else if (row <= 8.5f) {
        w = width;
        rear = rearDepth;
        front = frontDepth;
    } else if (row <= 10.5f) {
        const float f = (row - 8.5f) * .5f;
        w = width * lerp(1.f, .90f, f);
        rear = rearDepth * lerp(1.f, .95f, f);
        front = frontDepth * lerp(1.f, .78f, f);
    } else if (row <= 14.5f) {
        const float f = (row - 10.5f) * .25f;
        w = width * lerp(.90f, longHair ? .96f : .70f, f);
        rear = lerp(rearDepth * .95f, std::max(4.52f, rearDepth), f);
        front = lerp(frontDepth * .78f, std::max(3.55f, frontDepth * .70f), f);
    } else {
        const float f = clamp((row - 14.5f) / 17.f, 0.f, 1.f);
        w = width * lerp(.96f, .74f, f);
        rear = lerp(std::max(4.52f, rearDepth), std::max(3.68f, rearDepth * .82f), f);
        front = lerp(std::max(3.55f, frontDepth * .70f), std::max(3.30f, frontDepth * .58f), f);
    }
    return {row, w, rear, front};
}

inline UV wallUV(const Ring &r, Point p, Side side) {
    // Keep the original directional artwork coordinates; the depth axis is
    // projected just as in a side-view DMI. Use full-height source rows, not
    // a separate 32x32 repeat for the strands.
    float u = 15.5f + p.x;
    if (side == Side::Back) u = 15.5f - p.x;
    else if (side == Side::Right)
        u = 16.5f + p.y;
    else if (side == Side::Left)
        u = 15.5f - p.y;
    return {clamp(u, .5f, 31.5f) / 32.f, r.row / 32.f};
}

constexpr float shade(Side s) {
    return s == Side::Front ? .98f : s == Side::Back ? .80f :
           s == Side::Left ? .91f : s == Side::Right ? .86f : 1.f;
}
} // namespace detail

// Only already-received pixels can colour these surfaces. This shell is
// purposefully open at its bottom (no new hairstyle underside texture).
// It is emitted for the same head mask as the scalp, never in the player's
// first-person face or on a headless character.
template<class Emit>
void emit(const Profile &p, CharacterModel::Mask mask, Emit &&callback) {
    using namespace detail;
    if (!p.valid() || !(mask & CharacterModel::bit(Part::Head)))
        return;

    const bool longHair = p.bottom > 13;
    // Width comes from S/N, depth from E/W. A ponytail sticking out in
    // the profile must not turn the scalp itself into an oversized bubble.
    auto extent = [&](unsigned s, float center, bool towardRight) {
        if (!(p.sides & (1u << s)) || p.leftBySide[s] >= p.rightBySide[s])
            return 0.f;
        return towardRight ? std::max(0.f, float(p.rightBySide[s]) - center)
                           : std::max(0.f, center - float(p.leftBySide[s]));
    };
    const float width = clamp(std::max({extent(0,15.5f,true), extent(0,15.5f,false),
                                        extent(1,15.5f,true), extent(1,15.5f,false),
                                        4.22f}), 4.22f, 10.9f);
    const float rearDepth = clamp(std::max({extent(2,16.5f,false), extent(3,15.5f,true),
                                            3.68f}), 3.68f, 10.f);
    const float frontDepth = clamp(std::max({extent(2,16.5f,true), extent(3,15.5f,false),
                                             3.68f}), 3.68f, 10.f);
    // A single pixel-high tuft still has genuine wall thickness; use its
    // cell edges rather than a zero-height strip at its texel centre.
    const float top = clamp(float(p.top) + .20f, .5f, 31.3f);
    const float bottom = clamp(float(p.bottom) - .20f, top + .25f, 31.5f);
    Ring rings[9];
    unsigned n = 0;
    rings[n++] = ring(top, width, rearDepth, frontDepth, longHair);
    constexpr float cuts[] = {3.5f, 5.5f, 8.5f, 10.5f, 14.5f, 20.5f, 26.5f};
    for (float cut : cuts)
        if (cut > top && cut < bottom)
            rings[n++] = ring(cut, width, rearDepth, frontDepth, longHair);
    rings[n++] = ring(bottom, width, rearDepth, frontDepth, longHair);

    // Outward winding for each wall segment, matching Face's quad format.
    constexpr Side walls[] = {Side::Back, Side::Back, Side::Left, Side::Front,
                              Side::Front, Side::Front, Side::Right, Side::Back};
    for (unsigned j = 1; j < n; ++j) {
        const auto &hi = rings[j - 1];
        const auto &lo = rings[j];
        for (unsigned k = 0; k < 8; ++k) {
            const Side side = walls[k];
            if (!(p.sides & (1u << CharacterModel::atlasColumn(side))))
                continue;
            const unsigned next = (k + 1) % 8;
            Face f{Part::Head, side, {}, {}, shade(side)};
            f.p[0] = lo.point(k);
            f.p[1] = lo.point(next);
            f.p[2] = hi.point(next);
            f.p[3] = hi.point(k);
            for (unsigned q = 0; q < 4; ++q)
                f.uv[q] = wallUV(q < 2 ? lo : hi, f.p[q], side);
            callback(f);
        }
    }
    // Native DMI provides no top view. A small strip of *visible* frontal
    // hair supplies the crown colour, respecting texture alpha; if this
    // direction was empty, do not synthesize a top.
    if (p.sides & 1u) {
        const auto &r = rings[0];
        auto cap = [&](unsigned a, unsigned b, unsigned c, unsigned d) {
            Face f{Part::Head, Side::Top, {}, {}, 1.f};
            const unsigned corners[] = {a, b, c, d};
            for (unsigned i = 0; i < 4; ++i) {
                f.p[i] = r.point(corners[i]);
                const float u = clamp(15.5f + f.p[i].x * .68f, .5f, 31.5f);
                const float span = std::min(1.4f, std::max(0.f, bottom - top - .15f));
                const float v = clamp(top + span * (f.p[i].y + r.rear) / (r.rear + r.front), .5f, 31.5f);
                f.uv[i] = {u / 32.f, v / 32.f};
            }
            callback(f);
        };
        cap(0, 1, 2, 3);
        cap(0, 3, 4, 7);
        cap(4, 5, 6, 7);
    }
}

} // namespace CharacterHair
