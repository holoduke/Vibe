#pragma once
#include "engine/net/net_state.h"
#include "engine/car_crashfx.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::net {

// Use the same piece numbering as the damage bitset. Only send the
// transform at separation. Detached bodies then run on local physics.
inline Event release_pose(uint32_t owner,uint16_t key,int piece,glm::vec3 centre,glm::quat rotation) {
    Event e{};
    e.kind=Event::CarFx; e.from=owner;
    e.to=crashfx::pack_to(key,crashfx::kReleasePose,piece,1);
    for (int k=0;k<3;++k) { e.a[k]=centre[k]; e.b[k]=rotation[k]; }
    e.v=rotation.w;
    return e;
}

struct ReleasePose {
    glm::vec3 centre{0};
    glm::quat rotation{1,0,0,0};
    bool valid=false;
    bool receive(const Event& e) {
        const auto info=crashfx::unpack_to(e.to);
        if (!event_is_sane(e) || e.kind!=Event::CarFx ||
            info.what!=crashfx::kReleasePose || !crashfx::event_ok(info)) return false;
        glm::quat q(e.v,e.b[0],e.b[1],e.b[2]);
        if (std::abs(glm::dot(q,q)-1.f)>.002f) return false;
        rotation=glm::normalize(q);
        centre={e.a[0],e.a[1],e.a[2]};
        valid=true;
        return true;
    }
    void take(glm::vec3& p,glm::quat& q) {
        if (valid && glm::distance(p,centre)<5.f) { p=centre; q=rotation; }
        valid=false;
    }
};
} // namespace vibe::net
