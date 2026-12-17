#include "engine/rocket_vent.h"
#include <catch2/catch_test_macros.hpp>

using namespace vibe;

TEST_CASE("rocket vents stay open on the mount and shut at liftoff", "[rocket][smokevol]") {
    using namespace rocket_vent;
    REQUIRE(flow_rate(0, 0) == 1.0f);
    REQUIRE(flow_rate(1, 10) == 1.0f);
    REQUIRE(flow_rate(1, 5) > 1.0f);
    REQUIRE(flow_rate(1, 1) < 1.0f);
    REQUIRE(flow_rate(1, 0) == 0.0f);
    REQUIRE(flow_rate(2, 5) == 0.0f);
    REQUIRE(flow_rate(3, 5) == 0.0f);
    for (int i = 0; i < 2; ++i) for (int t = 0; t < 300; ++t) {
        const auto q = port(glm::vec3(0), i, t * 0.1f, 1);
        REQUIRE(q.smoke > 0.25f);
        REQUIRE(q.smoke < 0.7f);
        REQUIRE(q.soot == 0);
        REQUIRE(q.heat == 0);
        REQUIRE(q.patch.y == kRing);
        const auto radial = q.patch - glm::vec3(0, kRing, 0);
        REQUIRE(glm::length(radial) > 4.56f);
        REQUIRE(glm::dot(radial, q.throw_vel) > 0);
    }
}

TEST_CASE("rocket vapour uses only an idle grid and lets the last puff disperse", "[rocket][smokevol]") {
    smokevol::Inputs sv;
    const glm::vec3 base(1600, 56, 770), wind(-30, 0, 10);
    auto feed = [&](float rate, bool tail) { return rocket_vent::feed(sv, base, 36, wind, 4, rate, tail); };
    REQUIRE_FALSE(feed(1, false));
    sv.volume = true;
    sv.on = true;
    sv.src.emplace_back();
    REQUIRE_FALSE(feed(1, false));
    REQUIRE(sv.src.front().kind == smokevol::KTyre);
    sv.on = false;
    REQUIRE(feed(1, false));
    REQUIRE(sv.src.size() == 2);
    REQUIRE(sv.wheels == 2);
    REQUIRE(sv.boxes.size() <= smokevol::kMaxBoxes);
    REQUIRE(sv.focus_outer.x < sv.focus.x);
    REQUIRE(sv.focus_outer.z > sv.focus.z);
    const auto lo = glm::vec3(smokevol::origin_cell(sv.focus, sv.floor_y)) * 0.1f;
    for (const auto& q : sv.src) {
        const auto p = q.patch - lo;
        REQUIRE(glm::all(glm::greaterThan(p, glm::vec3(1))));
        REQUIRE(glm::all(glm::lessThan(p, glm::vec3(11.8f, 3.8f, 11.8f))));
    }
    sv.on = false;
    REQUIRE(feed(0, true));
    REQUIRE(sv.src.empty());
    REQUIRE(sv.boxes.empty());
    sv.on = false;
    REQUIRE_FALSE(feed(0, false));
}
