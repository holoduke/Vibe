// The edges of cloth run straight (src/engine/cloth_lines.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/cloth_lines.h"

#include <algorithm>
#include <cmath>

using namespace vibe;

// A button strip: a wall of 3 mm between two flat pieces, its points 2 mm left and right of the line by turns.
static void strip(int region, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const float x[4] = { -0.05f, 0.0f, 0.0f, 0.05f }, z[4] = { 0.0f, 0.0f, 0.003f, 0.003f };
    for (int y = 0; y <= 20; ++y) for (int k = 0; k < 4; ++k) {
        const float off = k == 1 || k == 2 ? ((y & 1) ? 0.002f : -0.002f) : 0.0f;
        v.push_back({ glm::vec3(x[k] + off, 0.015f * float(y), z[k]), glm::vec3(0, 0, 1), glm::vec2(4.0f * float(region) + 0.5f, 0.5f) });
    }
    for (uint32_t y = 0; y < 20; ++y) for (uint32_t k = 0; k < 3; ++k) {
        const uint32_t a = y * 4 + k;
        for (uint32_t i : { a, a + 1, a + 5, a, a + 5, a + 4 }) idx.push_back(i);
    }
}

TEST_CASE("cloth lines: a crooked button strip is straight, and its corners and the skin stay", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    strip(18, v, idx);
    const std::vector<Vertex> was = v;
    REQUIRE(cloth_lines::straighten(v, idx) > 30);
    float worst = 0.0f, far_off = 0.0f;
    for (size_t y = 3; y <= 17; ++y) for (size_t k = 1; k < 3; ++k) worst = std::max(worst, std::abs(v[y * 4 + k].position.x));
    for (size_t i = 0; i < v.size(); ++i) far_off = std::max(far_off, glm::length(v[i].position - was[i].position));
    CHECK(worst < 0.0004f);
    CHECK(far_off < 0.0041f);
    for (size_t i : { size_t(0), size_t(3), size_t(80), size_t(83) }) CHECK(v[i].position == was[i].position);      // (the piece's own corners)
    std::vector<Vertex> skin; idx.clear();
    strip(17, skin, idx);
    CHECK(cloth_lines::straighten(skin, idx) == 0);
}
