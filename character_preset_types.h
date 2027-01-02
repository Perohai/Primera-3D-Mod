// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>

namespace CharacterPresets {
// Geometry identity only, never an RGB palette or a hidden inventory slot.
// A cut is issued only after proving a complete observed source recipe;
// None preserves the existing exact native garment path.
enum class Cut : uint8_t {
    None, Tee, Shirt, Jacket, Labcoat, Trousers, Gloves, Boots, Uniform, Skirt, OversizedShoes, BalloonUniform, LinkedFootwear, DrapedCoat
};
} // namespace CharacterPresets
