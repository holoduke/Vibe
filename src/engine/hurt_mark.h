#pragma once
// WHERE A SHOT THAT HIT YOU CAME FROM, on the screen (2027-01-01, the owner: "continue improving shootout animations and
// effects"). Alone in the world a hit showed in the health bar's corner only. Plain numbers, no engine (tests/test_hurt_mark.cpp,
// tag [hurt]); ui_gamehud.cpp draws them: a blade on a ring round the middle of the picture, toward who fired, and the picture's
// edge on that side flushing red. A mark keeps the place in the world: turn toward it and it goes up to the top of the ring.
#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace vibe::hurt_mark {

constexpr int   kMarks = 4;
constexpr float kLife = 1.8f, kHold = 0.5f;      // s: how long one is seen, how long at full strength
constexpr float kSame = 0.90f;                   // (cosine) nearer than 26 degrees to one that is seen: the same gun, its mark anew

struct Mark { glm::vec3 from{ 0.0f }; float age = kLife; };      // from: toward who fired, level, unit
struct Ring { Mark m[kMarks]; };

inline float strength(float age) {
    if (age < 0.0f || age >= kLife) return 0.0f;
    const float u = std::clamp((age - kHold) / (kLife - kHold), 0.0f, 1.0f);
    return (1.0f - u) * (1.0f - u);
}

// A hit by something that travelled along `travel`. Straight up or down: no side to show.
inline void add(Ring& r, glm::vec3 travel) {
    glm::vec3 f(-travel.x, 0.0f, -travel.z);
    const float l = glm::length(f);
    if (!(l > 1e-3f)) return;
    f /= l;
    Mark* at = &r.m[0];
    for (Mark& k : r.m) {
        if (k.age < kLife && glm::dot(k.from, f) > kSame) { at = &k; break; }
        if (k.age > at->age) at = &k;              // (else the oldest)
    }
    at->from = f; at->age = 0.0f;
}
inline void step(Ring& r, float dt) { for (Mark& k : r.m) k.age = std::min(kLife, k.age + std::max(0.0f, dt)); }

// Where on the ring: 0 at the top (ahead), a quarter turn to the right, half a turn behind.
inline float bearing(glm::vec3 from, glm::vec3 fwd) {
    const glm::vec2 f(fwd.x, fwd.z), d(from.x, from.z);
    if (glm::length(f) < 1e-4f || glm::length(d) < 1e-4f) return 0.0f;
    return std::atan2(f.x * d.y - f.y * d.x, glm::dot(f, d));
}

// How red each edge of the picture is for a mark at `bearing`: left, right, top, bottom, 0 .. 1.
inline glm::vec4 edges(float b) {
    const float s = std::sin(b), c = std::cos(b), base = 0.25f;
    auto w = [&](float v) { return base + (1.0f - base) * std::max(0.0f, v); };
    return { w(-s), w(s), w(c), w(-c) };
}

}  // namespace vibe::hurt_mark
