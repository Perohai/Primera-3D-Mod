// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace CharacterFallback {
// A rejected model-enabled mob's main body group already has a complete
// native aggregate. Independently replaying directional layers can drop an
// unreceived far limb, choose another alias's garment or expose a wrong eye.
// Preserve the received aggregate rather than trying to turn a failed model.
// F9-off comparisons, non-body groups, objects and successful models retain
// their existing behavior. Special strict refusals remain native as before.
inline constexpr bool cameraComposite(bool changed, bool hasModel,
        bool modelsEnabled, bool mobBodyGroup, bool strictFallback) {
    return changed && !hasModel && !strictFallback &&
        !(modelsEnabled && mobBodyGroup);
}
}
