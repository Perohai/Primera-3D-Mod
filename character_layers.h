// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace CharacterLayers {
// Role and region come from the image that is already drawn, not from a mob type or inventory.
// Keep the old numeric roles stable (including Overlay); new face classes are
// distinct evidence for the renderer but do not mint body or garment parts.
enum class Role : uint8_t {
    Unknown, Body, Detail, Uniform, Outer, Shoes, Gloves, Headwear, Overlay,
    Hair, FacialHair, Eyes, Lips
};
enum class Region : uint8_t { None, Head, Chest, LeftArm, RightArm, LeftLeg, RightLeg };
struct Hint {
    Role role = Role::Unknown;
    Region region = Region::None;
    uint8_t mask = 0;  // Matching native DMI orientations: S,N,E,W,SE,SW,NE,NW.
    uint32_t group = 0;
};
inline constexpr uint64_t ambiguousView = ~uint64_t(0);
namespace Catalog {
struct Entry {
    uint64_t hash;
    Hint hint;
};
// Tests of the compositor may run without game assets. A full build always generates this table;
// a missing catalogue never promotes an unknown mob to a human.
#if __has_include("character_layers.generated.h")
#include "character_layers.generated.h"
#else
inline constexpr uint64_t viewHashes[][4] = {{0,0,0,0}};
inline constexpr Entry entries[] = {{0,{}}};
inline constexpr uint64_t largeOverlay64[] = {0};
#endif
} // namespace Catalog

inline Hint classify(uint64_t hash, unsigned w, unsigned h) {
    if (!hash)
        return {};
    if (w == 64 && h == 64 && std::binary_search(std::begin(Catalog::largeOverlay64),
                                                std::end(Catalog::largeOverlay64), hash))
        return {Role::Overlay, Region::None, 0xff, 0};
    if (w != 32 || h != 32)
        return {};
    auto end = std::end(Catalog::entries);
    auto it = std::lower_bound(std::begin(Catalog::entries), end, hash,
                               [](const Catalog::Entry &a, uint64_t b) { return a.hash < b; });
    return it != end && it->hash == hash ? it->hint : Hint{};
}
// 0 = deliberately empty in that direction. Ambiguous = keep only the *observed* live art,
// e.g. the same front image belongs to two hairstyles with different side views.
inline uint64_t expectedViewHash(Hint hint, unsigned side) {
    if (!hint.group || hint.group >= std::size(Catalog::viewHashes) || side >= 4)
        return ambiguousView;
    return Catalog::viewHashes[hint.group][side];
}
// Must match asset_utils.fingerprint and the runtime texture hash: hidden RGB does not matter.
inline uint64_t fingerprint32(const unsigned char *rgba) {
    if (!rgba)
        return 0;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned i = 0; i < 32 * 32; ++i, rgba += 4)
        for (unsigned c = 0; c < 4; ++c) {
            unsigned char b = c == 3 || rgba[3] ? rgba[c] : 0;
            hash = (hash ^ b) * 1099511628211ull;
        }
    return hash;
}

// A few eye pixels can match several unrelated catalogue roles. When the caller
// has already positively identified a chest, retaining at most four native
// pixels verbatim as an unclassified detail is preferable to replacing a
// whole human with a card. This does not classify an actor or grant a garment
// slot. Never use for transformed, shifted or recolour-matrix layers.
inline bool tinyVisualDetail32(const unsigned char *rgba) {
    if (!rgba)
        return false;
    int xmin = 32, ymin = 32, xmax = -1, ymax = -1;
    unsigned count = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            if (!rgba[(y * 32 + x) * 4 + 3])
                continue;
            if (++count > 4)
                return false;
            xmin = std::min(xmin, x); ymin = std::min(ymin, y);
            xmax = std::max(xmax, x); ymax = std::max(ymax, y);
        }
    return count && xmax - xmin < 8 && ymax - ymin < 8;
}

// Do not enroll a live layer whose alpha matrix erased all of the *received*
// frame just because a different DMI side would have had visible colours.
inline bool visibleAfterMatrix32(const unsigned char *rgba, uint32_t tint, const float *matrix) {
    if (!rgba || !(tint >> 24) || !matrix)
        return false;
    for (unsigned i = 0; i < 32 * 32; ++i, rgba += 4) {
        float a = matrix[19];
        for (unsigned c = 0; c < 4; ++c)
            a += (rgba[c] / 255.f) * matrix[c * 4 + 3];
        if (std::isfinite(a) && std::clamp(a, 0.f, 1.f) * float(tint >> 24) >= .5f)
            return true;
    }
    return false;
}

