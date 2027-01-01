// Ragdolls: a killed player's body, handed to the physics.
//
// At the moment of death the soldier's pose (whatever the motion capture had it doing) becomes
// eleven capsules joined at the joints - pelvis, torso, head, upper arms, forearms, thighs,
// shins - moving at the speed the player had. The shot that killed pushes the part of the body
// it hit, in the direction it flew, and gives the whole body a shove; from there it is the
// physics: it folds, spins and falls as its weight and the ground decide. Every frame the
// capsules' positions are read back into the skeleton and the mesh is skinned from them.
#include "engine/vk_engine.h"
#include "engine/resource.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/limbs.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/stop_parts.h"
#include "engine/vk_engine/state/roadside_break.h"
#include "game/body_hit.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/physics_world.h"
#include "npc/npc.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine/state/body_rt_kinds.h"
#include "engine/vk_engine/state/sway.h"
#include "engine/vk_engine/state/limb_guard.h"
#include "engine/vk_engine/state/jeep.h"
#include "npc/hit_physics.h"
#include "npc/recovery.h"
#include "npc/pedestrian_contact.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/ragdoll_joints.h"
#include "engine/car_crashfx.h"
#include "anim/vehicle_impact.h"
#include "engine/vk_engine/ground_close.h"
#include "engine/fn_part.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace vibe {

npc::VehicleSpace* vspace_ptr(); // vehicle_space_world.cpp

namespace {

struct PartDef {
    const char* bone;       // the bone this part moves
    const char* from;       // capsule: from this bone's joint ...
    const char* to;         // ... to this one's ("" = along the bone itself)
    float radius, mass;
    int   parent;
    float cone;
    bool  hinge;
};
// (parents before children; the order is the part index)
const PartDef kParts[11] = {
    { "Hips",         "LeftUpLeg",    "RightUpLeg",   0.110f, 12.0f, -1, 0.0f,  false },
    { "Spine",        "Spine",        "Neck",         0.140f, 28.0f,  0, 0.45f, false },
    { "Neck",         "Neck",         "",             0.100f,  5.0f,  1, 0.60f, false },
    { "LeftArm",      "LeftArm",      "LeftForeArm",  0.050f,  2.5f,  1, 1.30f, false },
    { "RightArm",     "RightArm",     "RightForeArm", 0.050f,  2.5f,  1, 1.30f, false },
    { "LeftForeArm",  "LeftForeArm",  "LeftHandMiddle1",  0.045f, 2.0f, 3, 1.20f, false },
    { "RightForeArm", "RightForeArm", "RightHandMiddle1", 0.045f, 2.0f, 4, 1.20f, false },
    { "LeftUpLeg",    "LeftUpLeg",    "LeftLeg",      0.075f,  8.0f,  0, 0.90f, false },
    { "RightUpLeg",   "RightUpLeg",   "RightLeg",     0.075f,  8.0f,  0, 0.90f, false },
    { "LeftLeg",      "LeftLeg",      "LeftFoot",     0.055f,  5.0f,  7, 0.0f,  true  },
    { "RightLeg",     "RightLeg",     "RightFoot",    0.055f,  5.0f,  8, 0.0f,  true  },
};

// WHAT EACH BODY'S JOINTS DID AND WHERE IT CAME TO LIE (said once, with "fell within"): per joint its
// axes in the parent part's own frame (a capsule's axis is its local y), how far into its range it
// started and the most it reached - a cone: 1 = on the limit; a hinge: the flexion's least and most -
// and the lowest part's bottom against the ground drawn under it. One per corpse slot.
struct RagWatch {
    float start[11]{}, worst[11]{}, flex_lo[11]{}, flex_hi[11]{};
    glm::vec3 c_loc[11]{}, pl_loc[11]{}, ax_loc[11]{};
};
constexpr size_t kBodySlots=12;
RagWatch rag_watch_[kBodySlots];

// A BODY LIES ON THE LAND AS DRAWN (2026-12-04; npc/foot_height.h lying_lift, vk_engine/ground_close.h).
// The physics' ground under a body is what people stand on (people_ground, a height every half metre). The
// picture draws more over open land: within 26 m of the eye the close relief (5 to 20 cm of rills and clods),
// and away from home every octave of the formula. A body on the physics' ground lay that deep IN the land as
// drawn. The fall stays as it is; the DRAWN body is moved by one amount (`lift`): as far as the part that lies
// deepest in the drawn land needs - measured against the land as the eye sees it NOW (the relief fades with
// the eye's distance, as under the feet of somebody who stands: ground_close), eased, and worked out again
// for a body at rest only when the eye has moved. Not in a car, not in the water. One per corpse slot.
// VIBE_NO_LIE_RELIEF=1: without (as before). VIBE_LOG_LIE=1: the log's "lies" lines against the land as
// drawn, and what a height field of that land would miss there.
struct LieState { float lift = 0.0f, want = 0.0f, contact = 0.0f; glm::vec3 eye{1e9f}; };
LieState lie_[kBodySlots];
float limp_[kBodySlots]{};      // (seconds each body's upright trunk was leant over: ragdoll_joints.h limp_topple; said with "fell within")

float seg_dist(glm::vec3 p, glm::vec3 a, glm::vec3 b) {
    const glm::vec3 ab = b - a;
    const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-8f), 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

}  // namespace

// Where the ragdoll's parts are (their capsules' middles, in the world) in the pose that was
// made last (body_P_): two of these a frame apart say how fast each part moves.
bool InjurySys::corpse_part_centres(const glm::mat4& model, glm::vec3* out) const {
    if (eng.body_bones_.empty()) return false;
    const glm::mat3 Mr(model);
    const glm::vec3 o(model[3]);
    for (int k = 0; k < kCorpseParts; ++k) {
        const PartDef& d = kParts[k];
        const int bf = eng.sys<BodySys>().body_bone(d.from), bt = d.to[0] ? eng.sys<BodySys>().body_bone(d.to) : -1;
        if (bf < 0) return false;
        const glm::vec3 a = o + Mr * eng.body_P_[size_t(bf)];
        out[k] = bt >= 0 ? (a + o + Mr * eng.body_P_[size_t(bt)]) * 0.5f : a;
    }
    return true;
}

