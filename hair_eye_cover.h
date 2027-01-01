// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>
#include <algorithm>
#if __has_include("hair_eye_cover.generated.h")
#include "hair_eye_cover.generated.h"
#else
namespace HairEyeCover::Catalog { inline constexpr uint64_t rows[][6] = {{0,0,0,0,0,0}};
inline constexpr uint64_t heldFaceClear[] = {0}; }
#endif
namespace HairEyeCover {
struct Proof { bool valid=false; uint16_t left=0,right=0; uint8_t face=0; };
// All globally matching source groups for these exact pinned raw held
// aliases are head-band clear. Runtime still verifies unshifted art,
// actual renderer alternates and native alpha. No alternative identity.
inline bool provenHeldHeadClear(uint64_t hash,unsigned w,unsigned h) {
    if(!hash||w!=32||h!=32)return false;
    const auto *begin=Catalog::heldFaceClear;
    return std::binary_search(begin,begin+sizeof(Catalog::heldFaceClear)/sizeof(uint64_t),hash);
}
// Source role/regular body/native anchor and alpha-affecting transform must
// additionally be verified by the caller. No hair choice or hidden iris.
inline Proof find(uint64_t hash,unsigned w,unsigned h,unsigned nativeSide,unsigned targetSide) {
    if(!hash||w!=32||h!=32||(nativeSide!=2&&nativeSide!=3)||
            (targetSide!=0&&targetSide!=2&&targetSide!=3))return {};
    const auto* begin=Catalog::rows;
    const auto* end=begin+sizeof(Catalog::rows)/sizeof(Catalog::rows[0]);
    const auto* row=std::lower_bound(begin,end,hash,[](const auto& value,uint64_t key){return value[0]<key;});
    for(;row!=end&&(*row)[0]==hash;++row)if((*row)[1]==nativeSide&&(*row)[2]==targetSide)
        return {true,uint16_t((*row)[3]),uint16_t((*row)[4]),uint8_t((*row)[5])};
    return {};
}
} // namespace HairEyeCover
