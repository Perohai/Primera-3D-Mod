// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "character_model.h"

namespace CharacterClothing {

// These are *worn* sheets. An item on the ground or in a player's hands
// is not a glove, shoe, etc. The appearance classifier makes this decision;
// this geometry module never guesses equipment from a rendered RGB colour.
enum class Kind : unsigned char { Unknown, Uniform, Outer, Shoes, Gloves, Headwear };

constexpr CharacterModel::Mask coverage(Kind kind) {
    using CharacterModel::bit;
    using P = CharacterModel::Part;
    constexpr auto trunk = bit(P::Torso) | bit(P::Pelvis);
    constexpr auto arms = bit(P::UpperArmL) | bit(P::UpperArmR) |
                          bit(P::ForearmL) | bit(P::ForearmR);
    constexpr auto legs = bit(P::ThighL) | bit(P::ThighR) | bit(P::ShinL) | bit(P::ShinR);
    switch (kind) {
    case Kind::Uniform:
    case Kind::Outer:
        // Both a short jacket and a long coat use this cut. The clothing
        // layer's own alpha, not a hard-coded item list, decides hem length.
        return trunk | arms | legs;
    case Kind::Shoes:
        return bit(P::FootL) | bit(P::FootR) | bit(P::ShinL) | bit(P::ShinR);
    case Kind::Gloves:
        return bit(P::HandL) | bit(P::HandR) | bit(P::ForearmL) | bit(P::ForearmR);
    case Kind::Headwear:
        return bit(P::Head);
    default:
        return 0;
    }
}

namespace detail {
constexpr float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

// Signed distances in world pixels. The 32 px rig is shared by every item;
// separate shells, rather than camera-facing quads, give sleeves and trousers
// real side faces. Uniform is closest to the skin, outerwear farthest out.
constexpr float clearance(Kind kind, CharacterModel::Part p) {
    using P = CharacterModel::Part;
    switch (kind) {
    case Kind::Uniform:
        return p == P::Torso || p == P::Pelvis ? .29f : .23f;
    case Kind::Outer:
        if (p == P::Torso || p == P::UpperArmL || p == P::UpperArmR)
            return .93f;
        return .74f;
    case Kind::Shoes:
        return p == P::FootL || p == P::FootR ? .73f : .54f;
    case Kind::Gloves:
        return p == P::HandL || p == P::HandR ? .55f : .43f;
    case Kind::Headwear:
        return .72f;
    default:
        return 0.f;
    }
}

inline void shape(Kind kind, CharacterModel::Part part, CharacterModel::Point &p) {
    using P = CharacterModel::Part;
    if (kind == Kind::Outer && (part == P::Torso || part == P::Pelvis)) {
        // A slightly flared coat hem instead of a second skintight shirt.
        float hem = clamp01((20.f - p.z) / 7.f);
        p.x *= 1.f + .08f * hem;
        p.y *= 1.f + .10f * hem;
    } else if (kind == Kind::Headwear) {
        // A shared crown above the scalp is needed for e.g. the top hat's
        // top three rows. Transparent texels cut this shell back for hoods
        // and low-profile caps. Only the crown rises; the brow stays put.
        float crown = clamp01((p.z - 26.f) * .25f);
        p.z += 2.75f * crown;
        p.x *= 1.10f + .22f * crown;
        p.y *= 1.08f + .17f * crown;
    } else if (kind == Kind::Shoes && (part == P::FootL || part == P::FootR)) {
        // Lengthen the toe in local +Y, never toward the observer. Do not
        // let the added sole sink under the floor at standing z == 0.
        p.y += .72f * clamp01(p.y * .45f);
        if (p.z < 0.f)
            p.z = 0.f;
    }
}
// Worn hats use a wider 32px canvas region than the 3..10 skin head.
// A crown/brim can be in row 0, and an opaque visor in row 11. Project
// polygon extents to that region, preserving the input sprite's clear pixels.
// This mapping is fixed per rig (no per-actor pixel scanning or readback).
inline void headwearUV(CharacterModel::Face &face) {
    using CharacterModel::Side;
    const bool profile = face.side == Side::Right || face.side == Side::Left;
    constexpr float fp = 1.f / 32.f;
    float center = face.side == Side::Right ? 16.5f : 15.5f;
    float bottom = profile ? 10.5f : 9.5f;
    for (auto &uv : face.uv) {
        float u = uv.u * 32.f, v = uv.v * 32.f;
        // Normalize to 0.5..11.5 px vertically and expand the lateral
        // span around the reference sprite, not around a camera direction.
        u = center + (u - center) * 1.53f;
        v = .5f + (v - 3.5f) * (11.f / (bottom - 3.5f));
        uv = {u * fp, v * fp};
    }
}
} // namespace detail

// The renderer supplies only an *observed* skinning layer: never substitute
// an opaque flat colour for a missing or transparent garment. 'parts' also
// clips first-person geometry and limbs absent from the native appearance.
// Most cuts keep the body's original per-side UVs: re-projecting grown
// vertices would lose narrow gloves/boots. Headgear uses a separate crown map.
template<class Emit>
void emit(Kind kind, CharacterModel::Mask parts, Emit &&callback) {
    using P = CharacterModel::Part;
    parts &= coverage(kind);
    if (!parts)
        return;
    for (unsigned i = 0; i < static_cast<unsigned>(P::Count); ++i) {
        auto part = static_cast<P>(i);
        if (!(parts & CharacterModel::bit(part)))
            continue;
        CharacterModel::emitPart(part, detail::clearance(kind, part), [&](CharacterModel::Face face) {
            if (kind == Kind::Headwear)
                detail::headwearUV(face);
            for (auto &point : face.p)
                detail::shape(kind, part, point);
            callback(face);
        }, kind == Kind::Headwear ? CharacterModel::UVProjection::Rectangular :
                                   CharacterModel::UVProjection::Body);
    }
}

} // namespace CharacterClothing