inline constexpr unsigned cell = 32, width = cell * 4, height = cell * 7;
inline constexpr bool isFaceDetail(Role r) {
    return r == Role::FacialHair || r == Role::Eyes || r == Role::Lips;
}
inline constexpr bool isFlatDetail(Role r) {
    return r == Role::Detail || isFaceDetail(r);
}
inline constexpr int row(Role role) {
    switch (role) {
    case Role::Body: case Role::Detail:
    case Role::FacialHair: case Role::Eyes: case Role::Lips: return 0;
    case Role::Uniform: return 1;
    case Role::Outer: return 2;
    case Role::Shoes: return 3;
    case Role::Gloves: return 4;
    case Role::Headwear: return 5;
    case Role::Hair: return 6;
    default: return -1;
    }
}
inline constexpr unsigned bit(Role r) { return 1u << static_cast<unsigned>(r); }
inline constexpr unsigned bit(Region r) { return 1u << static_cast<unsigned>(r); }
inline constexpr bool eligible(unsigned regions) { return (regions & bit(Region::Chest)) != 0; }

struct Input {
    Hint hint; // Material class, not authorization to emit geometry.
    int x = 0, y = 0; // Relative to the 32x32 native body anchor, not the cropped composite.
    uint32_t tint = 0xffffffffu; // Native RGBA, R in low byte, not D3DCOLOR.
    const float *matrix = nullptr; // Optional 4x5 BYOND colour transform in column order.
};
struct Atlas {
    std::vector<unsigned char> rgba; // top-down, straight alpha, not BGRA or premultiplied
    unsigned roles = 0, regions = 0; // only parts with pixels after tint and matrix
};

// Native top-down, 32x32 bounds of the assembled visible hair, not the
// player's hairstyle identifier or an assumption about hair under a helmet.
// right/bottom are exclusive; sides uses bits S,N,E,W. All fields remain
// empty/zero when no hair survives composition and the native alpha test.
struct HairExtent {
    uint8_t sides = 0, top = 32, bottom = 0, left = 32, right = 0;
    // Separate front/back and side silhouettes avoid widening a compact
    // scalp to the full depth of an observed ponytail in a profile view.
    std::array<uint8_t,4> leftBySide{{32,32,32,32}}, rightBySide{};
    std::array<uint8_t,4> topBySide{{32,32,32,32}}, bottomBySide{};
};
inline HairExtent hairExtent(const Atlas &atlas) {
    HairExtent result;
    if (!(atlas.roles & bit(Role::Hair)) || atlas.rgba.size() != size_t(width) * height * 4)
        return result;
    const unsigned first = unsigned(row(Role::Hair)) * cell;
    for (unsigned side = 0; side < 4; ++side)
        for (unsigned y = 0; y < cell; ++y)
            for (unsigned x = 0; x < cell; ++x) {
                size_t offset = (size_t(first + y) * width + side * cell + x) * 4;
                if (atlas.rgba[offset+3] <= 8)
                    continue;
                result.sides |= uint8_t(1u << side);
                result.top = std::min(result.top, uint8_t(y));
                result.bottom = std::max(result.bottom, uint8_t(y+1));
                result.left = std::min(result.left, uint8_t(x));
                result.right = std::max(result.right, uint8_t(x+1));
                result.leftBySide[side] = std::min(result.leftBySide[side], uint8_t(x));
                result.rightBySide[side] = std::max(result.rightBySide[side], uint8_t(x+1));
                result.topBySide[side] = std::min(result.topBySide[side], uint8_t(y));
                result.bottomBySide[side] = std::max(result.bottomBySide[side], uint8_t(y+1));
            }
    return result;
}

