#pragma once
#include "npc/regional.h"
#include "npc/taxi.h"

namespace vibe::npc {

// The approach from the passenger stand to hold A needs the full wing
// clearance, including when traffic has not yet started to move.
inline bool blocks_regional_connector(glm::vec3 p) {
    return std::abs(p.x-1300.f)<14 && p.z>-531 && p.z<-367 && std::abs(p.y-66)<5;
}

// The stand, taxiway and runway share one clock. A daylight session can
// begin with an aircraft already at the gate. Subsequent visits always
// enter from 20 km out. Never spawn the first visit on top of a vehicle.
inline bool step_regional(Regional& f, TaxiSim& taxi, float dt, float hour,
                          bool occupied, bool connectorBlocked) {
    using R = Regional;
    const bool daylight = hour >= 6.f && hour < 21.f;
    if (f.phase == R::Away && !f.journey && f.t == 0.f && daylight && !connectorBlocked) {
        ++f.journey;
        f.p = {1300.f,R::ground,-514.f};
        f.start(R::Stand);
    }
    const bool runwayFree = !occupied && !taxi.runway_held();
    const bool leaving = f.phase == R::Stand && f.t >= R::visit;
    // The distant arrival does not close the field for several minutes.
    // Ask on final, with over a minute left for a conflicting jet to clear.
    const bool final = f.phase == R::Approach && f.p.x <= 6400.f;
    const bool crossing = (final && runwayFree) || (f.phase >= R::Roll && f.phase <= R::Apron) ||
                          f.phase == R::Push || f.phase == R::LineUp;
    const bool request = crossing || (leaving && runwayFree && !connectorBlocked);
    const bool granted = taxi.reserve_connector(request);
    // A landing aircraft may already hold the strip when we reach final.
    // Leave its exit open and allow it to clear before the decision point.
    const bool remote = f.phase == R::Approach && f.p.x > 2400.f;
    const bool wait = f.phase == R::Stand && !leaving;
    f.step(std::clamp(dt,0.f,.5f),hour,!remote && !runwayFree,
           wait || connectorBlocked || !granted);
    if (f.phase == R::Approach) return f.p.x <= 6400.f && runwayFree;
    if (f.phase == R::Missed) return f.p.y < R::ground+65.f;
    return f.held();
}

} // namespace vibe::npc
