#pragma once
// WHERE A T JUNCTION'S LIGHTS STAND (2026-12-11, agent "jx": after the junctions round moved the tower's road and gave it
// pavements). Everything is worked out from the side road's JUNCTION RECORD (highway.h Junction kSideMouth: J on the
// main road's centre line, the way out, the two roads' widths, the corners' radius) and the pavements' rule
// (engine/road_walk.h) - no coordinates, no "nearest 8 m station": move the road, bake, and the lights, their stop
// lines, the walkers' crossing and its zebra move with it.
//   the main road's two ways   their stop lines kMainBack m before J (the turns in and out sweep through both lanes
//                              within ~14 m of the middle), the pole on the verge a metre past the line;
//   the side road's way out    its stop line where the mouth's corners end (kSideBack from J) - or, when the road has
//                              pavements (`walk` > 0), kLineGap m before the crossing over its mouth, whose dropped
//                              kerbs road_walk lays kCrossU m past the corners; the pole behind the footway;
//   the crossing               over the side road at the dropped kerbs, kerb to kerb; a walkers' head each side.
// No engine types but the record: tests/test_signal_plan.cpp holds every position to the baked roads.
#include "engine/highway.h"
#include "engine/road_walk.h"

#include <glm/glm.hpp>
#include <array>
#include <optional>

