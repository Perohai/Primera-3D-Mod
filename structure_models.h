// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace StructureModels {
// MDL1 is emitted by compile_structures.py. Positions are in 1/64 pixel units.
#pragma pack(push, 1)
struct Hint {
    uint64_t hash;
    uint32_t first;
    uint16_t count, width, height;
    uint8_t facing, kind, flags, priority;
    uint16_t turnable;
};
struct Face {
    int16_t corners[4][3];
    uint16_t u0, v0, u1, v1;
    uint8_t shade, opacity;
};
#pragma pack(pop)
static_assert(sizeof(Hint) == 24 && sizeof(Face) == 34);
constexpr unsigned wall = 1, open = 2, glazing = 4, tall = 8, machine = 16;
constexpr unsigned door = 32, windoor = 64, firelock = 128;
constexpr unsigned counterMachine = 56, floorDevice = 57, mounted = 58, stairs = 38;
constexpr unsigned colouredMachine = 59, decoration = 67, portableItem = 68;

struct Library {
    const Hint *hints = nullptr;
    const Face *faces = nullptr;
    unsigned count = 0, total = 0;
    void load(const void *memory, unsigned bytes) {
        auto data = static_cast<const unsigned char *>(memory);
        if (!data || bytes < 12 || memcmp(data, "MDL1", 4))
            return;
        unsigned n, size;
        memcpy(&n, data + 4, 4);
        memcpy(&size, data + 8, 4);
        if (n > (bytes - 12) / sizeof(Hint))
            return;
        auto remaining = bytes - 12 - n * sizeof(Hint);
        if (size != remaining / sizeof(Face) || remaining % sizeof(Face))
            return;
        hints = reinterpret_cast<const Hint *>(data + 12);
        faces = reinterpret_cast<const Face *>(hints + n);
        count = n;
        total = size;
    }
    const Hint *find(uint64_t hash, unsigned width, unsigned height) const {
        if (!count)
            return nullptr;
        auto end = hints + count;
        auto it = std::lower_bound(hints, end, hash, [](const Hint &h, uint64_t key) { return h.hash < key; });
        for (; it != end && it->hash == hash; ++it)
            if (it->width == width && it->height == height && it->count && it->first <= total &&
                it->count <= total - it->first && it->facing <= 8)
                return it;
        return nullptr;
    }
};

inline const Library &library() {
    static const Library models = [] {
        Library lib;
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&wall), &module)) {
            auto res = FindResourceW(module, MAKEINTRESOURCEW(302), MAKEINTRESOURCEW(10));
            if (res)
                lib.load(LockResource(LoadResource(module, res)), SizeofResource(module, res));
        }
        return lib;
    }();
    return models;
}
inline bool object(unsigned cidType, int plane, unsigned kind = 0) {
    return cidType == 2 && ((plane >= -4 && plane <= -2) || (plane >= 4 && plane <= 6) ||
                            (plane == -6 && (kind == stairs || kind == floorDevice)));
}

inline bool prefer(const Hint *candidate, const Hint *current) {
    if (!candidate)
        return false;
    if (!current || candidate->priority != current->priority)
        return !current || candidate->priority > current->priority;
    // In Primera an open locker is a base body plus a separate *_open layer.
    return (candidate->flags & open) && !(current->flags & open);
}
} // namespace StructureModels
