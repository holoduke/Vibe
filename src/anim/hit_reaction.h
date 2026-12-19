#pragma once

#include "anim/skeleton_def.h"
#include "game/hit_site.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

// Keep the capsule selected by the hit test even if the actor has turned,
// crossed an arm over the torso or taken another stride since contact.
inline Role struck_joint(bodyhit::Zone zone) {
    using Z = bodyhit::Zone;
    switch (zone) {
    case Z::Head: return Role::Head;
    case Z::Chest: return Role::Spine2;
    case Z::Abdomen: return Role::Spine;
    case Z::LeftArm: return Role::LeftArm;
    case Z::RightArm: return Role::RightArm;
    case Z::LeftForearm: return Role::LeftForeArm;
    case Z::RightForearm: return Role::RightForeArm;
    case Z::LeftHand: return Role::LeftHand;
    case Z::RightHand: return Role::RightHand;
    case Z::LeftThigh: return Role::LeftUpLeg;
    case Z::RightThigh: return Role::RightUpLeg;
    case Z::LeftShin: return Role::LeftLeg;
    case Z::RightShin: return Role::RightLeg;
    case Z::LeftFoot: return Role::LeftFoot;
    case Z::RightFoot: return Role::RightFoot;
    default: return Role::Count;
    }
}

// The immediate impulse is handled by the flinch and the joint springs.
// The voluntary catch starts from rest and peaks later. A new hit adds to
// the same response without rewinding the first or allocating a clip.
class HitReaction {
    struct Pulse {
        glm::vec4 value{}, velocity{}, drive{};
        void add(glm::vec4 peak) {
            // Normalized t^2 exp(-t) has its maximum at t = 2.
            drive += peak * 3.694528f;
        }
        void step(float t) {
            const float e = std::exp(-t);
            value = e*(value+t*(velocity+.5f*t*drive));
            velocity = e*(velocity+t*drive);
            drive *= e;
        }
    };
    Pulse body_, arms_;
    float time_left_ = 0.f;
public:
    bool active() const { return time_left_ > 0.f; }
    void advance(float dt) {
        if (!active()) return;
        time_left_ -= dt;
        if (!active()) { *this = {}; return; }
        body_.step(dt*14.f);
        arms_.step(dt*9.5f);
    }

    // Returns the share of the initial blow that moves the whole trunk.
    float start(bodyhit::Site site, bool bump, glm::vec2 direction, float across,
                float strength, uint32_t person, uint32_t sequence) {
        const bool belly = site.zone == bodyhit::Zone::Abdomen;
        const float side = site.limb() ? float(site.side()) :
            std::abs(across) > .035f ? std::copysign(1.f,across) :
            std::abs(direction.x) > .2f ? -std::copysign(1.f,direction.x) :
            ((person^sequence)&1u ? 1.f : -1.f);
        const float style = float(((person*2654435761u + sequence*2246822519u)>>24)) / 255.f;
        const float gain = strength*(.91f+.18f*style)*(site.heavy ? 1.15f : 1.f);
        const float sink = bump ? .057f : site.leg() ? (site.distal() ? .068f : .096f) :
                           belly ? .051f : site.arm() ? .018f : .033f;
        const float shift = bump ? .063f*direction.x : -side*(site.leg() ? .064f : .012f);
        const float fold = belly ? .31f : site.leg() ? .15f : bump ? .11f : .075f;
        const float turn = site.arm() ? .21f : site.leg() ? .083f : .11f;
        const float twist = -side*turn*(.45f+.55f*direction.y) - .07f*direction.x;
        body_.add(gain*glm::vec4(sink,shift,fold,twist));
        const float near_arm = bump ? .65f : site.arm() ? 1.f : belly ? .92f : .6f;
        const float far_arm = bump ? .83f : site.arm() ? .23f : belly ? .71f : .38f;
        const float lean = side*(site.leg() ? .14f : site.arm() ? -.068f : .04f);
        arms_.add(gain*glm::vec4(side<0 ? near_arm : far_arm,side>0 ? near_arm : far_arm,
                                 lean,.11f+.075f*style));
        time_left_ = 1.65f;
        return bump ? .63f : site.leg() ? .29f : site.arm() ? .52f : belly ? .61f : .86f;
    }

    // Bound the displayed pose during rapid successive contacts.
    float sink() const { return std::min(body_.value.x,.135f); }
    float shift() const { return std::clamp(body_.value.y,-.087f,.087f); }
    float fold() const { return std::min(body_.value.z,.42f); }
    float twist() const { return std::clamp(body_.value.w,-.32f,.32f); }
    float guard(int side) const { return std::min(arms_.value[side],1.18f); }
    float lean() const { return std::clamp(arms_.value.z,-.21f,.21f); }
    float tuck() const { return std::min(arms_.value.w,.24f); }
};

} // namespace vibe::anim
