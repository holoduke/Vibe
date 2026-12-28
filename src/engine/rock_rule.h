#pragma once
// THE RULE FOR ROCKS THAT STAND IN GROUPS (2026-12-03, the owner: "some rocks are really sticking out with
// many next to each other. can it be sticking out a little less").
//
// Every system that stands several rocks near each other asks here, so a group never reads as a row of
// teeth: few members, apart, unlike in size, each lying well into the ground, none tipped far.
//   - the boulder clusters of the home tile (world_props.cpp)
//   - the formations at a road's cuts, banks and sides (vk_engine/rock_formations.cpp, place_lanes)
// Pure functions of numbers (no world, no random sequence): tests/test_rock_rule.cpp holds them to the rule.
#include <algorithm>
#include <cmath>

namespace rockrule {

constexpr float kMaxTilt = 0.4538f;         // 26 degrees: no rock of a group is tipped further
constexpr int   kMaxMembers = 4;            // the main rock and at most three others
constexpr float kMinApart = 0.87f;          // a member's distance from the main rock, in the main rock's widths

// A number 0..1 from a place (k: which of the place's numbers).
inline float hash(float x, float z, float k) {
    const float v = std::sin(x * 12.9898f + z * 78.233f + k * 37.719f) * 43758.5453f;
    return v - std::floor(v);
}

// Is member k of a cluster stood? (k = 0 is the main rock: always. h: the member's own number 0..1.)
inline bool member_kept(int k, float h) { return k == 0 || (k < kMaxMembers && h >= 0.45f); }
// A member's size as a share of what the old rule gave it (h: its own number 0..1).
inline float member_size(float h) { return 0.42f + 0.58f * std::clamp(h, 0.0f, 1.0f); }
// A member's distance from the main rock: the old rule's (0.6 - 1.2 widths) spread out.
inline float member_apart(float d_old) { return d_old * 1.45f; }
// How much deeper a member of that size share lies than a main rock would.
inline float member_sink_k(float size_share) { return 1.0f + 0.35f * (1.0f - size_share); }
// The share of a rock's height that lies under the ground (h: its own number; sink_k from above).
inline float sink_share(float h, float sink_k) { return std::min(0.72f, (0.30f + 0.32f * std::clamp(h, 0.0f, 1.0f)) * sink_k); }
// The same on a slope: `drop` is how far the lowest ground under its rim lies below its middle's, as a share of its height. The
// base goes a twentieth under that, and never more than nine tenths of the rock.
inline float slope_sink(float sink, float drop) { return std::clamp(std::max(sink, drop + 0.05f), sink, std::max(sink, 0.90f)); }
// THE BELLY (2026-12-28, the owner: "really make sure we have no floating stones. See a few"). A round boulder let in by a share of its
// height still showed its underside turning in under it: an egg stood on its end, from below as if it hung. The height over a shape's
// origin at which its outline has come out to nine tenths of its widest, the mean of twelve directions: up to there it goes into the ground.
// n points, at(i) one with .x .y .z.
template <class At> float belly(size_t n, const At& at) {
    constexpr int D = 12, B = 20;
    float lo = 1e9f, hi = -1e9f, x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (size_t i = 0; i < n; ++i) {
        const auto p = at(i);
        lo = std::min(lo, p.y); hi = std::max(hi, p.y); x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); z0 = std::min(z0, p.z); z1 = std::max(z1, p.z);
    }
    if (n == 0 || hi - lo < 1e-4f) return 0.0f;
    float R[D][B] = {};
    for (size_t i = 0; i < n; ++i) {
        const auto p = at(i);
        const float x = p.x - 0.5f * (x0 + x1), z = p.z - 0.5f * (z0 + z1);
        const int d = std::min(D - 1, int((std::atan2(z, x) + 3.14159265f) / 6.2831853f * float(D))), b = std::min(B - 1, int((p.y - lo) / (hi - lo) * float(B)));
        R[d][b] = std::max(R[d][b], std::sqrt(x * x + z * z));
    }
    float sum = 0.0f;
    for (int d = 0; d < D; ++d) {
        const float wide = *std::max_element(R[d], R[d] + B);
        int b = 0;
        while (b < B - 1 && R[d][b] < 0.9f * wide) ++b;
        sum += float(b) / float(B);
    }
    return lo + (hi - lo) * std::min(sum / float(D), 0.6f);
}
// The height of a boulder's origin, never over `y` (where its own rule puts it): its belly down to the lowest ground under its rim, as
// long as a fifth of what is over the belly still shows over the ground at its middle. belly, top: metres over its origin.
inline float belly_seat(float y, float low, float centre, float belly, float top) {
    return std::min(y, std::max(low - belly, centre - top + 0.2f * (top - belly)));
}
// A rock's tilt from the region's dip (radians; h: its own number).
inline float tilt(float dip, float h) { return std::min(dip * (0.15f + 0.55f * std::clamp(h, 0.0f, 1.0f)), kMaxTilt); }
// How much lower a member is squashed (a factor on its height).
inline float member_squash(float h) { return 0.72f + 0.2f * std::clamp(h, 0.0f, 1.0f); }

// ---- a rock's WHOLE footprint keeps off what is kept clear (2026-12-10, agent "polish") ----
// The castle car park had a grassy rock standing up through its asphalt: the home tile's boulders (world_props.cpp)
// asked whether their CENTRE was clear - the keep-out discs round the car park, the places' claims - and a member of a
// cluster (stood up to ~12 m from the cluster's centre, which alone was asked) or a wide limestone pavement (up to
// 10 m across its middle) reached in from outside. The footprint a rock covers, from its scale s (slab: a pavement):
inline float footprint(bool slab, float s) { return (slab ? 1.25f : 0.85f) * s; }
// Whether a rock of footprint r at (x, z) reaches into any keep-out disc (x, z, radius) of `discs`.
template <class Discs>
inline bool reaches_into(const Discs& discs, float x, float z, float r) {
    for (const auto& k : discs) {
        const float dx = x - k.x, dz = z - k.y, rr = k.z + r;
        if (dx * dx + dz * dz < rr * rr) return true;
    }
    return false;
}

// ---- formations beside a road ----

// The clear run of road after a formation `width` m long at a cut, before the next may stand (u: 0..1).
// Was 0.85 of its width + 3 - 14 m: piece on piece, a wall of teeth along every cutting. Now at least
// its own width again stays bare, and the gaps differ.
inline float lane_gap(float width, float u) { return 1.9f * width + 12.0f + 26.0f * std::clamp(u, 0.0f, 1.0f); }
// How far a road-side formation `height` m tall is let into the ground, on top of what it had (m): a fifth
// to a third of it (u: its own number 0..1), so the tall ones lose the most.
inline float lane_bury(float height, float u) { return height * (0.20f + 0.13f * std::clamp(u, 0.0f, 1.0f)); }

// On a sloping verge the downhill corner already buries part of the rock.
// Count that toward the burial, retaining a buried foot at the lowest sample.
inline float shelf_base(float base, float lowest, float centre, float height) {
    return std::max(base, std::min(lowest - 0.10f, centre - 0.40f * height));
}
// A formation's size beside a road, from what its kind had: the tall ones stand a little less tall.
inline float lane_size(float was) { return was * 0.85f; }
// A layered formation's tilt from the region's dip (was up to 45 degrees: slabs standing on edge).
inline float formation_tilt(float dip, float h) { return std::min(dip, kMaxTilt) * (0.85f + 0.15f * std::clamp(h, 0.0f, 1.0f)); }

}  // namespace rockrule
