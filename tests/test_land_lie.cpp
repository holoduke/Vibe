// THE LIE OF THE LAND (src/engine/land_lie.h; shaders/land_map.glsl).
#include <catch2/catch_test_macros.hpp>

#include "engine/land_lie.h"
#include "engine/stone_carpet.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
template <class F> std::vector<float> numbers(int n, float sea, F&& height) {
    std::vector<float> h(size_t(n) * size_t(n)), out;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) h[size_t(j) * size_t(n) + size_t(i)] = height(float(i) * land_lie::kStep, float(j) * land_lie::kStep);
    land_lie::make(h.data(), n, n, sea, out);
    return out;
}
}  // namespace

TEST_CASE("The lie of the land: a gully is +, a ridge -, a slope and a plain nothing", "[landlie]") {
    constexpr int n = 41, mid = 20;
    const auto at = [&](const std::vector<float>& v, int i, int j) { return v[size_t(j) * n + size_t(i)]; };
    const auto slope = numbers(n, 0.0f, [](float x, float z) { return 100.0f + 0.4f * x - 0.2f * z; });
    for (int j = land_lie::kReach; j < n - land_lie::kReach; ++j)
        for (int i = land_lie::kReach; i < n - land_lie::kReach; ++i) CHECK(std::fabs(at(slope, i, j)) < 0.01f);
    // (an evenly rising hillside with a gully down it, and the same turned over)
    const auto gully = numbers(n, 0.0f, [](float x, float z) { return 100.0f + 0.3f * z + 12.0f * (1.0f - std::exp(-std::pow((x - 320.0f) / 30.0f, 2.0f))); });
    const auto ridge = numbers(n, 0.0f, [](float x, float z) { return 100.0f + 0.3f * z + 12.0f * std::exp(-std::pow((x - 320.0f) / 30.0f, 2.0f)); });
    CHECK(at(gully, mid, mid) > 0.5f);
    CHECK(at(ridge, mid, mid) < -0.5f);
    CHECK(std::fabs(at(gully, mid, mid) + at(ridge, mid, mid)) < 0.01f);
    for (float v : gully) CHECK(std::fabs(v) <= 1.0f);
}

TEST_CASE("The lie of the land: what lies under the sea does not make a crest of the beach", "[landlie]") {
    constexpr int n = 41;
    const auto v = numbers(n, 20.0f, [](float x, float) { return 20.0f + 0.02f * (x - 320.0f) - (x < 320.0f ? 40.0f : 0.0f); });
    for (int j = 10; j < 30; ++j) CHECK(v[size_t(j) * n + 21] > -0.15f);
}

TEST_CASE("The lie of the land: a cell's own numbers are the map's", "[landlie]") {
    const auto height = [](float x, float z) { return 60.0f + 14.0f * std::sin(x / 71.0f) * std::cos(z / 53.0f) + 5.0f * std::sin((x + z) / 31.0f); };
    constexpr int big = 64, small = 25, off = 12;
    std::vector<float> h(size_t(big) * big), a, b, g(size_t(small) * small);
    for (int j = 0; j < big; ++j) for (int i = 0; i < big; ++i) h[size_t(j) * big + size_t(i)] = height(float(i) * 16.0f, float(j) * 16.0f);
    for (int j = 0; j < small; ++j) for (int i = 0; i < small; ++i) g[size_t(j) * small + size_t(i)] = h[size_t(j + off) * big + size_t(i + off)];
    land_lie::make(h.data(), big, big, 0.0f, a);
    land_lie::make(g.data(), small, small, 0.0f, b);
    for (int j = land_lie::kReach; j < small - land_lie::kReach; ++j)
        for (int i = land_lie::kReach; i < small - land_lie::kReach; ++i)
            CHECK(a[size_t(j + off) * big + size_t(i + off)] == b[size_t(j) * small + size_t(i)]);
    land_lie::Map m; m.n = big; m.lie = a;
    CHECK(m.covers(128.0f, 128.0f, 800.0f, 800.0f));
    CHECK_FALSE(m.covers(112.0f, 128.0f, 800.0f, 800.0f));
    CHECK(m.at(20.0f * 16.0f, 22.0f * 16.0f) == a[size_t(22) * big + 20]);
}

