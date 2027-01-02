// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>

namespace BeakerFrames {
// Pinned Primera 756b2da chemical.dmi: the registered open cups below
// receive a separate *_lid layer when closed (cups/_cup.dm::update_overlays).
// Their existing 3D mesh has an aperture. Even a same-size canvas cannot
// represent a covering lid/unknown attachment; preserve received native art.
constexpr bool needsStandalone(uint64_t hash) {
    switch (hash) {
    case 0xc9050f8bc2b9be8aull: // beaker
    case 0xe8dca2e28674a390ull: // beakerlarge
    case 0x802ebee7841b30f7ull: // beakerwhite
        return true;
    default: return false;
    }
}
}