void InjurySys::corpse_spawn(const glm::mat4& model, const glm::mat4& view_inv, glm::vec3 velocity,
                                glm::vec3 hit_pos, glm::vec3 hit_dir, float power, const glm::vec3* part_velocity,
                                const MpAvatar* from, const CorpseBlow* blow) {
    if (!eng.physics_ || eng.body_bones_.empty()) return;
    // WHO FELL. The body keeps the look it had alive (people_look: outfit, face, skin, hair,
    // headgear, height and breadth): the person and dress go over to the body drawn. A player's
    // own soldier is person 0. The build (taller / broader) is put into the pose here, so the
    // capsules fit the body that is drawn; the body is then drawn without it (draw_player_body).
    const uint32_t person = from ? from->person : 0u;
    const uint8_t dress = from ? from->dress : uint8_t(0);
    const PersonLook look = person ? people_look(person, dress) : people_soldier_look();
    const glm::mat4 build = glm::scale(glm::mat4(1.0f), glm::vec3(look.width, look.height, look.width));
    // (a player's soldier is drawn smaller than the model: its matrix carries that - net_anim.h player_body_frame)
    const float body_sc = glm::length(glm::vec3(model[0]));
    static_assert(kCorpseParts == 11 && kCorpseParts == std::tuple_size_v<anim::impact::Parts>, "parts table");
    // A free slot, or the oldest.
    Corpse* c = nullptr;
    for (Corpse& k : eng.corpses_) if (!k.rag) { c = &k; break; }
    if (!c) {
        c = &eng.corpses_[0];
        const auto priority = [&](const Corpse& k) {
            const float distance = glm::distance(eng.current_frame_view_.eye_pos, k.av.eye);
            return std::min(distance, 500.f) + std::min(k.age, 120.f)
                - (distance < 45.f ? 800.f : 0.f) - (medic_keeps_corpse(k) ? 1200.f : 0.f);
        };
        for (Corpse& k : eng.corpses_) if (priority(k) > priority(*c)) c = &k;
        finish_fall(*c);
        cancel_aid(*c);
        eng.physics_->remove_ragdoll(c->rag);
        c->rag = 0;
    }
    const size_t nb = eng.body_bones_.size();
    // The pose, in the world (positions relative to the feet: small numbers).
    const glm::mat3 Mr(model * build);
    c->origin = glm::vec3(model[3]);
    c->R0.resize(nb);
    c->P0.resize(nb);
    // ON ITS OWN JOINTS (2026-12-08, the skeleton audit). The pose is the soldier's (body_P_); a build is drawn with that
    // pose carried onto ITS joints (body_push_pose). The parts were made between the soldier's joints and the fallen pose
    // carried over afterwards: a MetaHuman's spine is 5 - 6 cm further forward in its trunk, its hips up to 8.5 cm lower,
    // its legs shorter - the drawn flesh was not where the parts held it up (a body on its back in the ground, on its
    // belly over it; feet and hands off the parts' ends). Now the pose is carried here, once, and the parts are made
    // between the build's joints; what comes back from the physics is already on them (body_push_pose on_build).
    // VIBE_RAG_SOLDIER_JOINTS=1: as before (to compare).
    const int bld = from ? int(from->build) : eng.player_build_;
    static const bool kSoldierJoints = std::getenv("VIBE_RAG_SOLDIER_JOINTS") != nullptr;
    const std::vector<glm::vec3>* gj = !kSoldierJoints && bld > 0 && bld < kPeopleBuilds && eng.people_ && eng.people_->build_joints[bld].size() >= std::min<size_t>(nb, kSkinBones) ? &eng.people_->build_joints[bld] : nullptr;
    const size_t ng = gj ? gj->size() : 0;
    auto rj = [&](int i) -> glm::vec3 { return size_t(i) < ng ? (*gj)[size_t(i)] : eng.body_bones_[size_t(i)].head; };      // (this body's joint at rest)
    c->on_build = gj != nullptr;
    std::vector<glm::vec3> pbv(nb);
    for (size_t i = 0; i < nb; ++i) {
        c->R0[i] = Mr * eng.body_R_[i];
        glm::vec3 pb = eng.body_P_[i];
        if (gj) {      // (as body_push_pose carries it: the parent's turn along the build's own bone, plus what the pose moves beyond that)
            const int p = eng.body_bones_[i].parent;
            const glm::vec3& h = eng.body_bones_[i].head;
            if (p < 0 || size_t(p) >= i) pb = eng.body_P_[i] + eng.body_R_[i] * (rj(int(i)) - h);
            else pb = pbv[size_t(p)] + eng.body_R_[size_t(p)] * (rj(int(i)) - rj(p)) + (eng.body_P_[i] - eng.body_P_[size_t(p)] - eng.body_R_[size_t(p)] * (h - eng.body_bones_[size_t(p)].head));
        }
        pbv[i] = pb;
        c->P0[i] = Mr * pb;
    }
    c->eye0 = view_inv;
    c->eye0[3] = glm::vec4(glm::vec3(view_inv[3]) - c->origin, 1.0f);

    // THE SHAPES FITTED TO THE DRAWN FLESH (2026-12-01; a body at rest lay 1 cm into the ground by its
    // capsules but its drawn mesh 10 cm: the capsules were thinner than the flesh and ended at the ankle,
    // the wrist and the hips' joints - the foot, the hand, the buttocks were held by nothing). Once,
    // per outfit, from the level 2 body and head in rest pose. Each capsule's
    // radius uses the 80th percentile of vertex distances to its axis. Areas
    // beyond its joint (the foot, the hand, the skull) and the pelvis's own get a box (rest axes).
    struct Fit { bool tried = false; float radius[kCorpseParts]{}; bool box[kCorpseParts]{}; int box_bone[kCorpseParts]{}; glm::vec3 box_c[kCorpseParts]{}, box_he[kCorpseParts]{}; };
    // One packed buffer contains the entire cast. Fit just the selected range,
    // with its own rest joints, so other clothes cannot enlarge this collider.
    static const bool kSoldierSizes = std::getenv("VIBE_RAG_SOLDIER_SIZE") != nullptr;
    const auto& kinds = rt_body_kinds();
    const int outfit = from ? from->outfit : eng.sys<BodySys>().player_outfit_now();
    const uint32_t ki = kSoldierSizes || (bld > 0 && !gj) ? 0u : rt_body_kind_index(bld, person ? &look : nullptr, outfit);
    const auto fit_joint = [&](int b) { return ki ? rj(b) : eng.body_bones_[size_t(b)].head; };
    static std::vector<Fit> fits;
    if (fits.size() <= ki) fits.resize(size_t(ki) + 1);
    Fit& fit = fits[ki];
    vibe::fn_part([&] {
    if (!fit.tried) {
        fit.tried = true;
        const size_t nbn = eng.body_bones_.size();
        int pb[kCorpseParts];
        for (int k = 0; k < kCorpseParts; ++k) pb[k] = eng.sys<BodySys>().body_bone(kParts[k].bone);
        std::vector<int> part_of_bone(nbn, 0);
        for (size_t b = 0; b < nbn; ++b) {
            int x = int(b), found = -1;
            while (x >= 0 && found < 0) { for (int k = 0; k < kCorpseParts; ++k) if (pb[k] == x) found = k; if (found < 0) x = eng.body_bones_[size_t(x)].parent; }
            part_of_bone[b] = found < 0 ? 0 : found;
        }
        const char* box_bone_name[kCorpseParts] = { "Hips", "Spine", "Head", "", "", "LeftHand", "RightHand", "", "", "LeftFoot", "RightFoot" };
        std::vector<float> dist[kCorpseParts];
        glm::vec3 lo[kCorpseParts], hi[kCorpseParts];
        for (int k = 0; k < kCorpseParts; ++k) { lo[k] = glm::vec3(1e9f); hi[k] = glm::vec3(-1e9f); fit.box_bone[k] = box_bone_name[k][0] ? eng.sys<BodySys>().body_bone(box_bone_name[k]) : -1; }
        const auto mesh = ki < kinds.size() ? kinds[ki] : RtBodyKind{};
        const std::vector<RtBodyPoint>& points = rt_body_points();
        const size_t end = std::min(size_t(mesh.vfirst) + mesh.vcount, points.size());
        for (size_t i = mesh.vfirst; i < end; ++i) {
            const RtBodyPoint& s = points[i];
            int best = 0; for (int q = 1; q < 4; ++q) if (s.part[q] > s.part[best]) best = q;
            const size_t db = s.bone[best];
            if (db >= nbn) continue;
            const int k = part_of_bone[db];
            const glm::vec3 v = s.position;
            // (the pelvis and the trunk: all their flesh is the box's - a trunk is flat, wider than deep, and its flesh reaches below the spine's joint; the others: the flesh of the bones it carries past its end)
            if (fit.box_bone[k] >= 0 && (k <= 1 || int(db) != pb[k])) { lo[k] = glm::min(lo[k], v); hi[k] = glm::max(hi[k], v); continue; }
            const PartDef& d = kParts[k];
            const int bf = eng.sys<BodySys>().body_bone(d.from), bt = d.to[0] ? eng.sys<BodySys>().body_bone(d.to) : -1;
            if (bf < 0) continue;
            const glm::vec3 a = fit_joint(bf);
            const glm::vec3 b = bt >= 0 ? fit_joint(bt) : a + (eng.body_bones_[size_t(bf)].tail - eng.body_bones_[size_t(bf)].head) * 2.2f;
            dist[k].push_back(seg_dist(v, a, b));
        }
        for (int k = 0; k < kCorpseParts; ++k) {
            fit.radius[k] = kParts[k].radius * eng.body_scale_;
            if (dist[k].size() >= 20) {
                std::sort(dist[k].begin(), dist[k].end());
                fit.radius[k] = glm::clamp(dist[k][dist[k].size() * 4 / 5], 0.03f, 0.16f);
            }
            if (fit.box_bone[k] >= 0 && hi[k].x > lo[k].x) {
                fit.box[k] = true;
                fit.box_c[k] = (lo[k] + hi[k]) * 0.5f;
                fit.box_he[k] = glm::max((hi[k] - lo[k]) * 0.5f - glm::vec3(0.008f), glm::vec3(0.015f));      // (just inside the flesh)
                // (the pelvis's and the trunk's capsules inside their box: the box is the flesh)
                if (k <= 1) fit.radius[k] = std::min(fit.radius[k], std::min(fit.box_he[k].x, fit.box_he[k].z));
            }
        }
        log::infof("[ragdoll] shapes fitted to the flesh: radii (cm) pelvis %.1f torso %.1f head %.1f arm %.1f forearm %.1f thigh %.1f shin %.1f; boxes (cm) hips %.0fx%.0fx%.0f foot %.0fx%.0fx%.0f hand %.0fx%.0fx%.0f",
                   fit.radius[0] * 100.0, fit.radius[1] * 100.0, fit.radius[2] * 100.0, fit.radius[3] * 100.0, fit.radius[5] * 100.0, fit.radius[7] * 100.0, fit.radius[9] * 100.0,
                   fit.box_he[0].x * 200.0, fit.box_he[0].y * 200.0, fit.box_he[0].z * 200.0, fit.box_he[9].x * 200.0, fit.box_he[9].y * 200.0, fit.box_he[9].z * 200.0,
                   fit.box_he[5].x * 200.0, fit.box_he[5].y * 200.0, fit.box_he[5].z * 200.0);
    }
    });
    // EACH BODY'S OWN THICKNESS (2026-12-08; ragdoll_joints.h part_scale): the soldier's fitted sizes times the build's share of
    // his, part by part, from the limb guard's measurements of each build's flesh (none: the soldier's, as before).
    ragdoll::PartScale ps = ragdoll::part_scale({}, {});
    glm::vec3 box_off[kCorpseParts]{};      // (the box's middle against its joint: this build's minus the soldier's, rest axes)
    // Use the proportional estimate only when no build-specific mesh exists.
    if (!ki && !kSoldierSizes && eng.limb_guard_ && bld > 0 && bld < kPeopleBuilds && eng.limb_guard_->body[bld].ok && eng.limb_guard_->body[0].ok &&
        eng.limb_guard_->body[bld].parts >= ragdoll::kGuardParts && eng.limb_guard_->body[0].parts >= ragdoll::kGuardParts) {
        ragdoll::GuardSizes gb, gs;
        for (int i = 0; i < ragdoll::kGuardParts; ++i) {
            const anim::limb::Shape &b = eng.limb_guard_->body[bld].rest[i], &s = eng.limb_guard_->body[0].rest[i];
            gb.r[i] = b.r; gb.half_w[i] = b.h[0] + b.r; gs.r[i] = s.r; gs.half_w[i] = s.h[0] + s.r;
        }
        ps = ragdoll::part_scale(gb, gs);
        // (and where each build's flesh is against its own joint: ragdoll_joints.h box_shift - the trunk's depth above all)
        if (gj) {
            static const char* kGuardBone[ragdoll::kGuardParts] = { "Hips", "Spine", "Spine", "", "Head", "", "", "LeftHand", "", "", "RightHand", "", "", "LeftFoot", "", "", "RightFoot" };
            ragdoll::GuardCentres cb, cs;
            for (int i = 0; i < ragdoll::kGuardParts; ++i) {
                const int b = kGuardBone[i][0] ? eng.sys<BodySys>().body_bone(kGuardBone[i]) : -1;
                if (b < 0) continue;
                cb.have[i] = cs.have[i] = true;
                cb.c[i] = eng.limb_guard_->body[bld].rest[i].c - rj(b);
                cs.c[i] = eng.limb_guard_->body[0].rest[i].c - eng.body_bones_[size_t(b)].head;
            }
            const ragdoll::BoxShift bs = ragdoll::box_shift(cb, cs);
            for (int k = 0; k < kCorpseParts; ++k) box_off[k] = bs.d[k];
            log::infof("[ragdoll] build %d on its own joints: the flesh against the joint, vs the soldier's (cm, right / up / forward) - pelvis %+.1f %+.1f %+.1f, torso %+.1f %+.1f %+.1f, foot %+.1f %+.1f %+.1f",
                       bld, double(bs.d[0].x * 100), double(bs.d[0].y * 100), double(bs.d[0].z * 100), double(bs.d[1].x * 100), double(bs.d[1].y * 100), double(bs.d[1].z * 100),
                       double(bs.d[9].x * 100), double(bs.d[9].y * 100), double(bs.d[9].z * 100));
        }
        log::infof("[ragdoll] build %d: its parts x the soldier's - pelvis %.2f, torso depth %.2f width %.2f, head %.2f, upper arm %.2f, forearm %.2f, thigh %.2f, shin %.2f, foot %.2f",
                   bld, double(ps.radius[0]), double(ps.radius[1]), double(ps.box[1].x), double(ps.radius[2]), double(ps.radius[3]), double(ps.radius[5]), double(ps.radius[7]), double(ps.radius[9]), double(ps.box[9].x));
    }
    PhysicsWorld::RagdollPart parts[kCorpseParts];
    for (int k = 0; k < kCorpseParts; ++k) {
        const PartDef& d = kParts[k];
        const int bf = eng.sys<BodySys>().body_bone(d.from), bt = d.to[0] ? eng.sys<BodySys>().body_bone(d.to) : -1;
        if (bf < 0) return;
        PhysicsWorld::RagdollPart& p = parts[k];
        p.a = c->origin + c->P0[bf];
        p.b = bt >= 0 ? c->origin + c->P0[bt]
                      : p.a + c->R0[bf] * (eng.body_bones_[bf].tail - eng.body_bones_[bf].head) * 2.2f;      // (the head: neck to crown)
        p.radius = fit.radius[k] * look.width * body_sc * ps.radius[k];
        if (fit.box[k] && fit.box_bone[k] >= 0) {
            const int fb = fit.box_bone[k];
            const glm::mat3& R = c->R0[size_t(fb)];
            p.box = true;
            p.box_center = c->origin + c->P0[size_t(fb)] + R * (fit.box_c[k] - fit_joint(fb) + box_off[k]);
            p.box_half = fit.box_he[k] * glm::vec3(look.width, look.height, look.width) * body_sc * ps.box[k];
            // (the trunk's capsule runs along the joints; where the flesh lies off them it must not stand out of the box)
            if (k <= 1) p.radius = std::max(std::min(p.radius, p.box_half.z - std::abs(box_off[k].z) * look.width * body_sc), 0.04f);
            glm::mat3 Q;            // (R carries the build's scale: its turn alone)
            Q[0] = glm::normalize(R[0]);
            Q[1] = glm::normalize(R[1] - Q[0] * glm::dot(R[1], Q[0]));
            Q[2] = glm::cross(Q[0], Q[1]);
            p.box_rot = glm::quat_cast(Q);
        }
        p.mass = d.mass;
        p.parent = d.parent;
        p.cone = d.cone;
        p.hinge = d.hinge;
    }
    // The pelvis hangs on nothing; what hangs on it is joined where it starts. The torso starts
    // at the spine's base, between the hips.
    // THE JOINTS' RANGES (2026-12-01, the owner: "the limbs move to impossible positions"): from the
    // anatomical table (engine/ragdoll_joints.h) in the frame of the body - right, up, forward of the
    // rest pose, turned by the parent's bone as it is now (body_R_ is each bone's turn from rest). Was:
    // a round cone about each limb as it happened to be (an elbow bent 69 degrees backwards, a thigh 51
    // behind the body) and knee hinges about the thigh bone's own x axis (not the same way on both legs).
    {
        const int lh = eng.sys<BodySys>().body_bone("LeftUpLeg"), rh = eng.sys<BodySys>().body_bone("RightUpLeg");
        if (lh < 0 || rh < 0) return;
        const ragdoll::Frame Fr = ragdoll::frame_from(rj(lh), rj(rh), glm::vec3(0.0f, 1.0f, 0.0f));
        // a bone's frame now: the rest frame turned with it (R0 carries the build's scale: re-squared)
        auto frame_now = [&](int bone) {
            ragdoll::Frame F;
            F.r = glm::normalize(c->R0[size_t(bone)] * Fr.r);
            F.u = ragdoll::perp_to(c->R0[size_t(bone)] * Fr.u, F.r, glm::vec3(0.0f, 1.0f, 0.0f));
            F.f = glm::normalize(glm::cross(F.u, F.r));
            return F;
        };
        // a part's capsule direction in the rest pose
        auto rest_dir = [&](int k) {
            const int bf = eng.sys<BodySys>().body_bone(kParts[k].from), bt = kParts[k].to[0] ? eng.sys<BodySys>().body_bone(kParts[k].to) : -1;
            const glm::vec3 v = bt >= 0 ? rj(bt) - rj(bf)
                                        : eng.body_bones_[size_t(bf)].tail - eng.body_bones_[size_t(bf)].head;
            return glm::normalize(v);
        };
        int widened = 0;
        vibe::fn_part([&] {
        for (int k = 1; k < kCorpseParts; ++k) {
            const ragdoll::Joint& j = ragdoll::kJoints[k];
            PhysicsWorld::RagdollPart& p = parts[k];
            const int bf = eng.sys<BodySys>().body_bone(kParts[k].from);
            const glm::vec3 child = glm::normalize(p.b - p.a);
            p.friction = j.friction;
            if (j.hinge) {
                const int par = kParts[k].parent;
                const int pb = eng.sys<BodySys>().body_bone(kParts[par].bone);
                const glm::vec3 pdir = glm::normalize(parts[par].b - parts[par].a);
                const glm::vec3 want = c->R0[size_t(pb)] * ragdoll::rest_hinge_axis(rest_dir(par), ragdoll::dir_in(j.bend, j.side, Fr));
                const glm::vec3 ax = ragdoll::hinge_axis(pdir, child, want);
                const float now = ragdoll::flexion(pdir, child, ax);
                p.hinge = true;
                p.axis = ax;
                p.lim_min = j.flex_min - now;          // (0 = as it is now: add_ragdoll keeps 0 inside the range)
                p.lim_max = j.flex_max - now;
                rag_watch_[size_t(c - eng.corpses_.data())].start[k] = now;
                continue;
            }
            // the cone: round a direction fixed in the parent (the skeleton parent of this part's bone - the
            // clavicle for an arm, the chest for the neck, the hips for the spine and the thighs)
            int fb = eng.body_bones_[size_t(bf)].parent;
            if (fb < 0) fb = eng.sys<BodySys>().body_bone(kParts[kParts[k].parent].bone);
            const ragdoll::ConeAxes ca = ragdoll::cone_axes(j, frame_now(fb));
            // the child's twist reference: the cone's plane axis carried (shortest arc) from the centre to the
            // limb's rest direction, in the rest pose - then turned with the limb's bone
            const ragdoll::ConeAxes cr = ragdoll::cone_axes(j, Fr);
            const glm::vec3 ref_rest = ragdoll::arc_apply(cr.twist, rest_dir(k), cr.plane);
            p.twist1 = ca.twist; p.plane1 = ca.plane;
            p.twist2 = child;
            p.plane2 = ragdoll::perp_to(c->R0[size_t(bf)] * ref_rest, child, ca.plane);
            p.cone = j.fore_half; p.cone_side = j.side_half;
            p.twist_min = j.twist_min; p.twist_max = j.twist_max;
            // (a pose at death past a limit - the animation's own reach - widens that joint just to hold it, rather than snap it back)
            const float m = ragdoll::cone_measure(j, ca, child);
            if (m > 0.97f) {
                const float s = m / 0.97f;
                p.cone = std::min(p.cone * s, 2.9f); p.cone_side = std::min(p.cone_side * s, 2.9f);
                ++widened;
            }
            const float tw = ragdoll::twist_of(ca, child, p.plane2);
            if (tw < p.twist_min + 0.03f || tw > p.twist_max - 0.03f) {
                p.twist_min = std::max(std::min(p.twist_min, tw - 0.05f), -3.0f);
                p.twist_max = std::min(std::max(p.twist_max, tw + 0.05f), 3.0f);
                ++widened;
            }
            rag_watch_[size_t(c - eng.corpses_.data())].start[k] = m;
        }
        });
        if (widened) log::infof("[ragdoll] %d joint limit(s) widened to hold the pose at death", widened);
    }
    // The ground it falls on: the ground the player walks on, which is not everywhere the
    // physics' own (the paved road lies higher; beyond the home terrain there is none).
    // (2026-11-30, "dying people falling through ground" / "why not using terrain and object
    // physics?": this was a flat slab at the bare terrain's height - a body on a paved pad or a
    // floor fell through what it stood on. Now the body has THE REAL GROUND under it in the
    // physics, as a car has: a height field 32 m across, a height every half metre, of the
    // ground with its paved pads and their edges (people_ground). It lies on the slope as it is,
    // rolls down a bank, hangs over a pad's edge. What stands on the ground - walls, furniture,
    // trees, rocks - is the physics' own already. Only a body that stood still on a floor the
    // physics does not have (nothing solid found under its feet) still gets a flat slab there.)
    constexpr int kGN = 64; constexpr float kGCell = 0.5f;
    const glm::vec2 g_org(std::floor(c->origin.x / kGCell) * kGCell - 0.5f * float(kGN) * kGCell, std::floor(c->origin.z / kGCell) * kGCell - 0.5f * float(kGN) * kGCell);
    std::vector<float> gh(size_t(kGN) * size_t(kGN));
    // (on the frame's workers, as the walkers' feet - npc_feet.h: one after another these 4096 heights were a frame of 33 - 40 ms at
    //  everybody who was shot down; 2027-01-01)
    cpuprof::Lap fall_lap;
    jobs::parallel_for(kGN, 2, [&](int j0, int j1) {
        for (int j = j0; j < j1; ++j)
            for (int i = 0; i < kGN; ++i) gh[size_t(j) * kGN + size_t(i)] = eng.sys<CarGroundSys>().people_ground(g_org.x + float(i) * kGCell, g_org.y + float(j) * kGCell);
    });
    // (VIBE_RAG_FIELD_CLOSE=1: the field made of the land AS DRAWN from close by instead - the attempt of
    //  2026-12-04 that left bodies in the ground, kept to compare: half a metre between two heights cannot
    //  carry that land. The drawn body is moved onto it instead: corpses_update, "A BODY LIES ON THE LAND AS DRAWN".)
    if (static const bool field_close = std::getenv("VIBE_RAG_FIELD_CLOSE") != nullptr; field_close) {
        const int oct = std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24);
        for (int j = 0; j < kGN; ++j)
            for (int i = 0; i < kGN; ++i)
                gh[size_t(j) * kGN + size_t(i)] = ground_lying(g_org.x + float(i) * kGCell, g_org.y + float(j) * kGCell, [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); },
                                                               [this](float x, float z) { return eng.sample_terrain_height(x, z); }, eng.rt_.water_level, oct, true);
    }
    CPU_LAP(fall_lap, "+fall-ground");
    lie_[size_t(c - eng.corpses_.data())] = LieState{};
    float rag_raise = 0.0f;
    vibe::fn_part([&] {
    {   // (how the pose that is handed over stands on that ground: a part that begins under it is not pushed back up)
        float worst = 1e9f, axis = 1e9f; int wk = 0;
        for (int k = 0; k < kCorpseParts; ++k)
            for (const glm::vec3& e : { parts[k].a, parts[k].b }) {
                const float d = e.y - eng.sys<CarGroundSys>().people_ground(e.x, e.z);
                if (d - parts[k].radius < worst) { worst = d - parts[k].radius; axis = d; wk = k; }
            }
        (axis < 0.0f ? log::warnf : log::infof)("[ragdoll] handed over with its %s %.1f cm %s the ground (that end of its axis %.1f cm %s it)", kParts[wk].bone,
            double(std::abs(worst) * 100.0f), worst < 0.0f ? "INTO" : "over", double(std::abs(axis) * 100.0f), axis < 0.0f ? "UNDER" : "over");
        if (std::getenv("VIBE_LOG_LIE")) {
            std::string s; char b[80];
            for (int k = 0; k < kCorpseParts; ++k) { std::snprintf(b, sizeof(b), " %s %.0f..%.0f r%.0f", kParts[k].bone, double((parts[k].a.y - model[3].y) * 100.0f), double((parts[k].b.y - model[3].y) * 100.0f), double(parts[k].radius * 100.0f)); s += b; }
            log::infof("[ragdoll] lie: the pose's parts, cm over the model's feet line (%.3f; the ground there %.3f):%s", double(model[3].y), double(eng.sys<CarGroundSys>().people_ground(model[3].x, model[3].z)), s.c_str());
        }
        // THE CAUSE OF "BODIES SINK INTO THE GROUND" (2026-12-04; a test body 27 - 36 cm in the field at
        // (1500, 900)): the pose came with its lower legs UNDER the ground (the dying body's dip lowered the hips
        // and the feet with them: character_animator.cpp pelvis), and the ground under a body is a height field -
        // a surface with one side. What begins under it is not pushed up: the shins hung through the ground for
        // good and the body sat on its thighs. So the physics gets the pose raised until no part is in the
        // ground (at most kRagRaise), and the DRAWN body starts lower by as much (LieState::lift) and is eased
        // up while it falls: nothing jumps. VIBE_NO_RAG_RAISE=1: as before.
        static const bool no_raise = std::getenv("VIBE_NO_RAG_RAISE") != nullptr;
        constexpr float kRagRaise = 0.6f;
        if (!no_raise) {
            for (const auto& part : parts) {
                const float gap = ragdoll::box_clearance(part, [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); });
                worst = std::min(worst, gap);
            }
        }
        if (!no_raise && worst < -0.02f && worst > -kRagRaise) {
            for (auto& part : parts) ragdoll::raise_part(part, -worst);
            lie_[size_t(c - eng.corpses_.data())].lift = worst;
            rag_raise = -worst;
        }
    }
    });
    glm::vec3 fp = c->origin;
    fp.y = eng.sys<CarGroundSys>().people_ground(fp.x, fp.z);
    bool slab = false;
    {
        float low = 1.0e9f;
        for (int k = 0; k < kCorpseParts; ++k) low = std::min(low, std::min(parts[k].a.y, parts[k].b.y) - parts[k].radius);
        if (low > fp.y + 0.6f && low < fp.y + 40.0f && std::abs(velocity.y) < 1.0f) {
            const PhysicsWorld::RayHit under = eng.physics_->raycast(glm::vec3(fp.x, low + 0.5f, fp.z), glm::vec3(0.0f, -1.0f, 0.0f), 1.0f);
            if (!under.hit || under.dynamic) { fp.y = low; slab = true; }
        }
    }
    const int blow_kind = blow ? blow->kind : 0;
    const float part_limit=blow_kind==1 ? hit::car_part_limit(glm::length(blow->vel),glm::length(velocity)):25.f;
    c->rag = eng.physics_->add_ragdoll(parts, kCorpseParts, velocity, slab ? &fp : nullptr,
        glm::vec3(0.0f, 1.0f, 0.0f), gh.data(), kGN, g_org, kGCell,part_limit);
    CPU_LAP(fall_lap, "+fall-body");
    if (!c->rag) return;
    c->source_agent=blow && from && from->id ? int(from->id%5000)-1 : -1;
    c->fallen_look=size_t(c->source_agent)<eng.npc_views_.size() ? eng.npc_views_[c->source_agent].look : 0;
    c->fallen=-1;
    c->saw_hidden=false;
    if (eng.npc_ && blow && blow->agent>=0 && size_t(blow->agent)<eng.npc_views_.size()) {
        const int id=blow->agent;
        c->fallen_look=eng.npc_views_[id].look;
        c->recovery_before=eng.npc_views_[id].recovery;
        c->fall=game::Fall::begin(unsigned(id+1),glm::length(blow->vel));
        if (eng.npc_->replica() || (c->fall.outcome()!=game::FallOutcome::Aid && eng.npc_->fall(id,c->fallen_look)))
            c->fallen=id;
        else eng.npc_->kill(id);
    }
    c->blow = uint8_t(blow_kind); c->fate = blow ? int8_t(blow->fate) : int8_t(-1);
    c->walk = blow && blow_kind == 0 ? blow->walk : glm::length(glm::vec2(velocity.x, velocity.z));
    c->held = 0.0f; c->expect = 0.0f; limp_[size_t(c - eng.corpses_.data())] = 0.0f;
    // (it was in the middle of a movement: each part goes on as it went - a SHOT body no faster than a body
    //  falls, its middle no faster along the ground than it walked and a toppling body's own: npc/hit_physics.h.
    //  The reactions' clips move a body at up to 7 m/s along the ground at the moment the physics takes over.)
    glm::vec3 pv[kCorpseParts];
    {
        glm::vec3 mom(0.0f); float msum = 0.0f;
        const float lim = hit::shot_part_speed_limit(eng.physics_->gravity());
        for (int k = 0; k < kCorpseParts; ++k) {
            pv[k] = part_velocity ? part_velocity[k] : velocity;
            if (blow_kind == 0 && part_velocity) pv[k] = hit::limit_speed(pv[k], lim);
            if (blow_kind == 1) pv[k]=hit::limit_speed(pv[k],6.f);
            mom += pv[k] * parts[k].mass; msum += parts[k].mass;
        }
        if (blow_kind == 1 && part_velocity && msum>0.f) {
            // A stride redistributes momentum. It must not propel the
            // whole body faster than it was already travelling.
            const auto fix=hit::limit_speed(velocity,6.f)-mom/msum;
            for (auto& v : pv) v+=fix;
        }
        if (blow_kind == 0 && part_velocity && msum > 0.0f) {
            const glm::vec3 com = mom / msum, held = hit::limit_ground_speed(com, hit::shot_ground_speed_limit(c->walk));
            if (held != com) {
                log::infof("[ragdoll] the reaction handed the body over at %.1f m/s along the ground: held to %.1f", double(glm::length(glm::vec2(com.x, com.z))), double(glm::length(glm::vec2(held.x, held.z))));
                for (int k = 0; k < kCorpseParts; ++k) pv[k] += held - com;
            }
        }
        if (std::getenv("VIBE_LOG_RAG_FLY")) {
            glm::vec3 m2(0.0f); float top = 0.0f; int tk = 0;
            for (int k = 0; k < kCorpseParts; ++k) { m2 += pv[k] * parts[k].mass; if (glm::length(pv[k]) > top) { top = glm::length(pv[k]); tk = k; } }
            if (msum > 0.0f) m2 /= msum;
            log::infof("[rag-fly] handed over (blow %d, walk %.1f, %s): middle v (%.2f %.2f %.2f), fastest %s %.1f m/s, raised %.2f m", blow_kind, double(c->walk),
                       part_velocity ? "the clip's part velocities" : "one velocity", double(m2.x), double(m2.y), double(m2.z), kParts[tk].bone, double(top), double(rag_raise));
        }
    }
    for (int k = 0; k < kCorpseParts; ++k) {
        c->q0[k] = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        c->p0[k] = (parts[k].a + parts[k].b) * 0.5f;
        eng.physics_->ragdoll_part(c->rag, size_t(k), c->p0[k], c->q0[k]);
        c->half0[k] = (parts[k].b - parts[k].a) * 0.5f; c->rad[k] = parts[k].radius; c->mass[k] = parts[k].mass;
        if (part_velocity && blow_kind==0) eng.physics_->ragdoll_set_velocity(c->rag, size_t(k), pv[k]);
    }
    {
        RagWatch& w = rag_watch_[size_t(c - eng.corpses_.data())];
        for (int k = 1; k < kCorpseParts; ++k) {
            const glm::quat qi = glm::inverse(c->q0[kParts[k].parent]);
            w.c_loc[k] = qi * parts[k].twist1; w.pl_loc[k] = qi * parts[k].plane1; w.ax_loc[k] = qi * parts[k].axis;
            w.worst[k] = w.start[k]; w.flex_lo[k] = w.flex_hi[k] = w.start[k];
        }
    }
    // WHAT STRUCK IT (2026-12-03, npc/hit_physics.h; the owner: "shooting people sometimes result in people
    // flying 5 meters. unrealistic ... proper hit physics. right direction"). Was: speeds picked by hand - a
    // shove of 0.9 m/s for the whole body and 60 kg m/s on the trunk for a chest shot, the legs kicked out at
    // 1.6 m/s for a leg shot - and 22 kg m/s more for every further bolt through the body (corpse_bolt_hits):
    // six bullets' worth each, so a burst pushed a body along the ground and off it. Now the momentum of what
    // struck, where it struck, the way it went:
    //   a shot   one bullet's 3.6 kg m/s at the point it went in, on that part, along the shot: the limb jerks,
    //            the body (80 kg: 0.045 m/s) falls under its own weight;
    //   a car    every part gets the blow's speed by its height against the car's front edge - the legs go
    //            with the car, the trunk and head lag and come down on the bonnet (the car's own body in the
    //            physics); from a throw's speed on the bonnet's slope lifts it;
    //   a blast  every part the blast's speed, away from it and up: the only thing that throws.
    vibe::fn_part([&] {
    if (blow_kind == 1 || blow_kind == 2) {
        const float gain = glm::length(glm::vec2(blow->vel.x, blow->vel.z));
        const float up = blow_kind == 1 ? hit::scoop_up(gain, blow->edge) : 0.0f;
        if (blow_kind==1) {
            c->av.hit_dir=hit_dir;
            anim::impact::sweep(pv,c->p0,blow->vel,blow->edge);
        }
        float share = 0.0f, msum = 0.0f;
        for (int k = 0; k < kCorpseParts; ++k) {
            const float sh = blow_kind == 1 ? hit::part_share(c->p0[k].y - c->origin.y, blow->edge) : 1.0f;
            eng.physics_->ragdoll_set_velocity(c->rag, size_t(k), pv[k] + blow->vel * sh + glm::vec3(0.0f, up * sh, 0.0f));
            share += sh * parts[k].mass; msum += parts[k].mass;
        }
        // (how far its middle's speed should take it: the parts' shares by their weight)
        c->expect = hit::throw_distance(glm::length(blow->vel) * (msum > 0.0f ? share / msum : 1.0f), eng.physics_->gravity());
        log::infof("[ragdoll] %s: the body leaves at %.1f m/s (%.0f km/h)%s, toward (%.2f, %.2f); it should come to lie about %.1f m on", blow_kind == 1 ? "struck by a car" : "thrown by a blast",
                   double(gain), double(gain * 3.6f), up > 0.0f ? ", lifted by the bonnet" : "", gain > 1e-3f ? blow->vel.x / gain : 0.0f, gain > 1e-3f ? blow->vel.z / gain : 0.0f, double(c->expect));
    } else if (power > 0.0f && glm::dot(hit_dir, hit_dir) > 0.25f) {
        const glm::vec3 dir = glm::normalize(hit_dir);
        int near_k = 1;
        float near_d = 1e9f;
        for (int k = 0; k < kCorpseParts; ++k) {
            const float dd = seg_dist(hit_pos, parts[k].a, parts[k].b) - parts[k].radius;
            if (dd < near_d) { near_d = dd; near_k = k; }
        }
        const float J = hit::bullet_impulse(power);
        // (at the point the shot struck, brought onto the part: off its centre it spins it)
        const glm::vec3 ab = parts[near_k].b - parts[near_k].a;
        const float tt = glm::clamp(glm::dot(hit_pos - parts[near_k].a, ab) / std::max(glm::dot(ab, ab), 1e-8f), 0.0f, 1.0f);
        const glm::vec3 on = parts[near_k].a + ab * tt;
        eng.physics_->ragdoll_impulse(c->rag, size_t(near_k), dir * J, on);
        // (the wound bleeds: npc_hits.cpp blood_wound - on the capsule's surface where the shot went in)
        {
            glm::vec3 out = hit_pos - on;
            out = glm::dot(out, out) > 1e-6f ? glm::normalize(out) : -dir;
            blood_wound(int(c - eng.corpses_.data()), near_k, glm::inverse(c->q0[near_k]) * (on + out * parts[near_k].radius - c->p0[near_k]));
        }
        log::infof("[ragdoll] shot in the %s: %.1f kg m/s along (%.2f, %.2f, %.2f) - that part +%.2f m/s, the whole body +%.3f m/s", kParts[near_k].bone, double(J), dir.x, dir.y, dir.z,
                   double(hit::delta_v(J, parts[near_k].mass)), double(hit::delta_v(J, hit::kBodyMass)));
    }
    });
    c->age = c->unseen_seconds = 0.0f;
    c->went = c->fastest = 0.0f; c->told = false; c->pelvis_last = c->p0[0];
    // (the raise is the physics' alone: the drawn body is taken from where each part WAS in the pose - corpses_update)
    if (rag_raise > 0.0f) for (int k = 0; k < kCorpseParts; ++k) c->p0[k].y -= rag_raise;
    c->car_pin = 0; c->pin_tried = false;
    c->av.id = 1;
    c->av.corpse = true;
    c->av.cabin_char = 0.f;
    c->av.head_damage = from ? from->head_damage : bodyhit::HeadDamage{};
    c->av.loss = {}; c->av.pieces.clear(); c->av.piece_drawn = 0;
    c->av.pose_rows.clear();
    c->av.drawn = true;
    c->av.model = c->av.prev_model = glm::translate(glm::mat4(1.0f), c->origin);
    c->av.person = person;
    c->av.wounds = {}; c->av.wound_next = 0;
    if (from) { c->av.wounds = from->wounds; c->av.wound_next = from->wound_next; }      // (the bullet holes go with the body)
    c->av.dress = dress;
    c->av.build = from ? from->build : uint8_t(eng.player_build_);
    c->av.outfit = uint8_t(outfit);      // (what he wore: a player's chosen outfit)      // (no avatar: the local player's own body - a MetaHuman when player_mh says so)
    c->av.unarmed = true;
    // (no pop on the frame of the hand-over: the same mesh level, and last frame's pose and place
    //  of the body that was drawn, so its motion vectors go on - corpses_update shifts them on)
    c->av.mesh_lod = from ? from->mesh_lod : 0;
    c->av.palette = from ? from->palette_prev : -1;
    if (from && from->palette_prev >= 0) c->av.prev_model = from->prev_model * build;
    c->av.view_inv = view_inv;
    c->av.eye = glm::vec3(view_inv[3]);
    c->av.muzzle_t = 0.0f;
    c->av.recoil_t = 0.0f;
    c->av.settle = 0.0f;        // frames skinned since the physics went to sleep
    // (the shot that killed took a limb off: game/gore.h)
    if (from && !c->car_pin) for (int k = gore::kFirstLimb; k < kCorpseParts; ++k) if (from->loss.cut(k)) gore_cut(*c, k, hit_dir, true);
    if (c->av.head_damage.gone()) { const int skull = eng.sys<BodySys>().body_bone("Head"); for (auto& w : c->av.wounds) if (w.bone == skull) w = {}; }
    else if (c->av.skull_open() && blow_kind == 0 && !c->car_pin)      // (it empties itself)
        blood_wound(int(c - eng.corpses_.data()), 2, glm::inverse(c->q0[2]) * (hit_pos + 0.14f * glm::normalize(hit_dir + glm::vec3(0.0f, 1e-5f, 0.0f)) - c->p0[2]), 3.0f);
    corpse_obstacles(0.0f);     // (the cars beside it are there before it falls)
    if (c->car_pin && blow_kind==0) {
        // Preserve the cabin's translation. Hand-over from a seated animation
        // can otherwise give the feet and shoulders conflicting velocities.
        const glm::vec3 base=eng.physics_->ragdoll_part_velocity(c->rag,0);
        for (size_t k=1; k<kCorpseParts; ++k) {
            const glm::vec3 rel=eng.physics_->ragdoll_part_velocity(c->rag,k)-base;
            eng.physics_->ragdoll_set_velocity(c->rag,k,base+hit::limit_speed(rel,k<=2?1.35f:1.9f));
        }
    }
    medic_corpse_fell(*c, hit_pos, from);      // (a case for the ambulances - dead, or wounded: medic_world.cpp)
}

