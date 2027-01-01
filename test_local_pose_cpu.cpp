// SPDX-License-Identifier: AGPL-3.0-only
// Render-independent check of the real local rig; no client, D3D, game art or server.
#include "check_local_character_pose.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

int main() {
    using namespace CharacterModel;
    try {
        // Run the same production-header geometry check as the Windows suite.
        checkLocalCharacterPose();
        using P=Part;
        constexpr Mask removed=bit(P::Head)|bit(P::Neck)|bit(P::Torso)|bit(P::UpperArmL)|bit(P::UpperArmR);
        for (Mask m=0;m<=allParts;++m)
            if (LocalCharacterPose::parts(m)!=(m&~removed))
                throw std::runtime_error("a source part was lost or invented");

        // In camera-aligned space +Y is forward. For a 24 px standing eye a
        // point is below the centre ray iff (eyeZ-z)cos(a)-y sin(a)>0,
        // where a is downward pitch. This is affine on each triangle, so
        // positive values at every vertex exclude the whole filled triangle
        // from the ray, independently of UVs, masking and projection rounding.
        constexpr float a=.70f, eyeZ=24.f;
        float min0=std::numeric_limits<float>::infinity(), min40=min0, radius=0;
        unsigned faces=0;
        const auto selected=LocalCharacterPose::parts(allParts);
        auto visit=[&](const Face &source) {
            ++faces;
            if (!(selected&bit(source.part))) throw std::runtime_error("hidden part emitted");
            for (const auto &p:LocalCharacterPose::face(source).p) {
                const float d0=eyeZ-p.z;
                const float d40=d0*std::cos(a)-p.y*std::sin(a);
                const float r=std::hypot(p.x,p.y);
                if (!std::isfinite(d0)||!std::isfinite(d40)||!std::isfinite(r))
                    throw std::runtime_error("non-finite geometry");
                min0=std::min(min0,d0); min40=std::min(min40,d40);
                radius=std::max(radius,r);
            }
        };
        emitBody(selected,visit);
        const auto skinFaces=faces;
        for (auto k:{CharacterClothing::Kind::Uniform,CharacterClothing::Kind::Outer,
                    CharacterClothing::Kind::Shoes,CharacterClothing::Kind::Gloves}) {
            auto prior=faces;
            CharacterClothing::emit(k,selected,visit);
            if (prior==faces) throw std::runtime_error("empty reference garment");
        }
        if (!skinFaces||min0<=0||min40<=0||radius>=16.f)
            throw std::runtime_error("reference rig crossed centre ray or centered tile edge");
        std::printf("PASS: %u masks, %u reference faces; centre clearances "
                    "%.3f / %.3f; centered tile margin %.3f px. CPU only.\n",
                    unsigned(allParts)+1,faces,double(min0),double(min40),double(16.f-radius));
    } catch (const std::exception &e) {
        std::fprintf(stderr,"FAIL: %s\n",e.what()); return 1;
    }
}
