// Land that stays green however high it stands: engine/green_land.h.
#include "engine/green_land.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe;

TEST_CASE("A place's own hill has the climate of its foot, and nothing else has", "[climate][places]") {
    green_land::set({ green_land::Spot{ -1000.0f, 500.0f, 800.0f, 60.0f }, {} });
    // its top: a little drier than the land at its foot, far from the snow; what is low stays as it is
    CHECK(green_land::height(190.0f, -1000.0, 500.0) < 80.0f); CHECK(green_land::height(190.0f, -1000.0, 500.0) > 60.0f); CHECK(green_land::height(40.0f, -1000.0, 500.0) == 40.0f);
    // beyond it the mountains have their own
    CHECK(green_land::height(190.0f, -150.0, 500.0) == 190.0f); CHECK(green_land::height(190.0f, 0.0, 0.0) == 190.0f);
    // no step on the way out, and what stands higher is never seen lower
    float was = green_land::height(190.0f, -1000.0, 500.0);
    for (int i = 1; i <= 1000; ++i) { const float h = green_land::height(190.0f, -1000.0 + i, 500.0); REQUIRE(h >= was - 1e-3f); REQUIRE(h - was < 1.5f); was = h; }
    for (float d = 0.0f; d < 900.0f; d += 50.0f) for (float h = 1.0f; h < 300.0f; h += 7.0f) REQUIRE(green_land::height(h + 7.0f, -1000.0 + d, 500.0) >= green_land::height(h, -1000.0 + d, 500.0));
    green_land::set({});
    CHECK(green_land::height(190.0f, -1000.0, 500.0) == 190.0f);
}
