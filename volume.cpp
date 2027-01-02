// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 TheSameEli
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <vector>
#include <deque>
#include <array>
#include <optional>
#include "volume.h"
#include "byond_abi.h"
#include "env_path.h"
#include "lighting_shader.h"
#include "first_person.h"
#include "directional_views.h"
#include "structure_models.h"
#include "folder_frames.h"
#include "beaker_lid_frames.h"
#include "decorative_stairs.h"
#include "vent_plan_frames.h"
#include "character_model.h"
#include "local_character_pose.h"
#include "character_clothing.h"
#include "character_backpack.h"
#include "character_headset.h"
#include "character_mask.h"
#include "character_hair.h"
#include "character_layers.h"
#include "character_fallback.h"
#include "hair_eye_cover.h"
#include "character_presets.h"
#include "character_reason_report.h"
#include "character_headwear_neutral.h"
#include "geometry.generated.h"
#include "metal.generated.h"
#include "space.generated.h"
#include "lava.generated.h"

namespace {
constexpr unsigned stride = ByondAbi::mapIconStride;
constexpr int planeRange = 107; // layers.dm: 57 - (-50)
static int planeOffset(int plane) {
    return int(std::floor((57.f - plane) / planeRange));
}
static int truePlane(int plane) {
    return plane + planeOffset(plane) * planeRange;
}
static int currentLevel = 0;
template <class T> T field(const void *p, unsigned offset) {
    return *reinterpret_cast<const T *>(static_cast<const unsigned char *>(p) + offset);
}
struct Vertex {
    float x, y, z, rhw;
    DWORD color;
    float u, v;
    float lu = 0, lv = 0;
    float cx = 0, cy = 0, cz = 0;
    bool cameraVertex = false;
};
constexpr DWORD fvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2;
struct Texture {
    IDirect3DTexture9 *gpu = nullptr;
    unsigned w = 0, h = 0, checked = ~0u;
    uint64_t hash = 0;
    unsigned char kind = 0, axis = 0;
    const DirectionalViews::Hint *directions = nullptr;
    bool singleDirectionArt = false; // Positive resource evidence, not absence of a direction hint.
    bool nativeOnlyCharacterOverlay = false; // Exact known ambiguous control layer; no guessed alternate.
    CharacterLayers::Hint characterHint = {};
    bool hasSourceAlpha = false, tinyCharacterDetail = false;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    float textX = 0, textY = 0;
    std::vector<unsigned char> alpha, rgba, nativeArt;
    // Native plan pixels outside a fixed floor relief's source silhouette.
    // Only populated for actual compound art; cached with its native hash.
    std::vector<std::array<uint16_t,4>> floorPlanRects;
    uint64_t floorPlanHash = ~0ull;
    uint64_t seatHash = ~0ull;
    unsigned seatAxis = 0;
    float seatUV[4] = {0, 0, 1, 1};
    // Directional chair artwork: the other facing frames (S, N, E, W) of
    // the same DMI state, embedded by compile_geometry.py. directionFrame
    // marks a texture built from that embedded pixel pool.
    Texture *views[4] = {};
    bool directionFrame = false;
    uint64_t bodyHash = ~0ull;
    float bodyU = .1f, bodyV = .1f;
    const StructureModels::Hint *model = nullptr;
};
static std::unordered_map<unsigned, Texture> directionTextures;
// Neutral casing colour sampled from opaque artwork, used for the plain
// back of models that have no drawn back view.
static void bodyTexel(Texture &t) {
    if (t.bodyHash == t.hash)
        return;
    t.bodyHash = t.hash;
    t.bodyU = t.bodyV = .1f;
    if (t.rgba.size() != size_t(t.w) * t.h * 4)
        return;
    int best = 1000;
    for (unsigned y = 0; y < t.h; ++y)
        for (unsigned x = 0; x < t.w; ++x) {
            auto color = &t.rgba[(y * t.w + x) * 4];
            if (color[3] < 240)
                continue;
            int low = std::min({int(color[0]), int(color[1]), int(color[2])}),
                high = std::max({int(color[0]), int(color[1]), int(color[2])});
            int score = (high - low) * 5 + std::abs(high - 64);
            if (score < best) {
                best = score;
                t.bodyU = (x + .5f) / t.w;
                t.bodyV = (y + .5f) / t.h;
            }
        }
}
static Texture *embeddedDirectionTexture(IDirect3DDevice9 *device, unsigned offset) {
    if (offset == 0xffffffffu)
        return nullptr;
    auto &t = directionTextures[offset];
    if (t.gpu)
        return &t;
    constexpr unsigned size = 32;
    const unsigned char *rgba = directionPixels + offset;
    t.w = t.h = size;
    t.rgba.assign(rgba, rgba + size * size * 4);
    t.alpha.resize(size * size);
    t.kind = 51;
    t.directionFrame = true;
    if (FAILED(device->CreateTexture(size, size, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t.gpu, nullptr)))
        return nullptr;
    D3DLOCKED_RECT lock = {};
    if (FAILED(t.gpu->LockRect(0, &lock, nullptr, 0))) {
        t.gpu->Release();
        t.gpu = nullptr;
        return nullptr;
    }
    for (unsigned y = 0; y < size; ++y)
        for (unsigned x = 0; x < size; ++x) {
            unsigned j = (y * size + x) * 4;
            auto out = reinterpret_cast<unsigned char *>(lock.pBits) + y * lock.Pitch + x * 4;
            out[0] = rgba[j + 2];
            out[1] = rgba[j + 1];
            out[2] = rgba[j];
            out[3] = rgba[j + 3];
            t.alpha[y * size + x] = rgba[j + 3];
        }
    t.gpu->UnlockRect(0);
    return &t;
}
// Picks the direction frame (S, N, E, W) that shows the side looking at the
// player. Rotating the world so the viewer stands due south turns the
// model's facing by the same angle; snapping to the nearest of four
// directions yields the frame, while the model itself keeps its direction.
static int directionViewIndex(int facing, float eyeX, float eyeY, float cx, float cy) {
    static constexpr float angles[4] = {1.570796327f, -1.570796327f, 0.f, 3.141592654f};
    if (facing < 0 || facing > 3)
        facing = 0;
    float view = std::atan2(eyeY - cy, eyeX - cx);
    float apparent = angles[facing] + (angles[0] - view);
    int best = 0;
    float bestCos = -2.f;
    for (int i = 0; i < 4; ++i) {
        float c = std::cos(apparent - angles[i]);
        if (c > bestCos) {
            bestCos = c;
            best = i;
        }
    }
    return best;
}
// The E/W sofa art is a narrow longitudinal strip, not a front elevation.
// Cache an opaque fabric rectangle, preferring its longitudinal span; this
// excludes transparent margins and the armrest overlays on end sections.
static void seatFabric(Texture &t, unsigned axis) {
    if (t.seatHash == t.hash && t.seatAxis == axis)
        return;
    t.seatHash = t.hash;
    t.seatAxis = axis;
    t.seatUV[0] = t.seatUV[1] = 0;
    t.seatUV[2] = t.seatUV[3] = 1;
    if (t.alpha.size() != size_t(t.w) * t.h || !t.w || !t.h)
        return;
    double best = 0;
    std::vector<bool> solid(t.w);
    for (unsigned top = 0; top < t.h; ++top) {
        std::fill(solid.begin(), solid.end(), true);
        for (unsigned bottom = top; bottom < t.h; ++bottom) {
            for (unsigned x = 0; x < t.w; ++x)
                solid[x] = solid[x] && t.alpha[bottom * t.w + x] >= 240;
            unsigned start = 0;
            for (unsigned x = 0; x <= t.w; ++x) {
                if (x < t.w && solid[x])
                    continue;
                unsigned width = x - start, height = bottom - top + 1, length = axis >= 3 ? height : width;
                double score = double(width) * height * length * length;
                if (score > best) {
                    best = score;
                    t.seatUV[0] = (start + .5f) / t.w;
                    t.seatUV[1] = (top + .5f) / t.h;
                    t.seatUV[2] = (x - .5f) / t.w;
                    t.seatUV[3] = (bottom + .5f) / t.h;
                }
                start = x + 1;
            }
        }
    }
}
// A mob can have a non-drawing parent with several shifted children. The
// parent's native location and layer survive changes to the composite bounds.
struct AtomAnchor {
    const unsigned char *icon = nullptr;
    float x = 0, y = 0;
    float sizeAt(unsigned offset) const {
        auto size = field<uint16_t>(icon, offset);
        return size ? float(size) : 32.f;
    }
    float width() const { return sizeAt(4); }
    float height() const { return sizeAt(6); }
    float cx() const { return x + width() * .5f; }
    float cy() const { return y + height() * .5f; }
};
// One immutable upload per current character appearance, shared by all its body
// and garment faces. Opaque-texel hits always use the original mob's Cid.
enum class CharacterResult : unsigned {
    Model, Disabled, ViewerAmbiguous, OtherPlane, NoChest, Anchor, Pose, LayerLimit,
    MissingTexture, Matrix, Structural, Dimensions, Alpha, Offset, UnknownArt, Facing, Atlas, Upload, CacheLimit,
    Bounds, ExactShell, PresetProof, GarmentView, Count
};
struct CharacterAppearance {
    Texture texture, extras;
    CharacterHair::Profile hairProfile{};
    std::array<CharacterClothing::Profile,7> garmentProfiles{};
    // Standalone worn accessory shell; never painted onto skin/garment.
    std::vector<CharacterModel::Face> backpackFaces, headsetFaces, maskFaces;
    bool maskCompatibleRear=false;
    bool headsetLeft=false, headsetReceipt=false;
    uint8_t backpackVariantApproxSides=0;
    bool backpackReceipt=false, backpackApproxCaps=false, backpackPaintedWalls=false;
    CharacterModel::EyeSource eyeNegative = CharacterModel::EyeSource::None,
                              eyePositive = CharacterModel::EyeSource::None;
    CharacterLayers::NativeIris neutralEye = CharacterLayers::NativeIris::None;
    std::array<uint8_t,4> detailedEyeSides{};
    unsigned noseSides=0,mouthSides=0; // positively uncovered artistic base face
    unsigned roles = 0, regions = 0, checked = 0, presetRoles = 0;
    std::array<unsigned,4> approximateColorRoles{}, borrowedGarmentRoles{}, approximateOpacityRoles{};
    uint64_t sourceHash = 0;
    bool ready = false, tested = false, hasExtras = false;
    CharacterResult result = CharacterResult::Atlas;
    CharacterReasonReport::Failure reportFailure{}; // cached rejection subtype only
    unsigned facing = 0;
};
struct Sprite {
    const unsigned char *data;
    float x, y;
    int plane;
    unsigned order;
    DWORD color;
    int parent;
    unsigned char kind = 0, axis = 0;
    float supportZ = 0;
    AtomAnchor anchor = {};
    Texture *appearance = nullptr;
    int level = 0;
    float doorX = 0, doorY = 0, doorW = 0, doorH = 0;
    Texture *spaceMask = nullptr;
    unsigned char seatJoins = 0;
    bool lying = false, unsupportedCharacterTransform = false;
    float lyingTurn = 0;
    unsigned char panelEdge = 0;
    bool quarterTurn = false;
    bool emissive = false, windowDoor = false, lava = false, rock = false, doorOpen = false,
         doubleDoor = false;
    float doorOffset = 0, visualOffsetX = 0, visualOffsetY = 0;
    float stairBase = 0, stairScale = 1;
    unsigned viewOffset = DirectionalViews::original;
    Texture *viewAppearance = nullptr;
    const StructureModels::Hint *model = nullptr;
    float modelX = 0, modelY = 0;
    unsigned char mech = 0; // 1 empty, 2 occupied, 3 occupied Clarke
    bool griddle = false, barSign = false, shutter = false;
    float cookingX = 0, cookingY = 0, cookingSize = 0;
    bool stove = false, stairMarker = false, flight = false;
    CharacterAppearance *character = nullptr;
    bool facePlayerEligible = false; // Complete native appearance and topology allow it.
    bool floorPlanExtras = false; // Exact visible compound pixels outside the owner's floor relief.
    struct {
        float x = 0, y = 0, rightX = 0, rightY = 0, size = 0;
        float lean = 0;
        bool modelAllowed = false; // Ordinary floor/table slots only; containers use native art.
    } slot = {};
};
struct PixelPoint {
    int16_t x, y;
};
using ScreenEdge = PixelPoint *(__thiscall *)(void *, PixelPoint *, const void *);
static ScreenEdge screenEdge;
static void *graphicsWindow;
struct Batch {
    Texture *texture;
    std::vector<Vertex> vertices;
    bool surface = false, unlit = false;
    int level = 0;
    Texture *spaceMask = nullptr;
    bool emissive = false, lava = false;
};
static IDirect3DDevice9 *cachedDevice;
static IDirect3DPixelShader9 *firstPersonLightingShader = nullptr;
struct DirectLight {
    IDirect3DTexture9 *gpu = nullptr;
    float uv[4] = {1, 1, 0, 0};
};
static DirectLight directLight(void *driver, const unsigned char *buffer, unsigned roots, unsigned width,
                               unsigned height, int level) {
    using Lookup = void *(__thiscall *)(void *, const char *);
    auto lookup = reinterpret_cast<Lookup>(
        reinterpret_cast<unsigned char *>(GetModuleHandleW(L"byondwin.dll")) + ByondAbi::lookupTexture);
    for (unsigned i = 0; i < roots; ++i) {
        auto icon = buffer + i * stride;
        if (field<int16_t>(icon, 0x24) != 22 - planeRange * level ||
            !(field<unsigned char>(icon, 0x28) & 0x80))
            continue;
        auto name = field<const char *>(icon, 0x38);
        if (!name)
            continue;
        auto plate = lookup(driver, name);
        if (!plate)
            continue;
        auto gpu = field<IDirect3DTexture9 *>(plate, 0x2c);
        if (!gpu)
            continue;
        D3DSURFACE_DESC desc;
        if (FAILED(gpu->GetLevelDesc(0, &desc)))
            continue;
        gpu->AddRef();
        return {gpu,
                {float(width) / desc.Width, float(height) / desc.Height,
                 -float(field<int>(plate, 4)) / desc.Width, -float(field<int>(plate, 8)) / desc.Height}};
    }
    return {};
}

static bool prepareFirstPersonLighting(IDirect3DDevice9 *device) {
    if (firstPersonLightingShader)
        return true;
    const char *source = lightingShaderSource;
    ID3DBlob *shader = nullptr;
    ID3DBlob *errors = nullptr;
    HRESULT result = D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, "main", "ps_2_0",
                                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &shader, &errors);
    if (SUCCEEDED(result))
        result = device->CreatePixelShader(static_cast<const DWORD *>(shader->GetBufferPointer()),
                                           &firstPersonLightingShader);
    if (shader)
        shader->Release();
    if (errors)
        errors->Release();
    return SUCCEEDED(result);
}
static std::unordered_map<uint64_t, Texture> textures;
struct Footprint {
    float x, y;
    unsigned char kind, axis;
    int level = 0;
    float w = 32, h = 32;
    unsigned char panelEdge = 0;
};
static std::vector<Footprint> footprints;
// DMI order S, N, E, W. Use the very same perimeter for the glass
// and its rolling shutters, including L-shaped and multi-tile runs.
constexpr int edgeX[] = {0, 0, 1, -1}, edgeY[] = {1, -1, 0, 0};
constexpr unsigned char plasticFlaps = 64;
static unsigned windowEdges(const Sprite &s) {
    float x = s.doorW ? s.doorX : s.x, y = s.doorW ? s.doorY : s.y;
    unsigned sides = 15, thin = 0;
    bool cell = s.kind == 6;
    for (const auto &f : footprints) {
        if (s.level != f.level || (f.kind != 6 && f.kind != 5 && f.kind != 2))
            continue;
        float dx = f.x - x, dy = f.y - y;
        if (std::abs(dx) < 1 && std::abs(dy) < 1) {
            cell |= f.kind == 6;
            if (f.kind == 2 && f.panelEdge >= 1 && f.panelEdge <= 4)
                thin |= 1u << (f.panelEdge - 1);
        } else if (f.kind != 2) {
            if (std::abs(dx) < 1 && std::abs(std::abs(dy) - 32) < 1)
                sides &= ~(dy > 0 ? 1u : 2u);
            if (std::abs(dy) < 1 && std::abs(std::abs(dx) - 32) < 1)
                sides &= ~(dx > 0 ? 4u : 8u);
        }
    }
    if (!cell)
        return thin;
    if (s.shutter) {
        if (sides == 15)
            return s.axis == 2 ? 12 : 3;
        // Leave the end cap of a straight run glazed.
        if ((sides & 3) == 3)
            return 3;
        if ((sides & 12) == 12)
            return 12;
    }
    return sides;
}
static std::vector<const Sprite *> seating;
struct DoorAxis {
    unsigned char axis = 1, confidence = 0;
};
static std::unordered_map<uint64_t, DoorAxis> doorAxes;

// Directionless airlocks have one sprite in every direction. Only the two
// adjacent supports on each axis are relevant, never the camera bounds.
static void resolveDoorAxis(Sprite &s) {
    uint64_t cid = field<uint64_t>(s.data, 0xc);
    DoorAxis choice;
    if (s.axis) {
        choice = {s.axis, 10};
    } else {
        int side[4] = {};
        for (const auto &f : footprints) {
            if (f.level != s.level || (f.kind != 5 && f.kind != 6 && f.kind != 2 && f.kind != 1))
                continue;
            float dx = f.x - (s.doorW ? s.doorX : s.x), dy = f.y - (s.doorW ? s.doorY : s.y);
            if (std::abs(dx) < 1 && std::abs(dy) < 1 && f.kind == 1 && (f.axis == 1 || f.axis == 2)) {
                choice = {f.axis, 9};
                break;
            }
            int index = -1;
            if (std::abs(dy) < 1 && std::abs(std::abs(dx)-32) < 1)
                index = dx < 0 ? 0 : 1;
            if (std::abs(dx) < 1 && std::abs(std::abs(dy)-32) < 1)
                index = dy < 0 ? 2 : 3;
            if (index >= 0)
                side[index] = std::max(side[index], f.kind == 1 ? 1 : 3);
        }
        if (!choice.confidence) {
            int x = side[0]+side[1], y = side[2]+side[3];
            choice.axis = y > x ? 2 : 1;
            choice.confidence = x == y ? 0 : static_cast<unsigned char>(std::max(x,y));
        }
    }
    // Primera can reuse a vis_overlay for several plastic curtains.
    if (cid && s.kind != plasticFlaps && field<uint32_t>(s.data, 0xc) == 2 && s.plane == -4) {
        auto &saved = doorAxes[cid];
        if (choice.confidence == 10 || choice.confidence > saved.confidence)
            saved = choice;
        choice = saved;
    }
    s.axis = choice.axis;
}
struct Light {
    const Sprite *sprite;
    Texture *texture;
};
static std::vector<Light> lights;
static unsigned lightWidth, lightHeight;
static std::vector<std::array<float, 3>> lightMap;
static IDirect3DTexture9 *lightingTexture = nullptr;
static std::unordered_map<int, IDirect3DTexture9 *> levelLighting;
static std::unordered_map<int, IDirect3DTexture9 *> levelSurfaceLighting;
constexpr float lightLift = .24f;
static float adjustedLight(float channel, float lift) {
    float c = std::clamp(channel, 0.f, 1.f);
    return c + lift * c * (1.f - c);
}
static bool uploadLighting(IDirect3DDevice9 *device, float lift) {
    D3DSURFACE_DESC desc = {};
    if (lightingTexture)
        lightingTexture->GetLevelDesc(0, &desc);
    if (desc.Width != lightWidth || desc.Height != lightHeight) {
        if (lightingTexture) {
            lightingTexture->Release();
            lightingTexture = nullptr;
        }
        if (FAILED(device->CreateTexture(lightWidth, lightHeight, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                         &lightingTexture, nullptr)))
            return false;
    }
    D3DLOCKED_RECT lock = {};
    if (FAILED(lightingTexture->LockRect(0, &lock, nullptr, 0)))
        return false;
    for (unsigned y = 0; y < lightHeight; ++y) {
        auto row = reinterpret_cast<DWORD *>(static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch);
        for (unsigned x = 0; x < lightWidth; ++x) {
            auto rgb = lightMap[size_t(y) * lightWidth + x];
            row[x] = 0xff000000 | (DWORD(adjustedLight(rgb[0], lift) * 255) << 16) |
                     (DWORD(adjustedLight(rgb[1], lift) * 255) << 8) |
                     DWORD(adjustedLight(rgb[2], lift) * 255);
        }
    }
    lightingTexture->UnlockRect(0);
    return true;
}
static void buildLightMap(unsigned width, unsigned height, int level) {
    lightWidth = width;
    lightHeight = height;
    lightMap.assign(size_t(width) * height, {1, 1, 1});
    for (auto &light : lights) {
        auto &s = *light.sprite;
        auto &t = *light.texture;
        if (s.level != level)
            continue;
        // Airlock floor reflections are baked for the native flat view.
        // They must not become floating horizontal strips on rotated doors.
        if (s.plane == 11 && t.kind == 1)
            continue;
        unsigned firstX = unsigned(std::clamp(-int(s.x), 0, int(t.w))),
                 firstY = unsigned(std::clamp(-int(s.y), 0, int(t.h)));
        unsigned endX = unsigned(std::clamp(int(width) - int(s.x), 0, int(t.w))),
                 endY = unsigned(std::clamp(int(height) - int(s.y), 0, int(t.h)));
        for (unsigned y = firstY; y < endY; ++y)
            for (unsigned x = firstX; x < endX; ++x) {
                int px = int(s.x) + x, py = int(s.y) + y;
                if (px < 0 || py < 0 || px >= int(width) || py >= int(height))
                    continue;
                auto &rgb = lightMap[size_t(py) * width + px];
                auto source = t.rgba.data() + (y * t.w + x) * 4;
                float input[4] = {source[0] / 255.f, source[1] / 255.f, source[2] / 255.f, source[3] / 255.f};
                float value[3] = {input[0], input[1], input[2]};
                auto matrix = field<const float *>(s.data, 0xa4);
                if (matrix)
                    for (int c = 0; c < 3; ++c) {
                        value[c] = matrix[16 + c];
                        for (int j = 0; j < 4; ++j)
                            value[c] += input[j] * matrix[j * 4 + c];
                    }
                for (int c = 0; c < 3; ++c) {
                    float v = std::clamp(value[c] * ((s.color >> (c * 8)) & 255) / 255.f, 0.f, 1.f);
                    if (s.plane == 10)
                        rgb[c] = v;
                    else
                        rgb[c] = std::min(1.f, rgb[c] + v * input[3]);
                }
            }
    }
}
static bool nativeLightMap(void *driver, IDirect3DDevice9 *device, const unsigned char *buffer,
                           unsigned roots, unsigned width, unsigned height, int level) {
    using Lookup = void *(__thiscall *)(void *, const char *);
    auto lookup = reinterpret_cast<Lookup>(
        reinterpret_cast<unsigned char *>(GetModuleHandleW(L"byondwin.dll")) + ByondAbi::lookupTexture);
    const char *name = nullptr;
    for (unsigned i = 0; i < roots; ++i) {
        auto icon = buffer + i * stride;
        if (field<int16_t>(icon, 0x24) == 22 - planeRange * level &&
            (field<unsigned char>(icon, 0x28) & 0x80)) {
            name = field<const char *>(icon, 0x38);
            break;
        }
    }
    if (!name)
        return false;
    auto plate = lookup(driver, name);
    if (!plate)
        return false;
    auto gpu = field<IDirect3DTexture9 *>(plate, 0x2c);
    if (!gpu)
        return false;
    D3DSURFACE_DESC desc;
    if (FAILED(gpu->GetLevelDesc(0, &desc)))
        return false;
    IDirect3DSurface9 *source = nullptr, *copy = nullptr;
    if (FAILED(gpu->GetSurfaceLevel(0, &source)))
        return false;
    HRESULT result = device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                                         D3DPOOL_SYSTEMMEM, &copy, nullptr);
    if (SUCCEEDED(result))
        result = device->GetRenderTargetData(source, copy);
    D3DLOCKED_RECT lock = {};
    if (SUCCEEDED(result))
        result = copy->LockRect(&lock, nullptr, D3DLOCK_READONLY);
    if (SUCCEEDED(result)) {
        lightWidth = width;
        lightHeight = height;
        lightMap.assign(size_t(width) * height, {1, 1, 1});
        int left = field<int>(plate, 4), top = field<int>(plate, 8);
        for (unsigned y = 0; y < height; ++y)
            for (unsigned x = 0; x < width; ++x) {
                int sx = int(x) - left, sy = int(y) - top;
                if (sx < 0 || sy < 0 || sx >= int(desc.Width) || sy >= int(desc.Height))
                    continue;
                auto pixel = static_cast<const unsigned char *>(lock.pBits) + sy * lock.Pitch + sx * 4;
                float alpha = pixel[3] / 255.f;
                auto &rgb = lightMap[size_t(y) * width + x];
                // Render targets already contain premultiplied RGB. Applying alpha
                // again darkens partial light / emissive pixels a second time.
                for (int c = 0; c < 3; ++c)
                    rgb[c] = std::min(1.f, 1.f - alpha + pixel[2 - c] / 255.f);
            }
        copy->UnlockRect();
    }
    if (copy)
        copy->Release();
    source->Release();
    return SUCCEEDED(result);
}
static bool savedFrame;
static unsigned frames;
static HANDLE diagnostic = INVALID_HANDLE_VALUE;
static DWORD tinted(DWORD rgba, float shade) {
    unsigned r = unsigned((rgba & 255) * shade), g = unsigned(((rgba >> 8) & 255) * shade),
             b = unsigned(((rgba >> 16) & 255) * shade);
    return (rgba & 0xff000000) | (r << 16) | (g << 8) | b;
}
constexpr float thinGlassOpacity = .15f, cellGlassOpacity = .09f, grilleOpacity = .24f;
static DWORD withOpacity(DWORD color, float opacity) {
    return (color & 0x00ffffff) | (DWORD((color >> 24) * opacity) << 24);
}
static DWORD multiply(DWORD a, DWORD b) {
    DWORD result = 0;
    for (unsigned s = 0; s < 32; s += 8)
        result |= (((a >> s) & 255) * ((b >> s) & 255) / 255) << s;
    return result;
}
static uint64_t alphaFingerprint(const unsigned char *rgba, unsigned width, unsigned height) {
    if (width > 255 || height > 255)
        return 0;
    uint64_t hash = 14695981039346656037ull;
    hash = (hash ^ width) * 1099511628211ull;
    hash = (hash ^ height) * 1099511628211ull;
    for (unsigned i = 0; i < width * height; ++i)
        hash = (hash ^ rgba[i * 4 + 3]) * 1099511628211ull;
    return hash;
}
static const GeometryHint *benchGeometry(const unsigned char *rgba, unsigned width, unsigned height) {
    auto hash = alphaFingerprint(rgba,width,height);
    auto hint = std::lower_bound(std::begin(benchShapeHints), std::end(benchShapeHints), hash,
                                 [](const GeometryHint &a, uint64_t b) { return a.hash < b; });
    return hint != std::end(benchShapeHints) && hint->hash == hash ? hint : nullptr;
}
static Texture *texture(IDirect3DDevice9 *device, void *icons, NativePixels pixels, unsigned image) {
    if (image >= 65535)
        return nullptr;
    // The same image can occur on hundreds of tiles, then again on the minimap.
    // Fetch native pixels once per frame, including for animated images.
    auto key = (uint64_t(reinterpret_cast<uintptr_t>(icons)) << 32) | image;
    auto found = textures.find(key);
    if (found != textures.end() && found->second.checked == frames)
        return found->second.gpu ? &found->second : nullptr;
    auto pix = static_cast<const uint32_t *>(pixels(icons, image));
    if (!pix || !pix[0] || !pix[1] || !pix[2] || pix[1] > 1024 || pix[2] > 1024 || pix[3] != pix[1] * pix[2])
        return nullptr;
    auto &t = found == textures.end() ? textures[key] : found->second;
    t.checked = frames;
    auto rgba = reinterpret_cast<const unsigned char *>(pix[0]);
    // PixBits usually repeats unchanged artwork. CRT compares whole words /
    // vectors; bytewise 64-bit FNV on x86 is much slower, especially for light
    // sheets. Keep the original fingerprint only for changed bitmap content.
    if (t.gpu && t.w == pix[1] && t.h == pix[2] && t.rgba.size() == size_t(pix[3]) * 4 &&
        memcmp(t.nativeArt.empty() ? t.rgba.data() : t.nativeArt.data(), rgba, t.rgba.size()) == 0)
        return &t;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned j = 0; j < pix[3] * 4; ++j) {
        unsigned char byte = ((j & 3) != 3 && !rgba[(j & ~3u) + 3]) ? 0 : rgba[j];
        hash = (hash ^ byte) * 1099511628211ull;
    }
    if (t.gpu && t.hash == hash && t.w == pix[1] && t.h == pix[2])
        return &t;
    if (t.gpu)
        t.gpu->Release();
    t.gpu = nullptr;
    t.nativeArt.clear();
    t.w = pix[1];
    t.h = pix[2];
    t.hash = hash;
    t.directions = DirectionalViews::index().find(hash, t.w, t.h);
    t.singleDirectionArt = DirectionalViews::index().single(hash, t.w, t.h);
    t.characterHint = CharacterLayers::classify(hash, t.w, t.h);
    t.nativeOnlyCharacterOverlay = CharacterLayers::nativeOnlyOverlay(hash,t.w,t.h);
    t.hasSourceAlpha = false;
    t.tinyCharacterDetail = t.w == 32 && t.h == 32 && t.characterHint.role == CharacterLayers::Role::Unknown &&
                            CharacterLayers::tinyVisualDetail32(rgba);
    t.model = StructureModels::library().find(hash, t.w, t.h);
    if (!t.model && t.w == 32 && t.h == 32) {
        auto recoloured = StructureModels::library().find(alphaFingerprint(rgba,32,32),32,32);
        if (recoloured && recoloured->kind == StructureModels::colouredMachine)
            t.model = recoloured;
    }
    t.kind = 0;
    t.axis = 0;
    for (auto &view : t.views)
        view = nullptr;
    auto hint = std::lower_bound(std::begin(geometryHints), std::end(geometryHints), hash,
                                 [](const GeometryHint &a, uint64_t b) { return a.hash < b; });
    if (hint != std::end(geometryHints) && hint->hash == hash) {
        t.kind = hint->kind;
        t.axis = hint->axis;
    } else if (auto bench = benchGeometry(rgba, t.w, t.h)) {
        t.kind = bench->kind;
        t.axis = bench->axis;
    }
    if (t.kind == 25 || t.kind == 45 || t.kind == 14 || t.kind == 36 || t.kind == 52 || t.kind == 63) {
        auto front = std::lower_bound(std::begin(computerFrontHints), std::end(computerFrontHints), hash,
                                      [](const ComputerFrontHint &a, uint64_t b) { return a.hash < b; });
        if (front != std::end(computerFrontHints) && front->hash == hash) {
            t.nativeArt.assign(rgba, rgba + pix[3] * 4);
            rgba = computerFrontPixels + front->offset;
        } else
            t.nativeArt.clear();
    }
    if (t.kind == 9 || t.kind == 51) {
        auto dir = std::lower_bound(std::begin(directionHints), std::end(directionHints), hash,
                                    [](const DirectionHint &a, uint64_t b) { return a.hash < b; });
        if (dir != std::end(directionHints) && dir->hash == hash)
            for (int view = 0; view < 4; ++view)
                t.views[view] = embeddedDirectionTexture(device, directionFrameOffsets[dir->group * 4 + view]);
    }
    if (FAILED(device->CreateTexture(t.w, t.h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t.gpu, nullptr)))
        return nullptr;
    D3DLOCKED_RECT lock = {};
    if (FAILED(t.gpu->LockRect(0, &lock, nullptr, 0))) {
        t.gpu->Release();
        t.gpu = nullptr;
        return nullptr;
    }
    t.alpha.resize(t.w * t.h);
    t.rgba.assign(rgba, rgba + t.w * t.h * 4);
    for (unsigned y = 0; y < t.h; ++y)
        for (unsigned x = 0; x < t.w; ++x) {
            unsigned j = (y * t.w + x) * 4;
            auto out = reinterpret_cast<unsigned char *>(lock.pBits) + y * lock.Pitch + x * 4;
            out[0] = rgba[j + 2];
            out[1] = rgba[j + 1];
            out[2] = rgba[j];
            out[3] = t.kind == 37 && rgba[j + 3] > 8 ? 255 : rgba[j + 3];
            t.alpha[y * t.w + x] = rgba[j + 3];
            t.hasSourceAlpha |= rgba[j + 3] != 0;
        }
    t.gpu->UnlockRect(0);
    return &t;
}
static std::unordered_map<uint64_t, Texture> appearances;
static std::unordered_map<uint64_t, Texture> viewAppearances;
// Cids change as the player explores the map. Only active composites need
// to keep their CPU buffers and managed D3D textures in the 32-bit client.
static void trimAppearances(std::unordered_map<uint64_t, Texture> &cache) {
    for (auto it = cache.begin(); it != cache.end();) {
        auto &t = it->second;
        if (frames - t.checked < 600) {
            ++it;
            continue;
        }
        if (t.gpu)
            t.gpu->Release();
        it = cache.erase(it);
    }
}
static uint64_t mixHash(uint64_t hash, uint64_t value) {
    return (hash ^ value) * 1099511628211ull;
}
static constexpr unsigned characterAtlasWidth = CharacterLayers::width, characterAtlasHeight = CharacterLayers::height;
static std::unordered_map<uint64_t, CharacterAppearance> characterAppearances;
static CharacterClothing::PresetMeshCache characterGarmentMeshes;
// Raw-source-only cache for eligible unknown on-body images. The small
// solver is never called in the per-frame draw path or for ordinary objects.
// Copy the exact source alongside its fingerprint; even a hash collision
// cannot authorize a different visible recipe. Value results avoid dangling
// pointers if many different recolours appear in the same scene.
struct CharacterPresetMemo {
    std::array<unsigned char,32*32*4> rgba{};
    CharacterPresets::Match match{};
    unsigned checked = 0;
};
static std::unordered_map<uint64_t,CharacterPresetMemo> characterPresetMemo;
static CharacterPresets::Match characterPreset(const Texture &t) {
    if (t.w != 32 || t.h != 32 || t.rgba.size() != 32*32*4) return {};
    auto it = characterPresetMemo.find(t.hash);
    if (it != characterPresetMemo.end() &&
            std::equal(t.rgba.begin(),t.rgba.end(),it->second.rgba.begin())) {
        it->second.checked = frames;
        return it->second.match;
    }
    const auto matched = CharacterPresets::match(t.rgba.data(), t.w, t.h);
    if (it == characterPresetMemo.end()) {
        if (characterPresetMemo.size() >= 128) {
            auto old = characterPresetMemo.begin();
            for (auto p = characterPresetMemo.begin(); p != characterPresetMemo.end(); ++p)
                if (frames - p->second.checked > frames - old->second.checked) old = p;
            characterPresetMemo.erase(old);
        }
        it = characterPresetMemo.try_emplace(t.hash).first;
    }
    auto &entry = it->second;
    std::copy(t.rgba.begin(),t.rgba.end(),entry.rgba.begin());
    entry.match = matched;
    entry.checked = frames;
    return matched;
}

// Optional aggregate diagnosis only. No Cids, coordinates, hashes, image
// data or player names are written. One bounded report per explicit path.
struct CharacterReport {
    wchar_t path[MAX_PATH]{};
    bool enabled = false;
    CharacterReport() {
        const DWORD n = GetEnvironmentVariableW(L"PRIMERA_CHARACTER_REPORT", path, MAX_PATH);
        if (!n || n >= MAX_PATH || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/'))
            return; // Only explicit local absolute paths, not a share or automatic destination.
        wchar_t root[] = {path[0], L':', L'\\', 0};
        const unsigned type = GetDriveTypeW(root);
        enabled = type == DRIVE_FIXED || type == DRIVE_REMOVABLE;
    }
    unsigned counts[unsigned(CharacterResult::Count)]{};
    CharacterReasonReport::Counts reasonDetails;
    unsigned lines = 0, presetModels = 0, approximateColorModels = 0, borrowedGarmentModels = 0,
             neutralEyeModels = 0, approximateOpacityModels = 0;
    unsigned backpackModels=0,backpackApproxVariantModels=0,backpackApproxCapModels=0,backpackFlatModels=0;
    void record(CharacterResult result,bool preset = false,bool approximateColor = false,bool borrowedGarment = false,
                bool neutralEye = false, const CharacterReasonDetails::TorsoEvidence *torso = nullptr,
                const CharacterReasonReport::Failure *failure = nullptr,bool approximateOpacity=false,
                bool backpack=false,bool backpackVariantApprox=false,bool backpackCapApprox=false,
                bool backpackFlat=false) {
        if (enabled) {
            ++counts[unsigned(result)];
            if (result == CharacterResult::NoChest) reasonDetails.countTorso(torso?*torso:CharacterReasonDetails::TorsoEvidence{});
            else if (result == CharacterResult::UnknownArt) reasonDetails.countUnknown(failure?*failure:CharacterReasonReport::Failure{});
            else if (result == CharacterResult::PresetProof) reasonDetails.countPreset(failure?*failure:CharacterReasonReport::Failure{});
            else if (result == CharacterResult::ExactShell) reasonDetails.countShell(failure?*failure:CharacterReasonReport::Failure{});
            if (result == CharacterResult::Model && preset) ++presetModels;
            if (result == CharacterResult::Model && approximateColor) ++approximateColorModels;
            if (result == CharacterResult::Model && approximateOpacity) ++approximateOpacityModels;
            if (result == CharacterResult::Model && borrowedGarment) ++borrowedGarmentModels;
            if (result == CharacterResult::Model && neutralEye) ++neutralEyeModels;
            if(result==CharacterResult::Model&&backpack)++backpackModels;
            if(result==CharacterResult::Model&&backpackVariantApprox)++backpackApproxVariantModels;
            if(result==CharacterResult::Model&&backpackCapApprox)++backpackApproxCapModels;
            if(result==CharacterResult::Model&&backpackFlat)++backpackFlatModels;
        }
    }
    void flush() {
        if (!enabled)
            return;
        if (lines >= CharacterReasonReport::lineLimit) {
            enabled = false;
            return;
        }
        HANDLE file = CreateFileW(path, FILE_APPEND_DATA | FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                  nullptr, lines ? OPEN_EXISTING : CREATE_NEW, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            enabled = false;
            return;
        }
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart >= 60 * 1024) {
            CloseHandle(file);
            enabled = false;
            return;
        }
        constexpr const char *names[] = {
            "model","disabled","viewer_ambiguous","other_plane","no_known_torso","anchor","pose","layer_limit",
            "missing_pixels","matrix","structural","dimensions","alpha","offset","unknown_art","facing",
            "atlas","upload","cache_limit","bounds","exact_shell","preset_proof","garment_view"
        };
        static_assert(std::size(names) == unsigned(CharacterResult::Count));
        char line[4096]{};
        size_t used = size_t(sprintf_s(line, "character_group_samples frame=%u", frames));
        for (unsigned j = 0; j < unsigned(CharacterResult::Count); ++j)
            used += size_t(sprintf_s(line + used, sizeof(line)-used, " %s=%u", names[j], counts[j]));
        used += size_t(sprintf_s(line + used,sizeof(line)-used," preset_models=%u approximate_color_models=%u borrowed_garment_models=%u neutral_eye_models=%u approximate_opacity_models=%u",
                                 presetModels,approximateColorModels,borrowedGarmentModels,neutralEyeModels,approximateOpacityModels));
        used += size_t(sprintf_s(line + used,sizeof(line)-used,
            " backpack_models=%u backpack_approx_variant_models=%u backpack_approx_cap_models=%u backpack_flat_models=%u",
            backpackModels,backpackApproxVariantModels,backpackApproxCapModels,backpackFlatModels));
        if (!reasonDetails.append(line,sizeof(line),used) || used+2>sizeof(line) ||
                size.QuadPart<0 || !CharacterReasonReport::fits(uint64_t(size.QuadPart),used+2,lines)) {
            CloseHandle(file);
            enabled = false;
            return;
        }
        DWORD written = 0;
        line[used++] = '\r';
        line[used++] = '\n';
        const BOOL ok = WriteFile(file, line, DWORD(used), &written, nullptr);
        CloseHandle(file);
        enabled = ok && written == used;
        ++lines;
        presetModels = approximateColorModels = borrowedGarmentModels = neutralEyeModels = approximateOpacityModels = 0;
        backpackModels=backpackApproxVariantModels=backpackApproxCapModels=backpackFlatModels=0;
        std::fill(std::begin(counts), std::end(counts), 0u);
        reasonDetails = {};
    }
};
static CharacterReport &characterReport() {
    static CharacterReport report;
    return report;
}

static void releaseCharacter(CharacterAppearance &c) {
    for (Texture *t : {&c.texture, &c.extras})
        if (t->gpu) {
            t->gpu->Release();
            t->gpu = nullptr;
        }
}
static void trimCharacters(bool all) {
    if (all) characterPresetMemo.clear();
    for (auto it = characterAppearances.begin(); it != characterAppearances.end();) {
        if (!all && frames - it->second.checked < 180) {
            ++it;
            continue;
        }
        releaseCharacter(it->second);
        it = characterAppearances.erase(it);
    }
}
static bool canonicalEyeAtAnchor(const Sprite &s,const Texture &t,const AtomAnchor &anchor) {
    using namespace CharacterLayers;
    return anchor.icon && s.x == anchor.x && s.y == anchor.y && t.w == 32 && t.h == 32 &&
           t.hasSourceAlpha && nativeEyeMask(t.hash) &&
           (t.characterHint.role == Role::Unknown || isFlatDetail(t.characterHint.role));
}
static bool nativeCharacterEye(const Sprite &s,const Texture &t,const AtomAnchor &anchor,unsigned bodyFacing) {
    // All recognised human body source masks on the pinned corpus identify
    // one cardinal direction. The two profile eye hashes are also known
    // speech-kind pixels; do not mistake a real observed iris for a
    // floating speech overlay, nor turn unrelated shifted text into eyes.
    return (bodyFacing == 1 || bodyFacing == 2 || bodyFacing == 4 || bodyFacing == 8) &&
           (CharacterLayers::nativeEyeMask(t.hash) & bodyFacing) &&
           canonicalEyeAtAnchor(s,t,anchor);
}
static bool extraCharacterLayer(const Sprite &s,const Texture &t,const AtomAnchor &anchor,unsigned bodyFacing) {
    // Structural kind is inherited by a same-Cid child in the ordinary
    // renderer; an exact proven native body eye is not a speech bubble.
    return !nativeCharacterEye(s,t,anchor,bodyFacing) &&
           (t.characterHint.role == CharacterLayers::Role::Overlay ||
           (s.kind == 30 && t.kind == 30 && t.characterHint.role == CharacterLayers::Role::Unknown));
}

// A missing alternate on-mob layer is not proof of an open eye socket.
// Check exact native head-area evidence for generic marks/gear; known hair,
// face and head layers are always potentially covering. This only governs
// additional eye projection, never garment/body visibility or pose.
static bool potentialIrisCover(const CharacterLayers::Input &l,const Texture &t) {
    using namespace CharacterLayers;
    if (l.eyePatch) return false;
    if (l.hint.role == Role::Headwear || l.hint.role == Role::Mask || l.hint.role == Role::Hair ||
            isFaceDetail(l.hint.role) ||
            (l.hint.role == Role::Body && l.hint.region == Region::Head)) return true;
    if (t.rgba.size() != size_t(t.w)*t.h*4) return false;
    for (int y=3;y<=9;++y) for (int x=7;x<=24;++x) {
        int px=x-l.x,py=y-l.y;
        if(px>=0&&py>=0&&px<int(t.w)&&py<int(t.h)&&t.rgba[(size_t(py)*t.w+px)*4+3])
            return true;
    }
    return false;
}

// Extras are drawn separately from the body. A disjoint native canvas
// cannot cover a face. Otherwise require its actual visible pixels and
// every actual renderer alternate to be independently clear; do not assume
// an unresolved held/status alternate leaves a synthetic nose/mouth open.
// This proof runs only on an appearance cache miss.
static bool extraFaceClear(const Sprite &s,const Texture &t,const AtomAnchor &anchor,const float *matrix) {
    using namespace CharacterLayers;
    const float dx=s.x-anchor.x,dy=s.y-anchor.y;
    if(!std::isfinite(dx)||!std::isfinite(dy))return false;
    if(dx+t.w<=7.f||dx>=25.f||dy+t.h<=3.f||dy>=11.f)return true;
    if(dx!=std::floor(dx)||dy!=std::floor(dy)||!identityEyeMatrix(matrix)||
            std::abs(dx)>1024.f||std::abs(dy)>1024.f||t.w>512||t.h>512||
            t.rgba.size()!=size_t(t.w)*t.h*4)return false;
    auto clear=[&](const unsigned char *rgba) {
        for(int y=3;y<=10;++y)for(int x=7;x<=24;++x) {
            int px=x-int(dx),py=y-int(dy);
            if(px>=0&&py>=0&&px<int(t.w)&&py<int(t.h)&&rgba[(size_t(py)*t.w+px)*4+3])
                return false;
        }
        return true;
    };
    if(!clear(t.rgba.data()))return false;
    if(t.singleDirectionArt)return true;
    if(t.characterHint.role!=Role::Overlay||t.w!=32||t.h!=32||!t.directions||t.directions->dirs!=4)
        return false;
    // A reviewed flashlight S/N source alias is not enough to identify
    // the hand or reconstruct a different DMI frame. It is enough for
    // clearance only: all actual global same-raw source groups are clear,
    // and the actual resource frames the renderer could choose must also
    // independently pass the same alpha-band check.
    const bool aliasClear=dx==0.f&&dy==0.f&&HairEyeCover::provenHeldHeadClear(t.hash,t.w,t.h);
    const auto &views=DirectionalViews::index();
    std::vector<unsigned char> decoded;
    for(unsigned side=0;side<4;++side) {
        const auto want=expectedViewHash(t.characterHint,side);
        const auto at=views.offset(*t.directions,side);
        if(!at) {if(!aliasClear&&want!=0)return false;continue;}
        if(!views.decode(at,1024,decoded)||!clear(decoded.data()))return false;
        if(!aliasClear&&(!want||want==ambiguousView||fingerprint32(decoded.data())!=want))
            return false;
    }
    return true;
}

// The compact contour is a narrow geometry improvement, not a new admission
// rule. Separate extras can occult the hair without ever touching its atlas
// row. Require actual disjoint canvas or exact clear art in the full scalp
// band, including the crown ABOVE the facial coverage test. An uncertain
// extra simply retains the old hair mesh; its own rendering is unchanged.
static bool extraHairClear(const Sprite &s,const Texture &t,const AtomAnchor &anchor,const float *matrix) {
    using namespace CharacterLayers;
    const float dx=s.x-anchor.x,dy=s.y-anchor.y;
    if(!std::isfinite(dx)||!std::isfinite(dy))return false;
    if(dx+t.w<=0.f||dx>=32.f||dy+t.h<=0.f||dy>=14.f)return true;
    if(dx!=std::floor(dx)||dy!=std::floor(dy)||!identityEyeMatrix(matrix)||
            std::abs(dx)>1024.f||std::abs(dy)>1024.f||t.w>512||t.h>512||
            t.rgba.size()!=size_t(t.w)*t.h*4)return false;
    auto clear=[&](const unsigned char *rgba) {
        for(int y=0;y<14;++y)for(int x=0;x<32;++x) {
            int px=x-int(dx),py=y-int(dy);
            if(px>=0&&py>=0&&px<int(t.w)&&py<int(t.h)&&rgba[(size_t(py)*t.w+px)*4+3])
                return false;
        }
        return true;
    };
    if(!clear(t.rgba.data()))return false;
    if(t.singleDirectionArt)return true;
    if(t.characterHint.role!=Role::Overlay||t.w!=32||t.h!=32||!t.directions||t.directions->dirs!=4)
        return false;
    const auto &views=DirectionalViews::index();
    std::vector<unsigned char> decoded;
    for(unsigned side=0;side<4;++side) {
        const auto want=expectedViewHash(t.characterHint,side);
        const auto at=views.offset(*t.directions,side);
        if(!at) {if(want!=0)return false;continue;}
        if(!want||want==ambiguousView||!views.decode(at,1024,decoded)||
                fingerprint32(decoded.data())!=want||!clear(decoded.data()))return false;
    }
    return true;
}

// Only the visible, already-decoded MapIcon layers are inputs. Type 1 alone
// also includes animals, vehicles' occupants, ghosts and disguises and is not
// evidence of a human. A real body atlas must contain a recognised torso.
static CharacterAppearance *prepareCharacter(IDirect3DDevice9 *device, void *icons, NativePixels pixels,
        const std::vector<Sprite> &sprites, const std::vector<unsigned> &entries,
        uint64_t key, uint64_t hash, bool hasChest, unsigned nativeBodyFacing, CharacterResult *out = nullptr,
        CharacterReasonReport::Failure *reportFailure = nullptr) {
    using namespace CharacterLayers;
    using Result = CharacterResult;
    using Gate = CharacterReasonReport::Gate;
    auto reject = [&](Result result) -> CharacterAppearance * {
        if (out) *out = result;
        return nullptr;
    };
    if (!hasChest)
        return reject(Result::NoChest);
    if (entries.empty() || entries.size() > 96)
        return reject(Result::LayerLimit);
    const auto &base = sprites[entries.front()];
    if (!base.anchor.icon || base.anchor.width() != 32 || base.anchor.height() != 32)
        return reject(Result::Anchor);
    if (base.lying || base.quarterTurn || base.unsupportedCharacterTransform)
        return reject(Result::Pose);
    hash = mixHash(hash, uint32_t(int(base.x - base.anchor.x)));
    hash = mixHash(hash, uint32_t(int(base.y - base.anchor.y)));
    auto it = characterAppearances.find(key);
    if (it == characterAppearances.end()) {
        // Bound extra managed textures even if a busy scene supplies hundreds
        // of distinct Cids. Never evict a pointer already assigned this frame.
        if (characterAppearances.size() >= 128) {
            auto old = characterAppearances.end();
            for (auto i = characterAppearances.begin(); i != characterAppearances.end(); ++i)
                if (i->second.checked != frames && (old == characterAppearances.end() ||
                    frames - i->second.checked > frames - old->second.checked))
                    old = i;
            if (old == characterAppearances.end())
                return reject(Result::CacheLimit);
            releaseCharacter(old->second);
            characterAppearances.erase(old);
        }
        it = characterAppearances.try_emplace(key).first;
    }
    auto &cache = it->second;
    cache.checked = frames;
    if (cache.tested && cache.sourceHash == hash) {
        if (out) *out = cache.result;
        if (reportFailure) *reportFailure = cache.reportFailure;
        return cache.ready ? &cache : nullptr;
    }
    auto refuse = [&](Result result, CharacterReasonReport::Failure failure={}) -> CharacterAppearance * {
        cache.result = result;
        if (reportFailure) cache.reportFailure = *reportFailure = failure;
        return reject(result);
    };
    if (reportFailure) cache.reportFailure = {};
    cache.sourceHash = hash;
    cache.tested = true;
    cache.ready = cache.hasExtras = false;
    cache.presetRoles = 0;
    cache.backpackFaces.clear();
    cache.headsetFaces.clear();
    cache.maskFaces.clear();
    cache.maskCompatibleRear=false;
    cache.headsetLeft=cache.headsetReceipt=false;
    cache.backpackVariantApproxSides=0;
    cache.backpackReceipt=cache.backpackApproxCaps=cache.backpackPaintedWalls=false;
    cache.approximateColorRoles = cache.borrowedGarmentRoles = cache.approximateOpacityRoles = {};
    cache.neutralEye=NativeIris::None;
    cache.detailedEyeSides={};
    cache.noseSides=cache.mouthSides=0;
    bool faceExtrasUncertain=false;
    std::array<const Texture*,96> extraSources{};
    unsigned facingMask = 0xff, garmentMask = 0xff;
    std::vector<Input> layers;
    std::vector<const Texture *> sources;
    // Only accepted new recolours allocate a match vector. The ordinary
    // exact-art cache-miss path gains neither a large per-layer table nor
    // any palette solve.
    std::vector<CharacterPresets::Match> presetMatches;
    std::array<uint8_t,96> presetSlot{}; // zero=exact art; otherwise one-based match index
    std::array<unsigned,96> nativeOrder{};
    std::array<bool,96> eyeReplay{}, eyeSuppressed{};
    layers.reserve(entries.size());
    sources.reserve(entries.size());
    for (size_t ordinal=0;ordinal<entries.size();++ordinal) {
        const auto &s = sprites[entries[ordinal]];
        if (!(s.color >> 24))
            continue;
        auto image = field<unsigned>(s.data, 0);
        auto t = texture(device, icons, pixels, image);
        if (!t) {
            if (image < 65535)
                return refuse(Result::MissingTexture); // A received drawable layer could not be decoded.
            continue;
        }
        const float *matrix = field<const float *>(s.data, 0xa4);
        if (matrix)
            for (unsigned j = 0; j < 20; ++j)
                if (!std::isfinite(matrix[j]))
                    return refuse(Result::Matrix);
        if ((!matrix && !t->hasSourceAlpha) || (matrix && t->w == 32 && t->h == 32 &&
                !visibleAfterMatrix32(t->rgba.data(), uint32_t(s.color), matrix)))
            continue; // A non-drawing native layer cannot grant a limb or a garment.
        if (s.lying || s.quarterTurn || s.unsupportedCharacterTransform || s.mech)
            return refuse(Result::Pose);
        const bool provenEye = nativeCharacterEye(s,*t,base.anchor,nativeBodyFacing);
        if (extraCharacterLayer(s,*t,base.anchor,nativeBodyFacing)) {
            cache.hasExtras = true;
            extraSources[ordinal]=t;
            // Ordinary visible held art away from the face need not erase
            // its base nose/mouth. A potential head cover or unreliable
            // extra transform cannot prove an uncovered synthetic feature.
            if(!faceExtrasUncertain&&!extraFaceClear(s,*t,base.anchor,matrix))
                faceExtrasUncertain=true;
            continue;
        }
        // A proven recoloured worn layer may inherit the owner's speech
        // kind, just as an exact known garment does. Do not run a palette
        // matcher on structural art or a real held/speech extra.
        const bool allowedPlainKind = !s.kind || (s.kind == 30 &&
                (provenEye || t->kind == 0));
        if (!allowedPlainKind)
            return refuse(Result::Structural);
        if (t->w != 32 || t->h != 32 || t->rgba.size() != 32 * 32 * 4)
            return refuse(Result::Dimensions);
        // Layer-level fading/alpha transforms are native blend operations.
        // Rendering the resulting semi-transparent shell with depth writes
        // would occlude underlying sprites differently; retain the native card.
        if ((s.color >> 24) != 255 || (matrix &&
                (matrix[3] != 0.f || matrix[7] != 0.f || matrix[11] != 0.f ||
                 matrix[15] != 1.f || matrix[19] != 0.f)))
            return refuse(Result::Alpha);
        const float dx = s.x - base.anchor.x, dy = s.y - base.anchor.y;
        if (std::abs(dx) > 32 || std::abs(dy) > 32)
            return refuse(Result::Offset);
        auto hint = t->characterHint;
        std::optional<CharacterPresets::Match> preset;
        if (hint.role == Role::Unknown) {
            // Only a proven ordinary human's unshifted native worn source
            // can enroll in the small source-driven recolour catalogue.
            // This is the raw received artwork, before native tint/matrix.
            // Exact known art always takes precedence, and no unseen
            // palette slot or alternative source family is inferred.
            const bool cardinal = nativeBodyFacing == 1 || nativeBodyFacing == 2 ||
                                  nativeBodyFacing == 4 || nativeBodyFacing == 8;
            if (!dx && !dy && cardinal && !t->kind && !t->tinyCharacterDetail) {
                auto matched = characterPreset(*t);
                if (matched) {
                    Role role = Role::Unknown;
                    switch (matched.role) {
                    case 3: role = Role::Uniform; break;
                    case 4: role = Role::Outer; break;
                    case 5: role = Role::Shoes; break;
                    case 6: role = Role::Gloves; break;
                    default: break;
                    }
                    if (role == Role::Unknown || matched.cut == CharacterPresets::Cut::None ||
                            !presetCompatible(role,matched.cut) || !(matched.mask & nativeBodyFacing))
                        return refuse(Result::PresetProof,{Gate::PresetIncompatible});
                    hint = {role,Region::None,matched.mask,0};
                    cache.presetRoles |= bit(role);
                    preset.emplace(std::move(matched));
                } else if (matched.candidate) {
                    // A candidate with incomplete/ambiguous/invalid source
                    // evidence must preserve the exact received native card.
                    return refuse(Result::PresetProof,{matched.status==CharacterPresets::Status::Ambiguous?Gate::PresetAmbiguous:
                        matched.status==CharacterPresets::Status::Incomplete?Gate::PresetIncomplete:Gate::PresetNoMatch});
                }
            }
            if (!preset) {
                // One-pixel irises are shared by unrelated DMI states.
                // Preserve a tiny observed mark, never invent an outfit.
                if (!t->tinyCharacterDetail || dx || dy || matrix) {
                    CharacterReasonReport::Failure why{};
                    if (reportFailure) why={t->tinyCharacterDetail?Gate::UnknownTinyTransform:
                        (dx||dy)?Gate::UnknownShift:!cardinal?Gate::UnknownFacing:t->kind?Gate::UnknownKind:Gate::UnknownNoMatch,
                        matrix!=nullptr,(s.color&0xffffffu)!=0xffffffu,t->nativeOnlyCharacterOverlay};
                    return refuse(Result::UnknownArt,why);
                }
                hint = {Role::Detail, Region::None, 0xff, 0};
            }
        }
        if (s.kind && !(s.kind == 30 && (provenEye || (t->kind == 0 &&
                (t->characterHint.role != Role::Unknown || bool(preset))))))
            return refuse(Result::Structural);
        // Canonical one-texel irises have fixed anatomical coordinates.
        // Some exact profile pixels collide with another visual role; only
        // accept these tiny observed marks on an already proven native body.
        const bool eyePatch = canonicalEyeAtAnchor(s,*t,base.anchor);
        if (eyePatch) {
            hint.role = Role::Eyes;
            hint.region = Region::None;
        }
        layers.push_back({hint, int(dx), int(dy), uint32_t(s.color), matrix, eyePatch});
        nativeOrder[layers.size()-1] = static_cast<unsigned>(ordinal);
        eyeReplay[layers.size()-1] = provenEye && eyePatch;
        if (preset) {
            layers.back().presetCut = preset->cut;
            layers.back().approximateOpacitySides = preset->approximateOpacitySides;
            presetMatches.push_back(std::move(*preset));
            presetSlot[layers.size()-1] = static_cast<uint8_t>(presetMatches.size());
        }
        sources.push_back(t);
        // Native art direction is fixed to the map, not the observer's yaw.
        if (hint.role == Role::Body)
            facingMask &= hint.mask;
        else if (!isFlatDetail(hint.role))
            garmentMask &= hint.mask;
    }
    if (!facingMask || layers.empty())
        return refuse(Result::Facing);
    const unsigned bodyOrientation=facingMask;
    const bool cardinalBody=bodyOrientation==1||bodyOrientation==2||bodyOrientation==4||bodyOrientation==8;
    auto ordinaryGarment = [](Role r) {
        return r==Role::Uniform||r==Role::Outer||r==Role::Shoes||r==Role::Gloves;
    };
    if (facingMask & garmentMask)
        facingMask &= garmentMask;
    unsigned facing = 0;
    while (!(facingMask & (1u << facing)))
        ++facing;
    constexpr unsigned cardinalFor[] = {0, 1, 2, 3, 0, 0, 1, 1};
    const unsigned nativeSide = cardinalFor[facing];
    std::array<bool,96> eyeLiveOnly{};
    enum class IrisVisibility { Visible, Hidden, Uncertain };
    auto nativeIrisVisibility = [&](size_t n) {
        const int x=irisX(nativeIris(sources[n]->hash),nativeSide);
        if (x<0 || !exactObservedIris(sources[n]->rgba.data(),sources[n]->hash,nativeSide))
            return IrisVisibility::Uncertain;
        // Sound anatomical evidence at this received texel: the last
        // actual opaque native body layer under the mark is the head.
        Region owner=Region::None;
        size_t headIndex=n;
        for(size_t m=0;m<n;++m) {
            const auto &l=layers[m];
            if(l.hint.role!=Role::Body) continue;
            int px=x-l.x,py=6-l.y;
            if(px>=0&&py>=0&&px<32&&py<32&&sources[m]->rgba[(py*32+px)*4+3]==255) {
                owner=l.hint.region;
                headIndex=m;
            }
        }
        if(owner!=Region::Head || headIndex==n) return IrisVisibility::Uncertain;
        // The game reuses the canonical eye sprite with a derived skin-tone
        // eyelid tint during unconsciousness, fake death and some blinks.
        // Grant the new white/pupil artwork only when the actual native
        // opaque head tint and iris tint provide reliable open-eye evidence.
        // A tint close to the skin or derived eyelid, or nonidentity colour
        // matrix, retains a native-coloured crease instead.
        auto &iris=layers[n];
        const auto &head=layers[headIndex];
        iris.detailedEye=identityEyeMatrix(iris.matrix)&&identityEyeMatrix(head.matrix)&&
            !resemblesEyelid(iris.tint,head.tint);
        // Do not reconstruct an alternate from a colour only supplied
        // beneath an opaque native visor, eyelid or other later layer.
        // Check actual received source order (also separately drawn extras),
        // not inferred equipment or camera-facing replacement textures.
        float transmission=1.f;
        bool uncertain=false;
        for(size_t j=nativeOrder[n]+1;j<entries.size();++j) {
            const auto &s=sprites[entries[j]];
            if(!(s.color>>24))continue;
            auto t=texture(device,icons,pixels,field<unsigned>(s.data,0));
            if(!t)continue; // missing visible drawable already rejected above
            float dx=s.x-base.anchor.x,dy=s.y-base.anchor.y;
            float px=x-dx,py=6-dy;
            if(!std::isfinite(px)||!std::isfinite(py)) {uncertain=true;continue;}
            if(px>=0&&py>=0&&px<float(t->w)&&py<float(t->h)) {
                if(px!=std::floor(px)||py!=std::floor(py)||
                        t->rgba.size()!=size_t(t->w)*t->h*4) {
                    uncertain=true;continue;
                }
                const auto *src=t->rgba.data()+(size_t(py)*t->w+size_t(px))*4;
                const float *m=field<const float *>(s.data,0xa4);
                float alpha=src[3]/255.f;
                if(m) {
                    alpha=m[19];
                    for(unsigned k=0;k<4;++k)alpha+=src[k]/255.f*m[k*4+3];
                }
                if(!std::isfinite(alpha)) {uncertain=true;continue;}
                alpha=std::clamp(alpha,0.f,1.f)*float(s.color>>24)/255.f;
                transmission*=1.f-alpha;
                if(alpha==1.f)return IrisVisibility::Hidden;
                // Preserve a partially visible native iris and its lens
                // blend even at very low transmission. The colour is too
                // weak to authorize an additional unobserved view.
                if(transmission*255.f<=8.f)uncertain=true;
            }
            // Other independently drawn extras have no verified eye cover
            // atlas. A directional extra occupying the native head band
            // cannot prove its alternate leaves the iris exposed.
            if(extraCharacterLayer(s,*t,base.anchor,nativeBodyFacing)&&t->directions &&
                    dx>=-32&&dx<=32&&dy>=-32&&dy<=32) {
                Input area{t->characterHint,int(dx),int(dy),uint32_t(s.color),nullptr};
                if(potentialIrisCover(area,*t))uncertain=true;
            }
        }
        return uncertain?IrisVisibility::Uncertain:IrisVisibility::Visible;
    };
    // Do not enroll a canonical iris if its observed x/y art and the
    // confirmed body facing disagree (e.g. its tiny hash was an unrelated
    // mark). Adaptive helmet/control meshes require exact native sides.
    for (size_t n = 0; n < layers.size(); ++n) {
        auto &layer = layers[n];
        if (layer.eyePatch && !(nativeEyeMask(sources[n]->hash) & (1u << nativeSide))) {
            layer.eyePatch = false;
            layer.hint.role = Role::Detail;
            eyeLiveOnly[n] = true;
            eyeReplay[n] = false;
        }
        if (layer.eyePatch) {
            const auto visibility=eyeReplay[n]?nativeIrisVisibility(n):IrisVisibility::Uncertain;
            eyeReplay[n]=visibility==IrisVisibility::Visible;
            eyeSuppressed[n]=visibility==IrisVisibility::Hidden;
            if(visibility!=IrisVisibility::Visible)layer.detailedEye=false;
            // Even the old optional DMI frame must not reveal a hidden or
            // unproved iris when its current native contribution is absent.
            eyeLiveOnly[n]=!eyeReplay[n];
        }
        if ((layer.hint.role == Role::Headwear || layer.hint.role == Role::Control) &&
                !(layer.hint.mask & (1u << nativeSide)))
            return refuse(Result::ExactShell,{Gate::ShellCardinal});
    }
    std::vector<unsigned char> decoded;
    const auto &views = DirectionalViews::index();
    // Known raw on-body bag art was previously only Detail. Promote the
    // globally audited specific frames on an unshifted, regular actor.
    // No job/slot/item name is read. Preserve the previous native detail
    // path for an uncertain, tinted, duplicate or competing back module.
    size_t backpackLayer=layers.size(),candidateLayer=layers.size();
    CharacterBackpack::PreparedMaterial backpackMaterial;
    unsigned bagCount=0,bodyRegions=0;
    bool competingBack=false;
    for(size_t n=0;n<layers.size();++n) {
        const auto &l=layers[n];const auto &t=*sources[n];
        if(l.hint.role==Role::Body && t.hasSourceAlpha)
            bodyRegions|=bit(l.hint.region);
        if(l.hint.role==Role::Control)competingBack=true;
        if(l.hint.role==Role::Detail && CharacterBackpack::candidate(t.hash)) {
            candidateLayer=n;++bagCount;
        }
    }
    cache.backpackReceipt=bagCount!=0;
    if(bagCount==1 && !competingBack && cardinalBody &&
            nativeBodyFacing==(1u<<nativeSide)) {
        auto &l=layers[candidateLayer];const auto &t=*sources[candidateLayer];
        const auto &received=sprites[entries[nativeOrder[candidateLayer]]];
        const bool aligned=received.anchor.icon==base.anchor.icon&&
            received.x==base.anchor.x&&received.y==base.anchor.y;
        bool laterCoverConflict=false;
        for(size_t n=candidateLayer+1;n<layers.size()&&!laterCoverConflict;++n) {
            const auto&cover=layers[n];const auto&coverArt=*sources[n];
            if(isFlatDetail(cover.hint.role))continue; // final RGBA row equality checks these
            // A coat/uniform above the actual bag in source order is not
            // the ordinary BACK-above-suit recipe. Don't raise the bag
            // outside it using a silhouette from an unseen alternative.
            if(cover.hint.role==Role::Uniform||cover.hint.role==Role::Outer||cover.hint.role==Role::Control) {
                laterCoverConflict=true;continue;
            }
            // Other later visible non-flat source must not be hidden by
            // projecting the bag outward from an overlapping current texel.
            if(coverArt.rgba.size()!=4096){laterCoverConflict=true;continue;}
            for(int y=0;y<32&&!laterCoverConflict;++y)for(int x=0;x<32;++x){
                int cx=x-cover.x,cy=y-cover.y;
                if(cx<0||cx>=32||cy<0||cy>=32)continue;
                if(t.rgba[(y*32+x)*4+3]>8&&coverArt.rgba[(cy*32+cx)*4+3]>8){
                    laterCoverConflict=true;break;
                }
            }
        }
        CharacterBackpack::Receipt r{t.w,t.h,nativeSide,bodyRegions,bagCount,
            l.x,l.y,l.tint,l.matrix!=nullptr,true,aligned&&!laterCoverConflict,t.rgba.data()};
        auto decodeBag=[&](uint64_t key,CharacterBackpack::Frame&frame) {
            const auto *h=views.find(key,32,32);
            if(!h)return false;
            std::vector<unsigned char> bytes;
            for(unsigned d=0;d<h->dirs;++d) {
                if(!(h->mask&(1u<<d)))continue;
                if(views.decode(views.offset(*h,d),32*32,bytes)&&bytes.size()==frame.size()&&
                        fingerprint32(bytes.data())==key) {
                    std::copy_n(bytes.data(),frame.size(),frame.data());return true;
                }
            }
            return false;
        };
        if(CharacterBackpack::prepareMaterial(r,decodeBag,backpackMaterial)) {
            backpackLayer=candidateLayer;
            l.hint.role=Role::Backpack;
            cache.backpackVariantApproxSides=backpackMaterial.match.approximateSides;
            l.approximateOpacitySides=backpackMaterial.match.approximateSides;
            l.approximateColorSides=backpackMaterial.match.approximateSides;
        }
    }
    // The three source-audited ear art families are a separate material
    // only after the exact received cardinal, complete nonblank alternates
    // and complete source-order clearance have been proved. No W/E blank
    // receipt can infer an accessory. Keep native Detail if not proved.
    size_t headsetLayer=layers.size(),earCandidate=layers.size();
    CharacterHeadset::Source headsetMaterial;
    unsigned earCount=0;
    for(size_t n=0;n<layers.size();++n)if(layers[n].hint.role==Role::Detail&&
            CharacterHeadset::candidate(sources[n]->hash)){
        earCandidate=n;++earCount;
    }
    cache.headsetReceipt=earCount!=0;
    if(earCount==1&&!faceExtrasUncertain&&!cache.hasExtras&&cardinalBody&&
            nativeBodyFacing==(1u<<nativeSide)) {
        auto &l=layers[earCandidate];const auto &t=*sources[earCandidate];
        const auto &received=sprites[entries[nativeOrder[earCandidate]]];
        const bool aligned=received.anchor.icon==base.anchor.icon&&
            received.x==base.anchor.x&&received.y==base.anchor.y&&!t.kind;
        auto decodeEar=[&](uint64_t key,CharacterHeadset::Frame&frame) {
            const auto *h=views.find(key,32,32);if(!h)return false;
            for(unsigned d=0;d<h->dirs;++d)if(h->mask&(1u<<d)) {
                std::vector<unsigned char> bytes;
                if(views.decode(views.offset(*h,d),32*32,bytes)&&
                   bytes.size()==frame.size()&&fingerprint32(bytes.data())==key) {
                    std::copy_n(bytes.data(),frame.size(),frame.data());return true;
                }
            }
            return false;
        };
        CharacterHeadset::Receipt r{t.w,t.h,nativeSide,bodyRegions,earCount,
            l.x,l.y,l.tint,l.matrix!=nullptr,true,aligned,t.rgba.data()};
        if(CharacterHeadset::prepare(r,decodeEar,headsetMaterial)) {
            // Regular fitted clothes/bag/detail may remain if complete exact
            // or explicitly bounded alternatives never reach source head
            // rows. Hair/headwear/unknown facial attachments retain stock
            // until separately verified, including their actual composition.
            bool clear=true;
            for(size_t n=0;n<layers.size()&&clear;++n)if(n!=earCandidate) {
                const auto &other=layers[n];const auto &art=*sources[n];
                if(other.hint.role==Role::Body||other.eyePatch)continue;
                const auto role=other.hint.role;
                if(art.w!=32||art.h!=32||art.kind||other.x||other.y||
                        other.matrix||(other.tint>>24)!=255||
                        !(ordinaryGarment(role)||role==Role::Detail||role==Role::Backpack)) {
                    clear=false;break;
                }
                for(unsigned side=0;side<4&&clear;++side) {
                    CharacterHeadset::Frame material{};
                    if(side==nativeSide)std::copy_n(art.rgba.data(),material.size(),material.data());
                    else if(n==backpackLayer)material=backpackMaterial.frames[side];
                    else if(presetSlot[n]) {
                        if(!CharacterPresets::alternate(presetMatches[presetSlot[n]-1],side,material.data())) {
                            clear=false;break;
                        }
                    } else {
                        auto want=expectedViewHash(art.characterHint,side);
                        if(!want)continue;
                        if(want==ambiguousView&&ordinaryGarment(role))
                            want=cardinalGarmentView(art.hash,art.w,art.h,nativeSide,side);
                        if(want==ambiguousView){clear=false;break;}
                        if(want==art.hash)std::copy_n(art.rgba.data(),material.size(),material.data());
                        else if(!decodeEar(want,material)){clear=false;break;}
                    }
                    // The separately admitted exact ClownDuffel has one
                    // shoulder texel in row9 of each profile, far from the
                    // exact service right-ear source. Do not veto this pair
                    // merely for those two pixels. Other bag/gear families,
                    // unknown/shifted art and every other head-row pixel keep
                    // the existing conservative guard.
                    const bool compatibleDuffel=n==backpackLayer&&role==Role::Backpack&&
                        backpackMaterial.match.kind==CharacterBackpack::Kind::ClownDuffel&&
                        !backpackMaterial.match.approximateSides&&headsetMaterial.family==3&&
                        !headsetMaterial.left;
                    if(compatibleDuffel) {
                        clear=CharacterHeadset::knownDuffelShoulderClear(material,headsetMaterial.frames[side],side);
                    } else {
                        for(unsigned y=0;y<=9&&clear;++y)for(unsigned x=0;x<32;++x)
                            if(material[(y*32+x)*4+3]){clear=false;break;}
                    }
                }
            }
            if(clear) {
                headsetLayer=earCandidate;
                l.hint.role=Role::Headset;
            }
        }
    }
    // A specific source-proven human-fit mask gets its own material and
    // true volume, never a generic promotion of masks/Detail or a guess
    // about a hidden species. The received cardinal remains exact.
    size_t maskLayer=layers.size();
    CharacterMask::Source maskMaterial;
    std::vector<Input> beforeMaskTrial;
    bool maskClear=true;
    if(!faceExtrasUncertain&&!cache.hasExtras&&headsetLayer==layers.size()&&cardinalBody&&
            nativeBodyFacing==(1u<<nativeSide)) {
        unsigned count=0,heads=0,chests=0;size_t mn=layers.size();
        const unsigned char *head=nullptr,*chest=nullptr;
        bool compatible=true;
        for(size_t n=0;n<layers.size();++n) {
            const auto&l=layers[n];const auto&t=*sources[n];
            const auto&r=sprites[entries[nativeOrder[n]]];
            if(l.hint.role==Role::Detail&&CharacterMask::candidate(t.hash)) {mn=n;++count;}
            if(l.hint.role==Role::Body&&(l.hint.region==Region::Head||l.hint.region==Region::Chest)) {
                compatible&=t.w==32&&t.h==32&&t.rgba.size()==4096&&!l.x&&!l.y&&!l.matrix&&
                    (l.tint>>24)==255&&r.anchor.icon==base.anchor.icon&&r.x==base.anchor.x&&r.y==base.anchor.y;
                if(l.hint.region==Region::Head){++heads;head=t.rgba.data();}
                else {++chests;chest=t.rgba.data();}
            }
        }
        if(compatible&&count==1&&heads==1&&chests==1) {
            auto &l=layers[mn];const auto&t=*sources[mn];const auto&r=sprites[entries[nativeOrder[mn]]];
            const bool aligned=t.rgba.size()==4096&&!t.kind&&r.anchor.icon==base.anchor.icon&&
                r.x==base.anchor.x&&r.y==base.anchor.y;
            auto decodeMask=[&](uint64_t key,CharacterMask::Frame&frame) {
                const auto*h=views.find(key,32,32);if(!h)return false;
                for(unsigned d=0;d<h->dirs;++d)if(h->mask&(1u<<d)){
                    std::vector<unsigned char> bytes;
                    if(views.decode(views.offset(*h,d),1024,bytes)&&bytes.size()==frame.size()&&
                       fingerprint32(bytes.data())==key){std::copy_n(bytes.data(),frame.size(),frame.data());return true;}
                }return false;
            };
            const CharacterMask::Receipt receipt{t.w,t.h,nativeSide,bodyRegions,count,l.x,l.y,l.tint,
                l.matrix!=nullptr,aligned,t.rgba.data(),head,chest};
            if(CharacterMask::prepare(receipt,decodeMask,maskMaterial)) {
                beforeMaskTrial=layers;maskLayer=mn;l.hint.role=Role::Mask;
            }
        }
    }
    bool strictShellFailure = false, presetFailure = false, garmentFailure = false;
    auto resolve = [&](size_t n, unsigned side, const unsigned char *&out) {
        const auto &t = *sources[n];
        out = nullptr;
        if (eyeSuppressed[n]) return true;
        if(n==maskLayer){out=side==nativeSide?t.rgba.data():maskMaterial.frames[side].data();return true;}
        if(n==headsetLayer) {
            // Actual receipt stays exact; blank alternate remains empty.
            out=side==nativeSide?t.rgba.data():headsetMaterial.frames[side].data();
            return true;
        }
        if(n==backpackLayer) {
            // Exact native receipt is the authority. Alternate source frames
            // (or explicit Messenger union) are validated as a complete set.
            out=side==nativeSide?t.rgba.data():backpackMaterial.frames[side].data();
            return true;
        }
        if (side == nativeSide) {
            // Known distinctive static garments already have exact role/group.
            // Confirm actual received visible bytes against the pinned
            // native DMI1 frame before selecting their distinctive source cut.
            // No new source role/admission is inferred from its silhouette.
            if(staticShortSkirt(layers[n].hint)||staticOversizedShoes(layers[n].hint)||
                    staticBalloonUniform(layers[n].hint)) {
                const auto h=views.find(t.hash,32,32);
                if(!cardinalBody||!h||!(h->mask&(1u<<nativeSide))||
                    !views.decode(views.offset(*h,nativeSide),1024,decoded)||
                    decoded.size()!=t.rgba.size())return false;
                for(unsigned p=0;p<4096;p+=4)
                    if(decoded[p+3]!=t.rgba[p+3]||(decoded[p+3]&&
                            std::memcmp(decoded.data()+p,t.rgba.data()+p,4)))return false;
            }
            out = t.rgba.data(); // Always retain the actual received frame, even at a diagonal.
            return true;
        }
        if (eyeReplay[n]) {
            const auto iris=nativeIris(t.hash);
            const int from=irisX(iris,nativeSide), to=irisX(iris,side);
            if(from<0||to<0)return true; // Opposite/rear eye is not inferred.
            decoded.assign(32*32*4,0);
            std::copy_n(t.rgba.data()+(6*32+from)*4,4,decoded.data()+(6*32+to)*4);
            out=decoded.data(); // Same exact observed iris, existing tint/matrix once.
            return true;
        }
        if (presetSlot[n]) {
            decoded.resize(32*32*4);
            if (!CharacterPresets::alternate(presetMatches[presetSlot[n]-1],side,decoded.data())) {
                presetFailure = true;
                return false;
            }
            out = decoded.data(); // Exact source pigment; bounded hidden alpha is separately marked.
            return true;
        }
        const auto role = t.characterHint.role;
        auto unprovedCover = [&] {
            auto &layer=layers[n];
            layer.unresolvedAlternateSides |= uint8_t(1u<<side);
            // Seven exact pinned same-cardinal hair aliases have complete
            // global source-cover consensus. They still have NO unique
            // alternate hairstyle. Use only the union of actual possible
            // eye/face alpha at the known target coordinates, not guessed art.
            const auto &received=sprites[entries[nativeOrder[n]]];
            if(role==Role::Detail&&cardinalBody&&nativeBodyFacing==(1u<<nativeSide)&&
                    received.x==base.anchor.x&&received.y==base.anchor.y&&identityEyeMatrix(layer.matrix)) {
                const auto proof=HairEyeCover::find(t.hash,t.w,t.h,nativeSide,side);
                if(proof.valid) {
                    layer.consensusCoverSides|=uint8_t(1u<<side);
                    layer.consensusEyeCover[side]={{proof.left,proof.right}};
                    layer.consensusFaceCover[side]=proof.face;
                    return;
                }
            }
            if (potentialIrisCover(layer,t))
                layer.unprovenEyeSides |= uint8_t(1u<<side);
        };
        if (role == Role::Unknown || eyeLiveOnly[n]) {
            unprovedCover();
            return true; // A tiny unmatched mark is not new back/side art.
        }
        const bool worn = ordinaryGarment(role);
        auto want = expectedViewHash(t.characterHint, side);
        bool neutralColor = false;
        const auto &receivedSprite=sprites[entries[nativeOrder[n]]];
        const bool exactAnchor=receivedSprite.x==base.anchor.x&&receivedSprite.y==base.anchor.y;
        if (want==ambiguousView && cardinalBody && exactAnchor &&
                (worn||role==Role::Headwear)) {
            // Standard pinned worn mutable appearances inherit the actor's
            // direction. When the verified Body native cardinal excludes
            // other source occurrences of an identical raw frame, only
            // unanimous exact same-cardinal alternatives can be admitted.
            // No inferred state, dirs8 or unrelated layer can use this.
            const auto consensus=cardinalGarmentView(t.hash,t.w,t.h,nativeSide,side);
            if(consensus!=ambiguousView)want=consensus;
        }
        // Three exact received rear-headwear aliases from the full pinned
        // corpus only. Preserve the actual N texture; use conservative source
        // opaque union and an observed rear-shell neutral color on disputed
        // alt pixels, never assume the hidden visor state. Keep old fallback
        // if the exact source table or any alternate is missing/invalid.
        if(cardinalBody&&nativeBodyFacing==2u&&nativeSide==1&&exactAnchor&&
                (role==Role::Headwear||role==Role::Outer)&&want==ambiguousView&&identityEyeMatrix(layers[n].matrix)) {
            const auto proof=role==Role::Headwear?CharacterHeadwearNeutral::find(t.hash,t.w,t.h,nativeSide):
                                                CharacterHeadwearNeutral::findOuter(t.hash,t.w,t.h,nativeSide);
            auto decodeExact=[&](uint64_t h,std::vector<unsigned char>&bytes) {
                const auto *hint=views.find(h,32,32);
                if(!hint)return false;
                for(unsigned d=0;d<hint->dirs;++d)if(hint->mask&(1u<<d))
                    return views.decode(views.offset(*hint,d),32*32,bytes)&&fingerprint32(bytes.data())==h;
                return false;
            };
            const auto approx=CharacterHeadwearNeutral::alternate(proof,t.rgba.data(),side,decodeExact,decoded,layers[n].tint);
            if(approx.valid) {
                if(approx.colorApproximate)layers[n].approximateColorSides|=uint8_t(1u<<side);
                if(approx.alphaApproximate)layers[n].approximateOpacitySides|=uint8_t(1u<<side);
                if(!approx.exactThroughTint) {
                    if(role==Role::Headwear||potentialIrisCover(layers[n],t))
                        layers[n].unprovenEyeSides|=uint8_t(1u<<side);
                    layers[n].unresolvedAlternateSides|=uint8_t(1u<<side);
                }
                out=decoded.data();
                return true;
            }
        }
        if (cardinalBody && exactAnchor && role == Role::Outer && nativeSide==2 && want == ambiguousView) {
            // Specific proven common vest silhouette: actual stock base
            // directional art, no guessed unseen red accent. Its alpha is
            // exact for all source aliases; colour remains explicitly marked
            // approximate. Never apply this exception to other garments.
            const auto neutral = neutralVestView(t.hash,t.w,t.h,side);
            if (neutral) {want=neutral;neutralColor=true;}
        }
        if(cardinalBody&&exactAnchor&&role==Role::Gloves&&nativeSide==1&&want==ambiguousView) {
            // Actual yellow/CE rear aliases have identical directional
            // alpha. Use only the approved source's observed neutral
            // colours, omitting the unknowable dark-grey accent.
            const auto neutral=neutralGloveView(t.hash,t.w,t.h,nativeSide,side);
            if(neutral!=ambiguousView) {want=neutral;neutralColor=true;}
        }
        if (!want)
            return true; // Intentionally blank on this side.
        if (want == t.hash ||
                (worn && want == ambiguousView && !t.characterHint.group && t.singleDirectionArt)) {
            out = t.rgba.data();
            if(neutralColor)layers[n].approximateColorSides|=uint8_t(1u<<side);
            return true;
        }
        // Preserve the legacy ordinary garment model when a more specific
        // alternative is not proven. Borrowed art is explicitly audited and
        // cannot authorize exact coverage/skin backing. The approved neutral
        // corrections must decode, rather than silently reintroducing the
        // known wrong-side vest/glove projection. Strict shells remain exact.
        const bool exactShell = role == Role::Headwear || role == Role::Control;
        if (!isFlatDetail(role) && role != Role::Hair && !exactShell && !neutralColor) {
            out = t.rgba.data();
            layers[n].approximateSides |= uint8_t(1u << side);
        }
        if (want == ambiguousView) {
            unprovedCover();
            strictShellFailure = exactShell;
            return !exactShell; // An unknown visor is not a verified shell.
        }

        // The same facing is sometimes shared by several item states but
        // their other sides differ. Resolve the exact other frame by its own
        // fingerprint, not by the first directional family with the same face.
        bool exactAlternate=false;
        auto h = views.find(want, 32, 32);
        if (h) {
            for (unsigned d = 0; d < h->dirs; ++d) {
                if (!(h->mask & (1u << d)))
                    continue;
                if (views.decode(views.offset(*h, d), 32 * 32, decoded) &&
                        fingerprint32(decoded.data()) == want) {
                    out = decoded.data();
                    exactAlternate=true;
                    layers[n].approximateSides &= uint8_t(~(1u << side));
                    if(neutralColor)layers[n].approximateColorSides|=uint8_t(1u<<side);
                }
                break;
            }
        }
        // Unresolved flat detail contains no guessed pixels. For adaptive
        // headwear/control the exact missing nonblank side means the complete
        // native appearance is the only faithful fallback.
        if(!exactAlternate)unprovedCover();
        strictShellFailure = exactShell && !out;
        garmentFailure = neutralColor && !exactAlternate;
        return !strictShellFailure && !garmentFailure;
    };
    // Reviewed contours are tied to exact aligned source families and
    // their complete four native frames, never a colour/bbox resemblance.
    // Retain the generic shell if any source, transform or cover is unknown.
    size_t contourLayer=layers.size(),hairLayers=0;
    const std::array<uint64_t,4> *contourFrames=nullptr;
    bool coffeehouse=false;
    uint8_t compactCut=0;
    if(cardinalBody&&nativeBodyFacing==(1u<<nativeSide)) {
        for(size_t n=0;n<layers.size();++n) {
            if(layers[n].hint.role!=Role::Hair)continue;
            ++hairLayers;
            const auto &l=layers[n];
            const auto &t=*sources[n];
            const auto &received=sprites[entries[nativeOrder[n]]];
            if(t.characterHint.role!=Role::Hair||
                    l.x||l.y||received.x!=base.anchor.x||received.y!=base.anchor.y||
                    !identityEyeMatrix(l.matrix)||(l.tint>>24)!=255)continue;
            const bool candidateCoffee=CharacterHair::coffeehouseSource(t.hash,t.w,t.h,nativeSide);
            const auto candidateCut=CharacterHair::compactCutSource(t.hash,t.w,t.h,nativeSide);
            const auto *frames=candidateCoffee?&CharacterHair::coffeehouseFrames:
                               candidateCut?CharacterHair::compactCutFrames(candidateCut):nullptr;
            if(!frames)continue;
            bool exact=true;
            for(unsigned side=0;side<4;++side)
                exact &= expectedViewHash(t.characterHint,side)==(*frames)[side];
            if(exact) {
                contourLayer=n;
                contourFrames=frames;
                coffeehouse=candidateCoffee;
                compactCut=candidateCoffee?0:candidateCut;
            }
        }
    }
    if(hairLayers!=1) {contourLayer=layers.size();contourFrames=nullptr;}
    // Decode the scalp-band proof only for an otherwise admissible contour.
    // Non-candidate actors and the warm cache never do this additional work.
    for(size_t n=0;contourFrames&&n<entries.size();++n) {
        if(!extraSources[n])continue;
        const auto &extra=sprites[entries[n]];
        const auto *matrix=field<const float *>(extra.data,0xa4);
        if(!extraHairClear(extra,*extraSources[n],base.anchor,matrix))contourFrames=nullptr;
    }
    std::vector<unsigned char> contourAlpha;
    unsigned contourSides=0;
    if(contourFrames)contourAlpha.resize(4*32*32);
    auto resolveHair=[&](size_t n,unsigned side,const unsigned char *&out) {
        if(!resolve(n,side,out))return false;
        if(maskLayer!=layers.size()&&n!=maskLayer)
            maskClear&=CharacterMask::compatibleLayer(layers[n],out,maskMaterial,side,n<maskLayer);
        if(contourFrames&&n==contourLayer&&out&&fingerprint32(out)==(*contourFrames)[side]) {
            contourSides|=1u<<side;
            for(unsigned j=0;j<32*32;++j)contourAlpha[side*32*32+j]=out[j*4+3];
        }
        return true;
    };
    Atlas atlas;
    // resolve() annotates per-layer alternate confidence as it goes.
    // A rejected accessory trial must not leave those flags in stock retry.
    std::vector<Input> beforeHeadsetTrial;
    if(headsetLayer!=layers.size())beforeHeadsetTrial=layers;
    // The same native actor/anchor and either exact source art or exact
    // common ownership at *each* overprinted texel are required. A bounded
    // bag union remains approximate; no hidden Messenger identity inferred.
    FlatSurfacePaint bagPaint;
    bagPaint.layer=backpackLayer;
    bagPaint.commonOwners=backpackMaterial.paintOwners();
    bool traceBagPaint=backpackLayer<layers.size()&&
        (!backpackMaterial.match.approximateSides||bagPaint.commonOwners)&&
        !cache.hasExtras&&!faceExtrasUncertain;
    for(size_t n=backpackLayer;traceBagPaint&&n<layers.size();++n) {
        const auto &r=sprites[entries[nativeOrder[n]]];
        traceBagPaint=r.anchor.icon==base.anchor.icon&&r.x==base.anchor.x&&r.y==base.anchor.y&&
            field<uint64_t>(r.data,0xc)==field<uint64_t>(base.data,0xc);
    }
    auto makeAtlas=[&] {
        strictShellFailure=presetFailure=garmentFailure=false;
        return buildAtlas(layers,resolveHair,atlas,traceBagPaint?&bagPaint:nullptr)&&
            atlas.rgba.size()==size_t(characterAtlasWidth)*characterAtlasHeight*4;
    };
    bool validAtlas=makeAtlas();
    if(headsetLayer!=layers.size()) {
        constexpr unsigned complete=bit(Region::Head)|bit(Region::Chest)|
            bit(Region::LeftArm)|bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        bool exact=validAtlas&&(atlas.roles&bit(Role::Headset))&&
            (atlas.regions&complete)==complete;
        for(unsigned side=0;exact&&side<4;++side)for(unsigned y=0;exact&&y<32;++y)
            for(unsigned x=0;x<32;++x) {
                const auto *actual=atlas.rgba.data()+
                    (size_t(headsetRow*32+y)*width+side*32+x)*4;
                const auto *source=headsetMaterial.frames[side].data()+(y*32+x)*4;
                if(actual[3]!=source[3]||(actual[3]&&std::memcmp(actual,source,4))) {exact=false;break;}
            }
        if(!exact) {
            // Any unexpected compositor ownership stays the prior Detail
            // path, never a new omission or whole-actor rejection.
            layers=std::move(beforeHeadsetTrial);
            layers[headsetLayer].hint.role=Role::Detail;
            headsetLayer=layers.size();
            contourSides=0;
            std::fill(contourAlpha.begin(),contourAlpha.end(),0);
            decoded.clear();
            validAtlas=makeAtlas();
        }
    }
    if(maskLayer!=layers.size()) {
        constexpr unsigned complete=bit(Region::Head)|bit(Region::Chest)|bit(Region::LeftArm)|
            bit(Region::RightArm)|bit(Region::LeftLeg)|bit(Region::RightLeg);
        bool exact=validAtlas&&maskClear&&(atlas.roles&bit(Role::Mask))&&(atlas.regions&complete)==complete;
        for(unsigned side=0;exact&&side<4;++side)for(unsigned y=0;exact&&y<32;++y)
            for(unsigned x=0;x<32;++x){
                const auto*p=atlas.rgba.data()+4*((size_t(maskRow)*32+y)*width+side*32+x);
                const auto*q=maskMaterial.frames[side].data()+4*(32*y+x);
                if(p[3]!=q[3]||(p[3]&&std::memcmp(p,q,4))){exact=false;break;}
            }
        if(!exact) {
            // Preserve the original whole native composition: a failed
            // optional material trial leaves no confidence flags or geometry.
            layers=std::move(beforeMaskTrial);maskLayer=layers.size();
            contourSides=0;std::fill(contourAlpha.begin(),contourAlpha.end(),0);
            decoded.clear();validAtlas=makeAtlas();
        }
    }
    if (!validAtlas)
        return refuse(strictShellFailure ? Result::ExactShell : garmentFailure ? Result::GarmentView :
                      (presetFailure || cache.presetRoles ? Result::PresetProof : Result::Atlas),
                      {strictShellFailure?Gate::ShellAlternate:garmentFailure?Gate::None:
                       presetFailure?Gate::PresetAlternate:cache.presetRoles?Gate::PresetAtlas:Gate::None});
    // The new recolour preset path is deliberately limited to a complete,
    // positively proven regular human. A missing native region might still
    // be covered by visible empty fabric; do not silently drop that sleeve or
    // boot. Exact old models retain their existing missing-limb behaviour.
    constexpr unsigned regularBody = bit(Region::Head) | bit(Region::Chest) |
        bit(Region::LeftArm) | bit(Region::RightArm) | bit(Region::LeftLeg) | bit(Region::RightLeg);
    if (cache.presetRoles && (atlas.regions & regularBody) != regularBody)
        return refuse(Result::PresetProof,{Gate::PresetBody});
    if(backpackLayer!=layers.size() && (atlas.regions&regularBody)!=regularBody)
        return refuse(Result::ExactShell,{Gate::ShellProfile});
    cache.detailedEyeSides=atlas.detailedEyeSides;
    // An explicitly artistic neutral counterpart makes an ordinary uncovered
    // profile receipt read like a paired face from the front. It conveys no
    // actual hidden eye identity/colour/status: the far eye's canonical y6
    // source remains blank, and the synthetic eye exists on the Front only.
    // Do not use it for a rear receipt, a closed/uncertain native iris, any
    // plausible head cover or abnormal face mark, or unresolved extras.
    if(cardinalBody && (nativeSide==2||nativeSide==3) &&
            nativeBodyFacing==(1u<<nativeSide) && (atlas.regions&regularBody)==regularBody &&
            !faceExtrasUncertain) {
        const auto nearIris=nativeSide==2?NativeIris::Left:NativeIris::Right;
        const auto farIris=nativeSide==2?NativeIris::Right:NativeIris::Left;
        bool safe=atlas.detailedEyeSides[0]==uint8_t(nearIris) &&
            (atlas.detailedEyeSides[nativeSide]&uint8_t(nearIris)) &&
            !hasEyeArtwork(atlas,0,farIris) &&
            !(atlas.eyeCover[0][unsigned(nearIris)-1]&eyeCenterBit) &&
            !(atlas.eyeCover[0][unsigned(farIris)-1]&eyeCenterBit);
        for(size_t n=0;safe&&n<layers.size();++n) {
            const auto &l=layers[n];
            if(l.hint.role==Role::Body||l.eyePatch)continue;
            // Exact hair or known non-covering facial detail may overlap
            // only an edge of the enlarged synthetic glyph. Both central
            // texels must be proven open; the edge opacity is clipped.
            // Unknown alts can use only the explicit source-cover consensus.
            if(l.hint.role==Role::Headwear || l.hint.role==Role::Mask || l.hint.role==Role::Control || l.hint.role==Role::Eyes ||
                    sources[n]->characterHint.role==Role::Unknown)
                safe=false;
            else if((isFlatDetail(l.hint.role)||l.hint.role==Role::Hair||potentialIrisCover(l,*sources[n]))&&
                    ((l.unresolvedAlternateSides & (1u|4u|8u) & ~l.consensusCoverSides)||
                     l.approximateSides||l.approximateColorSides||l.approximateOpacitySides))
                safe=false;
        }
        if(safe) {
            EyePalette palette;
            palette.detailed=true;
            writeEyeArtwork(atlas,0,farIris,neutralIrisColor.data(),palette,
                            atlas.eyeCover[0][unsigned(farIris)-1]);
            cache.neutralEye=farIris;
        }
    }
    // A neutral base face is artwork, not a server-provided identity.
    // Use actual visible skin at the current native front/profile facial
    // landmarks to authorize this generic nose/closed mouth. A rear-only
    // receipt or unproved/covered feature grants none. Exact native lips,
    // beard, hair, helmet and mask material already occupy their face zones
    // and suppress the generic addition rather than being overwritten.
    if(cardinalBody&&nativeSide!=1&&nativeBodyFacing==(1u<<nativeSide)&&
            (atlas.regions&bit(Region::Head))&&!faceExtrasUncertain) {
        const int x=featureX(nativeSide);
        auto skinAt=[&](unsigned y,uint8_t cover)->const unsigned char* {
            if(x<0||(atlas.faceCover[nativeSide]&cover)||
                    !(atlas.bodySupport[unsigned(Region::Head)-1][nativeSide][y]&(uint32_t(1)<<unsigned(x))))
                return nullptr;
            const auto *rgba=atlas.rgba.data()+
                (size_t(bodyRow(Region::Head)*cell+y)*width+nativeSide*cell+unsigned(x))*4;
            return rgba[3]>8?rgba:nullptr;
        };
        if(skinAt(7,NoseCover)) {
            for(unsigned side:{0u,2u,3u})if(!(atlas.faceCover[side]&NoseCover))
                cache.noseSides|=1u<<side;
            if(!(cache.noseSides&1u))cache.noseSides=0;
        }
        if(const auto *skin=skinAt(8,MouthCover);skin&&!(atlas.faceCover[0]&MouthCover)) {
            writeMouthArtwork(atlas,skin);
            cache.mouthSides=1u;
        }
    }
    using E = CharacterModel::EyeSource;
    cache.eyeNegative = E::None;
    cache.eyePositive = E::None;
    if (hasEyeArtwork(atlas,0,NativeIris::Left)) cache.eyeNegative = cache.eyeNegative | E::Front;
    if (hasEyeArtwork(atlas,2,NativeIris::Left)) cache.eyeNegative = cache.eyeNegative | E::Right;
    if (hasEyeArtwork(atlas,0,NativeIris::Right)) cache.eyePositive = cache.eyePositive | E::Front;
    if (hasEyeArtwork(atlas,3,NativeIris::Right)) cache.eyePositive = cache.eyePositive | E::Left;
    using K = CharacterClothing::Kind;
    constexpr Role garmentRoles[] = {Role::Uniform,Role::Outer,Role::Shoes,
                                      Role::Gloves,Role::Headwear,Role::Control};
    constexpr K garmentKinds[] = {K::Uniform,K::Outer,K::Shoes,K::Gloves,K::Headwear,K::Control};
    cache.garmentProfiles = {};
    for (size_t n=0;n<std::size(garmentKinds);++n) {
        if (!(atlas.roles & bit(garmentRoles[n]))) continue;
        const auto k = garmentKinds[n];
        const auto role = garmentRoles[n];
        auto profile = CharacterClothing::profile(k,atlas,atlas.presetCuts[static_cast<unsigned>(role)],&characterGarmentMeshes);
        if (!profile.supported || (profile.kittyHeadwear && (!cardinalBody ||
                nativeBodyFacing!=(1u<<nativeSide) || cache.hasExtras || faceExtrasUncertain)))
            return refuse(k == K::Headwear || k == K::Control ? Result::ExactShell :
                          (cache.presetRoles & bit(role) ? Result::PresetProof : Result::Atlas),
                          {k==K::Headwear||k==K::Control?Gate::ShellProfile:
                           (cache.presetRoles&bit(role))?Gate::PresetProfile:Gate::None});
        cache.garmentProfiles[static_cast<unsigned>(k)] = std::move(profile);
    }
    if(!CharacterClothing::drapeOuterOverBalloon(cache.garmentProfiles[unsigned(K::Outer)],
            cache.garmentProfiles[unsigned(K::Uniform)],atlas))
        return refuse(Result::GarmentView);
    if(headsetLayer!=layers.size()) {
        cache.headsetLeft=headsetMaterial.left;
        cache.headsetFaces=std::move(headsetMaterial.faces);
    }
    if(maskLayer!=layers.size()) {
        cache.maskFaces=std::move(maskMaterial.faces);
        cache.maskCompatibleRear=maskMaterial.compatibleRear;
    }
    if(backpackLayer!=layers.size()) {
        cache.backpackPaintedWalls=CharacterBackpack::separateFlatPaint(atlas,backpackMaterial.frames,bagPaint);
        cache.backpackFaces=CharacterBackpack::fittedGeometry(atlas,backpackMaterial.frames,
            backpackMaterial.match.shape,cache.garmentProfiles);
        if(cache.backpackFaces.empty())
            return refuse(Result::ExactShell,{Gate::ShellProfile});
        cache.backpackApproxCaps=std::any_of(cache.backpackFaces.begin(),cache.backpackFaces.end(),
            CharacterBackpack::capFace);
    }
    std::vector<unsigned char> drapeBacking;
    if(!CharacterClothing::backBalloonDrape(atlas,cache.garmentProfiles[unsigned(K::Uniform)],
                                            cache.garmentProfiles[unsigned(K::Outer)],drapeBacking))
        return refuse(Result::GarmentView);
    // Raw component atlas remains unmodified; only render material gets
    // exact final source-over backing for physically covered seam texels.
    const auto &renderRGBA=drapeBacking.empty()?atlas.rgba:drapeBacking;
    auto &t = cache.texture;
    t.w = characterAtlasWidth;
    t.h = characterAtlasHeight;
    if (!t.gpu && FAILED(device->CreateTexture(t.w, t.h, 1, 0, D3DFMT_A8R8G8B8,
            D3DPOOL_MANAGED, &t.gpu, nullptr))) {
        cache.tested = false;
        return refuse(Result::Upload);
    }
    D3DLOCKED_RECT lock = {};
    if (FAILED(t.gpu->LockRect(0, &lock, nullptr, 0))) {
        cache.tested = false;
        return refuse(Result::Upload);
    }
    t.alpha.resize(size_t(t.w) * t.h);
    for (unsigned y = 0; y < t.h; ++y) {
        auto dst = static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch;
        for (unsigned x = 0; x < t.w; ++x, dst += 4) {
            unsigned j = y * t.w + x;
            const auto src = renderRGBA.data() + j * 4;
            dst[0] = src[2]; dst[1] = src[1]; dst[2] = src[0];
            t.alpha[j] = dst[3] = src[3];
        }
    }
    if (FAILED(t.gpu->UnlockRect(0))) {
        cache.tested = false;
        return refuse(Result::Upload);
    }
    cache.approximateColorRoles = atlas.approximateColorRoles;
    cache.approximateOpacityRoles = atlas.approximateOpacityRoles;
    constexpr unsigned wornRoles = bit(Role::Uniform)|bit(Role::Outer)|bit(Role::Shoes)|bit(Role::Gloves);
    for (unsigned side=0;side<4;++side)
        cache.borrowedGarmentRoles[side] = atlas.approximateRoles[side] & wornRoles;
    const auto hair = hairExtent(atlas);
    cache.hairProfile = {hair.sides, hair.top, hair.bottom, hair.left, hair.right,
                         hair.leftBySide, hair.rightBySide, hair.topBySide, hair.bottomBySide};
    // Do not fit a full source contour to a hair row changed by an opaque
    // later overlay. All four final alpha planes must be byte-identical to
    // the actual resolved source. RGB tint remains the existing live art.
    if(contourFrames&&contourSides==15u&&hair.sides==15u&&!(atlas.roles&bit(Role::Headwear))) {
        const auto &l=layers[contourLayer];
        bool exact=!l.unresolvedAlternateSides&&!l.approximateSides&&!l.approximateColorSides&&!l.approximateOpacitySides;
        for(unsigned side=0;exact&&side<4;++side)
            for(unsigned y=0;exact&&y<32;++y)
                for(unsigned x=0;x<32;++x)
                    if(atlas.rgba[(size_t(row(Role::Hair)*cell+y)*width+side*cell+x)*4+3]!=
                            contourAlpha[side*32*32+y*32+x]) {exact=false;break;}
        if(exact) {
            cache.hairProfile.coffeehouse=coffeehouse;
            cache.hairProfile.compactCut=compactCut;
        }
    }
    cache.roles = atlas.roles;
    cache.regions = atlas.regions;
    cache.facing = facing;
    cache.ready = true;
    cache.result = Result::Model;
    if (out) *out = cache.result;
    return &cache;
}
// Rotation is optional only for a proven directionless appearance. A null
// directional-index lookup by itself is not evidence. Unknown transforms,
// an alpha-changing matrix or an undecoded visible layer veto the group.
enum class FacingEvidence { Invisible, Single, Fixed };
static FacingEvidence facingEvidence(const Sprite &s, const Texture *art) {
    if (!(s.color >> 24))
        return FacingEvidence::Invisible; // Native tint is multiplied after the matrix.
    const float *matrix = field<const float *>(s.data, 0xa4);
    if (!art && field<unsigned>(s.data, 0) >= 65535 && !field<const char *>(s.data, 0x18))
        return FacingEvidence::Invisible; // Transform-only parent, no drawable art.
    if (matrix) {
        for (unsigned j = 0; j < 20; ++j)
            if (!std::isfinite(matrix[j]))
                return FacingEvidence::Fixed;
        const bool alphaHasNoInput = matrix[3] == 0.f && matrix[7] == 0.f &&
                                     matrix[11] == 0.f && matrix[15] == 0.f;
        if (alphaHasNoInput && matrix[19] <= 0.f && (art || !field<const char *>(s.data, 0x18)))
            return FacingEvidence::Invisible; // Exactly zero output alpha for every drawable image texel.
        if (matrix[3] != 0.f || matrix[7] != 0.f || matrix[11] != 0.f ||
                matrix[15] != 1.f || matrix[19] != 0.f)
            return FacingEvidence::Fixed; // No per-frame pixel scan or guessed visibility.
    }
    if (!art)
        return FacingEvidence::Fixed; // Visibly missing image/text and no proof of zero alpha.
    if (!art->hasSourceAlpha)
        return FacingEvidence::Invisible; // No alpha-changing matrix survived above.
    if (s.unsupportedCharacterTransform || s.quarterTurn || s.lying ||
            !art->singleDirectionArt || (s.model && !s.model->turnable))
        return FacingEvidence::Fixed;
    return FacingEvidence::Single;
}

struct FacingObjectKey {
    uint64_t cid;
    int level;
    bool operator==(const FacingObjectKey &other) const { return cid == other.cid && level == other.level; }
};
struct FacingObjectHash {
    size_t operator()(const FacingObjectKey &key) const {
        return size_t(mixHash(key.cid, uint32_t(key.level)));
    }
};
struct ObjectFacingEvidence {
    bool allSingle = true, visible = false;
    int visualPlane = 1000;
};
using ObjectFacingGroups = std::unordered_map<FacingObjectKey, ObjectFacingEvidence, FacingObjectHash>;

static FacingObjectKey facingObjectKey(const Sprite &s) {
    return {field<uint64_t>(s.data, 0xc), s.level};
}
static ObjectFacingGroups collectObjectFacingEvidence(IDirect3DDevice9 *device, void *icons, NativePixels pixels,
                                                       std::vector<Sprite> &sprites) {
    ObjectFacingGroups groups;
    // Only potentially rotatable existing 3D library objects need evidence.
    // Cross-plane overlays and unrelated child objects are not merged by
    // assembleAppearances; score every relevant layer of this Cid and level.
    for (auto &s : sprites) {
        s.facePlayerEligible = false;
        if (s.model && s.model->turnable && (s.color >> 24) && s.plane >= -10 && s.plane < 34 &&
                field<uint8_t>(s.data, 0xc) == 2)
            groups.try_emplace(facingObjectKey(s));
    }
    if (groups.empty())
        return groups;
    for (const auto &s : sprites) {
        if (s.plane < -10 || s.plane >= 34 || field<uint8_t>(s.data, 0xc) != 2)
            continue; // No HUD, maptext or parallax/background decisions.
        auto i = groups.find(facingObjectKey(s));
        if (i == groups.end())
            continue;
        auto &e = i->second;
        auto art = texture(device, icons, pixels, field<unsigned>(s.data, 0));
        switch (facingEvidence(s, art)) {
        case FacingEvidence::Fixed:
            e.allSingle = false;
            break;
        case FacingEvidence::Single:
            e.visible = true;
            // Distinct physical planes are not assembled into one rotating
            // geometry. Keep those compounds in native axes even if their
            // individual artwork is single-direction; light maps themselves
            // don't constitute independently positioned geometry.
            if (s.plane != 10 && s.plane != 11) {
                if (e.visualPlane != 1000 && e.visualPlane != s.plane)
                    e.allSingle = false;
                e.visualPlane = s.plane;
            }
            break;
        case FacingEvidence::Invisible:
            break;
        }
    }
    return groups;
}

// Keep only those actual native composed pixels not represented by the
// fixed plan model's original source footprint. E.g. vent_cap extends
// past the grate and pipe_underlays can reach the native tile edge.
// No duplicate base, no separate camera-facing recomposition or new art.
static bool prepareFloorPlanExtras(Texture &composite,const Texture &owner,int offsetX,int offsetY) {
    if(owner.w!=32||owner.h!=32||owner.alpha.size()!=1024||!composite.w||!composite.h||
            composite.w>64||composite.h>64||composite.alpha.size()!=size_t(composite.w)*composite.h||
            offsetX<0||offsetY<0||offsetX+32>int(composite.w)||offsetY+32>int(composite.h))
        return false;
    const auto key=mixHash(mixHash(composite.hash,owner.hash),
        uint32_t(offsetX)|(uint64_t(uint32_t(offsetY))<<32));
    if(composite.floorPlanHash!=key) {
        composite.floorPlanHash=key;
        composite.floorPlanRects.clear();
        auto outside=[&](unsigned x,unsigned y) {
            const int ox=int(x)-offsetX,oy=int(y)-offsetY;
            return composite.alpha[size_t(y)*composite.w+x]>8&&
                (ox<0||oy<0||ox>=32||oy>=32||owner.alpha[size_t(oy)*32+ox]<=8);
        };
        for(unsigned y=0;y<composite.h;++y) {
            for(unsigned x=0;x<composite.w;) {
                if(!outside(x,y)) {++x;continue;}
                unsigned end=x+1;
                while(end<composite.w&&outside(end,y))++end;
                composite.floorPlanRects.push_back({uint16_t(x),uint16_t(y),uint16_t(end),uint16_t(y+1)});
                x=end;
            }
        }
    }
    return !composite.floorPlanRects.empty();
}
static uint64_t supportCid(const unsigned char *icon);
static void assembleAppearances(IDirect3DDevice9 *device, void *icons, NativePixels pixels,
                                std::vector<Sprite> &sprites, float eyeX, float eyeY, uint64_t selfCid,
                                bool allowCharacterModels = true) {
    // GetMapIcons may flatten an atom's overlays into siblings. Its native Cid,
    // rather than the scene-tree parent, identifies the complete appearance.
    std::unordered_map<uint64_t, std::vector<unsigned>> groups;
    const bool firstPerson = GetFirstPersonView().enabled;
    const bool modelsEnabled = firstPerson && StructureModelsEnabled();
    // Refuse unsupported layered folders and open beakers before composition.
    // A rubber lid is part of the native appearance, not the open cup mesh.
    // Native/F9-off scenes are not scanned or reclassified.
    const auto rejectedStandalone = modelsEnabled
        ? FolderFrames::keepStandalone(sprites, StructureModels::portableItem, supportCid,
            [](uint64_t hash) { return FolderFrames::body(hash) || BeakerFrames::needsStandalone(hash); })
        : std::unordered_set<uint64_t>{};
    const bool characterModels = modelsEnabled && allowCharacterModels;
    const bool detailedReport = characterReport().enabled;
    // The option is configured before the client launches. Leave the default
    // off path free of these extra per-layer checks/allocations.
    ObjectFacingGroups facingGroups;
    if (modelsEnabled && ModelsFacePlayer())
        facingGroups = collectObjectFacingEvidence(device, icons, pixels, sprites);
    auto rejectFacing = [&](const Sprite &s, const std::vector<unsigned> &failed) {
        if (facingGroups.empty())
            return;
        auto i = facingGroups.find(facingObjectKey(s));
        if (i == facingGroups.end() || !i->second.allSingle)
            return;
        // A failed composite only denies optional rotation if it could have
        // presented visible art. A definitely invisible missing sibling
        // (alpha zero, even on a separate plane) cannot affect this object.
        for (unsigned index : failed) {
            const auto &layer = sprites[index];
            if (!(layer.color >> 24))
                continue;
            const auto *art = texture(device, icons, pixels, field<unsigned>(layer.data, 0));
            if (facingEvidence(layer, art) != FacingEvidence::Invisible) {
                i->second.allSingle = false;
                return;
            }
        }
    };
    if (frames % 180 == 0)
        trimCharacters(false);
    if (frames % 600 == 0) {
        trimAppearances(appearances);
        trimAppearances(viewAppearances);
    }
    for (unsigned i = 0; i < sprites.size(); ++i) {
        auto &s = sprites[i];
        // A shared vis_overlay can draw identical sets of flaps on multiple
        // tiles. Each instance has its own opening and supporting walls.
        if (s.kind == plasticFlaps ||
            (s.plane != -4 && s.plane != -3 && s.plane != -2 && s.plane != 4 && s.plane != 5))
            continue;
        uint64_t cid = field<uint64_t>(s.data, 0xc);
        if (!cid)
            continue;
        // Library chairs combine their overlays before rendering. Keep the
        // legacy directional fallback for chairs outside the model catalog.
        if (firstPerson) {
            auto art = texture(device, icons, pixels, field<unsigned>(s.data, 0));
            if (!s.model && art && (art->kind == 9 || art->kind == 51) && art->views[0] &&
                !std::any_of(sprites.begin(), sprites.end(), [&](const Sprite &other) {
                    return other.model && field<uint64_t>(other.data, 0xc) == cid && other.plane == s.plane;
                }))
                continue;
        }
        // Unrotated status/speech icons can share the body's Cid and plane.
        // They must not enter the rotated body bitmap: an icon below the
        // rotated canvas would become its lowest pixel and lift the body.
        groups[cid ^ (uint64_t(uint16_t(s.plane - s.level * planeRange)) << 48) ^ (s.lying ? 1ull << 47 : 0)]
            .push_back(i);
    }
    for (auto &group : groups) {
        auto &entries = group.second;
        auto &base = sprites[entries.front()];
        auto cid = field<uint64_t>(base.data, 0xc);
        const bool actorGroup = uint32_t(cid) == 1;
        auto result = !modelsEnabled ? CharacterResult::Disabled :
                      !allowCharacterModels ? CharacterResult::ViewerAmbiguous :
                      base.plane != -4 ? CharacterResult::OtherPlane :
                      base.lying || base.quarterTurn ? CharacterResult::Pose :
                      !base.anchor.icon ? CharacterResult::Anchor : CharacterResult::NoChest;
        // Mob layers (body, clothes, held items) and flat objects can have
        // directional art. Structural geometry already has its own world axes.
        // A rejected portable-only canvas must use the actually received
        // artwork, not a camera-picked alternate of a labeled sibling. A
        // real structure/machine owner retains all its established behavior.
        const bool nativeStandalone = !rejectedStandalone.empty() && rejectedStandalone.count(supportCid(base.data)) &&
            std::none_of(entries.begin(), entries.end(), [&](unsigned i) {
                const auto &s=sprites[i];
                return s.kind || s.model || s.mech || s.barSign || s.griddle || s.stove || s.shutter || s.stairMarker;
            });
        bool billboard = !nativeStandalone && firstPerson && cid != selfCid && (uint32_t(cid) == 1 || uint32_t(cid) == 2);
        unsigned sharedMask = 0xff;
        bool directional = false, wallFront = false;
        uint64_t hash = 14695981039346656037ull;
        float left = base.x, top = base.y, right = base.x, bottom = base.y;
        const bool characterCandidate = characterModels && uint32_t(cid) == 1 && base.plane == -4 &&
                base.anchor.icon && !base.lying && !base.quarterTurn;
        // Only an explicit existing aggregate-report path enables this
        // metadata-only observation in the loop already examining layers.
        std::optional<CharacterReasonDetails::TorsoEvidence> torsoEvidence;
        if (characterCandidate && detailedReport) torsoEvidence.emplace();
        CharacterReasonReport::Failure reportFailure{};
        bool hasChest = false, hasBodyFacing = false, hasHeadFacing = false;
        unsigned nativeBodyFacing = 0xff, valid = 0;
        if (characterCandidate)
            hash = mixHash(hash, entries.size());
        for (auto index : entries) {
            auto &s = sprites[index];
            // Furniture and doors can start with a generic underlay.
            if (uint32_t(cid) == 2 && s.kind)
                billboard = false;
            auto t = texture(device, icons, pixels, field<unsigned>(s.data, 0));
            if (!t) {
                if (torsoEvidence) torsoEvidence->observe({bool(s.color>>24),false,false,false,false,false,false,false,false,false});
                if (characterCandidate) {
                    hash = mixHash(hash, ~0ull);
                    hash = mixHash(hash, field<unsigned>(s.data, 0));
                    hash = mixHash(hash, s.color);
                }
                continue;
            }
            ++valid;
            if (characterCandidate) {
                hash = mixHash(hash, unsigned(s.kind) | (unsigned(s.unsupportedCharacterTransform) << 8));
                hash = mixHash(hash, t->w | (uint64_t(t->h) << 32));
                hasChest |= (s.color >> 24) && t->characterHint.role == CharacterLayers::Role::Body &&
                            t->characterHint.region == CharacterLayers::Region::Chest;
                if (torsoEvidence && (s.color>>24)) torsoEvidence->observe({true,true,t->hasSourceAlpha,
                    field<const float *>(s.data,0xa4)!=nullptr,t->characterHint.role==CharacterLayers::Role::Body&&
                    t->characterHint.region!=CharacterLayers::Region::Chest&&t->characterHint.region!=CharacterLayers::Region::None,
                    t->characterHint.role==CharacterLayers::Role::Unknown,t->w==32&&t->h==32,
                    (s.color&0xffffffu)!=0xffffffu,s.x!=base.anchor.x||s.y!=base.anchor.y,t->tinyCharacterDetail});
                if ((s.color >> 24) == 255 && t->hasSourceAlpha &&
                        t->characterHint.role == CharacterLayers::Role::Body) {
                    const float *m = field<const float *>(s.data,0xa4);
                    if (!m || (m[3] == 0.f && m[7] == 0.f && m[11] == 0.f &&
                               m[15] == 1.f && m[19] == 0.f)) {
                        hasBodyFacing = true;
                        hasHeadFacing |= t->characterHint.region == CharacterLayers::Region::Head;
                        nativeBodyFacing &= t->characterHint.mask;
                    }
                }
            }
            if (!nativeStandalone && (t->kind == 14 || t->kind == 36 || t->kind == 63) && !t->nativeArt.empty())
                wallFront = true;
            if (billboard && t->directions && !s.kind &&
                    !(characterCandidate && t->nativeOnlyCharacterOverlay)) {
                // A symmetric layer can use an unambiguous sibling's direction.
                unsigned common = sharedMask & t->directions->mask;
                if (common)
                    sharedMask = common;
                directional = true;
            }
            left = std::min(left, s.x);
            top = std::min(top, s.y);
            right = std::max(right, s.x + t->w);
            bottom = std::max(bottom, s.y + t->h);
            hash = mixHash(hash, t->hash);
            hash = mixHash(hash, s.color);
            hash = mixHash(hash, uint32_t(int(s.x - base.x)) | (uint64_t(uint32_t(int(s.y - base.y))) << 32));
            auto matrix = field<const float *>(s.data, 0xa4);
            if (characterCandidate)
                hash = mixHash(hash, matrix != nullptr);
            if (matrix)
                for (unsigned j = 0; j < 20; ++j) {
                    uint32_t bits;
                    memcpy(&bits, matrix + j, 4);
                    hash = mixHash(hash, bits);
                }
        }
        if (!valid || right <= left || bottom <= top || right - left > 512 || bottom - top > 512) {
            rejectFacing(base, entries);
            if (actorGroup)
                characterReport().record(valid ? CharacterResult::Bounds : CharacterResult::MissingTexture);
            continue;
        }
        if (!hasBodyFacing || !hasHeadFacing) nativeBodyFacing = 0;
        auto &composite = appearances[group.first];
        unsigned width = unsigned(right - left), height = unsigned(bottom - top);
        auto compose = [&](Texture &composite, uint64_t hash, bool fromCamera, bool extrasOnly = false) {
            composite.checked = frames;
            if (composite.gpu && composite.hash == hash && composite.w == width && composite.h == height)
                return;
            composite.rgba.assign(size_t(width) * height * 4, 0);
            composite.alpha.resize(size_t(width) * height);
            std::vector<unsigned char> frame;
            for (auto index : entries) {
                auto &s = sprites[index];
                auto t = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                if (!t)
                    continue;
                if (extrasOnly && !extraCharacterLayer(s,*t,base.anchor,nativeBodyFacing))
                    continue;
                const unsigned char *rgba = t->rgba.data();
                if (!fromCamera && wallFront && !t->nativeArt.empty())
                    rgba = t->nativeArt.data();
                if (fromCamera && s.viewOffset != DirectionalViews::original &&
                        !(characterCandidate && t->nativeOnlyCharacterOverlay)) {
                    if (!s.viewOffset)
                        continue; // This overlay is hidden on the visible side.
                    if (DirectionalViews::index().decode(s.viewOffset, t->w * t->h, frame))
                        rgba = frame.data();
                }
                auto matrix = field<const float *>(s.data, 0xa4);
                for (unsigned y = 0; y < t->h; ++y)
                    for (unsigned x = 0; x < t->w; ++x) {
                        auto src = rgba + (y * t->w + x) * 4;
                        float input[4] = {src[0] / 255.f, src[1] / 255.f, src[2] / 255.f, src[3] / 255.f},
                              color[4];
                        for (int c = 0; c < 4; ++c) {
                            color[c] = input[c];
                            if (matrix) {
                                color[c] = matrix[16 + c];
                                for (int j = 0; j < 4; ++j)
                                    color[c] += input[j] * matrix[j * 4 + c];
                            }
                            color[c] = std::clamp(color[c], 0.f, 1.f) * ((s.color >> (c * 8)) & 255) / 255.f;
                        }
                        unsigned px = unsigned(s.x - left) + x, py = unsigned(s.y - top) + y;
                        auto dst = composite.rgba.data() + (py * width + px) * 4;
                        float alpha = color[3], oldAlpha = dst[3] / 255.f,
                              newAlpha = alpha + oldAlpha * (1 - alpha);
                        if (newAlpha > 0)
                            for (int c = 0; c < 3; ++c)
                                dst[c] = static_cast<unsigned char>(
                                    std::clamp((color[c] * alpha + dst[c] / 255.f * oldAlpha * (1 - alpha)) /
                                                   newAlpha,
                                               0.f, 1.f) *
                                        255.f +
                                    .5f);
                        dst[3] = static_cast<unsigned char>(newAlpha * 255.f + .5f);
                    }
            }
            if (composite.gpu && (composite.w != width || composite.h != height)) {
                composite.gpu->Release();
                composite.gpu = nullptr;
            }
            composite.w = width;
            composite.h = height;
            composite.hash = hash;
            if (!composite.gpu)
                device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &composite.gpu,
                                      nullptr);
            bool curtain =
                std::any_of(entries.begin(), entries.end(), [&](size_t i) { return sprites[i].kind == 37; });
            D3DLOCKED_RECT lock = {};
            if (composite.gpu && SUCCEEDED(composite.gpu->LockRect(0, &lock, nullptr, 0))) {
                for (unsigned y = 0; y < height; ++y)
                    for (unsigned x = 0; x < width; ++x) {
                        auto src = composite.rgba.data() + (y * width + x) * 4;
                        auto dst = static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch + x * 4;
                        dst[0] = src[2];
                        dst[1] = src[1];
                        dst[2] = src[0];
                        dst[3] = curtain && src[3] > 8 ? 255 : src[3];
                        composite.alpha[y * width + x] = src[3];
                    }
                if (SUCCEEDED(composite.gpu->UnlockRect(0)))
                    return;
            }
            // A failed upload must not leave a stale/blank texture marked usable.
            if (composite.gpu) {
                composite.gpu->Release();
                composite.gpu = nullptr;
            }
        };
        // Keep the north-up minimap and native overlays independent of the
        // viewer. Recompose the 3D variant only when a selected frame changes.
        compose(composite, hash, false);
        if (!composite.gpu) {
            rejectFacing(base, entries);
            if (actorGroup) characterReport().record(CharacterResult::Upload);
            continue;
        }
        // Wall fronts are fixed. The original composite locates the mounting
        // edge, even when a side-facing lamp gets a horizontal front.
        uint64_t viewHash = hash;
        bool changed = firstPerson && wallFront;
        const bool actor = uint32_t(cid) == 1 && base.anchor.icon;
        if (billboard && directional && !wallFront) {
            float dx = eyeX - (actor ? base.anchor.cx() : (left + right) * .5f);
            float dy = eyeY - (actor ? base.anchor.cy() : (top + bottom) * .5f);
            DirectionalViews::Observer observer(dx, dy);
            for (auto index : entries) {
                auto &s = sprites[index];
                auto t = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                if (t && t->directions && !s.kind &&
                        !(characterCandidate && t->nativeOnlyCharacterOverlay))
                    s.viewOffset = observer.select(*t->directions, sharedMask);
                changed |= s.viewOffset != DirectionalViews::original;
                viewHash = mixHash(viewHash, s.viewOffset);
            }
        }
        // Keep the original native composite for the 2D minimap and fallback.
        // Do not discard speech or items just because their owner is a model.
        if (characterCandidate) {
            if (width > 96 || height > 96) {
                result = CharacterResult::Bounds;
            } else {
                auto model = prepareCharacter(device, icons, pixels, sprites, entries, group.first, hash,
                                              hasChest, nativeBodyFacing, &result, detailedReport?&reportFailure:nullptr);
                if (model && model->hasExtras) {
                    compose(model->extras, viewHash, true, true);
                    if (!model->extras.gpu) {
                        result = CharacterResult::Upload;
                        model = nullptr;
                    }
                }
                base.character = model;
            }
        }
        if (actorGroup)
            characterReport().record(result,base.character && base.character->presetRoles != 0,
                base.character && std::any_of(base.character->approximateColorRoles.begin(),
                    base.character->approximateColorRoles.end(),[](unsigned roles){return roles!=0;}),
                base.character && std::any_of(base.character->borrowedGarmentRoles.begin(),
                    base.character->borrowedGarmentRoles.end(),[](unsigned roles){return roles!=0;}),
                base.character && base.character->neutralEye!=CharacterLayers::NativeIris::None,
                torsoEvidence?&*torsoEvidence:nullptr,detailedReport?&reportFailure:nullptr,
                base.character && std::any_of(base.character->approximateOpacityRoles.begin(),
                    base.character->approximateOpacityRoles.end(),[](unsigned roles){return roles!=0;}),
                base.character&&!base.character->backpackFaces.empty(),
                base.character&&base.character->backpackVariantApproxSides,
                base.character&&base.character->backpackApproxCaps,
                base.character&&base.character->backpackReceipt&&base.character->backpackFaces.empty());
        // A failed model-enabled mob body must retain the already composed
        // native receipt. Camera-selected layer aliases are not coherent
        // evidence for a complete actor that failed admission.
        const bool strictFallback = result == CharacterResult::ExactShell ||
            result == CharacterResult::PresetProof || result == CharacterResult::GarmentView;
        if (CharacterFallback::cameraComposite(changed, base.character != nullptr,
                modelsEnabled, actorGroup && base.plane == -4, strictFallback)) {
            auto &view = viewAppearances[group.first];
            compose(view, viewHash, true);
            if (view.gpu)
                base.viewAppearance = &view;
        }
        // A native flattened group may start with a mask/underlay. Keep the
        // geometry of its actual door, window or furniture artwork.
        unsigned char kind = 0, axis = 0;
        auto rank = [](unsigned char k) {
            return k == 6 || k == 2 ? 100
                   : k == 1         ? 90
                   : k == 45        ? 85
                   : k == 15 || k == 18 || k == 21 || k == 22 || k == 23 || k == 25 || k == 27 || k == 28 ||
                           k == 29 || k == 31 || k == 37 || k == 40 || k == 41 || k == 42 || k == 43 ||
                           k == 44 || k == 46
                       ? 80
                   : k == 53                      ? 80
                   : k == 8 || k == 24 || k == 51 ? 75
                   : k == 11 || k == 3            ? 70
                                                  : 10;
        };
        for (auto index : entries)
            if (sprites[index].kind) {
                if (!kind || rank(sprites[index].kind) > rank(kind)) {
                    kind = sprites[index].kind;
                    axis = sprites[index].axis;
                } else if (sprites[index].kind == kind && !axis)
                    axis = sprites[index].axis;
            }
        // A composite may start with an underlay. Keep the model's UVs
        // anchored to the source rectangle inside the final tinted bitmap.
        const Sprite *owner = nullptr;
        for (auto index : entries) {
            auto &layer = sprites[index];
            if (StructureModels::prefer(layer.model, owner ? owner->model : nullptr))
                owner = &layer;
        }
        if (owner && owner->model->kind == StructureModels::portableItem) {
            // New small models skin precisely one native canvas. Preserve
            // labels, stack markers and other visible layers that don't fit it
            // as original sprites rather than silently dropping them.
            bool safe = true;
            for (auto index : entries) {
                const auto &layer = sprites[index];
                if (!(layer.color >> 24))
                    continue;
                auto t = texture(device, icons, pixels, field<unsigned>(layer.data, 0));
                const float *matrix = field<const float *>(layer.data, 0xa4);
                if (t && !t->hasSourceAlpha && !matrix)
                    continue;
                // The exact pinned power-cell grown_wires overlay extends
                // outside both small/big battery meshes. Keep the original
                // full loose composite rather than clip visible red wires.
                constexpr uint64_t grownCellWires=0xb2f71625fb82e7b8ull;
                if (!t || t->hash==grownCellWires || layer.unsupportedCharacterTransform || layer.quarterTurn ||
                        layer.x < owner->x || layer.y < owner->y ||
                        layer.x + t->w > owner->x + owner->model->width ||
                        layer.y + t->h > owner->y + owner->model->height ||
                        (layer.model && layer.model != owner->model)) {
                    safe = false;
                    break;
                }
            }
            if (!safe) {
                for (auto index : entries) {
                    auto &layer = sprites[index];
                    if (layer.kind == StructureModels::portableItem) {
                        layer.kind = layer.axis = 0;
                        layer.model = nullptr;
                    }
                }
                owner = nullptr;
                base.model = nullptr;
                base.kind = base.axis = 0;
                kind = axis = 0;
            }
        }
        for (auto index : entries) {
            const auto &layer = sprites[index];
            base.mech = std::max(base.mech, layer.mech);
            base.griddle |= layer.griddle;
            base.stove |= layer.stove;
            base.stairMarker |= layer.stairMarker;
            base.barSign |= layer.barSign;
            base.shutter |= layer.shutter;
        }
        if (base.character) {
            base.kind = base.axis = 0;
            base.model = nullptr; // Known actor geometry supersedes inherited sprite-kind hints.
        } else if (base.mech) {
            base.kind = 0;
            base.model = nullptr;
        } else if (base.barSign) {
            base.kind = 14;
            base.model = nullptr;
        } else if (actor && kind == 30 && std::any_of(entries.begin(), entries.end(), [&](unsigned i) {
                       return sprites[i].kind == 0;
                   })) {
            // A speech bubble must not reclassify its speaker as a status icon.
            base.kind = 0;
        } else if (owner) {
            base.model = owner->model;
            base.modelX = owner->x - left;
            base.modelY = owner->y - top;
            base.kind = base.model->kind;
            base.axis = owner->axis;
            if(base.model->kind==StructureModels::floorDevice&&base.model->facing==0&&
                    VentPlan::owns(base.model->hash)&&
                    !base.model->turnable&&base.model->width==32&&base.model->height==32&&
                    entries.size()>1&&base.modelX==std::floor(base.modelX)&&base.modelY==std::floor(base.modelY)) {
                const auto *art=texture(device,icons,pixels,field<unsigned>(owner->data,0));
                if(art) {
                    base.viewAppearance=nullptr; // fixed plan must use received native art.
                    base.floorPlanExtras=prepareFloorPlanExtras(composite,*art,
                        int(base.modelX),int(base.modelY));
                }
            }
        } else if (kind) {
            base.kind = kind;
            base.axis = axis;
        }
        for (auto index : entries)
            if (sprites[index].panelEdge) {
                base.panelEdge = sprites[index].panelEdge;
                break;
            }
        for (auto index : entries) {
            base.emissive |= sprites[index].emissive;
            base.windowDoor |= sprites[index].windowDoor;
            base.doorOpen |= sprites[index].doorOpen;
            base.doubleDoor |= sprites[index].doubleDoor;
            base.doorOffset = std::max(base.doorOffset, sprites[index].doorOffset);
        }
        base.x = left;
        base.y = top;
        base.color = 0xffffffff;
        base.appearance = &composite;
        for (auto index : entries)
            if (sprites[index].lying) {
                base.lying = true;
                base.lyingTurn = sprites[index].lyingTurn;
                break;
            }
        for (unsigned j = 1; j < entries.size(); ++j)
            sprites[entries[j]].color = 0;
    }
    // Apply the aggregate after all compositing attempts, so a failed or
    // cross-plane sibling cannot leave an earlier group eligible.
    if (!facingGroups.empty())
        for (auto &s : sprites) {
            if (!s.model || !s.model->turnable || !(s.color >> 24))
                continue;
            auto i = facingGroups.find(facingObjectKey(s));
            s.facePlayerEligible = i != facingGroups.end() && i->second.allSingle && i->second.visible;
        }
}
static bool nativeText(void *driver, const Sprite &s, Texture &t) {
    // Maptext has its own HTML raster cache; +CC is only the ordinary icon.
    // This pinned ABI is the same cache lookup used by native DrawMapText.
    using GetText = int(__thiscall *)(void *, const char *, unsigned, unsigned, const void *, void *);
    static auto getText = reinterpret_cast<GetText>(
        reinterpret_cast<uintptr_t>(GetModuleHandleW(L"byondwin.dll")) + ByondAbi::getMapText);
    auto html = field<const char *>(s.data, 0x18);
    unsigned width = field<uint16_t>(s.data, 0x20), height = field<uint16_t>(s.data, 0x22);
    if (!html || !width || !height)
        return false;
    unsigned char draw[20] = {};
    if (getText(driver, html, width, height, s.data + 0xc, draw) != 1)
        return false;
    auto gpu = field<IDirect3DTexture9 *>(draw, 0);
    D3DSURFACE_DESC desc;
    if (!gpu || FAILED(gpu->GetLevelDesc(0, &desc)))
        return false;
    t.gpu = gpu;
    gpu->AddRef();
    t.w = desc.Width;
    t.h = desc.Height;
    t.textX = float(field<int16_t>(s.data, 0x1c) + field<int16_t>(draw, 4));
    t.textY = float(field<int16_t>(s.data, 0x1e) + field<int16_t>(draw, 6));
    return true;
}
static void walk(const unsigned char *buffer, unsigned count, unsigned capacity, unsigned index, float x,
                 float y, DWORD color, std::vector<Sprite> &out, std::vector<unsigned char> &seen,
                 unsigned depth, int parent = -1, bool lying = false, float lyingTurn = 0,
                 bool quarterTurn = false, AtomAnchor anchor = {}, bool unsupportedCharacterTransform = false) {
    if (index >= capacity || depth > 32 || seen[index])
        return;
    seen[index] = 1;
    auto icon = buffer + index * stride;
    x += field<int16_t>(icon, 0x4c);
    y += field<int16_t>(icon, 0x4e);
    if (field<unsigned>(icon, 8) & 0x30) {
        PixelPoint edge = {};
        if (screenEdge && graphicsWindow)
            screenEdge(graphicsWindow, &edge, icon);
        x += edge.x;
        y += edge.y;
    }
    color = multiply(color, field<DWORD>(icon, 0x2c));
    // Some actors have a transform-only parent with no drawable bitmap.
    // Its pose still applies to every body/garment child.
    if (field<unsigned>(icon, 8) & 0x200) {
        float a = field<float>(icon, 0x8c), b = field<float>(icon, 0x90), d = field<float>(icon, 0x98),
              e = field<float>(icon, 0x9c);
        unsupportedCharacterTransform |= !(std::abs(a - 1.f) < .0001f && std::abs(e - 1.f) < .0001f &&
                std::abs(b) < .0001f && std::abs(d) < .0001f);
        quarterTurn =
            std::isfinite(b) && std::isfinite(d) && std::abs(b) > std::abs(a) && std::abs(d) > std::abs(e);
        if (field<uint32_t>(icon, 0xc) == 1) {
            lying = quarterTurn;
            lyingTurn = std::atan2(d, a);
        }
    }
    int rawPlane = field<int16_t>(icon, 0x24), level = planeOffset(rawPlane), plane = truePlane(rawPlane);
    auto type = field<uint32_t>(icon, 0xc);
    if ((type == 1 || type == 2) && (!anchor.icon ||
        field<uint64_t>(anchor.icon,0xc) != field<uint64_t>(icon,0xc) ||
        field<int16_t>(anchor.icon,0x24) != rawPlane))
        anchor = {icon,x,y};
    // HUD planes use native screen coordinates; world planes have tile coordinates.
    if (plane == -21 || plane == -20 || plane == -10 || (plane >= -6 && plane <= -2) ||
        (plane >= 4 && plane <= 6) || plane == 10 || plane == 11 || plane == 25 || plane == 34 ||
        plane == 35 || plane == 40 || plane == 41)
        if (!(field<unsigned char>(icon, 0x28) & 0x80) &&
            (field<unsigned>(icon, 0) < 65535 || field<void *>(icon, 0x18))) {
            out.push_back({icon, x, y, plane, unsigned(out.size()), color, parent});
            out.back().level = level;
            out.back().lying = lying;
            out.back().lyingTurn = lyingTurn;
            out.back().unsupportedCharacterTransform = unsupportedCharacterTransform;
            out.back().quarterTurn = quarterTurn;
            out.back().anchor = anchor;
            parent = int(out.size()) - 1;
        }
    unsigned first = field<uint16_t>(icon, 0xae), end = field<uint16_t>(icon, 0xb0);
    if (first > end || end > capacity)
        return;
    for (unsigned i = first; i < end; ++i)
        walk(buffer, count, capacity, i, x, y, color, out, seen, depth + 1, parent, lying, lyingTurn,
             quarterTurn, anchor, unsupportedCharacterTransform);
}
struct Camera {
    float width, height;
    FirstPersonView view = GetFirstPersonView();
    float eyeX = 0, eyeY = 0, eyeZ = 24, clipDepth = 640.f;
    // Map position before smoothing, shared by the minimap and model facing.
    float playerX = eyeX, playerY = eyeY;
    struct Rotation {
        float yaw = 0, pitch = 0, sy = 0, cy = 1, sp = 0, cp = 1;
    };
    mutable Rotation rotation = {};
    float focal() const {
        return width * .5f / std::tan(.829031394f);
    } // 95 degree horizontal FOV.
    void projectEye(Vertex &vertex) const {
        float inverse = 1.f / std::max(.001f, vertex.cz);
        vertex.x = width * .5f + vertex.cx * focal() * inverse - .5f;
        vertex.y = height * .5f - vertex.cy * focal() * inverse - .5f;
        vertex.z = 640.f / 638.75f * (1.f - 1.25f * inverse);
        vertex.rhw = inverse;
    }
    Vertex project(float x, float y, float z, float u, float v, DWORD color) const {
        if (view.enabled) {
            float dx = x - eyeX, dy = y - eyeY, dz = z - eyeZ;
            // Thousands of vertices share one camera orientation.
            if (rotation.yaw != view.yaw || rotation.pitch != view.pitch)
                rotation = {view.yaw, view.pitch, std::sin(view.yaw), std::cos(view.yaw),
                            std::sin(view.pitch), std::cos(view.pitch)};
            float forward = dx * rotation.sy - dy * rotation.cy;
            Vertex vertex = {0, 0, 0, 1, color, u, v};
            vertex.cx = dx * rotation.cy + dy * rotation.sy;
            vertex.cy = dz * rotation.cp - forward * rotation.sp;
            vertex.cz = forward * rotation.cp + dz * rotation.sp;
            vertex.cameraVertex = true;
            projectEye(vertex);
            return vertex;
        }
        float dy = y - height * .5f;
        // North is farther from the camera, screen Y is downward.
        // Post-projection depth must be affine in reciprocal distance; linear
        // distance lets pixel-sized side faces cut through the front artwork.
        float distance = 800.f - dy * .60f - z * .80f;
        float scale = 800.f / std::max(80.f, distance);
        return {width * .5f + (x - width * .5f) * scale - .5f,
                height * .52f + (dy * .80f - z * .60f) * scale - .5f,
                std::clamp(1.05f - 84.f / std::max(80.f, distance), 0.f, .99f),
                1.f / std::max(80.f, distance),
                color,
                u,
                v};
    }
};
// A seated pilot disappears from the map. Only an occupied chassis in
// the centre of the view can take the place of the local mob.
static uint64_t locateViewer(Camera &camera, const std::vector<Sprite> &sprites, uint64_t preferred = 0,
                             bool stable = false, bool *ambiguous = nullptr) {
    const float cx = camera.width * .5f, cy = camera.height * .5f;
    camera.eyeX = cx;
    camera.eyeY = cy;
    camera.eyeZ = 24;
    float best = 32.f * 32.f;
    uint64_t viewer = 0;
    MechDrive mode = MechDrive::none;
    bool tied = false;
    for (const auto &s : sprites) {
        if (s.plane != -4 || s.level != currentLevel || !s.anchor.icon || !(s.color >> 24))
            continue;
        bool mech = camera.view.enabled && s.mech >= 2;
        if (!mech && (field<uint32_t>(s.data, 0xc) != 1 || (stable && s.kind == 30)))
            continue;
        float x = s.anchor.cx(), y = mech ? s.anchor.y + s.anchor.height() - 16 : s.anchor.cy();
        float dist = (x - cx) * (x - cx) + (y - cy) * (y - cy);
        // A visible player on the same tile wins a tie with another
        // player's vehicle. A neighbouring mech must never steal the view.
        bool preferMob = !mech && mode != MechDrive::none;
        const uint64_t candidate = field<uint64_t>(s.data, 0xc);
        if ((mech && dist > 8.f * 8.f) || dist > best)
            continue;
        if (dist == best && !preferMob) {
            if (!stable || !viewer || candidate == viewer || (mech && mode == MechDrive::none))
                continue;
            if (viewer == preferred)
                continue; // Already selected the previously confirmed visible viewer.
            if (candidate != preferred) {
                tied = true;
                continue;
            }
            // A stable, already-known candidate wins only an otherwise exact tie.
            // With no such evidence, retain camera behaviour and disable modelled
            // characters this frame instead of assigning somebody else's body to self.
        }
        tied = false;
        best = dist;
        viewer = candidate;
        camera.eyeX = x;
        camera.eyeY = y;
        camera.eyeZ = mech ? 32.f : 24.f;
        mode = !mech ? MechDrive::none : s.mech == 3 ? MechDrive::cardinal : MechDrive::standard;
    }
    SetFirstPersonDrive(mode);
    if (ambiguous)
        *ambiguous = tied;
    return viewer;
}
// BYOND scrolls the map under the player. Measure motion relative to a
// stationary turf shared by both frames, even when the eye stays centred.
struct CameraMotion {
    void *window = nullptr;
    uint64_t viewer = 0, turf = 0;
    int level = 0;
    double timeMs = 0;
    float floorX = 0, floorY = 0, eyeX = 0, eyeY = 0;
    float lagX = 0, lagY = 0;

    void update(Camera &camera, const std::vector<Sprite> &sprites, uint64_t self, double nowMs) {
        camera.playerX = camera.eyeX;
        camera.playerY = camera.eyeY;
        const Sprite *previous = nullptr, *nearest = nullptr;
        float best = 1e30f;
        for (const auto &s : sprites) {
            if (s.plane != -6 || s.level != currentLevel || field<unsigned char>(s.data, 0xc) != 3)
                continue; // Only turfs, not movable floor overlays.
            if (!previous && field<uint64_t>(s.data, 0xc) == turf)
                previous = &s;
            float dx = s.x + 16 - camera.eyeX, dy = s.y + 16 - camera.eyeY;
            if (dx * dx + dy * dy < best) {
                nearest = &s;
                best = dx * dx + dy * dy;
            }
        }
        if (!camera.view.enabled || !nearest) {
            *this = {};
            return;
        }

        double dt = nowMs - timeMs;
        bool continuous = previous && window == graphicsWindow && level == currentLevel && viewer == self &&
                          dt > 0 && dt < 120;
        if (continuous) {
            float scrollX = floorX - previous->x, scrollY = floorY - previous->y;
            TraceFirstPersonSceneShift(turf, scrollX, scrollY, currentLevel);
            float dx = camera.eyeX - eyeX + scrollX, dy = camera.eyeY - eyeY + scrollY;
            continuous = std::abs(dx) <= 32 && std::abs(dy) <= 32;
            if (continuous) {
                // 30 ms time constant. Bound the trailing distance to keep
                // the viewpoint inside the player's tile on abrupt steps.
                float decay = std::exp(-float(dt) / 30.f);
                lagX = (lagX + dx) * decay;
                lagY = (lagY + dy) * decay;
                float lag = std::sqrt(lagX * lagX + lagY * lagY);
                if (lag > 12) {
                    lagX *= 12 / lag;
                    lagY *= 12 / lag;
                } else if (lag < .05f)
                    lagX = lagY = 0;
            }
        }
        if (!continuous)
            lagX = lagY = 0;
        window = graphicsWindow;
        viewer = self;
        level = currentLevel;
        timeMs = nowMs;
        turf = field<uint64_t>(nearest->data, 0xc);
        floorX = nearest->x;
        floorY = nearest->y;
        eyeX = camera.eyeX;
        eyeY = camera.eyeY;
        camera.eyeX -= lagX;
        camera.eyeY -= lagY;
    }
};
static const Camera *activeCamera = nullptr;
// A native MapIcon is not a six/seven-row texture atlas. Prefer the actual
// received composite texel at that body coordinate; when the new view shows
// its opposite side, find a nearest opaque point on the very same 32px actor.
// This never looks outside the native icon or at another Cid.
static bool nearestNativeCharacterPixel(const Sprite &s, unsigned x, unsigned y, float &outX, float &outY) {
    unsigned nx=x%CharacterLayers::cell,ny=y%CharacterLayers::cell;
    // Eye material glyphs occupy spare atlas coordinates, not the native
    // torso. A hit on the actual or artistic eye still resolves only to an
    // opaque pixel of this same already visible native head/actor.
    if(s.character && y/CharacterLayers::cell==CharacterLayers::eyeRow &&
            ny>=CharacterLayers::eyeArtY && ny<CharacterLayers::eyeArtY+CharacterLayers::eyeArtHeight) {
        using namespace CharacterLayers;
        NativeIris iris=NativeIris::None;
        if(nx>=eyeArtX(NativeIris::Left)&&nx<eyeArtX(NativeIris::Left)+eyeArtWidth) iris=NativeIris::Left;
        if(nx>=eyeArtX(NativeIris::Right)&&nx<eyeArtX(NativeIris::Right)+eyeArtWidth) iris=NativeIris::Right;
        if(iris!=NativeIris::None) {
            constexpr unsigned cardinalFor[]={0,1,2,3,0,0,1,1};
            const int native=irisX(iris,cardinalFor[s.character->facing&7u]);
            nx=native>=0?unsigned(native):15u;
            ny=6;
        }
    }
    if(s.character && y/CharacterLayers::cell==CharacterLayers::eyeRow &&
            nx>=CharacterLayers::mouthArtX&&nx<CharacterLayers::mouthArtX+CharacterLayers::mouthArtWidth&&
            ny>=CharacterLayers::mouthArtY&&ny<CharacterLayers::mouthArtY+CharacterLayers::mouthArtHeight) {
        constexpr unsigned cardinalFor[]={0,1,2,3,0,0,1,1};
        const int native=CharacterLayers::featureX(cardinalFor[s.character->facing&7u]);
        nx=native>=0?unsigned(native):15u;
        ny=8;
    }
    const float nativeX = s.anchor.x + nx + .5f;
    const float nativeY = s.anchor.y + ny + .5f;
    if (!s.appearance)
        return false; // No native opaque pixel to authorize this mesh hit.
    const auto &native = *s.appearance;
    if (!native.w || !native.h || native.alpha.size() != size_t(native.w) * native.h)
        return false;
    const int left = std::max(0, int(std::ceil(s.anchor.x - s.x - .5f)));
    const int top = std::max(0, int(std::ceil(s.anchor.y - s.y - .5f)));
    const int right = std::min(int(native.w), int(std::ceil(s.anchor.x + 32.f - s.x - .5f)));
    const int bottom = std::min(int(native.h), int(std::ceil(s.anchor.y + 32.f - s.y - .5f)));
    const int tx = int(std::floor(nativeX - s.x)), ty = int(std::floor(nativeY - s.y));
    int bestX = -1, bestY = -1, best = 0x7fffffff;
    auto sample = [&](int px, int py) { return native.alpha[size_t(py) * native.w + px] > 8; };
    if (tx >= left && tx < right && ty >= top && ty < bottom && sample(tx, ty)) {
        bestX = tx; bestY = ty;
    } else {
        for (int py = top; py < bottom; ++py)
            for (int px = left; px < right; ++px) {
                if (!sample(px, py))
                    continue;
                const int dx = tx - px, dy = ty - py, dist = dx * dx + dy * dy;
                if (dist < best) { best = dist; bestX = px; bestY = py; }
            }
    }
    if (bestX < 0)
        return false;
    outX = s.x + bestX + .5f - s.visualOffsetX;
    outY = s.y + bestY + .5f - s.visualOffsetY;
    return true;
}

static void pickTriangles(const Batch &batch, size_t first, const Sprite &s, const Camera &camera,
                          AimHit &hit, float &nearestDepth) {
    if (!camera.view.enabled || s.plane >= 34 || s.spaceMask)
        return;
    auto &t = *batch.texture;
    float px = camera.width * .5f - .5f, py = camera.height * .5f - .5f;
    for (size_t i = first; i + 2 < batch.vertices.size(); i += 3) {
        auto &a = batch.vertices[i];
        auto &b = batch.vertices[i + 1];
        auto &c = batch.vertices[i + 2];
        float determinant = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
        if (std::abs(determinant) < .00001f)
            continue;
        float wa = ((b.y - c.y) * (px - c.x) + (c.x - b.x) * (py - c.y)) / determinant;
        float wb = ((c.y - a.y) * (px - c.x) + (a.x - c.x) * (py - c.y)) / determinant, wc = 1 - wa - wb;
        // The centre of an item often falls exactly on the two triangles'
        // shared diagonal. Roundoff must not reject both halves of the quad.
        constexpr float edgeTolerance = 1e-5f;
        if (wa < -edgeTolerance || wb < -edgeTolerance || wc < -edgeTolerance)
            continue;
        float inverse = wa * a.rhw + wb * b.rhw + wc * c.rhw;
        if (inverse <= 0)
            continue;
        float distance = 1 / inverse;
        if (distance >= nearestDepth)
            continue;
        float u = (wa * a.u * a.rhw + wb * b.u * b.rhw + wc * c.u * c.rhw) / inverse;
        float v = (wa * a.v * a.rhw + wb * b.v * b.rhw + wc * c.v * c.rhw) / inverse;
        u = (u - t.u0) / (t.u1 - t.u0);
        v = (v - t.v0) / (t.v1 - t.v0);
        unsigned x = unsigned(std::clamp(int(u * t.w), 0, int(t.w) - 1)),
                 y = unsigned(std::clamp(int(v * t.h), 0, int(t.h) - 1));
        if (!t.alpha.empty() && t.alpha[size_t(y) * t.w + x] <= 8)
            continue;
        nearestDepth = distance;
        hit.cid = field<uint64_t>(s.data, 0xc);
        if (s.character && batch.texture == &s.character->texture) {
            if (!nearestNativeCharacterPixel(s, x, y, hit.x, hit.y))
                hit.cid = 0; // Model depth can occlude, but no invented native target.
        } else {
            hit.x = s.x - s.visualOffsetX + x + .5f;
            hit.y = s.y - s.visualOffsetY + y + .5f;
        }
        memcpy(hit.icon, s.data, 216);
        if (field<unsigned>(s.data, 8) & 2)
            hit.cid = 0; // Native mouse_opacity=0 still occludes if its artwork is solid.
    }
}
static void quad(Batch &batch, const Vertex &a, const Vertex &b, const Vertex &c, const Vertex &d) {
    auto map = [&](Vertex vertex) {
        auto &t = *batch.texture;
        vertex.u = t.u0 + vertex.u * (t.u1 - t.u0);
        vertex.v = t.v0 + vertex.v * (t.v1 - t.v0);
        return vertex;
    };
    if (a.cameraVertex && activeCamera) {
        // Clip in camera space before dividing by depth. Geometry crossing the
        // player's eye must not explode into full-screen triangles.
        float tx = activeCamera->width * .5f / activeCamera->focal(),
              ty = activeCamera->height * .5f / activeCamera->focal();
        auto distance = [&](const Vertex &v, int plane) {
            switch (plane) {
            case 0:
                return v.cz - 1.25f;
            case 1:
                return activeCamera->clipDepth - v.cz;
            case 2:
                return v.cz * tx + v.cx;
            case 3:
                return v.cz * tx - v.cx;
            case 4:
                return v.cz * ty + v.cy;
            default:
                return v.cz * ty - v.cy;
            }
        };
        unsigned insideOr = 0, outsideAnd = 63;
        for (auto vertex : {a, b, c, d}) {
            unsigned code = 0;
            for (int plane = 0; plane < 6; ++plane)
                if (distance(vertex, plane) < 0)
                    code |= 1u << plane;
            insideOr |= code;
            outsideAnd &= code;
        }
        if (outsideAnd)
            return;
        if (!insideOr) {
            batch.vertices.insert(batch.vertices.end(), {map(a), map(b), map(c), map(a), map(c), map(d)});
            return;
        }
        std::vector<Vertex> polygon = {a, b, c, d}, next;
        auto mix = [](const Vertex &x, const Vertex &y, float t) {
            Vertex v = x;
            auto lerp = [&](float a0, float a1) { return a0 + (a1 - a0) * t; };
            v.cx = lerp(x.cx, y.cx);
            v.cy = lerp(x.cy, y.cy);
            v.cz = lerp(x.cz, y.cz);
            v.u = lerp(x.u, y.u);
            v.v = lerp(x.v, y.v);
            v.lu = lerp(x.lu, y.lu);
            v.lv = lerp(x.lv, y.lv);
            v.color = 0;
            for (unsigned shift = 0; shift < 32; shift += 8)
                v.color |= DWORD(lerp(float((x.color >> shift) & 255), float((y.color >> shift) & 255)))
                           << shift;
            return v;
        };
        for (int plane = 0; plane < 6 && !polygon.empty(); ++plane) {
            next.clear();
            Vertex previous = polygon.back();
            float pd = distance(previous, plane);
            for (auto v : polygon) {
                float vd = distance(v, plane);
                if ((pd >= 0) != (vd >= 0))
                    next.push_back(mix(previous, v, pd / (pd - vd)));
                if (vd >= 0)
                    next.push_back(v);
                previous = v;
                pd = vd;
            }
            polygon.swap(next);
        }
        for (auto &v : polygon)
            activeCamera->projectEye(v);
        for (size_t i = 1; i + 1 < polygon.size(); ++i)
            batch.vertices.insert(batch.vertices.end(),
                                  {map(polygon[0]), map(polygon[i]), map(polygon[i + 1])});
        return;
    }
    batch.vertices.insert(batch.vertices.end(), {map(a), map(b), map(c), map(a), map(c), map(d)});
}
static CharacterModel::Mask characterParts(unsigned regions) {
    using P = CharacterModel::Part;
    using R = CharacterLayers::Region;
    using CharacterModel::bit;
    CharacterModel::Mask parts = 0;
    if (regions & CharacterLayers::bit(R::Chest))
        parts |= bit(P::Torso) | bit(P::Pelvis);
    if (regions & CharacterLayers::bit(R::Head))
        parts |= bit(P::Head) | bit(P::Neck);
    if (regions & CharacterLayers::bit(R::LeftArm))
        parts |= bit(P::UpperArmL) | bit(P::ForearmL) | bit(P::HandL);
    if (regions & CharacterLayers::bit(R::RightArm))
        parts |= bit(P::UpperArmR) | bit(P::ForearmR) | bit(P::HandR);
    if (regions & CharacterLayers::bit(R::LeftLeg))
        parts |= bit(P::ThighL) | bit(P::ShinL) | bit(P::FootL);
    if (regions & CharacterLayers::bit(R::RightLeg))
        parts |= bit(P::ThighR) | bit(P::ShinR) | bit(P::FootR);
    return parts;
}

static CharacterLayers::Region characterRegion(CharacterModel::Part part) {
    using P = CharacterModel::Part;
    using R = CharacterLayers::Region;
    switch (part) {
    case P::Torso: case P::Pelvis: return R::Chest;
    case P::Head: case P::Neck: return R::Head;
    case P::UpperArmL: case P::ForearmL: case P::HandL: return R::LeftArm;
    case P::UpperArmR: case P::ForearmR: case P::HandR: return R::RightArm;
    case P::ThighL: case P::ShinL: case P::FootL: return R::LeftLeg;
    case P::ThighR: case P::ShinR: case P::FootR: return R::RightLeg;
    default: return R::None;
    }
}
static void drawCharacter(Batch &batch, const Sprite &s, const Camera &camera, bool local) {
    using Role = CharacterLayers::Role;
    using Kind = CharacterClothing::Kind;
    auto &actor = *s.character;
    auto parts = characterParts(actor.regions);
    constexpr float q = .7071067812f;
    constexpr float forwardX[] = {0, 0, 1, -1, q, -q, q, -q}, forwardY[] = {1, -1, 0, 0, q, q, -q, -q};
    float fx = forwardX[actor.facing & 7], fy = forwardY[actor.facing & 7];
    float cx = s.anchor.cx(), cy = s.anchor.cy();
    if (local) {
        // Same actual visible limbs, uniform and shoes as the other players.
        // Keep head and chest out of the eye; the HUD-held item is independent.
        parts = LocalCharacterPose::parts(parts);
        fx = std::sin(camera.view.yaw); fy = -std::cos(camera.view.yaw);
        // Preserve the existing smoothed-eye-relative self presentation.
        // Only the visual self rig changes: a connected affine stance in
        // local coordinates puts its closed waist/upper sleeves behind the
        // view and the boots forward. World camera, collision and aim stay
        // exactly where they were; ordinary scene depth still occludes it.
        cx = camera.eyeX; cy = camera.eyeY;
    }
    float baseZ = s.supportZ + (currentLevel - s.level) * 48.f;
    if (!local) {
        // Broad phase for a whole rig behind/outside the eye. Tall/wide
        // visible hair may exceed the ordinary body's 20px bounding sphere.
        const float radius = actor.hairProfile.valid() ? 25.f : 20.f;
        auto center = camera.project(cx, cy, baseZ + 15.f, 0, 0, 0);
        float tx = camera.width * .5f / camera.focal(), ty = camera.height * .5f / camera.focal();
        if (center.cz < 1.25f - radius || center.cz > camera.clipDepth + radius ||
            std::abs(center.cx) > center.cz * tx + radius * std::sqrt(1.f + tx * tx) ||
            std::abs(center.cy) > center.cz * ty + radius * std::sqrt(1.f + ty * ty))
            return;
    }
    const float eyeX = (camera.eyeX - cx) * fy - (camera.eyeY - cy) * fx;
    const float eyeY = (camera.eyeX - cx) * fx + (camera.eyeY - cy) * fy;
    const float eyeZ = camera.eyeZ - baseZ;
    int row = CharacterLayers::row(Role::Body);
    auto emit = [&](const CharacterModel::Face &sourceFace, bool neutralMouth = false) {
        // Apply the same affine visual self transform to skin and every
        // material shell before culling, perspective and native picking.
        // The nonlocal path keeps the immutable original geometry.
        CharacterModel::Face posed;
        const auto &face=local?(posed=LocalCharacterPose::face(sourceFace)):sourceFace;
        // Each piece is a closed, convex mesh. Do not submit hidden backsides
        // to the expensive eye clipping and CPU picking paths.
        const auto &a = face.p[0], &b = face.p[1], &d = face.p[3];
        const float ax = b.x-a.x, ay = b.y-a.y, az = b.z-a.z;
        const float bx = d.x-a.x, by = d.y-a.y, bz = d.z-a.z;
        float nx = ay*bz-az*by, ny = az*bx-ax*bz, nz = ax*by-ay*bx;
        if (nx*(eyeX-a.x) + ny*(eyeY-a.y) + nz*(eyeZ-a.z) < -.0001f)
            return;
        unsigned col = CharacterModel::atlasColumn(face.side);
        DWORD color = tinted(s.color, face.shade);
        Vertex vertices[4];
        for (int j = 0; j < 4; ++j) {
            auto &p = face.p[j];
            float x = cx + p.x * fy + p.y * fx, y = cy - p.x * fx + p.y * fy;
            // Half-texel inset at the cell edges prevents sampling a neighbour.
            float u = (col * 32.f + std::clamp(face.uv[j].u * 32.f, .5f, 31.5f)) / characterAtlasWidth;
            float v = (row * 32.f + std::clamp(face.uv[j].v * 32.f, .5f, 31.5f)) / characterAtlasHeight;
            vertices[j] = camera.project(x, y, baseZ + p.z, u, v, color);
            vertices[j].lu = x / lightWidth;
            vertices[j].lv = y / lightHeight;
        }
        // Only the already-authorized neutral face patch, never authored
        // lipstick or a covered mouth. Picking consumes these same vertices.
        if (neutralMouth) CharacterModel::filterNeutralMouth(vertices,camera.view.enabled,characterAtlasHeight);
        quad(batch, vertices[0], vertices[1], vertices[2], vertices[3]);
    };
    CharacterModel::emitBody(parts, [&](const CharacterModel::Face &face) {
        row = CharacterLayers::bodyRow(characterRegion(face.part));
        emit(face);
    });
    const bool frontOnlyVisible=eyeY>0.f&&eyeY>=.5f*std::abs(eyeX);
    const unsigned featureSide=eyeY>=std::abs(eyeX)?1u:(eyeX<0.f?4u:8u);
    if(eyeY>=0.f&&(actor.noseSides&featureSide)) {
        row=CharacterLayers::bodyRow(CharacterLayers::Region::Head);
        CharacterModel::emitNose(parts,actor.noseSides,emit);
    }
    row = CharacterLayers::eyeRow;
    if(frontOnlyVisible)CharacterModel::emitMouth(parts,actor.mouthSides,[&](const auto &face){emit(face,true);});
    using E=CharacterModel::EyeSource;
    // Front-only evidence uses the same attached shape as the paired eye
    // for equal frontal proportions. Do not make its outer facets a newly
    // inferred pure-profile or rear eye.
    const E left=!frontOnlyVisible&&actor.eyeNegative==E::Front?E::None:actor.eyeNegative;
    const E right=!frontOnlyVisible&&actor.eyePositive==E::Front?E::None:actor.eyePositive;
    CharacterModel::emitEyes(parts,left,right,emit);
    auto garment = [&](Role r, Kind k) {
        if (actor.roles & CharacterLayers::bit(r)) {
            row = CharacterLayers::row(r);
            CharacterClothing::emit(k, actor.garmentProfiles[static_cast<unsigned>(k)], parts, emit);
        }
    };
    garment(Role::Uniform, Kind::Uniform);
    garment(Role::Outer, Kind::Outer);
    garment(Role::Shoes, Kind::Shoes);
    garment(Role::Gloves, Kind::Gloves);
    garment(Role::Control, Kind::Control);
    if((parts&CharacterModel::bit(CharacterModel::Part::Head))&&
            (actor.roles&CharacterLayers::bit(Role::Headset))&&
            CharacterHeadset::visibleFrom(actor.headsetLeft,eyeX,eyeY)) {
        row=CharacterLayers::headsetRow;
        for(const auto&face:actor.headsetFaces)emit(face);
    }
    if(actor.roles&CharacterLayers::bit(Role::Backpack)) {
        for(const auto&face:actor.backpackFaces)
            if(parts&CharacterModel::bit(face.part)) {
                row=CharacterBackpack::surfaceRow(face,actor.backpackPaintedWalls);
                emit(face);
            }
    }
    if (actor.roles & CharacterLayers::bit(Role::Hair)) {
        row = CharacterLayers::row(Role::Hair);
        CharacterHair::emit(actor.hairProfile, parts, emit);
    }
    garment(Role::Headwear, Kind::Headwear);
    if((parts&CharacterModel::bit(CharacterModel::Part::Head))&&(actor.roles&CharacterLayers::bit(Role::Mask))) {
        row=CharacterLayers::maskRow;
        for(const auto&face:actor.maskFaces)emit(face);
    }
}

// A known held item/speech graphic stays a directional cutout in front of the
// volume. It uses its unmodified source extent (not the atlas grid). All other
// unrecognised potentially covering layers cause whole-appearance fallback.
static void drawCharacterExtras(Batch &batch, const Sprite &s, const Camera &camera) {
    auto &t = *batch.texture;
    const float rx = std::cos(camera.view.yaw), ry = std::sin(camera.view.yaw);
    float dx = camera.eyeX - s.anchor.cx(), dy = camera.eyeY - s.anchor.cy();
    float len = std::sqrt(dx*dx + dy*dy);
    float lift = s.supportZ + (currentLevel - s.level) * 48.f;
    float cx = s.anchor.cx(), cy = s.anchor.cy();
    if (len > .01f) {cx += 5.f * dx/len; cy += 5.f * dy/len;}
    auto project = [&](float u, float v) {
        float x = s.x + t.w * u - s.anchor.cx();
        float z = s.anchor.y + s.anchor.height() - (s.y + t.h * v);
        auto p = camera.project(cx + rx*x, cy + ry*x, lift + z, u, v, tinted(s.color, 1.f));
        p.lu = cx / lightWidth; p.lv = cy / lightHeight;
        return p;
    };
    quad(batch, project(0,0), project(1,0), project(1,1), project(0,1));
}

// Hand artwork comes from the selected HUD slot. Fit its visible pixels in
// render-target space so changes in FOV, canvas padding or aspect cannot
// push the grip off screen. Leave the centre and bottom HUD row clear.
static void heldItem(Batch &hand, unsigned side, DWORD color, float width, float height) {
    const Texture &art = *hand.texture;
    if (!side || (color >> 24) <= 8 || art.alpha.size() != size_t(art.w) * art.h)
        return;
    unsigned left = art.w, top = art.h, right = 0, bottom = 0;
    for (unsigned y = 0; y < art.h; ++y)
        for (unsigned x = 0; x < art.w; ++x)
            if (art.alpha[y * art.w + x] > 8) {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }
    if (left >= right || top >= bottom)
        return;

    // Tilt inward and foreshorten the far end. Preserve the same scale on
    // both axes and limit magnification of very small icons.
    const float w = float(right - left), h = float(bottom - top);
    const float unit = std::min(width, height);
    const float inward = side == 1 ? 1.f : -1.f;
    auto corner = [&](unsigned x, unsigned y) {
        float dx = float(x - left) - w * .5f, dy = float(y - top) - h * .5f;
        float inverse = 1.f / (1.f + .22f * dx / std::max(w, h));
        return Vertex{inward * (.924f * dx + .383f * dy) * inverse,
                      (.924f * dy - .383f * dx) * inverse, 0.f, inverse,
                      color, float(x) / art.w, float(y) / art.h};
    };
    Vertex corners[] = {corner(left, top), corner(right, top), corner(right, bottom), corner(left, bottom)};
    float x0 = corners[0].x, x1 = x0, y0 = corners[0].y, y1 = y0;
    for (const auto &p : corners) {
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    float scale = unit * std::min({.35f / (x1 - x0), .32f / (y1 - y0), .02f});
    for (auto &p : corners) {
        p.x = width * .5f - inward * unit * .235f + (p.x - (x0 + x1) * .5f) * scale - .5f;
        p.y = height * .90f + (p.y - y1) * scale - .5f;
    }
    quad(hand, corners[0], corners[1], corners[2], corners[3]);
}
using TileOrigins = std::unordered_map<int, std::pair<float, float>>;
static TileOrigins findTileOrigins(const std::vector<Sprite> &sprites) {
    TileOrigins origins;
    // Only the first byte of the native Cid identifies a turf. Bytes 13..15
    // can be nonzero. Oversized decals also carry turf Cids but shifted pixels.
    for (const auto &s : sprites) {
        if (s.plane != -6 || field<uint8_t>(s.data, 0xc) != 3 ||
            field<uint16_t>(s.data, 4) != 32 || field<uint16_t>(s.data, 6) != 32 ||
            origins.find(s.level) != origins.end())
            continue;
        origins[s.level] = {s.x - field<int16_t>(s.data, 0x50) * 32.f,
                            s.y + field<int16_t>(s.data, 0x52) * 32.f};
    }
    // A cutaway deck may have no visible floor. The bottom 32 pixels of
    // a locker/crate's native frame occupy its tile, even on a 48px canvas.
    for (const auto &s : sprites) {
        if (s.plane != -4 || (s.kind != 21 && s.kind != 22) || !s.model || !(s.color >> 24) ||
            s.model->width != 32 || origins.find(s.level) != origins.end())
            continue;
        auto icon = s.anchor.icon ? s.anchor.icon : s.data;
        origins[s.level] = {s.x + s.modelX - field<int16_t>(icon, 0x50) * 32.f,
                            s.y + s.modelY + s.model->height - 32.f + field<int16_t>(icon, 0x52) * 32.f};
    }
    return origins;
}
static unsigned cardinalFacing(float dx, float dy, unsigned original);
// One canonical center from the actual model owner rectangle. Native sprite
// offsets and the established tall/storage anchors change the visual pivot,
// not the real click coordinates. The item layout uses this same center.
static std::pair<float, float> modelRotationPivot(const Sprite &s) {
    if (s.doorW)
        return {s.doorX + s.doorW * .5f, s.doorY + 16.f};
    float x = s.x + s.modelX + s.model->width * .5f;
    float y = s.y + s.modelY + s.model->height * .5f;
    if (s.kind == 10 || (s.model->flags & StructureModels::tall))
        y += (s.model->height - 32.f) * .5f;
    return {x, y};
}
// Both mesh projection and the UI-independent placement of visible items
// in/on fixtures must use this same effective orientation. The existing
// topology allowlist remains mandatory; a directionless door is still a door.
static unsigned facingForModel(const Sprite &s, const Camera &camera, float cx, float cy, unsigned nativeFacing) {
    constexpr unsigned fixedFlags = StructureModels::wall | StructureModels::glazing |
                                    StructureModels::door | StructureModels::windoor | StructureModels::firelock;
    if (!camera.view.enabled || !ModelsFacePlayer() || !s.facePlayerEligible || !s.model ||
            !s.model->turnable || (s.model->flags & fixedFlags) || !s.data || field<uint8_t>(s.data, 0xc) != 2)
        return nativeFacing;
    const auto pivot = modelRotationPivot(s);
    cx = pivot.first; cy = pivot.second;
    return cardinalFacing(camera.playerX - cx, camera.playerY - cy, nativeFacing);
}
static unsigned modelFacing(const Sprite &s, const Camera &camera, float cx, float cy) {
    unsigned facing = facingForModel(s, camera, cx, cy, s.model ? s.model->facing : 1);
    return facing >= 1 && facing <= 4 ? facing : 1;
}
static uint64_t tileKey(const Sprite &s) {
    auto icon = s.anchor.icon ? s.anchor.icon : s.data;
    return (uint64_t(uint32_t(s.level)) << 32) | field<uint32_t>(icon, 0x50);
}
static bool isLooseVisual(const Sprite &s) {
    return s.kind == 0 || s.kind == StructureModels::portableItem;
}
// The same actual wall frame can be loose or installed. Keep the existing
// native tile-origin offset check available to the isolated model fixture.
static void resolveMountedModel(Sprite &s) {
    if(s.kind!=StructureModels::mounted)return;
    const float offset=std::max(std::abs(s.x+s.modelX-s.doorX),std::abs(s.y+s.modelY-s.doorY));
    if(s.doorW&&offset>=16.f)s.kind=14;
    else {
        s.kind=0;
        s.model=nullptr;
        s.doorW=0;
    }
}
// Pinned 516.1694 Cid::operator== compares the byte at +0 and dword
// at +4, not the three padding bytes. Use this only for local support
// ownership; preserve actual received Cid bytes for native interaction.
static uint64_t supportCid(const unsigned char *icon) {
    return (uint64_t(field<uint32_t>(icon,0x10))<<32)|field<uint8_t>(icon,0xc);
}

// Exact world art is still not proof of a ground item when it was supplied
// as a character/HUD/container child, or with an unsupported transform.
static bool portableItemCandidate(const Sprite &s, const std::vector<Sprite> &sprites,
                                  const StructureModels::Hint &hint) {
    if (hint.kind != StructureModels::portableItem)
        return true; // Unrelated established structure rules remain unchanged.
    if (hint.flags || hint.turnable || s.plane != -4 || s.kind || s.quarterTurn || s.lying ||
            s.unsupportedCharacterTransform || (s.color >> 24) != 255 || field<uint8_t>(s.data, 0xc) != 2)
        return false;
    const auto cid = field<uint64_t>(s.data, 0xc);
    const auto matrix = field<const float *>(s.data, 0xa4);
    if (matrix && (matrix[3] != 0.f || matrix[7] != 0.f || matrix[11] != 0.f ||
                   matrix[15] != 1.f || matrix[19] != 0.f))
        return false;
    if (FolderFrames::body(hint.hash) && (matrix || s.color != 0xffffffffu || !s.anchor.icon ||
            supportCid(s.anchor.icon) != supportCid(s.data)))
        return false; // Only the five unmodified source appearances are certified.
    for (int i = s.parent; i >= 0; i = sprites[i].parent) {
        const auto &parent = sprites[i];
        if (parent.plane >= 34 || parent.level != s.level)
            return false;
        const unsigned type = field<uint8_t>(parent.data, 0xc);
        if (type == 1 || (type == 2 && field<uint64_t>(parent.data, 0xc) != cid))
            return false;
    }
    return true;
}

static void placeGriddleItems(std::vector<Sprite> &sprites, const Camera &camera) {
    for (const auto &stove : sprites) {
        if (!stove.griddle || stove.plane != -4 || !(stove.color >> 24))
            continue;
        auto base = stove.anchor.icon ? stove.anchor.icon : stove.data;
        uint64_t cid = supportCid(base);
        std::vector<Sprite *> items;
        for (auto &item : sprites) {
            if (item.plane != stove.plane || item.level != stove.level || !(item.color >> 24) ||
                item.griddle || item.mech || field<uint8_t>(item.data, 0xc) != 2 ||
                supportCid(item.data) == cid)
                continue;
            // vis_contents inherits the plane, but retains the item's own Cid.
            // Some scenes flatten the hierarchy to separate map icons.
            bool child = false;
            for (int i = item.parent; i >= 0; i = sprites[i].parent)
                if (supportCid(sprites[i].data) == cid) {
                    child = true;
                    break;
                }
            auto icon = item.anchor.icon ? item.anchor.icon : item.data;
            if (!child && (!isLooseVisual(item) || field<uint32_t>(icon, 0x50) != field<uint32_t>(base, 0x50) ||
                           field<float>(icon, 0x14) <= field<float>(base, 0x14)))
                continue;
            items.push_back(&item);
        }
        if (items.empty())
            continue;
        std::sort(items.begin(), items.end(), [](const Sprite *a, const Sprite *b) {
            return field<uint64_t>(a->data, 0xc) < field<uint64_t>(b->data, 0xc);
        });
        float cx = stove.x + stove.modelX + 16, cy = stove.y + stove.modelY + 16;
        unsigned facing = modelFacing(stove, camera, cx, cy);
        float width = 24, depth = 18;
        if (facing == 3 || facing == 4)
            std::swap(width, depth);
        // One item keeps its clicked position. A full tray needs up to eight
        // distinct targets, even when the server gives them identical offsets.
        unsigned columns = unsigned(std::ceil(std::sqrt(double(items.size()))));
        unsigned rows = unsigned((items.size() + columns - 1) / columns);
        for (unsigned i = 0; i < items.size(); ++i) {
            auto &item = *items[i];
            item.supportZ = 16.25f;
            item.cookingSize = std::min({12.f, width / columns, depth / rows}) - .5f;
            float dx = (width - item.cookingSize) * .5f, dy = (depth - item.cookingSize) * .5f;
            item.cookingX = cx + (columns == 1 ? std::clamp(item.x + 16 - cx, -dx, dx)
                                               : width * ((i % columns + .5f) / columns - .5f));
            item.cookingY = cy + (rows == 1 ? std::clamp(item.y + 16 - cy, -dy, dy)
                                            : depth * ((i / columns + .5f) / rows - .5f));
        }
    }
}

static float maximumModelZ(const StructureModels::Hint &hint) {
    const auto &library=StructureModels::library();
    if(!library.faces||hint.first>library.total||hint.count>library.total-hint.first)
        return -1.f;
    float z=0.f;
    for(unsigned i=0;i<hint.count;++i)
        for(const auto &point:library.faces[hint.first+i].corners)
            z=std::max(z,point[2]/64.f);
    return z;
}
// A same-tile model is not automatically a physical shelf. Only the
// existing countertop appliance class may provide an optional roof,
// and only with a broad, near-highest opaque horizontal rectangular top
// around its actual model pivot. The centered radius is safe regardless
// of the optional cosmetic rotation and works with the microwave layout.
struct CounterRoof { float height=0, radius=0; };
static CounterRoof counterRoof(const Sprite &s) {
    if(s.kind!=StructureModels::counterMachine||!s.model||
            s.model->kind!=StructureModels::counterMachine||
            s.model->flags!=StructureModels::machine||s.unsupportedCharacterTransform||s.quarterTurn)
        return {};
    const auto &hint=*s.model;
    const float z=maximumModelZ(hint);
    if(z<=0||z>25.f||s.supportZ+z+.25f>40.f)return {};
    const auto *faces=StructureModels::library().faces+hint.first;
    float radius=0.f;
    for(unsigned i=0;i<hint.count;++i) {
        const auto &face=faces[i];
        const auto &a=face.corners;
        if(face.opacity!=255||a[0][2]/64.f<z-.5f)continue;
        int xmin=a[0][0],xmax=xmin,ymin=a[0][1],ymax=ymin;
        bool horizontal=true;
        for(unsigned j=1;j<4;++j) {
            horizontal &= a[j][2]==a[0][2];
            xmin=std::min(xmin,int(a[j][0])); xmax=std::max(xmax,int(a[j][0]));
            ymin=std::min(ymin,int(a[j][1])); ymax=std::max(ymax,int(a[j][1]));
        }
        const int64_t cross=int64_t(a[1][0]-a[0][0])*(a[2][1]-a[0][1])-
                            int64_t(a[1][1]-a[0][1])*(a[2][0]-a[0][0]);
        if(!horizontal||cross<=0)continue;
        bool rectangle=true;
        for(const auto &q:a)
            rectangle &= (q[0]==xmin||q[0]==xmax)&&(q[1]==ymin||q[1]==ymax);
        if(rectangle)
            radius=std::max(radius,std::min({-xmin,xmax,-ymin,ymax})/64.f);
    }
    return radius>=5.f?CounterRoof{z,radius}:CounterRoof{};
}
static void placeOnTables(std::vector<Sprite> &sprites, const TileOrigins &origins,
                          Camera &camera, uint64_t selfCid) {
    // Compare the logical tile and native plane/layer, never the centre of
    // the cropped sprite. Primera's Hide moves the mob below TABLE_LAYER.
    std::unordered_map<uint64_t,float> tops;
    for (const auto &s : sprites)
        if (s.plane == -4 && (s.kind == 3 || s.kind == 11) && (s.color >> 24)) {
            const auto anchor=s.anchor.icon?s.anchor.icon:s.data;
            if(field<uint8_t>(anchor,0xc)!=2)continue;
            float layer = field<float>(anchor,0x14);
            if(!std::isfinite(layer))continue;
            layer=layer>0?layer:2.8f;
            auto [it,inserted]=tops.emplace(tileKey(s),layer);
            if(!inserted)it->second=std::min(it->second,layer);
        }
    if (tops.empty())
        return;
    for (auto &s : sprites) {
        if (s.plane != -4 || !(s.color >> 24) || s.mech || s.griddle || s.cookingSize)
            continue;
        auto icon = s.anchor.icon ? s.anchor.icon : s.data;
        auto type = field<uint8_t>(icon,0xc);
        if (type != 1 && type != 2)
            continue;
        if (type == 2 && (s.kind == 1 || s.kind == 2 || s.kind == 3 || s.kind == 6 ||
            s.kind == 7 || s.kind == 10 || s.kind == 11 || s.kind == 12 || s.kind == 14 ||
            s.kind == 16 || s.kind == 17 || s.kind == 38 || s.kind == 42 ||
            s.kind == StructureModels::floorDevice || s.kind == StructureModels::mounted ||
            (s.model && (s.model->flags & (StructureModels::wall | StructureModels::door)))))
            continue;
        auto top = tops.find(tileKey(s));
        if (top == tops.end() || !(field<float>(icon,0x14) > top->second))
            continue;
        // A co-tiled tall casing/wall fixture cannot rest on a table if its
        // actual model would protrude through the ceiling. Keep its native
        // ground mounting rather than lifting the unrelated structure.
        if(type==2&&!isLooseVisual(s)&&s.model&&maximumModelZ(*s.model)+12.25f>47.f)
            continue;
        s.supportZ = 12.25f;
        if (type != 1 || !s.anchor.icon)
            continue;
        // Living actors already get up to 12 px of pixel_z on a 2D table.
        // Convert that shift to height instead of pushing them north in 3D.
        auto origin = origins.find(s.level);
        if (origin != origins.end()) {
            float tileY = origin->second.second - field<int16_t>(icon,0x52)*32.f;
            float shift = std::clamp(tileY - s.anchor.y,0.f,12.f);
            s.anchor.y += shift;
            s.y += shift;
            s.visualOffsetY += shift;
        }
        if (s.level == currentLevel && field<uint64_t>(icon,0xc) == selfCid) {
            camera.eyeY += s.anchor.cy() - camera.playerY;
            camera.playerY = s.anchor.cy();
            camera.eyeZ = 24.f + s.supportZ;
        }
    }
}

// Draw a loose item at its presentation position only. Keeping x/y and the
// original UVs intact also keeps map clicks and the minimap in native space.
static void placeLooseItems(std::vector<Sprite> &sprites, const TileOrigins &origins, const Camera &camera) {
    enum class SupportKind { Storage, Stove, Roof };
    struct Candidate {
        const Sprite *owner=nullptr;
        SupportKind kind=SupportKind::Roof;
        CounterRoof roof{};
        float layer=0;
    };
    struct Receipt {
        Sprite *item=nullptr;
        uint64_t parentCid=0;
    };
    struct TileGroup {
        std::vector<Receipt> items;
        std::vector<Candidate> supports;
    };
    struct Group {
        std::vector<Sprite *> items;
        const Sprite *storage = nullptr, *stove = nullptr, *support = nullptr;
        float surface=0, top=0, roofRadius=0;
    };
    std::unordered_map<uint64_t, TileGroup> groups;
    auto nativeIcon=[](const Sprite &s){return s.anchor.icon?s.anchor.icon:s.data;};
    auto nativeCid=[&](const Sprite &s){return supportCid(nativeIcon(s));};
    auto nativeLayer=[&](const Sprite &s){return field<float>(nativeIcon(s),0x14);};
    auto storageOpen=[](const Sprite &s){
        return (s.kind==21||s.kind==22)&&s.model&&(s.model->flags&StructureModels::open);
    };
    for (auto &item : sprites) {
        if (item.plane != -4 || !isLooseVisual(item) || item.mech || item.cookingSize || !(item.color >> 24) ||
            field<uint8_t>(item.data, 0xc) != 2)
            continue;
        auto key = tileKey(item);
        uint64_t parentCid=0;
        // Explicit native vis_contents ownership is stronger than a
        // same-tile coincidence. A child may have no own turf coordinates.
        for (int i = item.parent; i >= 0; i = sprites[i].parent) {
            const auto &parent = sprites[i];
            if (parent.level == item.level && parent.plane == item.plane &&
                    (parent.stove || parent.kind == 21 || parent.kind == 22)) {
                key = tileKey(parent);
                parentCid=nativeCid(parent);
                break;
            }
        }
        groups[key].items.push_back({&item,parentCid});
    }
    if (groups.empty())
        return;
    for (const auto &s : sprites) {
        if (s.plane!=-4||isLooseVisual(s)||!(s.color>>24)||s.griddle||
                field<uint8_t>(nativeIcon(s),0xc)!=2)continue;
        auto found=groups.find(tileKey(s));
        if(found==groups.end())continue;
        const float layer=nativeLayer(s);
        if(!std::isfinite(layer))continue;
        if(storageOpen(s))found->second.supports.push_back({&s,SupportKind::Storage,{},layer});
        else if(s.stove)found->second.supports.push_back({&s,SupportKind::Stove,{},layer});
        else if(auto roof=counterRoof(s);roof.radius>0)
            found->second.supports.push_back({&s,SupportKind::Roof,roof,layer});
    }
    for (auto &pair : groups) {
        // Partition by the actual item receipt's table/floor height and its
        // independently chosen owner. Never let the first sorted Cid assign
        // one support height to the whole tile. No arbitrary tallest model,
        // wall lamp, ceiling casing, window or tall machine becomes a roof.
        std::vector<Group> layouts;
        for(const auto &receipt:pair.second.items) {
            auto &item=*receipt.item;
            const Candidate *chosen=nullptr;
            unsigned matches=0;
            if(receipt.parentCid) {
                for(const auto &c:pair.second.supports)
                    if(c.kind!=SupportKind::Roof&&nativeCid(*c.owner)==receipt.parentCid) {
                        chosen=&c;++matches;
                    }
            } else {
                auto compatible=[&](const Candidate &c) {
                    const float layer=nativeLayer(item);
                    return nativeCid(item)!=nativeCid(*c.owner)&&std::isfinite(layer)&&
                        layer>=c.layer&&std::abs(item.supportZ-c.owner->supportZ)<.01f;
                };
                // The old explicit open storage/stove presentation remains
                // available for native flattened scenes, but only a unique,
                // layer-compatible visible support is sufficient.
                for(const auto &c:pair.second.supports)
                    if(c.kind!=SupportKind::Roof&&compatible(c)) {chosen=&c;++matches;}
                if(!matches) {
                    const float ix=item.anchor.icon?item.anchor.cx():item.x+16.f;
                    const float iy=item.anchor.icon?item.anchor.cy():item.y+16.f;
                    for(const auto &c:pair.second.supports)if(c.kind==SupportKind::Roof&&compatible(c)) {
                        auto pivot=modelRotationPivot(*c.owner);
                        // A centered circle fits the actual horizontal roof
                        // at any optional cosmetic orientation. A shifted
                        // nearby item cannot inherit an unrelated roof.
                        if(std::hypot(ix-pivot.first,iy-pivot.second)<=c.roof.radius) {
                            chosen=&c;++matches;
                        }
                    }
                }
            }
            if(matches!=1)chosen=nullptr;
            const Sprite *owner=chosen?chosen->owner:nullptr;
            const float surface=owner?owner->supportZ:item.supportZ;
            auto same=[&](const Group &g) {
                return (g.storage?g.storage:g.stove?g.stove:g.support)==owner&&g.surface==surface;
            };
            auto it=std::find_if(layouts.begin(),layouts.end(),same);
            if(it==layouts.end()) {
                Group g;
                g.surface=surface;
                if(chosen) {
                    if(chosen->kind==SupportKind::Storage)g.storage=owner;
                    else if(chosen->kind==SupportKind::Stove)g.stove=owner;
                    else {g.support=owner;g.top=surface+chosen->roof.height+.25f;g.roofRadius=chosen->roof.radius;}
                }
                layouts.push_back(std::move(g));
                it=std::prev(layouts.end());
            }
            it->items.push_back(&item);
        }
        for (auto &group : layouts) {
            auto &items = group.items;
            auto origin = origins.find(items.front()->level);
            if (origin == origins.end())
                continue;
            float cx = origin->second.first + int16_t(pair.first) * 32.f + 16;
            float cy = origin->second.second - int16_t(pair.first >> 16) * 32.f + 16;
            auto storage = group.storage;
            auto stove = group.stove;
            if (!storage && !stove && !group.support && items.size() < 2)
                continue;
            if(group.support) {
                auto pivot=modelRotationPivot(*group.support);
                cx=pivot.first;cy=pivot.second;
            }
            std::sort(items.begin(), items.end(), [](auto a, auto b) {
                return field<uint64_t>(a->data, 0xc) < field<uint64_t>(b->data, 0xc);
            });
            float nx = camera.eyeX - cx, ny = camera.eyeY - cy;
            float distance = std::hypot(nx, ny);
            if (distance > .5f) {
                nx /= distance;
                ny /= distance;
            } else {
                nx = -std::sin(camera.view.yaw);
                ny = std::cos(camera.view.yaw);
            }
            float base = group.support?group.top:group.surface, width = 26, height = 21, depthBudget=26;
            if(group.support) {
                // A square of this size fits the proven centered roof at any
                // camera orientation. All rows remain on that one surface.
                width=depthBudget=std::min(26.f,group.roofRadius*1.41421356f);
            }
            bool insideLocker = false;
            if (stove) {
                // The soup pot's pixel_y is elevation in the plan view. Replace
                // that offset with the actual centre and height of a burner.
                base = stove->supportZ + 16.75f;
                if (items.size() == 1) {
                    unsigned facing = modelFacing(*stove, camera, cx, cy);
                    float x = -6.5f, y = stove->model && stove->model->height > 32 ? 5.f : 0.f;
                    cx += edgeY[facing - 1] * x + edgeX[facing - 1] * y;
                    cy += -edgeX[facing - 1] * x + edgeY[facing - 1] * y;
                }
            } else if (storage) {
                // Present a vertical grid just clear of the casing. For a crate
                // keep it above the lip, moving past the lid when approached
                // from behind. A locker door swings out on the left.
                auto body = storage;
                unsigned facing = modelFacing(*body, camera, cx, cy);
                float front = nx * edgeX[facing - 1] + ny * edgeY[facing - 1];
                float side = nx * edgeY[facing - 1] - ny * edgeX[facing - 1];
                bool locker = storage && storage->kind == 21;
                width = locker ? 13.f : 23.f;
                height = locker ? 25.f : 18.f;
                base = storage->supportZ + (locker ? 3.f : 10.5f);
                float offset = body->model ? 0.f : 13.f;
                bool swungDoor = false;
                auto faces = StructureModels::library().faces;
                for (unsigned i = 0; body->model && i < body->model->count; ++i)
                    for (const auto &corner : faces[body->model->first + i].corners) {
                        float x = corner[0] / 64.f, y = corner[1] / 64.f, z = corner[2] / 64.f;
                        swungDoor |= locker && x < -6.f && y > 16.f;
                        if (storage && !locker && z < 10.f)
                            continue;
                        if (locker && front > 0 && x < -6.f && y > 8.f && x * front - y * side < -width * .5f)
                            continue;
                        offset = std::max(offset, x * side + y * front);
                    }
                insideLocker = swungDoor && front >= .92f && distance >= 16.f;
                if (insideLocker) {
                    // Match storage_locker(): inner jambs at +/-6.3, sill at 2.7,
                    // hanger at 20. The grid stays fixed just inside the opening.
                    nx = float(edgeX[facing - 1]);
                    ny = float(edgeY[facing - 1]);
                    width = 11.5f;
                    height = 16.8f;
                    base = storage->supportZ + 2.8f;
                    offset = 6.f;
                } else
                    offset = std::clamp(offset + .8f, 0.f, std::max(0.f, distance - 6.f));
                cx += nx * offset;
                cy += ny * offset;
            }
            height = std::min(height, std::max(3.f, 47.f - base));
            unsigned count = unsigned(items.size());
            bool ground = !storage && (!stove || base <= 12.25f || (count > 1 && base < 20.f));
            float aspect = ground ? 1.5f : std::min(1.f, width / height);
            unsigned cols = std::min(count, unsigned(std::ceil(std::sqrt(count * aspect))));
            unsigned rows = (count + cols - 1) / cols;
            float step = std::min({width / cols, (ground ? depthBudget : height) / rows, storage ? 11.f : 13.f});
            float depthStep = depthBudget / rows;
            float size = step * .92f;
            if (ground && rows > 1) {
                // Leave a clear ray from the eye to the centre of the back row
                // over the nearer one, even on a shallow viewing angle.
                float eye = std::abs(camera.eyeZ - (currentLevel - items.front()->level) * 48.f - base);
                size = std::min(
                    size, std::max(2.f, 1.65f * eye * depthStep / (distance + depthStep * (rows + 1) * .5f)));
            }
            for (unsigned i = 0; i < count; ++i) {
                auto &item = *items[i];
                unsigned row = i / cols, inRow = std::min(cols, count - row * cols);
                float along = (i % cols - (inRow - 1) * .5f) * step;
                float bottom = base;
                if (storage && !insideLocker)
                    bottom += (height - rows * step) * .5f;
                float depth = ground ? ((rows - 1) * .5f - row) * depthStep : 0;
                item.supportZ = ground ? bottom : bottom + row * step;
                item.slot = {cx + ny * along + nx * depth, cy - nx * along + ny * depth, ny, -nx, size};
                item.slot.modelAllowed = ground && !storage && !stove && !group.support;
                // Rows of loose objects rest on the same surface. Lay the art
                // down when looking directly underfoot so it stays selectable.
                if (ground)
                    item.slot.lean = std::clamp((24.f - distance) / 16.f, 0.f, 1.f);
            }
        }
    }
}

// Real and decorative stairs use identical DMI frames and native layers.
// A view down through an opening or a world-space stair indicator confirms
// the connection. Keep it when the approach arrow fades or the viewer turns.
// MapIcon tile coordinates scroll with the viewport. A confirmed connection
// belongs to the native stair object on its deck.
static std::unordered_map<uint64_t, int> stairConnections;
static void placeStairs(std::vector<Sprite> &sprites, Camera &camera) {
    std::vector<Sprite *> stairs;
    for (auto &s : sprites) {
        if (s.kind != StructureModels::stairs || !s.model || s.plane != -6 || !(s.color >> 24) ||
            (s.model->flags & StructureModels::tall) || s.axis < 1 || s.axis > 4)
            continue;
        stairs.push_back(&s);
        auto cid = field<uint64_t>(s.data, 0xc);
        auto known = stairConnections.find(cid);
        s.flight = s.level > currentLevel || (known != stairConnections.end() && known->second == s.level);
        for (const auto &marker : sprites) {
            if (std::abs(marker.x - s.x) > 5 || std::abs(marker.y - s.y) > 5)
                continue;
            if ((marker.level == s.level - 1 && marker.plane == -10 &&
                 field<uint32_t>(marker.data, 0xc) == 3) ||
                (marker.level == s.level && (marker.color >> 24) &&
                 ((marker.stairMarker && marker.plane == -4) ||
                  (marker.kind == 33 && marker.plane < 34 && marker.axis == 1))))
                s.flight = true;
        }
    }
    for (auto s : stairs) {
        float dx = -32.f * edgeX[s->axis - 1], dy = -32.f * edgeY[s->axis - 1];
        auto length = [&](int sign) {
            int n = 0;
            while (true) {
                auto next = std::find_if(stairs.begin(), stairs.end(), [&](const Sprite *f) {
                    return f->level == s->level && f->axis == s->axis &&
                           std::abs(f->x - s->x - sign * (n + 1) * dx) < 1 &&
                           std::abs(f->y - s->y - sign * (n + 1) * dy) < 1;
                });
                if (next == stairs.end())
                    return n;
                s->flight |= (*next)->flight;
                ++n;
            }
        };
        int previous = length(-1), following = length(1);
        if (!s->flight)
            continue;
        auto cid = field<uint64_t>(s->data, 0xc);
        if (uint32_t(cid) == 2)
            stairConnections[cid] = s->level;
        s->stairScale = 1.f / (1 + previous + following);
        s->stairBase = previous * 48.f * s->stairScale;
        float x = camera.eyeX-s->x-16, y = camera.eyeY-s->y-16;
        if (s->level == currentLevel && x >= -16 && x < 16 && y >= -16 && y < 16) {
            float progress = .5f + (x*dx + y*dy)/1024.f;
            camera.eyeZ = 24.f + s->stairBase + 48.f * progress * s->stairScale;
        }
    }
}

// Clip the black view limit to the station. A full rectangular wall here
// used to cover the entire horizon, even when the last tiles were vacuum.
static void horizon(Batch &fog, const std::vector<Sprite> &sprites, const Camera &camera) {
    auto point = [&](float x, float y, float z) { return camera.project(x, y, z, 0, 0, 0xff000000); };
    auto wall = [&](float x0, float y0, float x1, float y1) {
        quad(fog, point(x0, y0, 96), point(x1, y1, 96), point(x1, y1, -96), point(x0, y0, -96));
    };
    const float w = camera.width, h = camera.height;
    bool exterior = std::any_of(sprites.begin(), sprites.end(), [](const Sprite &s) {
        return s.level == currentLevel && s.plane == -21 && !s.spaceMask;
    });
    if (!exterior) {
        wall(0, 0, w, 0);
        wall(0, h, w, h);
        wall(0, 0, 0, h);
        wall(w, 0, w, h);
        return;
    }
    for (const auto &s : sprites) {
        if (s.level != currentLevel || (s.plane != -6 && s.plane != -5) || field<uint32_t>(s.data, 0xc) != 3)
            continue;
        if (s.y <= 0 && s.y + 32 > 0)
            wall(s.x, 0, s.x + 32, 0);
        if (s.y + 32 >= h && s.y < h)
            wall(s.x, h, s.x + 32, h);
        if (s.x <= 0 && s.x + 32 > 0)
            wall(0, s.y, 0, s.y + 32);
        if (s.x + 32 >= w && s.x < w)
            wall(w, s.y, w, s.y + 32);
    }
}

static void worldText(Batch &batch, const Sprite &s, const Camera &camera,
                      const std::vector<Sprite> &sprites, const TileOrigins &origins) {
    const auto &t = *batch.texture;
    float x = s.x + 16, y = s.y + 32, z = 0, lift = 0;
    if (camera.view.enabled && s.plane == 34) {
        // Runechat's MapIcon Y already includes -pixel_z. Project the speaker
        // once at head height and keep the stack in upright text pixels.
        auto origin = origins.find(s.level);
        float bodyY = origin == origins.end() ? s.y + 32
                                               : origin->second.second - field<int16_t>(s.data, 0x52) * 32.f;
        y = bodyY + 16;
        z = 32;
        float support = 0;
        auto cid = field<uint64_t>(s.data, 0xc);
        for (const auto &body : sprites) {
            if (!body.appearance || body.level != s.level || !cid || field<uint64_t>(body.data, 0xc) != cid)
                continue;
            // Match the billboard centre even between tiles during a glide.
            bool anchored = body.anchor.icon && field<uint32_t>(body.data,0xc) == 1;
            x = anchored ? body.anchor.cx() : body.x + body.appearance->w * .5f;
            y = anchored ? body.anchor.cy() : body.y + body.appearance->h * .5f;
            bodyY = (anchored ? body.anchor.y : body.y) - body.visualOffsetY;
            z = std::max(z, anchored ? body.anchor.height() : float(body.appearance->h));
            support = body.supportZ;
            break;
        }
        lift = std::max(0.f, bodyY - s.y - z);
        z += support + 1.f;
    }
    z += (currentLevel - s.level) * (camera.view.enabled ? 48.f : 32.f);
    DWORD color = tinted(s.color, 1.f);
    auto anchor = camera.project(x, y, z, 0, 0, color);
    if (camera.view.enabled && anchor.cz < 1.25f)
        return;
    float scale = anchor.rhw * (camera.view.enabled ? camera.focal() : 800.f) * .5f;
    float left = anchor.x + (t.textX - 16) * scale, top = anchor.y + (t.textY - 32 - lift) * scale;
    float right = left + t.w * scale, bottom = top + t.h * scale;
    quad(batch, {left, top, 0, 1, color, 0, 0}, {right, top, 0, 1, color, 1, 0},
         {right, bottom, 0, 1, color, 1, 1}, {left, bottom, 0, 1, color, 0, 1});
}
static unsigned cardinalFacing(float dx, float dy, unsigned original) {
    // DMI order: S N E W. Resolve diagonal ties along the north-south axis.
    if (std::abs(dx) > std::abs(dy))
        return dx > 0 ? 3 : 4;
    if (dy != 0)
        return dy > 0 ? 1 : 2;
    return original >= 1 && original <= 4 ? original : 1;
}

// The established loose-sprite layout caps the bigger visible dimension.
// For actual solids, include their height as well as their floor footprint;
// otherwise a narrow tall can can tower above the allocated slot and hide
// neighbouring items. Never upscale a small prop.
static float portableSlotScale(const StructureModels::Hint &hint, float size) {
    float radius2 = 0.f, lowZ = 0.f, highZ = 0.f;
    const auto *faces = StructureModels::library().faces + hint.first;
    for (unsigned i = 0; i < hint.count; ++i)
        for (const auto &pt : faces[i].corners) {
            float x = pt[0] / 64.f, y = pt[1] / 64.f, z = pt[2] / 64.f;
            radius2 = std::max(radius2, x*x + y*y);
            lowZ = std::min(lowZ, z);
            highZ = std::max(highZ, z);
        }
    const float extent = std::max(2.f * std::sqrt(radius2), highZ - lowZ);
    return extent > 0.f ? std::min(1.f, size / extent) : 1.f;
}

static void sprite(Batch &batch, const Sprite &s, const Camera &camera) {
    auto &t = *batch.texture;
    float w = float(t.w), h = float(t.h);
    if (s.rock && s.plane == -5)
        seatFabric(t,
                   0); // Opaque rock core: transparent smoothing margins must not become holes at the base.
    if (s.plane == -20) {
        // Parallax is a screen background, not a tile-sized world surface.
        // Projecting its large repeating sheets crosses the camera near plane.
        DWORD color = tinted(s.kind == 37 ? s.color | 0xff000000 : s.color, 1.f);
        quad(batch, {s.x - .5f, s.y - .5f, .999f, 1, color, 0, 0},
             {s.x + w - .5f, s.y - .5f, .999f, 1, color, 1, 0},
             {s.x + w - .5f, s.y + h - .5f, .999f, 1, color, 1, 1},
             {s.x - .5f, s.y + h - .5f, .999f, 1, color, 0, 1});
        return;
    }
    if (s.plane == 40 || s.plane == 41) {
        // Screen sprites remain sharp and outside the 3D camera.
        float top = s.y + t.textY;
        float textLeft = s.x + t.textX;
        DWORD color = tinted(s.kind == 37 ? s.color | 0xff000000 : s.color, 1.f);
        quad(batch, {textLeft - .5f, top - .5f, 0, 1, color, 0, 0},
             {textLeft + w - .5f, top - .5f, 0, 1, color, 1, 0},
             {textLeft + w - .5f, top + h - .5f, 0, 1, color, 1, 1},
             {textLeft - .5f, top + h - .5f, 0, 1, color, 0, 1});
        return;
    }
    auto p = [&](float x, float y, float z, float u, float v, float shade = 1.f) {
        // Wall normals already pick up the room's light. Keep a small
        // directional contrast without multiplying it by a second deep shade.
        if (camera.view.enabled && s.plane == -5 && !s.model)
            shade = .5f + .5f * shade;
        DWORD color = tinted(s.kind == 37 ? s.color | 0xff000000 : s.color, shade);
        if (!s.windowDoor && !s.model && (s.kind == 6 || s.kind == 2 || s.kind == 7))
            color = withOpacity(color, s.kind == 7 ? grilleOpacity : s.kind == 6 ? cellGlassOpacity : thinGlassOpacity);
        float tu = u, tv = v;
        if (s.rock && s.plane == -5) {
            tu = t.seatUV[0] + u * (t.seatUV[2] - t.seatUV[0]);
            tv = t.seatUV[1] + v * (t.seatUV[3] - t.seatUV[1]);
        }
        auto vertex = camera.project(x, y, z + s.supportZ + (currentLevel - s.level) * (camera.view.enabled ? 48.f : 32.f),
                                     tu, tv, color);
        // Carry original appearance coordinates through perspective. Sampling
        // only quad corners erased lights inside tiles and made dark wedges.
        vertex.lu = (s.x + u * w) / lightWidth;
        vertex.lv = (s.y + v * h) / lightHeight;
        if (camera.view.enabled) {
            vertex.lu = x / lightWidth;
            vertex.lv = y / lightHeight;
        }
        if (s.plane == -5 || s.kind == 6 || s.kind == 7) {
            // Side faces sample the light at their physical position. Reusing
            // the front artwork UV repeated emissive highlights on every side.
            vertex.lu = x / lightWidth;
            vertex.lv = y / lightHeight;
            if (camera.view.enabled) {
                float dx = camera.eyeX - x, dy = camera.eyeY - y, length = std::sqrt(dx * dx + dy * dy);
                if (length > 1) {
                    vertex.lu = (x + dx / length * 8) / lightWidth;
                    vertex.lv = (y + dy / length * 8) / lightHeight;
                }
            }
        }
        if (s.spaceMask) {
            vertex.lu = s.spaceMask->u0 + vertex.lu * (s.spaceMask->u1 - s.spaceMask->u0);
            vertex.lv = s.spaceMask->v0 + vertex.lv * (s.spaceMask->v1 - s.spaceMask->v0);
        }
        return vertex;
    };
    auto model = [&](float cx, float cy, float z, unsigned facing, bool halfGrid = false, float scale = 1.f) {
        // DMI direction order: S N E W SE SW NE NW. Local front is +Y.
        constexpr float d = .70710678f;
        constexpr float forward[][2] = {{0,1},{0,1},{0,-1},{1,0},{-1,0},{d,d},{-d,d},{d,-d},{-d,-d}};
        auto &hint = *s.model;
        facing = facingForModel(s, camera, cx, cy, facing);
        float fx = forward[facing][0], fy = forward[facing][1];
        auto faces = StructureModels::library().faces + hint.first;
        float vertical = s.kind == 7 && s.axis >= 3 ? 48.f / 25.f : s.stairScale;
        float su = hint.width / (65535.f * w), sv = hint.height / (65535.f * h);
        float u = s.modelX / w, v = s.modelY / h;
        for (unsigned i = 0; i < hint.count; ++i) {
            auto &f = faces[i];
            if (halfGrid && f.corners[1][0] <= 0)
                continue;
            auto corner = [&](unsigned j) {
                auto point = f.corners[j];
                float x = point[0] * scale / 64.f, y = point[1] * scale / 64.f;
                if (halfGrid)
                    x = std::max(0.f, x);
                auto vertex = p(cx + fy*x + fx*y, cy - fx*x + fy*y, z + vertical * scale * point[2] / 64.f,
                                u + su * (j == 1 || j == 2 ? f.u1 : f.u0),
                                v + sv * (j >= 2 ? f.v1 : f.v0), f.shade / 255.f);
                if (f.opacity != 255)
                    vertex.color = withOpacity(vertex.color, f.opacity / 255.f);
                return vertex;
            };
            quad(batch, corner(0), corner(1), corner(2), corner(3));
        }
    };
    if (s.cookingSize > 0 || s.slot.size > 0) {
        if (s.model && s.kind == StructureModels::portableItem && s.slot.modelAllowed &&
                s.slot.size > 0 && s.cookingSize <= 0) {
            // Fit both footprint and height; native click coordinates,
            // support, collision and the model's direction stay unchanged.
            const float scale = portableSlotScale(*s.model, s.slot.size);
            model(s.slot.x, s.slot.y, 0, s.model->facing, false, scale);
            return;
        }
        unsigned l = t.w, r = 0, top = t.h, bottom = 0;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x)
                if (t.alpha[y * t.w + x] > 8) {
                    l = std::min(l, x);
                    r = std::max(r, x + 1);
                    top = std::min(top, y);
                    bottom = std::max(bottom, y + 1);
                }
        if (r <= l || bottom <= top)
            return;
        if (s.slot.size > 0) {
            float scale = std::min(.55f, s.slot.size / std::max(r - l, bottom - top));
            float upright = std::sqrt(1 - s.slot.lean * s.slot.lean);
            auto point = [&](float x, float y) {
                float dx = (x - (l + r) * .5f) * scale;
                float dy = (y - (top + bottom) * .5f) * scale * s.slot.lean;
                return p(s.slot.x + s.slot.rightX * dx - s.slot.rightY * dy,
                         s.slot.y + s.slot.rightY * dx + s.slot.rightX * dy,
                         (bottom - y) * scale * upright + .08f * s.slot.lean, x / w, y / h);
            };
            quad(batch, point(l, top), point(r, top), point(r, bottom), point(l, bottom));
            return;
        }
        float scale = std::min(.65f, s.cookingSize / std::max(r - l, bottom - top));
        auto point = [&](float x, float y) {
            return p(s.cookingX + (x - (l + r) * .5f) * scale,
                     s.cookingY + (y - (top + bottom) * .5f) * scale, 0, x / w, y / h);
        };
        quad(batch, point(l, top), point(r, top), point(r, bottom), point(l, bottom));
        return;
    }
    if (s.kind == StructureModels::stairs && s.plane == -6 && !s.flight && camera.view.enabled) {
        // Exact solid decorative plan art gets shallow cosmetic treads;
        // never turn it into a flight or change the camera/deck. Partial
        // construction art and shifted/unknown composites stay native flat.
        if(s.model&&s.model->kind==StructureModels::stairs&&s.modelX==0.f&&s.modelY==0.f&&
                !s.unsupportedCharacterTransform&&!s.quarterTurn&&
                DecorativeStairs::eligible(s.axis,t.w,t.h,t.alpha.data(),t.alpha.size())) {
            const float cx=s.x+16.f,cy=s.y+16.f;
            DecorativeStairs::emit(s.axis,[&](const DecorativeStairs::Face &f) {
                auto corner=[&](unsigned j){return p(cx+f.p[j].x,cy+f.p[j].y,f.p[j].z,
                                                     f.uv[j].u,f.uv[j].v,f.shade);};
                quad(batch,corner(0),corner(1),corner(2),corner(3));
            });
        } else
            quad(batch, p(s.x, s.y, .15f, 0, 0), p(s.x + w, s.y, .15f, 1, 0),
                 p(s.x + w, s.y + h, .15f, 1, 1), p(s.x, s.y + h, .15f, 0, 1));
        return;
    }
    if (s.kind == plasticFlaps && camera.view.enabled) {
        float cx = (s.doorW ? s.doorX : s.x) + 16, cy = (s.doorW ? s.doorY : s.y) + 16;
        if (s.model) {
            model(cx, cy, 0, s.axis == 2 ? 3 : 1);
        } else {
            auto flap = [&](float u, float v) {
                float along = (u - .5f) * 32;
                return p(cx + (s.axis == 2 ? 0 : along), cy + (s.axis == 2 ? along : 0), 48 * (1 - v), u, v);
            };
            quad(batch, flap(0, 0), flap(1, 0), flap(1, 1), flap(0, 1));
        }
        return;
    }
    if (s.kind == 7 && camera.view.enabled) {
        float cx = s.x + s.modelX + 16, cy = s.y + s.modelY + 16;
        unsigned edges = s.axis >= 3 ? windowEdges(s) : 0;
        auto grid = [&](unsigned facing, bool half) {
            if (s.model) {
                model(cx, cy, 0, facing, half);
                return;
            }
            auto bar = [&](float u, float v) {
                float across = (u - .5f) * 32;
                return p(cx + edgeY[facing - 1] * across, cy - edgeX[facing - 1] * across,
                         (s.axis >= 3 ? 48.f : 25.f) * (1 - v), u, v);
            };
            float start = half ? .5f : 0.f;
            quad(batch, bar(start, 0), bar(1, 0), bar(1, 1), bar(start, 1));
        };
        if (s.axis == 5 && (edges & 3) && (edges & 3) != 3 && (edges & 12) && (edges & 12) != 12) {
            // Two half-grilles meet at the centre of a corner cell.
            grid(edges & 4 ? 2 : 1, true);
            grid(edges & 1 ? 3 : 4, true);
        } else {
            if ((s.axis == 3 || s.axis == 4) && edges && !(edges & (edges - 1))) {
                // Keep the grille just inside a thin edge pane.
                cx += edges == 4 ? 13.f : edges == 8 ? -13.f : 0.f;
                cy += edges == 1 ? 13.f : edges == 2 ? -13.f : 0.f;
            }
            grid(s.panelEdge == 3 ? 3 : 1, false);
        }
        return;
    }
    if (s.shutter && camera.view.enabled) {
        unsigned edges = windowEdges(s);
        if (edges) {
            float cx = (s.doorW ? s.doorX : s.x) + 16, cy = (s.doorW ? s.doorY : s.y) + 16;
            for (unsigned side = 0; side < 4; ++side) {
                if (!(edges & (1u << side)))
                    continue;
                float dx = float(edgeX[side]), dy = float(edgeY[side]);
                if (s.model) {
                    // The slats extend 2 px either side of the model origin.
                    model(cx + dx * 14.25f, cy + dy * 14.25f, 0, side + 1);
                } else {
                    auto point = [&](float u, float v) {
                        float along = (u - .5f) * 32;
                        return p(cx + dx * 16.25f + dy * along, cy + dy * 16.25f - dx * along, 48 * (1 - v),
                                 u, v);
                    };
                    quad(batch, point(0, 0), point(1, 0), point(1, 1), point(0, 1));
                }
            }
            return;
        }
    }
    if (s.model && !(s.model->flags & StructureModels::wall)) {
        float cx = s.x + s.modelX + s.model->width * .5f;
        float cy = s.y + s.modelY + s.model->height * .5f;
        if (s.model->flags & StructureModels::door) {
            // The grid anchor persists through different animation bounds.
            float x = s.doorW ? s.doorX : s.x + s.modelX;
            float y = s.doorW ? s.doorY : s.y + s.modelY + s.model->height - 32.f;
            if (s.windowDoor) {
                model(x + 16, y + 16, 0, 1); // DMI is already a plan view.
            } else {
                float half = s.model->width * .5f;
                if (s.axis == 2)
                    model(x + 16 + s.doorOffset, y + 32 - half, 0, 3);
                else
                    model(x + half, y + 16 + s.doorOffset, 0, 1);
            }
            return;
        }
        const auto pivot = modelRotationPivot(s);
        cx = pivot.first; cy = pivot.second;
        // Keep the player's own seat back and harness outside the eye.
        if (s.model->priority == 3 && s.level == currentLevel &&
            std::abs(camera.eyeX-cx) < 6 && std::abs(camera.eyeY-cy) < 6)
            return;
        if(camera.view.enabled&&s.kind==StructureModels::floorDevice&&s.floorPlanExtras&&
                &t==s.appearance) {
            // These actual alpha-visible outside strips are not part of the
            // owner's relief. Draw them once at plating height below its
            // model, with their exact native UV and Cid picking.
            for(const auto &r:t.floorPlanRects)
                quad(batch,p(s.x+r[0],s.y+r[1],.06f,r[0]/w,r[1]/h),
                     p(s.x+r[2],s.y+r[1],.06f,r[2]/w,r[1]/h),
                     p(s.x+r[2],s.y+r[3],.06f,r[2]/w,r[3]/h),
                     p(s.x+r[0],s.y+r[3],.06f,r[0]/w,r[3]/h));
        }
        model(cx, cy, s.stairBase, s.model->facing);
        return;
    }
    if (s.plane == -6 || s.plane == -21 || s.plane == -20 || s.plane == -10 || s.kind == 17) {
        float height = s.lava && camera.view.enabled ? -3.f : s.kind == 17 ? 1.f : 0.f;
        quad(batch, p(s.x, s.y, height, 0, 0), p(s.x + w, s.y, height, 1, 0),
             p(s.x + w, s.y + h, height, 1, 1), p(s.x, s.y + h, height, 0, 1));
        return;
    }
    unsigned char kind = s.kind, axis = s.axis;
    if (kind == 44) {
        quad(batch, p(s.x, s.y, .25f, 0, 0), p(s.x + w, s.y, .25f, 1, 0), p(s.x + w, s.y + h, .25f, 1, 1),
             p(s.x, s.y + h, .25f, 0, 1));
        return;
    }
    if (kind == 41 || kind == 43) {
        unsigned bottom = 0;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x)
                if (t.alpha[y * t.w + x] > 8)
                    bottom = std::max(bottom, y + 1);
        float scale = kind == 41 ? 48.f / h : 1.5f, cx = s.x + w * .5f, cy = s.y + h * .5f;
        float hi = kind == 41 ? 48.f : bottom * scale, lo = hi - h * scale, half = w * .5f * scale;
        quad(batch, p(cx - half, cy, hi, 0, 0), p(cx + half, cy, hi, 1, 0), p(cx + half, cy, lo, 1, 1),
             p(cx - half, cy, lo, 0, 1));
        return;
    }
    if (kind == 37) {
        float y = s.y + h * .5f, height = camera.view.enabled ? 48.f : 32.f;
        unsigned top = t.h, bottom = 0;
        for (unsigned yy = 0; yy < t.h; ++yy)
            for (unsigned xx = 0; xx < t.w; ++xx)
                if (t.alpha[yy * t.w + xx] > 8) {
                    top = std::min(top, yy);
                    bottom = std::max(bottom, yy + 1);
                }
        if (bottom <= top)
            return;
        float v0 = (top + .5f) / h, v1 = (bottom - .5f) / h;
        if (s.quarterTurn) {
            float x = s.x + w * .5f;
            quad(batch, p(x, s.y, height, 0, v0), p(x, s.y + h, height, 1, v0), p(x, s.y + h, 0, 1, v1),
                 p(x, s.y, 0, 0, v1));
        } else
            quad(batch, p(s.x, y, height, 0, v0), p(s.x + w, y, height, 1, v0), p(s.x + w, y, 0, 1, v1),
                 p(s.x, y, 0, 0, v1));
        return;
    }
    if (s.lying && field<uint32_t>(s.data, 0xc) == 1) {
        float height = 2.f;
        for (auto &support : footprints)
            if (support.level == s.level && support.kind >= 27 && support.kind <= 29 &&
                s.x + w * .5f >= support.x && s.x + w * .5f < support.x + support.w &&
                s.y + h * .5f >= support.y && s.y + h * .5f < support.y + support.h)
                height = std::max(height, support.kind == 29 ? 20.f : support.kind == 28 ? 14.f : 10.f);
        float cx = s.x + w * .5f, cy = s.y + h * .5f, co = std::cos(s.lyingTurn), si = std::sin(s.lyingTurn);
        // Lay the sideways body close to its support, tilting the far edge
        // 24 degrees toward the viewer. Center only the opaque silhouette,
        // so transparent canvas offsets cannot lift or displace the body.
        float lowest = 1e30f, highest = -1e30f;
        if (t.alpha.size() == size_t(t.w) * t.h)
            for (unsigned y = 0; y < t.h; ++y)
                for (unsigned x = 0; x < t.w; ++x)
                    if (t.alpha[y * t.w + x] > 8)
                        for (int corner = 0; corner < 4; ++corner) {
                            float dx = x + float(corner & 1) - w * .5f, dy = y + float(corner >> 1) - h * .5f,
                                  vertical = -si * dx - co * dy;
                            lowest = std::min(lowest, vertical);
                            highest = std::max(highest, vertical);
                        }
        if (lowest == 1e30f) {
            lowest = -w * .5f;
            highest = w * .5f;
        }
        float rx = std::cos(camera.view.yaw), ry = std::sin(camera.view.yaw);
        constexpr float tiltSin = .406736643f, tiltCos = .913545458f;
        auto prone = [&](float u, float v) {
            float dx = (u - .5f) * w, dy = (v - .5f) * h, lateral = co * dx - si * dy,
                  vertical = -si * dx - co * dy;
            float depth = (vertical - (lowest + highest) * .5f) * tiltCos;
            return p(cx + rx * lateral + ry * depth, cy + ry * lateral - rx * depth,
                     height + (vertical - lowest) * tiltSin, u, v);
        };
        quad(batch, prone(0, 0), prone(1, 0), prone(1, 1), prone(0, 1));
        return;
    }
    if (kind == 27 || kind == 28 || kind == 29) {
        // Beds and pods are horizontal furniture. The native directional
        // bitmap supplies the footprint, including multi-tile sleepers.
        float height = kind == 29 ? 18.f : kind == 28 ? 12.f : 8.f;
        float materialU = .5f, materialV = .5f;
        int best = 1000;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x) {
                if (t.rgba.size() != size_t(t.w) * t.h * 4)
                    continue;
                auto rgba = &t.rgba[(y * t.w + x) * 4];
                if (rgba[3] < 240)
                    continue;
                int high = std::max({int(rgba[0]), int(rgba[1]), int(rgba[2])});
                int low = std::min({int(rgba[0]), int(rgba[1]), int(rgba[2])});
                int score = (high - low) * 5 + std::abs(high - 80);
                if (score < best) {
                    best = score;
                    materialU = (x + .5f) / w;
                    materialV = (y + .5f) / h;
                }
            }
        auto casing = [&](float x, float y, float z) { return p(x, y, z, materialU, materialV, .75f); };
        auto span = [&](int row) {
            int left = int(t.w), right = 0;
            if (row >= 0 && row < int(t.h) && t.alpha.size() == size_t(t.w) * t.h)
                for (unsigned x = 0; x < t.w; ++x)
                    if (t.alpha[size_t(row) * t.w + x] > 100) {
                        left = std::min(left, int(x));
                        right = int(x) + 1;
                    }
            return std::pair<int, int>{left, right};
        };
        for (int row = 0; row < int(t.h);) {
            auto edge = span(row);
            if (edge.second <= edge.first) {
                ++row;
                continue;
            }
            int end = row + 1;
            while (end < int(t.h) && span(end) == edge)
                ++end;
            float left = s.x + edge.first, right = s.x + edge.second, frontY = s.y + row, backY = s.y + end;
            quad(batch, casing(left, frontY, height), casing(left, backY, height), casing(left, backY, 0),
                 casing(left, frontY, 0));
            quad(batch, casing(right, backY, height), casing(right, frontY, height), casing(right, frontY, 0),
                 casing(right, backY, 0));
            // Close only the newly exposed boundary at a profile change.
            for (int side = 0; side < 2; ++side) {
                auto adjacent = span(side ? end : row - 1);
                float y = side ? backY : frontY;
                auto close = [&](int l, int r) {
                    if (r <= l)
                        return;
                    quad(batch, casing(s.x + l, y, height), casing(s.x + r, y, height), casing(s.x + r, y, 0),
                         casing(s.x + l, y, 0));
                };
                if (adjacent.second <= adjacent.first)
                    close(edge.first, edge.second);
                else {
                    close(edge.first, std::min(edge.second, adjacent.first));
                    close(std::max(edge.first, adjacent.second), edge.second);
                }
            }
            row = end;
        }
        quad(batch, p(s.x, s.y, height, 0, 0), p(s.x + w, s.y, height, 1, 0),
             p(s.x + w, s.y + h, height, 1, 1), p(s.x, s.y + h, height, 0, 1));
        return;
    }
    float elevation = 0;
    bool loose = kind == 0 && field<uint8_t>(s.data, 0xc) == 2;
    if (kind == 12 || kind == 14 || kind == 16 || kind == 42) {
        // Mount the visible artwork on the nearest real wall face. The empty
        // margins in a 32px camera icon are not a 32px floating object.
        int l = int(t.w), r = 0, top = int(t.h), bottom = 0;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x)
                if (t.alpha[y * t.w + x] > 8) {
                    l = std::min(l, int(x));
                    r = std::max(r, int(x) + 1);
                    top = std::min(top, int(y));
                    bottom = std::max(bottom, int(y) + 1);
                }
        float cx = s.x + (l + r) * .5f, cy = s.y + (top + bottom) * .5f, best = 48.f * 48.f, mx = 0, my = 0;
        int face = -1;
        const auto &native = s.viewAppearance == &t && s.appearance ? s.appearance->rgba : t.nativeArt;
        if (native.size() == size_t(t.w) * t.h * 4) {
            unsigned sourceLeft = t.w, sourceRight = 0, sourceTop = t.h, sourceBottom = 0;
            for (unsigned y = 0; y < t.h; ++y)
                for (unsigned x = 0; x < t.w; ++x)
                    if (native[(y * t.w + x) * 4 + 3] > 8) {
                        sourceLeft = std::min(sourceLeft, x);
                        sourceRight = std::max(sourceRight, x + 1);
                        sourceTop = std::min(sourceTop, y);
                        sourceBottom = std::max(sourceBottom, y + 1);
                    }
            cx = s.x + (sourceLeft + sourceRight) * .5f;
            cy = s.y + (sourceTop + sourceBottom) * .5f;
        }
        float offsetX = s.doorW ? s.x - s.doorX : 0, offsetY = s.doorW ? s.y - s.doorY : 0;
        if (s.barSign && s.doorW)
            offsetY += h - 32; // The modular 96x96 sheet uses its bottom row.
        int preferred = -1;
        if (std::max(std::abs(offsetX), std::abs(offsetY)) >= 16) {
            if (std::abs(offsetX) > std::abs(offsetY))
                preferred = offsetX > 0 ? 2 : 3;
            else
                preferred = offsetY > 0 ? 0 : 1;
        }
        if (s.barSign) {
            // Two tiles wide. A map-placed sign can be *on* the wall, with
            // its centre exactly on an internal seam. Test exposed runs
            // starting at the lower-left tile instead of snapping to that seam.
            auto wallAt = [&](float x, float y) {
                return std::any_of(footprints.begin(), footprints.end(), [&](const Footprint &f) {
                    return f.kind == 5 && f.level == s.level && std::abs(f.x - x) < 1 &&
                           std::abs(f.y - y) < 1;
                });
            };
            constexpr int nx[] = {0, 0, -1, 1}, ny[] = {-1, 1, 0, 0};
            float x = s.x, y = s.y + h - 32;
            if (preferred >= 0 && s.doorW) {
                x = s.doorX - 32 * nx[preferred];
                y = s.doorY - 32 * ny[preferred];
            }
            int bestScore = -100;
            for (int side : {1, 0, 3, 2}) {
                if (preferred >= 0 && side != preferred)
                    continue;
                float dx = 32.f * nx[side], dy = 32.f * ny[side];
                for (float step : {32.f, -32.f}) {
                    float sx = side < 2 ? step : 0, sy = side < 2 ? 0 : step;
                    int score = 4 * wallAt(x + sx, y + sy) - 8 * wallAt(x + dx, y + dy) -
                                8 * wallAt(x + sx + dx, y + sy + dy);
                    if (score <= bestScore)
                        continue;
                    bestScore = score;
                    face = side;
                    mx = x + 16 + sx * .5f + nx[side] * 16.35f;
                    my = y + 16 + sy * .5f + ny[side] * 16.35f;
                }
            }
        }
        for (auto &wall : footprints)
            if (!s.barSign && wall.kind == 5 && wall.level == s.level)
                for (int side = 0; side < 4; ++side) {
                    if (preferred >= 0 && side != preferred)
                        continue;
                    float x = std::clamp(cx, wall.x, wall.x + wall.w),
                          y = std::clamp(cy, wall.y, wall.y + wall.h);
                    if (side == 0)
                        y = wall.y - .25f;
                    if (side == 1)
                        y = wall.y + wall.h + .25f;
                    if (side == 2)
                        x = wall.x - .25f;
                    if (side == 3)
                        x = wall.x + wall.w + .25f;
                    float distance = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                    if (distance < best) {
                        best = distance;
                        mx = x;
                        my = y;
                        face = side;
                    }
                }
        if (face >= 0 && r > l && bottom > top) {
            float hi = camera.view.enabled
                           ? (kind == 12 ? 47.f : (kind == 16 ? 46.f : (kind == 42 ? 38.f : 27.f)))
                           : 27.f;
            if (s.barSign)
                hi = 42.f;
            else if (s.doorW && kind == 14) {
                float residual = preferred >= 2 ? -offsetY : (std::abs(offsetY) - 28.f);
                if (preferred < 0)
                    residual = -offsetY;
                hi = std::clamp(hi + residual, 20.f, 40.f);
            }
            float half = (r - l) * .5f, lo = hi - (bottom - top);
            if (s.model) {
                constexpr unsigned outward[] = {2, 1, 4, 3};
                model(mx, my, hi, outward[face]);
                return;
            }
            if (kind == 14 && !camera.view.enabled) {
                // Readable front artwork, attached to the chosen wall. Keep
                // normal depth testing so the opposite wall still hides it.
                half = (r - l) * .5f;
                lo = hi - (bottom - top);
                quad(batch, p(mx - half, my + .5f, hi, l / w, top / h),
                     p(mx + half, my + .5f, hi, r / w, top / h),
                     p(mx + half, my + .5f, lo, r / w, bottom / h),
                     p(mx - half, my + .5f, lo, l / w, bottom / h));
            } else if (face < 2) {
                // The north face (side 0) is seen from the north, where world
                // X runs right-to-left on screen; keep the artwork unmirrored.
                float ul = (face == 0 ? r : l) / w, ur = (face == 0 ? l : r) / w;
                quad(batch, p(mx - half, my, hi, ul, top / h), p(mx + half, my, hi, ur, top / h),
                     p(mx + half, my, lo, ur, bottom / h), p(mx - half, my, lo, ul, bottom / h));
            } else {
                // Same for the east face (side 3): world Y runs right-to-left.
                float ul = (face == 3 ? r : l) / w, ur = (face == 3 ? l : r) / w;
                quad(batch, p(mx, my - half, hi, ul, top / h), p(mx, my + half, hi, ur, top / h),
                     p(mx, my + half, lo, ur, bottom / h), p(mx, my - half, lo, ul, bottom / h));
            }
            return;
        }
    }
    if (s.model) {
        model(s.x + w * .5f, s.y + h * .5f, 27, s.model->facing);
        return;
    }
    bool grillePanel = kind == 7 && (axis == 3 || axis == 4);
    if (grillePanel) {
        kind = 2;
        axis -= 2;
    }
    if (kind == 1 || kind == 2) {
        if (s.doubleDoor && s.doorW) {
            auto point = [&](float u, float v) {
                float x = s.doorX + u * 64, y = s.doorY + 16;
                if (axis == 2) {
                    x = s.doorX + 16;
                    y = s.doorY + 32 - u * 64;
                }
                return p(x, y, (camera.view.enabled ? 48.f : 32.f) * (1 - v), u, .5f + v * .5f);
            };
            quad(batch, point(0, 0), point(1, 0), point(1, 1), point(0, 1));
            return;
        }
        if (s.windowDoor && s.panelEdge) {
            // The DMI is a plan view. Project each span using its own cross-section:
            // the transparent margins of a jamb are not holes in the neighbouring glass.
            const bool horizontal = s.panelEdge <= 2;
            const unsigned length = horizontal ? t.w : t.h, cross = horizontal ? t.h : t.w;
            using Span = std::pair<unsigned, unsigned>;
            std::vector<Span> spans(length, {cross, 0});
            unsigned narrowest = cross, widest = 0;
            for (unsigned a = 0; a < length; ++a) {
                auto &[lo, hi] = spans[a];
                for (unsigned c = 0; c < cross; ++c) {
                    unsigned x = horizontal ? a : c, y = horizontal ? c : a;
                    if (t.alpha[y * t.w + x] > 8) {
                        lo = std::min(lo, c);
                        hi = c + 1;
                    }
                }
                if (hi > lo) {
                    narrowest = std::min(narrowest, hi - lo);
                    widest = std::max(widest, hi - lo);
                }
            }
            // Primera's sliding leaf is five pixels across, between the narrower
            // guide and the thicker jambs. Open variants have different rail widths.
            constexpr unsigned leafWidth = 5;
            for (unsigned start = 0; start < length;) {
                unsigned lo = spans[start].first, hi = spans[start].second;
                unsigned end = start + 1;
                while (end < length && spans[end] == spans[start])
                    ++end;
                if (hi > lo) {
                    unsigned width = hi - lo;
                    bool guide = s.doorOpen ? width == narrowest : width < leafWidth && widest > leafWidth;
                    bool glass = !s.doorOpen && !guide && (width == leafWidth || narrowest == widest);
                    auto point = [&](unsigned along, float v) {
                        float u = float(along) / length, across = (lo + .5f + v * (width - 1)) / cross;
                        float x = s.x + (horizontal ? u * w : (s.panelEdge == 3 ? w : 0));
                        float y = s.y + (horizontal ? (s.panelEdge == 1 ? h : 0) : u * h);
                        if (guide) {
                            if (horizontal)
                                y -= v * 2;
                            else
                                x -= v * 2;
                        }
                        float z = guide ? .5f : (camera.view.enabled ? 48.f : 26.f) * (1 - v);
                        auto vertex = p(x, y, z, horizontal ? u : across, horizontal ? across : u);
                        if (glass)
                            vertex.color = withOpacity(vertex.color, thinGlassOpacity);
                        return vertex;
                    };
                    quad(batch, point(start, 0), point(end, 0), point(end, 1), point(start, 1));
                }
                start = end;
            }
            return;
        }
        if (kind == 2 && s.panelEdge) {
            int left = int(t.w), right = 0, top = int(t.h), bottom = 0;
            for (unsigned y = 0; y < t.h; ++y)
                for (unsigned x = 0; x < t.w; ++x)
                    if (t.alpha[y * t.w + x] > 8) {
                        left = std::min(left, int(x));
                        right = std::max(right, int(x) + 1);
                        top = std::min(top, int(y));
                        bottom = std::max(bottom, int(y) + 1);
                    }
            if (right > left && bottom > top) {
                auto pane = [&](float u, float v) {
                    float tu = s.panelEdge <= 2 ? u : v, tv = s.panelEdge <= 2 ? v : u;
                    tu = (left + .5f + tu * (right - left - 1)) / w;
                    tv = (top + .5f + tv * (bottom - top - 1)) / h;
                    float px = s.x + u * w, py = s.y + (s.panelEdge == 1 ? h : 0);
                    if (s.panelEdge >= 3) {
                        px = s.x + (s.panelEdge == 3 ? w : 0);
                        py = s.y + u * h;
                    }
                    return p(px, py, (camera.view.enabled ? 48.f : 26.f) * (1 - v), tu, tv);
                };
                quad(batch, pane(0, 0), pane(1, 0), pane(1, 1), pane(0, 1));
                return;
            }
        }
        if (!axis) {
            float alongX = 0, alongY = 0;
            for (auto &f : footprints)
                if (f.kind == 5 || f.kind == 2 || f.kind == 1) {
                    float dx = std::abs(f.x - s.x), dy = std::abs(f.y - s.y);
                    if (dy < 1 && dx > 1 && dx <= 64)
                        alongX += 32 / dx;
                    if (dx < 1 && dy > 1 && dy <= 64)
                        alongY += 32 / dy;
                }
            axis = alongY > alongX ? 2 : 1;
        }
        float z = camera.view.enabled ? 48.f
                  : grillePanel       ? 23.5f
                  : kind == 1         ? 32.f
                                      : 26.f,
              thick = kind == 1 ? 3.f : 1.f;
        if (kind == 1 && s.doorW > 0 && s.doorH > 0) {
            auto face = [&](float u, float v, float inset = 0, float shade = 1.f) {
                float px = s.x + u * w, py = s.y + v * h;
                if (s.doorOpen && !s.windowDoor) {
                    auto narrow = [](float a) {
                        return a < 8 ? a * .25f : a > 24 ? 32 - (32 - a) * .25f : 2 + (a - 8) * 1.75f;
                    };
                    px = s.doorX + narrow(px - s.doorX);
                    py = s.doorY + narrow(py - s.doorY);
                }
                float height = (camera.view.enabled ? 48.f : 32.f) * (1 - (py - s.doorY) / s.doorH);
                if (axis == 2)
                    return p(s.doorX + s.doorH * .5f + s.doorOffset - inset, s.doorY + (px - s.doorX), height,
                             u, v, shade);
                return p(px, s.doorY + s.doorH * .5f + s.doorOffset - inset, height, u, v, shade);
            };
            if (s.doorOpen && !s.windowDoor) {
                for (unsigned y = 0; y < t.h; ++y)
                    for (unsigned x = 0; x < t.w; ++x)
                        if (t.alpha[y * t.w + x] > 8) {
                            float u = float(x) / t.w, v = float(y) / t.h, du = 1.f / t.w, dv = 1.f / t.h;
                            quad(batch, face(u, v), face(u + du, v), face(u + du, v + dv), face(u, v + dv));
                        }
                return;
            }
            quad(batch, face(0, 0), face(1, 0), face(1, 1), face(0, 1));
            quad(batch, face(0, 0, thick, .8f), face(1, 0, thick, .8f), face(1, 0, 0, .8f),
                 face(0, 0, 0, .8f));
            return;
        }
        // The face spans X or Y according to the frame / neighbouring supports.
        if (axis == 2) {
            float x = s.x + w * .5f;
            quad(batch, p(x, s.y, z, 0, 0), p(x, s.y + h, z, 1, 0), p(x, s.y + h, 0, 1, 1),
                 p(x, s.y, 0, 0, 1));
            quad(batch, p(x - thick, s.y, z, 0, 0, .8f), p(x - thick, s.y + h, z, 1, 0, .8f),
                 p(x, s.y + h, z, 1, 0, .8f), p(x, s.y, z, 0, 0, .8f));
        } else {
            float y = s.y + h * .5f;
            quad(batch, p(s.x, y, z, 0, 0), p(s.x + w, y, z, 1, 0), p(s.x + w, y, 0, 1, 1),
                 p(s.x, y, 0, 0, 1));
            quad(batch, p(s.x, y - thick, z, 0, 0, .8f), p(s.x + w, y - thick, z, 1, 0, .8f),
                 p(s.x + w, y, z, 1, 0, .8f), p(s.x, y, z, 0, 0, .8f));
        }
        return;
    }
    if (kind == 6 && camera.view.enabled) {
        float x = s.doorW ? s.doorX : s.x, y = s.doorW ? s.doorY : s.y;
        unsigned edges = windowEdges(s);
        // Smoothing artwork is a floor plan. Its transparent margins must
        // not turn into holes in an elevation. Use the tinted core and edge
        // texels independently, retaining the original frame on the minimap.
        bool core =
            t.w && t.h && t.alpha.size() == size_t(t.w) * t.h && t.alpha[(t.h / 2) * t.w + t.w / 2] > 8;
        for (unsigned side = 0; side < 4; ++side) {
            if (!(edges & (1u << side)))
                continue;
            float dx = float(edgeX[side]), dy = float(edgeY[side]);
            float u = .5f + dx * 15.f / 32, v = .5f + dy * 15.f / 32;
            if (core && t.alpha[unsigned(v * h) * t.w + unsigned(u * w)] <= 8)
                u = v = .5f;
            auto panel = [&](float left, float right, float low, float high, float opacity) {
                auto point = [&](float along, float z) {
                    float tu = .5f + along / (core ? 80.f : 32.f);
                    float tv = .5f + (24 - z) / (core ? 120.f : 48.f);
                    bool rim = opacity != cellGlassOpacity;
                    auto vertex = p(x + 16 + dx * 16 + dy * along, y + 16 + dy * 16 - dx * along, z,
                                    rim ? u : tu, rim ? v : tv, side < 2 ? 1.f : .81f);
                    if (rim)
                        vertex.color = withOpacity(tinted(s.color, side < 2 ? 1.f : .81f), opacity);
                    return vertex;
                };
                quad(batch, point(left, high), point(right, high), point(right, low), point(left, low));
            };
            panel(-16, 16, 0, 48, cellGlassOpacity);
            if (core) {
                panel(-16, 16, 0, 1.4f, .78f);
                panel(-16, 16, 46.6f, 48, .78f);
                panel(-16, -15.6f, 1.4f, 46.6f, .48f);
                panel(15.6f, 16, 1.4f, 46.6f, .48f);
            }
        }
        // The floor and ceiling are visible through the entire cell. Inset
        // the caps slightly to avoid sharing the station floor's depth.
        float eye = camera.eyeZ - (currentLevel - s.level) * 48.f;
        auto cap = [&](float z) {
            auto point = [&](float u, float v) {
                auto vertex = p(x + u * 32, y + v * 32, z, u, v);
                vertex.color = withOpacity(tinted(s.color, 1.f), .36f);
                return vertex;
            };
            quad(batch, point(0, 0), point(1, 0), point(1, 1), point(0, 1));
        };
        if (eye < 48)
            cap(.08f);
        if (eye > 0)
            cap(47.92f);
        return;
    }
    if (s.plane == -5 || kind == 6 || kind == 7) {
        // Each wall has the exact tile footprint; neighbouring top faces touch.
        float z = kind == 7 ? (s.axis == 5 ? (camera.view.enabled ? 44.f : 24.f) : 25.5f)
                            : (kind == 6 ? (camera.view.enabled ? 48.f : 26.f)
                                         : (camera.view.enabled ? 48.f : 32.f));
        if (s.rock && camera.view.enabled)
            z = 128.f;
        quad(batch, p(s.x, s.y, z, 0, 0), p(s.x + w, s.y, z, 1, 0), p(s.x + w, s.y + h, z, 1, 1),
             p(s.x, s.y + h, z, 0, 1));
        quad(batch, p(s.x, s.y + h, z, 0, 0, .64f), p(s.x + w, s.y + h, z, 1, 0, .64f),
             p(s.x + w, s.y + h, 0, 1, 1, .64f), p(s.x, s.y + h, 0, 0, 1, .64f));
        if (s.plane == -5) {
            // Side wall art runs along native Y; keep that along the wall,
            // while native X becomes its height rather than stretching a seam.
            // The east face is seen with world Y reversed on screen.
            quad(batch, p(s.x + w, s.y, z, 0, 1, .78f), p(s.x + w, s.y + h, z, 0, 0, .78f),
                 p(s.x + w, s.y + h, 0, 1, 0, .78f), p(s.x + w, s.y, 0, 1, 1, .78f));
            quad(batch, p(s.x, s.y, z, 0, 0, .78f), p(s.x, s.y + h, z, 0, 1, .78f),
                 p(s.x, s.y + h, 0, 1, 1, .78f), p(s.x, s.y, 0, 1, 0, .78f));
        } else {
            quad(batch, p(s.x + w, s.y, z, 1, 0, .78f), p(s.x + w, s.y + h, z, 0, 0, .78f),
                 p(s.x + w, s.y + h, 0, 0, 1, .78f), p(s.x + w, s.y, 0, 1, 1, .78f));
            quad(batch, p(s.x, s.y, z, 0, 0, .78f), p(s.x, s.y + h, z, 1, 0, .78f),
                 p(s.x, s.y + h, 0, 1, 1, .78f), p(s.x, s.y, 0, 0, 1, .78f));
        }
        // North face: seen from the north, world X is reversed on screen.
        quad(batch, p(s.x, s.y, z, 1, 0, .64f), p(s.x + w, s.y, z, 0, 0, .64f),
             p(s.x + w, s.y, 0, 0, 1, .64f), p(s.x, s.y, 0, 1, 1, .64f));
        return;
    }
    // A sofa section has a horizontal cushion and an upright back. Native
    // tile coordinates anchor adjoining sections; the sprite's canvas offsets
    // must not separate a bench into independent pixel-shaped columns.
    if (kind == 8 || kind == 24) {
        seatFabric(t, axis);
        float x = s.doorW ? s.doorX : s.x, y = s.doorW ? s.doorY : s.y;
        float width = s.doorW ? s.doorW : w, depth = s.doorH ? s.doorH : h;
        auto point = [&](float u, float v, float z, float tu, float tv, float shade = 1.f) {
            float px = x + u * width, py = y + v * depth;
            if (axis == 2) {
                px = x + (1 - u) * width;
                py = y + (1 - v) * depth;
            }
            if (axis == 3) {
                px = x + v * width;
                py = y + (1 - u) * depth;
            }
            if (axis == 4) {
                px = x + (1 - v) * width;
                py = y + u * depth;
            }
            // Rotate texture coordinates as well as the physical footprint.
            if (axis >= 3) {
                float length = tu;
                tu = axis == 3 ? tv : 1 - tv;
                tv = axis == 3 ? 1 - length : length;
            }
            tu = t.seatUV[0] + tu * (t.seatUV[2] - t.seatUV[0]);
            tv = t.seatUV[1] + tv * (t.seatUV[3] - t.seatUV[1]);
            return p(px, py, z, tu, tv, shade);
        };
        quad(batch, point(0, .12f, 9, 0, .45f), point(1, .12f, 9, 1, .45f), point(1, .94f, 9, 1, .78f),
             point(0, .94f, 9, 0, .78f));
        quad(batch, point(0, .12f, 22, 0, 0), point(1, .12f, 22, 1, 0), point(1, .12f, 9, 1, .45f),
             point(0, .12f, 9, 0, .45f));
        quad(batch, point(1, 0, 22, 1, 0, .75f), point(0, 0, 22, 0, 0, .75f), point(0, 0, 0, 0, .78f, .75f),
             point(1, 0, 0, 1, .78f, .75f));
        quad(batch, point(0, 0, 22, 0, 0), point(1, 0, 22, 1, 0), point(1, .12f, 22, 1, .12f),
             point(0, .12f, 22, 0, .12f));
        quad(batch, point(0, .94f, 9, 0, .78f, .8f), point(1, .94f, 9, 1, .78f, .8f),
             point(1, .94f, 0, 1, 1, .8f), point(0, .94f, 0, 0, 1, .8f));
        for (int side = 0; side < 2; ++side) {
            if (!(s.seatJoins & (1u << side))) {
                float u = float(side);
                quad(batch, point(u, .12f, 9, u, .45f, .8f), point(u, .94f, 9, u, .78f, .8f),
                     point(u, .94f, 0, u, 1, .8f), point(u, .12f, 0, u, 1, .8f));
            }
        }
        return;
    }
    if (kind == 10 && axis >= 1 && axis <= 4) {
        int l = int(t.w), r = 0, top = int(t.h), bottom = 0;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x)
                if (t.alpha[y * t.w + x] > 100) {
                    l = std::min(l, int(x));
                    r = std::max(r, int(x) + 1);
                    top = std::min(top, int(y));
                    bottom = std::max(bottom, int(y) + 1);
                }
        if (r > l && bottom > top) {
            if (axis <= 2) {
                float y = s.y + (axis == 1 ? h : 0);
                quad(batch, p(s.x + l, y, 16, l / w, top / h), p(s.x + r, y, 16, r / w, top / h),
                     p(s.x + r, y, 0, r / w, bottom / h), p(s.x + l, y, 0, l / w, bottom / h));
            } else {
                float x = s.x + (axis == 3 ? w : 0);
                quad(batch, p(x, s.y + top, 16, l / w, top / h), p(x, s.y + bottom, 16, l / w, bottom / h),
                     p(x, s.y + bottom, 13, r / w, bottom / h), p(x, s.y + top, 13, r / w, top / h));
                // Side-view DMI gives only a narrow bar; two thin supports use
                // its own pixels rather than stretching it into a solid wall.
                for (float y : {s.y + float(top) + 1, s.y + float(bottom) - 1})
                    quad(batch, p(x, y, 13, l / w, top / h), p(x, y + 1, 13, r / w, top / h),
                         p(x, y + 1, 0, r / w, bottom / h), p(x, y, 0, l / w, bottom / h));
            }
            return;
        }
    }
    if (kind == 3 || kind == 4 || kind == 10 || kind == 11 || kind == 13 || kind == 38) {
        // SS13 object art already contains its apparent front/top. Raising the
        // whole canvas upright rotates that baked artwork by ninety degrees.
        // Preserve the tile's XY axes and add a shallow alpha-shaped relief.
        bool table = kind == 3 || kind == 11;
        float height = kind == 10 ? 16.f : (kind == 13 ? 12.f : (table ? 12.f : 1.f));
        auto opaque = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < int(t.w) && y < int(t.h) &&
                   t.alpha[size_t(y) * t.w + x] > (kind == 11 ? 240 : 100);
        };
        for (int y = 0; y < int(t.h); ++y)
            for (int x = 0; x < int(t.w); ++x)
                if (opaque(x, y)) {
                    float x0 = s.x + x, x1 = x0 + 1, y0 = s.y + y, y1 = y0 + 1, u = (x + .5f) / w,
                          v = (y + .5f) / h;
                    if (!opaque(x, y + 1))
                        quad(batch, p(x0, y1, height, u, v, .75f), p(x1, y1, height, u, v, .75f),
                             p(x1, y1, 0, u, v, .75f), p(x0, y1, 0, u, v, .75f));
                    if (!opaque(x + 1, y))
                        quad(batch, p(x1, y0, height, u, v, .85f), p(x1, y1, height, u, v, .85f),
                             p(x1, y1, 0, u, v, .85f), p(x1, y0, 0, u, v, .85f));
                    if (!opaque(x - 1, y))
                        quad(batch, p(x0, y0, height, u, v, .85f), p(x0, y1, height, u, v, .85f),
                             p(x0, y1, 0, u, v, .85f), p(x0, y0, 0, u, v, .85f));
                    if (!opaque(x, y - 1))
                        quad(batch, p(x0, y0, height, u, v, .75f), p(x1, y0, height, u, v, .75f),
                             p(x1, y0, 0, u, v, .75f), p(x0, y0, 0, u, v, .75f));
                }
        unsigned lower = 0, upper = 0;
        if (table)
            for (unsigned y = 0; y < t.h; ++y)
                for (unsigned x = 0; x < t.w; ++x)
                    if (t.alpha[y * t.w + x] > 100) {
                        if (y >= t.h * 3 / 4)
                            ++lower;
                        else
                            ++upper;
                    }
        bool hasLegs = table && lower * 6 < upper;
        float left = table ? .2f : 0.f, top = table ? .16f : 0.f, bottom = table ? .6f : 1.f;
        quad(batch, p(s.x, s.y, height, left, top), p(s.x + w, s.y, height, 1-left, top),
             p(s.x + w, s.y + h, height, 1-left, bottom), p(s.x, s.y + h, height, left, bottom));
        if (hasLegs)
            quad(batch, p(s.x, s.y + h, height, 0, .75f), p(s.x + w, s.y + h, height, 1, .75f),
                 p(s.x + w, s.y + h, 0, 1, 1), p(s.x, s.y + h, 0, 0, 1));
        return;
    }
    // Furniture and machinery stand upright; only surface and floor fixtures lie in XY.
    // Extrusion follows the alpha silhouette instead of making the sprite a cube.
    float thickness = kind == 31   ? 3.f
                      : kind == 9  ? 18.f
                      : kind == 21 ? 22.f
                      : kind == 22 ? 24.f
                      : kind == 23 ? 20.f
                                   : (camera.view.enabled && kind == 18 ? 16.f : 5.f);

    float feet = s.y + (camera.view.enabled && (kind == 8 || kind == 9) ? h * .5f : h);
    float heightScale = camera.view.enabled && kind == 31                 ? 48.f / h
                        : camera.view.enabled && (kind == 8 || kind == 9) ? 24.f / h
                                                                          : 1.f;
    if ((s.griddle || s.stove) && camera.view.enabled) {
        thickness = 18;
        heightScale = (s.stove ? 16.5f : 16.f) / h;
    }
    float topZ = h * heightScale;
    if (camera.view.enabled && (kind == 0 || kind == 51 || kind == 53 || kind == 30 || kind == 33 ||
                                (kind == 9 && t.directionFrame))) {
        // DOOM-style sprites: rotate around their vertical axis, without
        // changing their pixels or synthesising a model for a character/item.
        // Directional chairs arrive here only after the render loop picked
        // the facing frame that looks toward the player, so the chair keeps
        // its own map direction instead of turning with the camera.
        float cx = s.x + w * .5f, cy = s.y + h * .5f;
        float rx = std::cos(camera.view.yaw), ry = std::sin(camera.view.yaw);
        float scale = loose ? .55f : 1.f;
        if (s.mech)
            scale = std::min(1.25f, 46.f / (s.anchor.icon ? s.anchor.height() : h));
        float half = w * .5f * scale;
        unsigned bottom = t.h;
        if (kind == 0 || kind == 53) {
            bottom = 0;
            for (unsigned y = 0; y < t.h; ++y)
                for (unsigned x = 0; x < t.w; ++x)
                    if (t.alpha[y * t.w + x] > 8)
                        bottom = std::max(bottom, y + 1);
        }
        float base = elevation - (h - bottom) * scale;
        if (s.mech && s.anchor.icon) {
            float margin = (cx - s.anchor.cx()) * scale;
            cx = s.anchor.cx() + rx * margin;
            cy = s.anchor.y + s.anchor.height() - 16 + ry * margin;
        } else if (s.anchor.icon && field<uint32_t>(s.data, 0xc) == 1 && kind == 0) {
            // Keep the body at its native depth. Extra canvas left/right
            // extends along the billboard, extra canvas above extends up.
            float margin = cx - s.anchor.cx();
            cx = s.anchor.cx() + rx*margin;
            cy = s.anchor.cy() + ry*margin;
            base = s.anchor.y + s.anchor.height() - (s.y + h);
        }
        bool flip = false;
        if (kind == 33 && axis == 2)
            for (auto &f : footprints)
                if (f.kind == 38 && f.level == s.level && std::abs(f.x - s.x) < 33 &&
                    std::abs(f.y - s.y) < 33) {
                    flip = true;
                    break;
                }
        quad(batch, p(cx - rx * half, cy - ry * half, base + h * scale, 0, flip ? 1.f : 0.f),
             p(cx + rx * half, cy + ry * half, base + h * scale, 1, flip ? 1.f : 0.f),
             p(cx + rx * half, cy + ry * half, base, 1, flip ? 0.f : 1.f),
             p(cx - rx * half, cy - ry * half, base, 0, flip ? 0.f : 1.f));
        return;
    }
    if (kind == 15 || kind == 18 || kind == 21 || kind == 22 || kind == 23 || kind == 25 || kind == 40 ||
        kind == 45 || kind == 46) {
        // Transparent canvas margins are not physical height. Rest the last
        // visible row on the actual support, including tabletop appliances.
        unsigned bottom = 0;
        for (unsigned y = 0; y < t.h; ++y)
            for (unsigned x = 0; x < t.w; ++x)
                if (t.alpha[y * t.w + x] > 8)
                    bottom = std::max(bottom, y + 1);
        elevation -= (h - bottom) * heightScale;
        feet = s.y + h * .5f;
        if (s.stove)
            feet = s.y + h - 16.f + thickness * .5f;
        else if (s.griddle)
            feet += thickness * .5f;
        else if (kind == 21 || kind == 22 || kind == 23)
            feet = (s.doorW ? s.doorY : s.y) + 16.f + thickness * .5f;
    }
    // The camera in a model's local frame: upright models keep their own world
    // direction (the frame's DMI direction, or south for directionless art),
    // so the front artwork is only shown from the front half-space and the
    // back artwork or casing is shown from behind.
    auto localEyeY = [&](float pivotX, float pivotY, float cosA, float sinA) {
        float dx = camera.eyeX - pivotX, dy = camera.eyeY - pivotY;
        return pivotY - dx * sinA + dy * cosA;
    };
    if (kind == 25 || kind == 40 || kind == 45 || kind == 46) {
        // A computer's side is casing, not a repetition of every button,
        // monitor pixel and transparent hole on the front artwork.
        bodyTexel(t);
        const float materialU = t.bodyU, materialV = t.bodyV;
        const float depth = kind == 40 ? 24.f : 14.f;
        // Consoles with an exact DMI direction keep it in the world; the
        // canonical front artwork faces that direction, never the camera.
        float turnCos = 1.f, turnSin = 0.f;
        if (camera.view.enabled && (kind == 25 || kind == 45)) {
            if (axis == 2) {
                turnCos = -1.f;
                turnSin = 0.f;
            } else if (axis == 3) {
                turnCos = 0.f;
                turnSin = -1.f;
            } else if (axis == 4) {
                turnCos = 0.f;
                turnSin = 1.f;
            }
        }
        const float pivotX = s.x + w * .5f, pivotY = feet - depth * .5f;
        auto casePoint = [&](float x, float y, float z, float u, float v, float shade = 1.f) {
            if (camera.view.enabled) {
                float dx = x - pivotX, dy = y - pivotY;
                return p(pivotX + dx * turnCos - dy * turnSin, pivotY + dx * turnSin + dy * turnCos, z, u, v,
                         shade);
            }
            if (kind == 25) {
                // 2D view: original mapped-direction extrusion.
                float dx = x - (s.x + w * .5f), dy = y - (s.y + h * .5f);
                if (axis == 2) {
                    x = s.x + w * .5f - dx;
                    y = s.y + h * .5f - dy;
                }
                if (axis == 3) {
                    x = s.x + w * .5f + dy;
                    y = s.y + h * .5f - dx;
                }
                if (axis == 4) {
                    x = s.x + w * .5f - dy;
                    y = s.y + h * .5f + dx;
                }
            }
            return p(x, y, z, u, v, shade);
        };
        auto body = [&](float x, float y, float z, float shade = .8f) {
            return casePoint(x, y, z, materialU, materialV, shade);
        };
        for (int row = 0; row < int(t.h);) {
            auto bounds = [&](int y) {
                int l = int(t.w), r = 0;
                if (y >= 0 && y < int(t.h))
                    for (int x = 0; x < int(t.w); ++x)
                        if (t.alpha[size_t(y) * t.w + x] > 100) {
                            l = std::min(l, x);
                            r = x + 1;
                        }
                return std::pair<int, int>{l, r};
            };
            auto span = bounds(row);
            if (span.second <= span.first) {
                ++row;
                continue;
            }
            int end = row + 1;
            while (end < int(t.h) && bounds(end) == span)
                ++end;
            float left = s.x + span.first, right = s.x + span.second, top = h - row + elevation,
                  bottom = h - end + elevation;
            quad(batch, body(left, feet, top), body(left, feet - depth, top),
                 body(left, feet - depth, bottom), body(left, feet, bottom));
            quad(batch, body(right, feet - depth, top), body(right, feet, top), body(right, feet, bottom),
                 body(right, feet - depth, bottom));
            quad(batch, body(left, feet - depth, top), body(right, feet - depth, top),
                 body(right, feet - depth, bottom), body(left, feet - depth, bottom));
            quad(batch, body(left, feet - depth, top), body(right, feet - depth, top), body(right, feet, top),
                 body(left, feet, top));
            row = end;
        }
        bool front = !camera.view.enabled || localEyeY(pivotX, pivotY, turnCos, turnSin) > feet;
        if (front)
            quad(batch, casePoint(s.x, feet, h + elevation, 0, 0), casePoint(s.x + w, feet, h + elevation, 1, 0),
                 casePoint(s.x + w, feet, elevation, 1, 1), casePoint(s.x, feet, elevation, 0, 1));
        // Arcade cabinets retain their decorative art on both exposed broad
        // faces; a dark casing sample must not hide the native game texture.
        // The back copy is unmirrored when seen from behind the cabinet.
        if (kind == 45)
            quad(batch, casePoint(s.x + w, feet - depth - .1f, h + elevation, 0, 0),
                 casePoint(s.x, feet - depth - .1f, h + elevation, 1, 0),
                 casePoint(s.x, feet - depth - .1f, elevation, 1, 1),
                 casePoint(s.x + w, feet - depth - .1f, elevation, 0, 1));
        return;
    }
    // Standing furniture and fixtures use the original camera projection in
    // their own fixed frame: the artwork is on the south-facing front plane,
    // the relief extends north behind it and the back is plain casing.
    auto face = [&](float x, float y, float z, float u, float v, float shade = 1.f) {
        return p(x, y, z, u, v, shade);
    };
    auto opaque = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < int(t.w) && y < int(t.h) && t.alpha[size_t(y) * t.w + x] > 100;
    };
    for (int y = 0; y < int(t.h); ++y)
        for (int x = 0; x < int(t.w); ++x)
            if (opaque(x, y)) {
                float x0 = s.x + x, x1 = x0 + 1, z0 = (h - y - 1) * heightScale + elevation,
                      z1 = z0 + heightScale;
                float u = (x + .5f) / w, v = (y + .5f) / h;
                if (!opaque(x + 1, y))
                    quad(batch, face(x1, feet, z1, u, v, .65f), face(x1, feet - thickness, z1, u, v, .65f),
                         face(x1, feet - thickness, z0, u, v, .65f), face(x1, feet, z0, u, v, .65f));
                if (!opaque(x, y - 1))
                    quad(batch, face(x0, feet - thickness, z1, u, v, .86f),
                         face(x1, feet - thickness, z1, u, v, .86f), face(x1, feet, z1, u, v, .86f),
                         face(x0, feet, z1, u, v, .86f));
                if (camera.view.enabled && !opaque(x - 1, y))
                    quad(batch, face(x0, feet - thickness, z1, u, v, .65f), face(x0, feet, z1, u, v, .65f),
                         face(x0, feet, z0, u, v, .65f), face(x0, feet - thickness, z0, u, v, .65f));
                if (camera.view.enabled && !opaque(x, y + 1))
                    quad(batch, face(x0, feet, z0, u, v, .65f), face(x1, feet, z0, u, v, .65f),
                         face(x1, feet - thickness, z0, u, v, .65f),
                         face(x0, feet - thickness, z0, u, v, .65f));
            }
    if (camera.view.enabled) {
        // Plain casing back shaped by the artwork silhouette. The previous
        // back quad repeated the front pixels mirrored, so a model seen from
        // behind (for example looking south) looked flipped instead of
        // showing its back.
        bodyTexel(t);
        float backY = feet - thickness;
        for (int row = 0; row < int(t.h);) {
            auto spanAt = [&](int y, int &l, int &r) {
                l = int(t.w);
                r = 0;
                if (y >= 0 && y < int(t.h))
                    for (int x = 0; x < int(t.w); ++x)
                        if (t.alpha[size_t(y) * t.w + x] > 100) {
                            l = std::min(l, x);
                            r = x + 1;
                        }
            };
            int l = 0, r = 0;
            spanAt(row, l, r);
            if (r <= l) {
                ++row;
                continue;
            }
            int end = row + 1, nl = 0, nr = 0;
            for (; end < int(t.h); ++end) {
                spanAt(end, nl, nr);
                if (nl != l || nr != r)
                    break;
            }
            float zTop = (h - row) * heightScale + elevation, zBottom = (h - end) * heightScale + elevation;
            quad(batch, face(s.x + l, backY, zTop, t.bodyU, t.bodyV, .72f),
                 face(s.x + r, backY, zTop, t.bodyU, t.bodyV, .72f),
                 face(s.x + r, backY, zBottom, t.bodyU, t.bodyV, .72f),
                 face(s.x + l, backY, zBottom, t.bodyU, t.bodyV, .72f));
            row = end;
        }
    }
    // Front artwork: shown from the front half-space of the model's own frame.
    if (!camera.view.enabled || camera.eyeY > feet)
        quad(batch, face(s.x, feet, topZ + elevation, 0, 0), face(s.x + w, feet, topZ + elevation, 1, 0),
             face(s.x + w, feet, elevation, 1, 1), face(s.x, feet, elevation, 0, 1));
}
static void capture(IDirect3DDevice9 *device, IDirect3DSurface9 *target, const D3DSURFACE_DESC &desc) {
    if (savedFrame)
        return;
    // GetRenderTargetData stalls the GPU and reads the entire backbuffer.
    // Don't do this at all when no diagnostic screenshot was requested.
    static wchar_t path[MAX_PATH] = {};
    static const bool requested = ModEnvironmentVariable(L"PRIMERA_NATIVE_FRAME", path, MAX_PATH);
    static ULONGLONG retryAt = 0;
    if (!requested || !path[0] || GetTickCount64() < retryAt)
        return;
    retryAt = GetTickCount64() + 10000;
    IDirect3DSurface9 *copy = nullptr;
    if (FAILED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM,
                                                   &copy, nullptr)))
        return;
    if (SUCCEEDED(device->GetRenderTargetData(target, copy))) {
        D3DLOCKED_RECT lock = {};
        if (SUCCEEDED(copy->LockRect(&lock, nullptr, D3DLOCK_READONLY))) {
            HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                BITMAPFILEHEADER fh = {};
                fh.bfType = 0x4d42;
                fh.bfOffBits = sizeof(fh) + sizeof(BITMAPINFOHEADER);
                fh.bfSize = fh.bfOffBits + desc.Width * desc.Height * 4;
                BITMAPINFOHEADER ih = {};
                ih.biSize = sizeof(ih);
                ih.biWidth = desc.Width;
                ih.biHeight = -(LONG)desc.Height;
                ih.biPlanes = 1;
                ih.biBitCount = 32;
                DWORD written;
                WriteFile(file, &fh, sizeof(fh), &written, nullptr);
                WriteFile(file, &ih, sizeof(ih), &written, nullptr);
                for (unsigned y = 0; y < desc.Height; ++y)
                    WriteFile(file, static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch, desc.Width * 4,
                              &written, nullptr);
                CloseHandle(file);
                savedFrame = true;
            }
            copy->UnlockRect();
        }
    }
    copy->Release();
}
} // namespace

bool DrawNativeVolume(void *driver, void *list, void *icons, NativePixels pixels) {
    LARGE_INTEGER renderStarted;
    QueryPerformanceCounter(&renderStarted);
    if (!list || !icons || !pixels)
        return false;
    // Verified by D3DXCreateTexture(device, ...) in the exact pinned build.
    auto device = field<IDirect3DDevice9 *>(driver, 0x20);
    if (!device)
        return false;
    unsigned roots = field<uint16_t>(list, 8), capacity = field<uint16_t>(list, 10);
    auto buffer = field<const unsigned char *>(list, 4);
    if (!buffer || roots > capacity || !roots)
        return false;
    std::vector<Sprite> sprites;
    sprites.reserve(capacity);
    std::vector<unsigned char> seen(capacity);
    graphicsWindow = field<void *>(driver, 4);
    if (!screenEdge)
        screenEdge = reinterpret_cast<ScreenEdge>(reinterpret_cast<unsigned char *>(
            GetProcAddress(GetModuleHandleW(L"byondwin.dll"), ByondAbi::screenEdgeSymbol)));
    for (unsigned i = 0; i < roots; ++i)
        walk(buffer, roots, capacity, i, 0, 0, 0xffffffff, sprites, seen, 0);
    unsigned floors = 0;
    for (auto &s : sprites)
        if (s.plane == -6 || s.plane == -21 || s.plane == -20)
            ++floors;
    if (!floors)
        return false; // Keep the native lobby/preview and empty scenes.
    if (device != cachedDevice) {
        if (firstPersonLightingShader) {
            firstPersonLightingShader->Release();
            firstPersonLightingShader = nullptr;
        }
        doorAxes.clear();
        trimCharacters(true);
        stairConnections.clear();
        for (auto &light : levelLighting)
            if (light.second)
                light.second->Release();
        levelLighting.clear();
        lightingTexture = nullptr;
        for (auto &light : levelSurfaceLighting)
            if (light.second)
                light.second->Release();
        levelSurfaceLighting.clear();
        for (auto &entry : textures)
            if (entry.second.gpu)
                entry.second.gpu->Release();
        textures.clear();
        for (auto &entry : appearances)
            if (entry.second.gpu)
                entry.second.gpu->Release();
        appearances.clear();
        for (auto &entry : viewAppearances)
            if (entry.second.gpu)
                entry.second.gpu->Release();
        viewAppearances.clear();
        for (auto &entry : directionTextures)
            if (entry.second.gpu)
                entry.second.gpu->Release();
        directionTextures.clear();
        cachedDevice = device;
    }
    IDirect3DSurface9 *target = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &target)))
        return false;
    D3DSURFACE_DESC desc;
    if (FAILED(target->GetDesc(&desc))) {
        target->Release();
        return false;
    }
    D3DSURFACE_DESC logical = desc;
    auto mapSurface = field<IDirect3DSurface9 *>(driver, 0x230);
    if (mapSurface)
        mapSurface->GetDesc(&logical);
    float nearest = 1e30f;
    for (auto &s : sprites)
        if (s.plane == -6 || ((field<uint32_t>(s.data, 0xc) == 1) && s.plane == -4)) {
            float dx = s.x + 16 - logical.Width * .5f, dy = s.y + 16 - logical.Height * .5f;
            float distance = dx * dx + dy * dy;
            if (distance < nearest) {
                nearest = distance;
                currentLevel = s.level;
            }
        }
    nearest = 32.f * 32.f;
    for (auto &s : sprites)
        if (field<uint32_t>(s.data, 0xc) == 1 && (s.plane == -4 || s.plane == -2 || s.plane == 5)) {
            float dx = s.x + 16 - logical.Width * .5f, dy = s.y + 16 - logical.Height * .5f,
                  distance = dx * dx + dy * dy;
            if (distance < nearest) {
                nearest = distance;
                currentLevel = s.level;
            }
        }
    IDirect3DStateBlock9 *state = nullptr;
    IDirect3DSurface9 *oldTarget = nullptr;
    IDirect3DSurface9 *oldDepth = nullptr;
    IDirect3DSurface9 *depth = nullptr;
    IDirect3DSurface9 *work = nullptr;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &state))) {
        target->Release();
        return false;
    }
    state->Capture();
    device->GetRenderTarget(0, &oldTarget);
    device->GetDepthStencilSurface(&oldDepth);
    HRESULT depthResult = device->CreateDepthStencilSurface(desc.Width, desc.Height, D3DFMT_D24S8,
                                                            D3DMULTISAMPLE_NONE, 0, TRUE, &depth, nullptr);
    HRESULT workResult = device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE,
                                                    0, FALSE, &work, nullptr);
    if (FAILED(depthResult) || FAILED(workResult)) {
        if (depth)
            depth->Release();
        if (work)
            work->Release();
        if (oldTarget)
            oldTarget->Release();
        if (oldDepth)
            oldDepth->Release();
        state->Release();
        target->Release();
        return false;
    }
    device->SetDepthStencilSurface(nullptr);
    device->SetRenderTarget(0, work);
    device->SetDepthStencilSurface(depth);
    D3DVIEWPORT9 viewport = {0, 0, desc.Width, desc.Height, 0.f, 1.f};
    device->SetViewport(&viewport);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetFVF(fvf);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device->SetRenderState(D3DRS_DEPTHBIAS, 0);
    device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHAREF, 8);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    Camera camera = {float(logical.Width), float(logical.Height)};
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    activeCamera = &camera;
    AimHit aim;
    aim.window = graphicsWindow;
    float aimDepth = 1e30f;
    // Read hand selection and contents from the real HUD, so dropping,
    // swapping or losing a hand cannot leave a locally invented item behind.
    const Sprite *activeSlot = nullptr;
    Texture *heldArt = nullptr;
    DWORD heldColor = 0xffffffff;
    unsigned handSide = 0;
    if (camera.view.enabled) {
        for (auto &s : sprites)
            if (s.plane >= 40) {
                auto art = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                if (art && art->kind == 20) {
                    handSide = art->axis;
                    if (s.parent >= 0)
                        activeSlot = &sprites[s.parent];
                    else
                        activeSlot = &s;
                    break;
                }
            }
        float nearestItem = 1e30f;
        auto slotArt =
            activeSlot ? texture(device, icons, pixels, field<unsigned>(activeSlot->data, 0)) : nullptr;
        if (activeSlot && slotArt)
            for (auto &s : sprites)
                if (s.plane >= 40 && (s.color >> 24) != 0 &&
                    field<uint64_t>(s.data, 0xc) != field<uint64_t>(activeSlot->data, 0xc)) {
                    auto art = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                    if (!art || art->kind == 19 || art->kind == 20)
                        continue;
                    bool inside = false;
                    int parent = s.parent;
                    for (unsigned ancestor = 0; parent >= 0 && ancestor < 32; ++ancestor) {
                        if (&sprites[parent] == activeSlot) {
                            inside = true;
                            break;
                        }
                        parent = sprites[parent].parent;
                    }
                    // Large guns have negative pixel offsets and 64px canvases;
                    // their origin is not the hand-slot origin. Compare centers.
                    float dx = s.x + art->w * .5f - (activeSlot->x + slotArt->w * .5f);
                    float dy = s.y + art->h * .5f - (activeSlot->y + slotArt->h * .5f);
                    float distance = inside ? -1.f : dx * dx + dy * dy;
                    if ((inside || (std::abs(dx) < 12 && std::abs(dy) < 12)) && distance < nearestItem) {
                        heldArt = art;
                        heldColor = s.color;
                        nearestItem = distance;
                    }
                }
    }
    unsigned vertices = 0, drawnModels = 0, drawnMachines = 0;
    const bool useModels = camera.view.enabled && StructureModelsEnabled();
    bool success = true;
    lights.clear();
    footprints.clear();
    for (auto &s : sprites)
        if (s.plane < 40) {
            if (camera.view.enabled && (s.plane == 10 || s.plane == 11))
                continue;
            auto t = texture(device, icons, pixels, field<unsigned>(s.data, 0));
            if (s.plane == 10 || s.plane == 11) {
                if (t)
                    lights.push_back({&s, t});
                continue;
            }
            if (t) {
                s.kind = t->kind;
                s.axis = t->axis;
                if (s.kind == 60) {
                    if (field<uint32_t>(s.data, 0xc) == 2)
                        s.mech = t->axis;
                    s.kind = s.axis = 0; // Keep normal directional compositing.
                } else if (s.kind == 61) {
                    s.griddle = true;
                    s.kind = 18;
                } else if (s.kind == 62) {
                    s.barSign = true;
                    s.kind = 14;
                } else if (s.kind == 63) {
                    s.shutter = true;
                    s.kind = 1;
                } else if (s.kind == 65) {
                    s.stove = true;
                    s.kind = 18;
                } else if (s.kind == 66) {
                    s.stairMarker = true;
                    s.kind = 30;
                }
                if (useModels && t->model && !s.mech && !s.barSign &&
                    portableItemCandidate(s, sprites, *t->model) &&
                    (StructureModels::object(field<uint8_t>(s.data, 0xc), s.plane, t->model->kind) ||
                     (s.level > currentLevel && s.plane == -6 && t->model->kind == StructureModels::stairs) ||
                     (s.plane == -4 && t->model->kind == plasticFlaps))) {
                    s.model = t->model;
                    s.kind = t->model->kind;
                    s.axis = t->model->facing;
                    if (s.kind == 2)
                        s.panelEdge = s.axis;
                    if (s.kind == 16 || t->kind == 35)
                        s.emissive = true;
                    if (s.model->flags & StructureModels::door) {
                        s.doorOpen = (s.model->flags & StructureModels::open) != 0;
                        s.windowDoor = (s.model->flags & StructureModels::windoor) != 0;
                        s.doubleDoor = s.model->width == 64;
                        s.doorOffset = (s.model->flags & StructureModels::firelock) ? 4.f : 0.f;
                        if (s.windowDoor) {
                            s.panelEdge = s.axis;
                            s.axis = s.axis >= 3 ? 2 : 1;
                        }
                    }
                }
                s.lava = (s.plane == -6 || s.plane == -10) &&
                         std::binary_search(std::begin(lavaFrames), std::end(lavaFrames), t->hash);
                s.rock = s.plane == -5 &&
                         std::binary_search(std::begin(rockFrames), std::end(rockFrames), t->hash);
                if (s.lava) {
                    s.emissive = true;
                    footprints.push_back({s.x, s.y, 47, 0, s.level});
                }
                if (s.kind == 48)
                    s.kind = 5;
            }
            if (s.kind == 35 || s.kind == 36) {
                s.emissive = true;
                s.kind = s.kind == 35 ? 4 : 16;
            }
            if (s.kind == 52) {
                s.doubleDoor = true;
                s.kind = 1;
            }
            if (t && s.plane == -4 && !s.kind &&
                std::binary_search(std::begin(ceilingFrames), std::end(ceilingFrames), t->hash))
                s.kind = 17;
            if (s.kind == 50) {
                s.doorOpen = true;
                s.kind = 34;
            }
            if (s.kind == 34) {
                s.kind = 1;
                s.doorOffset = 4.f;
            }
            if (s.kind == 39 || s.kind == 49) {
                s.doorOpen = s.kind == 49;
                s.windowDoor = true;
                s.panelEdge = s.axis;
                if (!s.panelEdge && t) {
                    unsigned left = t->w, right = 0, top = t->h, bottom = 0;
                    for (unsigned y = 0; y < t->h; ++y)
                        for (unsigned x = 0; x < t->w; ++x)
                            if (t->alpha[y * t->w + x] > 8) {
                                left = std::min(left, x);
                                right = std::max(right, x + 1);
                                top = std::min(top, y);
                                bottom = std::max(bottom, y + 1);
                            }
                    s.panelEdge = right - left >= bottom - top ? (top + bottom >= t->h ? 1 : 2)
                                                               : (left + right >= t->w ? 3 : 4);
                }
                s.kind = 1;
                s.axis = s.panelEdge >= 3 ? 2 : 1;
            }
            if (s.kind == 32) {
                s.panelEdge = s.axis;
                s.kind = 2;
                s.axis = s.panelEdge >= 3 ? 2 : 1;
            }
            if (s.kind == 1 && s.quarterTurn)
                s.axis = s.axis == 2 ? 1 : 2;
            if (s.kind == 30)
                s.lying = false; // Speech/status artwork stays upright.
            bool sameOwner =
                s.parent >= 0 && field<uint64_t>(s.data, 0xc) == field<uint64_t>(sprites[s.parent].data, 0xc);
            if (!s.kind && sameOwner) {
                s.kind = sprites[s.parent].kind;
                s.axis = sprites[s.parent].axis;
            }
            if (t && ((s.kind && s.kind != StructureModels::portableItem) || s.plane == -5))
                footprints.push_back(
                    {s.x, s.y, s.kind ? s.kind : static_cast<unsigned char>(5), s.axis, s.level});
        }
    static CameraMotion motion;
    static bool previousViewerCertain = false;
    const double nowMs = 1000.0 * renderStarted.QuadPart / frequency.QuadPart;
    const bool canPrefer = useModels && previousViewerCertain && motion.window == graphicsWindow &&
                           motion.level == currentLevel && nowMs > motion.timeMs && nowMs - motion.timeMs < 120;
    bool ambiguousViewer = false;
    uint64_t selfCid = locateViewer(camera, sprites, canPrefer ? motion.viewer : 0, useModels, &ambiguousViewer);
    previousViewerCertain = useModels && selfCid && !ambiguousViewer;
    if (camera.view.enabled && selfCid)
        for (auto &s : sprites)
            if (field<uint64_t>(s.data, 0xc) == selfCid && s.plane == -4) {
                TraceFirstPersonPosition(selfCid, field<int16_t>(s.data, 0x50), field<int16_t>(s.data, 0x52),
                                         s.level, camera.eyeX, camera.eyeY);
                break;
            }
    motion.update(camera, sprites, selfCid, nowMs);
    bool naturalEnvironment = false;
    float environmentDistance = 1e30f;
    for (auto &ground : sprites)
        if (ground.plane == -6 && ground.level == currentLevel) {
            float dx = ground.x + 16 - camera.eyeX, dy = ground.y + 16 - camera.eyeY,
                  distance = dx * dx + dy * dy;
            if (distance < environmentDistance) {
                auto art = texture(device, icons, pixels, field<unsigned>(ground.data, 0));
                if (art) {
                    environmentDistance = distance;
                    naturalEnvironment =
                        ground.lava ||
                        std::binary_search(std::begin(naturalFrames), std::end(naturalFrames), art->hash);
                }
            }
        }
    std::vector<int> levels;
    for (auto &s : sprites)
        if (s.plane < 34 && std::find(levels.begin(), levels.end(), s.level) == levels.end())
            levels.push_back(s.level);
    sprites.reserve(sprites.size() + levels.size());
    std::unordered_map<int, DirectLight> directLights;
    bool directLighting = camera.view.enabled && prepareFirstPersonLighting(device);
    lightWidth = logical.Width;
    lightHeight = logical.Height;
    for (int level : levels) {
        if (directLighting) {
            auto light = directLight(driver, buffer, roots, logical.Width, logical.Height, level);
            if (light.gpu) {
                directLights[level] = light;
                continue;
            }
        }
        if (!nativeLightMap(driver, device, buffer, roots, logical.Width, logical.Height, level))
            buildLightMap(logical.Width, logical.Height, level);
        lightingTexture = levelLighting[level];
        uploadLighting(device, camera.view.enabled ? lightLift : 0.f);
        levelLighting[level] = lightingTexture;
        auto nativeColors = lightMap;
        buildLightMap(logical.Width, logical.Height, level);
        auto physicalColors = lightMap;
        lightMap = std::move(nativeColors);
        // Preserve the station's lighting everywhere else. Only remove baked
        // object emissive masks from structural surfaces beside walls/doors.
        for (auto &s : sprites)
            if (s.level == level && (s.plane == -5 || (s.kind == 1 && s.axis == 2))) {
                auto t = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                if (!t || t->w > 64 || t->h > 64)
                    continue;
                int left = std::max(0, int(s.x) - 4), right = std::min(int(lightWidth), int(s.x + t->w) + 4);
                int top = std::max(0, int(s.y) - 4), bottom = std::min(int(lightHeight), int(s.y + t->h) + 4);
                for (int y = top; y < bottom; ++y)
                    for (int x = left; x < right; ++x)
                        lightMap[size_t(y) * lightWidth + x] = physicalColors[size_t(y) * lightWidth + x];
            }
        lightingTexture = levelSurfaceLighting[level];
        uploadLighting(device, camera.view.enabled ? lightLift : 0.f);
        levelSurfaceLighting[level] = lightingTexture;
    }
    assembleAppearances(device, icons, pixels, sprites, camera.eyeX, camera.eyeY, selfCid, !ambiguousViewer);
    bool modeledSelf = selfCid && std::any_of(sprites.begin(), sprites.end(), [&](const Sprite &s) {
        return s.character && s.level == currentLevel && field<uint64_t>(s.data, 0xc) == selfCid;
    });
    const auto tileOrigins = findTileOrigins(sprites);
    for (auto &s : sprites)
        if (((s.model && (s.kind == 10 || s.kind == 9 || s.kind == 51 || s.kind == 2)) || s.kind == 6 ||
             s.kind == 1 || s.kind == 8 || s.kind == 24 || s.kind == 12 || s.kind == 14 || s.kind == 16 ||
             s.kind == StructureModels::mounted || s.kind == 42 || s.kind == 21 || s.kind == 22 ||
             s.kind == 23) &&
            (s.color >> 24) != 0) {
            auto origin = tileOrigins.find(s.level);
            if (origin == tileOrigins.end())
                continue;
            s.doorX = origin->second.first + field<int16_t>(s.data, 0x50) * 32.f;
            s.doorY = origin->second.second - field<int16_t>(s.data, 0x52) * 32.f;
            s.doorW = std::max(32.f, float(field<uint16_t>(s.data, 4)));
            s.doorH = 32.f;
        }
    // Uninstalled wall frames share their sprite with the finished device.
    // Suppress the mesh when the sprite sits at the original tile centre.
    for (auto &s : sprites)
        resolveMountedModel(s);
    if (camera.view.enabled) {
        for (auto &cabinet : sprites)
            if ((cabinet.kind == 21 || cabinet.kind == 22 || cabinet.kind == 23) && cabinet.doorW) {
                auto art = cabinet.appearance
                               ? cabinet.appearance
                               : texture(device, icons, pixels, field<unsigned>(cabinet.data, 0));
                if (!art)
                    continue;
                float x = cabinet.doorX + (32.f - art->w) * .5f, y = cabinet.doorY + (32.f - art->h) * .5f;
                cabinet.visualOffsetX = x - cabinet.x;
                cabinet.visualOffsetY = y - cabinet.y;
                cabinet.x = x;
                cabinet.y = y;
            }
        placeGriddleItems(sprites, camera);
    }
    footprints.clear();
    seating.clear();
    for (auto &s : sprites)
        if ((s.color >> 24) != 0) {
            if (s.lava)
                footprints.push_back({s.x, s.y, 47, 0, s.level});
            if ((s.kind && s.kind != StructureModels::portableItem) || s.plane == -5) {
                auto t =
                    s.appearance ? s.appearance : texture(device, icons, pixels, field<unsigned>(s.data, 0));
                footprints.push_back({s.doorW ? s.doorX : s.x, s.doorW ? s.doorY : s.y,
                                      s.kind ? s.kind : static_cast<unsigned char>(5), s.axis, s.level,
                                      t ? float(t->w) : 32.f, t ? float(t->h) : 32.f, s.panelEdge});
            }
            if ((s.kind == 8 || s.kind == 24) && s.appearance)
                seating.push_back(&s);
        }
    if (camera.view.enabled) {
        placeOnTables(sprites, tileOrigins, camera, selfCid);
        placeLooseItems(sprites, tileOrigins, camera);
    }
    // Connectivity belongs to physical tiles, not sprite canvas offsets or
    // a shared Cid (each furniture section is a separate native atom).
    for (auto &seat : sprites)
        if ((seat.kind == 8 || seat.kind == 24) && (seat.color >> 24) != 0) {
            float x = seat.doorW ? seat.doorX : seat.x, y = seat.doorW ? seat.doorY : seat.y;
            float width = seat.doorW ? seat.doorW : 32, seatDepth = seat.doorH ? seat.doorH : 32;
            for (int side = 0; side < 2; ++side) {
                // Local u reverses for north/east-facing art.
                float sign = (side ? 1.f : -1.f) * ((seat.axis == 2 || seat.axis == 3) ? -1.f : 1.f);
                float nx = x + (seat.axis <= 2 ? sign * width : 0),
                      ny = y + (seat.axis >= 3 ? sign * seatDepth : 0);
                for (auto &other : sprites)
                    if (&other != &seat && other.kind == seat.kind && other.level == seat.level &&
                        other.axis == seat.axis && (other.color >> 24) != 0 &&
                        std::abs((other.doorW ? other.doorX : other.x) - nx) < 1 &&
                        std::abs((other.doorW ? other.doorY : other.y) - ny) < 1) {
                        seat.seatJoins |= 1u << side;
                        break;
                    }
            }
        }
    if (camera.view.enabled) {
        static Texture lavaSurface;
        static unsigned lavaFrame = ~0u;
        unsigned frame = unsigned(GetTickCount64() / 2000) % unsigned(std::size(lavaSurfacePixels) / 1024);
        if (!lavaSurface.gpu || lavaSurface.checked != unsigned(reinterpret_cast<uintptr_t>(device))) {
            if (lavaSurface.gpu)
                lavaSurface.gpu->Release();
            lavaSurface = {};
            lavaSurface.w = lavaSurface.h = 32;
            lavaSurface.alpha.assign(1024, 255);
            device->CreateTexture(32, 32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &lavaSurface.gpu, nullptr);
            lavaSurface.checked = unsigned(reinterpret_cast<uintptr_t>(device));
            lavaFrame = ~0u;
        }
        if (lavaSurface.gpu && lavaFrame != frame) {
            D3DLOCKED_RECT lock;
            if (SUCCEEDED(lavaSurface.gpu->LockRect(0, &lock, nullptr, 0))) {
                for (unsigned y = 0; y < 32; ++y)
                    memcpy(static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch,
                           lavaSurfacePixels + frame * 1024 + y * 32, 128);
                lavaSurface.gpu->UnlockRect(0);
                lavaFrame = frame;
            }
        }
        for (auto &floor : sprites)
            if (floor.lava && floor.plane == -6) {
                if (lavaSurface.gpu)
                    floor.appearance = &lavaSurface;
                for (auto &overlay : sprites)
                    if (&overlay != &floor && !overlay.lava && overlay.plane == -6 &&
                        overlay.level == floor.level &&
                        field<uint64_t>(overlay.data, 0xc) == field<uint64_t>(floor.data, 0xc))
                        overlay.color = 0;
            }
    }
    for (auto &s : sprites)
        if ((s.kind == 1 || s.kind == 2 || s.kind == plasticFlaps) && (s.color >> 24))
            resolveDoorAxis(s);
    if (useModels)
        placeStairs(sprites, camera);
    // Overlay lighting above the game plane must use the exact same door
    // anchor and axis as the body, while keeping its own source lighting UVs.
    std::unordered_map<uint64_t, const Sprite *> doorBodies;
    for (auto &s : sprites)
        if (s.kind == 1 && s.plane == -4 && (s.color >> 24) != 0)
            doorBodies[field<uint64_t>(s.data, 0xc)] = &s;
    for (auto &s : sprites)
        if (s.kind == 1 && s.plane != -4) {
            auto body = doorBodies.find(field<uint64_t>(s.data, 0xc));
            if (body == doorBodies.end())
                continue;
            auto &base = *body->second;
            s.axis = base.axis;
            s.doorX = base.doorX;
            s.doorY = base.doorY;
            s.doorW = base.doorW;
            s.doorH = base.doorH;
        }
    // One grid follows the window line. Edge panes explicitly supply its axis.
    for (auto &s : sprites)
        if (s.kind == 7 && (s.color >> 24)) {
            int alongX = 0, alongY = 0;
            for (auto &f : footprints) {
                if (f.level != s.level || (f.kind != 6 && f.kind != 7 && f.kind != 5))
                    continue;
                float dx = std::abs(f.x-s.x), dy = std::abs(f.y-s.y);
                alongX += dy < 1 && std::abs(dx-32) < 1;
                alongY += dx < 1 && std::abs(dy-32) < 1;
            }
            s.panelEdge = alongY > alongX ? 3 : 1;
            for (auto &glass : sprites)
                if ((glass.color >> 24) && glass.level == s.level && (glass.kind == 2 || glass.kind == 6) &&
                    std::abs(s.x - glass.x) < 1 && std::abs(s.y - glass.y) < 1) {
                    if (glass.kind == 2) {
                        s.panelEdge = glass.panelEdge ? (glass.panelEdge >= 3 ? 3 : 1) : (glass.axis == 2 ? 3 : 1);
                        s.axis = s.panelEdge == 3 ? 4 : 3;
                    } else
                        s.axis = 5;
                    break;
                }
        }
    // Reuse BYOND's space silhouette. Black unseen rooms must stay black;
    // the parallax plane alone is an unmasked, screen-sized repeating image.
    std::deque<Texture> spaceTextures;
    using Lookup = void *(__thiscall *)(void *, const char *);
    auto lookup = reinterpret_cast<Lookup>(
        reinterpret_cast<unsigned char *>(GetModuleHandleW(L"byondwin.dll")) + ByondAbi::lookupTexture);
    auto planeTexture = [&](int plane, int level, Texture &t) -> const unsigned char * {
        for (unsigned i = 0; i < roots; ++i) {
            auto icon = buffer + i * stride;
            if (field<int16_t>(icon, 0x24) != plane - level * planeRange ||
                !(field<unsigned char>(icon, 0x28) & 0x80))
                continue;
            auto name = field<const char *>(icon, 0x38);
            if (!name)
                return nullptr;
            auto plate = lookup(driver, name);
            if (!plate)
                return nullptr;
            auto gpu = field<IDirect3DTexture9 *>(plate, 0x2c);
            if (!gpu)
                return nullptr;
            D3DSURFACE_DESC size;
            if (FAILED(gpu->GetLevelDesc(0, &size)))
                return nullptr;
            t.gpu = gpu;
            gpu->AddRef();
            t.w = logical.Width;
            t.h = logical.Height;
            t.u0 = -float(field<int>(plate, 4)) / size.Width;
            t.v0 = -float(field<int>(plate, 8)) / size.Height;
            t.u1 = t.u0 + float(t.w) / size.Width;
            t.v1 = t.v0 + float(t.h) / size.Height;
            return icon;
        }
        return nullptr;
    };
    for (auto &s : sprites)
        if (s.plane == -20 || s.plane == -21 || s.plane == -10)
            s.color = 0;
    for (int level : levels) {
        spaceTextures.emplace_back();
        auto &art = spaceTextures.back();
        auto icon = planeTexture(-20, level, art);
        if (!icon)
            continue;
        spaceTextures.emplace_back();
        auto &mask = spaceTextures.back();
        if (!planeTexture(-21, level, mask))
            continue;
        Sprite space = {icon, 0, 0, -21, 0, 0xffffffff, -1};
        space.appearance = &art;
        space.level = level;
        space.spaceMask = &mask;
        sprites.push_back(space);
    }
    // Keep the original order for equal-distance pools. Most scenes contain no lava.
    std::vector<const Sprite *> lavaPools;
    for (const auto &s : sprites)
        if (s.lava)
            lavaPools.push_back(&s);
    device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
                  camera.view.enabled ? 0xff000000 : 0xff080b10, 1.f, 0);
    bool ownScene = SUCCEEDED(device->BeginScene());
    if (camera.view.enabled) {
        static Texture sky;
        if (!sky.gpu || sky.checked != unsigned(reinterpret_cast<uintptr_t>(device))) {
            if (sky.gpu)
                sky.gpu->Release();
            sky = {};
            sky.w = sky.h = 480;
            if (SUCCEEDED(device->CreateTexture(480, 480, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &sky.gpu,
                                                nullptr))) {
                D3DLOCKED_RECT lock;
                if (SUCCEEDED(sky.gpu->LockRect(0, &lock, nullptr, 0))) {
                    for (unsigned y = 0; y < 480; ++y)
                        memcpy(static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch,
                               spacePixels + y * 480, 480 * 4);
                    sky.gpu->UnlockRect(0);
                }
            }
            sky.checked = unsigned(reinterpret_cast<uintptr_t>(device));
        }
        if (sky.gpu) {
            Camera skyCamera = camera;
            skyCamera.clipDepth = 16384.f;
            activeCamera = &skyCamera;
            Batch skyBatch = {&sky, {}};
            float extent = 4096.f;
            auto point = [&](float x, float y, float z, float u, float v) {
                auto p = camera.project(camera.eyeX + x, camera.eyeY + y, camera.eyeZ + z, u, v, 0xffffffff);
                return p;
            };
            for (float z : {-extent, extent})
                quad(skyBatch, point(-extent, -extent, z, 0, 0), point(extent, -extent, z, 1, 0),
                     point(extent, extent, z, 1, 1), point(-extent, extent, z, 0, 1));
            for (int side = 0; side < 4; ++side) {
                float x0 = side == 3 ? extent : -extent, y0 = side == 1 ? extent : -extent,
                      x1 = side < 2 ? extent : x0, y1 = side >= 2 ? extent : y0;
                quad(skyBatch, point(x0, y0, extent, 0, 0), point(x1, y1, extent, 1, 0),
                     point(x1, y1, -extent, 1, 1), point(x0, y0, -extent, 0, 1));
            }
            for (auto &v : skyBatch.vertices) {
                v.x = (v.x + .5f) * desc.Width / logical.Width - .5f;
                v.y = (v.y + .5f) * desc.Height / logical.Height - .5f;
                v.z = .99999f;
            }
            device->SetRenderState(D3DRS_ZENABLE, FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            device->SetTexture(0, sky.gpu);
            if (!skyBatch.vertices.empty())
                device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, unsigned(skyBatch.vertices.size() / 3),
                                        skyBatch.vertices.data(), sizeof(Vertex));
            device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            activeCamera = &camera;
        }
    }
    std::deque<Texture> textTextures;
    // Preserve native order at equal depth; only merge adjacent compatible sprites.
    for (int pass = 0; pass < 4; ++pass) {
        if (pass == 3 && camera.view.enabled && heldArt && handSide) {
            device->SetRenderState(D3DRS_ZENABLE, FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetPixelShader(nullptr);
            device->SetFVF(fvf);
            device->SetTexture(0, heldArt->gpu);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
            device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
            device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
            Batch hand = {heldArt, {}};
            heldItem(hand, handSide, heldColor, float(desc.Width), float(desc.Height));
            if (!hand.vertices.empty())
                device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, unsigned(hand.vertices.size() / 3),
                                        hand.vertices.data(), sizeof(Vertex));
        }
        bool hud = pass == 3;
        std::vector<Batch> batches;
        std::vector<const Sprite *> ordered;
        for (auto &s : sprites)
            if ((s.plane >= 40) == hud && (s.color >> 24) != 0) {
                if (camera.view.enabled && s.spaceMask)
                    continue; // The distant sky replaces the flat native space mask.
                if (s.plane == -20 && s.level != currentLevel)
                    continue;
                if (s.plane == 10 || s.plane == 11)
                    continue;
                bool text = s.plane == 34 || s.plane == 35;
                if (text != (pass == 2) && !hud)
                    continue;
                bool transparent = s.plane == -10 || s.kind == 2 || s.kind == 6 || s.kind == 7 ||
                                   s.kind == 11 || s.kind == plasticFlaps || s.windowDoor ||
                                   (s.kind != 37 && (s.color >> 24) < 255);
                if (hud || text || transparent == (pass == 1))
                    ordered.push_back(&s);
            }
        if (pass == 1)
            std::stable_sort(ordered.begin(), ordered.end(), [&](const Sprite *a, const Sprite *b) {
                if (!camera.view.enabled)
                    return a->y < b->y;
                auto distance = [&](const Sprite *s) {
                    float x = s->x + 16 - camera.eyeX, y = s->y + 16 - camera.eyeY;
                    return x * x + y * y;
                };
                return distance(a) > distance(b);
            });
        if (pass == 0)
            std::stable_sort(ordered.begin(), ordered.end(), [](const Sprite *a, const Sprite *b) {
                if (a->level != b->level)
                    return a->level > b->level;
                bool spaceA = a->plane == -20 || a->plane == -21, spaceB = b->plane == -20 || b->plane == -21;
                return spaceA && !spaceB;
            });
        for (auto entry : ordered) {
            auto &s = *entry;
            unsigned image = field<unsigned>(s.data, 0);
            Texture *t = nullptr;
            if (s.plane == 34 || s.plane == 35 || (s.plane >= 40 && field<const char *>(s.data, 0x18))) {
                textTextures.emplace_back();
                if (nativeText(driver, s, textTextures.back()))
                    t = &textTextures.back();
            } else if (s.character)
                t = &s.character->texture;
            else if (s.viewAppearance)
                t = s.viewAppearance;
            else
                t = s.appearance ? s.appearance : texture(device, icons, pixels, image);
            if (!t)
                continue;
            if (camera.view.enabled && !s.model && !s.appearance && (s.kind == 9 || s.kind == 51) && t->views[0]) {
                // Directional chairs keep their map facing; show the frame
                // whose side looks toward the player (front, back or side).
                int facing = t->axis >= 1 && t->axis <= 4 ? int(t->axis) - 1 : 0;
                int view = directionViewIndex(facing, camera.eyeX, camera.eyeY, s.x + t->w * .5f,
                                              s.y + t->h * .5f);
                if (t->views[view])
                    t = t->views[view];
            }
            // Keep the floor smooth to avoid shimmer; sharpen furniture and
            // wall fixtures without changing the final-resolution rendering.
            bool surface = s.plane == -6 || s.plane == -5 || s.kind == 6 || s.kind == 7;
            bool unlit = s.plane == -20 || s.plane == -21 || s.plane == 25 || s.plane >= 34;
            if (batches.empty() || batches.back().texture != t || batches.back().surface != surface ||
                batches.back().unlit != unlit || batches.back().level != s.level ||
                batches.back().spaceMask != s.spaceMask || batches.back().emissive != s.emissive ||
                batches.back().lava != s.lava)
                batches.push_back({t, {}, surface, unlit, s.level, s.spaceMask, s.emissive, s.lava});
            auto &batch = batches.back();
            size_t firstVertex = batch.vertices.size();
            if (pass == 2)
                worldText(batch, s, camera, sprites, tileOrigins);
            else if (s.character)
                drawCharacter(batch, s, camera, field<uint64_t>(s.data, 0xc) == selfCid && s.level == currentLevel);
            else if (camera.view.enabled && selfCid && field<uint64_t>(s.data, 0xc) == selfCid && s.plane < 34) {
                if (uint32_t(selfCid) == 2)
                    continue; // The cockpit is the viewpoint, not a pair of human legs.
                float rx = std::cos(camera.view.yaw), ry = std::sin(camera.view.yaw), fx = ry, fy = -rx;
                auto leg = [&](float x, float z, float u, float v) {
                    auto p = camera.project(camera.eyeX + rx * x + fx * 4, camera.eyeY + ry * x + fy * 4, z + s.supportZ,
                                            u, v, s.color);
                    p.lu = camera.eyeX / lightWidth;
                    p.lv = camera.eyeY / lightHeight;
                    return p;
                };
                quad(batch, leg(-8, 17, .25f, .55f), leg(8, 17, .75f, .55f), leg(8, 0, .75f, 1),
                     leg(-8, 0, .25f, 1));
            } else
                sprite(batch, s, camera);
            bool portableSprite = s.kind == StructureModels::portableItem &&
                                  (s.cookingSize > 0 || (s.slot.size > 0 && !s.slot.modelAllowed));
            if (s.model && !portableSprite && batch.vertices.size() > firstVertex) {
                ++drawnModels;
                drawnMachines += (s.model->flags & StructureModels::machine) != 0;
            }
            pickTriangles(batch, firstVertex, s, camera, aim, aimDepth);
            if (s.character && s.character->hasExtras && field<uint64_t>(s.data, 0xc) != selfCid) {
                batches.push_back({&s.character->extras, {}, false, false, s.level, nullptr, s.emissive});
                auto &extras = batches.back();
                drawCharacterExtras(extras, s, camera);
                pickTriangles(extras, 0, s, camera, aim, aimDepth);
            }
        }
        if (camera.view.enabled && pass == 0) {
            // Original metal wall panel, repeated above actual station floors.
            static Texture ceiling;
            if (!ceiling.gpu || ceiling.checked != unsigned(reinterpret_cast<uintptr_t>(device))) {
                if (ceiling.gpu)
                    ceiling.gpu->Release();
                ceiling = {};
                ceiling.w = ceiling.h = 32;
                if (SUCCEEDED(device->CreateTexture(32, 32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                                    &ceiling.gpu, nullptr))) {
                    D3DLOCKED_RECT locked;
                    if (SUCCEEDED(ceiling.gpu->LockRect(0, &locked, nullptr, 0))) {
                        for (unsigned y = 0; y < 32; ++y)
                            memcpy(static_cast<unsigned char *>(locked.pBits) + y * locked.Pitch,
                                   metalPanelPixels + y * 32, 128);
                        ceiling.gpu->UnlockRect(0);
                    }
                }
                ceiling.checked = unsigned(reinterpret_cast<uintptr_t>(device));
            }
            if (ceiling.gpu) {
                std::vector<Batch> caveBatches;
                batches.push_back({&ceiling, {}, true, false, currentLevel, nullptr});
                auto &batch = batches.back();
                std::vector<std::pair<float, float>> roofCells;
                for (auto &s : sprites)
                    if (s.level == currentLevel && s.flight)
                        roofCells.emplace_back(s.x, s.y);
                for (auto &s : sprites)
                    if (s.plane == -6 && s.level >= currentLevel && !s.model) {
                        if (s.level != currentLevel) {
                            bool upperFloor = false;
                            for (auto &upper : sprites)
                                if (upper.plane == -6 && upper.level == currentLevel &&
                                    std::abs(upper.x - s.x) < 1 && std::abs(upper.y - s.y) < 1) {
                                    upperFloor = true;
                                    break;
                                }
                            if (upperFloor)
                                continue;
                        }
                        if (std::find(roofCells.begin(), roofCells.end(), std::make_pair(s.x, s.y)) !=
                            roofCells.end())
                            continue;
                        auto art = texture(device, icons, pixels, field<unsigned>(s.data, 0));
                        if (!art)
                            continue;
                        if (s.lava)
                            continue;
                        bool natural =
                            std::binary_search(std::begin(naturalFrames), std::end(naturalFrames), art->hash);
                        Texture *roof = &ceiling;
                        float roofHeight = 48.f;
                        if (natural) {
                            // Only bridge natural walls on opposite sides of a cave;
                            // a lone cliff must not turn outdoor terrain into a room.
                            const Sprite *closest = nullptr;
                            float distance = 1e30f;
                            bool west = false, east = false, north = false, south = false;
                            for (auto &wall : sprites)
                                if (wall.rock && wall.level == s.level) {
                                    float dx = wall.x - s.x, dy = wall.y - s.y;
                                    if (std::abs(dy) < 33 && std::abs(dx) < 192) {
                                        west |= dx < 0;
                                        east |= dx > 0;
                                    }
                                    if (std::abs(dx) < 33 && std::abs(dy) < 192) {
                                        north |= dy < 0;
                                        south |= dy > 0;
                                    }
                                    float d = dx * dx + dy * dy;
                                    if (d < distance) {
                                        distance = d;
                                        closest = &wall;
                                    }
                                }
                            if (!closest || !((west && east) || (north && south)))
                                continue;
                            roof = texture(device, icons, pixels, field<unsigned>(closest->data, 0));
                            if (!roof)
                                continue;
                            roofHeight = 128.f;
                        } else if (std::binary_search(std::begin(outdoorFrames), std::end(outdoorFrames),
                                                      art->hash))
                            continue;
                        roofCells.push_back({s.x, s.y});
                        Batch cave = {roof, {}, true, false, currentLevel, nullptr};
                        auto &roofBatch = natural ? cave : batch;
                        auto p = [&](float x, float y, float u, float v) {
                            auto vertex = camera.project(x, y, roofHeight, u, v, 0xffffffff);
                            vertex.lu = x / lightWidth;
                            vertex.lv = y / lightHeight;
                            return vertex;
                        };
                        size_t start = roofBatch.vertices.size();
                        quad(roofBatch, p(s.x, s.y, 0, 0), p(s.x + art->w, s.y, 1, 0),
                             p(s.x + art->w, s.y + art->h, 1, 1), p(s.x, s.y + art->h, 0, 1));
                        AimHit blocked;
                        float ceilingDepth = aimDepth;
                        pickTriangles(roofBatch, start, s, camera, blocked, ceilingDepth);
                        if (natural)
                            caveBatches.push_back(std::move(cave));
                        if (ceilingDepth < aimDepth) {
                            aimDepth = ceilingDepth;
                            aim.cid = 0;
                        }
                    }
                for (auto &cave : caveBatches)
                    batches.push_back(std::move(cave));
            }
        }
        if (camera.view.enabled && pass == 0) {
            static Texture fogPlate;
            if (!fogPlate.gpu || fogPlate.checked != unsigned(reinterpret_cast<uintptr_t>(device))) {
                if (fogPlate.gpu)
                    fogPlate.gpu->Release();
                fogPlate = {};
                fogPlate.w = fogPlate.h = 1;
                if (SUCCEEDED(device->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                                    &fogPlate.gpu, nullptr))) {
                    D3DLOCKED_RECT lock;
                    if (SUCCEEDED(fogPlate.gpu->LockRect(0, &lock, nullptr, 0))) {
                        *static_cast<DWORD *>(lock.pBits) = 0xffffffff;
                        fogPlate.gpu->UnlockRect(0);
                    }
                }
                fogPlate.checked = unsigned(reinterpret_cast<uintptr_t>(device));
            }
            if (fogPlate.gpu) {
                batches.push_back({&fogPlate, {}, true, true, currentLevel, nullptr});
                horizon(batches.back(), sprites, camera);
            }
        }
        device->SetRenderState(D3DRS_ZENABLE, pass >= 2 ? FALSE : TRUE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, pass == 0 ? TRUE : FALSE);
        // Shared sampler and lighting state is constant across this pass.
        device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        device->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
        device->SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        device->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
        device->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TEXTURE);
        device->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
        if (!directLights.empty()) {
            float fogBounds[] = {float(logical.Width), float(logical.Height), 1.f / 32.f, 0};
            float radius = std::min(logical.Width, logical.Height) * .5f;
            float viewFog[] = {camera.eyeX / lightWidth, camera.eyeY / lightHeight,
                               std::max(32.f, radius - 32.f), 1.f / 48.f};
            float ambient[] = {naturalEnvironment ? .70f : 0.f, lightLift, 0, 0};
            device->SetPixelShaderConstantF(1, fogBounds, 1);
            device->SetPixelShaderConstantF(4, viewFog, 1);
            device->SetPixelShaderConstantF(5, ambient, 1);
        }
        for (auto &batch : batches) {
            if (batch.vertices.empty())
                continue;
            // The translucent space silhouette is a background, never an
            // occluder. Its fractional edge alpha must not compete with glass.
            device->SetRenderState(D3DRS_ZWRITEENABLE, pass == 0 && !batch.spaceMask ? TRUE : FALSE);
            float sx = float(desc.Width) / logical.Width, sy = float(desc.Height) / logical.Height;
            for (auto &vertex : batch.vertices) {
                vertex.x = (vertex.x + .5f) * sx - .5f;
                vertex.y = (vertex.y + .5f) * sy - .5f;
            }
            device->SetTexture(0, batch.texture->gpu);
            auto direct = directLights.find(batch.level);
            if (direct != directLights.end() && !batch.unlit && !batch.spaceMask) {
                device->SetTexture(1, direct->second.gpu);
                device->SetPixelShader(firstPersonLightingShader);
                device->SetPixelShaderConstantF(0, direct->second.uv, 1);
                bool lava = batch.lava;
                float emission[] = {batch.emissive ? 1.f : 0.f, lava ? 1.f : 0.f, 0, 0};
                device->SetPixelShaderConstantF(2, emission, 1);
                float glow[] = {0, 0, 0, 0};
                float nearestLava = 1e30f;
                for (auto pool : lavaPools)
                    if (pool->level == batch.level) {
                        float dx = pool->x + 16 - batch.vertices.front().lu * lightWidth,
                              dy = pool->y + 16 - batch.vertices.front().lv * lightHeight,
                              d = dx * dx + dy * dy;
                        if (d < nearestLava) {
                            nearestLava = d;
                            glow[0] = (pool->x + 16) / lightWidth;
                            glow[1] = (pool->y + 16) / lightHeight;
                            glow[2] = 1.f;
                        }
                    }
                device->SetPixelShaderConstantF(3, glow, 1);
            } else if (batch.spaceMask) {
                device->SetPixelShader(nullptr);
                device->SetTexture(1, batch.spaceMask->gpu);
                device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
                device->SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);
            } else {
                device->SetPixelShader(nullptr);
                auto &illumination = batch.surface ? levelSurfaceLighting : levelLighting;
                auto light = illumination.find(batch.level);
                bool hasLighting = light != illumination.end() && light->second;
                device->SetTexture(1, hasLighting ? light->second : nullptr);
                device->SetTextureStageState(1, D3DTSS_COLOROP,
                                             hasLighting && !batch.unlit ? D3DTOP_MODULATE : D3DTOP_DISABLE);
                device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            }
            if (FAILED(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, unsigned(batch.vertices.size() / 3),
                                               batch.vertices.data(), sizeof(Vertex))))
                success = false;
            vertices += unsigned(batch.vertices.size());
        }
    }
    if (camera.view.enabled) {
        // The gap between two feet is transparent in the original sprite.
        // Treat the small region occupied by our feet as our body, so looking
        // down through that gap does not silently select the floor instead.
        if (!modeledSelf && uint32_t(selfCid) == 1 && camera.view.pitch < -.65f) {
            float ownDepth = 4.f / std::cos(camera.view.pitch);
            float height = camera.eyeZ + ownDepth * std::sin(camera.view.pitch);
            bool body = height >= 0 && height <= 17;
            float groundDepth = camera.eyeZ / -std::sin(camera.view.pitch),
                  forward = groundDepth * std::cos(camera.view.pitch);
            if (!body && forward >= 0 && forward < 4) {
                ownDepth = groundDepth - .2f;
                body = true;
            }
            if (body && ownDepth <= aimDepth + .2f) {
                for (auto &s : sprites)
                    if (s.plane == -4 && field<uint64_t>(s.data, 0xc) == selfCid) {
                        aim.cid = selfCid;
                        aim.x = s.x + 12;
                        aim.y = s.y + 28;
                        memcpy(aim.icon, s.data, 216);
                        break;
                    }
            }
        }
        PublishAim(aim);
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetPixelShader(nullptr);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        device->SetTexture(0, nullptr);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        float x = desc.Width * .5f - .5f, y = desc.Height * .5f - .5f;
        DWORD color = aim.cid ? 0xff9de6ad : 0xffeeeeee;
        struct CrossVertex {
            float x, y, z, rhw;
            DWORD color;
        };
        std::vector<CrossVertex> cross;
        auto bar = [&](float left, float top, float right, float bottom) {
            CrossVertex a = {left, top, 0, 1, color}, b = {right, top, 0, 1, color},
                        c = {right, bottom, 0, 1, color}, d = {left, bottom, 0, 1, color};
            cross.insert(cross.end(), {a, b, c, a, c, d});
        };
        bar(x - 12, y - 1, x - 4, y + 1);
        bar(x + 4, y - 1, x + 12, y + 1);
        bar(x - 1, y - 12, x + 1, y - 4);
        bar(x - 1, y + 4, x + 1, y + 12);
        if (FirstPersonAimActive())
            device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 8, cross.data(), sizeof(CrossVertex));
        // Passive north-up minimap: only native appearances already received
        // for this level, never unseen server tiles or another floor.
        float size = desc.Width * .22f, mapScale = size / logical.Width;
        float mapX = desc.Width - size - 12, mapY = 12, mapW = logical.Width * mapScale,
              mapH = logical.Height * mapScale;
        cross.clear();
        color = 0xe00b1015;
        bar(mapX - 3, mapY - 3, mapX + mapW + 3, mapY + mapH + 3);
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, cross.data(), sizeof(CrossVertex));
        device->SetFVF(fvf);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
        auto mapLight = directLights.find(currentLevel);
        if (mapLight != directLights.end()) {
            device->SetPixelShader(firstPersonLightingShader);
            device->SetTexture(1, mapLight->second.gpu);
            device->SetPixelShaderConstantF(0, mapLight->second.uv, 1);
            float bounds[] = {float(logical.Width), float(logical.Height), 1.f / 32.f, 0},
                  off[] = {0, 0, 0, 0};
            device->SetPixelShaderConstantF(1, bounds, 1);
            device->SetPixelShaderConstantF(2, off, 1);
            device->SetPixelShaderConstantF(3, off, 1);
            device->SetPixelShaderConstantF(4, off, 1);
            device->SetPixelShaderConstantF(5, off, 1);
        } else {
            auto mapIllumination = levelLighting.find(currentLevel);
            if (mapIllumination != levelLighting.end() && mapIllumination->second) {
                device->SetTexture(1, mapIllumination->second);
                device->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
                device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE);
                device->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
                device->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TEXTURE);
            }
        }
        // Adjacent tiles often use the same texture. Keep the layer order
        // intact while drawing each consecutive run with a single call.
        IDirect3DTexture9 *mapTexture = nullptr;
        std::vector<Vertex> tiles;
        auto flushTiles = [&] {
            if (tiles.empty())
                return;
            device->SetTexture(0, mapTexture);
            device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, unsigned(tiles.size() / 3), tiles.data(), sizeof(Vertex));
            tiles.clear();
        };
        for (auto &s : sprites)
            if (s.level == currentLevel && s.plane <= 6 && s.plane >= -6 && (s.color >> 24) && !s.spaceMask) {
                auto t =
                    s.appearance ? s.appearance : texture(device, icons, pixels, field<unsigned>(s.data, 0));
                if (!t || !t->gpu)
                    continue;
                float left = std::max(0.f, s.x), top = std::max(0.f, s.y),
                      right = std::min(float(logical.Width), s.x + t->w),
                      bottom = std::min(float(logical.Height), s.y + t->h);
                if (left >= right || top >= bottom)
                    continue;
                auto p = [&](float px, float py) {
                    return Vertex{mapX + px * mapScale,
                                  mapY + py * mapScale,
                                  0,
                                  1,
                                  s.color,
                                  t->u0 + (px - s.x) / t->w * (t->u1 - t->u0),
                                  t->v0 + (py - s.y) / t->h * (t->v1 - t->v0),
                                  px / lightWidth,
                                  py / lightHeight};
                };
                auto a = p(left, top), b = p(right, top), c = p(right, bottom), d = p(left, bottom);
                if (mapTexture != t->gpu) {
                    flushTiles();
                    mapTexture = t->gpu;
                }
                tiles.insert(tiles.end(), {a, b, c, a, c, d});
            }
        flushTiles();
        device->SetPixelShader(nullptr);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        device->SetTexture(0, nullptr);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        float playerX = mapX + camera.playerX * mapScale, playerY = mapY + camera.playerY * mapScale,
              rx = std::cos(camera.view.yaw), ry = std::sin(camera.view.yaw), fx = ry, fy = -rx;
        CrossVertex pointer[] = {{playerX + fx * 8, playerY + fy * 8, 0, 1, 0xff7dff98},
                                 {playerX - fx * 4 + rx * 4, playerY - fy * 4 + ry * 4, 0, 1, 0xff7dff98},
                                 {playerX - fx * 4 - rx * 4, playerY - fy * 4 - ry * 4, 0, 1, 0xff7dff98}};
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, pointer, sizeof(CrossVertex));
    }
    activeCamera = nullptr;
    for (auto &t : textTextures)
        if (t.gpu)
            t.gpu->Release();
    for (auto &t : spaceTextures)
        if (t.gpu)
            t.gpu->Release();
    for (auto &light : directLights)
        light.second.gpu->Release();
    if (ownScene)
        device->EndScene();
    device->SetDepthStencilSurface(nullptr);
    if (oldTarget)
        device->SetRenderTarget(0, oldTarget);
    device->SetDepthStencilSurface(oldDepth);
    state->Apply();
    if (success && vertices) {
        success = SUCCEEDED(device->StretchRect(work, nullptr, target, nullptr, D3DTEXF_POINT));
        if (success)
            capture(device, target, desc);
    }
    work->Release();
    depth->Release();
    if (oldDepth)
        oldDepth->Release();
    if (oldTarget)
        oldTarget->Release();
    state->Release();
    target->Release();
    LARGE_INTEGER renderEnded;
    QueryPerformanceCounter(&renderEnded);
    static double elapsedMs = 0;
    static unsigned samples = 0;
    static ULONGLONG intervalStart = GetTickCount64();
    elapsedMs += 1000.0 * (renderEnded.QuadPart - renderStarted.QuadPart) / frequency.QuadPart;
    ++samples;
    if (++frames == 1 || frames % 120 == 0) {
        characterReport().flush();
        if (diagnostic == INVALID_HANDLE_VALUE) {
            wchar_t path[MAX_PATH] = {};
            ModEnvironmentVariable(L"PRIMERA_VOLUME_LOG", path, MAX_PATH);
            diagnostic = path[0] ? CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                               nullptr, OPEN_ALWAYS, 0, nullptr)
                                 : INVALID_HANDLE_VALUE;
        }
        unsigned kinds[15] = {}, verticalDoors = 0;
        for (auto &s : sprites)
            if (s.kind < 15) {
                ++kinds[s.kind];
                if (s.kind == 1 && s.axis == 2 && (s.color >> 24) != 0)
                    ++verticalDoors;
            }
        auto now = GetTickCount64();
        char line[400];
        sprintf_s(line,
                  "volume frame=%u sprites=%u floors=%u vertices=%u size=%ux%u captured=%d success=%d "
                  "doors=%u verticalDoors=%u glass=%u surfaces=%u seats=%u library=%u models=%u machines=%u renderMs=%.2f presentFps=%.1f\r\n",
                  frames, unsigned(sprites.size()), floors, vertices, desc.Width, desc.Height,
                  int(savedFrame), int(success), kinds[1], verticalDoors, kinds[2] + kinds[6], kinds[3],
                  unsigned(seating.size()), unsigned(useModels), drawnModels, drawnMachines, elapsedMs / samples,
                  now > intervalStart ? 1000.0 * samples / (now - intervalStart) : 0.0);
        DWORD written;
        if (diagnostic != INVALID_HANDLE_VALUE)
            WriteFile(diagnostic, line, DWORD(strlen(line)), &written, nullptr);
        elapsedMs = 0;
        samples = 0;
        intervalStart = now;
    }
    return success && vertices > 0;
}
