// What hangs over the rock (engine/rock_plants.h): where it is rooted, which way it hangs, and that it lies outside the face.
#include <catch2/catch_test_macros.hpp>

#include "engine/rock_plants.h"

#include <glm/geometric.hpp>

#include <cmath>
#include <functional>

using namespace vibe::rock_plants;

namespace {
// 20 m of land round the origin: its height and what it is.
Land land(const std::function<float(float, float)>& h, const std::function<uint8_t(float, float)>& under) {
    Land L;
    L.n = 160; L.cell = 0.125f; L.org = glm::vec2(-10.0f);
    L.h.resize(size_t(L.n * L.n)); L.under.resize(L.h.size());
    for (int z = 0; z < L.n; ++z)
        for (int x = 0; x < L.n; ++x) {
            const float px = L.org.x + (float(x) + 0.5f) * L.cell, pz = L.org.y + (float(z) + 0.5f) * L.cell;
            L.h[size_t(z * L.n + x)] = h(px, pz); L.under[size_t(z * L.n + x)] = under(px, pz);
        }
    return L;
}
} // namespace

TEST_CASE("plants hang over a wall's edge, and nowhere else", "[rock_plants]") {
    // soil to x = 0, then a rock face falling 4 m at 70 degrees, the ground before it
    const float tan70 = 2.747f;
    const Land L = land([&](float x, float) { return x < 0.0f ? 10.0f : std::max(10.0f - x * tan70, 6.0f); },
                        [](float x, float) { return uint8_t(x < 0.0f ? kSoil : x < 1.46f ? kRock : kSoil); });
    std::vector<Plant> P;
    find(L, glm::vec2(-8.0f), glm::vec2(8.0f), 1.0f, P);
    REQUIRE(P.size() > 15);
    for (const Plant& p : P) {
        CHECK(p.root.x > -0.45f);
        CHECK(p.root.x < 0.30f);
        CHECK(-std::sin(p.yaw) > 0.9f);                            // (out of the wall: +x)
        CHECK(p.lip <= kLipMax);
        CHECK(p.lean > 1.0f / tan70 - 0.12f);                      // (it lies on the face, not in it)
        CHECK(p.lean < 1.0f / tan70 + 0.35f);
        CHECK(p.size * kLength[p.kind] < 5.0f);
    }
    std::vector<Plant> again;
    find(L, glm::vec2(-8.0f), glm::vec2(8.0f), 1.0f, again);
    REQUIRE(again.size() == P.size());
    CHECK(again.back().root == P.back().root);
    Land next = L;                                                 // (the same wall, seen from the next chart)
    next.org.x -= kRepeat;
    std::vector<Plant> there;
    find(next, glm::vec2(-8.0f - kRepeat, -8.0f), glm::vec2(8.0f - kRepeat, 8.0f), 1.0f, there);
    CHECK(there.size() == P.size());
    std::vector<Plant> none;
    find(L, glm::vec2(-8.0f), glm::vec2(8.0f), 0.0f, none);      // (in the snow, in the desert)
    CHECK(none.empty());
}

TEST_CASE("no plant hangs on level ground, a bank of earth, washed rock or a low step", "[rock_plants]") {
    const auto count = [](const Land& L) { std::vector<Plant> P; find(L, glm::vec2(-8.0f), glm::vec2(8.0f), 1.0f, P); return P.size(); };
    const auto wall = [](float x, float) { return x < 0.0f ? 10.0f : 7.0f; };
    CHECK(count(land([](float, float) { return 10.0f; }, [](float, float) { return uint8_t(kRock); })) == 0);
    CHECK(count(land(wall, [](float, float) { return uint8_t(kSoil); })) == 0);
    CHECK(count(land(wall, [](float, float) { return uint8_t(kBare); })) == 0);
    CHECK(count(land([](float x, float) { return x < 0.0f ? 10.0f : 9.6f; }, [](float, float) { return uint8_t(kRock); })) == 0);
    CHECK(count(land([](float x, float) { return 10.0f - 0.7f * x; }, [](float, float) { return uint8_t(kRock); })) == 0);      // (a slope has no edge)
}

TEST_CASE("a small ledge takes short plants that end over its own drop", "[rock_plants]") {
    // a shelf 0.7 m deep, 0.9 m over the next one
    const Land L = land([](float x, float) { return x < -0.7f ? 12.0f : x < 0.0f ? 10.0f : 9.1f; }, [](float, float) { return uint8_t(kRock); });
    std::vector<Plant> P;
    find(L, glm::vec2(-8.0f), glm::vec2(8.0f), 1.0f, P);
    int on_ledge = 0;
    for (const Plant& p : P) {
        if (p.root.y > 11.0f) continue;
        ++on_ledge;
        CHECK(p.root.y > 9.9f);
        CHECK(p.kind != 1);
        CHECK(p.size * kLength[p.kind] <= p.lip + 0.9f * std::sqrt(1.0f + p.lean * p.lean) + 0.01f);
    }
    CHECK(on_ledge > 4);
}
