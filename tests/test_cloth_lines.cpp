// The edges of cloth run straight (src/engine/cloth_lines.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/cloth_lines.h"
#include "engine/hair_line.h"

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

TEST_CASE("cloth lines: a button lies flat on the cloth with its face in front", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    // the cloth: a flat front of a shirt at z = -0.15 that looks along -z, its triangles the cast's way round
    for (int y = 0; y <= 10; ++y) for (int x = 0; x <= 10; ++x)
        v.push_back({ glm::vec3(0.02f * float(x - 5), 1.2f + 0.02f * float(y), -0.15f), glm::vec3(0, 0, -1), glm::vec2(72.2f + 0.01f * float(x), 0.1f + 0.01f * float(y)) });
    for (uint32_t y = 0; y < 10; ++y) for (uint32_t x = 0; x < 10; ++x) { const uint32_t a = y * 11 + x; for (uint32_t i : { a, a + 1, a + 12, a, a + 12, a + 11 }) idx.push_back(i); }
    // a dish hanging askew 3 mm before it: eight sides, its face at the back
    const uint32_t from = uint32_t(v.size()), first = uint32_t(idx.size());
    for (uint32_t k = 0; k < 16; ++k) {
        const float w = (float(k & 7u) + 0.5f) * 0.78539816f, r = k < 8 ? 4.3f : 3.4f, x = std::cos(w) * r, y = std::sin(w) * r;
        v.push_back({ glm::vec3(-0.0013f * x, 1.3f - 0.0013f * y, (k < 8 ? -0.152f : -0.155f) + 0.0004f * y), glm::vec3(0, 0, 1), glm::vec2(73.0f + x / 8192.0f, 0.5f + y / 8192.0f) });
    }
    for (uint32_t k = 0; k < 8; ++k) { const uint32_t l = (k + 1) & 7u; for (uint32_t i : { k, l, l + 8, k, l + 8, k + 8 }) idx.push_back(from + i); }
    for (uint32_t k = 1; k < 7; ++k) for (uint32_t i : { 0u, k, k + 1 }) idx.push_back(from + i);
    std::vector<Vertex> skin(v.size());
    skin[0].position.x = 7.0f;
    for (size_t i = 0; i < from; ++i) skin[i].position = glm::vec3(3, 4, 5);
    REQUIRE(cloth_lines::buttons(v, skin, idx) == 1);
    const auto turn = [&](size_t f) { return glm::cross(v[idx[f + 1]].position - v[idx[f]].position, v[idx[f + 2]].position - v[idx[f]].position); };
    float face = 0.0f;
    for (size_t f = first; f < idx.size(); f += 3) {
        const glm::vec3 g = turn(f);
        if (std::abs(g.z) > 0.9f * glm::length(g)) { face += 0.5f * glm::length(g); CHECK(g.z * turn(0).z > 0.0f); for (size_t k = 0; k < 3; ++k) CHECK(std::abs(v[idx[f + k]].position.z + 0.1519f) < 2e-4f); }
    }
    CHECK(face > 50e-6f);                                         // (a face of over half a square centimetre)
    for (size_t k = 0; k < 16; ++k) CHECK(skin[from + k].position == glm::vec3(3, 4, 5));      // (moves with the cloth)
    const std::vector<Vertex> laid = v;
    cloth_lines::straighten(v, idx);
    for (size_t k = 0; k < 16; ++k) CHECK(v[from + k].position == laid[from + k].position);      // (and stays round)
}

TEST_CASE("cloth lines: a button strip that lies inside out is turned, the lining of a double cloth is not", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    // (sheets before the chest at z = at; `out`: it looks away from the body, -z)
    const auto sheet = [&](float x0, float wide, float at, bool out) {
        const uint32_t from = uint32_t(v.size());
        for (int y = 0; y <= 10; ++y) for (int x = 0; x <= 4; ++x)
            v.push_back({ glm::vec3(x0 + wide * 0.25f * float(x), 1.1f + 0.02f * float(y), at), glm::vec3(0, 0, out ? -1 : 1), glm::vec2(72.5f, 0.5f) });
        for (uint32_t y = 0; y < 10; ++y) for (uint32_t x = 0; x < 4; ++x) {
            const uint32_t a = from + y * 5 + x;
            for (uint32_t i : { a, a + 1, a + 6, a, a + 6, a + 5 }) idx.push_back(i);
            if (out) { std::swap(idx[idx.size() - 1], idx[idx.size() - 2]); std::swap(idx[idx.size() - 4], idx[idx.size() - 5]); }
        }
        return from;
    };
    sheet(-0.12f, 0.24f, -0.150f, true);                                                            // the shirt
    const uint32_t strip_ = sheet(-0.012f, 0.024f, -0.1525f, false);                                // the strip, inside out
    for (uint32_t i = strip_; i < strip_ + 55; ++i) v[i].uv = { 73.0f, 0.5f };
    const uint32_t foot = uint32_t(v.size());                                                       // (sewn to the shirt: a point of its edge lies on one of the shirt's)
    v.push_back({ v[1].position, glm::vec3(0, 0, 1), glm::vec2(73.0f, 0.5f) });
    for (uint32_t i : { strip_, strip_ + 5, foot }) idx.push_back(i);
    const uint32_t lining = sheet(0.05f, 0.06f, -0.1520f, false), pocket = sheet(0.05f, 0.06f, -0.1540f, true);      // a pocket of two layers
    CHECK(cloth_lines::turn_patches(v, idx) == 81);
    CHECK(v[strip_].normal.z == -cloth_lines::kSewn);
    CHECK(v[lining].normal.z == 1.0f);
    CHECK(v[pocket].normal.z == -1.0f);
    CHECK(cloth_lines::turn_patches(v, idx) == 0);      // (once is enough)
}

TEST_CASE("hair line: marked where the hair ends over the face, not at the crown", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    // a cap of hair over a round head: from 30 degrees above the eyes up and over
    const auto at = [](float a, float e) { return glm::vec3(0.0f, 1.775f, -0.030f) + 0.105f * glm::vec3(std::sin(a) * std::cos(e), std::sin(e), -std::cos(a) * std::cos(e)); };
    for (int j = 0; j <= 20; ++j) for (int i = 0; i <= 40; ++i) v.push_back({ at(0.08f * float(i - 20), 0.52f + 0.05f * float(j)), glm::vec3(0, 1, 0), glm::vec2(80.5f, 0.5f) });
    for (uint32_t j = 0; j < 20; ++j) for (uint32_t i = 0; i < 40; ++i) { const uint32_t a = j * 41 + i; for (uint32_t k : { a, a + 1, a + 42, a, a + 42, a + 41 }) idx.push_back(k); }
    REQUIRE(hair_line::mark(v, idx, 1.0f) > 20);
    CHECK(glm::length(v[20].normal) > 4.0f);                      // (the edge, before the face)
    CHECK(glm::length(v[10 * 41 + 20].normal) == 1.0f);           // (five centimetres in)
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
