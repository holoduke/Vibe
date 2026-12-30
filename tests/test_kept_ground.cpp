// Kept ground (engine/kept_ground.h) and the verge's tufts (near_ground.h): the ground beside roads and between buildings.
// The rule's own logic and what is packed into the near ground's four bytes; the shader's reading of them against the C++.
#include "engine/kept_ground.h"
#include "engine/near_ground.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace vibe;
using Catch::Approx;

TEST_CASE("kept ground: a house keeps its garden, a post nothing, never more than 22 m", "[kept]") {
    const glm::vec4 house(0.0f, 0.0f, 12.0f, 10.0f), post(0.0f, 0.0f, 0.4f, 0.4f), hall(0.0f, 0.0f, 150.0f, 150.0f);
    CHECK(kept::reach(house) > 12.0f);
    CHECK(kept::reach(post) == Approx(1.5f));
    CHECK(kept::reach(hall) == Approx(22.0f));
    CHECK(kept::box_q(house, 5.0f, 5.0f) == Approx(0.0f));                                   // on it
    CHECK(kept::share(kept::box_q(house, 14.0f, 5.0f), 14.0f, 5.0f) == Approx(1.0f));        // beside its wall
    for (int k = 0; k < 64; ++k) {                                                           // open country, whatever the edge's wander
        const float x = 12.0f + 1.5f * kept::reach(house) + float(k), z = 3.0f * float(k);
        CHECK(kept::share(kept::box_q(house, x, 5.0f), x, z) == 0.0f);
    }
}

TEST_CASE("kept ground: a road's sides, and it never grows with the distance", "[kept]") {
    CHECK(kept::road_q(-3.0f) == 0.0f);
    CHECK(kept::share(kept::road_q(0.5f), 40.0f, 70.0f) == Approx(1.0f));
    CHECK(kept::share(kept::road_q(12.0f), 40.0f, 70.0f) == 0.0f);
    float was = 1.0f;
    for (float past = -2.0f; past < 12.0f; past += 0.1f) {
        const float s = kept::share(kept::road_q(past), 40.0f, 70.0f);
        CHECK(s <= was + 1e-5f);
        CHECK(was - s < 0.12f);                                                               // (no hard edge)
        was = s;
    }
}

TEST_CASE("kept ground: the stamp of a footprint is the rule at every texel, the nearest footprint wins", "[kept]") {
    constexpr int N = 64;
    const glm::vec4 a(110.0f, 210.0f, 118.0f, 216.0f), b(130.0f, 212.0f, 133.0f, 215.0f), out(400.0f, 400.0f, 420.0f, 420.0f);
    std::vector<float> q(size_t(N) * N, kept::kFar);
    for (const glm::vec4& f : { a, b, out }) kept::stamp(q, N, 100.0f, 200.0f, f);
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const float x = 100.0f + float(i), z = 200.0f + float(j);
            const float want = std::min(kept::box_q(a, x, z), kept::box_q(b, x, z)), got = q[size_t(j) * N + size_t(i)];
            if (want < 1.4f) CHECK(got == Approx(want).margin(1e-4f));
            else CHECK(got >= 1.4f);
        }
}

TEST_CASE("near ground: the kept share rides in the height's last bits and moves it two millimetres at most", "[kept]") {
    for (const float h : { -12.3f, 0.0f, 41.77f, 880.875f })
        for (int k = 0; k <= 7; ++k) {
            unsigned char px[4] = {};
            near_ground::pack(px, h);
            near_ground::tag_kept(px, float(k) / 7.0f);
            CHECK(near_ground::kept(px) == Approx(float(k) / 7.0f));
            CHECK(std::abs(near_ground::unpack(px) - h) < 0.0022f);
        }
}

