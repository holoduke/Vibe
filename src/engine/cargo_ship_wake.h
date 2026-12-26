#pragma once
// The cargo ship's wake for the scene block (shaders/ship_wake.glsl says what is made of it): her track behind her, asked of her own way
// (engine/cargo_ship.h pose) - so it is right wherever one comes upon her, and nothing is kept.
#include "engine/cargo_ship.h"
#include "../../shaders/ship_wake.glsl"

namespace vibe::cargo_ship::wake {

constexpr int kVec4 = SH_TRACK + SH_POINTS;
struct Wake { glm::vec4 v[kVec4]{}; bool on() const { return v[0].x > 0.0f; } };

inline Wake make(float clock, glm::vec2 place) {
    Wake w;
    const Pose now = pose(clock, 0.0f);
    const float U = now.speed;
    if (U < 0.8f) return w;
    int n = 0; float behind = 0.0f;
    glm::vec2 last(0.0f), lo(1e9f), hi(-1e9f);
    const auto add = [&](glm::vec2 p, float white) {
        if (n) behind += glm::distance(p, last);
        w.v[SH_TRACK + n++] = glm::vec4(p, behind, white); last = p;
        const float r = 34.0f + 0.40f * std::min(behind, 620.0f);
        lo = glm::min(lo, p - r); hi = glm::max(hi, p + r);
    };
    const auto point = [&](const Pose& p, float x) { return place + glm::vec2(p.at.x, p.at.z) + x * glm::vec2(std::cos(p.heading), std::sin(p.heading)); };
    const auto white = [](float speed) { return std::clamp((speed - 0.6f) / 4.5f, 0.0f, 1.0f); };
    add(point(now, SH_HALF), white(U)); add(point(now, 0.0f), white(U)); add(point(now, -SH_HALF), white(U));
    for (float back = 0.5f; back < 170.0f && n < SH_POINTS; back += 0.5f) {
        const Pose q = pose(clock - back, 0.0f);
        const glm::vec2 p = point(q, -SH_HALF);
        const bool end = q.speed < 0.7f;
        if (glm::distance(p, last) >= 46.0f || (end && glm::distance(p, last) > 4.0f)) add(p, end ? 0.0f : white(q.speed));
        if (end) break;
    }
    w.v[SH_TRACK + n - 1].w = 0.0f;
    w.v[0] = glm::vec4(std::min(U * U / 49.0f, 1.3f) * std::clamp((U - 0.8f) / 1.2f, 0.0f, 1.0f), U, 9.81f / (U * U), float(n));
    w.v[1] = glm::vec4(lo, hi);
    return w;
}
// How high her waves stand at `p` (world x, z).
inline float height(const Wake& w, glm::vec2 p) {
    if (!sh_on(w.v, p)) return 0.0f;
    glm::vec2 slope;
    return sh_waves(w.v, p, sh_pick(w.v, p), 0.0f, slope);
}

} // namespace vibe::cargo_ship::wake
