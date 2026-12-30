// The planet's own weather (engine/planet_weather.h, shaders/planet_weather.glsl).
#include <catch2/catch_test_macros.hpp>

#include "engine/planet_sun.h"
#include "engine/planet_weather.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace vibe;
namespace pwx = planet_weather;

namespace {
const glm::dvec3 kPole = solar::Frame(-35.0).pole;
pwx::State at(double t, pwx::Site s = {}) { return pwx::state_at(t, kPole, 0.18f, glm::dquat(1, 0, 0, 0), s); }
glm::vec3 way(int i, int n) {      // evenly over the globe
    const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(n), a = 2.3999632f * float(i), r = std::sqrt(1.0f - y * y);
    return { r * std::cos(a), y, r * std::sin(a) };
}
}

TEST_CASE("The planet is neither bare nor closed, at any time", "[planet_weather]") {
    for (double t : { 0.0, 3.1e5, 4.27e10, 4.271e10, 4.29e10 }) {
        const auto s = at(t); float sum = 0; int bare = 0, closed = 0, wet = 0; const int n = 6000;
        for (int i = 0; i < n; ++i) {
            const glm::vec4 k = pwx::planet_sky(way(i, n), s);
            REQUIRE((k.x >= 0 && k.x <= 1 && k.y >= 0 && k.y <= 1 && k.z >= 0 && k.z <= 1 && k.w >= 0 && k.w <= 1));
            sum += k.x; bare += k.x < 0.2f; closed += k.x > 0.8f; wet += pwx::felt(k, 0).rain > 0.1f;
        }
        INFO("t " << t << " mean " << sum / n << " bare " << bare << " closed " << closed << " wet " << wet);
        CHECK(sum / n > 0.22f); CHECK(sum / n < 0.60f);
        CHECK(bare > n / 6); CHECK(closed > n / 70); CHECK(wet > n / 60); CHECK(wet < n / 4);
    }
}

TEST_CASE("The weather picked for a place holds there and nowhere far off", "[planet_weather]") {
    for (glm::dvec3 home : { glm::dvec3(0, 1, 0), glm::normalize(glm::dvec3(0.7, -0.2, 0.4)), glm::normalize(glm::dvec3(-0.1, 0.1, -0.9)) })
        for (bool rain : { false, true }) {
            pwx::Site site; site.way = home; site.coverage = rain ? 0.95f : 0.18f; site.cover = rain ? 0.97f : 0.0f; site.rain = rain ? 1.0f : 0.0f; site.sheet = site.rain;
            const auto s = at(4.27e10, site), without = [&] { pwx::Site o = site; o.on = false; return at(4.27e10, o); }();
            const glm::dvec3 side = glm::normalize(glm::cross(home, glm::dvec3(0.3, 0.2, 0.9)));
            for (double km : { 0.0, 20.0, 60.0 }) {
                const glm::vec3 G(glm::normalize(home + side * (km / 6360.0)));
                const glm::vec4 k = pwx::pw_with_site(G, pwx::planet_sky(G, s), s);
                CHECK(std::abs(k.x - site.coverage) < 1e-4f); CHECK(std::abs(k.y - site.rain) < 1e-4f);
            }
            for (int i = 0; i < 4000; ++i) {
                const glm::vec3 G = way(i, 4000);
                if (std::acos(glm::clamp(glm::dot(glm::dvec3(G), home), -1.0, 1.0)) * 6360.0 < 3600.0) continue;
                CHECK(pwx::pw_site(G, s) == 0.0f);
                CHECK(pwx::planet_sky(G, s) == pwx::planet_sky(G, without));
            }
        }
}

TEST_CASE("The planet's weather moves on without a jump", "[planet_weather]") {
    float worst = 0;
    for (double t : { 4.27e10, 4.2734e10 }) {
        const auto a = at(t), b = at(t + pwx::kRate);      // (a second on the wall)
        for (int i = 0; i < 3000; ++i) worst = std::max(worst, std::abs(pwx::planet_sky(way(i, 3000), a).x - pwx::planet_sky(way(i, 3000), b).x));
    }
    CHECK(worst < 0.12f);      // (the eye of a storm goes over the place at most)
}

