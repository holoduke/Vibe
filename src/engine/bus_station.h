#pragma once
// THE BUS STATION IN FRONT OF THE AIRBASE (2026-12-27, the owner: "add a bus station in front of the airfield, so the bus stop can be
// removed", "make the bus station larger, more buses can stop"). It lies north of the base's road, between its gate plaza and the
// coast road, outside the fence. A ring round a green, driven one way: a bus turns off the way in to the north, comes round and goes
// back south to the road. THE PLATFORM IS THE OUTSIDE OF THE RING, on the right of every bus: kBays bays along the fence (1 .. 3, the
// buses to the north) and kBays opposite (4 .. 6, to the south), joined by a walk round the north end: nobody on foot ever crosses the buses' way.
// A PASSING LANE runs inside the bays all the way round, and the bays lie far enough apart (kPitch) for a bus to pull in behind one that
// stands there and out from behind another: every bay is free of the others, a bus can wait for its time and is in nobody's way.
// From the ring a bus turns left, across the two lanes in, into the lanes out: the inner one to the north, the outer one to the south,
// as everybody else (engine/gate_lanes.h).
//
// X metres east, Y metres north of the airbase's plaza site (gate_sites.h airbase_site: x 1320, z -430). The model
// (tools/airfield/make_air_gate.py) READS THE NUMBERS OF THIS FILE; how the buses drive it: src/npc/npc_bus_station.cpp.
#include "engine/gate_sites.h"

#include <array>
#include <vector>

