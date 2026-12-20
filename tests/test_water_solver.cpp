// The shallow-water solver's CPU side (engine/water_solver_cpu.h): the window, the fixed-step
// clock, the read-back's decoding and sampling, the foam rule's obstacle term, the spray rates.
#include "engine/water_solver_cpu.h"
#include <glm/glm.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace vibe;
using Catch::Matchers::WithinAbs;

namespace sea_test {
using glm::abs;
using glm::clamp;
using glm::cos;
using glm::exp;
using glm::fract;
using glm::max;
using glm::mix;
using glm::round;
using glm::sin;
using glm::smoothstep;
using glm::vec2;
using glm::vec3;
using glm::vec4;
#include "../shaders/sea_breakers.glsl"
#include "../shaders/sea_optics.glsl"
using glm::floor;
using glm::normalize;
using uint = unsigned int;
#include "../shaders/sea_patches.glsl"
}

TEST_CASE("Distant sea patches share samples across all three edges", "[water]") {
    using namespace sea_test;
    const auto sample = [](vec2 lattice) {
        SeaPatch tri = sea_patch(sea_patch_centre(lattice));
        CHECK_THAT(dot(tri.weights, tri.weights), WithinAbs(1.f, 1e-5f));
        CHECK(glm::all(glm::greaterThanEqual(tri.weights, vec3(0.f))));
        vec4 value(0.f);
        for (int j = 0; j < 3; ++j)
            value += tri.weights[j] * sea_patch_key(sea_patch_vertex(tri, j), 1729u);
        return value;
    };
    for (vec2 cell : {vec2(-7.f, 2.f), vec2(0.f), vec2(4.f, -5.f)}) {
        for (float t : {0.f, 0.21f, 0.5f, 0.83f, 1.f}) {
            for (vec2 edge : {vec2(t, 0.f), vec2(0.f, t), vec2(t, 1.f - t)}) {
                vec2 p = cell + edge;
                CHECK(length(sample(p - 1e-5f) - sample(p + 1e-5f)) < 0.001f);
            }
        }
    }
}

TEST_CASE("Distant sea phases change at each former tile interval", "[water]") {
    using namespace sea_test;
    CHECK(sea_patch_fade(60.f) == 0.f);
    CHECK_THAT(sea_patch_fade(140.f), WithinAbs(0.5f, 1e-6f));
    CHECK(sea_patch_fade(220.f) == 1.f);
    // Even a single periodic wave should lose its repeat at one tile
    // along either world axis. Use each band's offsets and blend weights.
    for (auto seed : {1729u, 1729u + 65537u, 277803737u}) {
        const auto wave = [seed](vec2 p) {
            SeaPatch tri = sea_patch(p);
            vec2 slope(0.f);
            for (int j = 0; j < 3; ++j) {
                vec4 key = sea_patch_key(sea_patch_vertex(tri, j), seed);
                slope += tri.weights[j] * cos(6.2831853f * (p + vec2(key)));
            }
            return slope;
        };
        for (vec2 step : {vec2(1.f, 0.f), vec2(0.f, 1.f)}) {
            float cross = 0.f, energy = 0.f;
            for (int y = -48; y < 48; ++y) {
                for (int x = -48; x < 48; ++x) {
                    vec2 p = vec2(x, y) * 0.37f;
                    vec2 a = wave(p), b = wave(p + step);
                    cross += dot(a, b);
                    energy += 0.5f * (dot(a, a) + dot(b, b));
                }
            }
            REQUIRE(energy > 0.f);
            CHECK(glm::abs(cross / energy) < 0.15f);
        }
    }
}

TEST_CASE("A wind wave travels downwind and crowds particles toward its crest", "[water]") {
    using namespace sea_test;
    // One inverse transform component, with unit wave number along +x.
    const auto sample = [](float x, float time) {
        vec2 h = sea_phase(time);
        vec2 axis(glm::cos(x), -glm::sin(x));
        return vec2(dot(h, axis), dot(sea_horizontal(h), axis));
    };
    for (float t : {0.f, 0.41f, 1.57f, 4.f}) {
        CHECK_THAT(sample(t, t).x, WithinAbs(1.f, 1e-5));
        CHECK(sample(t - .15f, t).y > 0.f);
        CHECK(sample(t + .15f, t).y < 0.f);
        CHECK(sample(t + 3.f, t).y < 0.f);
        CHECK(sample(t + 3.3f, t).y > 0.f);
    }
    for (float omega : {1.23f, 6.4f, 17.f, 40.f}) {
        CHECK(sea_angle(omega, 3600.f) == sea_angle(omega, 0.f));
        const auto before = sea_phase(sea_angle(omega, 3600.f - 0.015625f));
        const auto after = sea_phase(sea_angle(omega, 0.015625f));
        CHECK_THAT(before.x, WithinAbs(after.x, .01f));
        CHECK_THAT(before.y, WithinAbs(-after.y, .01f));
    }
}

