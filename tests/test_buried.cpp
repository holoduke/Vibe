// What lies wholly under the ground is not drawn (engine/buried.h).
#include "engine/buried.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>

using namespace vibe;

namespace {
float hill(float x) { return 0.5f * x; }                        // a slope of 1 in 2
float under(const glm::vec3& p) { return hill(p.x) - p.y; }
}  // namespace

TEST_CASE("a triangle counts by its corner that is least deep", "[buried]") {
    CHECK(buried::least_depth(under, { 0, -1, 0 }, { 0, -2, 1 }, { 0, -3, 2 }) == 1.0f);
    CHECK(buried::least_depth(under, { 0, -1, 0 }, { 0, 0.2f, 1 }, { 0, -3, 2 }) < 0.0f);
    // a triangle across a hollow: its corners are in the ground, its middle is in the air
    const auto hollow = [](const glm::vec3& p) { return (p.x * p.x + p.z * p.z > 1.0f ? 0.0f : -3.0f) - p.y; };
    CHECK(buried::least_depth(hollow, { -3, -1, -2 }, { 3, -1, -2 }, { 0, -1, 4 }) < 0.0f);
}

TEST_CASE("a body is under the ground only when all of it is", "[buried]") {
    std::vector<glm::vec3> box;
    for (int k = 0; k < 8; ++k) box.push_back({ (k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f, (k & 4) ? 1.0f : -1.0f });
    const auto at = [](float y) { return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, y, 0.0f)); };
    CHECK(buried::wholly(under, box, at(-2.0f)));               // its top is half a metre under the slope's low side
    CHECK_FALSE(buried::wholly(under, box, at(-1.55f)));        // 5 cm: the drawn ground may be that much lower
    CHECK_FALSE(buried::wholly(under, box, at(-1.0f)));         // out on the low side only
    CHECK_FALSE(buried::wholly(under, {}, at(-9.0f)));          // (nothing known about it: it stays)
}
