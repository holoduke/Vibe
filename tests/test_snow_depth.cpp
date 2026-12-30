// The winter's snow: how deep it lies (shaders/snow_depth.glsl, engine/snow_depth.h) and what legs press out of it (engine/snow_feet.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/snow_depth.h"
#include "engine/snow_feet.h"

using namespace vibe;

TEST_CASE("the snow lies in drifts, ankle to knee deep, without steps", "[snow_depth]") {
    float lo = 1e9f, hi = 0.0f, step = 0.0f, sum = 0.0f;
    int n = 0;
    for (int j = 0; j < 60; ++j) {
        float prev = snow_depth::snow_layer_h({ -700.0f, 40.0f * float(j) });
        for (int i = 1; i < 800; ++i, ++n) {
            const float d = snow_depth::snow_layer_h({ -700.0f + 0.1f * float(i), 40.0f * float(j) });
            lo = std::min(lo, d); hi = std::max(hi, d); sum += d;
            step = std::max(step, std::abs(d - prev)); prev = d;
        }
    }
    CHECK(lo >= snow_depth::kSnowThin);
    CHECK(hi <= snow_depth::kSnowDeepest);
    CHECK(lo < 0.16f); CHECK(hi > 0.45f);
    CHECK(sum / float(n) > 0.2f); CHECK(sum / float(n) < 0.4f);
    CHECK(step < 0.04f);
}

TEST_CASE("no snow on a ploughed road, at the water's edge or in summer", "[snow_depth]") {
    CHECK(snow_depth::lying(0.0f, 10.0f, 10.0f, 5.0f, 1e9f) == 0.0f);
    CHECK(snow_depth::lying(1.0f, 10.0f, 10.0f, 5.0f, 3.0f) == 0.0f);
    CHECK(snow_depth::lying(1.0f, 10.0f, 10.0f, 0.02f, 1e9f) == 0.0f);
    CHECK(snow_depth::lying(1.0f, 10.0f, 10.0f, 5.0f, 1e9f) == snow_depth::snow_layer_h({ 10.0f, 10.0f }));
    CHECK(snow_depth::pace(0.05f) == 1.0f);
    CHECK(snow_depth::pace(0.6f) < 0.55f);
}

namespace {
snow_feet::Legs stand(float x, float lift) {
    snow_feet::Legs l{ 7, {} };
    for (int s = 0; s < 2; ++s) {
        const float z = s ? 0.1f : -0.1f, up = s ? 0.0f : lift;
        l.j[s][0] = { x + 0.03f, 0.50f + up, z }; l.j[s][1] = { x, 0.09f + up, z }; l.j[s][2] = { x + 0.13f, 0.03f + up, z };
    }
    return l;
}
}  // namespace

TEST_CASE("a boot goes down to the ground, a lifted leg leaves a furrow, a leg clear of it nothing", "[snow_depth]") {
    const auto snow = [](float, float) { return snow_feet::Snow{ 0.30f, 0.30f }; };
    std::vector<glm::vec4> out;
    const auto most = [&](float z) {      // (the deepest mark of one leg)
        float d = 0.0f;
        for (size_t i = 0; i + 1 < out.size(); i += 2) if (std::abs(out[i].y - z) < 0.05f) d = std::max(d, out[i + 1].y);
        return d;
    };
    REQUIRE(snow_feet::press(stand(0.0f, 0.0f), {}, false, snow, out));
    CHECK(most(0.1f) > 0.28f); CHECK(most(0.1f) <= 0.30f);
    // one leg 15 cm up and forwards: shallower than the one that stands
    out.clear();
    REQUIRE(snow_feet::press(stand(0.05f, 0.15f), stand(0.0f, 0.15f), true, snow, out));
    CHECK(most(-0.1f) > 0.08f); CHECK(most(-0.1f) < 0.20f);
    out.clear();
    snow_feet::press(stand(0.05f, 0.40f), stand(0.0f, 0.40f), true, snow, out);
    CHECK(most(-0.1f) == 0.0f);
    // (every mark is wider at its top the deeper it is)
    for (size_t i = 1; i < out.size(); i += 2) CHECK(out[i].x > 0.07f + 0.29f * out[i].y);
}

TEST_CASE("somebody who stands still presses nothing new", "[snow_depth]") {
    const auto snow = [](float, float) { return snow_feet::Snow{ 0.30f, 0.30f }; };
    std::vector<glm::vec4> out;
    CHECK_FALSE(snow_feet::press(stand(0.001f, 0.0f), stand(0.0f, 0.0f), true, snow, out));
    CHECK(out.empty());
    // ... and a jump to another place draws no line across the land
    snow_feet::press(stand(50.0f, 0.0f), stand(0.0f, 0.0f), true, snow, out);
    for (size_t i = 0; i < out.size(); i += 2) CHECK(glm::length(glm::vec2(out[i].z, out[i].w)) < 0.5f);
}

TEST_CASE("a print is made where the foot has come to stand, once", "[snow_depth]") {
    const auto was = stand(0.0f, 0.0f);
    CHECK(snow_feet::planted(stand(0.001f, 0.0f), was, 1, 1.0f / 60.0f, 0.0f, { 5.0f, 5.0f }));
    CHECK_FALSE(snow_feet::planted(stand(0.001f, 0.0f), was, 1, 1.0f / 60.0f, 0.0f, { 0.0f, 0.1f }));      // (it has its print)
    CHECK_FALSE(snow_feet::planted(stand(0.05f, 0.0f), was, 1, 1.0f / 60.0f, 0.0f, { 5.0f, 5.0f }));       // (on its way)
    CHECK_FALSE(snow_feet::planted(stand(0.001f, 0.2f), stand(0.0f, 0.2f), 0, 1.0f / 60.0f, 0.0f, { 5.0f, 5.0f }));      // (in the air)
}
