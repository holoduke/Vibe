#pragma once
#include "engine/net/net_state.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::net {
// A PropBreak with sources 17..23 carries the host's final transform
// for a fallen prop with source 1..7. The station number is unchanged.
constexpr uint32_t kRestFlag=0x10000000u;
constexpr bool prop_rest(uint32_t to) {
    return (to>>24)>=17 && (to>>24)<=23;
}
inline void write_pose(Event& e,glm::vec3 centre,glm::quat rotation) {
    for (int k=0;k<3;++k) { e.a[k]=centre[k]; e.b[k]=rotation[k]; }
    e.v=rotation.w;
}
inline bool read_pose(const float* a,const float* b,float w,glm::vec3& centre,glm::quat& rotation) {
    const glm::quat q(w,b[0],b[1],b[2]);
    if (!std::isfinite(a[0]+a[1]+a[2]) || !(std::abs(glm::dot(q,q)-1.f)<=.002f)) return false;
    centre={a[0],a[1],a[2]};
    rotation=glm::normalize(q);
    return true;
}
} // namespace vibe::net
