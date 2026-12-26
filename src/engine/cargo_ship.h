#pragma once
// THE MILITARY CARGO SHIP of Port Shoreside (2026-12-25), "Stannard" L 417: where she is, how she moves, what one walks on.
// Pure rules, no engine types beyond glm and the walker's box (tests/test_cargo_ship.cpp); the engine's side is
// vk_engine/vehicles/cargo_ship.cpp, the model tools/harbor/make_cargo_ship.py.
//   Her own frame: x to the bow, y up from the waterline, z to starboard. `heading`: the bow is at (cos, sin) of it in the world's (x, z).
//   HER ROUND (2026-12-26; the owner: "awkwardly moving, backwards"): twelve minutes, five rounds in the harbour's hour. She comes in from
//   the sea bow first and lies at the jetty with the bow to the west, eighty seconds; draws off astern, no further than the ramp's
//   jetty is long, swings round to starboard in the middle of the basin on her thrusters, and goes out through the heads the way she
//   looks; then a wide turn to port out at sea, and home. Speeds, turns and the room she has are in tests/test_cargo_ship.cpp.
#include "game/collision.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace vibe::cargo_ship {
using glm::vec3;
using glm::mat4;

constexpr float kHalfLength = 48.0f, kHalfBeam = 8.2f, kDraught = 4.6f;
constexpr vec3  kBerth{ 112.0f, -4.18f, -10.0f };       // amidships at the waterline, in the harbour's frame (quay top y 0): the bow's tip is at x 64, as the old feeder's was
constexpr float kPeriod = 720.0f;
constexpr float kRest0 = 115.0f, kRest1 = 195.0f;       // at the jetty
constexpr float kHornIn = 20.0f, kHornOut = 181.0f;     // she sounds her horn: coming up to the heads, before she casts off
// The jetty beside her (tools/harbor/harbor_kit.py ship_jetty): its top, and the edge the ramp comes down on.
constexpr float kJettyTop = -1.30f, kJettyEdge = 1.2f;
// The vehicle door in her port side with its ramp.
constexpr vec3  kHinge{ 10.0f, 2.6f, -7.92f };
constexpr float kRampLength = 3.74f, kRampHalf = 2.96f;

// How far the ramp is down at `s` seconds of the clock: 0 shut .. 1 lying on the jetty. 
inline float ramp_down(float s) {
    s = std::fmod(s, kPeriod);
    const auto e = [](float a, float b, float x) { const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); };
    return e(117.0f, 126.0f, s) * (1.0f - e(170.0f, 179.0f, s));
}
// The ramp's angle over the level (rad; 90 degrees shut), `sill` the hinge's height over the jetty's top.
inline float ramp_angle(float down, float sill) {
    const float rest = -std::asin(std::clamp((sill - 0.05f) / (kRampLength - 0.15f), -0.45f, 0.45f));
    return rest + (1.5707963f - rest) * (1.0f - down);
}
// WHERE SHE IS, every half second of her round: made once from the marks in the basin and the lines and the arc at sea.
struct Way {
    static constexpr int kPer = 2, kN = int(kPeriod) * kPer;
    std::vector<vec3> at = std::vector<vec3>(size_t(kN));      // x, z in the harbour's frame, the heading (whole turns taken out only at the end)
    float cruise = 0.0f;

    // The basin, from casting off: seconds, x, z, heading (180 west, 270 north, 390 to the south of east).
    struct Mark { float t, v[3]; };
    static constexpr Mark kMark[] = { { 0, { 112, -10, 180 } }, { 20, { 125, -13, 184 } }, { 40, { 137.5f, -22, 205 } }, { 60, { 142, -34, 238 } }, { 78, { 143.5f, -40.3f, 272 } },
        { 96, { 145, -42.6f, 305 } }, { 106, { 144.3f, -42.6f, 323 } }, { 122, { 140, -38.5f, 352 } }, { 138, { 142, -36.5f, 376 } }, { 152, { 150, -34.5f, 388 } }, { 166, { 165, -27, 390 } },
        { 182, { 188, -14.5f, 390 } }, { 196, { 215, 1, 390 } } };
    static constexpr int   kMarks = int(sizeof(kMark) / sizeof(kMark[0]));
    static constexpr float kSea0 = kRest1 + 196.0f, kSea1 = kPeriod + kRest0;      // when she is at sea
    static constexpr float kTurn = 195.0f, kPick = 0.05f, kSlow = 0.04f;           // m; m/s2 gathering way and losing it

