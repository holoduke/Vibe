#pragma once
// THE ROCK KITS' FILE (RKF2, written by tools/rocks and tools/shore): for each piece its name, its three levels of detail, and the grid of
// solid cells one walks and stands on. Read by vk_engine/nature/rock_formations.cpp (every kit) and world_props.cpp (the home land's boulders).
#include "engine/seg_pack.h"
#include "game/level.h"

#include <glm/glm.hpp>

#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace vibe::rockf {

constexpr int kFileLevels = 3;
struct FilePiece {
    std::string name;
    std::array<game::LevelMesh, kFileLevels> lod;     // vertices, indices and box; no material
    glm::vec3 org{ 0.0f }; float cell = 1.0f; glm::ivec3 n{ 0 };      // the grid: `cell` metres a side from `org`, x fastest, then y, then z
    std::vector<uint8_t> solid;
};

// False, and `out` empty, when the file is missing or broken. (In a release: its packed copy, unpacked to the same bytes - engine/seg_pack.h.)
// want(number, name): which pieces; the others are stepped over and stand in `out` with their name alone.
template <class Want> bool read_kit(const char* path, std::vector<FilePiece>& out, const Want& want) {
    out.clear();
    std::vector<uint8_t> bytes;
    if (!segpack::read_file_or_packed(path, bytes)) return false;
    size_t at = 0;
    const auto rd = [&](void* dst, size_t size, size_t n) {
        if (n > (bytes.size() - at) / size) return false;
        if (dst && n) std::memcpy(dst, bytes.data() + at, n * size);
        at += n * size;
        return true;
    };
    char magic[4]; uint32_t count = 0;
    bool ok = rd(magic, 1, 4) && std::memcmp(magic, "RKF2", 4) == 0 && rd(&count, 4, 1) && count < 64;
    for (uint32_t i = 0; ok && i < count; ++i) {
        FilePiece P;
        char name[25] = {}; uint32_t levels = 0;
        ok = rd(name, 1, 24) && rd(&levels, 4, 1) && levels == uint32_t(kFileLevels);
        P.name = name;
        const bool take = ok && want(int(i), P.name);
        for (int l = 0; ok && l < kFileLevels; ++l) {
            uint32_t nv = 0, ni = 0; float bb[6];
            ok = rd(&nv, 4, 1) && rd(&ni, 4, 1) && rd(bb, 4, 6) && nv < 4000000u && ni < 12000000u;
            if (!ok) break;
            game::LevelMesh& m = P.lod[size_t(l)];
            static_assert(sizeof(game::LevelVertex) == 32, "the file's vertex is the engine's");
            if (take) { m.verts.resize(nv); m.idx.resize(ni); }
            ok = rd(take ? m.verts.data() : nullptr, sizeof(game::LevelVertex), nv) && rd(take ? m.idx.data() : nullptr, 4, ni);
            m.bmin = glm::vec3(bb[0], bb[1], bb[2]); m.bmax = glm::vec3(bb[3], bb[4], bb[5]);
        }
        float g[4]; uint32_t n[3];
        ok = ok && rd(g, 4, 4) && rd(n, 4, 3) && uint64_t(n[0]) * n[1] * n[2] < 4000000u;
        if (!ok) break;
        P.org = glm::vec3(g[0], g[1], g[2]); P.cell = g[3]; P.n = glm::ivec3(int(n[0]), int(n[1]), int(n[2]));
        const size_t cells = size_t(n[0]) * n[1] * n[2];
        if (take) P.solid.resize(cells);
        ok = rd(take ? P.solid.data() : nullptr, 1, cells);
        if (ok) out.push_back(std::move(P));
    }
    if (!ok) out.clear();
    return ok && !out.empty();
}

}  // namespace vibe::rockf