TEST_CASE("The planet map and the window round the eye find their places again", "[planet_weather]") {
    for (int i = 0; i < 2000; ++i) {
        const glm::vec3 G = way(i, 2000);
        CHECK(glm::length(pwx::pw_map_way(pwx::pw_map_uv(G)) - G) < 1e-4f);
        const glm::vec2 m(G.x * 9e5f, G.z * 9e5f);
        CHECK(glm::length(pwx::pw_window_metres(pwx::pw_window_uv(m)) - m) < 1.0f + 1e-3f * glm::length(m));
    }
}

// VIBE_TEST_PLANET_MAP=<file.ppm>: a picture of the whole planet's clouds (north up) - to look at the weather without the game. VIBE_TEST_PLANET_SITE=<cover>: with that
// weather at the site; VIBE_TEST_PLANET_ZOOM=<km>: only so far round the site, a ring every 200 km.
TEST_CASE("A picture of the planet's weather", "[planet_weather]") {
    const char* f = std::getenv("VIBE_TEST_PLANET_MAP");
    if (!f) return;
    const char* t = std::getenv("VIBE_TEST_PLANET_AT");
    pwx::Site site; if (const char* c = std::getenv("VIBE_TEST_PLANET_SITE")) { site.cover = float(std::atof(c)); site.coverage = glm::mix(0.18f, 0.97f, site.cover); site.rain = site.cover; }
    const auto s = at(t ? std::atof(t) : 4.27e10, site); const int W = 1600, H = 800; std::vector<unsigned char> px(size_t(W) * H * 3);
    const glm::vec3 up(kPole), x = glm::normalize(glm::cross(up, glm::vec3(0, 1, 0))), y = glm::cross(up, x);
    const char* zoom = std::getenv("VIBE_TEST_PLANET_ZOOM"); const float reach = zoom ? float(std::atof(zoom)) / 6360.0f : 0.0f;
    const glm::vec3 S(glm::normalize(site.way)), east = glm::normalize(glm::cross(up, S)), north = glm::cross(S, east);
    for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) {
        const float la = (0.5f - (float(j) + 0.5f) / H) * 3.14159265f, lo = (float(i) + 0.5f) / W * 6.2831853f;
        glm::vec3 G = up * std::sin(la) + (x * std::cos(lo) + y * std::sin(lo)) * std::cos(la);
        const glm::vec2 off = glm::vec2(float(i) - 0.5f * W, 0.5f * H - float(j)) * (2.0f * reach / H); const float r = glm::length(off);
        if (zoom) G = r < 1e-6f ? S : S * std::cos(r) + (east * off.x + north * off.y) * (std::sin(r) / r);
        const glm::vec4 k = pwx::pw_with_site(G, pwx::planet_sky(G, s), s); const float c = (k.x - 0.18f) / 0.79f;
        const glm::vec3 col = glm::mix(glm::vec3(0.02f, 0.10f, 0.25f), glm::vec3(1.0f), c) + glm::vec3(0.25f, 0, 0) * k.y;
        const bool ring = zoom && std::fmod(r * 6360.0f + 100.0f, 200.0f) > 98.0f && std::fmod(r * 6360.0f + 100.0f, 200.0f) < 102.0f;
        for (int q = 0; q < 3; ++q) px[size_t(j * W + i) * 3 + size_t(q)] = (unsigned char)(255.0f * glm::clamp(ring ? 0.6f * col[q] : col[q], 0.0f, 1.0f));
    }
    if (FILE* o = std::fopen(f, "wb")) { std::fprintf(o, "P6\n%d %d\n255\n", W, H); std::fwrite(px.data(), 1, px.size(), o); std::fclose(o); }
}
