// The paragliders at the volcano, the kites on the beach (engine/gliders.h, kites.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/beach.h"
#include "engine/gliders.h"
#include "engine/kites.h"
#include "engine/terrain.h"
using namespace vibe;
static float ground(float x, float z) { return world_ground_height(x, z, 20.9f, 5); }

TEST_CASE("The paragliders circle clear of the slope and of each other, at a wing's own speed and lean", "[outdoor][gliders]") {
    using namespace gliders;
    Lift l[kCount]; for (int i = 0; i < kCount; ++i) l[i] = Lift(i, ground);
    for (float t = 0; t < 1800; t += 0.5f) {
        Pose p[kCount]; for (int i = 0; i < kCount; ++i) {
            p[i] = pose(i, l[i], t); INFO("glider " << i << " at " << p[i].at.x << " " << p[i].at.y << " " << p[i].at.z);
            CHECK(p[i].at.y - 2.0f > ground(p[i].at.x, p[i].at.z) + 30.0f); CHECK(p[i].at.y < ground(p[i].at.x, p[i].at.z) + 420.0f);
            const float v = glm::distance(where(i, l[i], t + 0.1f), where(i, l[i], t)) * 10; CHECK(v > 7.0f); CHECK(v < 11.5f);
            const float b = p[i].bank * float(kHome[i].way) / sailing::kDeg; CHECK(b > 8.0f); CHECK(b < 30.0f);
            CHECK(std::abs(l[i].at(t + 1) - l[i].at(t)) < 2.5f);
        }
        for (int i = 0; i < kCount; ++i) for (int j = 0; j < i; ++j) CHECK(glm::distance(p[i].at, p[j].at) > 40.0f);
    }
    for (int i = 0; i < kCount; ++i) CHECK(glm::distance(where(i, l[i], 0.0f), where(i, l[i], 3600.0f)) < 0.2f);
    CHECK(gliders::out(13, 2.8f, 0, 0, 0, 0, 0)); CHECK_FALSE(gliders::out(13, 11, 0, 0, 0, 0, 0)); CHECK_FALSE(gliders::out(22, 2.8f, 0, 0, 0, 0, 1)); CHECK_FALSE(gliders::out(13, 2.8f, 0.4f, 0, 0, 0, 0));
}
TEST_CASE("The kites hang down the wind over the water, their holders stand on the sand", "[outdoor][kites]") {
    using namespace kites;
    for (int i = 0; i < kCount; ++i) {
        const vec2 q = kFlyer[i].at; CHECK(q.x > beach::kRect[0] + 5); CHECK(q.x < 2075.0f); CHECK(q.y > beach::kRect[1] + 5); CHECK(q.y < beach::kRect[3] - 5);
        CHECK(ground(q.x, q.y) > 20.1f);
        const vec3 hand(q.x, 22, q.y);
        for (float wind : { 2.8f, 6.0f, 11.0f }) for (float t = 0; t < 600; t += 0.5f) {
            const Pose p = pose(i, hand, t, sailing::kWind, wind), n = pose(i, hand, t + 0.1f, sailing::kWind, wind);
            CHECK(p.knot.y - hand.y > 0.5f * kFlyer[i].line); CHECK(p.knot.x > hand.x + 0.3f * kFlyer[i].line); CHECK(glm::distance(p.knot, n.knot) < 1.0f);
            CHECK(std::abs(glm::dot(p.nose, p.back)) < 1e-3f); CHECK(glm::dot(p.back, p.dir) > 0.7f); CHECK(p.nose.y > 0.0f); CHECK(glm::dot(glm::cross(p.nose, p.back), p.port) < -0.99f);
            for (int j = 0; j < i; ++j) CHECK(glm::distance(p.knot, pose(j, vec3(kFlyer[j].at.x, 22, kFlyer[j].at.y), t, sailing::kWind, wind).knot) > 12.0f);
        }
        CHECK(kites::out(i, 13, 2.8f, 0, 0, 0, 0)); CHECK_FALSE(kites::out(i, 13, 28, 0, 0, 0, 0)); CHECK_FALSE(kites::out(i, 21, 2.8f, 0, 0, 0, 1)); CHECK_FALSE(kites::out(i, 13, 2.8f, 0.3f, 0, 0, 0));
    }
}
