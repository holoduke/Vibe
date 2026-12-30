#include "engine/weather_forecast.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>

using namespace vibe::weather;

namespace {
struct Rng { uint32_t s = 12345u; float operator()() { s = s * 1664525u + 1013904223u; return float(s >> 8) / 16777216.0f; } };
bool wet(int k) { return k == kLightRain || k == kRain || k == kShowers || k == kDownpour || k == kStormy || k == kNightThunder; }
bool fair(int k) { return k == kClear || k == kSunnyCloudy || k == kSunnyWindy || k == kHazySun || k == kMistySun; }
}  // namespace

TEST_CASE("the forecast: a front builds before it rains, and never rains when told not to", "[weather][forecast]") {
    for (int season = 0; season < 4; ++season) {
        Rng r; Forecast f; int before = -1;
        for (int i = 0; i < 4000; ++i) {
            const Step s = f.next(0.45f, { season, float(i % 24) }, r);
            REQUIRE(s.kind >= 0); REQUIRE(s.kind < kKinds); REQUIRE(s.length > 0.2f);
            REQUIRE(s.kind != kPitchBlack);
            if (before >= 0 && fair(before)) { REQUIRE_FALSE(s.kind == kStormy); REQUIRE_FALSE(s.kind == kDownpour); REQUIRE_FALSE(s.kind == kSnow); }
            if (season == 3) REQUIRE_FALSE(wet(s.kind));
            else { REQUIRE(s.kind != kSnow); REQUIRE(s.kind != kBlizzard); }
            before = s.kind;
        }
    }
    Rng r; Forecast f; f.next(0.0f, {}, r);
    for (int i = 0; i < 500; ++i) { const int k = f.next(0.0f, { 1, 14.0f }, r).kind; REQUIRE_FALSE(wet(k)); REQUIRE(k != kDryThunder); }
}

TEST_CASE("the forecast: more bad weather when asked for, and every type comes round", "[weather][forecast]") {
    float share[3] = {};
    for (int j = 0; j < 3; ++j) {
        Rng r; Forecast f; std::map<int, int> seen;
        for (int i = 0; i < 6000; ++i) { const int k = f.next(j == 0 ? 0.15f : j == 1 ? 0.45f : 0.9f, { 1, float(i % 24) }, r).kind; ++seen[k]; share[j] += wet(k) ? 1.0f / 6000.0f : 0.0f; }
        if (j == 1) for (int k : { kClear, kSunnyCloudy, kSunnyWindy, kOvercast, kRain, kStormy, kDryThunder, kHazySun, kMistySun, kLightRain, kShowers, kDownpour, kBrightWindy }) REQUIRE(seen[k] > 20);
    }
    REQUIRE(share[0] < share[1]); REQUIRE(share[1] < share[2]);
    REQUIRE(share[0] > 0.05f); REQUIRE(share[2] < 0.95f);
}

TEST_CASE("within a type: showers pass, a steady rain does not stop, a clear sky stays clear", "[weather][forecast]") {
    int dry = 0, pouring = 0; float lo = 9.0f, hi = 0.0f;
    const int N = 4800;
    for (int i = 0; i < N; ++i) {
        const double day = double(i) / N;
        const Live s = live(0.60f, 0.30f, 0.60f, 0.0f, 0.1f, 0.5f, day, 24, i * 0.75);
        if (s.rain < 0.02f) { ++dry; REQUIRE(s.overcast < 0.5f); }
        if (s.rain > 0.35f) { ++pouring; REQUIRE(s.overcast > 0.6f); }
        const Live r = live(0.97f, 1.0f, 0.65f, 0.0f, 0.35f, 0.45f, day, 24, i * 0.75);
        REQUIRE(r.rain > 0.3f); REQUIRE(r.shower == 0.0f); REQUIRE(r.overcast == 1.0f);
        lo = std::min(lo, r.rain); hi = std::max(hi, r.rain);
        const Live c = live(0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, day, 24, i * 0.75);
        REQUIRE(c.rain == 0.0f); REQUIRE(c.cover < 0.09f); REQUIRE(c.wind < 0.15f);
    }
    REQUIRE(dry > N / 5); REQUIRE(pouring > N / 5); REQUIRE(hi - lo > 0.12f);
    // no seam where the day begins again, and no jump anywhere
    for (int i = 0; i < 20000; ++i) REQUIRE(std::abs(ring_noise(i / 20000.0, 24, 1u) - ring_noise((i + 1) / 20000.0, 24, 1u)) < 0.01f);
}

TEST_CASE("an ice halo needs winter, a sun that shines and crystals in the air", "[weather][forecast]") {
    REQUIRE(ice_halo(1.0f, 0.1f, 20.0f, 1.0f, 0.0f) > 0.9f);
    REQUIRE(ice_halo(0.0f, 0.1f, 20.0f, 1.0f, 0.0f) == 0.0f);      // (summer)
    REQUIRE(ice_halo(1.0f, 1.0f, 20.0f, 1.0f, 0.0f) == 0.0f);      // (a grey deck)
    REQUIRE(ice_halo(1.0f, 0.1f, -3.0f, 1.0f, 0.0f) == 0.0f);      // (night)
    REQUIRE(ice_halo(1.0f, 0.1f, 20.0f, 0.1f, 0.0f) == 0.0f);      // (not every hour)
    REQUIRE(ice_halo(1.0f, 0.1f, 20.0f, 0.1f, 0.3f) > 0.5f);       // (light snow falling in the sun)
}

TEST_CASE("a rainbow needs a low sun that shines and rain", "[weather][forecast]") {
    REQUIRE(rainbow(0.6f, 0.2f, 20.0f) > 0.9f);
    REQUIRE(rainbow(0.0f, 0.2f, 20.0f) == 0.0f);
    REQUIRE(rainbow(0.6f, 1.0f, 20.0f) == 0.0f);
    REQUIRE(rainbow(0.6f, 0.2f, 50.0f) == 0.0f);
    REQUIRE(rainbow(0.6f, 0.2f, -3.0f) == 0.0f);
}
