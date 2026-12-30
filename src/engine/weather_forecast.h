#pragma once
// WHAT THE WEATHER DOES NEXT, AND WHAT IT DOES MEANWHILE. Pure rules, no engine types; stepped by
// environment.cpp, tested in tests/test_weather_forecast.cpp.
//
//   Forecast   the weather that changes by itself: fair days, a front that builds, its rain, the showers behind
//              it, fair again. (It used to be a throw of the dice every time: thunder out of a clear sky.)
//   Live       what moves within one type of weather, held by hand or not: showers that pass with sun between
//              them, rain that swells and slackens, gusts, more and fewer clouds, banks of fog.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::weather {

// The types: the index into VulkanEngine::kWxPresets. Saved in the settings and sent to other players:
// new ones go at the end.
enum Kind : int { kClear, kSunnyCloudy, kSunnyWindy, kOvercast, kFog, kRain, kStormy, kDryThunder, kNightThunder,
                  kPitchBlack, kSnow, kHazySun, kMistySun, kLightRain, kShowers, kDownpour, kBlizzard, kBrightWindy, kKinds };

enum class Phase : int { Fair, Building, Bad, Clearing };

struct Step { int kind = kClear; float length = 1.0f; };      // length: a share of the interval the settings give

struct Season { int which = 1; float hour = 12.0f; };         // 0 spring, 1 summer, 2 autumn, 3 winter

struct Forecast {
    Phase phase = Phase::Fair;
    int   last = -1;

    // `rnd`: 0 .. 1, called as often as it takes. `bad`: the setting, 0 = never rain, 1 = one front after another.
    template <class Rnd> Step next(float bad, Season s, Rnd&& rnd) {
        bad = std::clamp(bad, 0.0f, 1.0f);
        const auto pick = [&](std::initializer_list<std::pair<int, float>> w) {
            float sum = 0.0f;
            for (auto& e : w) sum += e.first == last ? 0.25f * e.second : e.second;
            float r = rnd() * sum;
            int k = w.begin()->first;
            for (auto& e : w) { k = e.first; r -= e.first == last ? 0.25f * e.second : e.second; if (r <= 0.0f && e.second > 0.0f) break; }
            return k;
        };
        const bool winter = s.which == 3, summer = s.which == 1, autumn = s.which == 2;
        const bool dawn = s.hour > 4.0f && s.hour < 9.5f, afternoon = s.hour > 12.5f && s.hour < 21.0f;
        const float roll = rnd();
        switch (last < 0 ? Phase::Clearing : phase) {
            case Phase::Fair:     phase = roll < bad ? Phase::Building : Phase::Fair; break;
            case Phase::Building: phase = Phase::Bad; break;
            case Phase::Bad:      phase = roll < 0.15f + 0.5f * bad ? Phase::Bad : Phase::Clearing; break;
            case Phase::Clearing: phase = roll < bad * bad ? Phase::Building : Phase::Fair; break;
        }
        Step r;
        switch (phase) {
            case Phase::Fair:
                r.kind = pick({ { kClear, 1.6f }, { kSunnyCloudy, 2.0f }, { kSunnyWindy, 0.6f }, { kBrightWindy, 0.8f }, { kHazySun, summer ? 1.0f : 0.4f },
                                { kMistySun, dawn ? 2.5f : 0.0f }, { kFog, dawn && !summer ? (autumn ? 1.8f : 0.8f) : 0.0f } });
                r.length = r.kind == kFog || r.kind == kMistySun ? 0.8f : 1.2f;
                break;
            case Phase::Building:
                r.kind = pick({ { kOvercast, 2.0f }, { kBrightWindy, 1.0f } });
                r.length = 0.5f;
                break;
            case Phase::Bad:
                r.kind = winter ? pick({ { kSnow, 2.5f }, { kBlizzard, 0.9f }, { kOvercast, 0.8f } })
                                : pick({ { kLightRain, 1.6f }, { kRain, 1.6f }, { kShowers, 1.4f }, { kDownpour, 0.8f }, { kStormy, summer && afternoon ? 1.4f : 0.6f },
                                         { kDryThunder, summer && afternoon ? 0.6f : 0.1f } });
                r.length = r.kind == kDownpour || r.kind == kStormy || r.kind == kBlizzard ? 0.6f : 0.9f;
                break;
            case Phase::Clearing:
                r.kind = winter ? kOvercast : pick({ { kShowers, 2.0f }, { kOvercast, 0.7f }, { kBrightWindy, 1.0f } });
                r.length = 0.6f;
                break;
        }
        last = r.kind;
        return r;
    }
};