    static float slope(int i, int c) {      // (no mark is overshot)
        if (i <= 0) return 0.0f;
        const auto d = [c](int k) { return (kMark[k + 1].v[c] - kMark[k].v[c]) / (kMark[k + 1].t - kMark[k].t); };
        if (i >= kMarks - 1) return d(kMarks - 2);
        const float a = d(i - 1), b = d(i);
        return a * b <= 0.0f ? 0.0f : 2.0f * a * b / (a + b);
    }
    static vec3 basin(float t) {
        int i = 0; while (i < kMarks - 2 && kMark[i + 1].t < t) ++i;
        const float l = kMark[i + 1].t - kMark[i].t, u = std::clamp((t - kMark[i].t) / l, 0.0f, 1.0f), u2 = u * u, u3 = u2 * u;
        vec3 r;
        for (int c = 0; c < 3; ++c) r[c] = (2 * u3 - 3 * u2 + 1) * kMark[i].v[c] + (u3 - 2 * u2 + u) * l * slope(i, c) + (3 * u2 - 2 * u3) * kMark[i + 1].v[c] + (u3 - u2) * l * slope(i + 1, c);
        r.z = glm::radians(r.z);
        return r;
    }
    Way() {
        const Mark& out = kMark[kMarks - 1];
        const float h = glm::radians(out.v[2] - 360.0f), c = std::cos(h), s = std::sin(h);
        const float leg = (kTurn * (1.0f + c) - (out.v[1] - kBerth.z)) / s, arc = kTurn * (h + 3.14159265f);      // (so far on that the turn ends in line with the berth)
        const glm::vec2 p0(out.v[0], out.v[1]), p1 = p0 + leg * glm::vec2(c, s), mid = p1 + kTurn * glm::vec2(s, -c);
        const float home = mid.x - kBerth.x, L = leg + arc + home, T = kSea1 - kSea0;
        const float v0 = glm::distance(p0, glm::vec2(kMark[kMarks - 2].v[0], kMark[kMarks - 2].v[1])) / (out.t - kMark[kMarks - 2].t);
        const auto need = [&](float v) { return (v - v0) / kPick + v / kSlow + (L - (v * v - v0 * v0) / (2 * kPick) - v * v / (2 * kSlow)) / v; };
        float lo = 4.0f, hi = 12.0f;
        for (int i = 0; i < 40; ++i) { const float m = 0.5f * (lo + hi); (need(m) > T ? lo : hi) = m; }
        cruise = hi;
        const float t1 = (cruise - v0) / kPick, t3 = T - cruise / kSlow, s1 = (cruise * cruise - v0 * v0) / (2 * kPick);
        const auto raw = [&](float t) -> vec3 {
            if (t <= kRest1 || t >= kSea1) return { kBerth.x, kBerth.z, glm::radians(180.0f) };
            if (t < kSea0) return basin(t - kRest1);
            t -= kSea0;
            const float d = t < t1 ? v0 * t + 0.5f * kPick * t * t : t < t3 ? s1 + (t - t1) * cruise : L - 0.5f * kSlow * (T - t) * (T - t);
            if (d < leg) return { p0.x + d * c, p0.y + d * s, h + 6.2831853f };
            if (d < leg + arc) { const float a = h - (d - leg) / kTurn; return { mid.x - kTurn * std::sin(a), mid.y + kTurn * std::cos(a), a + 6.2831853f }; }
            return { mid.x - (d - leg - arc), kBerth.z, glm::radians(180.0f) };
        };
        // eased: a hundred metres of ship begin and end nothing at once (at the jetty nothing is eased away)
        for (int i = 0; i < kN; ++i) {
            float t = float(i) / float(kPer); if (t < kRest0) t += kPeriod;
            const float wide = std::min(5.0f, 0.3f * std::max(std::min(t - kRest1, kSea1 - t), 0.0f));
            vec3 sum(0.0f); float w = 0.0f;
            for (int k = -10; k <= 10; ++k) { const float x = float(k) / 4.0f, g = std::exp(-0.5f * x * x); sum += g * raw(t + x * wide); w += g; }
            at[size_t(i)] = sum / w;
        }
    }
    // At `s` of the clock, through the half seconds without a corner; `d`: the change a second.
    vec3 read(float s, vec3* d) const {
        s = std::fmod(s, kPeriod); if (s < 0.0f) s += kPeriod;
        const float x = s * float(kPer); const int i = std::min(int(x), kN - 1); const float u = x - float(i);
        const vec3 a = at[size_t((i + kN - 1) % kN)], b = at[size_t(i)], c = at[size_t((i + 1) % kN)], e = at[size_t((i + 2) % kN)];
        const vec3 q1 = 0.5f * (c - a), q2 = a - 2.5f * b + 2.0f * c - 0.5f * e, q3 = 0.5f * (e - a) + 1.5f * (b - c);
        if (d) *d = float(kPer) * (q1 + u * (2.0f * q2 + 3.0f * u * q3));
        return b + u * (q1 + u * (q2 + u * q3));
    }
};
inline const Way& way() { static const Way w; return w; }

