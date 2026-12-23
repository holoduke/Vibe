#pragma once
// STONES AND CRATERS (2026-12-23, the owner: "remaining stones are floating ... also make the hole very stoney").
// Pure rules, no engine types (tests/test_security.cpp):
//
//   * crater_takes: does a stone of radius r at p go when this crater is blown? The ONE test for every stone that was
//     placed on the ground that was: the outcrops' cells (places/objects.cpp), the home tile's boulders (craters.cpp),
//     the rock formations (nature/rock_formations_gpu.cpp). What is placed again on the new ground (the scree, the
//     cliff walls, the stone carpet) does not ask;
//   * crater_blocks: the broken rock that lies in and round the hole instead - a pure function of the crater's place
//     and size, so every machine lays the same. Where each stands (the lowest ground under it) is the caller's.
#include "engine/crater_shape.h"

#include <cstdint>
#include <vector>

namespace vibe {

inline bool crater_takes(const CraterRec& c, float x, float z, float r) {
    if (r > 1.5f * c.rc) return false;                               // (bigger than the hole: bedrock, it stands)
    const float reach = std::max(1.45f * c.rc, c.rc + 0.8f * r);     // (blown away, buried under the thrown earth, or left without its footing)
    const float dx = x - c.pos.x, dz = z - c.pos.z;
    return dx * dx + dz * dz < reach * reach;
}

struct CraterBlock {
    glm::vec2 p{0.0f};
    float r = 0.0f;         // its radius (m)
    float yaw = 0.0f;
    float bury = 0.0f;      // the share of its height in the ground
    float pick = 0.0f;      // 0..1: which model
    float rr = 0.0f;        // how far out, in bowl radii
};

inline std::vector<CraterBlock> crater_blocks(const CraterRec& c) {
    std::vector<CraterBlock> out;
    uint32_t s = uint32_t(int32_t(std::floor(c.pos.x * 4.0f))) * 0x8da6b343u ^ uint32_t(int32_t(std::floor(c.pos.z * 4.0f))) * 0xd8163841u ^ 0x5bd1e995u;
    auto u = [&s] { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFFFu) / 16777216.0f; };
    const float k = std::clamp(c.rc / 7.9f, 0.45f, 1.3f);            // (an aircraft's bomb: 1)
    // floor: the blocks that fell back in; wall: broken bedrock standing out of it; rim: what was heaved up; round it: what flew
    struct Ring { float n, r0, r1, size0, size1, bury; };
    static constexpr Ring rings[] = { { 26, 0.00f, 0.50f, 0.26f, 1.30f, 0.24f }, { 44, 0.48f, 0.96f, 0.24f, 1.10f, 0.42f },
                                      { 34, 0.96f, 1.22f, 0.20f, 0.90f, 0.32f }, { 30, 1.22f, 2.20f, 0.16f, 0.60f, 0.26f } };
    for (const Ring& g : rings) {
        const int n = int(g.n * (0.35f + 0.65f * k * k) + 0.5f);
        for (int i = 0; i < n; ++i) {
            CraterBlock b;
            const float a = 6.2831853f * u();
            b.rr = std::sqrt(g.r0 * g.r0 + (g.r1 * g.r1 - g.r0 * g.r0) * u());
            const float t = u();
            b.r = (g.size0 + (g.size1 - g.size0) * t * t) * k;   // (many of a hand's width, a few of a man's height)
            b.p = glm::vec2(c.pos.x + std::cos(a) * b.rr * c.rc, c.pos.z + std::sin(a) * b.rr * c.rc);
            b.yaw = 6.2831853f * u();
            b.bury = g.bury * (0.7f + 0.6f * u());
            b.pick = u();
            // (no two big ones in each other)
            bool clash = false;
            for (const CraterBlock& o : out) if (glm::distance(o.p, b.p) < 0.75f * (o.r + b.r)) { clash = true; break; }
            if (!clash) out.push_back(b);
        }
    }
    return out;
}

const std::vector<CraterRec>& crater_list_home();      // (people/security_world.cpp) every crater of the session, home coordinates

}  // namespace vibe
