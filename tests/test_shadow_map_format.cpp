#include "engine/shadow_map_format.h"

#include <catch2/catch_test_macros.hpp>

// Each 16-bit shadow map's worst depth error against the smallest bias any reader of it subtracts.
// The biases are copies of the shaders' numbers (named beside each case), not read from the shaders:
// lowering one in a shader does not fail this test - update the copy here too. A reader's bias in a
// map's depth unit times the map's range is its bias in metres. The ranges are the header's constants.
using namespace vibe::shadowfmt;

TEST_CASE("shadow maps: 16 bits stay inside the sun map's readers' bias", "[shadow][format]") {
    const float range = kSunDepthBack + kSunDepthFront;
    REQUIRE(range == 1000.0f);
    // drawn with vkCmdSetDepthBias(0.5 steps): half a step of rounding + half a step of bias = one step
    const float err = d16_error_m(range, 0.5f);
    REQUIRE(err < 0.016f);                                  // 1.5 cm
    // grass.vert kReceiverBias, scatter.vert, terrain_rm_main_water.glsl kRecvBias: 0.00005 of the range
    const float least_bias = 0.00005f * range;              // 5 cm
    REQUIRE(err < 0.5f * least_bias);                       // (not a close call: under a third of it)
}

TEST_CASE("shadow maps: 16 bits stay inside the small casters' maps' readers' bias", "[shadow][format]") {
    const float range = 2.0f * kClutterDepth;               // both sun layers: 120 m
    const float err = d16_error_m(range, 0.0f);             // (no depth bias on these pipelines)
    REQUIRE(err < 0.001f);                                  // under a millimetre
    // deferred_lighting.frag plant_cascades: the near map 0.00025, the 64 m map 0.0004 at the least
    REQUIRE(err < 0.1f * 0.00025f * range);
    // the lamps' quarters (layers 3, 4): distance / 14 m, read with 0.005 (scene_ubo.glsl LAMP_PLANT_VIS)
    REQUIRE(d16_error_m(14.0f, 0.0f) < 0.1f * 0.005f * 14.0f);
}

TEST_CASE("shadow maps: 16 bits stay inside the torch map's bias over its whole reach", "[shadow][format]") {
    // layer 2: glm::perspective(46 deg, 1, 0.15, 60) (descriptors.cpp); read with a bias of
    // 0.006 / w^2 + 0.00002 in depth (scene_ubo.glsl FLASH_PLANT_VIS). One depth unit at distance w
    // is w^2 * (f - n) / (f * n) metres.
    const float n = 0.15f, f = 60.0f;
    for (float w = 0.5f; w <= 60.0f; w += 0.5f) {
        const float per_depth = w * w * (f - n) / (f * n);
        const float bias_m = (0.006f / (w * w) + 0.00002f) * per_depth;
        REQUIRE(d16_error_persp_m(n, f, w, 0.0f) < 0.5f * bias_m);
    }
}

TEST_CASE("shadow maps: the error grows with the range, so a longer map is caught", "[shadow][format]") {
    // (what the first test would say of a sun map ten times as deep)
    REQUIRE(d16_error_m(10000.0f, 0.5f) > 0.5f * 0.00005f * 1000.0f);
}