TEST_CASE("near ground: a verge's tag - none on the asphalt, more tufts outward, below every other grass", "[kept]") {
    CHECK(near_ground::verge(5.0f, -3.0f) == 0);
    int was = 0;
    for (float past = -2.5f; past < 1.0f; past += 0.1f) {
        const int v = near_ground::verge(6.5f, past);
        CHECK(v >= near_ground::verge0);
        CHECK(v <= near_ground::verge1);
        CHECK(v >= was);
        was = v;
    }
    CHECK(was == near_ground::verge1);
    CHECK(near_ground::verge1 < near_ground::planted);
    // the shader reads the same two ends
    std::ifstream f("shaders/near_ground.glsl", std::ios::binary);
    REQUIRE(f.good());
    const std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(t.find(std::to_string(near_ground::verge0) + ".0") != std::string::npos);
    CHECK(t.find("near_verge(") != std::string::npos);
}

// near_ground.glsl near_trees1, in C++: what the shaders read back out of the mask.
static glm::vec4 trees_of(int v) {
    if (v > 240 && v < 255) { const bool p = v < 248; const float n = float((p ? 248 : 255) - v) / 7.0f; return { 0.0f, n, p ? n : 0.0f, 1.0f }; }
    if (v > 0 && v < 63) { const float s = 1.0f - (float(v) - 1.0f) / 62.0f, c = near_ground::under(s); return { s, c, v % 2 == 0 ? c : 0.0f, 1.0f }; }
    return { 0.0f, 0.0f, 0.0f, float(v) / 255.0f };
}

TEST_CASE("near ground: a tree's foot and the crowns' cover come back out of the mask, clear of every other mark", "[kept]") {
    for (const bool conifer : { false, true }) {
        for (int i = 0; i <= 20; ++i) {
            const float s = float(i) / 20.0f;
            const int f = near_ground::foot(s, conifer);
            CHECK(f >= 1);
            CHECK(f <= 62);                      // (63: bare ground without a tree)
            CHECK(std::abs(trees_of(f).x - s) < 0.035f);
            if (s > 0.05f) CHECK((trees_of(f).z > 0.0f) == conifer);
            const int w = near_ground::wood(s, conifer);
            CHECK(w > near_ground::mown);
            CHECK(std::abs(trees_of(w).y - (w == 255 ? 0.0f : s)) < 0.5f / 7.0f + 1e-4f);
            CHECK((trees_of(w).z > 0.0f) == (conifer && w != 255));
        }
        CHECK(near_ground::wood(0.0f, conifer) == 255);
        // From the stem out the crown's share never jumps: by itself on open ground, and under crowns of any thickness.
        for (int n = 0; n <= near_ground::wood_steps; ++n) {
            const float crown = float(n) / float(near_ground::wood_steps);
            float last = 1.0f;
            for (float s = 1.0f; s >= 0.0f; s -= 0.01f) {
                const float y = trees_of(near_ground::with_foot(near_ground::wood(crown, conifer), s, conifer)).y;
                CHECK(y >= crown - 0.06f);
                CHECK(std::abs(y - last) < 1.0f / float(near_ground::wood_steps) + 0.03f);      // (one step of the crowns' cover, where the one byte gives way to the other)
                last = y;
            }
            CHECK(std::abs(last - crown) < 1e-3f);
            CHECK(trees_of(near_ground::with_foot(near_ground::wood(crown, conifer), 0.9f, conifer)).x > 0.85f);      // (the stem itself is always told)
        }
        CHECK(near_ground::with_foot(0, 1.0f, conifer) == 0);                                  // paving stays paving
        CHECK(near_ground::with_foot(near_ground::mown, 0.8f, conifer) < 63);                  // a lawn has none at the stem
    }
    std::ifstream f("shaders/near_ground.glsl", std::ios::binary);
    REQUIRE(f.good());
    const std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(t.find("v > 240.5 && v < 254.5") != std::string::npos);
    CHECK(t.find("v > 0.5 && v < 62.5") != std::string::npos);
    CHECK(t.find("c = min(0.8 * s + 0.56 * smoothstep(0.55, 0.75, s), 1.0)") != std::string::npos);      // near_ground.h under
}
