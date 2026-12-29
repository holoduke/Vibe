#pragma once
// INTO A BUS, ONTO A SEAT AND OUT AGAIN (2026-12-28; no engine types; tests/test_bus_ride.cpp; who does it: npc/npc_bus_ride.cpp)
//
// The owner: "proper realistic bus animation with actually people taking a seat somewhere inside. And getting out realistically."
// Everything here is in the bus's own metres: x to its right, y up from its wheels, z BACK, so that a heading of 0 looks the way
// it drives (npc::View::yaw). The measures are tools/bus/make_bus.py's: keep in step.
//
//   queue(n)   where the n-th in the line waits: beside the door on its rear side, the way out of it stays free
//   inside()   the way between the pavement and the feet of a seat: over the step, round the corner into the aisle, along it and
//              into the row - one stands BEFORE a seat to sit down on it, not beside it
//   way_in     from where somebody stands to his seat; way_out from it to the pavement, walking on
//   pick_seat  a pair of one's own while there is one, by the window most of all; else the seat beside somebody, on the aisle
#include "npc/seat_trip.h"
#include <cstdint>

namespace vibe::npc::busride {

constexpr int kSeats=24;                                              // six rows of 2 + 2: from the left window to the right one, the front row first
constexpr float kFloor=.62f, kStepTop=.40f, kCushion=1.06f;           // m over the road
constexpr float kDoor=-2.65f;                                         // the door's middle, on the right
constexpr float kBefore=.30f;                                         // m: the feet of somebody about to sit down, before the cushion's middle
constexpr float kApart=1.9f;                                          // s between two people in the doorway

inline bool seat_there(int k) { return k>=0 && k<kSeats && !(k/4==0 && k%4>=2); }      // (the door's place has none)
inline bool window(int k) { return k%4==0 || k%4==3; }
inline float seat_x(int k) { constexpr float x[4]={-.85f,-.40f,.40f,.85f}; return x[k&3]; }
inline float seat_z(int k) { return -(2.2f-.8f*float(k/4)); }
inline glm::vec3 before_seat(int k) { return {seat_x(k),kFloor,seat_z(k)-kBefore}; }

// The pavement beside it: how far its edge is from the bus's middle, and the heights of the road and of its top over the bus's wheels.
struct Kerb { float edge=2.4f, road=0, top=.14f; };
inline glm::vec3 queue(int n, const Kerb& k) { return {k.edge+.45f+.65f*float(n/5),k.top,kDoor+1.15f+.75f*float(n%5)}; }

inline Passenger seated(int k) {
    Passenger r{{seat_x(k),kFloor,seat_z(k)},0,0,true,kCushion-kFloor};
    r.own_floor=r.aboard=true;
    return r;
}

struct Point { glm::vec3 at; float pace; };      // pace: on the way to it, coming in
constexpr int kInside=6;
inline void inside(int k, const Kerb& kerb, Point (&q)[kInside]) {
    const glm::vec3 feet=before_seat(k);
    q[0]={{1.46f,kerb.road,kDoor},1.15f};
    q[1]={{.95f,kStepTop,kDoor},.5f};      // (a high step, with a hand on the rail: npc/handholds.h)
    q[2]={{.45f,kFloor,kDoor},.5f};
    q[3]={{0,kFloor,std::min(-2.40f,feet.z)},.9f};
    q[4]={{0,kFloor,feet.z},1.f};
    q[5]={feet,.75f};
}

// door: the moment he is in the doorway. clear: he is out of the next one's way, still walking (the trip has another stride after it).
struct Ride { SeatTrip trip; float door=0, clear=0; };

inline Ride way_in(int k, glm::vec3 from, const Kerb& kerb) {
    Ride o;
    o.trip.start={0,0};
    o.trip.to=seated(k);
    auto& w=o.trip.way;
    w.begin(from);
    if (from.x>kerb.edge+.1f) {      // down off the pavement
        w.to({kerb.edge,kerb.top,glm::mix(from.z,kDoor,.5f)},1.1f);
        w.to({kerb.edge-.30f,kerb.road,glm::mix(from.z,kDoor,.72f)},1.f);
    }
    Point q[kInside];
    inside(k,kerb,q);
    int in_door=0;      // (counted here: before a front seat two of the points inside are one)
    for (int i=0;i<kInside;++i) { w.to(q[i].at,q[i].pace); if (i==1) in_door=w.n-1; }
    o.door=o.clear=o.trip.passes(in_door);
    return o;
}
// Somebody who is already on his way to the door does not stop to begin: the way as if he had set off a little further back, and
// how much of it he has had.
struct Start { glm::vec3 from; float at; };
inline Start set_off(int k, glm::vec3 from, float speed, const Kerb& kerb) {
    if (speed<.6f) return {from,0};
    const auto w=way_in(k,from,kerb).trip.way;
    const glm::vec3 d=w.at[1]-w.at[0];
    const float pace=glm::length(glm::vec2(d.x,d.z))/(w.when[1]-w.when[0]);
    return {from-d/glm::length(glm::vec2(d.x,d.z))*pace*TimedWay::kBlend,2*TimedWay::kBlend};
}
inline Ride way_out(int k, const Kerb& kerb) {
    Ride o;
    o.trip.end={0,0};
    o.trip.from=seated(k);
    Point q[kInside];
    inside(k,kerb,q);
    auto& w=o.trip.way;
    w.begin(q[kInside-1].at);
    for (int i=kInside-2;i>=0;--i) w.to(q[i].at,q[i+1].pace);
    o.door=o.trip.passes(w.n-2);
    w.to({kerb.edge-.30f,kerb.road,kDoor-.1f},1.1f);
    w.to({kerb.edge+.02f,kerb.top,kDoor-.2f},1.f);
    w.to({kerb.edge+.75f,kerb.top,kDoor-.65f},1.25f);
    o.clear=o.trip.passes(w.n-1);
    w.to({kerb.edge+1.35f,kerb.top,kDoor-1.5f},1.3f);
    return o;
}
// Who gets up first when several get off: the front rows, and who sits on the aisle before his neighbour.
inline int turn_out(int k) { return k/4*2+(window(k) ? 1 : 0); }

// -1: it is full. `taken`: a bit a seat; `salt`: whoever asks.
inline int pick_seat(uint32_t taken, uint32_t salt) {
    int best=-1;
    float most=-1e9f;
    for (int k=0;k<kSeats;++k) {
        if (!seat_there(k) || (taken>>k&1u)) continue;
        const int beside=k^1;
        const bool alone=!(taken>>beside&1u);
        uint32_t h=(salt*2654435761u)^(uint32_t(k)*40503u); h^=h>>15; h*=2246822519u; h^=h>>13;
        const float score=2.5f*float(h&1023u)/1023.f+(alone ? 4.f : 0.f)+(window(k) ? (alone ? 1.6f : -3.f) : 0.f);
        if (score>most) { most=score; best=k; }
    }
    return best;
}

}  // namespace vibe::npc::busride