// A bolt through a body that fell or is falling. The bolt's own body does not touch it (the
// physics' CORPSE layer: it would throw it out of sight); the part it passes through gets a
// knock a body can take - it jerks, and bleeds. True: the bolt ends here.
bool InjurySys::corpse_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy, bool close) {
    if (!eng.physics_ || std::getenv("VIBE_TEST_BOLTS_HIT_BODIES")) return false;
    if (eng.sys<NpcsSys>().dying_bolt_hits(a, b, hit, heavy, close)) return true;
    const glm::vec3 d = b - a;
    const float dd = glm::dot(d, d);
    if (dd < 1e-8f) return false;
    using bodyhit::Zone;
    Zone best_zone=Zone::None;
    Corpse* best_c = nullptr; int best_k = -1; float best_t = 2.0f;
    for (Corpse& c : eng.corpses_) {
        if (!c.rag) continue;
        // The solver's neck and spine share an end cap. Prefer the actual
        // face and chest of the last drawn pose, including its ground lift.
        if (!c.av.pose_rows.empty()) {
            const auto offset=c.pelvis_last-a;
            const auto separation=offset-d*std::clamp(glm::dot(offset,d)/dd,0.f,1.f);
            if (glm::dot(separation,separation)>2.5f*2.5f) continue;
            bodyhit::Shape shape;
            if (eng.sys<BodySys>().avatar_shape(c.av,shape)) {
                if (c.av.head_damage.gone()) shape.parts[int(Zone::Head)].radius=0.f;
                if (c.av.loss.any()) for (int z = int(Zone::LeftArm); z <= int(Zone::RightFoot); ++z)
                    if (!c.av.loss.attached(bodyhit::rag_part(Zone(z)))) shape.parts[z].radius = 0.f;
                const auto contact=shape.trace(a,b);
                if (contact.fraction<best_t) {
                    best_c=&c;
                    best_t=contact.fraction;
                    best_zone=contact.zone;
                    best_k=bodyhit::rag_part(best_zone);
                }
                continue;
            }
        }
        // Before the first skinned frame only the physical pose exists.
        for (int k = 0; k < kCorpseParts; ++k) {
            if (k==2 && c.av.head_damage.gone()) continue;
            glm::vec3 p = c.p0[k]; glm::quat q = c.q0[k];
            if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
            if (glm::distance(p, a) > glm::length(d) + 1.5f) continue;
            // Sweep the complete capsule so a glancing hit cannot fall between samples.
            const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
            const float t = bodyhit::Capsule{p-h,p+h,c.rad[k]}.fraction(a,b);
            if (t < best_t) { best_t=t; best_c=&c; best_k=k; best_zone=Zone::None; }
        }
    }
    if (!best_c) return false;
    hit = a + d * best_t;
    const glm::vec3 dir = glm::normalize(d);
    // (one bullet's momentum, 3.6 kg m/s - npc/hit_physics.h. Was mass x 2.5, up to 22 kg m/s a bolt: a burst pushed the
    //  body along. VIBE_TEST_OLD_KNOCK=1: as it was, to show the fault.)
    static const bool old_knock = std::getenv("VIBE_TEST_OLD_KNOCK") != nullptr;
    const bool dead=best_c->fallen<0 && best_c->fate!=1;
    finish_fall(*best_c);
    eng.physics_->ragdoll_impulse(best_c->rag, size_t(best_k), dir * (old_knock ? std::min(best_c->mass[best_k] * 2.5f, 22.0f) : hit::bullet_impulse()), hit);
    constexpr Zone sites[] = {Zone::Abdomen,Zone::Chest,Zone::Head,Zone::LeftArm,Zone::RightArm,
        Zone::LeftForearm,Zone::RightForearm,Zone::LeftThigh,Zone::RightThigh,Zone::LeftShin,Zone::RightShin};
    static_assert(sizeof(sites)/sizeof(sites[0]) == kCorpseParts);
    const bodyhit::Site site{best_zone==Zone::None ? sites[best_k] : best_zone,heavy,close};
    auto& av=best_c->av;
    const bool burst=dead && av.head_damage.strike(site);
    if (burst) {
        av.settle=0.f;
        const int skull=eng.sys<BodySys>().body_bone("Head");
        for (auto& w:av.wounds) if (w.bone==skull) w={};
    } else eng.sys<BodySys>().avatar_wound(av, hit, dir, site, dead);
    if (const int off = dead && !best_c->car_pin ? av.loss.strike(site) : -1; off >= 0) gore_cut(*best_c, off, dir, true);
    if (std::getenv("VIBE_TEST_HIT_BURST"))
        log::infof("[hit] body %d part %d, head damage %u, burst %d, wounds %u",
                   int(best_c-eng.corpses_.data()),best_k,unsigned(av.head_damage.hits),int(burst),unsigned(av.wound_next));
    if (site.zone == Zone::Head && best_c->fate == 1) {
        best_c->fate = 0;
        medic_corpse_fell(*best_c,hit,nullptr);
    }
    body_hit_sound(hit, site, false);
    spawn_blood(hit, dir, true, site, burst);
    return true;
}

