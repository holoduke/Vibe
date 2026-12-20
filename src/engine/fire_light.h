#pragma once

#include <glm/vec3.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::fire_light {

// Interpolate between random knots in simulation time. A large flame
// swells slowly while much shorter tongues brighten and collapse over it.
inline float noise(double seconds, double rate, uint32_t seed) {
    const double phase = std::max(0., seconds) * rate;
    const auto i = uint32_t(phase);
    const float u = float(phase - i);
    auto knot = [seed](uint32_t n) {
        uint32_t x = seed + n * 0x9e3779b9u;
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
        return float(x >> 8) * (1.f / 8388608.f) - 1.f;
    };
    const float a = knot(i);
    return a + (knot(i + 1) - a) * (u*u*(3.f - 2.f*u));
}

inline float flicker(double seconds, uint32_t seed) {
    return std::clamp(1.f + .25f * noise(seconds, 1.53, seed ^ 0xab71u)
                          + .26f * noise(seconds, 4.73, seed ^ 0x3e91u)
                          + .16f * noise(seconds, 9.81, seed ^ 0x517bu)
                          + .07f * noise(seconds, 16.7, seed ^ 0xdee3u), .48f, 1.58f);
}

// The flame is already restless in the fluid and particle simulations.
// Let their fuel supply follow the light with a smaller amplitude.
inline float fuel(double seconds, uint32_t seed) {
    return 1.f + .35f * (flicker(seconds, seed) - 1.f);
}

struct Light {
    glm::vec3 offset, colour;
    float reach, radius;
};

inline Light sample(double seconds, uint32_t seed, float strength, float night) {
    const float pulse = flicker(seconds, seed);
    const float scale = std::sqrt(std::max(0.f, strength));
    const float heat = pulse - 1.f;
    // Hotter bursts rise and turn more yellow. Keep the influence radius
    // stable so flicker never toggles a whole group of lights at the edge.
    const glm::vec3 tint(1.f, .38f + .17f * heat, .10f + .10f * heat);
    const glm::vec3 drift(.17f * noise(seconds, 3.7, seed ^ 0x98f1u),
                          .23f * heat, .17f * noise(seconds, 4.1, seed ^ 0x236au));
    const float power = (3.f + 7.5f * std::clamp(night, 0.f, 1.f)) * std::max(0.f, strength);
    // The luminous part of the plume widens with the fire. Use one size
    // for the reflected highlight and the shadow on nearby receivers.
    const float radius = std::min(.45f, scale * (.32f + .055f * heat));
    return {drift * scale, tint * (pulse * power), 5.f + 10.f * scale, radius};
}

// Centre of the hot gas left behind by a moving vent. In the vehicle's
// translating frame the gas moves with the relative wind. New fuel near
// the vent continuously replaces older, dimmer gas. Integrate both terms
// together so a turn keeps the previous direction briefly at any tick rate.
inline glm::vec3 advance_trail(glm::vec3 offset, glm::vec3 relative_wind, float dt) {
    constexpr float lifetime = .145f;
    relative_wind.y = 0.f;
    glm::vec3 target = relative_wind * lifetime;
    target *= 5.5f / std::max(5.5f, glm::length(target));
    return target + (offset - target) * std::exp(-std::max(0.f, dt) / lifetime);
}

// Combine the bay and cabin contributions into a single broad light.
// The share comes out of the parent lights in linear RGB, preserving
// each vent's colour and flicker without doubling power at speed.
struct Trail {
    float share;
    glm::vec3 centre{0.f}, colour{0.f};
    float weight = 0.f;

    explicit Trail(float separation) {
        const float u = std::clamp((separation - 1.f) / 2.4f, 0.f, 1.f);
        share = .32f * u*u*(3.f - 2.f*u);
    }

    void split(glm::vec3 pos, Light& source) {
        if (share <= 0.f) return;
        const glm::vec3 emitted = source.colour * share;
        source.colour -= emitted;
        colour += emitted;
        centre += (pos + source.offset) * emitted.r;
        weight += emitted.r;
    }

    Light light(glm::vec3 offset) const {
        return {offset + glm::vec3(0.f, .22f, 0.f), colour, 10.f, .54f};
    }
};

} // namespace vibe::fire_light
