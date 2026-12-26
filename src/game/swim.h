#pragma once
// IN THE WATER (2026-12-26): when the feet no longer reach, how fast he goes and how he floats, and up over an edge out of it.
// Numbers in, numbers out; the controller (player.cpp) and the loop (game_loop.cpp) use them. Tests: tests/test_swim.cpp [swim].
// The strokes are the animation's: anim/swim_pose.h.
//
// DIVING is the simple kind: Ctrl goes under and keeps him there; under water the way ahead is the view's, up or down; Space comes
// up, and let go he drifts up by himself. No breath to run out of. AT THE SURFACE the way ahead is level wherever he looks (seen from outside the camera
// always looks down on him: until 2026-12-26 that alone pushed him under).

#include "game/collision.h"
#include "game/vault.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <span>

namespace vibe::game::swim {

inline constexpr float kStart = 1.30f;         // m of water over the feet: they let go of the ground (the water at the shoulders)
inline constexpr float kSure = 1.52f;          // ... at once (he fell or jumped in)
inline constexpr float kStand = 1.12f;         // ... and they reach it again
inline constexpr float kFloatEye = 0.18f;      // m the eye floats over the water
inline constexpr float kCalm = 1.55f, kFast = 2.75f, kDive = 1.7f;      // m/s through the water: breast stroke, crawl, under it

// Afloat or on his feet. A wave that passes does not change it: it takes a quarter of a second.
struct Depth {
    bool  afloat = false;
    float held = 0.0f;
    bool update(bool open, float over_feet, float dt) {
        if (!open) { afloat = false; held = 0.0f; return false; }
        const bool want = afloat ? over_feet > kStand : over_feet > kStart;
        held = want != afloat ? held + dt : 0.0f;
        if (held > 0.25f || (!afloat && over_feet > kSure) || (afloat && over_feet < 0.75f)) { afloat = want; held = 0.0f; }
        return afloat;
    }
};

// How much slower the legs go through water this deep over the feet, 1 .. 0.25: at the shoulders about as fast as he will swim.
inline float wade_pace(float over_feet) { const float x = std::clamp((over_feet - 0.12f) / 1.15f, 0.0f, 1.0f); return 1.0f - 0.75f * x * (1.45f - 0.45f * x); }

// Up over an edge: hands on it, pressed up, a knee, standing.
struct Out {
    bool  active = false;
    int   seq = 0;
    glm::vec3 from{ 0.0f }, to{ 0.0f };      // the body's centre
    glm::vec3 edge{ 0.0f };                  // the point of the edge before him
    glm::vec2 dir{ 0.0f, -1.0f };
    float t = 0.0f, secs = 1.5f, rest = 0.0f, push = 0.0f;      // (push: how long he has swum against it)
    float u() const { return std::clamp(t / secs, 0.0f, 1.0f); }
    glm::vec3 centre(float at) const {
        auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        const float x = std::clamp(at / secs, 0.0f, 1.0f), up = ease((x - 0.06f) / 0.72f), in = ease((x - 0.40f) / 0.55f);
        return { glm::mix(from.x, to.x, in), glm::mix(from.y, to.y, up), glm::mix(from.z, to.z, in) };
    }
};

inline constexpr float kReach = 0.50f;                 // m from his front to the edge
inline constexpr float kLow = -0.35f, kHigh = 1.10f, kHighJump = 1.75f;   // the edge over the water: swum against, and with Space (a jetty at low water)

// The edge ahead (`dir`: unit, the way he means), if there is one he can get up on: a box's top or the ground, with room to stand on it.
inline bool find_edge(glm::vec3 pos, glm::vec3 half, float water_y, glm::vec2 dir, std::span<const collision::AABB> boxes, const VaultWorld* around, Out& out, float high = kHigh) {
    auto free_at = [&](glm::vec3 c, float shrink) {
        const collision::AABB me{ c - half + glm::vec3(shrink, 0.03f, shrink), c + half - glm::vec3(shrink, 0.0f, shrink) };
        for (const collision::AABB& b : boxes) if (collision::aabb_overlap(me, b)) return false;
        return true;
    };
    auto take = [&](float d, float top) {
        const glm::vec2 e = glm::vec2(pos.x, pos.z) + dir * d, s = e + dir * 0.40f;
        float floor = top;
        if (around && around->ground) { const float g = around->ground(around->user, s.x, s.y); if (g > top + 0.45f) return false; floor = std::max(floor, g); }
        const glm::vec3 to(s.x, floor + half.y + 0.01f, s.y);
        if (to.y < pos.y + 0.2f || !free_at(to, 0.05f)) return false;
        // (nothing over him on the way up: the column over the water where he is, above the edge)
        const collision::AABB column{ { pos.x - half.x + 0.08f, top + 0.05f, pos.z - half.z + 0.08f }, { pos.x + half.x - 0.08f, to.y + half.y, pos.z + half.z - 0.08f } };
        for (const collision::AABB& b : boxes) if (collision::aabb_overlap(column, b)) return false;
        out.from = pos; out.to = to; out.edge = glm::vec3(e.x, top, e.y); out.dir = dir; out.t = 0.0f;
        out.secs = 1.35f + 0.35f * std::clamp(top - water_y, 0.0f, 2.0f);
        return true;
    };
    const float reach = half.x + kReach;
    float best = 1e9f; Out found = out; bool any = false;
    for (const collision::AABB& b : boxes) {
        if (b.max.y < water_y + kLow || b.max.y > water_y + high) continue;
        // where the way ahead enters it, seen from above
        float t0 = 0.0f, t1 = reach;
        const float o[2] = { pos.x, pos.z }, lo[2] = { b.min.x, b.min.z }, hi[2] = { b.max.x, b.max.z };
        bool hit = true;
        for (int k = 0; k < 2 && hit; ++k) {
            const float dk = k ? dir.y : dir.x;
            if (std::abs(dk) < 1e-4f) { hit = o[k] > lo[k] && o[k] < hi[k]; continue; }
            float a = (lo[k] - o[k]) / dk, c = (hi[k] - o[k]) / dk;
            if (a > c) std::swap(a, c);
            t0 = std::max(t0, a); t1 = std::min(t1, c); hit = t0 <= t1;
        }
        if (hit && t0 < best && take(t0, b.max.y)) { best = t0; found = out; any = true; }
    }
    if (around && around->ground)
        for (float d = 0.25f; d <= reach && d < best; d += 0.08f) {
            const glm::vec2 q = glm::vec2(pos.x, pos.z) + dir * d;
            const float g = around->ground(around->user, q.x, q.y);
            if (g < water_y + kLow) continue;
            if (g <= water_y + high && take(d, g)) { found = out; any = true; }
            break;
        }
    if (any) { found.active = true; found.seq = out.seq + 1; out = found; }
    return any;
}

}  // namespace vibe::game::swim
