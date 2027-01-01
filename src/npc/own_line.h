#pragma once
// EVERYBODY HIS OWN LINE (2026-12-26, the owner: "more natural walking and path following").
//
// The navmesh and a site's nodes give everybody the same way: the same straight line from corner to corner, the same
// arc round each. Measured on the plaza (tools/perf/walk_report.py): 87 % of all the walking went within 12 cm of the
// very line somebody else walked, ruler-straight, and people who met on it had to dodge each other every few metres. Now the
// curve that walk_path.h builds is moved sideways, for each walker by his own measure:
//   SIDE    a step to the right of the middle for most, on it or a little left of it for some: two streams of people
//           pass each other without anybody dodging. The people of one party get places beside each other.
//   SWAY    nobody walks a ruled line: two slow waves of his own, 10 cm, never more than some 4 degrees off his way.
//   CORNERS cut by one, walked round wide by another (Params::wide), and
//   PACE    a few per cent quicker or slower than the next one (pace()).
// Nowhere further than the ground lets him: `walkable` is asked every metre or so, from the common line out to his; where
// it says no he comes in, in good time and at a slant, as one does for a lamp post. It begins where he is and ends where
// the way ends. No mesh there to ask (a far site): the common line, as before.
// Numbers only: tests/test_walk_path.cpp [ownline]. A plan costs a few dozen mesh rays more, once; following it nothing.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "npc/walk_path.h"