TEST_CASE("The lie of the land: what grows in a hollow grows as if lower, and the shader says the same", "[landlie]") {
    CHECK(land_lie::lift(60.0f, 1.0f) == 18.0f);
    CHECK(land_lie::lift(60.0f, -1.0f) == -16.0f);
    CHECK(land_lie::lift(5.0f, 1.0f) == 0.0f);      // (at the water's edge nothing is pushed under it)
    CHECK(land_lie::woods(1.0f) == 1.0f);
    CHECK(land_lie::woods(-1.0f) > 0.5f);
    std::ifstream f(VIBE_SOURCE_DIR "/shaders/land_map.glsl");
    std::stringstream ss; ss << f.rdbuf();
    const std::string s = ss.str();
    CHECK(s.find("min(0.5 * max(above - 6.0, 0.0), 18.0) * lie : 16.0 * lie") != std::string::npos);
    CHECK(s.find("1.0 - 0.38 * smoothstep(0.30, 0.80, -lie)") != std::string::npos);
    CHECK(s.find("kLandMapN = 1024.0, kLandMapStep = 16.0") != std::string::npos);
}

TEST_CASE("The land's pictures: the shader reads the metres that were written, and whole tiles move them", "[landlie]") {
    const auto text = [](const char* p) { std::ifstream f(std::string(VIBE_SOURCE_DIR) + p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
    const std::string c = text("/src/engine/vk_engine/terrain/land_map.cpp"), g = text("/shaders/land_map.glsl");
    CHECK(c.find("kLow = -128.0f, kSpan = 65535.0f / 16.0f") != std::string::npos);
    CHECK(g.find("kLandLow = -128.0, kLandSpan = 65535.0 / 16.0") != std::string::npos);
    CHECK(c.find("{ { land_lie::kStep, 6, 512.0f, 256.0f, 8000.0f }, { 4.0f, 8, 192.0f, 64.0f, 2600.0f }, { 64.0f, 5, 2048.0f, 1024.0f, 1e9f } }") != std::string::npos);
    CHECK(g.find("scene.land_maps.xy, 4.0)") != std::string::npos);
    CHECK(g.find("scene.land_maps.zw, 64.0)") != std::string::npos);
    for (int step : { 4, 16, 64 }) CHECK(6400 % step == 0);      // (globe::kTile)
    // What the ray asks of a picture lies inside it, however late it is made again (go) and wherever its middle was rounded to (snap).
    const auto reach = [](float step, float go, float snap) { return 0.5f * 1024.0f * step * 0.996f - go - 0.7072f * snap; };
    CHECK(reach(4.0f, 192.0f, 64.0f) > 1700.0f);
    CHECK(reach(16.0f, 512.0f, 256.0f) > 7000.0f);
    CHECK(reach(64.0f, 2048.0f, 1024.0f) > 28000.0f);
}

// Loose rock (land_lie.h loose): a slope falling to a plain along x, its foot at node `foot`.
TEST_CASE("Loose rock gathers at a steep slope's foot and on a crest, not on the plain, the gentle slope or round a levelled plot", "[landlie]") {
    constexpr int n = 41, foot = 20;
    const auto rock = [&](auto&& height, std::vector<float>* lie_out = nullptr) {
        std::vector<float> h(size_t(n) * n), out;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) h[size_t(j) * n + size_t(i)] = height(float(i) * 16.0f, float(j) * 16.0f);
        const auto lie = numbers(n, 0.0f, height);
        land_lie::loose(h.data(), lie.data(), n, n, 0.0f, out);
        if (lie_out) *lie_out = lie;
        return out;
    };
    const auto at = [&](const std::vector<float>& v, int i) { return v[size_t(20) * n + size_t(i)]; };
    const float fx = float(foot) * 16.0f;
    // (the plain rises a little, as land does)
    const auto steep = rock([&](float x, float z) { return 40.0f + 0.01f * (x + z) + 0.9f * std::max(fx - x, 0.0f); });
    CHECK(at(steep, foot) > 0.4f);
    CHECK(at(steep, foot + 1) < at(steep, foot));
    CHECK(at(steep, foot + 6) == 0.0f);
    CHECK(at(steep, foot - 8) < 0.6f);              // (the slope itself: its own rules)
    const auto gentle = rock([&](float x, float z) { return 40.0f + 0.01f * (x + z) + 0.3f * std::max(fx - x, 0.0f); });
    for (int i = 6; i < n - 6; ++i) CHECK(at(gentle, i) == 0.0f);
    const auto crest = rock([&](float x, float z) { return 90.0f + 0.05f * z - 0.45f * std::fabs(x - fx); });
    CHECK(at(crest, foot) > 0.4f);
    CHECK(at(crest, foot + 8) == 0.0f);
    // A plot cut out of the hill and made level: neither its edge nor the two nodes beside it
    const auto plot = rock([&](float x, float z) { return x > fx - 1.0f ? 40.0f : 40.0f + 0.01f * z + 0.9f * (fx - x); });
    for (int i = foot - 1; i < n - 6; ++i) CHECK(at(plot, i) == 0.0f);
    // Under water and on the beach there is none
    const auto shore = rock([&](float x, float z) { return 1.0f + 0.005f * z + 0.9f * std::max(fx - x, 0.0f); });
    CHECK(at(shore, foot) == 0.0f);
}

TEST_CASE("How stony a place is: a hollow's soil covers the stones, a crest is bare from lower down", "[landlie]") {
    using namespace scarpet;
    for (float x = -900.0f; x < 900.0f; x += 173.0f) {
        const float flat = stony(x, 300.0f, 62.0f);
        CHECK(stony(x, 300.0f, 62.0f, 0.0f, 0.0f) == flat);
        CHECK(stony(x, 300.0f, 62.0f, 0.9f, 0.0f) <= flat);
        CHECK(stony(x, 300.0f, 62.0f, -0.9f, 0.0f) >= flat);
        CHECK(stony(x, 300.0f, 20.0f, 0.5f, 0.7f) >= 0.7f);      // (a slope's foot, in a hollow or not)
    }
    using land_rule::stonyBare;
    CHECK(stonyBare(-0.9f, 0.8f, 0.8f) > 0.4f);
    CHECK(stonyBare(-0.9f, 0.0f, 0.8f) == 0.0f);      // (the castle, the volcano, a levelled plot: loose is 0 there)
    CHECK(stonyBare(-0.9f, 0.8f, 0.3f) == 0.0f);
    CHECK(stonyBare(0.3f, 0.8f, 0.8f) == 0.0f);
    // The flora grid packs forest, lie and loose into one number; the card takes them apart the same way.
    const auto text = [](const char* p) { std::ifstream f(std::string(VIBE_SOURCE_DIR) + p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
    CHECK(text("/src/engine/vk_engine/nature/plant_gpu.cpp").find("2.0f * std::round(127.5f * (lie + 1.0f)) + 512.0f * std::round(31.0f *") != std::string::npos);
    CHECK(text("/shaders/tuft_place.comp").find("(whole - 256.0 * loose) / 127.5 - 1.0, loose / 31.0") != std::string::npos);
    for (int lo = 0; lo <= 31; ++lo)
        for (int li = 0; li <= 255; li += 5) {
            const float v = 0.625f + 2.0f * float(li) + 512.0f * float(lo), whole = std::floor(v * 0.5f), loose = std::floor(whole / 256.0f);
            CHECK((loose == float(lo) && whole - 256.0f * loose == float(li) && v - 2.0f * whole == 0.625f));
        }
}

TEST_CASE("The bare rock on a crest is the same patches for the ground and for the grass", "[landlie]") {
    const auto text = [](const char* p) { std::ifstream f(std::string(VIBE_SOURCE_DIR) + p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
    CHECK(text("/shaders/terrain_rm_shading_helpers.glsl").find("tile_noise2(p, 0.071, vec2(19.0, 7.0)) * 0.65 + tile_noise2(p, 0.31, vec2(3.0, 51.0)) * 0.35") != std::string::npos);
    CHECK(text("/shaders/tuft_place.comp").find("tile_noise2(xz, 0.071, vec2(19.0, 7.0)) * 0.65 + tile_noise2(xz, 0.31, vec2(3.0, 51.0)) * 0.35") != std::string::npos);
}
