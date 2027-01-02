// The way of a line of sight under a round trunk's surface (shaders/bark_relief.glsl) against the circle itself.
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
namespace {
using std::max;
using std::min;
#include "../shaders/bark_relief.glsl"

// How deep under a circle of radius r a point is, `s` along a sight that comes in with the cosine nv (all of it across the limb).
float under_circle(float r, float nv, float s) {
    const float t = std::sqrt(1.0f - nv * nv);
    return r - std::hypot(r - s * nv, s * t);
}
}   // namespace

TEST_CASE("bark: the sight's way under a round trunk follows the circle", "[bark][veglod]") {
    for (float r : { 0.06f, 0.15f, 0.30f, 0.60f }) {
        const float cut = bark_depth(6.2831853f * r);
        CHECK(cut > 0.0f);
        CHECK(cut <= 0.031f);
        for (float nv = 0.02f; nv < 1.0f; nv += 0.02f) {
            const float bend = 1.0f / r, way = bark_way(cut, nv, bend), s = std::abs(way);
            // all along the way: within a sixth of the cut of the true depth
            for (int i = 0; i <= 10; ++i) {
                const float at = s * float(i) / 10.0f;
                CHECK(std::abs(bark_under(at, nv, bend) - under_circle(r, nv, at)) < cut / 6.0f);
            }
            if (way > 0.0f) CHECK(std::abs(bark_under(s, nv, bend) - cut) < 0.02f * cut);      // the bottom of the deepest furrow
            else            CHECK(std::abs(bark_under(s, nv, bend)) < 0.02f * cut);              // out again
        }
        CHECK(bark_way(cut, 0.02f, 1.0f / r) < 0.0f);      // at the outline the sight goes through ...
        CHECK(bark_way(cut, 0.70f, 1.0f / r) > 0.0f);                 // ... and on the face it never does
    }
    CHECK(bark_way(0.02f, 0.5f, 0.0f) > 0.0399f);                      // a flat face: depth over cosine
    CHECK(bark_way(0.02f, 0.5f, 0.0f) < 0.0401f);
}
