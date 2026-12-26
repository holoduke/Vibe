// The hot-air balloons (engine/balloons.h): over the land, off the ground, with the wind, in calm hours only.
#include <catch2/catch_test_macros.hpp>
#include "engine/balloons.h"
#include "engine/terrain.h"
using namespace vibe;
using namespace vibe::balloons;
static float ground(float x, float z) { return world_ground_height(x, z, 20.9f, 4); }

TEST_CASE("A balloon drifts down the wind, high over the land and clear of the others", "[outdoor][balloons]") {
    Course c[kCount]; for (int i = 0; i < kCount; ++i) c[i] = Course(i, ground);
    for (int i = 0; i < kCount; ++i) for (float p = 0; p < kAir; p += 10) {
        const vec2 q = over(i, p), n = over(i, p + 1); INFO("balloon " << i << " after " << p << " s at " << q.x << " " << q.y);
        CHECK(c[i].at(p) > ground(q.x, q.y) + 50.0f); CHECK(c[i].at(p) < ground(q.x, q.y) + 330.0f);
        CHECK(std::abs(c[i].at(p + 1) - c[i].at(p)) < 3.0f);                                   // (no faster up or down than they go)
        CHECK(glm::dot(glm::normalize(n - q), sailing::kWind) > 0.95f); CHECK(glm::distance(n, q) < 4.5f);
        CHECK(ground(q.x, q.y) > 19.0f);                                                       // (still over land)
    }
    for (float t = 0; t < 3600; t += 10) for (int i = 0; i < kCount; ++i) for (int j = 0; j < i; ++j) if (phase(i, t) < kAir && phase(j, t) < kAir) CHECK(glm::distance(over(i, phase(i, t)), over(j, phase(j, t))) > 150.0f);
}
TEST_CASE("Balloons fly in calm clear weather after sunrise and before sunset only", "[outdoor][balloons]") {
    int morning = 0, evening = 0;
    for (float t = 0; t < 3600; t += 30) for (int i = 0; i < kCount; ++i) {
        morning += out(i, t, 8, 2.8f, 0, 0, 0, 0, 0.1f, 0); evening += out(i, t, 18, 2.8f, 0, 0, 0, 0, 0.1f, 0);
        CHECK_FALSE(out(i, t, 13, 2.8f, 0, 0, 0, 0, 0.1f, 0)); CHECK_FALSE(out(i, t, 8, 6.5f, 0, 0, 0, 0, 0.1f, 0)); CHECK_FALSE(out(i, t, 8, 2.8f, 0.5f, 0, 0, 0, 0.1f, 0)); CHECK_FALSE(out(i, t, 18, 2.8f, 0, 0, 0, 0, 0.1f, 1));
    }
    CHECK(morning > 120); CHECK(evening == morning);
    float on = 0; for (float t = 0; t < 3600; t += 0.05f) on += burn(0, t) * 0.05f; CHECK(on / 3600 > 0.10f); CHECK(on / 3600 < 0.2f);
    CHECK(std::abs(burn(1, 0) - burn(1, 3600)) < 1e-3f);
}
