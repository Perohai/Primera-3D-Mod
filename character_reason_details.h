// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

// Optional aggregate-only diagnostics. Receive only flags computed from
// already-decoded source-layer metadata, never pixels, hashes, identifiers,
// coordinates, matrices, or transforms. Candidates are not final visible
// pixels after compositing; a matrix can change source alpha.
namespace CharacterReasonDetails {
enum class TorsoClass : unsigned char {
    PartialBodyUnknown32, PartialBodyNoUnknown32,
    NoBodyUnknown32, NoBodyNoUnknown32, Count
};
struct LayerMeta {
    bool diffuseNonzero = false;
    bool textureDecoded = false;
    bool sourceAlpha = false;
    bool matrixPresent = false;
    bool knownOtherBody = false;
    bool unknownRole = false;
    bool size32 = false;
    bool rgbTint = false;
    bool shifted = false;
    bool tinyUnknown = false;
};
struct TorsoEvidence {
    bool otherBody = false;
    bool unknown32 = false;
    bool unknown32NonTiny = false;
    bool unknownOtherSize = false;
    bool missing = false;
    bool matrixPresent = false;
    bool rgbTint = false;
    bool shifted = false;
    unsigned char visibleCandidates = 0; // 2 means at least two.

    constexpr void observe(const LayerMeta &m) {
        // A zero diffuse-alpha receipt is not a diagnostic candidate.
        if (!m.diffuseNonzero) return;
        // Decode absence is a distinct overlap, not a visible-source count.
        if (!m.textureDecoded) { missing = true; return; }
        if (!m.sourceAlpha && !m.matrixPresent) return;
        if (visibleCandidates < 2) ++visibleCandidates;
        otherBody |= m.knownOtherBody;
        unknown32 |= m.unknownRole && m.size32;
        unknown32NonTiny |= m.unknownRole && m.size32 && !m.tinyUnknown;
        unknownOtherSize |= m.unknownRole && !m.size32;
        matrixPresent |= m.matrixPresent;
        rgbTint |= m.rgbTint;
        shifted |= m.shifted;
    }
    constexpr TorsoClass classify() const {
        if (otherBody) return unknown32 ? TorsoClass::PartialBodyUnknown32 : TorsoClass::PartialBodyNoUnknown32;
        return unknown32 ? TorsoClass::NoBodyUnknown32 : TorsoClass::NoBodyNoUnknown32;
    }
    constexpr bool singleVisibleCandidate() const { return visibleCandidates == 1; }
};
}
