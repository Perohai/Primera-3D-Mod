// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace DirectionalViews {
// Layout written by compile_views.py. A mask can cover multiple directions
// when (for example) two sides of a piece of clothing look identical.
#pragma pack(push, 1)
struct Hint {
    uint64_t hash;
    uint32_t group;
    uint16_t width, height;
    uint8_t dirs, mask;
    uint16_t reserved;
};
#pragma pack(pop)
static_assert(sizeof(Hint) == 20);
constexpr unsigned original = ~0u;
constexpr uint16_t singleArt = 1; // positive-only DMI1 marker; legacy reserved bytes are zero

struct Index {
    const Hint *hints = nullptr;
    unsigned count = 0;
    const unsigned char *data = nullptr;
    unsigned size = 0;

    Index() {
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&original), &module))
            return;
        auto res = FindResourceW(module, MAKEINTRESOURCEW(301), MAKEINTRESOURCEW(10));
        if (!res)
            return;
        auto bytes = SizeofResource(module, res);
        auto start = static_cast<const unsigned char *>(LockResource(LoadResource(module, res)));
        if (!start || bytes < 8 || memcmp(start, "DMI1", 4))
            return;
        unsigned n;
        memcpy(&n, start + 4, 4);
        if (n > (bytes - 8) / sizeof(Hint))
            return;
        hints = reinterpret_cast<const Hint *>(start + 8);
        count = n;
        data = start + 8 + count * sizeof(Hint);
        size = bytes - 8 - count * sizeof(Hint);
    }
    const Hint *find(uint64_t hash, unsigned w, unsigned h) const {
        if (!count)
            return nullptr;
        auto end = hints + count;
        auto it = std::lower_bound(hints, end, hash, [](const Hint &a, uint64_t b) { return a.hash < b; });
        for (; it != end && it->hash == hash; ++it)
            if (it->width == w && it->height == h && it->reserved == 0 &&
                (it->dirs == 4 || it->dirs == 8) &&
                it->group <= size && it->dirs * 4u <= size - it->group)
                return it;
        return nullptr;
    }
    // A positive source-art marker, NOT the absence of a directional hint.
    // The compiler vetoes exact hashes used by any directional/unknown state,
    // including a mixed-dir animation's identical phase. Reject malformed or
    // duplicate exact entries defensively, and never treat a legacy zero flag
    // as evidence that an object can face the viewer.
    bool single(uint64_t hash, unsigned w, unsigned h) const {
        if (!count || size < 4 || !w || !h)
            return false;
        auto end = hints + count;
        auto it = std::lower_bound(hints, end, hash, [](const Hint &a, uint64_t b) { return a.hash < b; });
        bool proven = false;
        for (; it != end && it->hash == hash; ++it) {
            if (it->width != w || it->height != h)
                continue;
            if (proven || it->reserved != singleArt || it->dirs || it->mask || it->group)
                return false;
            proven = true;
        }
        return proven;
    }
    unsigned offset(const Hint &hint, unsigned direction) const {
        unsigned result;
        memcpy(&result, data + hint.group + direction * 4, 4);
        return result;
    }
    bool decode(unsigned at, unsigned pixels, std::vector<unsigned char> &out) const {
        if (!at || at > size || size - at < 4)
            return false;
        unsigned length;
        memcpy(&length, data + at, 4);
        at += 4;
        if (length > size - at || length % 5)
            return false;
        out.resize(size_t(pixels) * 4);
        unsigned dest = 0;
        for (unsigned end = at + length; at < end; at += 5) {
            unsigned n = data[at];
            if (n > pixels - dest)
                return false;
            for (unsigned j = 0; j < n; ++j)
                memcpy(out.data() + (dest++ * 4), data + at + 1, 4);
        }
        return dest == pixels;
    }
};

inline const Index &index() {
    static const Index views;
    return views;
}

// Camera position relative to the actor, in clockwise map coordinates (+Y south).
// A change in camera yaw alone must not make the actor turn to face the viewer.
struct Observer {
    int quarter, eighth;
    Observer(float dx, float dy) {
        float turns = std::atan2(dx, dy) / 1.570796327f;
        quarter = int(std::lround(turns)) * 2;
        eighth = int(std::lround(turns * 2));
    }
    unsigned select(const Hint &hint, unsigned sharedMask) const {
        // BYOND order: S N E W SE SW NE NW. Convert to 45-degree steps from S.
        constexpr int steps[] = {0, 4, 2, 6, 1, 7, 3, 5};
        constexpr int frame[] = {0, 4, 2, 6, 1, 7, 3, 5};
        int turn = hint.dirs == 8 ? eighth : quarter;
        if (!turn)
            return original;
        unsigned mask = hint.mask & sharedMask;
        if (!mask)
            mask = hint.mask;
        unsigned selected = original;
        for (unsigned d = 0; d < hint.dirs; ++d) {
            if (!(mask & (1u << d)))
                continue;
            unsigned target = frame[(steps[d] - turn + 8) % 8];
            unsigned next = index().offset(hint, target);
            if (next == index().offset(hint, d) || (selected != original && next != selected))
                return original;
            selected = next;
        }
        return selected;
    }
};
} // namespace DirectionalViews
