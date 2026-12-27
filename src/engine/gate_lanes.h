#pragma once
// THE LANES OF A JUNCTION WITH A GATE PLAZA (2026-12-27; the measures: engine/gate_junction.h, the places: gate_sites.h), as the traffic
// drives them - one set of lines for the commuters (island_traffic.cpp), the service vehicles (npc/road_graph.h `ways`), the
// lights and the paint (signals.cpp) and the tests, all from the roads' own points and the junction's record.
//
//   ("southbound" is the way that has the side road on its right, the NEAR one, "northbound" the FAR one; at Shoreside, whose road leaves
//    to the east, it is the other way round.)
//   ON THE HIGHWAY   southbound the inner lane is the through lane and the outer one waits to turn right into the hotel;
//                    northbound the outer lane is the through lane (it swings out along the widening and back) and the inner
//                    one waits to turn left across the southbound lanes.
//   ON THE WAY IN    the outer lane comes from the north, the inner one from the south - nobody merges at the mouth.
//   ON THE WAY OUT   the inner lane turns left, to the north, the outer one right, to the south; past the junction each has
//                    the lane nobody drives there and joins the highway where that one ends.
//   THE GATES        each lane of the road fans out to two gates (road_lane_of), and past them everybody is in the car park's
//                    east aisle: in, northward - out, from the south (or along the road from the west: Site::out_y).
// Plain geometry; tests/test_gate_junction.cpp holds it to the baked roads.
#include "engine/commute_lanes.h"
#include "engine/highway.h"
#include "engine/gate_junction.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vibe::gate_junction {

using Way = std::vector<glm::vec3>;

struct Lanes {
    // the highway's through lanes, whole: the near way's, and the far way's, which swings out round who waits to turn left
    Way near_way, far_way;
    Way swing;                      // ... that swing alone, from where it begins to where it ends
    // from the highway to the plaza's edge: [0] from the north (right turn), [1] from the south (left turn)
    std::array<Way, 2> in;
    // from the plaza's edge to where the lane past the junction begins to run out: [0] to the north, [1] to the south
    std::array<Way, 2> out;
    // ... and on from there into the highway's through lane
    std::array<Way, 2> merge;
    // the gates' lanes: from a road lane to the car park's aisle, from the aisle to a road lane
    std::array<Way, kGates> gate_in, gate_out;
    // without gates: the side road's own lanes, from where the first turn in ends to its far end, and back to where it fans out
    Way side_in, side_out;
    // where in the aisle the way on begins, and where the way out has to have come to (the first gate's branch)
    glm::vec3 aisle_in{0.0f}, aisle_out{0.0f};
    // along `in` and `out`, metres to the point abreast of the stop line (kMainBack; the way out: `stop_u` from J)
    bool ok = false;
};

constexpr float kCorner2 = 6.5f;        // from a gate's lane into the aisle: a quarter turn this far each way
constexpr float kLeg = 14.0f;           // the turns at the mouth: this far either side of the corner (a radius of ten metres)
constexpr float kMergeAt = 50.0f;       // past J: the lane beside the through lane goes on this far before it has to join
constexpr float kFork = 5.0f;           // the second gate's lane leaves the first's this far from the plaza's edge

// Do the public road's points H run the near way: with the side road T on their right?
inline bool runs_near(const Way& H, const Way& T, glm::vec2 j) {
    glm::vec2 t; cm_at(H, cm_u_near(H, j), t);
    return glm::dot(glm::vec2(-t.y, t.x), glm::vec2(T[1].x - T[0].x, T[1].z - T[0].z)) > 0.0f;
}
// A lane along the highway from v0 to v1 metres past J (v: the near way positive), its distance from the middle by `off(v)`.
template <class Off>
inline Way along(const Way& H, float s_j, bool line_near, float v0, float v1, Off off) {
    Way out;
    const bool nearward = v1 > v0;
    const float total = cm_len(H);
    const int n = std::max(2, int(std::ceil(std::abs(v1 - v0) / 4.0f)));
    for (int i = 0; i <= n; ++i) {
        const float v = v0 + (v1 - v0) * float(i) / float(n);
        const float s = s_j + (line_near ? v : -v);
        if (s < 0.0f || s > total) continue;
        glm::vec2 t; const glm::vec3 c = cm_at(H, s, t);
        const glm::vec2 f = nearward == line_near ? t : -t;
        const float o = off(v);
        out.push_back(c + glm::vec3(-f.y, 0.0f, f.x) * o - glm::vec3(0.0f, kCamber * o, 0.0f));
    }
    return out;
}

