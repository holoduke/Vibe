// THE CASTLE'S STONE STAIRCASE (engine/stone_stairs.h, levels/city/places/castle_stairs): the land is under the steps everywhere, comes no
// higher than its walls outside them and is as it was a few metres off; and the stairs can be walked from the bridge to the car park.
#include <catch2/catch_test_macros.hpp>

#include "engine/stone_stairs.h"
#include "engine/terrain.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <vector>

using namespace vibe;

namespace {
std::string stairs_col() {
    std::ifstream in(VIBE_SOURCE_DIR "/levels/city/places/castle_stairs/stairs.col");
    std::stringstream s; s << in.rdbuf();
    return s.str();
}
constexpr float kAt[3] = { 86.0f, 42.0f, 328.0f };      // (castle_stairs.places)
}

TEST_CASE("stone stairs: the land lies under the steps and no higher than the walls", "[stairs]") {
    const stone_stairs::Run r = stone_stairs::read(stairs_col(), kAt[0], kAt[1], kAt[2]);
    REQUIRE(r.m.size() > 40);
    // a slope that stands 2 m over the stairs in one place and 2 m under them in another
    const auto hill = [](float x, float z) { return 38.5f + 0.27f * (x - 74.0f) + 2.0f * std::sin(x * 0.5f) + 0.2f * (z - 329.0f); };
    for (size_t i = 0; i + 1 < r.m.size(); ++i) {
        const auto &a = r.m[i], &b = r.m[i + 1];
        const float l = std::hypot(b.x - a.x, b.z - a.z), nx = -(b.z - a.z) / l, nz = (b.x - a.x) / l;
        for (float e = -a.half + stone_stairs::kWall; e <= a.half - stone_stairs::kWall; e += 0.2f)
            REQUIRE(stone_stairs::ground(r, hill(a.x + nx * e, a.z + nz * e), a.x + nx * e, a.z + nz * e) <= a.y - 0.30f);
        for (float s : { -1.0f, 1.0f }) {
            const float x = a.x + nx * s * (a.half + 0.1f), z = a.z + nz * s * (a.half + 0.1f);
            REQUIRE(stone_stairs::ground(r, hill(x, z), x, z) <= stone_stairs::nearest(r, x, z).y + 0.5f);
        }
    }
    REQUIRE(stone_stairs::ground(r, 50.0f, 86.0f, 345.0f) == 50.0f);
    REQUIRE(stone_stairs::distance(r, 86.0f, 345.0f) > stone_stairs::kReach);
    REQUIRE(stone_stairs::distance(r, r.m[20].x, r.m[20].z) < 0.0f);
}

TEST_CASE("stone stairs: a walk from the bridge to the car park without a gap or a step too high", "[stairs]") {
    struct Box { float x0, y0, z0, x1, y1, z1; };
    std::vector<Box> boxes;
    std::istringstream in(stairs_col());
    for (std::string l; std::getline(in, l);) {
        Box b{};
        if (std::sscanf(l.c_str(), "box %f %f %f %f %f %f", &b.x0, &b.y0, &b.z0, &b.x1, &b.y1, &b.z1) == 6)
            boxes.push_back({ b.x0 + kAt[0], b.y0 + kAt[1], b.z0 + kAt[2], b.x1 + kAt[0], b.y1 + kAt[1], b.z1 + kAt[2] });
    }
    REQUIRE(boxes.size() > 100);
    const auto top = [&](float x, float z) { float t = -1e9f; for (const Box& b : boxes) if (x >= b.x0 && x <= b.x1 && z >= b.z0 && z <= b.z1) t = std::max(t, b.y1); return t; };
    const stone_stairs::Run r = stone_stairs::read(stairs_col(), kAt[0], kAt[1], kAt[2]);
    float last = 39.305f;      // (the bridge's deck)
    for (size_t i = 1; i + 1 < r.m.size(); ++i)
        for (float t = 0.0f; t < 1.0f; t += 0.1f) {
            const float x = r.m[i].x + t * (r.m[i + 1].x - r.m[i].x), z = r.m[i].z + t * (r.m[i + 1].z - r.m[i].z);
            if (x > 99.9f) continue;      // (the car park's slab)
            const float y = top(x, z);
            INFO(x << " " << z);
            REQUIRE(std::abs(y - last) < 0.36f);      // (two steps at most at a column's edge; collision::kStepHeight is more)
            last = y;
        }
    REQUIRE(std::abs(last - 44.46f) < 0.02f);
    REQUIRE(r.m.back().x >= kCastlePark[0] - 0.05f);
}
