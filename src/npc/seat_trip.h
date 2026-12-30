#pragma once
// ONTO A SEAT AND OFF IT, BY THE CLOCK (2026-12-28; no engine types; tests/test_taxi.cpp, tests/test_bus_ride.cpp)
//
// A walk (npc/timed_way.h) with a seat at one end or at both: up from the seat, a turn on the spot, the walk, a turn, down on the
// other seat. `at(s)` is where the passenger is after s seconds; with `back` the same trip is made the other way round, s being what
// is still to go. Who uses it: the passengers of the jet (npc/regional.h) and everybody who takes a bus (npc/bus_ride.h).
#include "npc/timed_way.h"

namespace vibe::npc {

struct Passenger {
    glm::vec3 pos;
    float yaw, speed;
    bool visible;
    float seat_lift=0, progress=1;      // seated: the hips are so high over `pos`; under 1: how far the sit or stand clip is
    bool rising=false;
    glm::vec3 feet{}, aim{};            // during that clip: where he stands, and the cushion
    bool own_floor=false;               // on a stair, in a cabin or a bus: `pos` is the floor there, whatever the ground is
    bool aboard=false;                  // in the bus: moves with it
};

struct SeatTrip {
    static constexpr float pi=3.14159265f, kSit=2.4f, kTurn=.7f;
    struct End { float sit=kSit, turn=kTurn; };      // {0,0}: no seat there, the walk just begins or ends
    End start, end;
    Passenger from{}, to{};
    TimedWay way;

    static float ease(float x) { x=std::clamp(x,0.f,1.f); return x*x*(3-2*x); }
    float walk_from() const { return start.sit+start.turn; }
    float walk_to() const { return walk_from()+way.total(); }
    float total() const { return walk_to()+end.turn+end.sit; }
    float passes(int k) const { return walk_from()+way.when[k]; }      // which moment of the trip passes point k of the way

    Passenger at(float s, bool back=false) const {
        if (s<=0 && start.sit>0) return from;
        if (s>=total() && end.sit>0) return to;
        const float walked=s-walk_from(), left=way.total()-walked;
        if (walked>0 && left>0) {
            const auto q=way.step(walked);
            return {q.pos,way.facing(walked)+(back ? pi : 0),glm::length(q.velocity),true};
        }
        const bool first=walked<=0;
        const End& e=first ? start : end;
        const float heading=way.facing(first ? 0 : way.total())+(back ? pi : 0);
        const glm::vec3 feet=first ? way.at[0] : way.at[way.n-1];
        if (e.sit<=0) return {feet,heading,0,true};
        const float off=first ? -walked : -left;      // seconds away from the walk
        const Passenger& seat=first ? from : to;
        Passenger r=seat;
        r.yaw=heading+std::remainder(seat.yaw-heading,2*pi)*ease(off/(e.turn+.35f*e.sit));
        r.feet=feet;
        r.speed=0;
        if (off<=e.turn) { r.pos=feet; r.seat_lift=0; return r; }
        const float u=std::clamp((off-e.turn)/e.sit,0.f,1.f);
        r.aim=seat.pos+glm::vec3(0,seat.seat_lift,0);
        r.pos=glm::mix(feet,seat.pos,ease(u));
        r.rising=first!=back;
        r.progress=r.rising ? std::min(1-u,.9999f) : u;      // (1 is on his seat: up on his feet he is off it - one picture showed him sitting in the air before it)
        return r;
    }
};

}  // namespace vibe::npc