namespace vibe::signal_plan {

constexpr float kMainBack = 18.0f;      // the main road's stop lines, metres before J
constexpr float kSideBack = 11.0f;      // the side road's, without a crossing
constexpr float kLineGap = 1.2f;        // a stop line this far before a zebra's edge
constexpr float kMainLane = 1.9f, kMainVerge = 4.65f;      // the main road's lane from its middle; the pole from the lane's middle
constexpr float kZebraW = road_walk::kDropLen;           // the zebra's width along the road: the dropped kerb's

struct Approach {
    glm::vec2 stop{0.0f};      // the stop line's middle: the lane's middle
    glm::vec2 f{0.0f, 1.0f};   // the way its traffic drives
    float     lane = 1.9f;     // the lane's middle from the road's
    glm::vec2 foot{0.0f};      // the pole's foot
};
struct Zebra {
    bool      on = false;
    glm::vec2 c{0.0f};         // its middle, on the side road's centre line
    glm::vec2 walk{1.0f, 0.0f};        // the way one walks: across the side road
    float     across = 6.0f, width = kZebraW;
    float     line = 0.0f;     // both stop lines' distance from its middle, along the road
    glm::vec2 head[2];         // the walkers' heads: behind each kerb, beside the zebra
};
struct T {
    glm::vec2 jc{0.0f};        // J: on the main road's centre line
    glm::vec2 d_sb{0.0f, 1.0f};        // the main road's way toward +z
    glm::vec2 out{1.0f, 0.0f};         // the way the side road leaves
    float     side_half = 3.0f, main_half = highway::kPaved;
    Approach  app[3];          // the main road toward +z, toward -z, the side road's way out
    Zebra     zebra;
};

inline glm::vec2 right_of(glm::vec2 f) { return glm::vec2(-f.y, f.x); }

// Check the whole flange and collision box, then the service cabinet to the
// right of the mast (tools/signal/make_signal.py). distance includes flares,
// slip lanes and bus bays. Sample in world metres even on narrow roads.
inline bool base_clear(glm::vec2 foot, glm::vec2 f, bool pedestrian = false) {
    const glm::vec2 right = right_of(f);
    const float pad = pedestrian ? .20f : .35f;
    for (float x : {0.f, -pad, pad})
        for (float z : {0.f, -pad, pad}) {
            const auto p = foot + right*x + f*z;
            if (highway::distance(p.x,p.y) <= highway::kPaved) return false;
        }
    if (pedestrian) return true;
    for (float x : {.35f, .65f, .96f})
        for (float z : {0.f, -.30f, .30f}) {
            const auto p = foot + right*x + f*z;
            if (highway::distance(p.x,p.y) > highway::kPaved) continue;
            // A 1.15 m cabinet fits underneath the elevated return ramp at
            // Kestrel Court. The full-height mast above must clear the deck.
            float deck, d, h, s;
            if (!highway::ramp_at(p.x,p.y,0.f,deck) ||
                !highway::nearest(p.x,p.y,20.f,d,h,s) || std::abs(d) <= highway::kPaved ||
                deck < h + 2.5f) return false;
        }
    return true;
}

// Keep the stop line and traffic logic fixed if a future road moves under
// a post. Search only towards that post's verge, once during world setup.
inline std::optional<glm::vec2> site(glm::vec2 foot, glm::vec2 f, glm::vec2 outward, bool pedestrian = false) {
    for (int step=0; step<=24; ++step) {
        const auto p = foot + outward*(.25f*step);
        if (base_clear(p,f,pedestrian)) return p;
    }
    return std::nullopt;
}

// Airfield and the fallback for a T without a junction record.
using Approaches = std::array<Approach,3>;
inline Approaches approaches(glm::vec2 jc, glm::vec2 sb, glm::vec2 side, glm::vec2 into, float side_lane) {
    auto approach = [](glm::vec2 centre, glm::vec2 f, float lane, float verge) {
        const auto stop = centre + right_of(f)*lane;
        return Approach{stop, f, lane, stop + right_of(f)*verge + f*.45f};
    };
    return {approach(jc - sb*kMainBack, sb, kMainLane, kMainVerge),
            approach(jc + sb*kMainBack, -sb, kMainLane, kMainVerge),
            approach(side, into, side_lane, side_lane+1.65f)};
}

// `side_lane`: the side road's lanes from its middle; `walk`: its pavements' width (0: none - no crossing).
// `widen`: both roads this much wider each side round the junction (highway.h kTagLanes); `back`: the main road's stop lines.
// `side_widen`: the side road's own, where it differs (< 0: the same).
inline T plan(const highway::Junction& M, float side_lane, float walk, float widen = 0.0f, float back_m = kMainBack, float side_widen = -1.0f) {
    T P;
    P.jc = M.j;
    P.out = glm::normalize(M.w);
    P.d_sb = right_of(P.out);
    if (P.d_sb.y < 0.0f) P.d_sb = -P.d_sb;
    P.side_half = highway::kPaved * M.k + (side_widen < 0.0f ? widen : side_widen);
    P.main_half = highway::kPaved * M.km + widen;
    const float r = (M.flare > 0.0f ? M.flare : highway::kJnFlare) - widen;
    const float u_corner = P.main_half + r;
    float u_stop = std::max(kSideBack, widen > 0.0f ? u_corner + 0.6f : 0.0f), side_verge = P.side_half + 0.9f - side_lane;
    if (walk > 0.0f) {
        Zebra& Z = P.zebra;
        Z.on = true;
        const float u_cross = u_corner + road_walk::kCrossU;
        Z.c = P.jc + P.out * u_cross;
        Z.walk = right_of(P.out);
        Z.across = 2.0f * (P.side_half - road_walk::kKerbIn);
        Z.line = 0.5f * Z.width + kLineGap;
        u_stop = u_cross + Z.line;
        // (the pole and the walkers' heads at the footway's back edge: the footway stays free)
        const float back = P.side_half - road_walk::kKerbIn + walk - 0.25f;
        side_verge = back + 0.5f - side_lane;
        for (int k = 0; k < 2; ++k) Z.head[k] = Z.c + Z.walk * ((k ? -1.0f : 1.0f) * back) - P.out * (0.5f * Z.width + 0.3f);
    }
    const struct { glm::vec2 at, f; float lane, verge; } in[3] = {
        { P.jc - P.d_sb * back_m, P.d_sb, kMainLane * M.km, kMainVerge + widen },
        { P.jc + P.d_sb * back_m, -P.d_sb, kMainLane * M.km, kMainVerge + widen },
        { P.jc + P.out * u_stop, -P.out, side_lane, side_verge },
    };
    for (int a = 0; a < 3; ++a) {
        Approach& A = P.app[a];
        const glm::vec2 r2 = right_of(in[a].f);
        A.f = in[a].f; A.lane = in[a].lane;
        A.stop = in[a].at + r2 * in[a].lane;
        A.foot = A.stop + r2 * in[a].verge + in[a].f * 0.45f;
    }
    return P;
}

// A T WITH TWO LANES EACH WAY IN (2026-12-27, the hotel's junction: engine/gate_junction.h, gate_lanes.h). Six lanes, each
// with a light of its own; a way's two hang from one mast's arm, over their lanes, and show arrows.
//   phase (npc/crossing.h)   0  the main road straight on, both ways; the walkers over the side road
//                            1  who comes from the far side turns left into the side road
//                            2  the side road out, left and right
//   the far side's through lane meets nobody's way: green always, as the right turn in (it gives way to who is on the zebra);
//   the right turn out goes with 1 as well - the left turn in crosses the lane beside its own.
//   The lanes stand in this order: the near way straight on and right in (its approach has the side road on its right), the far way left
//   in and straight on, out to the left and to the right. `mast`: the approach (0 southbound, 1 northbound, 2 out).
// `Side`: the side road's lanes where they are its own (Shoreside: one lane in for both turns, so the right turn in has red while the left
// turn has green).
enum class Arrow { Straight, Left, Right };
struct Lane6 { Approach a; int mast; Arrow arrow; int phase; uint32_t also; const char* name; };
struct T6 { T t; std::array<Lane6, 6> lane; };
struct Side { float left, right, widen; };
inline int turner(const T& P);
inline T6 plan_lanes(const highway::Junction& M, float inner, float outer, float walk, float widen, float back_m, const Side* side = nullptr) {
    T6 P;
    P.t = side ? plan(M, side->right, walk, widen, back_m, side->widen) : plan(M, inner, walk, widen, back_m);
    const Approach (&way)[3] = P.t.app;
    auto lane = [&](int mast, float off, Arrow ar, int phase, uint32_t also, const char* name) {
        Lane6 L{ way[size_t(mast)], mast, ar, phase, also, name };
        const glm::vec2 r = right_of(L.a.f);
        L.a.stop += r * (off - L.a.lane);
        L.a.lane = off;
        return L;
    };
    const int f = turner(P.t), n = 1 - f;
    P.lane = { lane(n, inner, Arrow::Straight, 0, 0u, n == 0 ? "southbound, straight on" : "northbound, straight on"),
               lane(n, outer, Arrow::Right, 0, side ? 4u : 6u, n == 0 ? "southbound, right into the side road" : "northbound, right into the side road"),
               lane(f, inner, Arrow::Left, 1, 0u, f == 1 ? "northbound, left into the side road" : "southbound, left into the side road"),
               lane(f, outer, Arrow::Straight, 0, 6u, f == 1 ? "northbound, straight on" : "southbound, straight on"),
               lane(2, side ? side->left : inner, Arrow::Left, 2, 0u, f == 1 ? "out, left to the north" : "out, left to the south"),
               lane(2, side ? side->right : outer, Arrow::Right, 2, 2u, f == 1 ? "out, right to the south" : "out, right to the north") };
    return P;
}

// The main road's approach whose turn into the side road crosses the oncoming lane (0, 1): the side road leaves on its left.
inline int turner(const T& P) { return glm::dot(P.out, right_of(P.app[0].f)) < 0.0f ? 0 : 1; }

// The record of the side road `line` (false: none - VIBE_NO_SIDE_MOUTH, or the road is not there).
inline bool mouth_of(int line, highway::Junction& out) {
    if (line < 0) return false;
    for (const highway::Junction& J : highway::junctions())
        if (J.on && J.kind == highway::Junction::kSideMouth && J.line == line) { out = J; return true; }
    return false;
}

}  // namespace vibe::signal_plan
