// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "character_hair.h"
#include <array>
#include <cmath>

static void checkCharacterHair() {
    using namespace CharacterModel;
    using CharacterHair::Profile;
    unsigned count = 0;
    auto face = [&](const Face &f) {
        ++count;
        require(f.part == Part::Head, "hair mesh uses the head mask");
        for (unsigned j = 0; j < 4; ++j) {
            const auto &p = f.p[j];
            const auto &u = f.uv[j];
            require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z),
                    "hair geometry must be finite");
            require(u.u >= 0.f && u.u <= 1.f && u.v >= 0.f && u.v <= 1.f,
                    "hair UV escaped the directional cell");
        }
        const auto &a = f.p[0], &b = f.p[1], &d = f.p[3];
        const float ax = b.x-a.x, ay = b.y-a.y, az = b.z-a.z;
        const float bx = d.x-a.x, by = d.y-a.y, bz = d.z-a.z;
        const float nx = ay*bz-az*by, ny = az*bx-ax*bz, nz = ax*by-ay*bx;
        require(nx*nx+ny*ny+nz*nz > 1.e-8f, "degenerate hair face");
    };
    CharacterHair::emit(Profile{}, allParts, face);
    require(count == 0, "missing hair must not draw a shell");

    Profile bob{15, 2, 11, 11, 21, {11,11,11,11}, {20,20,21,21},
                {2,2,2,2}, {10,11,11,11}};
    CharacterHair::emit(bob, lowerBody, face);
    require(count == 0, "local head mask must hide hair");
    CharacterHair::emit(bob, allParts, face);
    require(count > 16 && count <= 67, "a short haircut must have bounded volumetric geometry");

    auto bounds = [&](const Profile &p) {
        std::array<float,4> b{999,-999,999,999}; // x min/max, y min, z min
        CharacterHair::emit(p, allParts, [&](const Face &f) {
            for (auto v : f.p) {
                b[0] = std::min(b[0], v.x);
                b[1] = std::max(b[1], v.x);
                b[2] = std::min(b[2], v.y);
                b[3] = std::min(b[3], v.z);
            }
        });
        return b;
    };
    const auto bare = bounds(bob);
    auto longHair = bob;
    longHair.bottom = 24;
    longHair.bottomBySide[1] = longHair.bottomBySide[2] = longHair.bottomBySide[3] = 24;
    require(bounds(longHair)[3] < bare[3]-5.f, "long hairstyle should reach below the head");
    auto tail = bob;
    tail.left = 8;
    tail.right = 24;
    tail.leftBySide[2] = 8; tail.rightBySide[3] = 24;
    auto stretched = bounds(tail);
    require(std::abs(stretched[0]-bare[0]) < 1e-5f &&
            std::abs(stretched[1]-bare[1]) < 1e-5f,
            "side-only ponytail must not widen the skull");
    require(stretched[2] < bare[2]-1.f, "profile hair extent must extend rear depth");

    auto absentSides = bob;
    absentSides.sides = 2; // only N artwork is present, no S roof
    unsigned sideFaces = 0;
    CharacterHair::emit(absentSides, allParts, [&](const Face &f) {
        ++sideFaces;
        require(atlasColumn(f.side) == 1u, "hair borrowed absent directional art");
    });
    require(sideFaces > 0, "present rear hair should draw");

    Profile one{1, 1, 2, 15, 16, {15,32,32,32}, {16,0,0,0},
                {1,32,32,32}, {2,0,0,0}};
    count = 0;
    CharacterHair::emit(one, allParts, face);
    require(count > 0, "one-pixel tuft should be a valid bounded cutout");
}
