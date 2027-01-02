#pragma once
#include "engine/jobs.h"
#include "npc/foot_height.h"
#include "npc/npc.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vibe {

// Placement history stays with the simulation slot, even when only a
// handful of the views in a large town are standing close to the camera.
class NpcFeet {
    struct Contact {
        float shown = npc::kNoSolid;
        float x = 1e9f, z = 1e9f, distance = 1e9f, relief = npc::kNoSolid;
    };
    std::array<Contact, npc::kMaxViews> history_{};

public:
    // The world is between physics steps. All three probes are read-only.
    // Join before the views are consumed by injury and animation code.
    template<class Solid, class Ground, class Close>
    void place(std::vector<npc::View>& views, float dt, glm::vec3 eye, bool use_relief,
               const Solid& solid, const Ground& ground, const Close& close) {
        struct Work { int slot; float distance; };
        std::array<Work, npc::kMaxViews> active;
        int count = 0;
        const int limit = int(std::min(views.size(), history_.size()));
        for (int i = 0; i < limit; ++i) {
            const auto& v = views[i];
            // (and who sits down, gets up, sets something down or picks it up: he stands on the same floor. Without it he was at the simulation's
            //  height for as long as that took - the fuel station's shoppers hopped 10 cm up and down again at every thing they took off a shelf)
            const bool on_floor = v.act == npc::Act::None || v.act == npc::Act::SitDown || v.act == npc::Act::StandUp || v.act == npc::Act::PutDown || v.act == npc::Act::PickUp;
            const bool walking = v.kind == npc::Kind::Person && !v.hidden && on_floor &&
                (v.pose == npc::Pose::Stand || v.pose == npc::Pose::Walk ||
                 v.pose == npc::Pose::Work || v.pose == npc::Pose::Run);
            const float distance = walking ? glm::distance(v.pos, eye) : 1e9f;
            if (distance > 150.f) { history_[i] = {}; continue; }
            active[count++] = {i, distance};
        }
        // Split the expensive probes, not the sparse array of possible IDs.
        jobs::parallel_for(count, 4, [&](int first, int end) {
            for (int j = first; j < end; ++j) {
                const auto [i, distance] = active[j];
                auto& p = views[i].pos;
                auto& h = history_[i];
                // (on a stair or in a bus: 0.4 m of the way up he was held on the ground under it, then put up at once)
                if (views[i].mood & npc::kOwnFloor) {
                    h.x = h.z = h.distance = 1e9f;
                    h.relief = npc::kNoSolid;
                    p.y = h.shown = npc::foot_follow(h.shown, p.y, dt);
                    continue;
                }
                const float floor = solid(p);
                const float g = ground(p.x, p.z);
                if (!use_relief || distance >= 60.f) {
                    h.x = h.z = h.distance = 1e9f;
                    h.relief = npc::kNoSolid;
                } else if (std::abs(h.x - p.x) > .03f || std::abs(h.z - p.z) > .03f ||
                           std::abs(h.distance - distance) > 1.f) {
                    h.x = p.x;
                    h.z = p.z;
                    h.distance = distance;
                    h.relief = close(p.x, p.z, g, distance);
                    if (h.relief > npc::kNoSolid * .5f) {
                        auto sample = [&](float x, float z) {
                            const float s = close(x, z, ground(x, z), distance);
                            return s <= npc::kNoSolid * .5f ? h.relief : s;
                        };
                        const float r = npc::kFootprint;
                        h.relief = npc::footprint_mean(h.relief, sample(p.x+r, p.z), sample(p.x-r, p.z),
                                                       sample(p.x, p.z+r), sample(p.x, p.z-r));
                    }
                }
                h.shown = npc::foot_follow(h.shown, npc::foot_height_close(p.y, g, floor, h.relief), dt);
                p.y = h.shown;
            }
        });
    }
};

} // namespace vibe
