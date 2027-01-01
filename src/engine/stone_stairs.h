#pragma once
// A STONE STAIRCASE IN A HILLSIDE, SEEN FROM THE GROUND (2027-01-01; the castle's, from its car park down to the stone bridge:
// levels/city/places/castle_stairs, made by tools/castle/make_castle_stairs.py). The stones are a place package like any other. This is
// what the LAND has to know of them: the stairs' middle line with the steps' level on it (the package's `stair` marks), and from that
//   ground()    the land's height with the stairs let into it: under the steps it lies out of sight, outside the walls it comes no higher than
//               the wall can hold and runs back into the slope as it was;
//   distance()  how far a point is from the walls' outer face: what grows keeps off by it.
// It is laid on the STORED heights after the baseline is taken (places/world.cpp), like the castle's island and the car park's terrace: the
// shader, the physics, the plants and the bakes all have it as a difference.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::stone_stairs {

struct Mark { float x, y, z, half; };      // home coordinates; half: to the walls' outer face

constexpr float kWall = 0.50f;             // a wall's thickness
constexpr float kUnder = 0.50f;            // the land lies so far under the steps' level (its close relief stays under them)
constexpr float kHold = 0.34f;             // the land against a wall's outer face: at most so far over the steps' level (the coping: 0.7 m over it)
constexpr float kCut = 0.50f, kFill = 0.60f;      // the slopes it runs back into the hill with, up and down
constexpr float kReach = 7.0f;             // beyond this from the walls the land is as it was

struct Run {
    std::vector<Mark> m;
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0;      // round the marks, kReach and the half width added
    bool empty() const { return m.size() < 2; }
    bool around(float x, float z) const { return !empty() && x > x0 && x < x1 && z > z0 && z < z1; }
};

// The `stair <x> <y> <z> <half>` lines of a package's sidecar, its place at (ax, ay, az).
inline Run read(std::string_view text, float ax, float ay, float az) {
    Run r;
    for (size_t a = 0; a < text.size();) {
        size_t e = text.find('\n', a);
        if (e == std::string_view::npos) e = text.size();
        const std::string line(text.substr(a, e - a));
        a = e + 1;
        Mark k{};
        if (std::sscanf(line.c_str(), "stair %f %f %f %f", &k.x, &k.y, &k.z, &k.half) == 4) r.m.push_back({ k.x + ax, k.y + ay, k.z + az, k.half });
    }
    if (r.m.empty()) return r;
    r.x0 = r.x1 = r.m[0].x; r.z0 = r.z1 = r.m[0].z;
    for (const Mark& k : r.m) {
        const float w = k.half + kReach;
        r.x0 = std::min(r.x0, k.x - w); r.x1 = std::max(r.x1, k.x + w); r.z0 = std::min(r.z0, k.z - w); r.z1 = std::max(r.z1, k.z + w);
    }
    return r;
}

struct At { float out, y; };      // metres outside the walls (negative: between them, or in them); the steps' level beside it

inline At nearest(const Run& r, float x, float z) {
    At best{ 1e9f, 0.0f };
    for (size_t i = 0; i + 1 < r.m.size(); ++i) {
        const Mark &a = r.m[i], &b = r.m[i + 1];
        const float dx = b.x - a.x, dz = b.z - a.z, l2 = std::max(dx * dx + dz * dz, 1e-6f);
        const float t = std::clamp(((x - a.x) * dx + (z - a.z) * dz) / l2, 0.0f, 1.0f);
        const float out = std::hypot(x - a.x - t * dx, z - a.z - t * dz) - (a.half + t * (b.half - a.half));
        if (out < best.out) best = { out, a.y + t * (b.y - a.y) };
    }
    return best;
}

inline float distance(const Run& r, float x, float z) { return r.around(x, z) ? nearest(r, x, z).out : 1e9f; }

// The land's height there: h as it was.
inline float ground(const Run& r, float h, float x, float z) {
    if (!r.around(x, z)) return h;
    const At p = nearest(r, x, z);
    if (p.out > kReach) return h;
    const float o = std::max(p.out, 0.0f);
    const float side = std::clamp(h, p.y - kUnder - kFill * o, p.y + kHold + kCut * o);
    const float k = std::clamp((p.out + kWall) / kWall, 0.0f, 1.0f);      // (the change lies inside the wall)
    return p.out >= 0.0f ? side : (p.y - kUnder) * (1.0f - k) + side * k;
}

}  // namespace vibe::stone_stairs
