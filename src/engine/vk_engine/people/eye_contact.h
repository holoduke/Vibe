#pragma once
#include <glm/glm.hpp>
#include <optional>

namespace vibe::eye_contact {
// Supply the interpolated eyes of the people in the scene. The view can
// orbit independently, even during a conversation or a shoulder switch.
struct Glance {
    glm::vec3 target;
    float weight;
    bool fallback;
};
inline Glance player(glm::vec3 head,glm::vec3 eye,bool seated,bool guard) {
    const auto d=eye-head;
    const float d2=glm::dot(d,d);
    const float close=seated?3.5f:4.5f;
    if (guard && !seated && d2<25.f*25.f) return {eye,3.f,false};
    if (d2<close*close) return {eye,1.6f,false};
    // A passing car, a conversation or a task wins over a distant glance.
    return {eye,d2<9.f*9.f?1.f:0.f,true};
}

template<class Avatars>
std::optional<glm::vec3> nearest(glm::vec3 head,unsigned self,glm::vec3 playerEye,const Avatars& others) {
    std::optional<glm::vec3> best;
    float best2=30.f*30.f;
    auto consider=[&](glm::vec3 p) {
        const auto d=p-head;
        const float d2=glm::dot(d,d);
        if (d2>.25f && d2<best2) { best2=d2; best=p; }
    };
    consider(playerEye);
    for (const auto& a:others) if (a.id && a.id!=self && a.present) consider(a.eye);
    return best;
}
} // namespace vibe::eye_contact