// WHAT A BODY THAT FELL LIES ON. The physics' world (Jolt, NON_MOVING) has the level's boxes -
// castle, walls, the station's and the pavilion's .col boxes (tables, counters, booths, stools,
// benches, desks), trees, rocks, bridges - the home terrain and each body's own floor slab; the
// driven car is a vehicle of the physics (layer CAR). It did NOT have what is no obstacle to a
// walker: the chairs (a chair is sat on: the station's 16 diner chairs, the pavilion's desk and
// meeting chairs, its sofas have no collider at all) and every car but the driven one (the
// parked cars and the NPC engine's have no physics). A body shot beside them fell through.
// Now, in the physics' CORPSE layer (only fallen bodies meet them; walkers, bolts and the driven
// car do not): a seat and a backrest box for every such seat of the sites' .nav files (made
// once), and the cars within 9 m of a body as bodies moved with them (PhysicsWorld::
// corpse_cars_set; while any body lies there). VIBE_LOG_CORPSE_OBST=1: what was added.
void InjurySys::corpse_obstacles(float dt) {
    if (!eng.physics_) return;
    static const bool lg = std::getenv("VIBE_LOG_CORPSE_OBST") != nullptr;
    if (!eng.corpse_props_made_) {
        eng.corpse_props_made_ = true;
        std::vector<PhysicsWorld::CorpseProp> props;
        auto read = [&](const char* path, glm::vec3 base) {
            if (base == glm::vec3(0.0f)) return;                      // (the site is not placed)
            FILE* fp = std::fopen(res::where(path).c_str(), "r");
            if (!fp) return;
            char line[256], kind[32];
            int n = 0;
            while (std::fgets(line, sizeof(line), fp)) {
                float x, y, z, yaw;
                if (std::sscanf(line, "seat %31s %f %f %f %f", kind, &x, &y, &z, &yaw) != 5) continue;
                const std::string k(kind);
                // seat half width / half depth / height under the top, the back's offset behind,
                // its height above the seat and its half width (the models: tools/gasstation
                // chair(), tools/office chair() and sofa())
                float hw, hd, h, back, bh, bw;
                if (k == "chair")                    { hw = 0.21f; hd = 0.21f; h = 0.50f; back = 0.215f; bh = 0.42f; bw = 0.20f; }
                else if (k == "desk" || k == "meet") { hw = 0.24f; hd = 0.22f; h = 0.40f; back = 0.25f;  bh = 0.55f; bw = 0.22f; }
                else if (k == "sofa")                { hw = 0.40f; hd = 0.30f; h = 0.42f; back = 0.36f;  bh = 0.40f; bw = 0.40f; }
                else continue;                        // (stools, booths, benches, picnic tables: colliders of their own)
                const glm::vec3 s = base + glm::vec3(x, y, z);
                const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw));
                // (a box turned by -yaw about y has its x axis along the seat's right: (cos yaw, 0, sin yaw))
                props.push_back({ s - glm::vec3(0.0f, 0.5f * h, 0.0f), glm::vec3(hw, 0.5f * h, hd), -yaw });
                props.push_back({ s - fwd * back + glm::vec3(0.0f, 0.5f * bh + 0.05f, 0.0f), glm::vec3(bw, 0.5f * bh, 0.03f), -yaw });
                ++n;
            }
            std::fclose(fp);
            log::infof("[ragdoll] %d seats of %s are something a fallen body lies on", n, path);
        };
        read("assets/places/service_station/gasstation.nav", eng.station_pos_);
        read("assets/places/office/office.nav", eng.office_pos_);
        if (!props.empty()) eng.physics_->corpse_props_add(props.data(), props.size());
    }
    // The shelter parts still standing are gathered beside each ragdoll below.
    // The cars near any body that lies or falls.
    static std::vector<PhysicsWorld::CorpseCar> cars;
    cars.clear();
    // (2026-12-01: round where the pelvis IS - a body in a car that rolls on goes with it - and a body
    //  in a car's cabin gets the cabin's inside and is held in its seat: jeep.cpp car_inside)
    uint32_t inside_of[kBodySlots] = {};
    static_assert(std::tuple_size<decltype(eng.corpses_)>::value == kBodySlots, "inside_of");
    for (size_t ci = 0; ci < eng.corpses_.size(); ++ci) {
        Corpse& c = eng.corpses_[ci];
        if (!c.rag) continue;
        glm::vec3 pel = c.p0[0]; glm::quat pq;
        eng.physics_->ragdoll_part(c.rag, 0, pel, pq);
        const size_t before = cars.size();
        // A pedestrian crossing a cabin bound during a roll remains outside.
        // Never replace the exterior by the seat or attach the pelvis.
        const float cabin = eng.sys<CarCrashSys>().corpse_car_bodies(pel, 9.0f, cars, c.blow==1);
        if (cabin > 0.f && c.av.cabin_char < 1.f && dt > 0.f) {
            const float before_char = c.av.cabin_char;
            c.av.cabin_char = crashfx::occupant_char(before_char, cabin, dt);
            if (lg && (before_char == 0.f || c.av.cabin_char == 1.f))
                log::infof("[ragdoll] cabin fire on body %zu: char %.3f", ci, double(c.av.cabin_char));
        }
        roadside::stops::ragdoll(pel,cars);
        for (size_t i = before; i < cars.size(); ++i) if (cars[i].key & 0x40000000u) inside_of[ci] = cars[i].key;
        // (one car near two bodies: once)
        for (size_t i = before; i < cars.size();) {
            bool dup = false;
            for (size_t j = 0; j < before; ++j) if (cars[j].key == cars[i].key) dup = true;
            if (dup) cars.erase(cars.begin() + ptrdiff_t(i)); else ++i;
        }
    }
    // (a car with a body inside is its inside only: its solid boxes round the same body would throw it out)
    {
        std::vector<uint32_t> inside;
        for (const auto& o : cars) if (o.key & 0x40000000u) inside.push_back(o.key & ~0x40000000u);
        if (!inside.empty())
            cars.erase(std::remove_if(cars.begin(), cars.end(), [&](const PhysicsWorld::CorpseCar& k) {
                return !(k.key & 0x40000000u) && std::find(inside.begin(), inside.end(), k.key) != inside.end(); }), cars.end());
    }
    if (eng.rbreak_) for (const auto& p:eng.rbreak_->pieces)
        if (p.body && prop_break::source_of(p.id)==prop_break::Source::Shelter)
            roadside::stops::landing(stop_damage::index(p.id),cars);
    const size_t had = eng.physics_->corpse_cars_count();
    eng.physics_->corpse_cars_set(cars.data(), cars.size(), dt);
    if (lg && had != eng.physics_->corpse_cars_count()) log::infof("[ragdoll] %zu car(s) are something a fallen body lies on", eng.physics_->corpse_cars_count());
    // (the seat belt: once, the moment it falls; VIBE_NO_CAR_PIN=1 leaves it loose in the cabin)
    static const bool no_pin = std::getenv("VIBE_NO_CAR_PIN") != nullptr;
    for (size_t ci = 0; ci < eng.corpses_.size(); ++ci) {
        Corpse& c = eng.corpses_[ci];
        if (!c.rag || c.pin_tried) continue;
        c.pin_tried = true;
        if (!inside_of[ci] || c.blow==1) continue;
        c.car_pin = (!no_pin && eng.physics_->ragdoll_pin_to_corpse_car(c.rag, 0, inside_of[ci], 0.055f)) ? inside_of[ci] : 0u;
        log::infof("[ragdoll] a body died in a car (key %u): it stays in the cabin%s", inside_of[ci] & 0xFFFFu, c.car_pin ? ", its pelvis held to the seat" : " (not held)");
    }
}