// Resolve(index, side, rgba) returns true with nullptr for a known blank view (e.g. the
// reverse of a face detail), false on decoding failure. The pointer must span 4096 bytes until
// the next callback. Four cardinal columns belong to the actor; rotating the camera does not
// change the atlas. This is called on a cache miss, not on each draw, pick or camera turn.
template <class Resolve> bool buildAtlas(const std::vector<Input> &inputs, Resolve resolve, Atlas &out) {
    if (inputs.empty() || inputs.size() > 96)
        return false;
    unsigned candidates = 0;
    for (const Input &l : inputs) {
        if (row(l.hint.role) < 0 || l.x < -31 || l.y < -31 || l.x > 31 || l.y > 31 ||
            static_cast<unsigned>(l.hint.region) > static_cast<unsigned>(Region::RightLeg))
            return false;
        if (l.matrix)
            for (unsigned i = 0; i < 20; ++i)
                if (!std::isfinite(l.matrix[i]))
                    return false;
        if (l.hint.role == Role::Body && (l.tint >> 24) != 0)
            candidates |= bit(l.hint.region);
    }
    if (!eligible(candidates))
        return false;

    Atlas result;
    result.rgba.assign(size_t(width) * height * 4, 0);
    // Unmodelled cosmetic details (shirt markings, IDs, earrings) stay on the nearest
    // surface *already drawn at this texel* rather than disappearing behind an opaque shirt.
    std::array<uint8_t, width * cell> surface{};
    for (size_t i = 0; i < inputs.size(); ++i) {
        const Input &l = inputs[i];
        if ((l.tint >> 24) == 0)
            continue;
        const unsigned baseRow = static_cast<unsigned>(row(l.hint.role));
        bool visible = false;
        float tint[4];
        for (unsigned c = 0; c < 4; ++c)
            tint[c] = ((l.tint >> (8 * c)) & 255) / 255.f;
        for (unsigned side = 0; side < 4; ++side) {
            const unsigned char *image = nullptr;
            if (!resolve(i, side, image))
                return false;
            if (!image)
                continue;
            for (int y = 0; y < int(cell); ++y)
                for (int x = 0; x < int(cell); ++x) {
                    const unsigned char *src = image + (cell * y + x) * 4;
                    if (!src[3] && !l.matrix)
                        continue;
                    float in[4], color[4];
                    for (unsigned c = 0; c < 4; ++c)
                        in[c] = src[c] / 255.f;
                    for (unsigned c = 0; c < 4; ++c) {
                        float v = in[c];
                        if (l.matrix) {
                            v = l.matrix[16 + c];
                            for (unsigned j = 0; j < 4; ++j)
                                v += in[j] * l.matrix[j * 4 + c];
                            if (!std::isfinite(v))
                                return false;
                        }
                        color[c] = std::clamp(v, 0.f, 1.f) * tint[c];
                    }
                    const float alpha = color[3];
                    if (alpha * 255.f < .5f)
                        continue;
                    int px = x + l.x, py = y + l.y;
                    if (px < 0 || py < 0 || px >= int(cell) || py >= int(cell))
                        return false; // Never silently lose extended/transformed art.
                    const size_t offset = size_t(py) * width + side * cell + unsigned(px);
                    unsigned target = baseRow;
                    if (isFlatDetail(l.hint.role))
                        target = surface[offset];
                    else
                        surface[offset] = static_cast<uint8_t>(target);
                    // Hair is now on a separate enlarged shell. A later
                    // opaque native overlay (e.g. helmet) must occlude it at
                    // exactly the corresponding cardinal texel, rather than
                    // relying on approximate cap/helmet depth to hide it.
                    // Partial coverage is still blended by the renderer.
                    if (alpha * 255.f >= 254.5f) {
                        auto erase = [&](Role role) {
                            auto *hidden = result.rgba.data() +
                                (size_t(row(role)) * cell * width + offset) * 4;
                            std::fill_n(hidden, 4, uint8_t(0));
                        };
                        if (target != unsigned(row(Role::Hair)))
                            erase(Role::Hair);
                        // Back the separate helmet shell with the exact
                        // observed, tinted opaque helmet texel where the
                        // existing body was visible. Its approximate UVs
                        // can differ from the tapered face: don't let that
                        // expose a hidden eye/skin, or punch a head-shaped
                        // gap. Never add coverage in an empty body texel;
                        // open visors/partial-alpha native art remain intact.
                        if (l.hint.role == Role::Headwear) {
                            auto *backing = result.rgba.data() + offset * 4; // body row 0
                            if (backing[3] > 8)
                                for (unsigned c = 0; c < 4; ++c)
                                    backing[c] = static_cast<uint8_t>(color[c] * 255.f + .5f);
                        }
                    }
                    auto *dst = result.rgba.data() + (size_t(target) * cell * width + offset) * 4;
                    float oldAlpha = dst[3] / 255.f, newAlpha = alpha + oldAlpha * (1.f - alpha);
                    for (unsigned c = 0; c < 3; ++c) {
                        float channel = (color[c] * alpha + dst[c] / 255.f * oldAlpha * (1.f - alpha)) / newAlpha;
                        dst[c] = static_cast<unsigned char>(255.f * std::clamp(channel, 0.f, 1.f) + .5f);
                    }
                    dst[3] = static_cast<unsigned char>(std::clamp(newAlpha, 0.f, 1.f) * 255.f + .5f);
                    visible = true;
                }
        }
        if (visible) {
            result.roles |= bit(l.hint.role);
            if (l.hint.role == Role::Body)
                result.regions |= bit(l.hint.region);
        }
    }
    if (!eligible(result.regions))
        return false;
    if (result.roles & bit(Role::Hair)) {
        auto extent = hairExtent(result);
        if (!extent.sides)
            result.roles &= ~bit(Role::Hair);
        else if (!(result.regions & bit(Region::Head)))
            return false; // Don't reconstruct hair floating above a missing/hidden head.
    }
    out = std::move(result); // atomic replacement; a rejected candidate cannot corrupt a prior atlas.
    return true;
}
} // namespace CharacterLayers
