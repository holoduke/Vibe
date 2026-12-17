#pragma once
#include "engine/net/net_state.h"
#include "engine/net/debris_rest.h"
#include "engine/car_crashfx.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::net {

// Use the damage bitset numbering. Each machine simulates the flight
// between the owner's release and final resting transforms.
inline Event release_pose(uint32_t owner,uint16_t key,int piece,glm::vec3 centre,glm::quat rotation,bool at_rest=false) {
    Event e{};
    e.kind=Event::CarFx; e.from=owner;
    e.to=crashfx::pack_to(key,at_rest ? crashfx::kRestPose:crashfx::kReleasePose,piece,1);
    write_pose(e,centre,rotation);
    return e;
}

struct ReleasePose {
    glm::vec3 centre{0};
    glm::quat rotation{1,0,0,0};
    bool valid=false,rest_sent=false;
    float wait=0;
    // Pose and launch velocities are separate messages. A loss bit
    // can arrive before either one. Allow a short reorder window, then
    // use the best available transform even when a message is missing.
    bool ready(bool motion,float dt) {
        if (valid && motion) return true;
        wait+=std::clamp(dt,0.f,.1f);
        return wait>=.10f;
    }
    bool receive(const Event& e) {
        const auto info=crashfx::unpack_to(e.to);
        if (!event_is_sane(e) || e.kind!=Event::CarFx ||
            info.what!=crashfx::kReleasePose || !crashfx::event_ok(info)) return false;
        if (!read_pose(e.a,e.b,e.v,centre,rotation)) return false;
        valid=true;
        return true;
    }
    void take(glm::vec3& p,glm::quat& q) {
        if (valid && glm::distance(p,centre)<5.f) { p=centre; q=rotation; }
        valid=false;
        wait=0;
    }
};
} // namespace vibe::net
