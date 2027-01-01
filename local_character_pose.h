// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_model.h"

// First-person presentation only. This is a visual stance of the player's
// existing model; never change the scene camera, native position, physics,
// other actors, texture source, material UVs or original click identity.
namespace LocalCharacterPose {
using CharacterModel::Mask;
using CharacterModel::Part;
using CharacterModel::Point;
using CharacterModel::Face;
using CharacterModel::bit;
constexpr Mask arms = bit(Part::ForearmL)|bit(Part::ForearmR)|
                      bit(Part::HandL)|bit(Part::HandR);
constexpr Mask visible = CharacterModel::lowerBody|arms;

constexpr Mask parts(Mask observed) {
    return observed&visible; // no limb or equipment evidence invented
}
constexpr Point point(Part part,Point p) {
    if (!(visible&bit(part))) return p;
    // The camera stays at the same 24px eye. A local-only affine y shear
    // puts the waist/upper sleeve behind the view and the boots ahead.
    // Applied to both skin and clothing, it preserves planes, closed
    // convex pieces, connected joints, UVs, floor height and texture fit.
    p.y+=7.5f-p.z-((arms&bit(part))?.5f:0.f);
    return p;
}
constexpr Face face(Face f) {
    for (auto &p:f.p) p=point(f.part,p);
    return f;
}
} // namespace LocalCharacterPose
