// WHO HOLDS ON TO SOMETHING (2026-12-28, the owner: "Should people not use their arms to hold? ... People skip stairs"): npc/handholds.h
// says what there is to hold and where the feet go; here it is given to the body that is drawn.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/hold_on.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/state/airfield.h"
#include "anim/character_animator.h"
#include "engine/airfield.h"
#include "engine/globe.h"
#include "npc/handholds.h"
#include "npc/npc.h"

#include <algorithm>
#include <cstdlib>

namespace vibe {

void HoldOnSys::people(const npc::View& v, const glm::mat4& model, anim::CharacterAnimationInput& in) const {
    if (in.lod > 1 || in.seated || in.action_clip >= 0) return;
    static const bool kOff = std::getenv("VIBE_NO_HOLD_ON") != nullptr;      // VIBE_NO_HOLD_ON=1: over stairs and into a bus as over a floor, the arms hanging (to compare)
    if (kOff) return;
    npc::Aid aid;
    const int own = (v.id * 2654435761u >> 27) % 4u ? 1 : 0;                  // (most of them the right hand)
    const int lead = (in.hold_hands >> own) & 1u ? own ^ 1 : own;
    const bool there = (globe::current().home && npc::handholds::airfield(eng.sys<CharterSys>().seen(), v.pos, v.yaw, lead, aid)) ||
                       (eng.npc_ && eng.npc_->bus_aid(v.pos, v.yaw, aid)) ||
                       std::any_of(flights_.begin(), flights_.end(), [&](const auto& f) { return npc::handholds::flight(f.second, v.pos, v.yaw, aid); });
    if (!there) return;
    in.footholds = aid.feet;
    if (!in.hold_hands) in.hold_halflife = .15f;      // (they reach for it and let go of it in no hurry)
    const glm::mat4 inv = glm::inverse(model);
    for (int h = 0; h < 2; ++h) {
        if (!aid.hand[h].kind || ((in.hold_hands >> h) & 1u)) continue;
        const auto p = npc::handholds::palm(aid.hand[h], h, glm::vec3(inv * glm::vec4(aid.hand[h].at, 1.f)));
        if (!p.ok) continue;
        in.hold_hands |= uint8_t(1u << h);
        in.hold_grip[h] = p.grip; in.hold_fingers[h] = p.fingers; in.hold_palm[h] = p.palm; in.hold_curl[h] = p.curl; in.hold_elbow[h] = p.elbow;
        in.hold_posed = false;
    }
}

} // namespace vibe
