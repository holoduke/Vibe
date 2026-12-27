#pragma once
// A JUNCTION WITH TWO LANES EACH WAY AND THE GATE PLAZA BEHIND IT (2026-12-27, the owner: "make a 4 lane exit at the hotel, 2 in
// from 2 directions, the same for out; widen the highway there to 4 lanes, a waiting lane for the exit and a straight lane,
// both sides; a larger gate area with more gates, 4 a direction, in to the right, out to the left" - and the same day "at the
// airport we also need a 4 lane exit and entry, highway and the road, also more checkpoints to enter the airfield").
// TWO PLACES HAVE ONE, `Site` below: the hotel on the south highway, the airbase on the coast road (engine/gate_sites.h). The text
// says "the hotel" and "the car park" for what both have. A THIRD HAS THE JUNCTION WITHOUT THE GATES: Shoreside (below, kSideIn).
//
//   the highway     kFull metres either side of the junction it is kWiden wider on both sides, eased in over kTaper: two lanes
//                   each way. Southbound: straight on (inner), waiting to turn right into the hotel (outer). Northbound:
//                   waiting to turn left (inner), straight on (outer - the through lane swings out and back: highway.h
//                   through_lane). Past the junction the spare lane is where who comes out of the hotel gets up to speed.
//   the hotel's road  two lanes in, two out, all of it as wide as the highway there: in from the south (inner) and from the
//                   north (outer), out to the north (inner) and to the south (outer) - no two streams share a lane.
//   the plaza       from the road's end (kPlazaE) to the car park's slab (kSlabE): each lane fans out into two gates.
//                   Model, kerbs, booths, roof: tools/tower/make_gate_plaza.py, which READS THE NUMBERS OF THIS FILE.
//
// Plaza coordinates: X metres east, Y metres north of the site's `at` (the hotel's: home.places `tower`); game x = at.x + X,
// z = at.z - Y. One rule for the road builder, the ground's shader (a kBay record of the kind `lanes`), the traffic's
// lanes, the lights and the gates' booms: change a number here and make the plaza and the road bake again.
#include <glm/glm.hpp>

#include <algorithm>

namespace vibe::gate_junction {

// ---- the roads
constexpr float kWiden = 2.4f;          // the paving's extra width each side (m): 5.5 -> 7.9 from the middle
constexpr float kFull = 56.0f;          // ... at its full width this far either side of the junction
constexpr float kTaper = 72.0f;         // ... and gone this much further on
constexpr float kInner = 1.9f, kOuter = 5.65f;      // the lanes' middles from the road's middle
constexpr float kRoadK = 1.0f;          // the hotel's road: a highway's width class (and kWiden each side: the same record)
constexpr float kCorner = 10.4f;        // its mouth's corner radius before the widening (8 m as driven round)
constexpr float kMainBack = 20.0f;      // the highway's stop lines, metres before the junction's middle

// ---- the plaza
constexpr float kSlabE = 104.0f;        // the car park's slab ends here (tools/tower/make_tower.py CPX1)
constexpr float kPlazaE = 146.0f;       // the plaza's east edge: the hotel's road ends here
constexpr float kGateIn = 113.0f;       // the booms of the ways in
constexpr float kGateOut = 119.0f;      // the booms of the ways out (further east: two cars wait before each, off the car park's aisle)
constexpr int   kGates = 4;             // a direction
constexpr float kLane0 = 3.0f, kLanePitch = 4.4f;      // the gates' lanes: the first one's middle from the axis, and from one to the next
constexpr float kLaneHalf = 1.5f;       // half a gate lane's width between its kerbs
constexpr float kHinge = 0.45f;         // a boom's post stands this far inside the island at the driver's left
constexpr float kFanW = 118.5f;         // the ways in are between their gates' kerbs from here on (they fan out from the road's end)
constexpr float kFanOutW = 122.5f;      // ... and the ways out up to here

// The middle of gate g's lane (0: next to the axis), metres from the axis; in: north of it (+Y), out: south (-Y).
constexpr float lane_y(int g) { return kLane0 + kLanePitch * float(g); }
// The gate lanes of a road lane: the inner one feeds gates 0 and 1, the outer one 2 and 3.
constexpr int road_lane_of(int g) { return g / 2; }
constexpr float kHalf = kLane0 + kLanePitch * float(kGates - 1) + kLaneHalf;      // the paving's half width at the gates

// ---- a side road without gates (Shoreside's, 2026-12-27: three quarters of all long waits on the island were at its one lane out and
// behind who turned left into it). The public road is widened as above; the side road, 6 m wide, has three lanes from the junction to
// kFanEnd: one in, and out one to the left and one to the right. u: metres along it from J; the lanes' middles from its own middle.
constexpr float kSideIn = 3.0f, kSideLeft = 0.0f, kSideRight = 3.0f;
constexpr float kSideCorner = 11.4f;    // its corners: rounder than the plazas', the lanes that turn right lie further out on a narrow road (a mouth's record holds 14.5 m from the axis)
constexpr float kSideLane = 1.5f;       // ... and further on, one lane each way
constexpr float kFanFull = 48.0f, kFanEnd = 66.0f;      // three lanes up to here; one each way from here on
constexpr float kFanWiden = 3.0f;       // the paving's extra width each side there, in the road's own measure (highway.h width class: 0.545 of it in metres)
constexpr float kFanAt = 35.0f;         // the middle of the record that widens it
constexpr float kJoinIn = 24.0f;        // the turn in from the near side ends here, the other one kJoinApart further on
constexpr float kJoinApart = 6.0f;      // (a lane's end joins the nearest lane: two that end at one point would join each other)
inline float fan(float u) { const float t = std::clamp((u - kFanFull) / (kFanEnd - kFanFull), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// THE CAMBER runs out over the plaza's first metres: the road falls 2 % from its middle to its edge, the plaza is level. How far
// the paving lies below the plaza's level at (X, Y).
constexpr float kCamber = 0.02f, kCamberOut = 10.0f;
inline float fall(float X, float Y) {
    const float t = std::clamp((X - (kPlazaE - kCamberOut)) / kCamberOut, 0.0f, 1.0f);
    return kCamber * std::min(std::abs(Y), 5.5f * kRoadK + kWiden) * t * t * (3.0f - 2.0f * t);
}

// How far the highway is widened `v` metres along it from the junction (each side).
inline float widen(float v) {
    const float t = std::clamp((std::abs(v) - kFull) / kTaper, 0.0f, 1.0f);
    return kWiden * (1.0f - t * t * (3.0f - 2.0f * t));
}
// ... and how far the northbound's through lane lies from the road's middle there.
inline float through(float v) { return kInner + (kOuter - kInner) * widen(v) / kWiden; }

// ---- a place that has such a junction: where its plaza's numbers count from, and what lies behind the gates
struct Site {
    bool gates = true;              // false: the junction alone, on a narrow side road (kSideIn); nothing below counts then
    glm::vec3 at{0.0f};             // X = Y = 0 of the plaza
    float level = 0.0f;             // the paving's surface there
    float aisle = 100.0f;           // X: the aisle everybody drives into behind the gates, northward (the hotel's: tools/tower/make_tower.py)
    // the way out comes up that aisle from the south (0) - or along the road itself, eastward at Y `out_y`, and the gates' lanes
    // branch off it to the right, the furthest first, at X out_x[g]
    float out_y = 0.0f;
    float out_x[kGates]{};
    float yard_x = 0.0f;            // X where a yard's way out crosses the road's middle (the airbase's bus station: engine/bus_station.h kOutX); 0: none
};

}  // namespace vibe::gate_junction
