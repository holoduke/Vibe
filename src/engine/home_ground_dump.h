#pragma once
// THE HOME TILE'S GROUND AND THE CASTLE ROAD, AS A FILE (2026-12-13, agent "pkg4"; docs/ARCHITECTURE.md "Step P").
// What the castle's surroundings were placed on at every start until batch 4 - the stored height map after every
// cut (a saved sculpt, the river, the stream, the shelves, the chapel's pad) and the castle road - is not something
// an offline tool can make: it is the game's start-up. The game writes it (VIBE_DUMP_HOME_GROUND=<file>, at the point
// where the castle's surroundings were placed: vk_engine/places/world.cpp) and vibe_placeauthor castle_grounds /
// castle_outposts reads it (tools/place_pkg/author_main.cpp). The file is the author's input, not shipped.
#include "engine/road.h"
#include "engine/terrain.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::home_ground {

struct Dump {
    Heightmap hm;
    Road road;
    float water = 0.0f, plateau = 0.0f;
    glm::vec3 church{0.0f};
    bool church_placed = false;
};

constexpr uint32_t kMagic = 0x31474856u;      // "VHG1"

inline bool write(const std::string& path, const Dump& d) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto put = [&](const void* p, size_t n) { std::fwrite(p, 1, n, f); };
    auto putv = [&](const auto& v) { put(&v, sizeof(v)); };
    putv(kMagic);
    putv(d.hm.dim); putv(d.hm.cell); putv(d.hm.origin_x); putv(d.hm.origin_z);
    put(d.hm.heights.data(), d.hm.heights.size() * sizeof(float));
    putv(d.water); putv(d.plateau);
    const uint32_t n = uint32_t(d.road.pts.size());
    putv(n);
    put(d.road.pts.data(), n * sizeof(glm::vec3));
    putv(d.road.half_width); putv(d.road.shoulder); putv(d.road.blend);
    putv(d.road.bb_min); putv(d.road.bb_max); putv(d.road.paved_bb_min); putv(d.road.paved_bb_max);
    putv(d.road.spur_a); putv(d.road.spur_tip); putv(d.road.spur_b);
    const int32_t wh = d.road.with_highways ? 1 : 0, cp = d.church_placed ? 1 : 0;
    putv(wh); putv(d.church); putv(cp);
    const bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

inline bool read(const std::string& path, Dump& d) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    bool ok = true;
    auto get = [&](void* p, size_t n) { if (std::fread(p, 1, n, f) != n) ok = false; };
    auto getv = [&](auto& v) { get(&v, sizeof(v)); };
    uint32_t magic = 0;
    getv(magic);
    if (magic != kMagic) { std::fclose(f); return false; }
    getv(d.hm.dim); getv(d.hm.cell); getv(d.hm.origin_x); getv(d.hm.origin_z);
    if (!ok || d.hm.dim <= 0 || d.hm.dim > 16384) { std::fclose(f); return false; }
    d.hm.heights.resize(size_t(d.hm.dim + 1) * size_t(d.hm.dim + 1));
    get(d.hm.heights.data(), d.hm.heights.size() * sizeof(float));
    getv(d.water); getv(d.plateau);
    uint32_t n = 0;
    getv(n);
    if (!ok || n > 1000000u) { std::fclose(f); return false; }
    d.road.pts.resize(n);
    get(d.road.pts.data(), n * sizeof(glm::vec3));
    getv(d.road.half_width); getv(d.road.shoulder); getv(d.road.blend);
    getv(d.road.bb_min); getv(d.road.bb_max); getv(d.road.paved_bb_min); getv(d.road.paved_bb_max);
    getv(d.road.spur_a); getv(d.road.spur_tip); getv(d.road.spur_b);
    int32_t wh = 0, cp = 0;
    getv(wh); getv(d.church); getv(cp);
    d.road.with_highways = wh != 0; d.church_placed = cp != 0;
    std::fclose(f);
    return ok;
}

}  // namespace vibe::home_ground
