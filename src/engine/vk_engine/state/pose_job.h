#pragma once
// ONE PERSON'S POSE BEING FINISHED ON A JOB THREAD (2027-01-02, the owner: "we need many people and still high fps", "a ms is a ms").
// From the animator's joints to what is drawn - the body's own limbs, the limb guard, the joints' limits, the fingers: BodySys::pose_finish,
// body_push_pose - was done one after the other in the engine's own buffers (body_R_, body_P_, body_Pb_, body_rows_), 12 us a person. Each
// person now has buffers of his own, and they are finished several at a time (BodySys::pose_finish_all). What has an order stays on the
// main thread, in the same order as before (BodySys::pose_take): loose cloth and long hair, and the place in the card's palette.
#include "anim/limb_guard.h"
#include <glm/glm.hpp>
#include <vector>

namespace anim { class CharacterAnimator; struct CharacterAnimationInput; }

namespace vibe {

struct PoseJobWork {
    std::vector<glm::mat3> R;
    std::vector<glm::vec3> P, Pb;
    std::vector<glm::vec4> rows;
    const anim::limb::World* guard = nullptr;      // (as VulkanEngine::limb_guard_pending_)
    const void* key = nullptr;                     // (as LimbGuardState::key)
    bool sway = false;                             // its loose cloth is still to come: pose_take
};

// Who is to be finished, and into what.
struct PoseFinish {
    anim::CharacterAnimator* a = nullptr;
    const anim::CharacterAnimationInput* in = nullptr;
    const anim::limb::World* world = nullptr;
    int build = 0;
    PoseJobWork* to = nullptr;
};

// The one this thread is at; nullptr: the engine's own buffers, as always on the main thread outside pose_finish_all.
extern thread_local PoseJobWork* t_pose_job;

}  // namespace vibe