// Her place: `sea` the water's level in the harbour's frame at the berth. She heaves, rolls and pitches slowly, more of it outside, and
// leans out of a turn. `speed`: the way she makes ahead (m/s, astern under 0), `turn`: rad/s, to starboard over 0.
struct Pose { vec3 at; float heading, roll, pitch, speed, turn; glm::vec2 vel; };
inline Pose pose(float s, float sea) {
    vec3 d; const vec3 p = way().read(s, &d);
    const float out = std::clamp((p.x - 190.0f) / 260.0f, 0.0f, 1.0f), k = 0.05f + 0.95f * out * out * (3.0f - 2.0f * out), w = 6.2831853f / kPeriod;      // (whole numbers of swings in a round: no jump when the clock wraps)
    Pose q;
    q.heading = p.z; q.vel = { d.x, d.y }; q.turn = d.z; q.speed = d.x * std::cos(p.z) + d.y * std::sin(p.z);
    q.at = { p.x, sea + k * (0.22f * std::sin(w * 74.0f * s) + 0.12f * std::sin(w * 103.0f * s + 1.0f)), p.y };
    q.roll = k * (0.022f * std::sin(w * 65.0f * s + 0.6f) + 0.008f * std::sin(w * 48.0f * s)) - 0.16f * q.turn * std::max(q.speed, 0.0f);
    q.pitch = k * (0.0105f * std::sin(w * 89.0f * s) + 0.004f * std::sin(w * 121.0f * s + 2.0f));
    return q;
}
inline mat4 matrix(const Pose& p, vec3 place) {
    mat4 m = glm::translate(mat4(1.0f), place + p.at);
    m = glm::rotate(m, -p.heading, vec3(0, 1, 0));
    m = glm::rotate(m, p.roll, vec3(1, 0, 0));
    return glm::rotate(m, p.pitch, vec3(0, 0, 1));
}
// WALKING ON HER WHILE SHE LIES ACROSS THE WORLD'S AXES. The walker meets boxes that are straight with the axes, and hers are straight
// only with the bow to the west, as at the jetty. So while she is turned his step is taken as if she lay so: he, his speed and where he
// looks are turned about her middle by `by` (in the plane of x and z), and turned back after the step.
struct Turned {
    vec3 mid{ 0.0f }; float by = 0.0f, c = 1.0f, s = 0.0f;
    explicit Turned(const mat4& m) : mid(m[3]) {
        by = std::remainder(3.14159265f - std::atan2(m[0].z, m[0].x), 6.2831853f); c = std::cos(by); s = std::sin(by);
    }
    bool any() const { return std::abs(by) > 2e-4f; }
    vec3 dir(vec3 v, float to = 1.0f) const { return { c * v.x - to * s * v.z, v.y, to * s * v.x + c * v.z }; }
    vec3 point(vec3 p, float to = 1.0f) const { return mid + dir(p - mid, to); }
    // what else stands about him: the straight box round the turned one, cut first to `reach` round him (a quay turned whole would be everywhere)
    collision::AABB box(const collision::AABB& b, vec3 p, float reach) const {
        const vec3 lo(std::max(b.min.x, p.x - reach), b.min.y, std::max(b.min.z, p.z - reach)), hi(std::min(b.max.x, p.x + reach), b.max.y, std::min(b.max.z, p.z + reach));
        const vec3 h = 0.5f * (hi - lo), q = point(0.5f * (lo + hi)); const float x = std::abs(c) * h.x + std::abs(s) * h.z, z = std::abs(s) * h.x + std::abs(c) * h.z;
        collision::AABB r = b; r.min = { q.x - x, b.min.y, q.z - z }; r.max = { q.x + x, b.max.y, q.z + z };
        return r;
    }
};