TEST_CASE("Crest foam drifts downwind and dissipates independently of frame rate", "[water]") {
    using namespace sea_test;
    const vec4 neighbours(1.f, 0.f, 0.f, .5f);
    CHECK_THAT(sea_drift(0.f, neighbours, {.2f, -.3f}), WithinAbs(.35f, 1e-6));
    CHECK(sea_drift(0.f, neighbours, {-.2f, .3f}) == 0.f);
    CHECK_THAT(sea_drift(.2f, vec4(.2f), {3.f, -4.f}), WithinAbs(.2f, 1e-6));
    CHECK_THAT(sea_drift(0.f, neighbours, {4.f, -4.f}), WithinAbs(.75f, 1e-6));
    CHECK(sea_breaker(0.f, 1.f, 2.f, .05f) == 0.f);
    CHECK(sea_breaker(0.f, -.5f, 18.f, .05f) == 0.f);
    CHECK_THAT(sea_breaker(.5f, 1.f, 18.f, 0.f), WithinAbs(.5f, 1e-6));
    for (int fps : {30, 60, 120}) {
        float foam = 0.f;
        const float dt = 1.f / fps;
        for (int i = 0; i < fps; ++i) foam = sea_breaker(foam, .8f, 14.f, dt);
        CHECK_THAT(foam, WithinAbs(sea_breaker(0.f, .8f, 14.f, 1.f), 1e-5));
        CHECK(foam > .7f);
        float peak = foam;
        for (int i = 0; i < fps; ++i) foam = sea_breaker(foam, 0.f, 14.f, dt);
        CHECK_THAT(foam, WithinAbs(sea_breaker(peak, 0.f, 14.f, 1.f), 1e-5));
        CHECK(foam > .2f);
        CHECK(foam < peak);
        CHECK(sea_breaker(foam, 0.f, 14.f, 5.f) < .01f);
    }
}

TEST_CASE("Sea light changes with the seabed and follows the local waterline", "[water]") {
    using namespace sea_test;
    const vec3 pigment(0.25f, 0.325f, 0.175f);
    auto deep = sea_albedo(pigment, sea_shelf(12.f));
    auto shoal = sea_albedo(pigment, sea_shelf(1.f));
    CHECK(deep.b > deep.g);
    CHECK(shoal.g > deep.g);
    CHECK(sea_shelf(-1.f) == 1.f);
    CHECK(sea_shelf(400.f) == 0.f);
    float previous = 1.f;
    for (int i = 0; i <= 80; ++i) {
        float shelf = sea_shelf(i * 0.1f);
        REQUIRE(shelf <= previous);
        previous = shelf;
        auto extinction = sea_extinction(shelf);
        CHECK(extinction.r > glm::max(extinction.g, extinction.b));
        CHECK(glm::all(glm::greaterThan(extinction, vec3(0.f))));
        auto colour = sea_albedo(vec3(1.f), shelf);
        CHECK(glm::all(glm::lessThanEqual(colour, vec3(1.f))));
    }
    // At the beach a crest can be well below the inland datum of 20.9 m.
    CHECK(sea_wave_lift(19.9f, 19.9f, 0.f) == 0.f);
    CHECK(sea_wave_lift(20.1f, 19.9f, 0.3f) > 0.f);
    CHECK(sea_wave_lift(19.7f, 19.9f, 0.3f) < 0.f);
    CHECK_THAT(sea_wave_lift(20.1f, 19.9f, 0.3f),
               WithinAbs(sea_wave_lift(21.1f, 20.9f, 0.3f), 1e-5));
    CHECK(sea_wave_lift(30.f, 19.9f, 0.f) == 1.f);
    CHECK(sea_wave_lift(10.f, 19.9f, 0.f) == -1.f);
}

TEST_CASE("the solver's window is whole cells with the eye in the middle", "[water][solver]") {
    const glm::ivec2 c = sw::corner_cells(glm::vec2(100.03f, -50.19f));
    // the eye's cell is the window's middle one
    REQUIRE(c.x + sw::kN / 2 == int(std::floor(100.03f / sw::kCell)));
    REQUIRE(c.y + sw::kN / 2 == int(std::floor(-50.19f / sw::kCell)));
    // a move inside one cell does not move it
    REQUIRE(sw::corner_cells(glm::vec2(100.05f, -50.19f)) == c);
}

