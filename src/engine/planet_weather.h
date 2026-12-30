#pragma once
// THE PLANET'S OWN WEATHER, the game's side (shaders/planet_weather.glsl is the function itself; docs/systems/rendering.md
// "The planet's own weather"). Pure rules, no engine types: where the storms are at a moment, and what of the sky over a place
// is felt on the ground there. Stepped by environment.cpp, tested in tests/test_planet_weather.cpp.
//
// The storms go by the calendar (UTC), so every machine in a session has them in the same places with nothing sent.
#include "../../shaders/planet_weather.glsl"

#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::planet_weather {

constexpr double kRate = 24.0;                  // the planet's weather runs this much faster than the clock on the wall
struct Site { glm::dvec3 way{ 0.0, 1.0, 0.0 }; float coverage = 0.18f, cover = 0.05f, rain = 0.0f, sheet = 0.0f; bool on = true; };

inline double hash(int a, int64_t b, int c) { return double(pw_hash(glm::ivec3(a * 7 + 3, int(b % 100003), c * 13 + 1))); }

// `seconds`: the wall clock (UTC) x kRate. `pole`: the axis' north end. `clear`: the cloud coverage of a clear day.
inline State state_at(double seconds, const glm::dvec3& pole, float clear, const glm::dquat& eye, const Site& site) {
    constexpr double kTau = 6.283185307179586;
    State s{};
    const glm::vec3 axis = glm::normalize(glm::vec3(pole));
    const auto turned = [&](double rate) { return float(std::remainder(seconds * rate, kTau)); };
    // (read at a place turned back: the pattern goes on. East in the middle latitudes, west in the tropics)
    const float a = turned(1.0 / 2.1e6), b = turned(1.0 / 3.3e6 + 1.0 / 1.9e7);
    s.turn = glm::vec4(turned(-1.5e-6), turned(0.7e-6), 1.9f * std::sin(a), 1.9f * std::cos(b));
    s.pole = glm::vec4(axis, clear);
    s.site = glm::vec4(glm::normalize(glm::vec3(site.way)), site.coverage);
    s.site_sky = glm::vec4(site.rain, site.sheet, site.on ? 1.0f : 0.0f, 0.0f);
    s.eye = glm::vec4(float(eye.x), float(eye.y), float(eye.z), float(eye.w));
    const glm::dvec3 up = glm::normalize(pole);
    const glm::dvec3 x = glm::normalize(std::abs(up.y) < 0.9 ? glm::cross(up, glm::dvec3(0, 1, 0)) : glm::cross(up, glm::dvec3(1, 0, 0)));
    const glm::dvec3 y = glm::cross(up, x);
    for (int i = 0; i < kStorms - 1; ++i) {
        const bool tropical = i >= 14;
        const double life = 86400.0 * (tropical ? 9.0 : 5.0) * (0.8 + 0.4 * hash(i, 0, 9));
        const double q = seconds / life + hash(i, 0, 8);
        const int64_t born = int64_t(std::floor(q));
        const double age = q - std::floor(q);
        const float hemi = i % 2 ? -1.0f : 1.0f;
        double lat, lon = kTau * ((i / 2) / (tropical ? 3.0 : 7.0) + 0.11 * (hash(i, born, 1) - 0.5) + hash(i % 2, 0, 5) + (tropical ? hash(i, born, 6) : 0.0));
        float radius;
        if (tropical) { lat = 11.0 + 6.0 * hash(i, born, 2) + 9.0 * age * age; lon -= age * life * 5.0 / 6.1e6; radius = float(0.075 + 0.035 * hash(i, born, 3)); }
        else { lat = 40.0 + 14.0 * hash(i, born, 2) + 7.0 * age; lon += age * life * 11.0 / 4.0e6; radius = float(0.17 + 0.11 * hash(i, born, 3)); }
        lat = glm::radians(lat) * hemi;
        const glm::dvec3 at = up * std::sin(lat) + (x * std::cos(lon) + y * std::sin(lon)) * std::cos(lat);
        float strength = float(std::clamp(3.2 * std::min(age, 1.0 - age), 0.0, 1.0));
        strength *= tropical ? (hash(i, born, 4) < 0.6 ? 1.0f : 0.0f) : float(0.72 + 0.28 * hash(i, born, 4));
        s.storm_a[i] = glm::vec4(glm::vec3(at), radius);
        s.storm_b[i] = glm::vec4(strength, float(tropical ? kTau * (hash(i, born, 7) + hemi * age * 4.0) : -hemi * (1.9 - 0.7 * age) + 0.5 * (hash(i, born, 7) - 0.5)), hemi, tropical ? 1.0f : 0.0f);
    }
    // A closed sky at the site is a low of its own: the site lies in its arm, the centre stands poleward of it.
    const glm::vec3 S(s.site);
    const float hemi = glm::dot(S, axis) >= 0.0f ? 1.0f : -1.0f;
    const glm::vec3 pw = glm::normalize(axis * hemi - S * (glm::dot(S, axis) * hemi) + glm::vec3(1e-6f, 0, 0));
    const glm::vec3 C = glm::normalize(S + 0.085f * pw), e = glm::normalize(glm::cross(axis, C)), n = glm::cross(C, e);
    const float r = std::acos(glm::clamp(glm::dot(S, C), -1.0f, 1.0f)) / 0.17f, th = std::atan2(glm::dot(S, n), glm::dot(S, e));
    s.storm_a[kStorms - 1] = glm::vec4(C, 0.17f);
    s.site_sky.w = site.on ? glm::smoothstep(0.72f, 0.95f, site.cover) : 0.0f;
    s.storm_b[kStorms - 1] = glm::vec4(s.site_sky.w, th + hemi * 1.75f * std::log(r), hemi, 0.0f);
    return s;
}

// What the sky over a place (planet_sky) is on the ground there, in the weather's own amounts (VulkanEngine::Wx).
struct Felt { float cover = 0, overcast = 0, rain = 0, thunder = 0, wind = 0, snowfall = 0; };
inline Felt felt(const glm::vec4& sky, float sin_lat) {
    Felt f;
    f.cover = std::max(sky.x, 0.97f * glm::smoothstep(0.12f, 0.42f, sky.y));
    f.overcast = std::max(glm::smoothstep(0.60f, 0.88f, sky.x) * glm::mix(0.65f, 1.0f, sky.z), glm::smoothstep(0.12f, 0.42f, sky.y));
    const float wet = glm::smoothstep(0.32f, 0.92f, sky.y);
    const float cold = glm::smoothstep(0.80f, 0.90f, std::abs(sin_lat));      // (near the poles it is snow)
    f.rain = wet * (1.0f - cold); f.snowfall = wet * cold;
    f.thunder = glm::smoothstep(0.80f, 0.97f, sky.y) * (1.0f - cold);
    f.wind = std::min(1.0f, 0.12f + 0.25f * sky.x + 0.65f * sky.y);
    return f;
}

} // namespace vibe::planet_weather