// H: the south highway's points, T: the hotel's road from the junction to the plaza, j: the junction on the highway's middle;
// (a course that is closed: a piece of it, 140 m and more either way of j).
inline Lanes lanes(const Way& H, const Way& T, glm::vec2 j, const Site& S) {
    const glm::vec3 tower = S.at; const float level = S.level, kAisleX = S.aisle;
    Lanes L;
    if (H.size() < 8 || T.size() < 4) return L;
    const bool line_near = runs_near(H, T, j);
    const float s_j = cm_u_near(H, j), s_all = cm_len(H);
    // (the nearest POINT is up to half a step from J: along the piece itself)
    float sj = s_j;
    { glm::vec2 t; const glm::vec3 c = cm_at(H, s_j, t); sj += glm::dot(j - glm::vec2(c.x, c.z), t); }
    const float v_far = kFull + kTaper;
    const float v_top = line_near ? -sj : -(s_all - sj), v_end = line_near ? s_all - sj : sj;      // (the highway's two ends, from J)
    auto inner = [](float) { return kInner; };
    auto outer = [](float v) { return through(v); };
    L.near_way = along(H, sj, line_near, v_top, v_end, inner);
    L.far_way = along(H, sj, line_near, v_end, v_top, outer);
    L.swing = along(H, sj, line_near, v_far + 4.0f, -v_far - 4.0f, outer);
    // the road's four lanes (T runs from the highway to the plaza)
    // (without gates: one in, two out, and from kFanEnd on one each way)
    const float u0 = glm::distance(glm::vec2(T.front().x, T.front().z), j);
    auto fanned = [&](float full, bool out) {
        Way w = cm_lane(T, 0.0f, out, 0.0f);
        Way q = w;
        const float all = cm_len(T);
        float s = 0.0f;
        for (size_t i = 0; i < w.size(); ++i) {
            if (i) s += glm::distance(glm::vec2(w[i].x, w[i].z), glm::vec2(w[i - 1].x, w[i - 1].z));
            const size_t a = i ? i - 1 : 0, b = std::min(i + 1, w.size() - 1);
            const glm::vec2 t = glm::normalize(glm::vec2(w[b].x - w[a].x, w[b].z - w[a].z));
            q[i] += glm::vec3(-t.y, 0.0f, t.x) * glm::mix(full, kSideLane, fan(u0 + (out ? all - s : s))) - glm::vec3(0.0f, 0.03f, 0.0f);
        }
        return q;
    };
    const Way in_n = S.gates ? cm_lane(T, kOuter, false, kCamber * kOuter) : fanned(kSideIn, false), in_s = S.gates ? cm_lane(T, kInner, false, kCamber * kInner) : in_n;
    const Way out_n = S.gates ? cm_lane(T, kInner, true, kCamber * kInner) : fanned(kSideLeft, true), out_s = S.gates ? cm_lane(T, kOuter, true, kCamber * kOuter) : fanned(kSideRight, true);
    auto cat = [](Way& a, const Way& b) { for (const glm::vec3& p : b) if (a.empty() || glm::distance(glm::vec2(a.back().x, a.back().z), glm::vec2(p.x, p.z)) > 0.4f) a.push_back(p); };
    auto from = [](const Way& a, float u) { Way r; glm::vec2 t; r.push_back(cm_at(a, u, t)); float s = 0.0f; for (size_t i = 1; i < a.size(); ++i) { s += glm::distance(glm::vec2(a[i].x, a[i].z), glm::vec2(a[i - 1].x, a[i - 1].z)); if (s > u + 0.4f) r.push_back(a[i]); } return r; };
    auto upto = [](const Way& a, float u) { Way r; float s = 0.0f; for (size_t i = 0; i < a.size(); ++i) { if (i) s += glm::distance(glm::vec2(a[i].x, a[i].z), glm::vec2(a[i - 1].x, a[i - 1].z)); if (s < u - 0.4f) r.push_back(a[i]); } glm::vec2 t; r.push_back(cm_at(a, u, t)); return r; };
    auto end_u = [](const Way& a, glm::vec3 p) { float s = 0.0f, best = 0.0f, bd = 1e30f; for (size_t i = 1; i < a.size(); ++i) { const glm::vec2 q(a[i - 1].x, a[i - 1].z), d = glm::vec2(a[i].x, a[i].z) - q; const float l = glm::length(d); const float x = std::clamp(glm::dot(glm::vec2(p.x, p.z) - q, d) / std::max(l * l, 1e-6f), 0.0f, 1.0f); const float e = glm::distance(q + d * x, glm::vec2(p.x, p.z)); if (e < bd) { bd = e; best = s + x * l; } s += l; } return best; };
    // in from the north: the outer southbound lane, the corner, the road's outer lane
    // in from the south: the inner northbound lane, across, the road's inner lane
    const Way wait[2] = { along(H, sj, line_near, -v_far + 4.0f, -2.0f, outer), along(H, sj, line_near, v_far - 4.0f, -12.0f, inner) };
    const Way* road_in[2] = { &in_n, &in_s };
    const auto leg = [&](bool right) { return S.gates || !right ? kLeg : kLeg - 1.0f; };      // (on a narrow road the right turns keep a little further off their corner)
    for (int k = 0; k < 2; ++k) {
        const Way c = cm_corner(wait[k], *road_in[k], true, leg(k == 0), leg(k == 0));
        if (c.size() < 3) return L;
        L.in[size_t(k)] = upto(wait[k], end_u(wait[k], c.front()));
        cat(L.in[size_t(k)], c);
        cat(L.in[size_t(k)], from(*road_in[k], end_u(*road_in[k], c.back())));
        if (!S.gates) {      // (the two ways in are one lane from here on)
            glm::vec2 t; const glm::vec3 e = cm_at(in_n, kJoinIn + kJoinApart * float(k) - u0, t);
            L.in[size_t(k)] = upto(L.in[size_t(k)], end_u(L.in[size_t(k)], e));
        }
    }
    // out to the north: the road's inner lane, left across, the inner northbound lane; out to the south: the outer lanes
    const Way past[2] = { along(H, sj, line_near, 12.0f, -v_far + 4.0f, inner), along(H, sj, line_near, 2.0f, v_far - 4.0f, outer) };
    const Way* road_out[2] = { &out_n, &out_s };
    for (int k = 0; k < 2; ++k) {
        const Way c = cm_corner(*road_out[k], past[k], false, leg(k == 1), leg(k == 1));
        if (c.size() < 3) return L;
        L.out[size_t(k)] = upto(*road_out[k], end_u(*road_out[k], c.front()));
        if (!S.gates) L.out[size_t(k)] = from(L.out[size_t(k)], cm_len(T) + u0 - kFanEnd - (k ? 0.0f : kJoinApart));      // (the left one leaves first)
        cat(L.out[size_t(k)], c);
        const float u0 = end_u(past[k], c.back()), u1 = kMergeAt + (k ? -2.0f : 12.0f);
        cat(L.out[size_t(k)], upto(from(past[k], u0), u1 - u0));
        L.merge[size_t(k)] = from(past[k], u1);
    }
    if (!S.gates) {
        L.side_in = from(in_n, kJoinIn - u0);
        L.side_out = upto(out_s, cm_len(T) + u0 - kFanEnd);
        L.ok = L.side_in.size() > 3 && L.side_out.size() > 3;
        return L;
    }
    // the gates (X east, Y north of the hotel's place)
    auto G = [&](float X, float Y) { return glm::vec3(tower.x + X, level, tower.z - Y); };
    auto G2 = [&](float X, float Y) { return glm::vec2(tower.x + X, tower.z - Y); };
    const glm::vec2 kE(1.0f, 0.0f), kW(-1.0f, 0.0f), kN(0.0f, -1.0f);
    for (int g = 0; g < kGates; ++g) {
        const float y = lane_y(g);
        const int r = road_lane_of(g);                       // (0: the road's inner lane)
        {
            const Way& R = L.in[r == 0 ? 1 : 0];             // (the inner lane in comes from the south)
            Way w = from(R, cm_len(R) - (g % 2 ? kFork : 0.0f) - 1.0f);
            if (g % 2) w.resize(2);                          // (it leaves the lane there; the first gate's goes on from its end)
            cm_curve(w, G2(kFanW, y), kW, level);
            w.push_back(G(kGateIn, y));
            w.push_back(G(kAisleX + kCorner2, y));
            cm_curve(w, G2(kAisleX, y + kCorner2), kN, level);
            if (!(g % 2)) w.erase(w.begin());
            L.gate_in[size_t(g)] = std::move(w);
        }
        {
            const Way& R = L.out[r == 0 ? 0 : 1];            // (the inner lane out goes to the north)
            Way w;
            if (S.out_y != 0.0f) {       // (along the road: the lanes fan out to the right of it)
                w = { G(S.out_x[g], S.out_y), G(S.out_x[g] + 2.0f, S.out_y) };
                cm_curve(w, G2(kSlabE, -y), kE, level);
            } else {
                w = { G(kAisleX, -y - kCorner2 - (g ? 3.0f : 0.0f)), G(kAisleX, -y - kCorner2 + (g ? 0.0f : 0.5f)) };
                cm_curve(w, G2(kAisleX + kCorner2, -y), kE, level);
            }
            w.push_back(G(kGateOut, -y));
            w.push_back(G(kFanOutW, -y));
            glm::vec2 t; cm_at(R, 0.5f, t);
            if (g % 2) {      // (it runs into the first gate's lane kFork before the road begins)
                const Way& F = L.gate_out[size_t(g - 1)];
                glm::vec2 tf; const glm::vec3 p = cm_at(F, cm_len(F) - kFork, tf);
                cm_curve(w, glm::vec2(p.x, p.z), tf, level);
            } else cm_curve(w, glm::vec2(R.front().x, R.front().z), t, level);
            L.gate_out[size_t(g)] = std::move(w);
        }
    }
    for (auto* gates : { &L.gate_in, &L.gate_out })
        for (Way& w : *gates) for (glm::vec3& p : w) if (const float X = p.x - tower.x; X < kPlazaE) p.y = level - fall(X, tower.z - p.z);
    // (no two of their points far apart: a straight piece runs from curve to curve)
    for (auto* gates : { &L.gate_in, &L.gate_out })
        for (Way& w : *gates) {
            Way f;
            for (const glm::vec3& p : w) {
                if (!f.empty()) { const glm::vec3 a = f.back(); const int n = int(glm::distance(a, p) / 8.0f); for (int i = 1; i <= n; ++i) f.push_back(glm::mix(a, p, float(i) / float(n + 1))); }
                f.push_back(p);
            }
            w = std::move(f);
        }
    L.aisle_in = L.gate_in[0].back();
    L.aisle_out = L.gate_out[0].front();
    L.ok = true;
    return L;
}

