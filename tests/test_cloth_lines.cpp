// The edges of cloth run straight (src/engine/cloth_lines.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/cloth_lines.h"
#include "engine/hair_line.h"
#include "engine/kit_fit.h"

#include <algorithm>
#include <cmath>
#include <tuple>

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

TEST_CASE("cloth lines: a band that lies on a sleeve is drawn on it, the sleeve and a shirt beside it are not", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    // two flat pieces that look along +z: a large one, and 4 x 20 cm of another picture 3 mm up from it, one edge of it sunk 2 mm
    const auto sheet = [&](float x0, float y0, float dx, float dy, uint32_t nx, uint32_t ny, float z, float u) {
        const uint32_t at = uint32_t(v.size());
        for (uint32_t y = 0; y <= ny; ++y) for (uint32_t x = 0; x <= nx; ++x) v.push_back({ glm::vec3(x0 + dx * float(x), y0 + dy * float(y), y == ny && z > 0.0f ? -0.002f : z), glm::vec3(0, 0, 1), glm::vec2(u + 0.001f * float(x), 0.1f + 0.001f * float(y)) });
        for (uint32_t y = 0; y < ny; ++y) for (uint32_t x = 0; x < nx; ++x) { const uint32_t a = at + y * (nx + 1) + x; for (uint32_t i : { a, a + 1, a + nx + 2, a, a + nx + 2, a + nx + 1 }) idx.push_back(i); }
        return at;
    };
    sheet(0.0f, 0.0f, 0.02f, 0.02f, 15, 15, 0.0f, 72.1f);
    const uint32_t band = sheet(0.031f, 0.033f, 0.02f, 0.01f, 10, 4, 0.003f, 72.5f), beside = sheet(0.40f, 0.0f, 0.02f, 0.02f, 5, 5, 0.0f, 72.8f);
    std::vector<Vertex> skin(v.size(), Vertex{ glm::vec3(7, 0, 0), glm::vec3(0, 1, 0), glm::vec2(0) });      // (all on bone 7, the band on 8 and 9)
    for (uint32_t i = band; i < beside; ++i) skin[i] = Vertex{ glm::vec3(8, 9, 0), glm::vec3(0, 0.5f, 0.5f), glm::vec2(0) };
    const std::vector<Vertex> was = v;
    REQUIRE(cloth_lines::lay_over(v, skin, idx) == int(beside - band));
    for (uint32_t i = 0; i < v.size(); ++i) REQUIRE(std::abs(glm::length(v[i].normal) - (i >= band && i < beside ? cloth_lines::kSewn : 1.0f)) < 1e-4f);
    for (uint32_t i = 0; i < v.size(); ++i) {
        if (i < band || i >= beside) { REQUIRE(v[i].position == was[i].position); continue; }
        const uint32_t x = (i - band) % 11, y = (i - band) / 11;      // (its edge lies on the cloth, the rest as high as it was; all of it goes with the cloth's bone)
        REQUIRE(std::abs(v[i].position.z - (x == 0 || x == 10 || y == 0 || y == 4 ? 0.0005f : 0.003f)) < 1e-5f);
        REQUIRE(skin[i].position.x == 7.0f); REQUIRE(std::abs(skin[i].normal.y - 1.0f) < 1e-5f);
    }
}

