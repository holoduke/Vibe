#pragma once
// THE SAILING YACHTS OFF THE COAST (2026-12-25; the owner: "add much more stuff everywhere to make world alive"): where each is, how she
// carries her sails, when she is out. Pure rules, no engine types (tests/test_sailing.cpp); drawn by vk_engine/places/yachts.cpp, the
// model tools/outdoor/make_yacht.py. Nothing is simulated: a yacht's place is a sum of the shared clock (anim_time_, that begins
// again every hour), so every machine has her in the same spot with nothing sent.
//   A ROUND is a ring of marks. No leg lies nearer than 60 degrees to where the wind comes from as a rule (kWind; it veers by 25 at the
//   most), so she never points into it: to get back up the wind she goes in zigzags and tacks. She sails each leg as fast as a boat does
//   on that course (kPolar), loses way in a tack, and is round in a whole part of the hour.
//   Her own frame: x to the bow, y up from the waterline, z to starboard.
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::sailing {
using glm::vec2;
using glm::vec3;
constexpr float kPi = 3.14159265f, kDeg = kPi / 180.0f;
constexpr vec2  kWind{ 0.9438f, 0.3306f };                 // the way the wind blows as a rule (x, z): environment.cpp water_wind_now
constexpr float kHalfLength = 6.3f, kHalfBeam = 1.95f, kDraught = 2.2f;
constexpr vec3  kMast{ 0.95f, 0.0f, 0.0f };                // what the boom turns about (make_yacht.py MAST)
constexpr vec3  kTack{ 5.72f, 1.52f, 0.0f }, kHead{ 1.02f, 15.9f, 0.0f };      // the forestay: what the jib turns about
constexpr vec3  kWheel{ -4.38f, 1.42f, 0.0f };
constexpr vec3  kHelm{ -5.02f, 1.10f, 0.0f }, kGuest{ -2.75f, 1.14f, -0.80f };      // the seats' tops: at the wheel, on the port bench
constexpr vec3  kMasthead{ 0.95f, 17.75f, 0.0f };
constexpr int   kSailing = 5, kAnchored = 2, kCount = kSailing + kAnchored;

// The cargo ship's way in and out (engine/cargo_ship.h) as far as the first mile with room round it: nobody sails here. Her turn further out: tests/test_cargo_ship.cpp.
constexpr vec2 kLane0{ 2150.0f, 4330.0f }, kLane1{ 2900.0f, 4590.0f };

inline float wrap(float a) { return std::remainder(a, 2.0f * kPi); }
inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline vec2  ahead(float yaw) { return { std::sin(yaw), -std::cos(yaw) }; }      // (yaw 0 north, as everybody's)
inline vec2  right(float yaw) { return { std::cos(yaw), std::sin(yaw) }; }
// How far off the wind she points, 0 (straight into it) .. pi; positive: the wind comes over port, so the sails are to starboard.
inline float off_wind(float yaw, vec2 blows) {
    const vec2 to = -blows, a = ahead(yaw), r = right(yaw);
    return -std::atan2(glm::dot(to, r), glm::dot(to, a));
}

// Her speed (m/s) by how far off the wind she sails, in the sea breeze: 5 to 7 knots; through the wind she carries her way.
inline float polar(float off) {
    constexpr float v[8] = { 1.5f, 1.7f, 2.6f, 3.1f, 3.4f, 3.4f, 3.0f, 2.6f };      // every 25.7 degrees
    const float x = std::clamp(std::abs(off) / kPi, 0.0f, 1.0f) * 7.0f; const int i = std::min(int(x), 6);
    return v[i] + (v[i + 1] - v[i]) * (x - float(i));
}

struct Point { vec2 at{}; float yaw = 0, turn = 0, speed = 0; };      // turn: rad/s, + to starboard
struct Round {
    struct Node { vec2 at; float yaw, t; };
    std::vector<Node> n;
    float period = 900.0f, shift = 0.0f, length = 0.0f, rate = 1.0f;      // rate: how much faster than kPolar she must go to be round in time
    static constexpr float kStep = 3.0f, kTurn = 30.0f;                   // m between nodes, the radius she turns on

    Round() = default;
    Round(const std::vector<vec2>& marks, float shift_) : shift(shift_) {
        // the ring with its corners rounded, in even steps
        std::vector<vec2> p; const size_t m = marks.size();
        for (size_t i = 0; i < m; ++i) {
            const vec2 a = marks[(i + m - 1) % m], b = marks[i], c = marks[(i + 1) % m], u = glm::normalize(b - a), w = glm::normalize(c - b);
            const float bend = std::acos(std::clamp(glm::dot(u, w), -1.0f, 1.0f)), cut = kTurn * std::tan(bend * 0.5f), s = u.x * w.y - u.y * w.x > 0 ? 1.0f : -1.0f;
            const vec2 p0 = b - u * cut, mid = p0 + s * kTurn * vec2(-u.y, u.x); const int k = std::max(2, int(bend * kTurn / kStep));
            for (int j = 0; j <= k; ++j) { const float q = s * bend * float(j) / float(k), cs = std::cos(q), sn = std::sin(q); const vec2 r = p0 - mid; p.push_back(mid + vec2(cs * r.x - sn * r.y, sn * r.x + cs * r.y)); }
        }
        std::vector<vec2> even; float carry = 0.0f; p.push_back(p.front());
        for (size_t i = 0; i + 1 < p.size(); ++i) length += glm::distance(p[i], p[i + 1]);
        const float step = length / std::round(length / kStep);      // (the ring closes in a whole step)
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            const float l = glm::distance(p[i], p[i + 1]); float s = carry;
            for (; s < l - 1e-3f; s += step) even.push_back(p[i] + (p[i + 1] - p[i]) * (s / l));
            carry = std::max(s - l, 0.0f);
        }
        while (glm::distance(even.back(), even.front()) < 0.5f * step) even.pop_back();
        // her heading eased (a boat does not turn in a corner of the reckoning), her speed by it, eased too
        const int N = int(even.size()); std::vector<float> v(size_t(N), 0.0f);
        n.resize(size_t(N) + 1);
        for (int i = 0; i < N; ++i) {
            const vec2 d = even[size_t((i + 4) % N)] - even[size_t((i + N - 4) % N)];
            n[size_t(i)] = { even[size_t(i)], std::atan2(d.x, -d.y), 0.0f };
        }
        std::vector<float> yaw(size_t(N), 0.0f);
        for (int i = 0; i < N; ++i) { const float y = n[size_t(i)].yaw; float sum = 0, w = 0; for (int k = -5; k <= 5; ++k) { const float g = 6.0f - std::abs(float(k)); sum += g * wrap(n[size_t((i + k + N) % N)].yaw - y); w += g; } yaw[size_t(i)] = wrap(y + sum / w); }
        for (int i = 0; i < N; ++i) n[size_t(i)].yaw = yaw[size_t(i)];
        for (int i = 0; i < N; ++i) { float sum = 0, w = 0; for (int k = -9; k <= 9; ++k) { const float g = 1.0f - std::abs(float(k)) / 10.0f; sum += g * polar(off_wind(n[size_t((i + k + N) % N)].yaw, kWind)); w += g; } v[size_t(i)] = sum / w; }
        float t = 0.0f;
        for (int i = 0; i < N; ++i) { n[size_t(i)].t = t; t += glm::distance(even[size_t(i)], even[size_t((i + 1) % N)]) / v[size_t(i)]; }
        n[size_t(N)] = { n[0].at, n[0].yaw, t };
        period = 3600.0f / std::max(1.0f, std::round(3600.0f / t)); rate = t / period;
        for (auto& q : n) q.t *= period / t;
    }
    Point at(float clock) const {
        float t = std::fmod(clock + shift, period); if (t < 0) t += period;
        size_t lo = 0, hi = n.size() - 1;
        while (hi - lo > 1) { const size_t m = (lo + hi) / 2; (n[m].t <= t ? lo : hi) = m; }
        const Node &a = n[lo], &b = n[hi]; const float l = std::max(b.t - a.t, 1e-4f), u = std::clamp((t - a.t) / l, 0.0f, 1.0f);
        Point p; p.at = glm::mix(a.at, b.at, u); p.yaw = a.yaw + wrap(b.yaw - a.yaw) * u; p.speed = glm::distance(a.at, b.at) / l;
        const Node &c = n[lo ? lo - 1 : n.size() - 2], &d = n[hi + 1 < n.size() ? hi + 1 : 1];
        const float w0 = wrap(b.yaw - c.yaw) / std::max(lo ? b.t - c.t : 2 * l, 1e-4f), w1 = wrap(d.yaw - a.yaw) / std::max(hi + 1 < n.size() ? d.t - a.t : 2 * l, 1e-4f);
        p.turn = w0 + (w1 - w0) * u;
        return p;
    }
};
// The rounds: two before Shoreside's bay (one near, one far out), one south of the port, one off the river's mouth, one off the power station.
inline const std::array<Round, kSailing>& rounds() {
    static const std::array<Round, kSailing> r = { {
        { { { 2300, 2300 }, { 2760, 2200 }, { 2880, 2900 }, { 2600, 3160 }, { 2550, 2780 }, { 2340, 2980 } }, 120.0f },
        { { { 3010, 1900 }, { 3500, 1800 }, { 3650, 2700 }, { 3300, 3030 }, { 3240, 2560 }, { 3030, 2760 } }, 610.0f },
        { { { 2390, 4900 }, { 2800, 4800 }, { 2960, 5650 }, { 2650, 5940 }, { 2590, 5480 }, { 2370, 5690 } }, 333.0f },
        { { { 2280, 700 }, { 2700, 600 }, { 2830, 1400 }, { 2540, 1680 }, { 2480, 1260 }, { 2300, 1440 } }, 477.0f },
        { { { 2190, -3900 }, { 2620, -4000 }, { 2760, -3200 }, { 2440, -2890 }, { 2380, -3330 }, { 2210, -3150 } }, 250.0f } } };
    return r;
}
// Those at anchor: where the anchor lies, the scope of chain and boat behind it. In the bay before the beach; off the launch site's shore.
struct Mooring { vec2 anchor; float scope; };
constexpr Mooring kMoor[kAnchored] = { { { 2150.0f, 2722.0f }, 30.0f }, { { 1975.0f, 1235.0f }, 38.0f } };

