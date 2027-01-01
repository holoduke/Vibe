#pragma once
// WHERE A ROCK'S PICTURES LIE (2027-01-01). Every piece of the rock kits has a small bake of its own (normal, height, occlusion,
// tops: three layers), and the scanned ones a photograph and its fine normal (engine/cliff_assets.h). Each is a texture of its own
// in the scene's arrays (bindings 76, 85 and 86; shaders/rock_pictures.glsl), so each keeps only the levels the nearest rock that
// wears it needs (vk_engine/core/tex_stream_gpu.cpp). No Vulkan here: tests/test_sea_cliffs.cpp, tag [rockpictures].
#include "engine/cliff_assets.h"

#include <algorithm>
#include <array>
#include <limits>

namespace vibe::rockf {

constexpr int kPieceSlots = 160;       // the bakes' array (binding 76): a slot a piece, more than there are
constexpr int kPhotoSlots = 40;        // the photographs' arrays (85 colour, 86 fine normal)

// The photographs' order: the walls' own, the walls' shared ones (four small pieces to one), the small stones', the mountains'
// ground, the boulders' own, the boulders' shared ones, the faces cut for a road.
struct PhotoOrder {
    int first = 0, n = 0, own = 0;     // the scanned walls' pieces in the kit: the first, how many, how many have a picture of their own
    int shared() const { return (n - own + 3) / 4; }
    int stones() const { return own + shared(); }
    int face() const { return stones() + 1; }
    int boulders() const { return face() + 1; }
    int cuts() const { return boulders() + kBoulderOwn + (kBoulders - kBoulderOwn + 3) / 4; }
    int count() const { return cuts() + kCutPhotos; }
};

// Which photograph piece `piece` wears (-1: none), and how much of the picture's width is its own (1, or 0.5 where four share one):
// shaders/rock_breaker.glsl rk_scan_place says the same.
struct PhotoOf { int slot = -1; float part = 1.0f; };
inline PhotoOf photo_of(const PhotoOrder& o, int piece) {
    if (o.n <= 0 || piece < 0) return {};
    const bool loose = piece < kBoulders;
    int k = loose ? piece : piece - o.first;
    if (k < 0) return {};
    if (!loose && k >= o.n + kVaryCount) { k -= o.n + kVaryCount; return k < kCutCount ? PhotoOf{ o.cuts() + k / 2 } : PhotoOf{}; }
    if (!loose && k >= o.n) k = kVary[k - o.n].from;
    const int own = loose ? kBoulderOwn : o.own, base = loose ? o.boulders() : 0;
    return k < own ? PhotoOf{ base + k } : PhotoOf{ base + own + (k - own) / 4, 0.5f };
}

// What every picture is needed for, from the rocks near the eye: the least of (distance x repeats a metre) among those that wear it.
struct PictureNeed {
    static constexpr float unused = std::numeric_limits<float>::max();      // (as texstream::MaterialDemand's)
    std::array<float, kPieceSlots> bake;
    std::array<float, kPhotoSlots> photo;
    PictureNeed() { bake.fill(unused); photo.fill(unused); }
    void touch(const PhotoOrder& o, int piece, float q, bool its_bake = true) {
        if (piece < 0 || piece >= kPieceSlots) return;
        if (its_bake) bake[size_t(piece)] = std::min(bake[size_t(piece)], q);
        const PhotoOf p = photo_of(o, piece);
        if (p.slot >= 0 && p.slot < kPhotoSlots) photo[size_t(p.slot)] = std::min(photo[size_t(p.slot)], q * p.part);
    }
};

} // namespace vibe::rockf