TEST_CASE("cloth lines: a pleat folded double is ironed out, a hem turned under stays", "[clothlines]") {
    // cloth that looks along -z (the cast's way round): 24 rows a centimetre apart; the rows 11 - 13 folded double over themselves but at both sides, or the last ones turned under
    const auto cloth = [](bool pleat, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
        for (int y = 0; y <= 24; ++y) for (int x = 0; x <= 20; ++x) {
            glm::vec3 p(0.01f * float(x) - 0.3f, 1.1f + 0.01f * float(y), -0.15f);
            if (pleat && x > 4 && x < 16 && y >= 11 && y <= 13) { const float up[3] = { 1.2255f, 1.2145f, 1.2195f }, out[3] = { -0.154f, -0.152f, -0.150f }; p.y = up[y - 11]; p.z = out[y - 11]; }
            if (!pleat && y > 21) { p.y = 1.31f - 0.01f * float(y - 21); p.z = -0.147f; }
            v.push_back({ p, glm::vec3(0, 0, -1), glm::vec2(72.2f + 0.01f * float(x), 0.1f + 0.01f * float(y)) });
        }
        for (uint32_t y = 0; y < 24; ++y) for (uint32_t x = 0; x < 20; ++x) { const uint32_t a = y * 21 + x; for (uint32_t i : { a, a + 22, a + 1, a, a + 21, a + 22 }) idx.push_back(i); }
    };
    const auto under = [](const std::vector<Vertex>& v, const std::vector<uint32_t>& idx) {
        int n = 0;
        for (size_t f = 0; f < idx.size(); f += 3) n += glm::cross(v[idx[f + 1]].position - v[idx[f]].position, v[idx[f + 2]].position - v[idx[f]].position).z > 0.0f;
        return n;
    };
    std::vector<Vertex> v, hem; std::vector<uint32_t> idx, hem_idx;
    cloth(true, v, idx); cloth(false, hem, hem_idx);
    REQUIRE(under(v, idx) > 15); REQUIRE(under(hem, hem_idx) > 15);
    const std::vector<Vertex> was = hem;
    REQUIRE(cloth_lines::iron(v, idx) > 30);
    REQUIRE(under(v, idx) == 0);
    for (uint32_t i : { 0u, 20u, 24u * 21u, 24u * 21u + 20u }) REQUIRE(std::abs(v[i].position.z + 0.15f) < 1e-6f);
    cloth_lines::iron(hem, hem_idx);
    for (size_t i = 0; i < hem.size(); ++i) REQUIRE(hem[i].position == was[i].position);
}

TEST_CASE("cloth lines: a tank top's edging shows the top's own cloth, its back stays", "[clothlines]") {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    const auto quad = [&](float x, float u0, float v0, float u1, float v1) {
        const uint32_t at = uint32_t(v.size());
        for (int k = 0; k < 4; ++k) v.push_back({ glm::vec3(x + 0.02f * float(k & 1), 1.2f + 0.02f * float(k >> 1), -0.15f), glm::vec3(0, 0, -1), glm::vec2(72.0f + ((k & 1) ? u1 : u0) / 8192.0f, ((k >> 1) ? v1 : v0) / 8192.0f) });
        for (uint32_t i : { 0u, 1u, 3u, 0u, 3u, 2u }) idx.push_back(at + i);
    };
    quad(0.0f, 8049.0f, 1177.0f, 8085.0f, 1230.0f);      // a strip
    quad(0.1f, 7990.0f, 1500.0f, 8040.0f, 1560.0f);      // the back, that reaches over there
    for (uint32_t i : { 1u, 4u, 3u }) idx.push_back(i);  // (a triangle from the one to the other, as thinning leaves them)
    const std::vector<Vertex> was = v;
    REQUIRE(cloth_lines::edging(v, idx) == 4);
    for (size_t i = 0; i < 4; ++i) {
        const float x = (v[i].uv.x - 72.0f) * 8192.0f - 7168.0f, y = v[i].uv.y * 8192.0f - 1024.0f;
        REQUIRE(x > 140.0f); REQUIRE(x < 420.0f); REQUIRE(y > 440.0f); REQUIRE(y < 925.0f);      // (the front of the top in its picture)
    }
    for (size_t i = 4; i < 8; ++i) REQUIRE(v[i].uv == was[i].uv);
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

TEST_CASE("a point that looks against its triangles is turned back", "[clothlines]") {
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        Vertex p{};
        p.position = { 0.02f * float(x), 1.2f + 0.02f * float(y), 0.1f };
        p.normal   = { 0.0f, 0.0f, 1.0f };
        p.uv       = { 72.0f + 0.01f * float(x), 0.01f * float(y) };      // (72: a top)
        v.push_back(p);
    }
    for (uint32_t y = 0; y < 3; ++y) for (uint32_t x = 0; x < 3; ++x) {
        const uint32_t a = y * 4 + x;
        for (uint32_t i : { a, a + 1, a + 5, a, a + 5, a + 4 }) idx.push_back(i);
    }
    v[5].normal = { 0.0f, 0.3f, -1.8f };
    const float long_as = glm::length(v[5].normal);
    REQUIRE(cloth_lines::stray_normals(v, idx) == 1);
    REQUIRE(std::abs(v[5].normal.z - long_as) < 1e-4f);
    REQUIRE(v[6].normal.z == 1.0f);
    REQUIRE(cloth_lines::stray_normals(v, idx) == 0);
}

