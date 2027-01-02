#pragma once
#include "engine/smoke_volume.h"
#include <glm/gtc/matrix_access.hpp>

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
    q.radius = 0.5f;
    q.smoke = (i ? 2.6f : 4.0f) * flow * rate;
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

// The plume's own grid (smokevol::SteadyPlume): most of it under the outlets and down the wind, where the cold vapour goes.
constexpr float kUnder = 9.0f;
inline glm::vec3 drift(glm::vec3 wind) { return glm::vec3(wind.x, 0, wind.z) / std::max(1.0f, glm::length(wind) / 8.0f); }
inline glm::vec3 outlets(glm::vec3 base) {
    return (port(base, 0, 0, 0).patch + port(base, 1, 0, 0).patch) * 0.5f;
}
// Is any of that grid in the picture? Everything of the plume that is drawn is inside it.
inline bool in_view(const glm::mat4& vp, glm::vec3 base, glm::vec3 wind) {
    const glm::vec3 at = outlets(base);
    const glm::vec3 lo = smokevol::origin_world_outer(smokevol::origin_cell_outer(at + drift(wind) * 1.25f, at.y - kUnder)), e = smokevol::extent_outer();
    const glm::vec4 r0 = glm::row(vp, 0), r1 = glm::row(vp, 1), r3 = glm::row(vp, 3);
    for (const glm::vec4& p : { r3, r3 + r0, r3 - r0, r3 + r1, r3 - r1 }) {
        const glm::vec3 far_corner = lo + glm::vec3(p.x > 0 ? e.x : 0, p.y > 0 ? e.y : 0, p.z > 0 ? e.z : 0);
        if (glm::dot(glm::vec3(p), far_corner) + p.w < 0.0f) return false;
    }
    return true;
}

// Called after the vehicle feed. Never move a grid that is already in use.
// A few seconds with empty sources let the last puff drift off after liftoff.
inline bool feed(smokevol::Inputs& sv, glm::vec3 base, float pad_y, glm::vec3 wind,
                 float t, float rate, bool tail, bool seen = true, bool slow = false) {
    if (!sv.volume || sv.on || (rate <= 0.0f && !tail)) return false;
    const auto a = port(base, 0, t, rate), b = port(base, 1, t, rate);
    const glm::vec3 centre = outlets(base);
    sv.on = true;
    sv.plume.alone = true;        // (one grid for it: smokevol::SteadyPlume)
    sv.plume.rest = !seen;
    sv.plume.slow = slow;
    sv.plume.linger = 0.30f;      // (a fog of droplets lasts longer than a tyre's smoke ...
    sv.plume.weight = 0.5f;       //  ... and is colder than the air: it sinks as it goes)
    sv.focus = sv.focus_outer = sv.focus_field = centre + drift(wind) * 1.25f;
    sv.car = centre;
    sv.floor_y = centre.y - kUnder;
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
