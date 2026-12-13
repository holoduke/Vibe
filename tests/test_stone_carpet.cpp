// THE STONE CARPET (engine/stone_carpet.h, the C++ twin of shaders/stone_carpet.glsl and tuft_place.comp carpet_place):
// the same candidate always makes the same stone, the ground's material rule decides how many, hard ground and water
// carry none, the sizes follow the power law, and the meshes are closed stones of the right size.
#include "engine/stone_carpet.h"
#include "engine/veg_lod.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

using namespace vibe;
using namespace vibe::scarpet;

namespace {
// a slope of `deg` degrees: the normal's y
float ny_of(float deg) { return std::cos(deg * 3.14159265f / 180.0f); }
// the share of candidates kept over a patch of ground (the candidates of 40 cells, as the GPU makes them)
float kept_share(const Ground& g, uint32_t kind, float* mean_size = nullptr) {
    int n = 0, k = 0; double ss = 0.0;
    for (int cz = -4; cz < 4; ++cz)
        for (int cx = -5; cx < 5; ++cx)
            for (uint32_t c = 0; c < 400u; ++c) {
                float x, z;
                veglod::cl_candidate(float(cx) * 20.0f, float(cz) * 20.0f, 10.0f, c, kind, x, z);
                const Stone s = decide(cx, cz, c, kind, x, z, g);
                ++n;
                if (s.there) { ++k; ss += s.size; }
            }
    if (mean_size) *mean_size = k ? float(ss / k) : 0.0f;
    return float(k) / float(n);
}
}  // namespace

TEST_CASE("stone carpet: the same candidate makes the same stone, every time", "[stone_carpet]") {
    Ground g; g.h = 40.0f; g.ny = ny_of(40.0f); g.wl = 20.9f;
    for (int cx = -3; cx <= 3; ++cx)
        for (uint32_t c = 0; c < 300u; ++c) {
            float x0, z0, x1, z1;
            veglod::cl_candidate(float(cx) * 20.0f, 40.0f, 10.0f, c, 13u * 977u, x0, z0);
            veglod::cl_candidate(float(cx) * 20.0f, 40.0f, 10.0f, c, 13u * 977u, x1, z1);
            REQUIRE(x0 == x1);
            REQUIRE(z0 == z1);
            const Stone a = decide(cx, 2, c, 13u * 977u, x0, z0, g), b = decide(cx, 2, c, 13u * 977u, x1, z1, g);
            REQUIRE(a.there == b.there);
            REQUIRE(a.size == b.size);
            REQUIRE(a.shape == b.shape);
            REQUIRE(a.yaw == b.yaw);
            REQUIRE(a.bury == b.bury);
        }
    // (a candidate's stone does not depend on where the camera's block of cells happens to start: the cell is the world's)
    const Stone s1 = decide(7, -3, 55u, 12701u, 141.2f, -60.4f, g), s2 = decide(7, -3, 55u, 12701u, 141.2f, -60.4f, g);
    REQUIRE(s1.size == s2.size);
}

TEST_CASE("stone carpet: sizes follow the power law between 2 and 40 cm", "[stone_carpet]") {
    REQUIRE(size_of(0.0f) == Catch::Approx(kSizeMin).margin(1e-5));
    REQUIRE(size_of(1.0f) == Catch::Approx(kSizeMax).margin(1e-4));
    int small = 0, big = 0;
    for (int i = 0; i < 10000; ++i) {
        const float s = size_of((float(i) + 0.5f) / 10000.0f);
        REQUIRE(s >= kSizeMin - 1e-5f);
        REQUIRE(s <= kSizeMax + 1e-4f);
        if (s < 0.05f) ++small;
        if (s > 0.20f) ++big;
    }
    // many pebbles, few big stones
    REQUIRE(small > 5000);
    REQUIRE(big > 100);
    REQUIRE(big < 600);
}

TEST_CASE("stone carpet: how many from the ground's material - none on flat turf, many on scree and rock", "[stone_carpet]") {
    Ground flat;  flat.h = 30.0f;  flat.ny = ny_of(4.0f);  flat.wl = 20.9f;
    Ground scree; scree.h = 30.0f; scree.ny = ny_of(44.0f); scree.wl = 20.9f;
    Ground rock;  rock.h = 30.0f;  rock.ny = ny_of(52.0f); rock.wl = 20.9f;
    Ground wall;  wall.h = 30.0f;  wall.ny = ny_of(75.0f); wall.wl = 20.9f;
    Ground high;  high.h = 95.0f;  high.ny = ny_of(4.0f);  high.wl = 20.9f;
    Ground sand;  sand.h = 92.0f;  sand.ny = ny_of(3.0f);  sand.wl = 20.9f; sand.sand = 1.0f;
    const uint32_t K = 13u * 977u;
    REQUIRE(kept_share(flat, K) == 0.0f);                 // a lowland meadow: none
    REQUIRE(kept_share(wall, K) == 0.0f);                 // a face too steep to hold loose stones
    const float s_rock = kept_share(rock, K), s_scree = kept_share(scree, K);
    REQUIRE(s_rock > 0.10f);
    REQUIRE(s_scree > 0.03f);                             // (scree lies in patches: a share of the slope)
    REQUIRE(kept_share(high, K) > 0.05f);                 // the stony high ground (the quarry's floor lies at 92 m)
    REQUIRE(kept_share(sand, K) > kept_share(high, K));   // the sandstone country more
    // the weight itself: 0..1 and growing with the slope up to the rock
    float prev = -1.0f;
    for (float deg = 0.0f; deg <= 50.0f; deg += 5.0f) {
        const float w = weight(0.5f, 0.5f, 30.0f, ny_of(deg), 20.9f, 0.0f) ;
        REQUIRE(w >= 0.0f);
        REQUIRE(w <= 1.0f);
        if (deg >= 40.0f) REQUIRE(w >= prev - 1e-6f);
        prev = w;
    }
}

