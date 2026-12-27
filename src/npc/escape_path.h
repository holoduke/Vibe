#pragma once
#include "npc/vehicle_space.h"
#include <vector>

namespace vibe::npc {
// A person starting inside the bumper margin may move out of it.
// Never move farther into a vehicle, a bystander or a parked car.
struct EscapePath {
    uint32_t self;
    std::vector<const VBox*> nearby;
    EscapePath(const VehicleSpace* space,uint32_t key,glm::vec3 at) : self(key) {
        if (space) space->around({at.x,at.z},kVsMaxHalf+3.f,nearby);
    }
    bool clear(glm::vec3 from,glm::vec3 to) const {
        const auto candidate=vs_box(self,to,0,.20f,.20f,0,kVsPerson);
        for (auto* box:nearby) {
            if (box->key==self) continue;
            const float gap=vs_gap(candidate,*box);
            if (gap<0 && gap<vs_gap(vs_box(self,from,0,.20f,.20f,0,kVsPerson),*box)-.0001f) return false;
        }
        return true;
    }
};
} // namespace vibe::npc