// THE WAYS THROUGH THE JUNCTION for whoever plans on the road graph (npc/road_graph.h LineIn::way): from the highway or the
// plaza's edge to the other end, both ends where the graph's own lane is.
inline std::vector<Way> ways(const Lanes& L) {
    std::vector<Way> w;
    if (!L.ok) return w;
    auto join = [](Way a, const Way& b) { a.insert(a.end(), b.begin() + 1, b.end()); return a; };
    // (without gates the turns in go on to where the road has one lane each way again)
    for (int k = 0; k < 2; ++k) {
        Way a = L.in[size_t(k)];
        float s = 0.0f;
        for (size_t i = 1; i < L.side_in.size() && s < kFanEnd - kJoinIn + 8.0f; ++i) {
            s += glm::distance(glm::vec2(L.side_in[i].x, L.side_in[i].z), glm::vec2(L.side_in[i - 1].x, L.side_in[i - 1].z));
            if (s > kJoinApart * float(k) + 0.5f) a.push_back(L.side_in[i]);
        }
        w.push_back(std::move(a));
    }
    w.push_back(join(L.out[0], L.merge[0])); w.push_back(join(L.out[1], L.merge[1]));
    w.push_back(L.swing);           // (and straight on, the far way: beside who waits to turn left, not behind him)
    return w;
}

}  // namespace vibe::gate_junction