TEST_CASE("stone carpet: no stones on roads, paving, buildings, nor in the water", "[stone_carpet]") {
    const uint32_t K = 13u * 977u;
    Ground road; road.h = 40.0f; road.ny = ny_of(45.0f); road.wl = 20.9f; road.hard = true;
    REQUIRE(kept_share(road, K) == 0.0f);
    Ground wet; wet.h = 21.0f; wet.ny = ny_of(45.0f); wet.wl = 20.9f;          // (10 cm over the water: still its edge)
    REQUIRE(kept_share(wet, K) == 0.0f);
    Ground under; under.h = 15.0f; under.ny = ny_of(45.0f); under.wl = 20.9f;
    REQUIRE(kept_share(under, K) == 0.0f);
}

TEST_CASE("stone carpet: the meshes are closed stones, 1 m across, three levels of one outline", "[stone_carpet]") {
    for (int k = 0; k < kShapes; ++k) {
        float hh0 = 0.0f;
        for (int lv = 0; lv < 3; ++lv) {
            const StoneMesh M = make_stone(k, lv);
            const size_t tris = M.idx.size() / 3;
            REQUIRE(tris == size_t(lv == 0 ? 768 : lv == 1 ? 192 : 48));
            REQUIRE(M.p.size() == M.n.size());
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& p : M.p) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
            if (lv == 0) {
                REQUIRE(std::max(hi.x - lo.x, hi.z - lo.z) == Catch::Approx(1.0f).margin(1e-3));
                hh0 = M.half_h;
            }
            REQUIRE(M.half_h == Catch::Approx(hh0).margin(1e-5));        // (the shader sinks every level the same way)
            REQUIRE(M.half_h > 0.10f);
            REQUIRE(M.half_h < 0.45f);                                   // (field stones are flatter than they are wide)
            // closed and turned outward: the signed volume is positive and every normal points away from the middle
            double vol = 0.0;
            for (size_t t = 0; t < M.idx.size(); t += 3)
                vol += double(glm::dot(M.p[M.idx[t]], glm::cross(M.p[M.idx[t + 1]], M.p[M.idx[t + 2]]))) / 6.0;
            REQUIRE(vol > 0.03);
            int out = 0;
            for (size_t i = 0; i < M.p.size(); ++i) out += glm::dot(M.n[i], M.p[i]) > 0.0f ? 1 : 0;
            REQUIRE(out > int(M.p.size() * 95 / 100));
        }
    }
}

TEST_CASE("stone carpet: the height under a stone is never over the drawn ground at a kink (round 2: floating pebbles)", "[stone_carpet]") {
    // a cut's or a fill's toe, a ditch, a terrace's foot: flat, then rising 1:1.5 from k (the samples are 1 m apart)
    for (int s = 0; s < 2; ++s)
        for (float k = -0.95f; k < 1.95f; k += 0.05f) {
            auto f = [&](float x) { const float v = std::max(0.0f, 1.5f * (x - k)); return s == 0 ? v : -v; };      // (s 1: a crest)
            for (float t = 0.0f; t <= 1.0f; t += 0.05f) {
                const float h = kink(f(-1.0f), f(0.0f), f(1.0f), f(2.0f), t);
                REQUIRE(h <= f(t) + 1e-4f);                         // never over it
                REQUIRE(h >= f(t) - 0.76f);                         // (a crest: at most the line between the samples' error)
                if (s == 0) REQUIRE(h == Catch::Approx(f(t)).margin(1e-4));      // a hollow's kink: exactly on it
            }
        }
    // smooth or plane ground: the line between the samples
    for (float t = 0.0f; t <= 1.0f; t += 0.1f) REQUIRE(kink(1.0f, 1.3f, 1.6f, 1.9f, t) == Catch::Approx(1.3f + 0.3f * t).margin(1e-5));
}

TEST_CASE("stone carpet: hard ground - a car park's slab, a road to its verge - takes no stone, nor its edge (round 3)", "[stone_carpet]") {
    const glm::vec4 pad(100.0f, 300.0f, 126.0f, 346.0f);              // (a car park's slab, as plant_gpu.cpp sends it: 30 cm more)
    REQUIRE(touches_rect(pad, 113.0f, 320.0f, 0.05f));               // on it
    REQUIRE(touches_rect(pad, 99.9f, 320.0f, 0.15f));                // a 30 cm stone beside it: its edge would come up through
    REQUIRE_FALSE(touches_rect(pad, 99.5f, 320.0f, 0.15f));          // clear of it
    // a road: the centre line, half width to the verge's edge
    REQUIRE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 7.9f, 0.0f));
    REQUIRE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 8.1f, 0.2f));
    REQUIRE_FALSE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 8.5f, 0.2f));
    REQUIRE_FALSE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 60.0f, 0.0f, 0.2f));      // (past the segment's end)
}
