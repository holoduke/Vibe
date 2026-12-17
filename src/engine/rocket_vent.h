#pragma once
#include "engine/smoke_volume.h"

namespace vibe::rocket_vent {

// Two adjacent ports in the 36-slot band on the 9 m barrel (make_rocket.py).
// Keep the source just outside the cladding and throw cold vapour sideways.
constexpr float kRing = 62.0f - 1.35f;
inline smokevol::Source port(glm::vec3 base, int i, float t, float rate) {
    const float a = glm::radians(25.0f + 10.0f * i);
    const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
    const float flow = 1.0f + 0.14f * std::sin(1.37f * t + 2.4f * i) + 0.08f * std::sin(3.2f * t + i);
    smokevol::Source q;
    q.kind = smokevol::KEngine;
    q.centre = q.patch = base + glm::vec3(0, kRing, 0) + radial * 4.74f;
    q.radius = 0.31f;
    q.smoke = (i ? 0.36f : 0.56f) * flow * rate;
    q.throw_vel = radial * (4.8f * flow) - glm::vec3(0, 0.85f, 0);
    return q;
}

// Bleed continuously at rest, open a little further during preparation,
// then close the valves as the main engines take over.
inline float flow_rate(int stage, float countdown) {
    if (stage == 0) return 1.0f;
    if (stage != 1) return 0.0f;
    return (1.0f + 0.30f * glm::smoothstep(0.0f, 5.0f, 10.0f - countdown))
         * glm::smoothstep(0.0f, 2.0f, countdown);
}

// Called after the vehicle feed. Never move a grid that is already in use.
// A few seconds with empty sources let the last puff drift off after liftoff.
inline bool feed(smokevol::Inputs& sv, glm::vec3 base, float pad_y, glm::vec3 wind,
                 float t, float rate, bool tail) {
    if (!sv.volume || sv.on || (rate <= 0.0f && !tail)) return false;
    const auto a = port(base, 0, t, rate), b = port(base, 1, t, rate);
    const glm::vec3 centre = (a.patch + b.patch) * 0.5f;
    const glm::vec3 axis = glm::normalize(centre - base - glm::vec3(0, kRing, 0));
    const glm::vec3 drift = glm::vec3(wind.x, 0, wind.z) / std::max(1.0f, glm::length(wind) / 8.0f);
    sv.on = true;
    sv.focus = centre + axis * 1.6f + drift * 0.22f;
    sv.focus_outer = centre + drift * 1.25f;
    sv.focus_field = centre + drift * 3.0f;
    sv.car = centre;
    sv.floor_y = centre.y - 2.0f; // grid origin follows the outlets
    sv.floor_n = {0, 1, 0};
    sv.floor_d = pad_y;            // the actual solid floor stays below the pad
    sv.src.clear();
    if (rate > 0) { sv.src.push_back(a); sv.src.push_back(b); }
    sv.wheels = int(sv.src.size()); // primary grid sources, non-wheel kind
    sv.boxes.clear();
    if (rate > 0) {
        // Inscribed faces stop a headwind driving vapour through the barrel.
        for (int i = 0; i != 3; ++i) {
            const float angle = glm::radians(30.0f + 60.0f * i);
            smokevol::Box hull;
            hull.c = base + glm::vec3(0, 31, 0);
            hull.x = {std::cos(angle), 0, std::sin(angle)};
            hull.z = {-hull.x.z, 0, hull.x.x};
            hull.half = {3.88f, 31.0f, 2.24f};
            sv.boxes.push_back(hull);
        }
    }
    return true;
}
} // namespace vibe::rocket_vent