// A ragdoll owns one suspended walk. Losing that ragdoll to a stretcher,
// another injury, or the body budget must also release the reservation.
void InjurySys::finish_fall(Corpse& c) {
    if (c.fallen>=0 && eng.npc_ && !eng.npc_->replica()) eng.npc_->leave_fallen(c.fallen,c.fallen_look);
    c.fallen=-1;
}

// Before the NPC snapshot, so one frame never draws both bodies. The
// authoritative pedestrian stream decides when a remote person reappears.
bool InjurySys::corpse_get_up(Corpse& c, float dt) {
    const int id=c.fallen;
    if (id<0 || !eng.physics_ || !eng.npc_ || !c.rag || dt<=0) return false;
    const bool remote=eng.npc_->replica();
    if (remote) {
        if (size_t(id)>=eng.npc_views_.size()) return false;
        const auto& v=eng.npc_views_[id];
        if (v.hidden) { c.saw_hidden=true; eng.npc_gone_[id]=0; return false; }
        const bool returned=v.recovery.active() && v.recovery.serial!=c.recovery_before.serial;
        if (!returned && !c.saw_hidden && c.age<3.f) return false;
        eng.npc_gone_[id]=0;
        if (!returned || v.kind!=npc::Kind::Person || v.look!=c.fallen_look ||
            c.age>20.f || glm::distance(v.pos,c.pelvis_last)>1.2f) return true;
    }

    glm::vec3 hip, head;
    glm::quat pelvis, skull;
    if (!eng.physics_->ragdoll_part(c.rag,0,hip,pelvis) || !eng.physics_->ragdoll_part(c.rag,2,head,skull)) {
        finish_fall(c);
        return false;
    }
    const auto velocity=eng.physics_->ragdoll_part_velocity(c.rag,0);
    const auto chest=eng.physics_->ragdoll_part_velocity(c.rag,1);
    const float speed=std::max(glm::length(velocity),glm::length(chest));
    glm::vec3 feet(hip.x,eng.sys<CarGroundSys>().people_ground(hip.x,hip.z),hip.z);
    const auto axis=head-hip;
    const auto across=(pelvis*glm::inverse(c.q0[0]))*c.half0[0];
    const auto front=glm::cross(axis,across);
    const float faceY=front.y/std::max(.0001f,glm::length(front));
    const auto face=faceY>.43f ? game::Landing::Back : faceY<-.43f ? game::Landing::Front : game::Landing::Side;
    const auto dir=face==game::Landing::Back ? -axis : axis;
    float yaw=std::atan2(dir.x,-dir.z);
    static const bool logging=std::getenv("VIBE_LOG_HITS")!=nullptr;
    if (!remote) {
        const float gap=hip.y-feet.y;
        const bool grounded=gap>-.08f && gap<.47f && !c.car_pin && c.wet<.18f &&
            std::abs(head.y-eng.sys<CarGroundSys>().people_ground(head.x,head.z))<.64f;
        const auto slot=uint32_t(&c-eng.corpses_.data());
        const bool clear=grounded && speed<=.55f && hit::can_stand(vspace_ptr(),slot,feet,yaw);
        const bool ready=c.fall.sample(dt,c.age,std::min(velocity.y,chest.y),speed,grounded,clear);
        const bool aid=c.age>18.f || c.fall.outcome()==game::FallOutcome::Aid;
        if (logging && (ready || aid || eng.frame_number_%60==0))
            log::infof("[recover] %d age %.2f launch %.2f fall %.2f speed %.2f gap %.2f ground %d clear %d rest %.2f outcome %d face %d",
                id,c.age,c.fall.launch,c.fall.drop,speed,gap,int(grounded),int(clear),c.fall.still,int(c.fall.outcome()),int(face));
        if (aid) { finish_fall(c); return false; }
        if (!ready) return false;
    } else {
        feet=eng.npc_views_[id].pos;
        yaw=eng.npc_views_[id].yaw;
    }

    auto& wound=eng.npc_injury_[id];
    glm::vec3 leg[2]; glm::quat q;
    const bool legs=eng.physics_->ragdoll_part(c.rag,9,leg[0],q) && eng.physics_->ragdoll_part(c.rag,10,leg[1],q);
    const float side=legs && std::abs(leg[1].y-leg[0].y)>.045f ? (leg[1].y<leg[0].y ? 1.f:-1.f) :
                     ((c.fall.seed&512u) ? 1.f:-1.f);
    const auto cue=remote ? eng.npc_views_[id].recovery :
                   hit::after_fall(c.recovery_before,c.fall.cue(face,side,uint16_t(1u+eng.frame_number_%65535u)));
    if (!remote && !eng.npc_->get_up(id,c.fallen_look,feet,yaw,cue)) {
        finish_fall(c);
        return false;
    }
    wound.follow(id,c.fallen_look,cue);
    if (logging) log::infof("[recover] %d rising for %.2f s, limp %.2f s side %.0f face %d serial %u elapsed %.2f",
        id,wound.gait.rise.duration,wound.gait.rise.limp,wound.gait.side,int(cue.face),unsigned(cue.serial),cue.elapsed);
    if (remote && wound.gait.rise.progress()>.36f) return true;
    // Reconstruct only once. Unsimulated fingers, feet, etc. inherit their
    // parent's rotation delta, exactly as they do in corpses_update.
    auto& pose=wound.landing;
    const size_t count=c.R0.size();
    std::vector<int> part(count,-1);
    glm::quat delta[kCorpseParts];
    for (int k=0;k<kCorpseParts;++k) {
        const int bone=eng.sys<BodySys>().body_bone(kParts[k].bone);
        if (size_t(bone)<count) part[bone]=k;
        glm::vec3 p;
        delta[k]=eng.physics_->ragdoll_part(c.rag,k,p,q) ? q*glm::inverse(c.q0[k]) : glm::quat(1,0,0,0);
    }
    const glm::quat local=glm::angleAxis(yaw,glm::vec3(0,1,0));
    pose.rotation.resize(count);
    for (size_t j=0;j<count;++j) {
        const int parent=eng.body_bones_[j].parent;
        if (part[j]<0) part[j]=parent>=0 ? part[parent] : 0;
        glm::mat3 R=c.R0[j];
        for (int i=0;i<3;++i) R[i]=glm::normalize(R[i]);
        pose.rotation[j]=glm::normalize(delta[part[j]]*glm::quat_cast(R));
    }
    const int hips=eng.sys<BodySys>().body_bone("Hips");
    for (size_t j=count;j-->0;) {
        const int parent=eng.body_bones_[j].parent;
        if (int(j)==hips) {
            pose.hip=local*(hip-feet+delta[0]*(c.P0[j]-(c.p0[0]-c.origin)));
            pose.rotation[j]=local*pose.rotation[j];
        } else if (parent>=0) pose.rotation[j]=glm::inverse(pose.rotation[parent])*pose.rotation[j];
    }
    if (!remote) if (auto* space=vspace_ptr()) space->drop(hit::fallen_key(uint32_t(&c-eng.corpses_.data())));
    cancel_aid(c);
    return true;
}

