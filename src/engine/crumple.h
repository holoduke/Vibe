#pragma once
// CRUMPLE ZONES AS PROGRESSIVE COLLAPSE (2026-12-14, crashes round 6; docs/ARCHITECTURE.md "Crashes round 6"). Technique from
// public material on node-and-beam soft bodies (the soft-body reference): a crumple zone is a GROUP of beams that, past a deform
// threshold, shorten plastically at a nearly constant force that grows a little as the metal folds up, and then BOTTOM OUT -
// the folded rails and the bumper beam meet the engine block and the firewall (a "bounded" beam: soft over its travel, hard
// at its end). In the reference the zone is the beams' own numbers; here the zone of a car-to-car contact is this profile, one
// per end of each car, and the two cars' zones are in SERIES: the same force goes through both, the one that gives at the
// lower force folds first. Pure numbers (tests/test_crash6.cpp).
//
// The profile of one zone, the force at a crush c (m) for a car of mass m (kg):
//   - bumper, foam and crash beam: from kPreload g of its weight,
//   - the rails folding: + kRate x m per metre (a fold's force grows as the zone is used up; the crush then grows with the
//     speed - 0.23 / 0.56 / 0.9 m a car at 30 / 60 / 90 km/h into a standing car of its own weight),
//   - BOTTOMING at the zone's length: the engine block against the firewall - kBottom times as steep,
//   - THE CABIN beyond kCabin more: as good as rigid (the contact holds the two shapes there).
// Ends (nose, tail): the zone is a fifth of the car's length (0.55 .. 1.0 m); a side (door, sill, B-pillar): 0.3 m, 2.2 times
// as stiff.
#include <algorithm>
#include <cmath>

namespace vibe::crumple {

constexpr float kG = 9.81f;
constexpr float kPreload = 2.0f;        // g of the car's own weight: what the bumper beam and its foam take at once
constexpr float kRate = 110.0f;         // N/m per kg: the rails' fold (a 1400 kg car: 154 kN/m; round 6 had 149 - with the front structure holding a high nose (round 7) the pulse fell to 0.108 s)
constexpr float kBottom = 8.0f;         // past the zone: that much steeper (engine block, firewall)
constexpr float kCabin = 0.25f;         // m past the zone: the cabin - rigid
constexpr float kDrawMax = 0.85f;      // (round 8) the most one car is crushed: what its drawn body can show (car_deform::kMaxCrush 0.9 less a margin) - past it the hard contact holds
constexpr float kSideStiff = 2.2f;      // a door against a nose
constexpr float kTailStiff = 0.76f;     // tuning for the boot and rear rails before the cabin
constexpr float kDynamicClosing = 1.1f; // m/s, above the cage's 1 m/s impact-axis threshold
constexpr float kRigid = 1e12f;

struct Zone { float mass = 1400.0f, length = 0.88f, stiff = 1.0f; };

inline float end_length(float car_length) { return std::clamp(0.2f * car_length, 0.55f, 1.0f); }
inline Zone end_zone(float mass, float car_length) { return Zone{ mass, end_length(car_length), 1.0f }; }
inline Zone side_zone(float mass) { return Zone{ mass, 0.30f, kSideStiff }; }

// The force (N) the zone pushes with at crush c (m).
inline float force(const Zone& z, float c) {
    c = std::max(c, 0.0f);
    const float f0 = kPreload * kG * z.mass * z.stiff, k = kRate * z.mass * z.stiff;
    if (c <= z.length) return f0 + k * c;
    const float past = c - z.length;
    if (past >= kCabin) return kRigid;
    return f0 + k * z.length + kBottom * k * past;
}
// The energy (J) it took to crush it that far (tests).
inline float energy(const Zone& z, float c) {
    float e = 0.0f; const int n = 200; const float dc = std::max(c, 0.0f) / float(n);
    for (int i = 0; i < n; ++i) e += std::min(force(z, (float(i) + 0.5f) * dc), 1e9f) * dc;
    return e;
}

// Two zones in series. A zone that has spent its available travel can
// transmit the full load of the other one, even at the visual limit.
struct Pair { float a = 0.0f, b = 0.0f; };
inline float travel(const Zone& z) { return std::min(z.length + kCabin, kDrawMax); }
inline bool bottomed(const Zone& za, const Zone& zb, const Pair& p) { return p.a >= travel(za) && p.b >= travel(zb); }
inline float series_force(const Zone& za, const Zone& zb, const Pair& p) {
    return std::min(p.a < travel(za) ? force(za, p.a) : kRigid,
                    p.b < travel(zb) ? force(zb, p.b) : kRigid);
}
inline void series_add(const Zone& za, const Zone& zb, Pair& p, float dc) {
    const float ma = travel(za), mb = travel(zb);
    while (dc > 0.0f) {
        if (p.a >= ma) { p.b = std::min(mb, p.b + dc); return; }
        if (p.b >= mb) { p.a = std::min(ma, p.a + dc); return; }
        // Solve Fa + ka*da = Fb + kb*(dc-da) on the current slopes.
        // Only positive increments can fold metal. Each retry consumes
        // one of the two knees or a travel limit, retaining the remainder.
        const float ka = kRate * za.mass * za.stiff * (p.a < za.length ? 1.f : kBottom);
        const float kb = kRate * zb.mass * zb.stiff * (p.b < zb.length ? 1.f : kBottom);
        const float da = std::clamp((force(zb, p.b) - force(za, p.a) + kb * dc) / std::max(ka + kb, 1.e-6f), 0.f, dc);
        const float db = dc - da;
        const float a = p.a < za.length ? std::min(za.length, ma) : ma;
        const float b = p.b < zb.length ? std::min(zb.length, mb) : mb;
        if (da > a - p.a) { dc -= a - p.a; p.a = a; }
        else if (db > b - p.b) { dc -= b - p.b; p.b = b; }
        else { p.a += da; p.b += db; return; }
    }
}

}  // namespace vibe::crumple