TEST_CASE("a knitted top reads the picture of its own cut", "[clothlines]") {
    const auto top = [](int tx, int ty, float left) {
        std::vector<Vertex> v;
        for (int i = 0; i < 300; ++i) v.push_back({ glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec2(72.0f + (float(tx) + left + 0.0005f * float(i)) / 8.0f, (float(ty) + 0.5f + 0.001f * float(i)) / 8.0f) });
        v.push_back({ glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec2(72.0f + (float(tx) + 0.60f) / 8.0f, (float(ty) + 0.40f) / 8.0f) });      // (a sleeve's end)
        v.push_back({ glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec2(76.5f, 0.5f) });                                                    // (trousers)
        return v;
    };
    const auto on = [](const Vertex& p) { return glm::ivec2(int((p.uv.x - 72.0f) * 8.0f), int(p.uv.y * 8.0f)); };
    for (const auto& [tx, ty, left] : { std::tuple(5, 2, 0.087f), std::tuple(4, 8, 0.087f), std::tuple(6, 3, 0.055f), std::tuple(0, 6, 0.041f) }) {      // (as they should be)
        auto v = top(tx, ty, left); const auto was = v; CHECK(kit_fit::own_picture(v) == 0);
        for (size_t i = 0; i < v.size(); ++i) CHECK(v[i].uv == was[i].uv);
    }
    auto a = top(6, 3, 0.087f); CHECK(kit_fit::own_picture(a) == 1); CHECK(on(a[0]) == glm::ivec2(5, 2)); CHECK(on(a[300]) == glm::ivec2(5, 2));
    auto b = top(0, 6, 0.087f); CHECK(kit_fit::own_picture(b) == 1); CHECK(on(b[0]) == glm::ivec2(4, 8));
    auto c = top(5, 2, 0.041f); CHECK(kit_fit::own_picture(c) == 2); CHECK(on(c[0]) == glm::ivec2(0, 6)); CHECK(on(c[300]) == glm::ivec2(5, 2));
    CHECK(c[300].uv.y * 8.0f - 2.0f < 0.345f);      // (inside the other sleeve)
    CHECK(c[301].uv == glm::vec2(76.5f, 0.5f));
    CHECK(std::abs((a[0].uv.x - 72.0f) * 8.0f - 5.087f) < 1e-3f);
}

TEST_CASE("a soldier's vest is brought in to the jacket, his helmet down over the neck", "[clothlines]") {
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    const auto tube = [&](float radius, float low, float high, glm::vec2 uv) {
        const uint32_t at = uint32_t(v.size());
        for (int y = 0; y <= 12; ++y) for (int a = 0; a < 48; ++a) {
            const float t = 6.2831853f * float(a) / 48.0f;
            Vertex p{};
            p.normal   = { std::sin(t), 0.0f, -std::cos(t) };
            p.position = p.normal * radius + glm::vec3(0.0f, low + (high - low) * float(y) / 12.0f, 0.0f);
            p.uv       = uv;
            v.push_back(p);
        }
        for (uint32_t y = 0; y < 12; ++y) for (uint32_t a = 0; a < 48; ++a) {
            const uint32_t i = at + y * 48 + a, j = at + y * 48 + (a + 1) % 48;
            for (uint32_t k : { i, j, j + 48, i, j + 48, i + 48 }) idx.push_back(k);
        }
        return at;
    };
    tube(0.17f, 0.98f, 1.58f, { 104.55f, 0.80f });
    REQUIRE(kit_fit::fit(v, idx, 1.0f) == 0);                                // a jacket alone: nobody's vest
    const uint32_t vest = tube(0.25f, 1.06f, 1.40f, { 104.44f, 0.80f }), helmet = tube(0.11f, 1.79f, 1.90f, { 104.38f, 0.87f });
    REQUIRE(kit_fit::fit(v, idx, 1.0f) == int(v.size() - vest));
    for (uint32_t i = vest; i < helmet; ++i) {
        const float r = std::hypot(v[i].position.x, v[i].position.z);
        REQUIRE(r > 0.177f);
        REQUIRE(r < 0.200f);
    }
    float front = 9.0f, back = 9.0f;
    for (uint32_t i = helmet; i < v.size(); ++i) (v[i].position.z < 0.0f ? front : back) = std::min(v[i].position.z < 0.0f ? front : back, v[i].position.y + (std::abs(v[i].position.x) > 0.02f ? 1.0f : 0.0f));
    REQUIRE(front > 1.785f);
    REQUIRE(back < 1.76f);
}