// ---- within a type ----

inline float hash01(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return float(x & 0xFFFFFFu) / 16777215.0f; }

// Smooth noise 0 .. 1 along a circle of `cells` cells (p in turns): the same on every machine that shares the clock,
// and without a seam at midnight.
inline float ring_noise(double p, int cells, uint32_t seed) {
    cells = std::max(cells, 1);
    p -= std::floor(p);
    const double x = p * cells;
    const int i = std::min(int(x), cells - 1);
    const float f = float(x - i), s = f * f * (3.0f - 2.0f * f);
    const float a = hash01(seed * 7919u + uint32_t(i)), b = hash01(seed * 7919u + uint32_t((i + 1) % cells));
    return a + (b - a) * s;
}

struct Live { float cover, overcast, rain, snowfall, fog, wind, shower; };     // (shower: 0 .. 1, one is overhead now)

// The amounts as they are this moment. `day`: turns of the shared clock, `cells`: how many two-and-a-half-minute
// stretches one turn holds; `gust_t`: seconds, this machine's own.
inline Live live(float cover, float overcast, float rain, float snowfall, float fog, float wind, double day, int cells, double gust_t) {
    const auto step = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    Live r{ cover, overcast, rain, snowfall, fog, wind, 0.0f };
    const float n = ring_noise(day, cells, 1u), m = ring_noise(day, cells * 2, 2u), slow = ring_noise(day, std::max(cells / 2, 1), 3u);
    // Rain out of a broken sky is showers: a dark cloud passes with its rain, and the sun comes out behind it.
    const float showery = step(0.0f, 0.10f, rain) * (1.0f - step(0.45f, 0.75f, overcast));
    const float on = step(0.42f, 0.58f, n);
    r.shower = showery * on;
    r.cover += (std::max(cover, 0.95f) - cover) * r.shower;
    r.overcast += (std::max(overcast, 0.90f) - overcast) * r.shower;
    // A steady rain swells and slackens, snow too.
    const float swell = 0.62f + 0.55f * (0.65f * n + 0.35f * m);
    r.rain = std::clamp(rain * (swell + (on * (0.7f + 0.5f * m) - swell) * showery), 0.0f, 1.0f);
    r.snowfall = std::clamp(snowfall * swell, 0.0f, 1.0f);
    // A broken sky fills and opens; a clear one stays clear and a closed one closed.
    r.cover = std::clamp(r.cover + (slow - 0.5f) * 0.9f * r.cover * (1.0f - r.cover), 0.0f, 1.0f);
    // Fog comes in banks.
    r.fog = fog * (0.70f + 0.50f * m);
    // Gusts of some ten seconds, stronger the harder it blows.
    const float g = ring_noise(gust_t / 3600.0, 330, 4u), g2 = ring_noise(gust_t / 3600.0, 1100, 5u);
    r.wind = std::clamp(wind * (0.72f + 0.42f * g + 0.18f * g2), 0.0f, 1.3f);
    return r;
}

// How strong a rainbow is: a low sun that shines, and rain that is or was here a moment ago. `elev` in degrees.
inline float rainbow(float recent_rain, float overcast, float elev) {
    const auto step = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    return step(0.05f, 0.35f, recent_rain) * (1.0f - step(0.35f, 0.75f, overcast)) * step(1.0f, 5.0f, elev) * (1.0f - step(34.0f, 41.0f, elev));
}

// How strong the ice halo round the sun is: crystals in cold, clear air. `winter` 0..1, `overcast` 0..1, `elev` the sun's height in degrees,
// `ring` 0..1 the day's own chance of it (it is not there every hour), `falling` 0..1 a little snow in the air makes it brighter.
inline float ice_halo(float winter, float overcast, float elev, float ring, float falling) {
    const auto step = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const float some = std::max(step(0.35f, 0.75f, ring), 0.7f * step(0.02f, 0.2f, falling));
    return step(0.5f, 0.9f, winter) * (1.0f - step(0.45f, 0.85f, overcast)) * step(0.5f, 4.0f, elev) * some;
}
// The air's own share of it that comes and goes over the day (`hour` 0..24).
inline float ice_ring(double hour) { return ring_noise(hour / 24.0, 6, 9u); }

}  // namespace vibe::weather
