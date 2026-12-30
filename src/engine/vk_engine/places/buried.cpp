// buried.cpp - counts what lies under the ground (engine/buried.h). Costs nothing unless VIBE_LOG_BURIED is set.
#include "engine/buried.h"

#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/vk_engine/rock_formations.h"
#include "game/level.h"

#include <cstdlib>
#include <map>
#include <string>

namespace vibe::buried {
namespace {
std::map<std::string, Count> g_sum;
float g_water = 0.0f;
float depth(const glm::vec3& p) { return world_drawn_ground_height(p.x, p.z, g_water, 9) - p.y; }
void add(Count& c, float d) { ++c.tris; c.under += d > 0.05f; c.deep += d > 1.5f; }
}  // namespace

bool on() {
    static const bool y = std::getenv("VIBE_LOG_BURIED") != nullptr;      // VIBE_LOG_BURIED=1: how many triangles of what stands still lie under the ground
    return y;
}

void part(const char* what, const game::LevelMesh& m, const glm::mat4& X) {
    Count c;
    const auto at = [&](size_t i) { return glm::vec3(X * glm::vec4(m.verts[m.idx[i]].p, 1.0f)); };
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3)
        add(c, least_depth(depth, at(t), at(t + 1), at(t + 2)));
    Count& s = g_sum[what];
    s.tris += c.tris; s.under += c.under; s.deep += c.deep;
    if (c.under > 1500) {
        const glm::vec3 mid = glm::vec3(X * glm::vec4(0.5f * (m.bmin + m.bmax), 1.0f));
        log::infof("[buried] %s: %zu of %zu triangles under the ground (%zu over 1.5 m deep) at %.0f %.1f %.0f, %.0f x %.0f x %.0f m, material %d", what, c.under, c.tris, c.deep,
                   double(mid.x), double(mid.y), double(mid.z), double(m.bmax.x - m.bmin.x), double(m.bmax.y - m.bmin.y), double(m.bmax.z - m.bmin.z), m.tex_albedo);
    }
}

void rocks() {
    struct Why { size_t n = 0, whole = 0, mostly = 0, tris = 0, under = 0; };
    std::map<int, Why> by;
    std::vector<game::LevelMesh> low(rockf::kit().size());
    for (const rockf::Inst& in : rockf::instances()) {
        if (in.piece < 0) continue;
        const rockf::Piece& P = rockf::kit()[size_t(in.piece)];
        game::LevelMesh& m = low[size_t(in.piece)];
        if (m.idx.empty()) m = P.lod[rockf::kLevels - 1].whole();
        const glm::mat4 M = rockf::transform(in);
        Count c;
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3)
            add(c, least_depth(depth, glm::vec3(M * glm::vec4(m.verts[m.idx[t]].p, 1.0f)), glm::vec3(M * glm::vec4(m.verts[m.idx[t + 1]].p, 1.0f)), glm::vec3(M * glm::vec4(m.verts[m.idx[t + 2]].p, 1.0f))));
        Why& w = by[in.why];
        ++w.n; w.tris += c.tris; w.under += c.under;
        w.whole += c.under == c.tris;
        w.mostly += c.under * 10 >= c.tris * 9 && c.under < c.tris;
        if (c.under * 100 >= c.tris * 97) log::infof("[buried] rock %s (why %d) at %.0f %.1f %.0f: %zu of %zu under", P.name.c_str(), in.why, double(in.pos.x), double(in.pos.y), double(in.pos.z), c.under, c.tris);
    }
    for (const auto& [why, w] : by)
        log::infof("[buried] rocks, why %d: %zu pieces, %zu wholly under the ground, %zu nine tenths; %.0f %% of the coarsest level's triangles under", why, w.n, w.whole, w.mostly, 100.0 * double(w.under) / double(std::max<size_t>(w.tris, 1)));
}

void water(float level) { g_water = level; }

void report() {
    for (const auto& [what, c] : g_sum)
        log::infof("[buried] %s: %zu triangles, %zu under the ground (%.1f %%), %zu over 1.5 m deep", what.c_str(), c.tris, c.under, 100.0 * double(c.under) / double(std::max<size_t>(c.tris, 1)), c.deep);
}
}  // namespace vibe::buried
