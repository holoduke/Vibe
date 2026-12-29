// Loading stalls while travelling (2026-12-05, "stall2"): the pure rules that keep streaming work off the
// frame thread - the patch terrain's node boxes (engine/terrain_patch_nodes.h).
#include <map>
#include <set>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/frame_budget.h"
#include "engine/terrain_patch_nodes.h"

#include <chrono>

#include <cmath>

TEST_CASE("node keys are unique per level and cell, negative cells included", "[stall][terrain_patch]") {
    REQUIRE(tpnodes::key(0, 0, 0) != tpnodes::key(1, 0, 0));
    REQUIRE(tpnodes::key(3, -1, 0) != tpnodes::key(3, 0, -1));
    REQUIRE(tpnodes::key(3, -1, -1) != tpnodes::key(3, 1, 1));
    REQUIRE(tpnodes::key(7, 5, -9) == tpnodes::key(7, 5, -9));
}

TEST_CASE("a node's box holds its samples with the margin", "[stall][terrain_patch]") {
    const auto ground = [](float x, float z) { return 0.01f * x + 0.02f * z; };      // a plane
    const float size = 64.0f;
    const tpnodes::Bounds b = tpnodes::sample(ground, 2, 3, size);
    const float lo = ground(128.0f, 192.0f), hi = ground(192.0f, 256.0f);
    REQUIRE(b.lo == Catch::Approx(lo - tpnodes::margin(size)));
    REQUIRE(b.hi == Catch::Approx(hi + tpnodes::margin(size)));
}

TEST_CASE("a parent's box holds its children's ground (what a child borrows until it is sampled)", "[stall][terrain_patch]") {
    // Rolling ground with a short wave: the child's samples fall between the parent's.
    const auto ground = [](float x, float z) { return 40.0f * std::sin(x * 0.011f) * std::cos(z * 0.013f) + 6.0f * std::sin(x * 0.07f + z * 0.05f); };
    for (int level = 1; level <= 7; ++level) {
        const float psize = 16.0f * float(1 << level), csize = psize * 0.5f;
        for (int pz = -3; pz <= 3; ++pz)
            for (int px = -3; px <= 3; ++px) {
                const tpnodes::Bounds p = tpnodes::sample(ground, px, pz, psize);
                for (int k = 0; k < 4; ++k) {
                    const int cx = px * 2 + (k & 1), cz = pz * 2 + (k >> 1);
                    const tpnodes::Bounds c = tpnodes::sample(ground, cx, cz, csize);
                    // the child's samples themselves (without its own margin) lie in the parent's box
                    REQUIRE(c.lo + tpnodes::margin(csize) >= p.lo);
                    REQUIRE(c.hi - tpnodes::margin(csize) <= p.hi);
                }
            }
    }
}

TEST_CASE("a patch keeps its place and its heights are worked out in turn", "[stall][terrain_patch]") {
    tpnodes::HeightCache c;
    // 200 patches standing still: every one worked out when it is new, then each level at its own pace, spread over the frames.
    const auto level = [](uint32_t i) { return int(i / 25u); };
    std::vector<uint32_t> at(200), made(200, 0);
    for (uint32_t f = 1; f <= 64; ++f) {
        uint32_t due = 0;
        std::set<uint32_t> used;
        for (uint32_t i = 0; i < 200; ++i) {
            const auto p = c.place(1000u + i, level(i), f, false);
            if (f == 1) { CHECK(p.due); at[i] = p.at; }
            CHECK(p.at == at[i]);
            CHECK(p.at < tpnodes::HeightCache::kPlaces);
            used.insert(p.at);
            if (p.due) { made[i] = f; ++due; }
            CHECK(f - made[i] < tpnodes::HeightCache::period(level(i)));      // (never older than its pace allows)
        }
        CHECK(used.size() == 200u);
        if (f > 1) { CHECK(due >= 50u); CHECK(due <= 70u); }                    // (25 + 25/2 + 25/4 + 125/8 = 59)
    }
}

TEST_CASE("patches coming and going never share a place, and one that comes back is worked out again", "[stall][terrain_patch]") {
    tpnodes::HeightCache c;
    for (uint32_t f = 1; f <= 300; ++f) {      // a camera on its way: 400 patches a frame, 13 of them new
        std::map<uint32_t, uint64_t> owner;
        for (uint32_t i = 0; i < 400; ++i) {
            const uint64_t node = uint64_t(f) * 13u + i;
            const auto p = c.place(node, 6, f, false);
            CHECK(owner.emplace(p.at, node).second);
            if (i >= 387u) CHECK(p.due);
        }
    }
    CHECK(c.place(1u, 6, 301, false).due);
    // the whole room at once, a cut and a change of chart
    c.clear();
    for (uint32_t i = 0; i < tpnodes::HeightCache::kPlaces; ++i) CHECK(c.place(i, 7, 400, false).due);
    std::set<uint32_t> places;
    for (uint32_t i = 0; i < tpnodes::HeightCache::kPlaces; ++i) places.insert(c.place(9000u + i, 7, 401, false).at);
    CHECK(places.size() == tpnodes::HeightCache::kPlaces);
    CHECK(c.place(9000u, 7, 401, true).due);
}

TEST_CASE("the walk ahead starts where the camera will be, scaled by speed and capped", "[stall][terrain_patch]") {
    const glm::vec3 eye(100.0f, 50.0f, -20.0f);
    // standing or walking slowly: no lead
    REQUIRE(tpnodes::lead_point(eye, glm::vec3(0.0f), tpnodes::kLeadS, tpnodes::kLeadMax) == eye);
    REQUIRE(tpnodes::lead_point(eye, glm::vec3(2.0f, 0.0f, 0.0f), tpnodes::kLeadS, tpnodes::kLeadMax) == eye);
    // driving 30 m/s north: 60 m ahead, height kept, vertical speed ignored
    const glm::vec3 a = tpnodes::lead_point(eye, glm::vec3(0.0f, -9.0f, 30.0f), 2.0f, 700.0f);
    REQUIRE(a.x == Catch::Approx(100.0f));
    REQUIRE(a.y == Catch::Approx(50.0f));
    REQUIRE(a.z == Catch::Approx(40.0f));
    // flying 500 m/s: capped
    const glm::vec3 f = tpnodes::lead_point(eye, glm::vec3(300.0f, 0.0f, 400.0f), 2.0f, 700.0f);
    REQUIRE(glm::length(f - eye) == Catch::Approx(700.0f));
    // NaN speed (a bad frame time) gives no lead
    const float nan = std::nanf("");
    REQUIRE(tpnodes::lead_point(eye, glm::vec3(nan, 0.0f, 0.0f), 2.0f, 700.0f) == eye);
}

TEST_CASE("a frame budget: the first item always, the next only while time is left", "[stall][budget]") {
    // the loop shape every streamer uses (engine/frame_budget.h)
    auto run = [](double ms, int todo, double cost_ms) {
        vibe::FrameBudget b(ms);
        int made = 0;
        for (int k = 0; k < todo; ++k) {
            if (k > 0 && b.spent()) break;
            const auto t0 = std::chrono::steady_clock::now();
            while (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() < cost_ms) {}
            ++made;
        }
        return made;
    };
    REQUIRE(run(0.0, 10, 0.0) == 1);              // spent at once: still one
    REQUIRE(run(1e6, 10, 0.0) == 10);             // all of them
    const int n = run(5.0, 100, 1.0);             // ~1 ms each in 5 ms: about five (a busy machine may take fewer)
    REQUIRE(n >= 1);
    REQUIRE(n <= 6);
}
