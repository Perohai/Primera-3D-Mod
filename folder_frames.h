// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>
#include <cstddef>
#include <unordered_map>
#include <unordered_set>

namespace FolderFrames {
// Only whole, uncomposited world appearances can use the thin folder cover.
// These are the five pinned source fingerprints in folder_meshes.py (tested).
constexpr bool body(uint64_t hash) {
    switch (hash) {
    case 0xc75bc4ad682e9eeaull: // folder
    case 0x7fac218ebb68ac83ull: // folder_red
    case 0x6b56c19cfd86be2eull: // folder_blue
    case 0x97ee72c91627864full: // folder_white
    case 0x96e4fc38b6b1abadull: // folder_yellow
        return true;
    default: return false;
    }
}
// Inspect only a received visual scene. A non-drawing parent can survive as
// an anchor; an attached drawable can instead have its own (or no) Cid.
// No per-item scan over the world: collect the candidates once, then the
// visible owners/ancestors. No table-coordinate guesses or DMI reads here.
template<class Scene, class Identity, class Body = decltype(&body)>
inline std::unordered_set<uint64_t> keepStandalone(Scene &sprites, unsigned portableKind, Identity id, Body standalone = &body) {
    struct Candidate { std::size_t first; bool reject; };
    std::unordered_map<uint64_t,Candidate> candidates;
    auto isTarget = [&](const auto &s) {
        return s.model && s.kind == portableKind && standalone(s.model->hash);
    };
    for (std::size_t i=0; i<sprites.size(); ++i) {
        const auto &s=sprites[i];
        if (!isTarget(s) || !(s.color>>24)) continue;
        auto found=candidates.emplace(id(s.data), Candidate{i,false});
        if (!found.second) found.first->second.reject=true;
    }
    if (candidates.empty()) return {};
    auto mark = [&](uint64_t owner, std::size_t index) {
        auto at=candidates.find(owner);
        if (at!=candidates.end() && at->second.first!=index) at->second.reject=true;
    };
    for (std::size_t i=0; i<sprites.size(); ++i) {
        const auto &s=sprites[i];
        if (!(s.color>>24)) continue;
        mark(id(s.data),i);
        if (s.anchor.icon && s.anchor.icon!=s.data) mark(id(s.anchor.icon),i);
        for (int j=s.parent; j>=0; j=sprites[j].parent) {
            const auto &ancestor=sprites[j];
            mark(id(ancestor.data),i);
            if (ancestor.anchor.icon && ancestor.anchor.icon!=ancestor.data)
                mark(id(ancestor.anchor.icon),i);
        }
    }
    std::unordered_set<uint64_t> rejected;
    for (const auto &c:candidates)
        if (c.second.reject) rejected.insert(c.first);
    // A second already-registered portable (wrench, cell, etc.) must not
    // become the UV owner of the same ambiguous canvas after the standalone
    // model is removed. Other Cids and real non-portable owners stay intact.
    if (!rejected.empty()) for (auto &s:sprites) {
        if (s.kind==portableKind && rejected.count(id(s.data))) {
            s.kind=s.axis=0;
            s.model=nullptr;
        }
    }
    return rejected;
}

}