// HER MODEL COMES AND GOES IN TWO BANKS (the streamed places' way): the ship herself, seen from far, and the fine things and
// fittings that are drawn close by only (a group "d<metres>_..." of at most kFineShow). `away`: metres from the eye to amidships.
constexpr float kFineShow = 200.0f;
struct Reach { float in, out; };
constexpr Reach kBank[2] = { { 2600.0f, 3100.0f }, { 420.0f, 620.0f } };
inline int  bank_of(float show_m) { return show_m > 0.0f && show_m <= kFineShow ? 1 : 0; }
inline bool bank_wanted(int bank, bool have, float away) { return away < (have ? kBank[bank].out : kBank[bank].in); }
// A group's draw distance by its name: "d<metres>_<name>.<material>"; 0 = always.
inline float show_of(const std::string& name) {
    return name.size() > 2 && name[0] == 'd' && name[1] >= '0' && name[1] <= '9' ? float(std::atoi(name.c_str() + 1)) : 0.0f;
}

struct Box { vec3 lo, hi; };
struct Lamp { bool room = true; vec3 at{ 0 }; float reach = 6, power = 1; vec3 col{ 1 }, dir{ 0, -1, 0 }; float cone = 0; };      // (room: burns by day too; cone: the spot's half angle in degrees, 0 all round)
struct Body {
    std::vector<Box> boxes;
    std::vector<Lamp> lamps;
    vec3 scan[2]{};             // the two radar scanners' pivots
};
inline bool read(std::istream& in, Body& b) {
    b = Body{};
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line); std::string w; s >> w;
        if (w == "box") { Box q; if (s >> q.lo.x >> q.lo.y >> q.lo.z >> q.hi.x >> q.hi.y >> q.hi.z) b.boxes.push_back(q); }
        else if (w == "lamp") {
            Lamp l; std::string kind, col;
            if (!(s >> kind >> l.at.x >> l.at.y >> l.at.z >> l.reach >> col >> l.power >> l.dir.x >> l.dir.y >> l.dir.z >> l.cone)) continue;
            l.room = kind == "room";
            l.col = col == "cool" ? vec3(0.86f, 0.95f, 1.0f) : col == "screen" ? vec3(0.35f, 0.80f, 0.85f) : vec3(1.0f, 0.86f, 0.66f);
            b.lamps.push_back(l);
        } else if (w == "pivot") { std::string n; vec3 p; if (s >> n >> p.x >> p.y >> p.z) b.scan[n == "scan2"] = p; }
    }
    return !b.boxes.empty();
}
inline bool read(const char* path, Body& b) { std::ifstream f(path); return f && read(f, b); }

// A box of hers in the world with her bow to the west (else see Turned), lifted as the ship's tilt lifts the deck under `feet` (world): the walker meets boxes that are
// straight with the axes, and at a degree of roll the deck's height is what he would notice.
inline float tilt_lift(const mat4& m, vec3 feet) {
    const vec3 l(glm::inverse(m) * glm::vec4(feet, 1.0f));
    return (m * glm::vec4(std::clamp(l.x, -kHalfLength, kHalfLength), 0.0f, std::clamp(l.z, -kHalfBeam - 5.0f, kHalfBeam), 1.0f)).y - m[3].y;
}
// How far the deck under `feet` went from `prev` to `now`. Measured from the ship, not from the world's origin: two kilometres
// out, a matrix times an inverse is a quarter of a millimetre off a step - a walker standing still crept three centimetres a second.
inline vec3 deck_move(const mat4& prev, const mat4& now, vec3 feet) {
    const vec3 l = glm::transpose(glm::mat3(prev)) * (feet - vec3(prev[3]));
    return (vec3(now[3]) - vec3(prev[3])) + (glm::mat3(now) - glm::mat3(prev)) * l;
}
inline collision::AABB world_box(const mat4& m, const Box& b, float lift) {
    const vec3 c(m[3]);
    return { { c.x - b.hi.x, c.y + b.lo.y + lift, c.z - b.hi.z }, { c.x - b.lo.x, c.y + b.hi.y + lift, c.z - b.lo.z } };
}
// The ramp as boxes of her frame: strips along its slope while it lies out, a wall in the door while it is up.
inline void ramp_boxes(float angle, std::vector<Box>& out) {
    if (angle > 1.0f) { out.push_back({ { kHinge.x - 3.0f, 2.6f, kHinge.z - 0.27f }, { kHinge.x + 3.0f, 6.4f, kHinge.z } }); return; }
    const int n = 12; const float c = std::cos(angle), s = std::sin(angle), d = kRampLength / float(n);
    for (int i = 0; i < n; ++i) {
        const float y = kHinge.y + s * d * (float(i) + 0.5f), z = kHinge.z - c * d * float(i);
        out.push_back({ { kHinge.x - kRampHalf, y - 0.22f, z - c * d }, { kHinge.x + kRampHalf, y, z } });
    }
}

} // namespace vibe::cargo_ship
