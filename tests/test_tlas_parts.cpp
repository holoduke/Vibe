#include "engine/vk_engine/render/tlas_parts.h"

#include <catch2/catch_test_macros.hpp>

namespace {
struct Bounds { glm::vec3 bmin, bmax; };
using Parts = std::vector<const Bounds*>;
using namespace vibe::tlas;

TEST_CASE("TLAS: reserve space after mesh parts without unsigned underflow", "[tlas]") {
    CHECK(part_room(32768, 6280) == 26232);
    CHECK(part_room(11500, 4735) == 6509);
    CHECK(part_room(256, 0) == 0);
    CHECK(part_room(256, 256) == 0);
    CHECK(part_room(8, 15) == 0);
}

TEST_CASE("TLAS: an overflowing list keeps apparent size winners in source order", "[tlas]") {
    const Bounds far_small{{100,0,0}, {101,1,1}};
    const Bounds large{{20,0,0}, {30,10,10}};
    const Bounds small{{4,0,0}, {5,1,1}};
    const Bounds near_eye{{-1,-1,-1}, {1,1,1}};
    const Parts source{&far_small, &large, &small, &near_eye};
    PartSelection selection;
    auto picked = source;
    selection.limit(picked, source.size(), glm::vec3(0));
    CHECK(picked == source);
    selection.limit(picked, 2, glm::vec3(0));
    REQUIRE(picked.size() == 2);
    CHECK(picked[0] == &large);
    CHECK(picked[1] == &near_eye);

    // Reuse the scratch space with a different eye, then exhaust the budget.
    picked = source;
    selection.limit(picked, 1, glm::vec3(100,0,0));
    REQUIRE(picked.size() == 1);
    CHECK(picked[0] == &far_small);
    selection.limit(picked, 0, glm::vec3(0));
    CHECK(picked.empty());
}

TEST_CASE("TLAS: small distant meshes keep shadow rays at the mask boundary", "[tlas]") {
    const FarMask on{glm::vec3(0), true}, off{glm::vec3(0), false};
    uint32_t count = 0;
    CHECK(on(0xff, {150,0,0}, {151,0,0}, count) == 0xff);
    CHECK(on(0xff, {151,0,0}, {153,0,0}, count) == 0xff);
    CHECK(off(0xff, {151,0,0}, {152,0,0}, count) == 0xff);
    CHECK(count == 0);
    CHECK(on(0xff, {151,0,0}, {152,0,0}, count) == 0xe3);
    CHECK(count == 1);
}
} // namespace