TEST_CASE("the fixed-step clock takes 0.01 s steps, at most four a frame", "[water][solver]") {
    double acc = 0.0;
    REQUIRE(sw::take_steps(acc, 1.0 / 60.0) == 1);
    REQUIRE(sw::take_steps(acc, 1.0 / 60.0) == 2);        // (0.0067 + 0.0167 left over)
    int total = 0;
    for (int i = 0; i < 600; ++i) total += sw::take_steps(acc, 1.0 / 60.0);
    REQUIRE(std::abs(total - 1000) <= 1);                  // 10 s of frames, 1000 steps
    acc = 0.0;
    REQUIRE(sw::take_steps(acc, 0.2) == sw::kMaxSteps);    // a hitch: capped, the rest dropped
    REQUIRE(acc == 0.0);
}

TEST_CASE("the read-back decodes and samples like the shader packs", "[water][solver]") {
    sw::Readback rb;
    rb.n = 8; rb.cell = 0.5f; rb.corner = glm::ivec2(10, 20);
    rb.data.assign(size_t(rb.n) * rb.n * 2, 0u);
    for (int j = 0; j < 8; ++j)
        for (int i = 0; i < 8; ++i)
            if (i != 6) sw::pack_cell(rb.data, rb.n, i, j, 30.0f + 0.1f * float(i), glm::vec2(1.0f, -0.5f));
    rb.valid = true;
    float h = 0.0f, fade = 0.0f;
    glm::vec2 v(0.0f);
    // the centre of cell (2, 3) and halfway to (3, 3)
    REQUIRE(rb.sample((10 + 2 + 0.5f) * 0.5f, (20 + 3 + 0.5f) * 0.5f, h, v, &fade));
    REQUIRE_THAT(h, WithinAbs(30.2, 1e-4));
    REQUIRE_THAT(v.x, WithinAbs(1.0, 1e-3));
    REQUIRE_THAT(v.y, WithinAbs(-0.5, 1e-3));
    REQUIRE(rb.sample((10 + 3.0f) * 0.5f, (20 + 3 + 0.5f) * 0.5f, h, v));
    REQUIRE_THAT(h, WithinAbs(30.25, 1e-4));
    // next to a cell without water (column 6): no answer
    REQUIRE_FALSE(rb.sample((10 + 6.0f) * 0.5f, (20 + 3 + 0.5f) * 0.5f, h, v));
    // outside the window: none
    REQUIRE_FALSE(rb.sample(0.0f, 0.0f, h, v));
}

TEST_CASE("the edge blend covers the outer tenth of the window", "[water][solver]") {
    REQUIRE(sw::edge_weight(glm::vec2(0.5f)) == 0.0f);
    REQUIRE(sw::edge_weight(glm::vec2(0.39f, 0.5f)) == 0.0f);
    REQUIRE(sw::edge_weight(glm::vec2(0.95f, 0.5f)) > 0.4f);
    REQUIRE(sw::edge_weight(glm::vec2(1.0f, 0.5f)) == 1.0f);
}

TEST_CASE("obstacle foam: only fast shallow water running into higher bed", "[water][solver]") {
    REQUIRE(sw::foam_obstacle(0.5f, 0.3f, 0.4f, 0.4f) == 0.0f);    // too slow (< 0.65 m/s)
    REQUIRE(sw::foam_obstacle(1.5f, 1.2f, 0.4f, 0.4f) == 0.0f);    // too deep (> 0.8 m)
    REQUIRE(sw::foam_obstacle(1.5f, 0.3f, 0.4f, 0.0f) == 0.0f);    // nothing higher downstream
    const float f = sw::foam_obstacle(1.5f, 0.3f, 0.4f, 0.4f);
    REQUIRE(f > 0.0f);
    REQUIRE(f <= 0.008f);                                           // (the shader's cap a step)
}

TEST_CASE("spray rates", "[water][spray]") {
    REQUIRE(sw::spray_rate_fall(0.1f, 2.0f) == 0.0f);
    REQUIRE(sw::spray_rate_fall(2.0f, 2.0f) > sw::spray_rate_fall(0.5f, 2.0f));
    REQUIRE(sw::spray_rate_rock(0.8f, 1.0f) == 0.0f);
    REQUIRE(sw::spray_rate_rock(2.5f, 1.0f) > 0.0f);
    REQUIRE(sw::spray_rate_sea(8.0f) == 0.0f);
    REQUIRE(sw::spray_rate_sea(25.0f) > sw::spray_rate_sea(15.0f));
}
