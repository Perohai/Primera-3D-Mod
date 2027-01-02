// SPDX-License-Identifier: AGPL-3.0-only
#include "character_reason_details.h"
#include <cassert>
#include <cstdio>
using namespace CharacterReasonDetails;
static bool same(const TorsoEvidence &a,const TorsoEvidence &b) {
    return a.otherBody==b.otherBody && a.unknown32==b.unknown32 &&
        a.unknown32NonTiny==b.unknown32NonTiny && a.unknownOtherSize==b.unknownOtherSize &&
        a.missing==b.missing && a.matrixPresent==b.matrixPresent &&
        a.rgbTint==b.rgbTint && a.shifted==b.shifted && a.visibleCandidates==b.visibleCandidates &&
        a.classify()==b.classify() && a.singleVisibleCandidate()==b.singleVisibleCandidate();
}
int main() {
    unsigned cases=0;
    // All combinations of source metadata, even impossible role combinations;
    // verifies a disabled/invisible/failed receipt cannot manufacture evidence.
    for(unsigned b=0;b<1024;++b) {
        LayerMeta m{bool(b&1),bool(b&2),bool(b&4),bool(b&8),bool(b&16),bool(b&32),bool(b&64),bool(b&128),bool(b&256),bool(b&512)};
        TorsoEvidence e;
        const bool accepted=m.diffuseNonzero && m.textureDecoded && (m.sourceAlpha||m.matrixPresent);
        e.observe(m);
        assert(e.visibleCandidates==unsigned(accepted));
        assert(e.missing==(m.diffuseNonzero&&!m.textureDecoded));
        assert(e.otherBody==(accepted&&m.knownOtherBody));
        assert(e.unknown32==(accepted&&m.unknownRole&&m.size32));
        assert(e.unknown32NonTiny==(accepted&&m.unknownRole&&m.size32&&!m.tinyUnknown));
        assert(e.unknownOtherSize==(accepted&&m.unknownRole&&!m.size32));
        assert(e.matrixPresent==(accepted&&m.matrixPresent));
        assert(e.rgbTint==(accepted&&m.rgbTint));assert(e.shifted==(accepted&&m.shifted));
        assert(e.singleVisibleCandidate()==accepted);
        const auto expected=e.otherBody?(e.unknown32?TorsoClass::PartialBodyUnknown32:TorsoClass::PartialBodyNoUnknown32):
            (e.unknown32?TorsoClass::NoBodyUnknown32:TorsoClass::NoBodyNoUnknown32);
        assert(e.classify()==expected);
        e.observe(m);assert(e.visibleCandidates==(accepted?2:0));
        auto saturated=e;for(unsigned i=0;i<256;++i)e.observe(m);assert(same(e,saturated));++cases;
    }
    const LayerMeta limb{true,true,true,false,true,false,true,true,false,false};
    const LayerMeta tiny{true,true,true,false,false,true,true,true,false,true};
    const LayerMeta unknown{true,true,true,false,false,true,true,false,false,false};
    const LayerMeta absent{true,false,false,false,false,false,false,false,false,false};
    const LayerMeta invisible{false,true,true,true,true,true,true,true,true,false};
    TorsoEvidence bare;bare.observe(limb);bare.observe(tiny);assert(bare.classify()==TorsoClass::PartialBodyUnknown32&&!bare.unknown32NonTiny);
    TorsoEvidence transformed=bare;transformed.observe(unknown);assert(transformed.unknown32NonTiny&&transformed.visibleCandidates==2);
    auto unchanged=transformed;transformed.observe(invisible);assert(same(transformed,unchanged));
    TorsoEvidence flatten;flatten.observe(unknown);assert(flatten.classify()==TorsoClass::NoBodyUnknown32&&flatten.singleVisibleCandidate());
    TorsoEvidence omitted;omitted.observe(limb);assert(omitted.classify()==TorsoClass::PartialBodyNoUnknown32);
    TorsoEvidence missing;missing.observe(absent);assert(missing.missing&&missing.classify()==TorsoClass::NoBodyNoUnknown32&&!missing.visibleCandidates);
    // Matrix-only with nonzero diffuse can supply a candidate, but is not
    // called a final visible pixel; unknown dimensions counted separately.
    TorsoEvidence matrix;matrix.observe({true,true,false,true,false,true,false,true,true,false});assert(matrix.matrixPresent&&matrix.unknownOtherSize&&matrix.rgbTint&&matrix.shifted&&matrix.singleVisibleCandidate());
    std::puts("Character reason details: 1024 metadata combinations, saturated counts, four partitions and candidate/missing/tiny/matrix controls OK (aggregate CPU only)");
    assert(cases==1024);
}
