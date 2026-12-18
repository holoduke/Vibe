#pragma once

#include "anim/skeleton_def.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace vibe::anim::impact {

// Same order as the physical parts in ragdoll.cpp. Sample only the person
// being hit. Use the model rotation and scale, never the world translation
// (the simulation already supplies the pedestrian's velocity).
using Parts = std::array<glm::vec3,11>;
inline bool sample(const Rig& rig, std::span<const glm::mat4> pose, const glm::mat3& basis, Parts& out) {
    using R = Role;
    constexpr R ends[][2] = {
        {R::LeftUpLeg,R::RightUpLeg},{R::Spine,R::Neck},{R::Neck,R::Head},
        {R::LeftArm,R::LeftForeArm},{R::RightArm,R::RightForeArm},
        {R::LeftForeArm,R::LeftHand},{R::RightForeArm,R::RightHand},
        {R::LeftUpLeg,R::LeftLeg},{R::RightUpLeg,R::RightLeg},
        {R::LeftLeg,R::LeftFoot},{R::RightLeg,R::RightFoot}
    };
    static_assert(std::size(ends)==std::tuple_size_v<Parts>);
    for (size_t i=0;i<out.size();++i) {
        const int a=rig[ends[i][0]], b=rig[ends[i][1]];
        if (size_t(a)>=pose.size() || size_t(b)>=pose.size()) return false;
        out[i]=basis*(glm::vec3(pose[a][3]+pose[b][3])*.5f);
    }
    return true;
}

inline glm::vec3 limit(glm::vec3 v, float speed) {
    const float l2=glm::dot(v,v);
    return l2>speed*speed ? v*(speed/std::sqrt(l2)) : v;
}

// A change of clip or detail level can move a joint instantly. Reject
// that sample without losing the opposite arm's or planted leg's motion.
inline Parts carry(const Parts& before, const Parts& now, float dt, glm::vec3 walk) {
    Parts out;
    out.fill(walk);
    if (!(dt>=.001f && dt<=.10f)) return out;
    const auto pelvis=now[0]-before[0];
    if (!(glm::dot(pelvis,pelvis)<.16f*.16f)) return out;
    for (size_t i=1;i<out.size();++i) {
        const auto d=now[i]-before[i]-pelvis;
        if (glm::dot(d,d)<.18f*.18f)
            out[i]+=limit(d/dt,i<3 ? 1.4f : 3.8f);
    }
    return out;
}

// Stagger the legs according to which shin met the bumper first. Only
// exchange speed between matching left/right masses. A tall front meets
// the whole body at once, so it gets no extra rotation over the bonnet.
inline void sweep(glm::vec3* v, const glm::vec3* centres, glm::vec3 gain, float edge) {
    const float speed=glm::length(gain);
    if (!(speed>.01f) || edge>=1.5f) return;
    const auto direction=gain/speed;
    const float lead=glm::dot(centres[10]-centres[9],direction);
    const float leverage=std::clamp((1.5f-edge)/.7f,0.f,1.f);
    const auto shift=direction*(std::clamp(lead/.24f,-1.f,1.f)*std::min(speed*.145f,1.8f)*leverage);
    v[9]+=shift; v[10]-=shift;
    v[7]+=shift*.55f; v[8]-=shift*.55f;
}

// A short, damped reach relative to the moving rib cage. The nearer
// forearm folds in, the other opens to break the fall. Stop driving the
// arms well before the physical get-up test can run.
inline constexpr float kRelease=.49f;
inline glm::vec3 brace(float age, float dt, bool guard, float side, glm::vec3 up,
                       glm::vec3 right, glm::vec3 forward, glm::vec3 offset, glm::vec3 relative) {
    const float delay=guard ? .045f : .092f;
    if (!(age>delay && age<kRelease && dt>0.f)) return {};
    const float attack=glm::smoothstep(delay,delay+.078f,age);
    const float release=1.f-glm::smoothstep(guard ? .25f:.31f,kRelease,age);
    const auto target=guard ? forward*.23f + right*(side*.16f) + up*.11f
                            : forward*.18f + right*(side*.41f) - up*.17f;
    const auto error=target-offset;
    // At high relative speeds let an external collision take precedence.
    const float free=1.f-glm::smoothstep(3.f,6.f,glm::length(relative));
    const auto accel=limit(error*128.f-relative*15.f,32.f);
    return accel*(std::min(dt,.04f)*attack*release*free);
}
} // namespace vibe::anim::impact