void InjurySys::corpses_update(float dt) {
    if (!eng.physics_) return;
    corpse_obstacles(dt);
    auto* const recovery_space=vspace_ptr();
    const size_t nb = eng.body_bones_.size();
    // A BODY LIES ON THE LAND AS DRAWN (LieState, above). The land as the eye sees it at a point - what people
    // stand on where that is not open land (a pad, a deck) or the point is beyond the close land's reach:
    static const bool no_lie = std::getenv("VIBE_NO_LIE_RELIEF") != nullptr || std::getenv("VIBE_RAG_FIELD_CLOSE") != nullptr;
    static const bool log_lie = std::getenv("VIBE_LOG_LIE") != nullptr;
    const glm::vec3 lie_eye = eng.current_frame_view_.eye_pos;
    const int lie_oct = std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24);
    const auto drawn_at = [&](float x, float z, float stand) {
        const float ed = glm::distance(glm::vec3(x, stand, z), lie_eye);
        const float cl = ed < 60.0f ? ground_close(x, z, stand, eng.sample_terrain_height(x, z), eng.rt_.water_level, lie_oct, ed) : kGroundNotLand;
        return cl > kGroundNotLand * 0.5f ? std::clamp(cl, stand - npc::kCloseMax, stand + npc::kCloseMax) : stand;
    };
    // (both ends of every part's capsule: `need` the most an underside lies under the drawn land, `gap` the
    //  least it is over the physics' ground - npc/foot_height.h lying_lift)
    const auto contact_mesh = [](const Corpse& c) {
        const auto look = c.av.person ? people_look(c.av.person, c.av.dress) : people_soldier_look();
        const auto ki = rt_body_kind_index(c.av.build, c.av.person ? &look : nullptr, c.av.outfit);
        const auto& kinds = rt_body_kinds();
        return ki < kinds.size() ? kinds[ki] : RtBodyKind{};
    };
    // Match skin_rt.comp, including extra outfit bones after the base skeleton.
    const auto skin_point = [&](const Corpse& c, size_t i, int* dominant) {
        const auto& rows = c.av.pose_rows;
        const RtBodyPoint& s = rt_body_points()[i];
        const glm::vec4 x(s.position, 1.f);
        glm::vec3 o(0.f);
        float best = 0.f;
        for (int k = 0; k < 4; ++k) {
            const float w = s.weight(k);
            if (w <= 0.f) continue;
            const size_t b = s.bone[k];
            if (b >= rows.size() / 3) continue;
            if (dominant && w > best && b < eng.body_bones_.size()) {
                best = w;
                *dominant = int(b);
            }
            const auto* r = rows.data() + 3 * b;
            o += w * glm::vec3(glm::dot(r[0], x), glm::dot(r[1], x), glm::dot(r[2], x));
        }
        return glm::vec3(c.av.model * glm::vec4(o, 1.f));
    };
    // Once on settling, retain the lowest point of each 10 cm patch. The
    // physics field is coarser than a curb. Query terrain only for occupied
    // patches and leave bodies supported by seats and other objects alone.
    const auto rest_contact = [&](const Corpse& c) {
        const auto mesh = contact_mesh(c);
        const size_t end = size_t(mesh.vfirst) + mesh.vcount;
        if (!mesh.vcount || end > rt_body_points().size()) return 0.f;
        constexpr int side = 28;
        glm::vec3 low[side * side];
        for (auto& v : low) v.y = 1e9f;
        const size_t stride = (size_t(mesh.vcount) + 3071) / 3072;
        for (size_t i = mesh.vfirst; i < end; i += stride) {
            const glm::vec3 w = skin_point(c, i, nullptr);
            const auto cell = [](float d) { return std::clamp(int(side * .5f + 10.f * d), 0, side - 1); };
            auto& v = low[side * cell(w.z - c.pelvis_last.z) + cell(w.x - c.pelvis_last.x)];
            if (w.y < v.y) v = w;
        }
        float gap = 1e9f;
        for (const auto& w : low) if (w.y < 1e8f) {
            const float floor = eng.sys<CarGroundSys>().people_ground(w.x, w.z);
            if (w.y < floor + 0.22f) gap = std::min(gap, w.y - drawn_at(w.x, w.z, floor));
        }
        return std::abs(gap) < .10f ? std::clamp(-gap - .002f, -.025f, .055f) : 0.f;
    };
    const auto lie_measure = [&](const Corpse& c, float& need, float& gap) {
        need = npc::kNoSolid; gap = 1e9f;
        for (int k = 0; k < kCorpseParts; ++k) {
            glm::vec3 p = c.p0[k]; glm::quat q = c.q0[k];
            if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
            const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
            const float hl = std::max(glm::length(h), 1e-4f), r = std::min(c.rad[k], 2.0f * hl * 0.49f);
            const glm::vec3 hc = h * (std::max(hl - r, 0.0f) / hl);
            // (its two ends, and a little beyond each: the hand, the foot - flesh the capsules do not reach; 6 cm: with more a body on a slope hung a hand over the land)
            const glm::vec3 beyond = h * ((hl + 0.06f) / hl);
            for (int e = 0; e < 4; ++e) {
                const glm::vec3 end = e == 0 ? p - hc : e == 1 ? p + hc : e == 2 ? p - beyond : p + beyond;
                const float bottom = end.y - (e < 2 ? r : std::min(r, 0.045f)), stand = eng.sys<CarGroundSys>().people_ground(end.x, end.z);
                gap = std::min(gap, bottom - stand);
                if (bottom - stand > 0.6f) continue;                 // (held up in the air: it rests on nothing here)
                need = std::max(need, drawn_at(end.x, end.z, stand) - bottom);
            }
        }
    };
    vibe::fn_part([&] {
    for (Corpse& c : eng.corpses_) {
        if (!c.rag) continue;
        c.av.palette_prev = c.av.palette;        // (on the first frame: the living body's last pose, set by corpse_spawn)
        if (c.age > 0.0f) c.av.prev_model = c.av.model;
        c.av.palette = -1;
        gore_tick(c, dt);
        // MUSCLES LET GO, NOT A SWITCH (2026-12-22): for the first second the joints still hold the pose the body falls in, weaker
        // and weaker; a head shot has none of it (PhysicsWorld::ragdoll_tone).
        if (eng.physics_ && c.blow == 0 && !c.car_pin && c.tone >= 0.0f) {
            constexpr float kTone = 1.1f;
            const float u = c.av.head_broken() ? 0.0f : glm::clamp(1.0f - c.age / kTone, 0.0f, 1.0f);
            c.tone = u > 0.0f ? u * u : -1.0f;
            eng.physics_->ragdoll_tone(c.rag, std::max(c.tone, 0.0f));
        }
        c.age += dt;
        if (c.age>=35.f && c.fallen<0) {
            const auto p=c.pelvis_last;
            const auto offset=p-lie_eye;
            const float distance=glm::length(offset);
            const bool visible=distance<35.f || (distance<200.f &&
                -(glm::mat3(eng.current_frame_view_.view)*offset).z>.2f*distance) ||
                (recovery_space && recovery_space->seen(p,200.f));
            c.unseen_seconds=visible ? 0.f : c.unseen_seconds+dt;
            const bool lost=c.wet>.8f || c.car_pin || p.y<-1000.f;
            if (c.unseen_seconds>=10.f && npc::recovery::retire_body(c.age,distance,c.unseen_seconds,
                    medic_keeps_corpse(c),lost)) {
                cancel_aid(c);
                if (recovery_space && !(eng.npc_ && eng.npc_->replica()))
                    recovery_space->drop(hit::fallen_key(uint32_t(&c-eng.corpses_.data())));
                eng.physics_->remove_ragdoll(c.rag);
                c.rag=0;
                c.av.drawn=false;
                continue;
            }
        }
        // A live pedestrian briefly guards the near side and reaches
        // with the other arm. Follow the rotating torso, even on a bonnet.
        // Equal and opposite impulses at one point keep both total linear
        // and angular momentum intact. The joints and contacts stay live.
        if (c.blow==1 && c.fate==1 && c.age<anim::impact::kRelease && dt>0.f && !c.car_pin) {
            glm::vec3 chest;
            glm::quat rotation;
            if (eng.physics_->ragdoll_part(c.rag,1,chest,rotation)) {
                const glm::mat3 frame=glm::mat3_cast(rotation*glm::inverse(c.q0[1]))*glm::mat3(c.eye0);
                const auto chest_v=eng.physics_->ragdoll_part_velocity(c.rag,1);
                const float across=glm::dot(c.av.hit_dir,glm::vec3(c.eye0[0]));
                const bool right_guard=std::abs(across)>.12f ? across<0.f : (c.source_agent&1)!=0;
                for (int i=0;i<2;++i) {
                    const int part=5+i;
                    glm::vec3 forearm;
                    glm::quat q;
                    if (!eng.physics_->ragdoll_part(c.rag,part,forearm,q)) continue;
                    const auto relative=eng.physics_->ragdoll_part_velocity(c.rag,part)-chest_v;
                    const auto dv=anim::impact::brace(c.age,dt,(i==1)==right_guard,i ? 1.f:-1.f,
                        frame[1],frame[0],-frame[2],forearm-chest,relative);
                    if (glm::dot(dv,dv)<1e-10f) continue;
                    eng.physics_->ragdoll_impulse(c.rag,part,dv*c.mass[part],forearm);
                    eng.physics_->ragdoll_impulse(c.rag,1,-dv*c.mass[part],forearm);
                }
            }
        }
        // A SHOT BODY FALLS (npc/hit_physics.h): the first second no part of it moves faster than a body falls,
        // whatever pushes it - a seat it was shot on, a wall it stood in. Not while a car that moves is at it:
        // that is a blow of its own. What had to be held is said with the rest ("pushed to").
        // (2026-12-05, npc/hit_physics.h "THE LAST WAYS A SHOT BODY FLEW": kShotHold, its middle held too, and only a
        //  car that touches it - its footprint - lets it go; a car that passes a lane over is no blow)
        if (c.blow == 0 && c.age < hit::kShotHold && !c.car_pin) {
            glm::vec3 pel = c.p0[0]; glm::quat pq;
            eng.physics_->ragdoll_part(c.rag, 0, pel, pq);
            bool car = false;
            for (const JeepState* J : eng.jeep_all_)
                if (J && J->posed && glm::length(J->st.velocity) > 1.0f) {
                    const glm::vec3 f = glm::vec3(J->st.body[2]);      // (its body's z: the car's length)
                    if (hit::car_at_body(glm::vec3(J->st.body[3]), std::atan2(-f.x, f.z), 2.6f, 1.1f, pel)) car = true;
                }
            for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Car && !v.hidden && std::abs(v.speed) > 1.0f && hit::car_at_body(v.pos, v.yaw, 2.6f, 1.1f, pel)) car = true;
            if (!car) {
                const float lim = std::max(hit::shot_part_speed_limit(eng.physics_->gravity()), c.walk + 6.0f);
                uint32_t flying = 0;                                              // (a limb that came off flies: game/gore.h)
                for (int k = 0; k < kCorpseParts; ++k) if (!c.av.loss.attached(k)) flying |= 1u << k;
                const float top = eng.physics_->ragdoll_limit_speed(c.rag, lim, flying);
                if (top > lim) c.held = std::max(c.held, top);
                // its middle: no faster along the ground than it walked and a topple (every part alike: the fall is kept)
                glm::vec3 mom(0.0f); float msum = 0.0f;
                for (int k = 0; k < kCorpseParts; ++k) if (!(flying >> k & 1u)) { mom += eng.physics_->ragdoll_part_velocity(c.rag, size_t(k)) * c.mass[k]; msum += c.mass[k]; }
                if (msum > 0.0f) {
                    const glm::vec3 com = mom / msum, fix = hit::shot_hold_correction(com, c.walk);
                    if (glm::dot(fix, fix) > 1e-6f) {
                        for (int k = 0; k < kCorpseParts; ++k) if (!(flying >> k & 1u)) eng.physics_->ragdoll_set_velocity(c.rag, size_t(k), eng.physics_->ragdoll_part_velocity(c.rag, size_t(k)) + fix);
                        c.held = std::max(c.held, glm::length(glm::vec2(com.x, com.z)));
                    }
                }
            }
        }
        // A LIMP BODY DOES NOT STAND, SQUAT OR KNEEL (engine/ragdoll_joints.h limp_topple): a body held up on its own folded
        // legs is pulled over sideways until it lies. Not a body held in a car's seat.
        // VIBE_NO_LIMP_TOPPLE=1: without (as before, to compare).
        float fly_pull = 0.0f;
        if (static const bool no_limp = std::getenv("VIBE_NO_LIMP_TOPPLE") != nullptr; !no_limp && !c.car_pin && limp_[size_t(&c - eng.corpses_.data())] < ragdoll::kLimpMost && dt > 0.0f) {
            glm::vec3 pp0 = c.p0[0], pp1 = c.p0[1]; glm::quat q0 = c.q0[0], q1 = c.q0[1];
            if (eng.physics_->ragdoll_part(c.rag, 0, pp0, q0) && eng.physics_->ragdoll_part(c.rag, 1, pp1, q1)) {
                const glm::vec3 a = ragdoll::limp_topple((q1 * glm::inverse(c.q0[1])) * c.half0[1], (q0 * glm::inverse(c.q0[0])) * c.half0[0], pp0.y - eng.sys<CarGroundSys>().people_ground(pp0.x, pp0.z),
                                                         glm::length(eng.physics_->ragdoll_part_velocity(c.rag, 0)), c.age, ((&c - eng.corpses_.data()) & 1) != 0);
                if (glm::dot(a, a) > 0.0f) {
                    fly_pull = glm::length(a) * ragdoll::limp_pull(limp_[size_t(&c - eng.corpses_.data())]);
                    eng.physics_->ragdoll_impulse(c.rag, 1, a * (ragdoll::limp_pull(limp_[size_t(&c - eng.corpses_.data())]) * eng.physics_->gravity() * (c.mass[1] + c.mass[2]) * std::min(dt, 0.05f)), pp1);      // (it wakes a body that fell asleep standing)
                    limp_[size_t(&c - eng.corpses_.data())] += dt;
                }
            }
        }
        // VIBE_LOG_RAG_FLY=1: every frame of a body's first 0.6 s - its pelvis over the ground and its velocity, the body's
        // middle's velocity, its fastest part, and the limp pull (in the chest's and head's weights) put on it this frame.
        if (static const bool log_fly = std::getenv("VIBE_LOG_RAG_FLY") != nullptr; log_fly && c.age < 0.6f) {
            glm::vec3 pp = c.p0[0]; glm::quat pq;
            eng.physics_->ragdoll_part(c.rag, 0, pp, pq);
            const glm::vec3 pv = eng.physics_->ragdoll_part_velocity(c.rag, 0);
            glm::vec3 mom(0.0f); float msum = 0.0f, top = 0.0f; int tk = 0;
            for (int k = 0; k < kCorpseParts; ++k) {
                const glm::vec3 v = eng.physics_->ragdoll_part_velocity(c.rag, size_t(k));
                mom += v * c.mass[k]; msum += c.mass[k];
                if (glm::length(v) > top) { top = glm::length(v); tk = k; }
            }
            const glm::vec3 cm = msum > 0.0f ? mom / msum : glm::vec3(0.0f);
            log::infof("[rag-fly] body %d t %.3f: pelvis %.2f m up, %.2f m from where it stood, v (%.2f %.2f %.2f); middle v (%.2f %.2f %.2f); fastest %s %.1f m/s; pull %.2f",
                       int(&c - eng.corpses_.data()), double(c.age), double(pp.y - eng.sys<CarGroundSys>().people_ground(pp.x, pp.z)), double(glm::length(glm::vec2(pp.x - c.origin.x, pp.z - c.origin.z))),
                       double(pv.x), double(pv.y), double(pv.z), double(cm.x), double(cm.y), double(cm.z), kParts[tk].bone, double(top), double(fly_pull));
        }
        vibe::fn_part([&] {
        if (!c.told && c.age >= (log_lie ? 6.0f : 3.0f)) {   // allow the mesh contact to settle before the vertex scan
            c.told = true;
            if (const float lt = limp_[size_t(&c - eng.corpses_.data())]; lt > 0.0f) log::infof("[ragdoll] it was held up on its own folded legs for %.2f s: pulled over sideways (limp_topple)", double(lt));
            if (c.held > 0.0f) log::warnf("[ragdoll] a shot body was pushed to %.1f m/s by what it stood or sat in: held to a fall's speed", double(c.held));
            if (c.car_pin) log::infof("[ragdoll] a body in a car went %.1f m with it from (%.1f, %.1f, %.1f), top speed %.1f m/s", double(c.went), c.p0[0].x, c.p0[0].y, c.p0[0].z, double(c.fastest));
            else if (c.blow != 0) log::infof("[ragdoll] %s: it went %.1f m from (%.1f, %.1f, %.1f) (about %.1f m expected), top speed %.1f m/s", c.blow == 1 ? "struck by a car" : "thrown by a blast", double(c.went), c.p0[0].x, c.p0[0].y, c.p0[0].z, double(c.expect), double(c.fastest));
            else if (c.went > 3.0f) log::warnf("[ragdoll] a body flew %.1f m from (%.1f, %.1f, %.1f), top speed %.1f m/s", double(c.went), c.p0[0].x, c.p0[0].y, c.p0[0].z, double(c.fastest));
            else log::infof("[ragdoll] fell within %.1f m of (%.1f, %.1f, %.1f), top speed %.1f m/s", double(c.went), c.p0[0].x, c.p0[0].y, c.p0[0].z, double(c.fastest));
            // where it lies: the lowest part's bottom against the ground drawn under it (people_ground: land, pads,
            // a bus stop's strip, a deck) and against what the physics has there (a ray at the static world)
            {
                int lk = 0; float low_gap = 1e9f, low_y = 0.0f, low_g = 0.0f;
                for (int k = 0; k < kCorpseParts; ++k) {
                    glm::vec3 p = c.p0[k]; glm::quat q = c.q0[k];
                    if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
                    // (the capsule as the physics has it: its radius at most 0.49 of its length - add_ragdoll - and the
                    //  half-length from the middle to a cap's tip, so the cylinder's end is that less the radius)
                    const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
                    const float hl = std::max(glm::length(h), 1e-4f), r = std::min(c.rad[k], 2.0f * hl * 0.49f);
                    const glm::vec3 hc = h * (std::max(hl - r, 0.0f) / hl);
                    const glm::vec3 lowest = p - glm::vec3(0.0f, r, 0.0f) + (hc.y > 0.0f ? -hc : hc);
                    const float g = eng.sys<CarGroundSys>().people_ground(lowest.x, lowest.z);
                    if (lowest.y - g < low_gap) { low_gap = lowest.y - g; lk = k; low_y = lowest.y; low_g = g; }
                }
                glm::vec3 lp = c.p0[lk]; glm::quat lq;
                eng.physics_->ragdoll_part(c.rag, size_t(lk), lp, lq);
                const PhysicsWorld::RayHit rh = eng.physics_->raycast_static(glm::vec3(lp.x, lp.y + 1.0f, lp.z), glm::vec3(0.0f, -1.0f, 0.0f), 4.0f);
                (low_gap < -0.03f ? log::warnf : log::infof)("[ragdoll] lies with its %s %.1f cm %s the ground drawn there (part bottom %.3f, ground %.3f, the physics' ground %s%.3f)",
                    kParts[lk].bone, double(std::abs(low_gap) * 100.0f), low_gap < 0.0f ? "INTO" : "over", double(low_y), double(low_g), rh.hit ? "" : "none ", double(rh.position.y));
                // ... and against the land AS DRAWN from where the eye is (LieState: the drawn body is moved onto it)
                {
                    const LieState& L = lie_[size_t(&c - eng.corpses_.data())];
                    float need = 0.0f, gap = 0.0f;
                    lie_measure(c, need, gap);
                    const float in = need > npc::kNoSolid * 0.5f ? need - L.lift : 0.0f;       // (> 0: that far in the drawn land)
                    (in > 0.03f ? log::warnf : log::infof)("[ragdoll] on the land as drawn from %.1f m: the drawn body moved %+.1f cm; its deepest part %.1f cm %s that land (without the move %.1f cm %s)",
                        double(glm::distance(c.pelvis_last, lie_eye)), double(L.lift * 100.0f), double(std::abs(in) * 100.0f), in > 0.0f ? "INTO" : "over",
                        double(std::abs(need) * 100.0f), need > 0.0f ? "INTO" : "over");
                    if (log_lie) {
                        // (every part: its middle's height over what people stand on, how far its axis leans out of
                        //  the level, its underside's gap)
                        std::string ps;
                        for (int k = 0; k < kCorpseParts; ++k) {
                            glm::vec3 p = c.p0[k]; glm::quat q = c.q0[k];
                            if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
                            const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
                            const float hl = std::max(glm::length(h), 1e-4f), r = std::min(c.rad[k], 2.0f * hl * 0.49f), st = eng.sys<CarGroundSys>().people_ground(p.x, p.z);
                            char b[96]; std::snprintf(b, sizeof(b), "%s%s %+.0f/%.0f/%+.0f", ps.empty() ? "" : ", ", kParts[k].bone, double((p.y - st) * 100.0f), double(std::abs(h.y) / hl * 90.0f), double((p.y - r - std::abs(h.y) * std::max(hl - r, 0.0f) / hl - st) * 100.0f));
                            ps += b;
                        }
                        log::infof("[ragdoll] lie: parts (middle cm over the ground / lean / underside cm): %s", ps.c_str());
                        // what a height field of the drawn land would do here: over 4 x 4 m round the pelvis, the
                        // drawn land against a field of itself at the body's cell (0.5 m), read between its points
                        const float cell = 0.5f, x0 = std::floor(c.pelvis_last.x / cell) * cell - 2.0f, z0 = std::floor(c.pelvis_last.z / cell) * cell - 2.0f;
                        const auto dr = [&](float x, float z) { return drawn_at(x, z, eng.sys<CarGroundSys>().people_ground(x, z)); };
                        float over = 0.0f, under = 0.0f, lo = 1e9f, hi = -1e9f, sum = 0.0f; int n = 0;
                        for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i) {
                            const float x = x0 + cell * float(i), z = z0 + cell * float(j);
                            const float g00 = dr(x, z), g10 = dr(x + cell, z), g01 = dr(x, z + cell), g11 = dr(x + cell, z + cell);
                            for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) {
                                const float fu = (float(u) + 0.5f) / 8.0f, fv = (float(v) + 0.5f) / 8.0f, px = x + cell * fu, pz = z + cell * fv;
                                const float d = dr(px, pz), f = glm::mix(glm::mix(g00, g10, fu), glm::mix(g01, g11, fu), fv), rel = d - eng.sys<CarGroundSys>().people_ground(px, pz);
                                over = std::max(over, d - f); under = std::max(under, f - d);
                                lo = std::min(lo, rel); hi = std::max(hi, rel); sum += rel; ++n;
                            }
                        }
                        log::infof("[ragdoll] lie: the land as drawn here lies %+.1f .. %+.1f cm (mean %+.1f) over what people stand on; a 0.5 m height field of it would lie up to %.1f cm UNDER it and %.1f cm over it between its points",
                                   double(lo * 100.0f), double(hi * 100.0f), double(sum / float(n) * 100.0f), double(over * 100.0f), double(under * 100.0f));
                    }
                }
                // THE DRAWN BODY: its mesh (the level-2 body and head kept on the CPU for the ray tracer, skinned here
                // with the body's last palette) - its lowest vertex against the ground drawn under it, and how far
                // the flesh reaches below the capsules there (the flesh the shapes do not hold up)
                // (a measurement for test runs and VIBE_LOG_LIE only, since 2026-12-06: skinning the whole mesh here and
                //  asking the ground under every vertex was a 22 - 62 ms frame three seconds after every death -
                //  "[hitch] +pose-corpses" in the owner's sessions. 2026-12-09: VIBE_LOG_LIE only - in every test run it was a
                //  560 - 620 ms frame three seconds after a death on a MetaHuman body, 130 000 vertices: a hitch that looked like the game's)
                if (log_lie && !c.av.pose_rows.empty() && !rt_body_kinds().empty() && !rt_body_points().empty()) {
                    const RtBodyKind mesh = contact_mesh(c);
                    float m_gap = 1e9f, m_y = 0.0f, m_g = 0.0f; int n_in = 0, m_bone = -1;
                    std::vector<int> in_by_bone(eng.body_bones_.size(), 0);
                    for (size_t i = mesh.vfirst; i < size_t(mesh.vfirst) + mesh.vcount; ++i) {
                        int db = 0;
                        const glm::vec3 w = skin_point(c, i, &db);
                        const float g = drawn_at(w.x, w.z, eng.sys<CarGroundSys>().people_ground(w.x, w.z)), d = w.y - g;
                        if (d < -0.01f) { ++n_in; ++in_by_bone[size_t(db)]; }
                        if (d < m_gap) { m_gap = d; m_y = w.y; m_g = g; m_bone = db; }
                    }
                    (m_gap < -0.02f ? log::warnf : log::infof)("[ragdoll] its drawn body's lowest point is %.1f cm %s the ground drawn there (%.3f vs %.3f); %d of %zu vertices more than 1 cm into it",
                        double(std::abs(m_gap) * 100.0f), m_gap < 0.0f ? "INTO" : "over", double(m_y), double(m_g), n_in, size_t(mesh.vcount));
                    std::string who;
                    for (int t = 0; t < 4; ++t) {
                        const auto it = std::max_element(in_by_bone.begin(), in_by_bone.end());
                        if (*it <= 0) break;
                        who += (who.empty() ? "" : ", ") + eng.body_bones_[size_t(it - in_by_bone.begin())].name + " " + std::to_string(*it);
                        *it = 0;
                    }
                    log::infof("[ragdoll]   the lowest on %s; the vertices into it by bone: %s", m_bone >= 0 ? eng.body_bones_[size_t(m_bone)].name.c_str() : "-", who.empty() ? "none" : who.c_str());
                }
            }
            // its joints over the fall: a cone's worst (1 = on its anatomical limit), a hinge's flexion range (deg)
            {
                const RagWatch& w = rag_watch_[size_t(&c - eng.corpses_.data())];
                std::string s;
                char buf[96];
                for (int k = 1; k < kCorpseParts; ++k) {
                    const ragdoll::Joint& j = ragdoll::kJoints[k];
                    if (j.hinge) std::snprintf(buf, sizeof(buf), "%s%s %.0f..%.0f", s.empty() ? "" : ", ", j.name, double(w.flex_lo[k] / ragdoll::kDeg), double(w.flex_hi[k] / ragdoll::kDeg));
                    else std::snprintf(buf, sizeof(buf), "%s%s %.2f (start %.2f)", s.empty() ? "" : ", ", j.name, double(w.worst[k]), double(w.start[k]));
                    s += buf;
                }
                log::infof("[ragdoll] joints over the fall: %s", s.c_str());
            }
        }
        });
        // A BODY IN THE WATER (2026-11-29, after the reference game, whose solver's read-back moves what lies in
        // the water): it sank and lay on the bed like on land. Per part, its share under the surface as drawn
        // (water_surface_live; three points along the capsule) lifts it by 1.06 x its weight x that share - a body
        // floats low, most of it under - and the water drags it toward the current (water_flow_at) and damps its
        // bobbing. A fall into the water splashes. Its pelvis's velocity goes to the solver as a body: a wake.
        // VIBE_LOG_CORPSE_WATER=1: share, velocity, every second.
        vibe::fn_part([&] {
        {
            float wet_sum = 0.0f, m_sum = 0.0f;
            glm::vec3 pel(0.0f);
            for (int k = 0; k < kCorpseParts; ++k) {
                glm::vec3 p = c.p0[k]; glm::quat q = c.q0[k];
                if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
                if (k == 0) pel = p;
                m_sum += c.mass[k];
                if (!eng.rt_.water_enabled || !eng.sys<WaterSys>().water_at(p.x, p.z)) continue;
                const float ws = eng.sys<WaterSys>().water_surface_live(p.x, p.z);
                const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
                const float r = std::max(c.rad[k], 0.03f);
                float s = 0.0f;
                for (int j = -1; j <= 1; ++j) s += glm::clamp((ws - (p.y + h.y * float(j) - r)) / (2.0f * r), 0.0f, 1.0f);
                s *= 1.0f / 3.0f;
                if (s <= 0.0f) continue;
                wet_sum += s * c.mass[k];
                const glm::vec2 cur = eng.sys<WaterSys>().water_flow_at(p.x, p.z);
                const glm::vec3 dv(cur.x - c.vel.x, -c.vel.y, cur.y - c.vel.z);
                const float kd = std::min(dt * 1.6f, 0.5f), kv = std::min(dt * 2.6f, 0.6f);
                const glm::vec3 I = glm::vec3(0.0f, c.mass[k] * eng.physics_->gravity() * 1.06f * s * dt, 0.0f)      // (the physics' own fall: 25, not 9.81 - at 9.81 it lay on the bed)
                                  + c.mass[k] * s * glm::vec3(dv.x * kd, dv.y * kv, dv.z * kd);
                eng.physics_->ragdoll_impulse(c.rag, size_t(k), I, p);
            }
            const float wet = m_sum > 0.0f ? wet_sum / m_sum : 0.0f;
            if (dt > 1e-4f && c.age > 0.0f) c.vel = glm::mix(c.vel, (pel - c.pelvis_last) / dt, 0.5f);
            if (c.wet < 0.05f && wet > 0.12f && c.vel.y < -1.5f)
                eng.sys<WaterSys>().spawn_water_splash(glm::vec3(pel.x, eng.sys<WaterSys>().water_surface_live(pel.x, pel.z), pel.z), glm::clamp(-c.vel.y / 4.0f, 0.5f, 1.6f));
            c.wet = wet;
            if (static const bool lw = std::getenv("VIBE_LOG_CORPSE_WATER") != nullptr; lw && wet > 0.0f && eng.frame_number_ % 60 == 0)
                log::infof("[ragdoll] in water %.2f at (%.1f, %.2f, %.1f), velocity (%.2f, %.2f, %.2f)", double(wet), pel.x, pel.y, pel.z, double(c.vel.x), double(c.vel.y), double(c.vel.z));
        }
        });
        // On the land as drawn: how far the drawn body is moved (a body at rest: again only when the eye moved)
        LieState& L = lie_[size_t(&c - eng.corpses_.data())];
        const bool asleep = !eng.physics_->ragdoll_active(c.rag);
        if (!asleep || c.av.settle < 1.f) L.contact = 0.f;
        if (no_lie || c.car_pin || c.wet > 0.05f) L.want = L.contact = 0.f;
        else if (asleep && c.av.settle == 1.f && !c.av.pose_rows.empty()) {
            const float target = L.lift + rest_contact(c);
            L.contact = target - L.want;
            L.want = target;
            L.eye = lie_eye;
        }
        else if (!asleep || glm::distance(L.eye, lie_eye) > 0.5f) {
            float need = 0.0f, gap = 0.0f;
            lie_measure(c, need, gap);
            L.want = npc::lying_lift(need, gap) + L.contact;
            L.eye = lie_eye;
        }
        const float lift_was = L.lift;
        { const float step = npc::kFootSpeed * std::max(dt, 0.0f); L.lift += std::clamp(L.want - L.lift, -step, step); }
        // WHO LIES IN THE AIR IS SAID (2026-12-22): at rest, the lowest part's underside over whatever is under it. Once per rest.
        if (asleep && c.av.settle == 1.f && !c.car_pin && c.wet < 0.05f) {
            float gap = 1e9f; int lk = 0; glm::vec3 lp(0.0f);
            for (int k = 0; k < kCorpseParts; ++k) {
                glm::vec3 p; glm::quat q;
                if (!eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) continue;
                const glm::vec3 h = (q * glm::inverse(c.q0[k])) * c.half0[k];
                const PhysicsWorld::RayHit u = eng.physics_->raycast_static(p, glm::vec3(0.0f, -1.0f, 0.0f), 3.0f);
                const float under = std::max(eng.sys<CarGroundSys>().people_ground(p.x, p.z) < p.y ? eng.sys<CarGroundSys>().people_ground(p.x, p.z) : -1e9f, u.hit ? u.position.y : -1e9f);
                const float g = p.y - std::min(c.rad[k], glm::length(h)) - std::abs(h.y) * 0.5f - under;
                if (g < gap) { gap = g; lk = k; lp = p; }
            }
            if (gap > 0.12f) log::warnf("[ragdoll] AT REST %.0f cm OVER what is under it, lowest part %s at (%.1f, %.2f, %.1f), %zu car(s) near", double(gap * 100.0f), kParts[lk].bone, lp.x, lp.y, lp.z, eng.physics_->corpse_cars_count());
        }
        // Lying still: the final pose is sent again, nothing more to do.
        if (asleep) {
            if (c.av.settle >= 2.0f && !c.av.pose_rows.empty() && L.lift == lift_was) { c.av.palette = eng.sys<BodySys>().body_push_rows(c.av.pose_rows); gore_push_asleep(c); continue; }
            c.av.settle += 1.0f;
        }
        else c.av.settle = 0.0f;
        CPU_SCOPE("ragdoll");
        if (std::getenv("VIBE_RAGDOLL_DEBUG") && (eng.frame_number_ % 20) == 0) {
            glm::vec3 p; glm::quat q; eng.physics_->ragdoll_part(c.rag, 0, p, q);
            const PhysicsWorld::RayHit h = eng.physics_->raycast(c.origin + glm::vec3(0.0f, 3.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 20.0f);
            log::infof("[ragdoll] age %.2f pelvis %.2f %.2f %.2f  origin %.2f %.2f %.2f  physics ground y %.2f (hit %d dyn %d)", c.age, p.x, p.y, p.z, c.origin.x, c.origin.y, c.origin.z, h.position.y, int(h.hit), int(h.dynamic));
        }
        glm::quat dq[kCorpseParts];
        glm::vec3 pp[kCorpseParts];
        for (int k = 0; k < kCorpseParts; ++k) {
            glm::vec3 p = c.p0[k];
            glm::quat q = c.q0[k];
            eng.physics_->ragdoll_part(c.rag, size_t(k), p, q);
            dq[k] = q * glm::inverse(c.q0[k]);
            pp[k] = p;
        }
        {
            RagWatch& w = rag_watch_[size_t(&c - eng.corpses_.data())];
            glm::quat qk[kCorpseParts];
            for (int k = 0; k < kCorpseParts; ++k) qk[k] = dq[k] * c.q0[k];
            for (int k = 1; k < kCorpseParts; ++k) {
                const ragdoll::Joint& j = ragdoll::kJoints[k];
                const glm::quat& qp = qk[kParts[k].parent];
                const glm::vec3 child = qk[k] * glm::vec3(0.0f, 1.0f, 0.0f);
                if (j.hinge) {
                    const float f = ragdoll::flexion(qp * glm::vec3(0.0f, 1.0f, 0.0f), child, qp * w.ax_loc[k]);
                    w.flex_lo[k] = std::min(w.flex_lo[k], f); w.flex_hi[k] = std::max(w.flex_hi[k], f);
                } else {
                    const ragdoll::ConeAxes a{ qp * w.c_loc[k], qp * w.pl_loc[k] };
                    w.worst[k] = std::max(w.worst[k], ragdoll::cone_measure(j, a, child));
                }
            }
        }
        // How far it went and how fast: said once, three seconds on. A body shot dead falls where
        // it stood - a few metres at most; one that flew is a fault to be found (WARN).
        c.went = std::max(c.went, glm::distance(pp[0], c.p0[0]));
        if (dt > 1e-4f) c.fastest = std::max(c.fastest, glm::distance(pp[0], c.pelvis_last) / dt);
        c.pelvis_last = pp[0];
        for (int k = 0; k < kCorpseParts; ++k) pp[k].y += L.lift;          // (drawn on the land as seen: LieState)
        glm::vec3 headCorrection(0.f);
        std::vector<int> part_of(nb, -1);
        for (int k = 0; k < kCorpseParts; ++k) {
            const int b = eng.sys<BodySys>().body_bone(kParts[k].bone);
            if (b >= 0) part_of[size_t(b)] = k;
        }
        // Inherit the rigid part's delta directly. R0 also contains the
        // character's proportions, so its transpose is not its inverse.
        const auto rotation_delta = [&](size_t b) {
            const int part = part_of[b];
            return part >= 0 ? glm::mat3_cast(dq[part]) : glm::mat3(1.f);
        };
        if (nb > 0 && eng.body_bones_[0].parent < 0) part_of[0] = 0;          // the root rides on the pelvis
        for (size_t i = 0; i < nb; ++i) {
            const int k = part_of[i];
            const int par = eng.body_bones_[i].parent;
            if (k >= 0) {
                const glm::mat3 D = glm::mat3_cast(dq[k]);
                eng.body_R_[i] = D * c.R0[i];
                eng.body_P_[i] = (pp[k] - c.origin) + D * (c.P0[i] - (c.p0[k] - c.origin));
                // Remove solver drift without changing the pose's joint angles.
                // Keep the pelvis as the root, including its seat constraint.
                if (k > 0 && par >= 0 && size_t(par) < i && !c.av.loss.cut(k)) {
                    const size_t j = size_t(par);
                    const glm::vec3 at = eng.body_P_[j] + rotation_delta(j) * (c.P0[i] - c.P0[j]);
                    const glm::vec3 drift = eng.body_P_[i] - at;
                    const float gap = glm::length(drift);
                    if (gap > .006f) {
                        const glm::vec3 fix = drift * (.006f/gap - 1.f);
                        eng.body_P_[i] += fix;
                        if (k==2) headCorrection=fix;
                    }
                }
            } else if (par >= 0) {
                // carried by its parent, as it was held at the moment of death
                part_of[i] = part_of[size_t(par)];
                const glm::mat3 rel = rotation_delta(i);
                eng.body_R_[i] = rel * c.R0[i];
                eng.body_P_[i] = eng.body_P_[size_t(par)] + rel * (c.P0[i] - c.P0[size_t(par)]);
            } else {
                eng.body_R_[i] = c.R0[i];
                eng.body_P_[i] = c.P0[i];
            }
        }
        // (SWAY: a fallen body's loose cloth and hair are carried by the body - in the outfit it wears; key 0: not simulated)
        SwayCtx sway_c;
        if (eng.sys<LimbsSys>().sway_ctx(0, c.av.build, c.av.person, c.av.dress, c.av.model, 0.0f, false, sway_c)) eng.sway_pending_ = &sway_c;
        c.av.palette = eng.sys<BodySys>().body_push_pose(&c.av.pose_rows, c.av.build, c.on_build);
        // Keep the solver's joint chain intact. Collapse the head weights
        // in both the cached pose and the GPU copy used by ray tracing.
        if (c.av.head_damage.gone()) {
            // Flatten the existing closed surface into a rough cap. Preserve
            // the neck's width so its seam still meets the collar on every build.
            const int neck=eng.sys<BodySys>().body_bone("Neck"), head=eng.sys<BodySys>().body_bone("Head");
            if (size_t(neck)<nb && size_t(head)<nb) {
                const auto pivot=eng.body_Pb_[size_t(neck)];
                const glm::vec3 up=glm::normalize(eng.body_R_[size_t(head)][1]);
                const glm::vec3 cap=glm::mix(pivot,eng.body_Pb_[size_t(head)],.68f);
                const glm::vec3 centre=eng.body_Pb_[size_t(head)]+up*.07f;
                c.av.neck_at=cap-up*.016f; c.av.neck_up=up;
                for (size_t i=0;i<nb;++i) if (part_of[i]==2) {
                    const bool base=int(i)==neck;
                    auto* rows=&c.av.pose_rows[3*i];
                    const auto origin=base ? pivot : centre;
                    const float radial=base ? 1.f : .53f, axial=base ? .68f : .115f;
                    const glm::vec4 axis=rows[0]*up.x+rows[1]*up.y+rows[2]*up.z;
                    for (int j=0;j<3;++j) {
                        auto& row=rows[j];
                        row=radial*row+(axial-radial)*up[j]*axis;
                        row.w+=(base ? pivot : cap)[j]-radial*origin[j]-(axial-radial)*up[j]*glm::dot(origin,up);
                        if (c.av.palette>=0) eng.body_palette_map_[size_t(c.av.palette)+3*i+j]=row;
                    }
                }
            }
        }
        gore_rows(c, part_of);
        if (c.age <= dt || c.av.palette_prev < 0) {
            c.av.palette_prev = c.av.palette;
            c.av.prev_model = c.av.model;
        }
        eng.sway_pending_ = nullptr;
        // the head (drawn as a part of its own, like the other players')
        const glm::mat3 Dh = glm::mat3_cast(dq[2]);
        glm::mat4 e(Dh * glm::mat3(c.eye0));
        e[3] = glm::vec4(pp[2] + headCorrection + Dh * (glm::vec3(c.eye0[3]) - (c.p0[2] - c.origin)), 1.0f);
        c.av.view_inv = e;
        c.av.eye = glm::vec3(e[3]);
        c.av.mesh_lod = eng.sys<BodySys>().body_mesh_lod(c.av.eye, c.av.mesh_lod);
    }
    });
}