// Yacht i at the clock. At anchor she lies head to wind and sheers slowly from side to side.
inline Point place(int i, float clock, vec2 wind = kWind) {
    if (i < kSailing) return rounds()[size_t(i)].at(clock);
    const Mooring& m = kMoor[i - kSailing]; const float q = clock * 2.0f * kPi / 3600.0f + 2.0f * float(i);
    const float base = std::atan2(wind.x, -wind.y), sheer = 0.15f * std::sin(q * 41.0f) + 0.07f * std::sin(q * 97.0f), way = base + sheer;
    Point p; p.at = m.anchor + ahead(way) * m.scope; p.yaw = way + kPi - 0.6f * 0.15f * std::cos(q * 41.0f);
    return p;
}

// How she carries her sails in this wind: `boom` and `jib` radians to starboard, `full` -1 (bellied to port) .. +1 (to starboard; near 0
// the cloth shakes, in the middle of a tack), `heel` radians to starboard, `off` how far off the true wind.
struct Trim { float boom = 0, jib = 0, full = 0, heel = 0, off = 0, apparent = 0; };
inline Trim trim(const Point& p, vec2 blows, float wind) {
    Trim t; t.off = off_wind(p.yaw, blows);
    const vec2 air = blows * wind - ahead(p.yaw) * p.speed; t.apparent = glm::length(air);
    const float awa = off_wind(p.yaw, air / std::max(t.apparent, 0.01f)), a = std::abs(awa) / kDeg, s = awa < 0 ? -1.0f : 1.0f;
    const float over = smooth(0.0f, 22.0f, 180.0f - a);                                     // (through the stern wind the boom swings across)
    t.boom = s * over * smooth(3.0f, 24.0f, a) * std::clamp((a - 27.0f) * 0.72f, 5.0f, 78.0f) * kDeg;
    t.jib = s * over * smooth(3.0f, 24.0f, a) * std::clamp((a - 22.0f) * 0.55f, 9.0f, 52.0f) * kDeg;
    t.full = s * over * smooth(6.0f, 27.0f, a);
    // (the sails are eased as it blows harder: she lies over 25 degrees and no more)
    const float push = 0.165f * t.apparent * t.apparent * std::cos(t.boom) * std::abs(t.full);
    t.heel = s * 25.0f * kDeg * std::tanh(push / 25.0f);
    return t;
}

// Who is out: by day all five sail, two of them the night through, the two at anchor lie there day and night - and nobody in a storm.
// (The one who asks changes it only while nobody can see her.)
inline bool out(int i, float hour, float wind, float thunder, float snowfall) {
    if (wind > 17.0f || thunder > 0.3f || snowfall > 0.3f) return false;
    return i >= kSailing || i == 0 || i == 2 || (hour > 7.0f && hour < 20.3f);
}
}  // namespace vibe::sailing
