// The buffer of places seen from far away (engine/far_window.h), looked up as shaders/compose_far_sectors.glsl does it.
#include "engine/far_window.h"
#include "engine/globe.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstring>

using namespace vibe;
namespace fw = vibe::far_window;
namespace {
sector_card::Card card(const char* id, double x, double z, int n, float cell, uint8_t red) {
    sector_card::Card c;
    c.id = id; c.version = 1; c.G = globe::to_planet(globe::Chart{}, x, z); c.y = 50.0f;
    c.cell = cell; c.step = 0.25f; c.nx = c.nz = n; c.x0 = c.z0 = -0.5f * float(n) * cell;
    c.cells.resize(size_t(n) * size_t(n));
    for (auto& q : c.cells) { q.top[0] = red; q.top[1] = 60; q.top[2] = 50; q.cover = 255; q.high = 24; q.wall[0] = q.wall[1] = q.wall[2] = 200; }
    c.cells[0].light = 255;
    return c;
}
struct Look { int places = 0; uint32_t cell = 0; bool in = false; };
// What the shader finds for a point of the planet, in the finest size.
Look look(const std::vector<uint8_t>& b, const glm::dvec3& P) {
    Look l;
    float head[12]; uint32_t off[4];
    std::memcpy(head, b.data(), 48); std::memcpy(off, b.data() + 48, 16);
    const glm::vec3 g(head[0], head[1], head[2]), e(head[4], head[5], head[6]), s(head[8], head[9], head[10]);
    const glm::vec3 d = glm::vec3(P) - g;
    const float x = glm::dot(d, e) * 6360000.0f, z = glm::dot(d, s) * 6360000.0f, side = head[7];
    const float gx = x / head[3] + 0.5f * side, gz = z / head[3] + 0.5f * side;
    if (gx < 0 || gz < 0 || gx >= side || gz >= side) return l;
    const auto word = [&](size_t at) { uint32_t v; REQUIRE(at + 4 <= b.size()); std::memcpy(&v, b.data() + at, 4); return v; };
    const uint32_t in = word(off[0] + (size_t(gz) * size_t(side) + size_t(gx)) * 4);
    l.places = int(in & 15u);
    for (int k = 0; k < l.places; ++k) {
        const uint32_t i = word(off[1] + ((in >> 4) + size_t(k)) * 4);
        REQUIRE(float(i) < head[11]);
        float r[12]; uint32_t at[4];
        std::memcpy(r, b.data() + off[2] + i * 64, 48); std::memcpy(at, b.data() + off[2] + i * 64 + 48, 16);
        const float qx = x - r[0], qz = z - r[1];
        const float mx = qx * r[4] + qz * r[5], mz = qx * r[6] + qz * r[7];
        const int nx = int(at[1] & 255u), nz = int((at[1] >> 8) & 255u);
        const int cx = int(std::floor((mx - r[8]) / r[10])), cz = int(std::floor((mz - r[9]) / r[10]));
        if (cx < 0 || cz < 0 || cx >= nx || cz >= nz) continue;
        l.in = true; l.cell = word(off[3] + (at[0] + size_t(cz * nx + cx)) * 8);
    }
    return l;
}
}  // namespace

TEST_CASE("far window: a place is found where it stands, and nowhere else", "[sector][cards]") {
    std::vector<fw::Item> items;
    items.push_back({ fw::sizes_of(card("a", 30000.0, -12000.0, 40, 4.0f, 200)) });
    items.push_back({ fw::sizes_of(card("b", -80000.0, 60000.0, 33, 5.0f, 90)) });
    items.push_back({ fw::sizes_of(card("c", 900000.0, 0.0, 10, 5.0f, 90)) });      // (out of the window)
    fw::Block B;
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, 10000.0, 5000.0);
    fw::pack(G, 200000.0, 300.0f, items, 4u << 20, B);
    REQUIRE(B.places.size() == 2);
    CHECK(B.left_out == 0);
    CHECK(B.places[0].id == "a"); CHECK(B.places[0].sizes.size() == 7);      // 40 20 10 5 3 2 1
    CHECK(B.places[0].sizes.back().nx == 1); CHECK(B.places[0].high == 6.0f);
    const auto at = [&](double x, double z) { return look(B.bytes, globe::to_planet(globe::Chart{}, x, z)); };
    CHECK(at(30000.0, -12000.0).in); CHECK((at(30000.0, -12000.0).cell & 255u) == 200u);
    CHECK(at(30070.0, -11930.0).in); CHECK_FALSE(at(30090.0, -12000.0).in);
    CHECK((at(-80000.0, 60000.0).cell & 255u) == 90u); CHECK_FALSE(at(-80000.0, 60095.0).in);
    CHECK(at(0.0, 0.0).places == 0); CHECK(at(190000.0, 190000.0).places == 0);
    // the simple model's cells are the same ones
    for (const fw::Placed& P : B.places) for (const auto& s : P.sizes) CHECK(size_t(s.first) + size_t(s.nx) * size_t(s.nz) * 8 <= B.bytes.size());
    uint32_t w; std::memcpy(&w, B.bytes.data() + B.places[1].sizes[0].first, 4); CHECK((w & 255u) == 90u);
}

TEST_CASE("far window: more than there is room for", "[sector][cards]") {
    std::vector<fw::Item> items;
    const auto one = fw::sizes_of(card("a", 1000.0, 0.0, 48, 4.0f, 200));
    for (int k = 0; k < 4000; ++k) items.push_back({ one });
    fw::Block B;
    const auto t0 = std::chrono::steady_clock::now();
    fw::pack(globe::to_planet(globe::Chart{}, 0.0, 0.0), 60000.0, 60.0f, items, 1u << 20, B);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(B.bytes.size() <= (1u << 20)); CHECK(B.left_out > 3000); CHECK(B.places.size() + B.left_out == 4000);
    CHECK(look(B.bytes, globe::to_planet(globe::Chart{}, 1000.0, 0.0)).places == fw::kInCell);
    INFO(ms << " ms"); CHECK(ms < 500.0);
    fw::pack(globe::to_planet(globe::Chart{}, 0.0, 0.0), 60000.0, 60.0f, {}, 1u << 20, B);
    CHECK(B.bytes.empty());
}