void InjurySys::draw_corpses(VkCommandBuffer cmd, const glm::mat4& vp) {
    const float sv_recoil = eng.recoil_timer_, sv_muzzle = eng.muzzle_flash_timer_;
    const int sv_weapon = eng.weapon_;
    const bool sv_flash = eng.flashlight_on_;
    for (Corpse& c : eng.corpses_) {
        if (!c.rag || !c.av.drawn) continue;
        eng.recoil_timer_ = 0.0f; eng.muzzle_flash_timer_ = 0.0f; eng.weapon_ = 0; eng.flashlight_on_ = false;
        eng.mp_->draw = &c.av;
        eng.sys<PropsSys>().draw_viewmodel(cmd, vp, c.av.view_inv);
        // (each limb that came off: the same body under its own copy of the pose)
        const int body_now = c.av.palette, body_before = c.av.palette_prev;
        for (const auto& p : c.av.pieces) {
            if (p.palette < 0) continue;
            c.av.piece_drawn = p.part; c.av.palette = p.palette; c.av.palette_prev = p.palette_prev;
            eng.recoil_timer_ = 0.0f; eng.muzzle_flash_timer_ = 0.0f; eng.weapon_ = 0; eng.flashlight_on_ = false;
            eng.sys<PropsSys>().draw_viewmodel(cmd, vp, c.av.view_inv);
        }
        c.av.piece_drawn = 0; c.av.palette = body_now; c.av.palette_prev = body_before;
        eng.mp_->draw = nullptr;
    }
    eng.recoil_timer_ = sv_recoil; eng.muzzle_flash_timer_ = sv_muzzle; eng.weapon_ = sv_weapon; eng.flashlight_on_ = sv_flash;
}

void InjurySys::corpses_destroy() {
    for (Corpse& c : eng.corpses_) {
        finish_fall(c);
        if (c.rag && eng.physics_) eng.physics_->remove_ragdoll(c.rag);
        c.rag = 0;
    }
}

}  // namespace vibe
