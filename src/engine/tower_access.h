#pragma once

#include "engine/hotel_junction.h"
#include "npc/medic.h"

namespace vibe::tower {

// Match the commuter lanes in island_traffic.cpp and the two ramps in
// tools/tower/hotel.py. Local +z is south. The centre crossing is a
// footpath with lamp posts, so enter along the north edge and leave south.
// Through the plaza by its second gate each way (engine/hotel_junction.h): from
// either lane of the road in, and on to the lane that turns north, to the hospital.
inline void add_ambulance_access(npc::MedicSite& site, glm::vec3 origin) {
    const float gate = hotel_junction::lane_y(1);
    auto p = [origin](float x,float z,float y=.06f) { return origin + glm::vec3(x,y,z); };
    for (int i=0; i<=5; ++i) {
        const float x = i ? 21.25f + 15.5f*(i-1) : 6.25f;
        const float left = i ? x-7.75f : -84.f;
        const float right = i == 5 ? hotel_junction::kGateIn : i ? x+7.75f : 13.5f;
        auto& way = site.access.emplace_back();
        way.area = {origin.x+left,origin.z-76.f,origin.x+right,origin.z+76.f};
        way.entry = {p(hotel_junction::kPlazaE-8.f,-.5f*(gate+hotel_junction::kOuter)),p(hotel_junction::kFanW,-gate),
                     p(107,-gate),p(102,-gate-1.8f),p(100,-gate-6.5f),p(100,-59),p(98,-65),p(93,-67),p(x+7,-67),p(x+2,-65),p(x,-60)};
        if (i == 0) {
            // The western aisle leads to the porte cochere. Stop on the
            // kerb side with the through lane and the red carpet clear.
            way.entry.insert(way.entry.end(), {p(x,-21),p(x,-17),p(4,-15.5f,.21f),
                p(-13,-15.5f,.21f),p(-18,-14,.21f),p(-19.8f,-10,.21f)});
            way.stops = {p(-19.8f,5,.21f),p(-19.8f,-5,.21f)};
            way.exit = {p(-19.8f,10,.21f),p(-18,14,.21f),p(-13,15.5f,.21f),
                        p(4,15.5f,.21f),p(x,17),p(x,21)};
        } else {
            // The marked bays belong to commuters. Pull to the right of
            // the aisle itself, keeping the middle zebra crossing free.
            for (int z=50; z>=-50; z-=10)
                if (z) way.stops.push_back(p(x-1.6f,float(z)));
        }
        way.exit.insert(way.exit.end(), {p(x,60),p(x+2,65),p(x+7,67),p(93,67),
            p(98,65),p(100,59),p(100,gate+6.5f),p(102,gate+1.8f),p(107,gate),p(hotel_junction::kFanOutW,gate),
            p(hotel_junction::kPlazaE-6.f,.5f*(gate+hotel_junction::kInner)),p(hotel_junction::kPlazaE,hotel_junction::kInner)});
    }
}

} // namespace vibe::tower
