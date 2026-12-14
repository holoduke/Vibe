#include "engine/rain_params.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

using vibe::rain_gpu_from;

TEST_CASE("rain on the GPU: nothing when dry or under water, snow slow without splashes", "[rain]") {
    REQUIRE_FALSE(rain_gpu_from(0.0f, 0.0f, glm::vec3(0.0f), false).on);
    REQUIRE_FALSE(rain_gpu_from(0.005f, 0.0f, glm::vec3(0.0f), false).on);
    { const auto s = rain_gpu_from(0.0f, 0.8f, glm::vec3(0.0f), false); REQUIRE(s.on); REQUIRE(s.snow); REQUIRE(s.n_splash == 0); REQUIRE(s.fall.y > -2.0f); }
    REQUIRE_FALSE(rain_gpu_from(1.0f, 0.0f, glm::vec3(0.0f), true).on);
}

TEST_CASE("rain on the GPU: density follows the rain, the wind leans it at most 20 degrees", "[rain]") {
    const auto lo = rain_gpu_from(0.3f, 0.0f, glm::vec3(0.0f), false);
    const auto hi = rain_gpu_from(1.0f, 0.0f, glm::vec3(0.0f), false);
    REQUIRE(lo.on); REQUIRE(hi.on);
    REQUIRE(hi.n_near == 5200);
    REQUIRE(lo.n_near < hi.n_near); REQUIRE(lo.n_far < hi.n_far); REQUIRE(lo.n_splash < hi.n_splash);
    REQUIRE(rain_gpu_from(3.0f, 0.0f, glm::vec3(0.0f), false).n_near == 5200);          // (capped at 1)
    const auto storm = rain_gpu_from(1.0f, 0.0f, glm::vec3(40.0f, 0.0f, 0.0f), false);
    const float side = glm::length(glm::vec2(storm.fall.x, storm.fall.z));
    REQUIRE(side <= 3.3001f);
    REQUIRE(storm.fall.y < -9.0f);
    // (a whole frame's quads stay well inside a 32-bit vertex count)
    REQUIRE(uint64_t(hi.n_near + hi.n_far + hi.n_splash) * 6u < (1u << 20));
}