namespace vibe::npc::walkpath {

constexpr float kWall = 0.35f;            // m from the edge of where one can walk that his own line keeps

struct OwnLine {
    float side = 0.0f;                  // m to the right of the common line
    float sway = 0.0f, phase = 0.0f;    // m; where in his waves he is
};

inline uint32_t mix32(uint32_t h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }
inline float share(uint32_t who, uint32_t salt) { return float(mix32(who * 2654435761u + salt * 40503u) & 0xffffu) / 65535.0f; }

// Whose line: `who` a person's number, `when` something that changes every few minutes (nobody keeps one line all
// day), `row` his place in a party that walks together (-1: by himself; then `who` is its leader's number).
inline OwnLine own_line(uint32_t who, uint32_t when, int row = -1) {
    OwnLine o;
    const float a = share(who, when * 8u + 1u), b = share(who, when * 8u + 2u);
    o.side = -0.15f + 0.55f * (a + b);                          // (-0.15 .. 0.95, most about 0.4)
    if (row >= 0) o.side = 0.35f + (float(row % 3) - 1.0f) * 0.75f;
    o.sway = 0.07f + 0.06f * share(who, 3u);
    o.phase = 6.2831853f * share(who, when * 8u + 4u);
    return o;
}
// How wide he takes his corners (Params::wide) and how fast he goes, of the pace his way of walking has.
inline float corner_of(uint32_t who) { return 0.8f + 0.9f * share(who, 5u); }
inline float pace_of(uint32_t who) { return 0.94f + 0.12f * share(who, 6u); }
// How quickly he gets up to it (walk_path.h setting_off): the recorded people took 0.6 to 1.6 s.
inline float brisk_of(uint32_t who) { return 0.82f + 0.46f * share(who, 7u); }

// Move plan P on to his line. `most` (optional): the furthest from the common line allowed at a place (a zebra).
inline void apply(Plan& P, const OwnLine& o, const Walkable& ok, const std::function<float(glm::vec3)>& most = {}) {
    const size_t n = P.pts.size();
    if (n < 3 || P.len < 1.5f) return;
    static thread_local std::vector<glm::vec2> right;
    static thread_local std::vector<float> d, cap;
    right.assign(n, glm::vec2(0.0f)); d.assign(n, 0.0f); cap.assign(n, 2.0f);
    const float fade_a = std::clamp(10.0f * std::abs(o.side), 2.0f, std::max(2.0f, 0.45f * P.len)), fade_b = P.stop_end ? fade_a : 0.0f;
    auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = xz(P.pts[i > 0 ? i - 1 : 0].p), b = xz(P.pts[i].p), c = xz(P.pts[std::min(i + 1, n - 1)].p);
        const glm::vec2 t = c - a;
        const float lt = glm::length(t);
        if (lt < 1e-4f) { cap[i] = 0.0f; continue; }
        right[i] = glm::vec2(-t.y, t.x) / lt;
        const float s = P.pts[i].s;
        d[i] = (o.side + o.sway * (std::sin(s * 0.45f + o.phase) + 0.8f * std::sin(s * 0.21f + 2.3f * o.phase)))
             * ease(s / fade_a) * (fade_b > 0.0f ? ease((P.len - s) / fade_b) : 1.0f);
        // (toward the middle of a bend no further than half its radius: the curve would fold up)
        const glm::vec2 u = b - a, w = c - b;
        const float lu = glm::length(u), lw = glm::length(w);
        if (i > 0 && i + 1 < n && lu > 1e-4f && lw > 1e-4f) {
            const float turn = std::asin(std::clamp((u.x * w.y - u.y * w.x) / (lu * lw), -1.0f, 1.0f));       // (+: to the right)
            if (turn * d[i] > 0.0f) cap[i] = std::min(cap[i], 0.5f * 0.5f * (lu + lw) / std::max(std::abs(turn), 1e-3f));
        }
        if (most) cap[i] = std::min(cap[i], most(P.pts[i].p));
    }
    cap[0] = 0.0f; if (P.stop_end) cap[n - 1] = 0.0f;
    // the ground, every 0.9 m or so (and at every point of a bend)
    float asked = -1e9f;
    for (size_t i = 1; ok && i < n; ++i) {
        if (P.pts[i].s - asked < 0.9f && i + 1 < n) continue;
        asked = P.pts[i].s;
        const float want = std::clamp(d[i], -cap[i], cap[i]);
        if (std::abs(want) < 0.04f) continue;
        const glm::vec3 r(right[i].x, 0.0f, right[i].y);
        float good = 0.0f;
        // (kWall beyond it as well: nobody walks along a wall with his shoulder at it, and who has to step aside there has nowhere to
        //  go - in the shop's aisles somebody ended up in a shelf that way)
        for (float k : { 1.0f, 0.6f, 0.3f }) if (ok(P.pts[i].p, P.pts[i].p + r * (want * k + (want > 0.0f ? kWall : -kWall)))) { good = std::abs(want) * k; break; }
        // (and for the points up to the next one asked for)
        for (size_t j = i; j < n && P.pts[j].s - asked < 0.9f; ++j) cap[j] = std::min(cap[j], good + (good == std::abs(want) ? 0.05f : 0.0f));
    }
    // coming in and going out again at a slant (no more than 9 degrees), not at a step
    auto slant = [&] {
        for (size_t i = 1; i < n; ++i) cap[i] = std::min(cap[i], cap[i - 1] + 0.16f * (P.pts[i].s - P.pts[i - 1].s));
        for (size_t i = n - 1; i-- > 0;) cap[i] = std::min(cap[i], cap[i + 1] + 0.16f * (P.pts[i + 1].s - P.pts[i].s));
    };
    slant();
    auto place = [&](size_t i) { const float k = std::clamp(d[i], -cap[i], cap[i]); return P.pts[i].p + glm::vec3(right[i].x * k, 0.0f, right[i].y * k); };
    // from point to point along his line as well: what stands between two of the rays out (a post)
    if (ok) {
        bool again = false;
        size_t a = 0;
        for (size_t i = 1; i < n; ++i) {
            if (P.pts[i].s - P.pts[a].s < 0.9f && i + 1 < n) continue;
            if ((std::abs(d[a]) > 0.04f || std::abs(d[i]) > 0.04f) && !ok(place(a), place(i))) { for (size_t j = a; j <= i; ++j) cap[j] = 0.0f; again = true; }
            a = i;
        }
        if (again) slant();
    }
    static thread_local std::vector<glm::vec3> to;
    to.resize(n);
    for (size_t i = 0; i < n; ++i) to[i] = place(i);
    // his places, and the way measured anew (the marks are where they were, point for point)
    size_t m = 0;
    float s = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float was = P.pts[i].s;
        if (i) s += glm::distance(xz(to[i - 1]), xz(to[i]));
        while (m < P.corner_s.size() && P.corner_s[m] <= was + 1e-4f) P.corner_s[m++] = s;
        P.pts[i].p = to[i]; P.pts[i].s = s;
    }
    while (m < P.corner_s.size()) P.corner_s[m++] = s;
    P.len = s;
}

}  // namespace vibe::npc::walkpath