namespace vibe::bus_station {

constexpr float kInX = 167.4f;          // the passing lane north, its middle: in line with the way in ...
constexpr float kOutX = 149.4f;         // ... and the one south, with the way out
constexpr float kAside = 3.4f;          // a bus in its bay stands so far to the right of it
constexpr float kLoopY = 72.0f;         // from here on round: half a circle from one side to the other
constexpr int   kBays = 3;              // a side
constexpr float kBay0 = 28.0f;          // the middle of the bay nearest the road, on both sides
constexpr float kPitch = 18.0f;         // ... and from one bay to the next
constexpr float kShift = 13.0f;         // m a bus takes from lane to bay and back
constexpr float kLaneHalf = 2.6f;       // half the width of the way in and of the way out between their kerbs
constexpr float kInner = 1.8f;          // the green's kerb from the passing lane's middle
constexpr float kAbreast = 2.7f;         // a bus beside a car in the next lane: so far from middle to middle at the least
constexpr float kPlatEdge = 1.50f;      // the platform's edge from the middle of a bus in its bay (which is 2.5 m wide)
constexpr float kPlatDeep = 10.5f;      // the platform along the fence is so deep, away from the bays
constexpr float kPlatY0 = 21.0f, kPlatY1 = 71.0f;  // ... and goes from here to there
constexpr float kFarDeep = 4.8f;        // the one opposite, before the wall that holds the coast road's bank
constexpr float kPlatH = 0.18f;         // their top over the paving
constexpr float kWalkW = 2.8f;          // the walk round the north end
constexpr float kWalkY = 40.0f;         // the way on through the fence, between bays 1 and 2
constexpr float kTurn = 12.0f, kTurnOut = 10.0f;      // the turns off and on to the road: so far either side of the corner; so far into the yard

// Where a bus stands: bay 0 .. 2 along the fence, 3 .. 5 opposite; the first of each side is the one in front.
constexpr float bay_x(int bay) { return bay < kBays ? kOutX - kAside : kInX + kAside; }
constexpr float bay_y(int bay) { return bay < kBays ? kBay0 + kPitch * float(bay) : kBay0 + kPitch * float(2 * kBays - 1 - bay); }

constexpr float kNose = 4.45f;           // a bus, from its middle to its front

struct Cross { float hold = 0.0f, over = 0.0f; };      // metres along a line: a bus waits with its middle at `hold` until the ground up to `over` is free
struct Line {
    int bay = 0;
    bool home = false;                  // a bay of this way round (else: when those are taken)
    gate_junction::Way in, out;
    std::vector<Cross> cross_in, cross_out;
};

// The buses' lines: [0] who comes up from the south and goes on to the north, [1] who comes down from the north and goes on to the
// south; for each of them its own side's bays, the one in front first, then the other side's.
inline std::array<std::vector<Line>, 2> lines(const gate_junction::Built& B, const gate_junction::Site& S) {
    using gate_junction::Way;
    std::array<std::vector<Line>, 2> out;
    if (!B.ok) return out;
    const auto G = [&](glm::vec2 p) { return glm::vec3(S.at.x + p.x, S.level, S.at.z - p.y); };
    const auto near_u = [](const Way& w, glm::vec3 p) {
        float s = 0.0f, best = 0.0f, bd = 1e30f;
        for (size_t i = 1; i < w.size(); ++i) {
            const glm::vec2 a(w[i - 1].x, w[i - 1].z), d = glm::vec2(w[i].x, w[i].z) - a;
            const float l = glm::length(d), t = std::clamp(glm::dot(glm::vec2(p.x, p.z) - a, d) / std::max(l * l, 1e-6f), 0.0f, 1.0f), q = glm::distance(a + d * t, glm::vec2(p.x, p.z));
            if (q < bd) { bd = q; best = s + l * t; }
            s += l;
        }
        return best;
    };
    const auto cut = [](const Way& w, float u0, float u1) {
        Way r; glm::vec2 t; r.push_back(cm_at(w, u0, t));
        float s = 0.0f;
        for (size_t i = 1; i < w.size(); ++i) { s += glm::distance(glm::vec2(w[i].x, w[i].z), glm::vec2(w[i - 1].x, w[i - 1].z)); if (s > u0 + 0.3f && s < u1 - 0.3f) r.push_back(w[i]); }
        r.push_back(cm_at(w, u1, t));
        return r;
    };
    const auto cat = [](Way& a, const Way& b) { for (const glm::vec3& p : b) if (a.empty() || glm::distance(glm::vec2(a.back().x, a.back().z), glm::vec2(p.x, p.z)) > 0.4f) a.push_back(p); };
    const auto to = [&](Way& w, glm::vec2 p) { cat(w, Way{ G(p) }); };
    // straight on along a lane; over to the next one (x0 -> x1, kShift metres of its way); round the north end
    const auto straight = [&](Way& w, float x, float y0, float y1) { const int n = std::max(1, int(std::ceil(std::abs(y1 - y0) / 4.0f))); for (int i = 0; i <= n; ++i) to(w, { x, y0 + (y1 - y0) * float(i) / float(n) }); };
    const auto over = [&](Way& w, float x0, float x1, float y0, float y1) { for (int i = 0; i <= 13; ++i) { const float t = float(i) / 13.0f; to(w, { x0 + (x1 - x0) * t * t * (3.0f - 2.0f * t), y0 + (y1 - y0) * t }); } };
    const auto round = [&](Way& w, float x0, float x1) {
        const float r = 0.5f * (x0 - x1), cx = 0.5f * (x0 + x1);
        for (int i = 0; i <= 24; ++i) { const float a = 3.14159265f * float(i) / 24.0f; to(w, { cx + r * std::cos(a), kLoopY + r * std::sin(a) }); }
    };
    constexpr float kRoadY = 7.0f;       // the lanes begin here, inside the turns' reach (kTurn)
    for (int k = 0; k < 2; ++k) for (int n = 0; n < 2 * kBays; ++n) {
        Line L;
        L.bay = (n + k * kBays) % (2 * kBays);
        L.home = n < kBays;
        const bool west = L.bay < kBays;
        const float bx = bay_x(L.bay), by = bay_y(L.bay);
        const bool last = std::abs(by - bay_y(west ? kBays - 1 : kBays)) < 0.1f;      // (the bay beside the bend: its way in, or out, is the bend itself, a little wider)
        // ---- in
        {
            const Way& R = B.L.in[k == 0 ? 1 : 0];
            Way yard;
            if (west) {
                straight(yard, kInX, kRoadY, kLoopY);
                round(yard, kInX, last ? bx : kOutX);
                if (!last) { straight(yard, kOutX, kLoopY, by + kShift + 3.0f); over(yard, kOutX, bx, by + kShift + 3.0f, by + 3.0f); }
            } else {
                const float y0 = std::max(by - kShift - 3.0f, kTurnOut + gate_junction::kOuter + 0.1f);      // (not before it is round the corner)
                straight(yard, kInX, kRoadY, y0); over(yard, kInX, bx, y0, std::min(y0 + kShift, by - 0.5f));
            }
            to(yard, { bx, by });
            yard.back() = G({ bx, by });
            const Way c = cm_corner(R, yard, true, kTurn, kTurnOut);
            if (c.size() < 3) return {};
            L.in = cut(R, 0.0f, near_u(R, c.front()));
            const float hold = cm_len(L.in) - kNose - 1.0f;      // (its nose not in the corner yet: turned a little it stood in the lane beside it)
            cat(L.in, c);
            L.cross_in.push_back({ hold, cm_len(L.in) });
            Way rest = cut(yard, near_u(yard, c.back()), cm_len(yard));
            cat(L.in, rest);
            L.in.back() = G({ bx, by });
        }
        // ---- out
        {
            const Way& Q = B.L.out[size_t(k)];
            Way yard{ G({ bx, by }) };
            if (west) over(yard, bx, kOutX, by, by - kShift);
            else {
                if (last) straight(yard, bx, by, kLoopY);
                else { over(yard, bx, kInX, by, by + kShift); straight(yard, kInX, by + kShift, kLoopY); }
                round(yard, last ? bx : kInX, kOutX);
            }
            // out of its bay, until it is IN the passing lane (from the bay beside the bend: nearly all the way round. It was 22 m, where the bus was still
            // two metres beside the lane: one that came past stopped for its ground, and it could not go on for that one's tail)
            L.cross_out.push_back({ 0.0f, last && !west ? kLoopY - by + 3.14159265f * 0.5f * (bx - kOutX) - 6.0f : kShift + 1.0f });
            // (its nose stays 1.5 m clear of the lanes in)
            const float hold_y = gate_junction::kOuter + 1.6f + 1.5f + kNose;
            straight(yard, kOutX, west ? by - kShift : kLoopY, kRoadY);
            const Way c = cm_corner(yard, Q, false, kTurn, kTurn);
            if (c.size() < 3) return {};
            L.out = cut(yard, 0.0f, near_u(yard, c.front()));
            const float hold = near_u(yard, G({ kOutX, hold_y }));
            cat(L.out, c);
            L.cross_out.push_back({ hold, cm_len(L.out) });
            cat(L.out, cut(Q, near_u(Q, c.back()), cm_len(Q)));
            cat(L.out, B.L.merge[size_t(k)]);
            // INTO THE THROUGH LANE, where its own runs out: from where its nose is still clear of who drives in that one, until it is in it
            const Way& T = k ? B.L.near_way : B.L.far_way;
            const auto beside = [&](float u) { glm::vec2 t; const glm::vec3 p = cm_at(L.out, u, t), q = cm_at(T, near_u(T, p), t); return glm::distance(glm::vec2(p.x, p.z), glm::vec2(q.x, q.z)); };
            const float all = cm_len(L.out);
            float u1 = all; while (u1 > L.cross_out[1].over && beside(u1 - 1.0f) < 0.4f) u1 -= 1.0f;
            float u0 = u1;  while (u0 > L.cross_out[1].over && beside(u0) < kAbreast) u0 -= 0.5f;
            L.cross_out.push_back({ u0 - kNose, std::min(u1 + kNose, all) });
        }
        out[size_t(k)].push_back(std::move(L));
    }
    return out;
}
inline std::array<std::vector<Line>, 2> lines() { return lines(gate_junction::build(gate_junction::Who::Airbase), gate_junction::airbase_site()); }

}  // namespace vibe::bus_station
