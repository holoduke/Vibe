#pragma once
// ONE FOOT TO A TREAD (2026-12-28; no engine types; tests/anim/test_footholds.cpp; who uses it: footholds_layer.cpp)
//
// The owner: "stepping in airplane. People skip stairs". A walk's step is as long as its pace asks for: over treads of .31 m it
// came down now on an edge, now two further on. Whoever knows the places for the feet - the treads of a stair, the step and the
// floor of a bus - gives them here, in the order they are reached, and everything else follows from WHERE THE BODY IS between
// them (u: 2.5 = half way from the third to the fourth): which foot stands on which place, how far the other one is on its way
// two places on, the heel that comes up before it leaves, and how high the hips can be with both legs reaching. No clock of its
// own: slower is slower, and standing still is standing on two treads.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::anim {

struct Footholds {
    static constexpr int kMax = 16;
    int n = 0;                       // 0: none, an ordinary walk
    glm::vec3 at[kMax]{};            // world: the middle of each place, in the order they are reached
    glm::vec2 way{0.f, -1.f};        // (x, z), unit: the way they are walked
    float u = 0.f;                   // the body, in places
    float arms = 0.f;                // radians the arms swing with the legs, the right one with the left leg; 0: whoever has them keeps them
    float down = .62f;               // a foot is down from this much before the body is over it to as much after (a walk; less: a run, below .5 with a leap)

    void add(glm::vec3 p) { if (n < kMax) at[n++] = p; }
    // (before the first and after the last: on, level, at the same distance)
    glm::vec3 place(int k) const {
        if (k >= 0 && k < n) return at[k];
        const int e = k < 0 ? 0 : n - 1, o = k < 0 ? 1 : n - 2;
        const float gap = glm::length(glm::vec2(at[e].x - at[o].x, at[e].z - at[o].z)) * float(k - e);
        return at[e] + glm::vec3(way.x * gap, 0.f, way.y * gap);
    }
    glm::vec3 between(float v) const {
        const float f = std::floor(v);
        return glm::mix(place(int(f)), place(int(f) + 1), v - f);
    }
    // u of a body at `p`: along the way only.
    float where(glm::vec3 p) const {
        const auto along = [&](glm::vec3 q) { return (q.x - at[0].x) * way.x + (q.z - at[0].z) * way.y; };
        const float s = along(p);
        int k = 0;
        while (k < n - 2 && along(at[k + 1]) < s) ++k;
        const float a = along(at[k]), b = along(at[k + 1]);
        return float(k) + (s - a) / std::max(b - a, 1e-3f);
    }
};

namespace footholds {

constexpr float kDown = .62f;        // Footholds::down of a walk
constexpr float kFrom = -(2.f - kDown), kPast = 1.f - kDown;      // from this u on (and to n + this) it has a say

inline float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }

struct Leg { float ankle = .09f, ball = .13f, length = .84f, hip = .92f; };      // the ankle over the sole, the ball before the ankle, hip to ankle, the hip over the floor standing

struct Foot {
    glm::vec3 ball{0.f};             // world: the ball of the foot, on the sole
    float heel = 0.f;                // radians the heel is up, about the ball
    float w = 0.f;                   // 0: it is still (or again) the walk's own
    float swing = -1.f;              // 0 .. 1 on its way, -1 standing
    bool entering = false;           // it comes from the walk: from wherever that has it
};

// Which place the foot of `odd` last left or stands on.
inline int stands(int odd, float u, float down = kDown) { return odd + 2 * int(std::floor((u - float(odd) + down) * .5f)); }

