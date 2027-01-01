// SPDX-License-Identifier: AGPL-3.0-only
#include "hair_eye_cover.h"
#include <cassert>
#include <cstdio>
int main(){
    using HairEyeCover::find;
    const auto longest=find(0x3a9f3ee71c89b313ull,32,32,3,0);
    assert(longest.valid && longest.left==0xdf && longest.right==5 && longest.face==0);
    assert((longest.left&16) && !(longest.right&16));
    const auto side=find(0x3a9f3ee71c89b313ull,32,32,3,2);
    assert(side.valid && side.left==0xdf && side.right==0 && side.face==1);
    const auto clear=find(0xbc1fc9b8bd4a98c1ull,32,32,2,0);
    assert(clear.valid && clear.left==0 && clear.right==0 && clear.face==0);
    assert(!find(0xbc1fc9b8bd4a98c1ull,32,32,3,0).valid);
    assert(!find(0xbc1fc9b8bd4a98c1ull,32,32,2,1).valid);
    assert(!find(0xbc1fc9b8bd4a98c1ull,64,32,2,0).valid);
    assert(!find(0x12345678ull,32,32,2,0).valid);
    std::puts("Hair eye cover lookup: exact cardinal, 9-bit eye union and feature flags; unknown/size/rear rejected.");
}
