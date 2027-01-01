// LEANING INTO THE GUN (2027-01-01, the owner: "really focus on all kinds of animations ... use real video for reference"). Runs on whatever
// pose comes in - a recorded clip, the loops, the motion model's - after the upper body's layers and before the feet and the arms.
//
// Filmed from the side and measured (docs/systems/gameplay.md "Measured on real film"), ours stood straight or leaning back behind the gun:
// aiming 2 - 5 degrees back on film, firing on the run 1 back with the face up to 41 degrees at the sky - the running pose's own head, which
// nothing held once he fired. People on film are over their front foot whatever they do with a gun (anim/posture.h fight_lean), and the face
// is along the sights or under them, at the magazine while it is changed.
#include "anim/character_animator.h"
#include "anim/posture.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace { float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); } }

void CharacterAnimator::posture_layer(const CharacterAnimationInput& in, glm::vec2 v_local, float speed) {
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const bool can = !in.first_person && held_ == HeldItem::Rifle && !in.swimming && !in.seated && in.grounded && in.dying <= 0.0f && in.action_clip < 0 && !in.holstered && tuning.fight_posture > 0.0f;
    if (in.teleported || !started_) { fight_w_ = fight_wv_ = fight_turn_ = fight_turn_v_ = face_w_ = 0.0f; }
    const float aim = smooth01(aim_w_);
    const float want_w = can ? std::max({ aim, reload_t_ >= 0.0f ? 1.0f : 0.0f, since_shot_ < 0.45f ? 1.0f : 0.0f }) : 0.0f;
    spring_to(fight_w_, fight_wv_, want_w, 0.06f, dt);
    const float w = std::clamp(fight_w_, 0.0f, 1.0f) * tuning.fight_posture * (1.0f - smooth01(kneel_.u)) * (1.0f - smooth01(std::clamp(2.0f * in.crouch, 0.0f, 1.0f)));
    // (a gun in the hands and nothing to do with it yet: he still looks where he goes, not at the sky - one captured walk has its performer
    //  looking 16 degrees up. The player's head is his view's)
    face_w_ += ((can && !in.head_look_aim ? tuning.fight_posture : 0.0f) - face_w_) * (1.0f - std::exp(-dt / 0.12f));
    if (w < 1e-3f) fight_turn_ = fight_turn_v_ = 0.0f;
    if (std::max(w, face_w_) < 1e-3f) return;
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const int base = rig[Role::Spine], neck = rig[Role::Neck], head = rig[Role::Head], lu = rig[Role::LeftUpLeg], ru = rig[Role::RightUpLeg], hips = rig[Role::Hips];
    if (base < 0 || neck < 0 || head < 0 || lu < 0 || ru < 0 || hips < 0) return;
    rt.local_to_model(*ctx_, pose_, model_);
    const auto at = [&](int j) { return glm::vec3(model_[size_t(j)][3]); };
    // ---- the trunk ----
    const glm::vec3 up = at(neck) - 0.5f * (at(lu) + at(ru));
    // (aiming steeply up or down the grid has the trunk: nothing added there)
    const float level = 1.0f - smooth01((std::abs(in.aim_pitch) - 0.30f) / 0.45f);
    const float lean = std::atan2(-up.z, std::max(up.y, 0.05f)), want = fight_lean(speed, -v_local.y) - 0.07f * std::clamp(weapon.stock, 0.0f, 1.0f) * aim;      // (a stock in the shoulder brings the chest round by itself)
    spring_to(fight_turn_, fight_turn_v_, level * std::clamp(want - lean, 0.0f, 0.45f), 0.14f, dt);      // (only ever forward: who is further over stays there)
    const float a = fight_turn_ * w;
    if (a > 1e-4f) {
        const auto fwd = [](float r) { return glm::angleAxis(-r, glm::vec3(1.0f, 0.0f, 0.0f)); };
        rotate_in_model(base, fwd(0.60f * a));
        rotate_in_model(rig[Role::Spine1], fwd(0.30f * a));
        rotate_in_model(rig[Role::Spine2], fwd(0.15f * a));
        rotate_in_model(neck, fwd(-0.45f * a));
        rotate_in_model(head, fwd(-0.35f * a));
        // (the seat goes back as the shoulders go forward; standing and slow: at a run the next step carries him)
        if (const int par = rt.skeleton().parents[size_t(hips)]; true) {
            glm::vec3 d(0.0f, 0.0f, 0.16f * a * (1.0f - smooth01(std::clamp((speed - 0.15f) / 0.8f, 0.0f, 1.0f))));
            if (par >= 0) d = glm::transpose(glm::mat3(model_[size_t(par)])) * d;
            pose_[size_t(hips)].t += d;
        }
    }
    // ---- the face ----
    const glm::vec3 f = model_rotation(head) * glm::vec3(0.0f, 0.0f, -1.0f);
    const float face = std::asin(std::clamp(f.y, -1.0f, 1.0f));
    const float u = reload_u_, glance = reload_t_ >= 0.0f ? smooth01(std::clamp((u - 0.10f) / 0.14f, 0.0f, 1.0f)) * (1.0f - smooth01(std::clamp((u - 0.84f) / 0.14f, 0.0f, 1.0f))) : 0.0f;
    const float top = glm::mix(std::clamp(in.aim_pitch, -0.9f, 0.7f) - 0.05f, -0.30f, glance), walk = std::clamp(in.aim_pitch, 0.0f, 0.7f) + 0.06f;
    if (const float over = std::max((face - top) * w, (face - walk) * std::min(face_w_, 1.0f)); over > 1e-4f) {
        glm::vec3 ax = glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::dot(ax, ax) > 1e-6f) {
            ax = glm::normalize(ax);
            rotate_in_model(neck, glm::angleAxis(-0.45f * over, ax));
            rotate_in_model(head, glm::angleAxis(-0.55f * over, ax));
        }
    }
}

}  // namespace vibe::anim
