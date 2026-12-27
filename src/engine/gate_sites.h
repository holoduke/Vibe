#pragma once
// THE PLACES WITH A FOUR-LANE JUNCTION AND A GATE PLAZA (2026-12-27; the measures: engine/gate_junction.h, the lanes:
// engine/gate_lanes.h). Who needs the junction of a place - the commuters' lanes, the road graph, the lights, the booms, the
// paint, the tests - asks here, so that a third one is one more entry.
#include "engine/airfield.h"
#include "engine/gate_lanes.h"
#include "engine/highway.h"
#include "engine/signal_plan.h"
#include "engine/terrain.h"
#include "engine/tower.h"

#include <vector>

namespace vibe::gate_junction {

enum class Who { Hotel, Airbase, Shoreside };
constexpr Who kSites[] = { Who::Hotel, Who::Airbase, Who::Shoreside };
inline const char* name_of(Who w) { return w == Who::Hotel ? "tower" : w == Who::Airbase ? "airfield" : "shoreside"; }

inline Site hotel_site() {
    Site S; S.at = glm::vec3(kTowerX, kTowerH, kTowerZ); S.level = kTowerH + 0.06f;
    return S;
}
// The airbase's gates stand 15 m inside the line of its old fence. In: one drives into the staff car park's way in; out: along the
// base's road, whose lane to the east the gates' lanes leave one after the other.
inline Site airbase_site() {
    Site S;
    S.at = glm::vec3(airfield::kPlazaX, airfield::kLevel, airfield::kGateZ); S.level = airfield::kLevel + airfield::kPaveTop;
    S.aisle = airfield::kOriginX + airfield::kStaffInX - airfield::kPlazaX;
    S.out_y = airfield::kGateZ - airfield::kOutZ;
    S.out_x[0] = 99.0f; S.out_x[1] = 80.0f; S.out_x[2] = 71.0f; S.out_x[3] = 62.0f;
    S.yard_x = 149.4f;                    // (bus_station::kOutX)
    return S;
}
// Shoreside's: the junction alone, no gates (gate_junction.h kSideIn).
inline Site shoreside_site() { Site S; S.gates = false; return S; }
inline Site site(Who w) { return w == Who::Hotel ? hotel_site() : w == Who::Airbase ? airbase_site() : shoreside_site(); }
inline int side_line(Who w) { return w == Who::Hotel ? highway::tower_road_line() : w == Who::Airbase ? highway::road_line("airfield/access") : highway::shoreside_road_line(); }

// The main road past the junction at j: the south highway whole, or the coast road's (it is a ring) 170 m either way.
inline Way main_road(Who w, glm::vec2 j) {
    if (w != Who::Airbase) { const int li = highway::road_line("south"); return li < 0 ? Way{} : highway::line_points(li); }
    const Way& C = highway::line_points(0);
    const int n = int(C.size());
    if (n < 120) return {};
    int at = 0; float bd = 1e30f;
    for (int i = 0; i < n; ++i) { const float d = glm::distance(glm::vec2(C[size_t(i)].x, C[size_t(i)].z), j); if (d < bd) { bd = d; at = i; } }
    Way out;
    for (int k = -43; k <= 43; ++k) out.push_back(C[size_t(((at + k) % n + n) % n)]);
    return out;
}

// Where a road's through lane swings out round the lane that waits to turn left (npc::Road::Swing), for the course's traffic:
// `at(s, p, d)` the road, `length` its length. Nothing without the junction.
template <class Swing, class At>
inline std::vector<Swing> swings(const At& at, float length) {
    std::vector<Swing> out;
    highway::Junction M;
    if (const int li = side_line(Who::Airbase); li < 0 || !signal_plan::mouth_of(li, M)) return out;
    float best = 6.0f * 6.0f; Swing w; bool found = false;
    for (float s = 0.0f; s < length; s += 1.0f) {
        glm::vec3 p; glm::vec2 d;
        if (!at(s, p, d)) continue;
        const glm::vec2 e(p.x - M.j.x, p.z - M.j.y);
        if (const float q = glm::dot(e, e); q < best) { best = q; found = true; w.s = s - glm::dot(e, d); w.dir = d.y < 0.0f ? 1 : -1; }      // (north: -z)
    }
    if (found) { w.full = kFull; w.taper = kTaper; w.push = kOuter - kInner; out.push_back(w); }
    return out;
}

// Its six lights (`walk`: the pavements' width of the side road, 0: nobody walks over it).
inline signal_plan::T6 lights(Who w, const highway::Junction& M, float walk = 0.0f) {
    const signal_plan::Side narrow{ kSideLeft, kSideRight, kFanWiden * M.k };
    return signal_plan::plan_lanes(M, kInner, kOuter, walk, kWiden, kMainBack, w == Who::Shoreside ? &narrow : nullptr);
}

struct Built { highway::Junction M; Way main, side; Lanes L; bool ok = false; };
inline Built build(Who w) {
    Built B;
    const int li = side_line(w);
    if (li < 0 || !signal_plan::mouth_of(li, B.M)) return B;
    B.main = main_road(w, B.M.j); B.side = highway::line_points(li);
    B.L = lanes(B.main, B.side, B.M.j, site(w));
    B.ok = B.L.ok;
    return B;
}

}  // namespace vibe::gate_junction
