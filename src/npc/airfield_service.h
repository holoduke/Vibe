#pragma once
#include "npc/charter.h"
#include "npc/taxi.h"

namespace vibe::npc {

// The approach from the passenger stand to hold A needs the full wing
// clearance, including when traffic has not yet started to move.
inline bool blocks_regional_connector(glm::vec3 p) {
    return std::abs(p.x-1300.f)<14 && p.z>-531 && p.z<-367 && std::abs(p.y-66)<5;
}

// The charter's aircraft and home's own traffic share the taxiway, the
// connector to the stand and the runway. True: the runway is the charter's.
inline bool step_charter(CharterLine& line, TaxiSim& taxi, float dt, bool occupied, bool connectorBlocked) {
    const bool runwayFree = !occupied && !taxi.runway_held();
    // Ask on final, with over a minute left for a conflicting jet to clear.
    // The distant arrival does not close the field for several minutes.
    const bool request = (line.home_final() && runwayFree) || line.home_moving() ||
                         (line.home_leaves() && runwayFree && !connectorBlocked);
    const bool granted = taxi.reserve_connector(request);
    line.home = {runwayFree, granted && !connectorBlocked};
    line.step(std::clamp(dt,0.f,.5f));
    return (line.home_final() && runwayFree) || line.home_holds();
}

} // namespace vibe::npc
