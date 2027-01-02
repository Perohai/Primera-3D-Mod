// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "character_reason_details.h"
#include <array>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <iterator>

// Optional aggregate evidence only. Never stores texture keys, actor ids,
// coordinates, source pixels, paths, or a per-actor history.
namespace CharacterReasonReport {
enum class Gate : uint8_t {
    None, UnknownTinyTransform, UnknownShift, UnknownFacing, UnknownKind, UnknownNoMatch,
    PresetIncompatible, PresetAmbiguous, PresetIncomplete, PresetNoMatch, PresetAlternate,
    PresetAtlas, PresetBody, PresetProfile,
    ShellCardinal, ShellAlternate, ShellProfile, Count
};
struct Failure {
    Gate gate=Gate::None;
    bool matrix=false, rgbTint=false, nativeOnly=false;
};
inline constexpr unsigned lineLimit=120;
inline constexpr uint64_t byteLimit=60*1024;
inline constexpr bool fits(uint64_t existing,size_t next,unsigned lines) {
    return lines<lineLimit && existing<=byteLimit && next<=byteLimit-existing;
}
struct Counts {
    // Four mutually-exclusive torso categories, then overlapping metadata flags.
    std::array<unsigned,4> torso{};
    unsigned torsoSingle=0,torsoMultiple=0,torsoUnknownNonTiny=0,torsoOtherSize=0,
        torsoMissing=0,torsoMatrix=0,torsoTint=0,torsoShift=0;
    std::array<unsigned,static_cast<unsigned>(Gate::Count)> gate{};
    unsigned unknownOther=0,presetOther=0,shellOther=0,unknownMatrix=0,unknownTint=0,unknownNativeOnly=0;
    void countTorso(const CharacterReasonDetails::TorsoEvidence& e) {
        ++torso[static_cast<unsigned>(e.classify())];
        torsoSingle+=e.visibleCandidates==1;torsoMultiple+=e.visibleCandidates>=2;
        torsoUnknownNonTiny+=e.unknown32NonTiny;torsoOtherSize+=e.unknownOtherSize;
        torsoMissing+=e.missing;torsoMatrix+=e.matrixPresent;torsoTint+=e.rgbTint;torsoShift+=e.shifted;
    }
    void countUnknown(Failure f) {
        const unsigned n=static_cast<unsigned>(f.gate);
        if(n>=static_cast<unsigned>(Gate::UnknownTinyTransform)&&n<=static_cast<unsigned>(Gate::UnknownNoMatch))++gate[n];else ++unknownOther;
        unknownMatrix+=f.matrix;unknownTint+=f.rgbTint;unknownNativeOnly+=f.nativeOnly;
    }
    void countPreset(Failure f) {
        const unsigned n=static_cast<unsigned>(f.gate);
        if(n>=static_cast<unsigned>(Gate::PresetIncompatible)&&n<=static_cast<unsigned>(Gate::PresetProfile))++gate[n];else ++presetOther;
    }
    void countShell(Failure f) {
        const unsigned n=static_cast<unsigned>(f.gate);
        if(n>=static_cast<unsigned>(Gate::ShellCardinal)&&n<=static_cast<unsigned>(Gate::ShellProfile))++gate[n];else ++shellOther;
    }
    // Append fixed numeric fields to the original report prefix. Return false
    // before any file write if the complete line would exceed the buffer.
    bool append(char* line,size_t capacity,size_t& used) const {
        auto field=[&](const char* name,unsigned n) {
            if(used>=capacity)return false;
            const int bytes=std::snprintf(line+used,capacity-used," %s=%u",name,n);
            if(bytes<0||size_t(bytes)>=capacity-used)return false;
            used+=size_t(bytes);return true;
        };
        constexpr const char* torsoKeys[]={"nt_partial_unknown32","nt_partial_no_unknown32","nt_no_body_unknown32","nt_no_body_no_unknown32"};
        constexpr const char* gateKeys[]={"unused","ua_tiny_transform","ua_shift","ua_facing","ua_kind","ua_no_preset_match",
            "pp_incompatible","pp_ambiguous","pp_incomplete","pp_no_match","pp_alternate","pp_atlas","pp_body","pp_profile",
            "es_cardinal","es_alternate","es_profile"};
        static_assert(std::size(gateKeys)==static_cast<unsigned>(Gate::Count));
        if(!field("detail_v",1))return false;
        for(unsigned i=0;i<torso.size();++i)if(!field(torsoKeys[i],torso[i]))return false;
        for(unsigned i=1;i<gate.size();++i)if(!field(gateKeys[i],gate[i]))return false;
        return field("nt_single_candidate",torsoSingle)&&field("nt_multi_candidate",torsoMultiple)&&
            field("nt_unknown_non_tiny32",torsoUnknownNonTiny)&&field("nt_unknown_other_size",torsoOtherSize)&&
            field("nt_missing_texture",torsoMissing)&&field("nt_matrix",torsoMatrix)&&field("nt_rgb_tint",torsoTint)&&field("nt_shift",torsoShift)&&
            field("ua_other",unknownOther)&&field("pp_other",presetOther)&&field("es_other",shellOther)&&
            field("ua_matrix",unknownMatrix)&&field("ua_rgb_tint",unknownTint)&&field("ua_native_only",unknownNativeOnly);
    }
};
}