// `out`: metres to the right of the line (a left foot's are below 0). `from`: where an entering foot was when it left.
inline Foot foot(const Footholds& f, int odd, float u, float out, const Leg& leg, const glm::vec3* from = nullptr) {
    const float down = f.down, swing = 2.f - 2.f * down;
    const int k = stands(odd, u, down);
    const float r = u - float(k);
    const auto has = [&](int q) { return q >= 0 && q < f.n ? 1.f : 0.f; };
    const glm::vec3 side(-f.way.y * out, 0.f, f.way.x * out), ahead(f.way.x, 0.f, f.way.y);
    // (the middle of the foot on the middle of the place)
    const auto ball = [&](int q) { return f.place(q) + side + ahead * (leg.ball * .5f); };
    const float rise = f.place(k + 2).y - f.place(k).y, came = f.place(k).y - f.place(k - 2).y;
    // (down a stair the ball comes first and the heel after it; the heel leaves early, the more so under a high step)
    const auto lands = [](float dy) { return dy < 0.f ? std::min(.55f, -dy * 1.25f) : .05f; };
    const auto leaves = [](float dy) { return .50f + std::clamp(dy, 0.f, .5f) * .7f; };
    Foot o;
    if (r <= down) {
        o.ball = ball(k);
        o.w = has(k);
        o.heel = lands(came) * (1.f - smooth((r + down) / .24f)) + leaves(rise) * smooth((r - .32f * down) / (.68f * down));
        return o;
    }
    const float s = (r - down) / swing;
    o.swing = s;
    o.entering = has(k) == 0.f && has(k + 2) > 0.f;
    const glm::vec3 a = o.entering && from ? *from : ball(k), b = ball(k + 2);
    // Up: straight up off the place first, over the edge and forward.
    const float dy = std::abs(b.y - a.y), arc = std::sin(3.14159265f * s);
    if (rise >= 0.f) {
        o.ball = glm::mix(a, b, smooth((s - .16f) / .84f));
        o.ball.y = a.y + dy * smooth(s / (down < .55f ? .68f : .52f)) * (b.y >= a.y ? 1.f : -1.f) + (.055f + .05f * std::min(dy, .4f)) * arc;
    } else {      // down: low along the stair's own slope (no knee drawn up for it); off a high step out over its edge first
        const float t = smooth(s / .90f), high = down < .55f ? 0.f : smooth((dy - .40f) / .12f), bump = std::max(f.place(k + 1).y - .5f * (a.y + b.y), 0.f);
        const glm::vec3 slope = glm::mix(a, b, t) + glm::vec3(0.f, 4.f * bump * t * (1.f - t) + (.055f + .12f * std::min(dy, .4f)) * arc, 0.f);
        glm::vec3 edge = glm::mix(b, a, smooth((.84f - s) / .84f));
        edge.y = b.y + dy * smooth((1.f - s) / .52f) + (.055f + .05f * std::min(dy, .4f)) * arc;
        o.ball = glm::mix(slope, edge, high);
    }
    o.heel = glm::mix(leaves(rise), lands(rise), smooth(s * 1.25f)) - .10f * std::sin(3.14159265f * s);
    o.w = glm::mix(has(k), has(k + 2), smooth(s));
    return o;
}

inline glm::vec3 ankle(const Footholds& f, const Foot& t, const Leg& leg) {
    const float c = std::cos(t.heel), s = std::sin(t.heel);
    const glm::vec3 ahead(f.way.x, 0.f, f.way.y), up(0.f, 1.f, 0.f);
    return t.ball - (ahead * c - up * s) * leg.ball + (up * c + ahead * s) * leg.ankle;
}

// The hip joints' height in the world: as standing on the line between the places, but no higher than the legs that stand reach -
// so the body goes up over the leading foot and not before it, and is let down on the bent leg behind. The mean over a third of a
// step either side: the hips have a weight.
inline float hips(const Footholds& f, float u, const Leg& leg) {
    const float reach = leg.length * .975f;
    constexpr int kHalf = 4, kEver = 2;      // (the mean of the lowest within kEver samples: a leg that reaches at its shortest moment)
    constexpr float kEach = .08f;
    float most[2 * (kHalf + kEver) + 1];
    for (int i = -kHalf - kEver; i <= kHalf + kEver; ++i) {
        const float v = u + kEach * float(i);
        const glm::vec3 body = f.between(v);
        float h = body.y + leg.hip;
        for (int odd = 0; odd < 2; ++odd) {
            const int k = stands(odd, v, f.down);
            for (const int q : {k, k + 2}) {      // (the one it stands on, and the one it is about to)
                const float rq = v - float(q);
                const float off = std::abs(rq) - f.down;      // (up in the air: the less it asks the longer that lasts - never at once)
                if (off > .30f) continue;
                const Foot t = foot(f, odd, float(q) + std::clamp(rq, -f.down + 1e-3f, f.down - 1e-3f), 0.f, leg);
                const glm::vec3 a = ankle(f, t, leg);
                const float d = (a.x - body.x) * f.way.x + (a.z - body.z) * f.way.y;
                h = std::min(h, a.y + std::sqrt(std::max(reach * reach - d * d, .04f)) + 2.2f * std::max(off, 0.f));
            }
        }
        most[i + kHalf + kEver] = h;
    }
    float sum = 0.f;
    for (int i = 0; i <= 2 * kHalf; ++i) sum += *std::min_element(most + i, most + i + 2 * kEver + 1);
    return sum / float(2 * kHalf + 1);
}

}  // namespace footholds
}  // namespace vibe::anim
