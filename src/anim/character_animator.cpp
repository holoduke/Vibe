#include "anim/character_animator.h"
#include "anim/hand_wear.h"
#include "anim/live_hands.h"
#include "anim/hand_sense.h"
#include "game/break_action.h"
#include "anim/aim_grid.h"
#include "anim/arm_swivel.h"
#include "anim/pace_sync.h"
#include "anim/pistol_kick.h"
#include "anim/sole_contact.h"
#include "anim/climb_contact.h"
#include "anim/shoulder_girdle.h"
#include "anim/fall_reaction.h"

#include "game/player.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace vibe::anim {

namespace {

// Model space keeps this independent of controller travel and heading.
glm::vec2 ankle_delta(const Rig& rig, std::span<const glm::mat4> model) {
    const auto d=model[rig[Role::RightFoot]][3]-model[rig[Role::LeftFoot]][3];
    return {d.z,d.y};
}

constexpr float kPi = 3.14159265f;
constexpr float kDipHalflife = 0.13f;      // seconds: how quickly the pelvis gives under a landing and comes back (0.10 until the knees took it, 2026-12-01)

float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// (2026-12-13, agent "aimdown"; AnimTuning::aim_line_down) A pitch eased onto a floor: above knee = -down + k as it is, below
// knee - k (1 - e^((p - knee) / k)) - continuous with its slope, never under -down. down < 0: unchanged.
float eased_pitch(float p, float down, float k) {
    if (down < 0.0f) return p;
    k = std::max(k, 1e-3f);
    const float knee = -down + k;
    return p >= knee ? p : knee - k * (1.0f - std::exp((p - knee) / k));
}
// The view frame V (model space) turned about its own right axis so its pitch is eased_pitch's: what the arms work in, so
// nothing they do follows the view further down than the body does.
glm::mat4 eased_view(const glm::mat4& V, float down, float k) {
    const glm::vec3 f = glm::normalize(glm::mat3(V) * glm::vec3(0.0f, 0.0f, -1.0f)), rx = glm::normalize(glm::mat3(V) * glm::vec3(1.0f, 0.0f, 0.0f));
    const float pv = std::asin(std::clamp(f.y, -1.0f, 1.0f)), p = eased_pitch(pv, down, k);
    if (p == pv) return V;
    glm::mat4 Vh = glm::mat4_cast(glm::angleAxis(p - pv, rx)) * V;
    Vh[3] = V[3];
    return Vh;
}
// A part of a long function kept OUT OF LINE (2026-12-13, agent "pistol"): arms() is one function of a thousand lines whose
// lambdas are all inlined (/Ob3); with the holster's and the reload's blocks inlined into it as well the optimiser took 19
// minutes over this file (22 s before). The same cut as engine/fn_part.h (this library includes no engine header).
#if defined(_MSC_VER)
template <class F> __declspec(noinline) void out_of_line(F&& f) { f(); }
#else
template <class F> __attribute__((noinline)) void out_of_line(F&& f) { f(); }
#endif

glm::quat rot_x(float a) { return glm::angleAxis(a, glm::vec3(1.0f, 0.0f, 0.0f)); }

// The kick of a shot: quickly back to the full stroke, then forward again.
float recoil_curve(float t_remaining, float duration) {
    if (t_remaining <= 0.0f || duration <= 0.0f) return 0.0f;
    const float t = 1.0f - t_remaining / duration;
    if (t < 0.30f) return smooth01(t / 0.30f);
    return std::cos((t - 0.30f) / 0.70f * 1.57079632f);
}

glm::vec3 model_to_world_vec(glm::vec3 m, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return glm::vec3(c * m.x - s * m.z, m.y, s * m.x + c * m.z);        // right * x + up * y - forward * z
}
glm::vec3 world_to_model_vec(glm::vec3 w, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return glm::vec3(c * w.x + s * w.z, w.y, -s * w.x + c * w.z);
}

double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

const WeaponDef& default_rifle() {
    static const WeaponDef w{};
    return w;
}

bool AnimationSet::load(const char* path, std::string* why, const char* motion_pack) {
    AnimAsset asset;
    if (!asset.load(path, why)) return false;
    // Append only, preserving every motion database index. A missing, stale
    // or incompatible player pack must never prevent the base rig loading.
    const size_t base = asset.clips.size();
    auto append_pack = [&](const char* file, const char* first, const char* second, bool player_pack, bool clips_only = false) {
        AnimAsset pack;
        if (pack.load(file) && pack.skeleton.rig_id() == asset.skeleton.rig_id() &&
            pack.runtime_format == asset.runtime_format && (clips_only || pack.motion_blob.empty())) {
            for (size_t i = 0; i < pack.clips.size(); ++i) {
                const auto& c = pack.clips[i];
                bool allowed = c.name == first || c.name == second;
                if (player_pack)
                    for (const char* name : traversal_names) if (*name && c.name == name) allowed = true;
                if (!*first && c.name.starts_with(second)) allowed = true;      // (no first name: every clip whose name begins with the second)
                if (!allowed ||
                    !(c.duration > .5f && c.duration < 12.5f) || asset.find_clip(c.name) >= 0) continue;
                asset.clips.push_back(c);
                asset.clip_blobs.push_back(std::move(pack.clip_blobs[i]));
            }
        }
    };
    std::string shared_fingers;
    if (motion_pack) {
        append_pack(motion_pack, "kimodo_aim_walk", "kimodo_aim_run", true);
        std::string folder(motion_pack);
        folder.resize(folder.find_last_of("/\\") + 1);
        shared_fingers = folder + "soldier.qanim.hands";
        append_pack((folder + "escort.qanim").c_str(), "kimodo_guard_left", "kimodo_guard_right", false);
        append_pack((folder + "hit_motion.qanim").c_str(), "", "kimodo_die_", false);      // (being shot: anim/hit_takes.h)
        append_pack((folder + "hit_motion.qanim").c_str(), "", "kimodo_hit_", false);
        append_pack((folder + "beach_motion.qanim").c_str(), "", "kimodo_beach_", false);      // (the beach: npc/beach_life.h)
        append_pack((folder + "tennis_motion.qanim").c_str(), "", "kimodo_tennis_", false);    // (the courts' six players: people/tennis_pose.h)
        append_pack((folder + "party_motion.qanim").c_str(), "", "kimodo_party_", false);      // (the party centre: people/party_play.h)
        append_pack((folder + "bowl_motion.qanim").c_str(), "", "kimodo_bowl_", false);         // (the bowler's delivery and the ball off the return: tools/anim/acts_bowling.py)
        append_pack((folder + "club_motion.qanim").c_str(), "", "kimodo_party_tech_", false);  // (techno, on the beat: engine/party_floor.h)
        append_pack((folder + "dance_motion.qanim").c_str(), "", "dancer_", false);           // (real dancers on the beach bar's floor: engine/bar_crowd.h, tools/anim/dance_takes.py)
        append_pack((folder + "live_motion.qanim").c_str(), "", "kimodo_live_", false);       // (waiting, talking and listening on one's feet: npc/stand_life.h)
        append_pack((folder + "seat_motion.qanim").c_str(), "", "kimodo_seat_", false);       // (sitting, talking and listening on a chair: npc/seat_life.h)
        append_pack((folder + "bag_motion.qanim").c_str(), "", "kimodo_bag_", false);         // (the intro: off the bus with a heavy bag, walking with it: tools/anim/kimodo_bag.py)
        append_pack((folder + "car_motion.qanim").c_str(), "", "kimodo_car_", false);         // (into and out of a car: car_entry.cpp)
        append_pack((folder + "work_motion.qanim").c_str(), "", "kimodo_work_", false);       // (at work, at exercise, round somebody hurt: npc/work_life.h)
        append_pack((folder + "walk_motion.qanim").c_str(), "", "kimodo_walk_", false);       // (ways of walking: npc/walk_ways.h)
        append_pack((folder + "life_motion.qanim").c_str(), "", "kimodo_life_", false);       // (what people do while they stand about: npc/pastime.h)
        append_pack((folder + "mbricks_targets.qanim").c_str(), "vault", "vault", false, true);     // (its own small motion database is left out; over a wall, a hand on its top: game/vault.h)
        append_pack((folder + "over_motion.qanim").c_str(), "", "hop_", false, true);            // (over a rail or a fence without a run-up: game/vault.h ClimbTake, tools/anim/acts_over.py)
    }
    if (asset.clips.size() == base || !init(asset, nullptr)) {
        asset.clips.resize(base);
        asset.clip_blobs.resize(base);
        if (!init(asset, why)) return false;
    }
    asset_bytes = asset.skeleton_blob.size() + asset.motion_blob.size();
    for (const auto& b : asset.clip_blobs) asset_bytes += b.size();
    // Load only after all packs have their final indices. No sidecar is a normal install.
    if (!std::getenv("VIBE_NO_FINGER_TRACKS")) {
        const auto local = std::string(path) + ".hands";
        // A LaFAN cook lives in the cache. It retains the shipped takes and shares their
        // fingers with the motion packs. Both rig and individual take IDs must still match.
        if (!fingers.load(local.c_str(), asset) && !shared_fingers.empty() && local != shared_fingers)
            fingers.load(shared_fingers.c_str(), asset);
        asset_bytes += fingers.bytes();
    }
    return true;
}

bool AnimationSet::init(const AnimAsset& asset, std::string* why) {
    runtime.reset();
    fingers = {};
    distant=std::make_unique<DistantPoseCache>();
    db = MotionDatabase{};
    std::unique_ptr<IAnimationRuntime> rt = create_runtime(asset, why);
    if (!rt) return false;
    if (!db.load(asset.motion_blob.data(), asset.motion_blob.size(), asset.skeleton.rig_id(), why)) return false;
    for (const MotionRange& r : db.ranges())
        if (r.clip < 0 || r.clip >= rt->num_clips()) { if (why) *why = "motion database names a clip the asset does not have"; db = MotionDatabase{}; return false; }
    db.classify_sprints(asset.clips);
    for (size_t i = 1; i < std::size(traversal_names); ++i) traversal[i] = rt->find_clip(traversal_names[i]);
    moving_aim[0] = rt->find_clip("kimodo_aim_walk");
    moving_aim[1] = rt->find_clip("kimodo_aim_run");
    if (!rt->rig().complete()) { if (why) *why = "the skeleton lacks a joint the animation needs"; db = MotionDatabase{}; return false; }
    const SkeletonDef& s = rt->skeleton();
    face = Face{};
    face.jaw = s.find("Jaw");
    for (int side = 0; side < 2; ++side) {
        const std::string S = side == 0 ? "Left" : "Right";
        face.eye[side] = s.find(S + "Eye");
        face.lid_up[side] = s.find(S + "UpperLid");
        face.lid_lo[side] = s.find(S + "LowerLid");
        face.brow[side] = s.find(S + "Brow");
    }
    face.ok = face.eye[0] >= 0 && face.eye[1] >= 0 && face.lid_up[0] >= 0 && face.lid_up[1] >= 0;
    static const char* const kFingers[4] = { "Index", "Middle", "Ring", "Pinky" };
    for (int side = 0; side < 2; ++side) {
        const std::string S = side == 0 ? "LeftHand" : "RightHand";
        Hand& h = hand[side];
        for (int f = 0; f < 4; ++f)
            for (int j = 0; j < 3; ++j) h.finger[f][j] = s.find(S + kFingers[f] + char('1' + j));
        for (int j = 0; j < 3; ++j) h.thumb[j] = s.find(S + "Thumb" + char('1' + j));
        const int hd = s.find(S), i1 = h.finger[0][0], m1 = h.finger[1][0], p1 = h.finger[3][0];
        h.ok = hd >= 0 && i1 >= 0 && m1 >= 0 && p1 >= 0;
        if (h.ok) {
            h.a0 = glm::normalize(s.rest_pos[size_t(m1)] - s.rest_pos[size_t(hd)]);
            h.n0 = glm::normalize(glm::cross(h.a0, s.rest_pos[size_t(i1)] - s.rest_pos[size_t(p1)]));
            if (h.n0.y > 0.0f) h.n0 = -h.n0;                       // palms face down in the rest pose
            h.b0 = glm::cross(h.a0, h.n0);
            h.palm = glm::length(s.rest_pos[size_t(m1)] - s.rest_pos[size_t(hd)]);
            h.index_side = glm::dot(h.b0, s.rest_pos[size_t(i1)] - s.rest_pos[size_t(p1)]) < 0.0f ? 1.0f : -1.0f;
            for (int f = 0; f < 4; ++f) {           // (the last bone's length: its tail, else as long as the bone before it)
                const int l = h.finger[f][2], m = h.finger[f][1];
                if (l < 0) continue;
                glm::vec3 t = size_t(l) < s.rest_tail.size() ? s.rest_tail[size_t(l)] - s.rest_pos[size_t(l)] : glm::vec3(0.0f);
                const glm::vec3 prev = m >= 0 ? s.rest_pos[size_t(l)] - s.rest_pos[size_t(m)] : h.a0 * 0.02f;
                if (glm::length(t) < 1e-4f || glm::length(t) > 2.0f * glm::length(prev)) t = prev * 0.85f;
                h.tip[f] = t;
                // (its way at rest, knuckle to tip, in the palm's plane: the bend axis square to it, and the turn that takes its splay out)
                const glm::vec3 way = s.rest_pos[size_t(l)] + t - s.rest_pos[size_t(h.finger[f][0] >= 0 ? h.finger[f][0] : l)];
                const float along = glm::dot(way, h.a0), aside = glm::dot(way, h.b0);
                h.splay[f] = along > 1e-4f ? std::atan2(aside, along) : 0.0f;      // (about n0, a0 x n0 = b0: a turn by +x takes b0 toward a0)
                h.bf[f] = glm::angleAxis(-h.splay[f], h.n0) * h.b0;
            }
        }
    }
    // Standing height of the hips: the median over the idle captures.
    std::vector<float> ys;
    for (const MotionRange& r : db.ranges())
        if ((r.tags & kTagIdle) && (r.tags & kTagLocomotion))
            for (uint32_t f = r.first; f < r.first + r.count; f += 4) ys.push_back(db.info(f).hips_y);
    stand_hips = s.rest_pos[size_t(rt->rig()[Role::Hips])].y;
    if (!ys.empty()) { std::nth_element(ys.begin(), ys.begin() + ptrdiff_t(ys.size() / 2), ys.end()); stand_hips = ys[ys.size() / 2]; }
    // Cache one small phase lookup per walk, once per animation set.
    // Mirrored loops use the opposite signed separation.
    auto context=rt->create_context(1);
    std::vector<Transform> local(s.size());
    std::vector<glm::mat4> model(s.size());
    walks.clear();
    for (int c=0;c<rt->num_clips();++c) {
        const std::string& name=rt->clip(c).name;
        if (!name.starts_with("kimodo_walk_") && name!="walk_brisk" && name!="walk_relaxed" && name!="walk_pockets" && name!="walk_phone") continue;
        WalkCycle cycle;
        cycle.clip=c;
        cycle.duration=rt->clip(c).duration;
        if (!(cycle.duration>.05f)) continue;
        std::vector<double> px(WalkCycle::count), pz(px), turn(px);
        int apart=0;
        for (int j=0;j<WalkCycle::count;++j) {
            rt->sample(*context,0,cycle.clip,cycle.duration*j/WalkCycle::count,local);
            const glm::vec3 ahead=local[0].r*glm::vec3(0,0,-1);
            px[j]=local[0].t.x; pz[j]=local[0].t.z;
            turn[j]=std::atan2(ahead.x,-ahead.z);
            if (j>0) turn[j]=turn[j-1]+wrap_angle(float(turn[j]-turn[j-1]));
            local[0]=Transform{};
            rt->local_to_model(*context,local,model);
            cycle.feet[j]=ankle_delta(rt->rig(),model);
            const glm::vec3 l(model[rt->rig()[Role::LeftFoot]][3]), r(model[rt->rig()[Role::RightFoot]][3]);
            if (std::abs(cycle.feet[j].x)>.25f) { cycle.wide+=r.x-l.x; ++apart; }
        }
        cycle.wide/=float(std::max(apart,1));
        StepSway swing[WalkCycle::count];
        step_sway(px,pz,turn,WalkCycle::count/cycle.duration,true,swing);
        for (int j=0;j<WalkCycle::count;++j) cycle.sway[j]=glm::vec2(swing[j].x,swing[j].yaw);
        walks.push_back(cycle);
    }
    runtime = std::move(rt);
    build_masks();
    return true;
}

CharacterAnimator::CharacterAnimator(const AnimationSet& set) : set_(set) {
    tuning.move = game::kPlayerMove;
    const size_t n = size_t(set_.runtime->skeleton().size());
    ctx_ = set_.runtime->create_context(3);       // (0: what plays, 1: where it goes next, 2: the clip layer)
    {   // (the root's children carry a jump of the root in their blends: Inertializer::set_fold)
        const SkeletonDef& sk = set_.runtime->skeleton();
        for (int j = 1; j < sk.size(); ++j) if (sk.parents[size_t(j)] == 0) root_children_.push_back(j);
        // (a change of motion goes through the body from the hips out: inertializer.h set_lag)
        std::vector<float> lag(n, 1.0f);
        const Rig& rig = set_.runtime->rig();
        const std::pair<Role, float> late[] = {
            { Role::Spine, 1.05f }, { Role::Spine1, 1.10f }, { Role::Spine2, 1.15f }, { Role::Neck, 1.20f }, { Role::Head, 1.30f },
            { Role::LeftShoulder, 1.15f }, { Role::RightShoulder, 1.15f }, { Role::LeftArm, 1.25f }, { Role::RightArm, 1.25f },
            { Role::LeftForeArm, 1.40f }, { Role::RightForeArm, 1.40f }, { Role::LeftHand, 1.55f }, { Role::RightHand, 1.55f } };
        for (const auto& [role, k] : late) if (const int j = rig[role]; j > 0) lag[size_t(j)] = k;
        inert_.set_lag(std::move(lag));
    }
    pose_.resize(n); src_.resize(n); next_.resize(n); scratch_.resize(n); good_.resize(n);
    model_.resize(n); good_model_.resize(n);
    reset();
}

void CharacterAnimator::reset_view_motion() {
    fp_sway_ = fp_sway_v_ = glm::vec2(0.f);
    fp_lag_ = fp_lag_v_ = fp_hips_mean_ = glm::vec3(0.f);
    fp_air_ = fp_air_v_ = fp_land_ = fp_land_v_ = 0.f;
    fp_init_ = false;
    cam_bob_ = cam_bob_v_ = glm::vec4(0.f);
    cam_contact_[0] = cam_contact_[1] = false;
}

void CharacterAnimator::reset() {
    const IAnimationRuntime& rt = *set_.runtime;
    rt.rest_pose(pose_);
    rt.local_to_model(*ctx_, pose_, model_);
    inert_.reset(rt.skeleton().size());
    post_.reset(rt.skeleton().size()); post_lod_ = -1; warp_had_ = false; warp_carry_ = glm::vec3(0.0f);
    inert_.set_fold(root_children_); post_.set_fold(root_children_);
    match_ = MatcherState{};
    crouch_capture_ = crouch_capture_v_ = 0.f;
    last_mode_ = 0;
    action_clip_ = kNoClip;
    calm_blend_ = 0.f; fade_left_ = 0.f; dances_ = false;
    air_ = AirborneState{};
    jump_ = jump::State{};
    cur_ = MatcherOutput{};
    started_ = have_good_ = false;
    gun_init_ = l_roll_init_ = false; pole_prev_ok_[0] = pole_prev_ok_[1] = false; stow_w_ = stow_v_ = 0.0f;      // (the weapon holds' eased choices: arms())
    gun_mov_s_ = gun_mov_v_ = gun_rot_s_ = gun_rot_v_ = glm::vec3(0.0f); l_roll_s_ = l_roll_v_ = 0.0f;
    responses_.clear();
    reaction_ = {};
    yaw_rate_ = prev_yaw_ = time_ = reload_u_ = 0.0f;
    prev_vel_ = glm::vec3(0.0f);
    shot_seq_ = reload_seq_ = 0;
    held_ = HeldItem::Rifle;
    muzzle_pos_ = glm::vec3(0.0f);
    muzzle_dir_ = glm::vec3(0.0f, 0.0f, -1.0f);
    accel_ = accel_now_ = glm::vec3(0.0f);
    rate_ = stride_ = 1.0f;
    motion_ = {};
    balance_ = {};
    terrain_ = {};
    warp_ = hips_warp_ = foot_warp_ = bank_ = bank_v_ = lean_roll_ = lean_roll_v_ = lean_pitch_ = lean_pitch_v_ = 0.0f;
    snap_axis_ = 0.0f;
    snap_on_ = strafe_run_ = false;
    flinch_pitch_ = flinch_pitch_v_ = flinch_roll_ = flinch_roll_v_ = 0.0f;
    mag_visible_ = false;
    dip_ = dip_v_ = pelvis_ik_ = pelvis_ik_v_ = pelvis_ik_target_ = 0.0f;
    for (Lock& l : lock_) l = Lock{};
    pivot_lag_v_ = glm::vec2(0.0f); pivot_cool_ = pivot_turn_ = warp_rate_ = warp_v_ = pelvis_drop_ = recovery_time_ = 0.0f; lost_support_ = false; level_ = true;
    for (int s = 0; s < 2; ++s) { fold_[s][0] = fold_[s][1] = 0.0f; wide_off_[s] = stance_[s] = glm::vec2(0.0f); hold_again_[s] = 1.0f; hold_had_[s] = false; hold_tuck_[s] = 0.0f; }
    legs_yaw_ = dyaw_ = still_t_ = 0.0f; legs_turning_ = false;
    posture_init_ = false; chest_swing_ = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    prev_pitch_ = pitch_rate_ = 0.0f;
    player_ = {};
    reset_view_motion();
    recoil_t_ = 0.0f; reload_t_ = -1.0f; reload_w_ = 0.0f; equip_t_ = 1.0f;
    palm_reach_[0] = palm_reach_[1] = 0.f;
    finger_weight_[0] = finger_weight_[1] = 0.f;
    travel_ = {}; travel_blend_ = 0.f; planted_[0] = planted_[1] = false;
    sole_planted_[0] = sole_planted_[1] = false;
    aim_clip_t_ = 0.f;
    for (int i=0; i<2; ++i) motion_time_[i] = motion_weight_[i] = 0.f;
    aim_velocity_ = 0.f; aim_w_ = 1.0f; since_shot_ = 1e9f; carry_w_ = 0.0f;
    rng_ = 0x9E3779B9u; rng_seeded_ = false;
    gaze_mode_ = 0; gaze_left_ = 0.0f; gaze_yaw_t_ = gaze_pitch_t_ = 0.0f;
    gaze_half_ = 0.45f; gaze_sweep_ = gaze_sweep_to_ = 0.0f;
    gaze_yaw_ = gaze_yaw_v_ = gaze_pitch_ = gaze_pitch_v_ = gaze_w_ = 0.0f;
    nod_=nod_v_=tuck_=tuck_v_=0;
    shift_left_ = 3.0f; shift_t_ = shift_ = shift_v_ = 0.0f;
    blink_left_ = 2.0f; blink_t_ = -1.0f; lid_ = 0.0f; blinks_ = 0;
    eye_yaw_ = eye_pitch_ = dart_yaw_ = dart_pitch_ = 0.0f; dart_left_ = 1.0f;
    jaw_ = jaw_v_ = brow_ = brow_v_ = 0.0f; gaze_want_yaw_ = gaze_want_pitch_ = 0.0f;
    style_ = PersonStyle{}; style_of_ = 0; action_mirror_ = false;
    layer_clip_ = kNoClip; layer_mask_ = LayerMask::UpperBody; layer_t_ = layer_w_ = layer_wv_ = layer_eff_ = 0.0f;
    gest_ = Gesture::None; gest_side_ = 1; gest_t_ = gest_dur_ = gest_w_ = 0.0f; fidget_left_ = 6.0f;
    gesture_seq_ = look_id_ = 0; gest_look_yaw_ = gest_look_pitch_ = hips_shift_ = 0.0f; sit_w_ = -1.0f;
    hlook_w_ = hlook_wv_ = hlook_yaw_ = hlook_yaw_v_ = hlook_pitch_ = hlook_pitch_v_ = hlook_eye_yaw_ = hlook_eye_pitch_ = 0.0f; hlook_set_ = false;
    layer_prev_eff_ = gest_prev_w_ = 0.0f; seat_rest_w_ = -1.0f;
    layer_pa_.assign(pose_.size(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); layer_pb_ = layer_pa_;
    weapon_fire_offset_ = glm::mat4(1.0f);
    stand_hips_ = set_.stand_hips;
    weapon_offset_ = glm::mat4(1.0f);
    dbg_ = AnimDebug{};
}

glm::quat CharacterAnimator::model_rotation(int joint) const {
    const std::vector<int>& par = set_.runtime->skeleton().parents;
    glm::quat q = pose_[size_t(joint)].r;
    for (int p = par[size_t(joint)]; p >= 0; p = par[size_t(p)]) q = pose_[size_t(p)].r * q;
    return q;
}

float CharacterAnimator::head_pitch_on_chest() const {
    const Rig& rig = set_.runtime->rig();
    if (rig[Role::Spine2] < 0 || rig[Role::Head] < 0) return 0.0f;
    const glm::vec3 f = glm::inverse(model_rotation(rig[Role::Spine2])) * model_rotation(rig[Role::Head]) * glm::vec3(0.0f, 0.0f, -1.0f);
    return glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f)));
}

void CharacterAnimator::rotate_in_model(int joint, const glm::quat& q) {
    const int p = set_.runtime->skeleton().parents[size_t(joint)];
    const glm::quat P = p >= 0 ? model_rotation(p) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    pose_[size_t(joint)].r = glm::normalize(glm::inverse(P) * q * P * pose_[size_t(joint)].r);
}

float CharacterAnimator::ground_at(const CharacterAnimationInput& in, glm::vec3 m) const {
    if (!in.ground_height) return 0.0f;
    const glm::vec3 w = in.position + model_to_world_vec(m, in.facing_yaw);
    const float g = in.ground_height(in.ground_user, w.x, w.z) - in.position.y;
    return std::isfinite(g) ? g : 0.0f;
}

// Joints a -> b -> c: c goes to `target` as far as the limb reaches. Each bone is turned the
// shortest way from where it pointed to where the solution puts it, so the twist the pose had
// along the bones is kept (no rolled thighs or forearms); c keeps its orientation. The middle
// joint bends toward `pole` (model space), or the way it already bends if none is given.
void CharacterAnimator::fit_limb(int a, int b, int c, glm::vec3 target, const glm::vec3* pole, bool from_rest, float soft) {
    const glm::vec3 pa(model_[size_t(a)][3]), pb0(model_[size_t(b)][3]), pc0(model_[size_t(c)][3]);
    const float l1 = glm::length(pb0 - pa), l2 = glm::length(pc0 - pb0);
    if (l1 < 1e-5f || l2 < 1e-5f) return;
    glm::vec3 d = target - pa;
    float dist = glm::length(d);
    if (dist < 1e-4f) return;
    const glm::vec3 dir = d / dist;
    if (soft > 0.0f) {      // (soft IK: within `soft` of full length the reach eases off - no dead stop, no snap out of it)
        const float L = l1 + l2, s = soft * L, ds = L - s;
        if (dist > ds) dist = ds + s * (1.0f - std::exp(-(dist - ds) / s));
    }
    dist = std::clamp(dist, std::abs(l1 - l2) + 0.01f, (l1 + l2) * 0.998f);
    const float ca = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    glm::vec3 pp = pole ? *pole : (pb0 - pa);
    pp -= dir * glm::dot(pp, dir);
    if (glm::dot(pp, pp) < 1e-8f) {
        pp = glm::vec3(0.0f, 0.0f, -1.0f) - dir * glm::dot(glm::vec3(0.0f, 0.0f, -1.0f), dir);
        if (glm::dot(pp, pp) < 1e-8f) pp = glm::vec3(1.0f, 0.0f, 0.0f) - dir * dir.x;
    }
    pp = glm::normalize(pp);
    const glm::vec3 pb = pa + dir * (l1 * ca) + pp * (l1 * std::sqrt(std::max(0.0f, 1.0f - ca * ca)));
    const glm::vec3 pc = pa + dir * dist;
    const glm::quat Ra = glm::quat_cast(glm::mat3(model_[size_t(a)])), Rb = glm::quat_cast(glm::mat3(model_[size_t(b)])),
                    Rc = glm::quat_cast(glm::mat3(model_[size_t(c)]));
    const SkeletonDef& sk = set_.runtime->skeleton();
    const int par = sk.parents[size_t(a)];
    const glm::quat P = par >= 0 ? glm::quat_cast(glm::mat3(model_[size_t(par)])) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::quat Ra2, Rb2;
    if (from_rest) {
        // A limb placed from scratch (an arm on a weapon): turned from its rest pose on the body,
        // not from where the capture has it. A running arm swings far behind the body, and the
        // shortest turn from there to the weapon goes over the top one frame and under the next.
        Ra2 = quat_from_to(P * glm::normalize(sk.rest_local(b)), glm::normalize(pb - pa)) * P;
        Rb2 = quat_from_to(Ra2 * glm::normalize(sk.rest_local(c)), glm::normalize(pc - pb)) * Ra2;
    } else {
        // A limb adjusted (a foot moved a little): the capture's own pose, turned the least.
        Ra2 = quat_from_to(glm::normalize(pb0 - pa), glm::normalize(pb - pa)) * Ra;
        Rb2 = quat_from_to(glm::normalize(pc0 - pb0), glm::normalize(pc - pb)) * Rb;
    }
    pose_[size_t(a)].r = glm::normalize(glm::inverse(P) * Ra2);
    pose_[size_t(b)].r = glm::normalize(glm::inverse(Ra2) * Rb2);
    pose_[size_t(c)].r = glm::normalize(glm::inverse(Rb2) * Rc);
    set_.runtime->local_to_model(*ctx_, pose_, model_, a);
}

// Keep the locomotion solver running underneath the short traversal clips.
// Only rotations and vertical hip displacement are authored. The controller
// owns travel, and the feet keep their ground fit on slopes.
void CharacterAnimator::traversal_layer(const CharacterAnimationInput& in, float dt) {
    using game::Traverse;
    const auto request = in.traversal;
    const auto& rt = *set_.runtime;
    const auto& rig = rt.rig();
    const bool active = request.move != Traverse::None && set_.traversal[int(request.move)] >= 0;
    if (request.move != Traverse::Climb || in.teleported || in.lod != 0 || !in.ground_height) {
        planted_[0] = planted_[1] = false;
        sole_planted_[0] = sole_planted_[1] = false;
    }
    if (active) {
        // One clip laid over the body gives way to another: what was shown is carried into the new one (post_, below). Until 2026-12-25 the
        // weight went to nothing in one frame - the body stood in its walk for that frame - and came up again over the next eight.
        if (travel_.move != request.move && travel_blend_ > .05f) travel_cut_ = true;
        travel_ = request;
    }
    travel_blend_ = std::clamp(travel_blend_ + (active ? 9.f : -8.f)*dt, 0.f, 1.f);
    if (travel_blend_ <= 0.f || travel_.move == Traverse::None) { if (travel_blend_ <= 0.f) travel_.move = Traverse::None; return; }
    const bool climb = travel_.move == Traverse::Climb;
    const bool step = travel_.move == Traverse::Step;
    const bool brace = travel_.move == Traverse::Recover;
    const int clip = set_.traversal[int(travel_.move)];
    const float phase = std::clamp(travel_.phase, 0.f, 1.f);
    aim_src_.resize(pose_.size());
    rt.sample(*ctx_, 2, clip, phase * rt.clip(clip).duration, aim_src_);
    if (travel_.mirror) mirror_pose(rig, aim_src_, scratch_);
    // Bring the legs under the body in the last quarter second, using
    // the same braced pose the recovery clip starts on.
    if (travel_.move == Traverse::Fall && set_.traversal[int(Traverse::Recover)] >= 0) {
        const float reach = smooth01(1.f - air_.time_to_contact/.26f);
        if (reach > 0) {
            rt.sample(*ctx_, 2, set_.traversal[int(Traverse::Recover)], 0.f, scratch_);
            for (size_t j=1; j<pose_.size(); ++j) {
                aim_src_[j].r = glm::slerp(aim_src_[j].r, scratch_[j].r, reach);
                aim_src_[j].t = glm::mix(aim_src_[j].t, scratch_[j].t, reach);
            }
        }
    }
    const float w = smooth01(travel_blend_) * smooth01(travel_.weight);
    const int hips = rig[Role::Hips];
    for (int i = int(Role::Hips); i < int(Role::Count); ++i) {
        const int j = rig[Role(i)];
        if (j < 0) continue;
        const bool leg = i >= int(Role::LeftUpLeg);
        if (step && !leg && in.held != HeldItem::None) continue;
        const float k = w * (step ? (leg ? .48f : .32f) : 1.f);
        pose_[j].r = glm::normalize(glm::slerp(pose_[j].r, aim_src_[j].r, k));
    }
    if (!step && !climb) pose_[hips].t.y = glm::mix(pose_[hips].t.y, aim_src_[hips].t.y, w);
    if (climb) pose_[hips].t.y -= .09f*w;
    if ((!climb && !brace) || !in.ground_height || in.lod != 0) return;
    rt.local_to_model(*ctx_, pose_, model_);
    const float brace_load = smooth01(phase/.14f) * (1.f-smooth01((phase-.26f)/.22f));
    if (brace) {
        // Fold through the waist so the palms reach without stretching the arms.
        const int spine = rig[Role::Spine];
        rotate_in_model(spine, rot_x(-.43f*w*brace_load));
        rt.local_to_model(*ctx_, pose_, model_, spine);
    }
    for (int side = 0; side < 2; ++side) {
        if (climb) {
            // Advance each ankle by the distance travelled during stance.
            // Swing it back up the slope with clearance for the toe.
            const float stride = std::fmod(phase + .5f*side, 1.f);
            const float swing = std::max(0.f, (stride-.4f)/.6f);
            const int thigh = rig[side ? Role::RightUpLeg : Role::LeftUpLeg];
            const int knee = rig[side ? Role::RightLeg : Role::LeftLeg];
            const int foot = rig[side ? Role::RightFoot : Role::LeftFoot];
            const float lateral = side ? 1.f : -1.f;
            const glm::vec3 pole(.15f*lateral,0,-1);
            glm::vec3 ankle(.14f*lateral,0,-.29f + game::Traversal::stride_length*(stride-smooth01(swing)));
            // The cycle is rate limited. Hold a stance foot at touchdown even if
            // the body accelerates or turns, then release into the swing.
            const float floor = ground_at(in,ankle);
            ankle.y = std::clamp(floor,-.35f,.48f) + .13f + .09f*std::sin(kPi*swing);
            if (stride < .4f && !sole_planted_[side] && floor>=-.35f && floor<=.48f) {
                climb_sole_[side] = in.position + model_to_world_vec(ankle,in.facing_yaw);
                sole_planted_[side] = true;
            }
            if (sole_planted_[side]) {
                const auto held = world_to_model_vec(climb_sole_[side]-in.position,in.facing_yaw);
                const float drift = glm::length(held-ankle);
                const float hold = (1.f-smooth01(swing/.22f))*(1.f-smooth01((drift-.10f)/.16f));
                if (hold<=0.f) sole_planted_[side]=false;
                else ankle=glm::mix(ankle,held,hold);
            }
            const auto up = pose_[thigh].r, lo = pose_[knee].r, ft = pose_[foot].r;
            fit_limb(thigh,knee,foot,ankle,&pole,false,.08f);
            pose_[thigh].r = glm::slerp(up,pose_[thigh].r,w);
            pose_[knee].r = glm::slerp(lo,pose_[knee].r,w);
            pose_[foot].r = glm::slerp(ft,pose_[foot].r,w);
            if (w > .5f) {
                dbg_.contact[side] = stride < .4f;
                dbg_.locked[side] = sole_planted_[side] && stride < .4f;
                dbg_.foot_target[side] = ankle;
            }
        }
        // Alternate support during the climb. On impact both palms brace.
        float load = climb ? smooth01(.45f + .8f*std::cos(phase*2.f*kPi + side*kPi))
                                 : brace_load;
        // Keep the last reachable palm until the next contact takes load.
        if (climb && planted_[side] && !sole_planted_[0] && !sole_planted_[1] &&
            (!planted_[1-side] || palm_reach_[1-side]<.65f)) {
            const auto offset=world_to_model_vec(hand_plant_[side]-in.position,in.facing_yaw);
            if (-offset.z>.38f && std::abs(offset.x)<.55f) load=std::max(load,.42f);
        }
        if (load*w < .001f) { planted_[side] = false; continue; }
        const int arm = rig[side ? Role::RightArm : Role::LeftArm];
        const int elbow = rig[side ? Role::RightForeArm : Role::LeftForeArm];
        const int hand = rig[side ? Role::RightHand : Role::LeftHand];
        const float sign = side ? 1.f : -1.f;
        glm::vec3 target(sign*.26f, 0, climb ? -.94f : -.44f);
        if (!climb || !planted_[side]) {
            if (!climb) {
                target.y = ground_at(in,target)+.065f;
                if (target.y<-.15f || target.y>1.55f) continue;
            } else {
                const glm::vec3 shoulder(model_[arm][3]), joint(model_[elbow][3]), palm(model_[hand][3]);
                const float reach=glm::length(joint-shoulder)+glm::length(palm-joint);
                if (!climb_grip(target,shoulder,reach,[&](glm::vec3 p){ return ground_at(in,p); })) continue;
                hand_plant_[side] = in.position + model_to_world_vec(target, in.facing_yaw);
                // On uneven ground the first usable hold may arrive halfway
                // through the load phase. Ease into it from the sampled pose.
                palm_reach_[side] = 0.f;
                planted_[side] = true;
            }
        } else {
            target = world_to_model_vec(hand_plant_[side] - in.position, in.facing_yaw);
        }
        // Release as the shoulder passes the planted palm.
        const float contact = climb ? smooth01((-target.z-.24f)/.28f) : 1.f;
        if (climb) {
            // Use an outward pole through the whole plant. The animated
            // elbow crosses the shoulder-to-palm line on steep grades.
            const glm::vec3 pole(sign, -.45f, .45f);
            const auto upper = pose_[arm].r, lower = pose_[elbow].r, wrist = pose_[hand].r;
            fit_limb(arm, elbow, hand, target, &pole, false, .09f);
            palm_reach_[side] = std::min(1.f,palm_reach_[side] + dt/.105f);
            const float blend = w*load*contact*smooth01(palm_reach_[side]);
            pose_[arm].r = glm::slerp(upper, pose_[arm].r, blend);
            pose_[elbow].r = glm::slerp(lower, pose_[elbow].r, blend);
            pose_[hand].r = glm::slerp(wrist, pose_[hand].r, blend);
        } else {
            fit_limb(arm, elbow, hand, glm::mix(glm::vec3(model_[hand][3]), target, w*load), nullptr, false, .09f);
        }
    }
}

void CharacterAnimator::update(const CharacterAnimationInput& in) {
    if (in.aiming && in.sight_aim) aimed_ = { true, in.has_aim_point, in.aim_pitch, in.aim_yaw, in.aim_point };
    else if (aimed_.on && (in.aiming || in.sight_aim || in.first_person || in.held != held_ || in.teleported || in.dying > 0.0f || aim_w_ < 0.004f)) aimed_.on = false;
    if (in.aiming || !aimed_.on) { update_now(in); return; }
    CharacterAnimationInput down = in;
    const float k = smooth01(aim_w_);
    down.sight_aim = true;
    down.has_aim_point = aimed_.point; down.aim_point = aimed_.at;
    down.aim_pitch = glm::mix(in.aim_pitch, aimed_.pitch, k);
    down.aim_yaw = glm::mix(in.aim_yaw, aimed_.yaw, k);
    update_now(down);
}

void CharacterAnimator::update_now(const CharacterAnimationInput& in) {
    const double t0 = now_ms();
    const IAnimationRuntime& rt = *set_.runtime;
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    time_ += dt;
    dbg_.lod = in.lod;
    dbg_.shared_sample=false;
    // A view change, respawn or equipment swap must not replay old hand
    // motion when the player next brings the weapon into the picture.
    if (in.teleported || (fp_init_ && (!in.first_person || in.seated || in.swimming ||
        in.held!=held_ || tuning.fp_motion<=0.f)))
        reset_view_motion();
    if (in.teleported || in.seated || in.swimming || in.action_clip >= 0 || in.dying > 0.f || in.first_person) {
        palm_reach_[0] = palm_reach_[1] = 0.f;
        travel_ = {}; travel_blend_ = 0.f; planted_[0] = planted_[1] = false;
        sole_planted_[0] = sole_planted_[1] = false;
    }
    moving_blend_ = 0.f;
    dbg_.moving_aim[0] = dbg_.moving_aim[1] = 0.f;
    if (in.teleported || in.seated || in.action_clip >= 0 || in.first_person)
        for (int i=0; i<2; ++i) motion_time_[i] = motion_weight_[i] = 0.f;
    dbg_.search_ms = 0.0f;
    grip_pin_[0] = grip_pin_[1] = 0.0f;
    if (standing_ && (in.seated || in.swimming || !in.stance.row || in.action_clip < 0)) stand_over(dt);
    inline_w_[0] = inline_w_[1] = 0.0f;
    elbow_weight_ = 0.0f;
    right_clav_lift_ = tuning.clav_lift_max;
    wrap_w_ = 0.0f;
    // THE FRAME MOVED under the character (CharacterAnimationInput::frame_shift): what was shown is taken into
    // the new frame, and whatever makes this pose blends from there.
    frame_jump_ = false;
    if (in.frame_shift_on && started_ && !in.teleported) {
        glm::mat3 R(in.frame_shift);
        for (int k = 0; k < 3; ++k) R[k] = glm::normalize(R[k]);
        Transform s; s.r = glm::normalize(glm::quat_cast(R)); s.t = glm::vec3(in.frame_shift[3]);
        inert_.rebase(s); post_.rebase(s);
        warp_last_ = s.r * warp_last_;
        for (int k = 0; k < 2; ++k) { hold_grip_[k] = s.r * hold_grip_[k] + s.t; hold_fingers_[k] = s.r * hold_fingers_[k]; hold_palm_[k] = s.r * hold_palm_[k]; }      // (the kept grips, in the new frame)
        frame_jump_ = true;
    }

    // ---- how the controller moves ----
    if (in.teleported || in.lod>1 || in.first_person || frame_jump_) motion_={};
    if (!started_ || in.teleported) {
        route_look_=route_time_=previous_turn_=0.f;
        wall_[0]=wall_[1]=bump_=bump_v_=queue_=0.f;
        support_pivot_=-1;
        recovery_time_=effort_=breath_run_=0.f;
        settle_ = settle_v_ = glm::vec2(0.0f);
        lost_support_=false;
        responses_.clear();
        reaction_ = {};
        hit_seq_ = in.hit_seq;
        impact_seq_ = in.impact_seq;
        flinch_pitch_ = flinch_pitch_v_ = flinch_roll_ = flinch_roll_v_ = 0.f;
        dip_ = dip_v_ = 0.f;
        prev_yaw_ = in.facing_yaw;
        prev_vel_ = in.velocity;
        yaw_rate_ = 0.0f;
        accel_ = accel_now_ = glm::vec3(0.0f);
        for (Lock& l : lock_) l = Lock{};
        pelvis_ik_ = pelvis_ik_v_ = pelvis_ik_target_ = 0.0f;
        posture_init_ = false;
        legs_yaw_ = 0.0f; legs_turning_ = false;
        prev_pitch_ = in.aim_pitch; pitch_rate_ = 0.0f; fp_init_ = false;
        // (2026-12-01: a body handed to somebody else - the NPC bodies are lent to whoever is nearest -
        //  kept the blend still running from the one before: the new person's arms swung from the old
        //  one's pose at 4 - 9 m/s for a tenth of a second. A new place is a new start.)
        if (started_ && in.teleported) { inert_.reset(set_.runtime->skeleton().size()); post_.reset(set_.runtime->skeleton().size()); post_lod_ = -1; warp_had_ = false; warp_carry_ = glm::vec3(0.0f); calm_blend_ = 0.0f; for (int s = 0; s < 2; ++s) { rest_blend_[s].on = false; for (auto& b : hold_blend_[s]) b.on = false; } }
        if (!started_) { shot_seq_ = in.shot_seq; reload_seq_ = in.reload_seq; held_ = in.held; gesture_seq_ = in.gesture_seq; look_id_ = in.look_id; }
    }
    dyaw_ = wrap_angle(in.facing_yaw - prev_yaw_);
    if (dt > 1e-4f) {
        // (the view's pitch rate: the first-person weapon lags behind a look up or down)
        const float pr = std::clamp((in.aim_pitch - prev_pitch_) / dt, -12.0f, 12.0f);
        pitch_rate_ += (pr - pitch_rate_) * (1.0f - std::exp(-dt * 10.0f));
    }
    prev_pitch_ = in.aim_pitch;
    if (dt > 1e-4f) {
        const float yr = std::clamp(wrap_angle(in.facing_yaw - prev_yaw_) / dt, -12.0f, 12.0f);
        yaw_rate_ += (yr - yaw_rate_) * (1.0f - std::exp(-dt * 10.0f));
        const glm::vec3 a = (in.velocity - prev_vel_) / dt;
        accel_ += (a - accel_) * (1.0f - std::exp(-dt * 12.0f));
        accel_now_ += (a - accel_now_) * (1.0f - std::exp(-dt * 30.0f));
    }
    prev_yaw_ = in.facing_yaw;
    prev_vel_ = in.velocity;
    const glm::vec2 v_local = world_to_facing(glm::vec2(in.velocity.x, in.velocity.z), in.facing_yaw);
    const glm::vec2 a_local = world_to_facing(glm::vec2(accel_.x, accel_.z), in.facing_yaw);
    const float speed = glm::length(v_local);
    dbg_.speed = speed;

    // ---- weapon timers run at every level of detail: events are never lost ----
    if (in.shot_seq != shot_seq_) { shot_seq_ = in.shot_seq; kick_left_ = kick_now(); kick_gain_ = since_shot_ < 0.30f ? 0.60f : 1.0f; recoil_t_ = weapon.recoil_duration; since_shot_ = 0.0f; }
    since_shot_ += dt;
    const float pose_target = in.aiming ? 1.f : 0.f;
    if (!started_ || in.teleported) { aim_w_ = pose_target; aim_velocity_ = 0.f; }
    // Keep velocity through a cancelled or repeated aim. The hands in
    // the player's own view travel a shorter distance than the shoulders.
    const float aim_half = in.first_person ? (in.aiming ? .045f : .082f) : (in.aiming ? glm::mix(tuning.pistol_halflife, .085f, std::clamp(weapon.stock, 0.0f, 1.0f)) : .12f);
    spring_to(aim_w_, aim_velocity_, pose_target, aim_half, dt);
    if (aim_w_<0.f || aim_w_>1.f) {
        aim_w_=std::clamp(aim_w_,0.f,1.f);
        aim_velocity_=0.f;
    }
    {   // the low carry: wanted, not aiming, no fresh shot from the hip, no reload
        const float want = in.held == HeldItem::Rifle && !in.aiming && since_shot_ > weapon.hip_fire_hold && reload_t_ < 0.0f
                         ? std::clamp(in.carry, 0.0f, 1.0f) : 0.0f;
        if (!started_) carry_w_ = want;
        carry_w_ += (want - carry_w_) * (1.0f - std::exp(-dt / (want > carry_w_ ? 0.22f : 0.08f)));
    }
    recoil_t_ = std::max(0.0f, recoil_t_ - dt);
    if (in.reload_seq != reload_seq_) { reload_seq_ = in.reload_seq; reload_t_ = 0.0f; }
    if (reload_t_ >= 0.0f) {
        if (!in.reloading || in.held != HeldItem::Rifle) reload_t_ = -1.0f;            // interrupted
        else {
            reload_t_ += dt;
            reload_u_ = std::clamp(reload_t_ / std::max(weapon.reload_time, 0.1f), 0.0f, 1.0f);
            if (reload_t_ >= weapon.reload_time) reload_t_ = -1.0f;
        }
    }
    reload_w_ += ((reload_t_ >= 0.0f ? 1.0f : 0.0f) - reload_w_) * (1.0f - std::exp(-dt * 14.0f));
    {   // A HOLSTERED HANDGUN (WeaponDef::holster; arms()): drawn from the hip when it becomes what is held, put back when
        // in.holstered says so - draw_u_ runs 0 .. 1 over draw_time; no "lowered" dip of a weapon changed in the hands
        const bool hol = weapon.holster && in.held == HeldItem::Rifle;
        const float want = hol && in.holstered ? 0.0f : 1.0f;
        if (!started_ || in.teleported || !hol) draw_u_ = want;
        else if (in.held != held_) draw_u_ = 0.0f;
        const float step = dt / std::max(weapon.draw_time, 0.05f);
        draw_u_ = want > draw_u_ ? std::min(want, draw_u_ + step) : std::max(want, draw_u_ - step);
        if (in.held != held_ && hol) { held_ = in.held; equip_t_ = 1.0f; }
    }
    if (in.held != held_) { held_ = in.held; equip_t_ = 0.0f; }
    one_hand(in, speed, dt);
    equip_t_ = std::min(equip_t_ + dt / 0.22f, 1.0f);

    const float climb=in.traversal.move==game::Traverse::Climb ? in.traversal.weight : 0.f;
    const float exertion=std::clamp(std::max(climb,(speed-3.f)*.2f),0.f,1.f);
    effort_+=(exertion-effort_)*(1.f-std::exp(-dt*(exertion>effort_ ? .55f : .19f)));
    const bool swims = in.swimming && !in.seated && in.action_clip < 0;      // (a pose of its own: swim_layer.cpp)
    const bool authored = in.seated || swims || (in.action_clip >= 0 && in.action_clip < rt.num_clips());
    const bool controlled=(in.player_motion || in.first_person) && in.lod<=1 && !authored &&
        !in.swimming && in.dying<=0.f && in.injury.weight<=0.f && in.fall_take<0 &&
        (in.traversal.move==game::Traverse::None || in.traversal.move==game::Traverse::Step) &&
        !in.action_warp;
    if (player_.pace>=0.f && (!controlled || in.teleported)) player_={};
    if (controlled) {
        const float standing=in.grounded ? 1.f-smooth01(in.crouch*2.f) : 0.f;
        const bool ready=in.held==HeldItem::Rifle && !in.aiming && !in.holstered && !in.stow &&
            !in.reloading && reload_t_<0.f && since_shot_>weapon.hip_fire_hold;
        player_.update(speed,a_local,standing,!in.player_motion || in.sprint_requested,ready,dt,in.player_motion && !in.first_person ? .6f : 0.f);
    }
    const bool walk_loop=authored && in.action_in_place && in.walk_rate>0.f && !in.seated;
    const bool pedestrian=in.pedestrian_motion && (!authored || walk_loop) &&
        in.lod<=1 && in.grounded && !in.first_person && !in.swimming && !in.aiming &&
        in.held==HeldItem::None && !in.base_override && in.crouch<.25f && in.dying<=0.f &&
        in.traffic.weight<=0.f && in.injury.weight<=0.f && in.fall_take<0 &&
        in.traversal.move==game::Traverse::None && !in.action_warp;
    const bool change_source=pedestrian && motion_.feet_valid && walk_loop!=motion_.loop;
    if (pedestrian && !walk_loop && speed>.25f) calm_blend_=0.f;
    if (pedestrian) {
        const float support=std::abs(motion_.feet.y)>.014f ? (motion_.feet.y>0.f ? -1.f : 1.f) :
            std::abs(motion_.feet.x)>.06f ? (motion_.feet.x>0.f ? -1.f : 1.f) :
            shift_>0.f ? 1.f : -1.f;
        motion_.change.update(speed,in.stop_in,support,dt);
    } else motion_.change={};
    // These modes bypass pelvis_and_warp. Do not save an old dip for the next step.
    if ((authored || in.lod >= 3) && (dip_ != 0.f || dip_v_ != 0.f))
        decay_spring(dip_, dip_v_, kDipHalflife, dt);
    if (in.lod >= 3) {
        // Consume unseen events and let visible reactions settle without evaluating a pose.
        hit_seq_ = in.hit_seq;
        impact_seq_ = in.impact_seq;
        if (!responses_.empty()) impact_layer(in, dt);
        reaction_.advance(dt);
        if (flinch_pitch_ || flinch_pitch_v_) decay_spring(flinch_pitch_, flinch_pitch_v_, .09f, dt);
        if (flinch_roll_ || flinch_roll_v_) decay_spring(flinch_roll_, flinch_roll_v_, .09f, dt);
        if (post_lod_ != 3) {
            for (Lock& l : lock_) l = Lock{};
            planted_[0] = planted_[1] = sole_planted_[0] = sole_planted_[1] = false;
            pelvis_ik_ = pelvis_ik_v_ = pelvis_ik_target_ = 0.f;
            travel_ = {};
            travel_blend_ = 0.f;
            lost_support_=false;
            recovery_time_=0.f;
            route_time_=route_look_=previous_turn_=0.f;
            wall_[0]=wall_[1]=bump_=bump_v_=queue_=0.f;
            if (post_.active()) post_.reset(rt.skeleton().size());
        }
        // Not seen: no pose. The playback position keeps moving so the pose is coherent when it is needed again.
        if (match_.frame >= 0 && set_.db.ok()) {
            const MotionRange& r = set_.db.range_of(uint32_t(match_.frame));
            match_.frac += dt * set_.db.sample_rate() * rate_;
            const int whole = int(std::floor(match_.frac));
            match_.frame = std::min(match_.frame + whole, int(r.first + r.count) - 2);
            match_.frac -= float(whole);
            match_.since_search += dt;
            match_.since_switch += dt;
        }
        air_.phase = (!in.grounded && !in.swimming) ? air_.phase : AirPhase::Ground;
        dbg_.mode = "culled";
        post_lod_ = 3;
        posture_init_ = false;
        dbg_.update_ms = float(now_ms() - t0);
        return;
    }

    if (authored) { legs_yaw_ = base_w_ = 0.f; legs_turning_ = posture_init_ = false; }

    // (2026-12-13, agent "lean") THE FOOT LOCKS LIVE ONLY WHILE feet() RUNS. Seated, in a clip, at a far level of detail or with
    // the foot layer off, nothing keeps a lock's world place (no ground velocity, no let-go): kept, it came back stale when the
    // body walked again. Root cause of the story's plaza lean: the locks from before he sat in the bus pointed back down the road
    // the bus drove - let go into a recovery step as long as that way (|step_from| / recover_step_speed: tens of seconds), the
    // reach clamp held each foot 0.55 m to the side of his hips all the walk, the figure 18 - 25 degrees over.
    if (authored || !tuning.foot_ik || in.lod > 1)
        for (Lock& l : lock_) l = Lock{};
    if (authored) {
        motion_.walk=WalkStyle::Natural;
        motion_.weight=motion_.support=motion_.support_v=0.f;
        const bool continuous = have_good_ && !in.teleported && last_mode_==2 &&
            action_clip_==in.action_clip && std::abs(in.action_time-action_last_t_)<.1f;
        if (in.seated) seated(in);
        else if (swims) swim(in);
        else action(in);
        // Keep the response running through clip changes. Resolve the weapon
        // and any held props against the displaced shoulders on this tick.
        const bool fit_arms = !in.seated && in.arms_over_clip && in.held!=HeldItem::None && !in.first_person;
        if (fit_arms) aim_spread(in,true);
        // (A WALKER'S BANK, AnimTuning::bank_trunk: a way of walking of his own has no feet held to the ground - he leans as one, over them)
        //  (with a bag or a cup in his hand too: nothing of it asks for the feet)
        const bool banks = walk_loop && in.lod <= 1 && in.grounded && !in.first_person && in.dying <= 0.0f && in.traversal.move == game::Traverse::None && !in.action_warp;
        spring_to(bank_, bank_v_, banks ? walker_bank(in, speed) : 0.0f, 0.05f, dt);
        const bool leans = walk_loop && std::abs(bank_) > 1e-4f;
        if (leans) {
            const glm::quat q = glm::angleAxis(-tuning.bank_whole * bank_, glm::vec3(0.0f, 0.0f, 1.0f));
            pose_[0].r = glm::normalize(q * pose_[0].r); pose_[0].t = q * pose_[0].t;
            if (const int neck = rt.rig()[Role::Neck]; neck >= 0) rotate_in_model(neck, glm::angleAxis(0.6f * tuning.bank_whole * bank_, glm::vec3(0.0f, 0.0f, 1.0f)));
        }
        if (flinch_layer(in) || fit_arms || leans) rt.local_to_model(*ctx_,pose_,model_);
        impact_layer(in,dt);
        // THE HELD WEAPON'S ARMS OVER THE CLIP (in.arms_over_clip; 2026-12-13, agent "pistol"). The root cause of "the pistol
        // floats under a walk clip": this branch made the whole pose and the weapon chain below (upper_body, arms) ran for
        // locomotion only - no weapon frame was made (the gun was drawn with last frame's or the identity), no hand was
        // fitted. Now the same chain runs on the clip's pose: the aim's upper body as far as the aim is up, then arms().
        if (fit_arms) {
            arms(in);
            // A generated torso can cross the wrist solver's branch boundary
            // several times in one turn. Filter the entire chain together
            // on the fitted preview only. The source clip stays unchanged.
            if (continuous && in.smooth_action_arms) {
                const float weight = 1.f-std::exp(-dt/.029f);
                for (Role role : {Role::LeftArm, Role::RightArm, Role::LeftForeArm, Role::RightForeArm,
                                  Role::LeftHand, Role::RightHand}) {
                    const int j = rt.rig()[role];
                    if (j>=0) pose_[j].r = glm::normalize(glm::slerp(good_[j].r, pose_[j].r, weight));
                }
            }
            rt.local_to_model(*ctx_, pose_, model_);
        } else if (!in.seated && !swims && !standing_so()) for (int s = 0; s < 2; ++s) shoulder_up(in, s);      // (arms() does it for the others)
    }
    else {
    float ground_dist = 1e9f;
    if (!in.grounded && in.ground_height) ground_dist = std::max(0.0f, -ground_at(in, glm::vec3(0.0f)));

    if (!in.grounded && !in.swimming && in.ground_height && !in.wants_jump &&
        air_.phase==AirPhase::Ground && in.velocity.y<-.2f && in.velocity.y> -2.f &&
        ground_dist>.035f && ground_dist<.28f && !lost_support_) {
        lost_support_=true;
        recovery_side_=cur_.contact[0] ? 1 : 0;
    }
    lower_body(in, v_local, speed, yaw_rate_, ground_dist);
    base_w_ = 0.0f;
    if (in.base_override) apply_base_override(*in.base_override);      // (MotionBricks: anim/mbricks_hook.cpp)
    pelvis_and_warp(in, v_local, speed, yaw_rate_, a_local);
    if (base_w_ < 0.5f) turn_in_place(in, speed);
    else { legs_yaw_ = 0.0f; legs_turning_ = false; }                 // (the model turns the body itself)
    if (tuning.debug_head) dbg_.head_stage[0] = head_pitch_on_chest();      // (the clip)
    aim_data_layer(in);                  // (2026-12-11: a captured aim's upper body under the aim - LaFAN1)
    if (tuning.debug_head) dbg_.head_stage[1] = head_pitch_on_chest();      // (+ the captured aim)
    moving_aim_layer(in, v_local, speed);
    upper_body(in);
    posture_layer(in, v_local, speed);
    if (tuning.debug_head) dbg_.head_stage[2] = head_pitch_on_chest();      // (+ the grid, the procedural spread, the life layers)
    rt.local_to_model(*ctx_, pose_, model_);
    // A step changes the swing trajectory. Fit the supporting foot last
    // so the step clip cannot drag a planted sole off its world anchor.
    const bool can_traverse = !in.first_person && !in.seated && !in.swimming && in.action_clip < 0 && in.dying <= 0.f;
    const bool stepping = in.traversal.move == game::Traverse::Step ||
        (in.traversal.move == game::Traverse::None && travel_.move == game::Traverse::Step && travel_blend_ > 0);
    if (can_traverse && stepping) {
        traversal_layer(in,dt);
        rt.local_to_model(*ctx_, pose_, model_);
    }
    if (tuning.foot_ik && in.lod <= 1) { feet(in, v_local, speed, glm::length(a_local)); footholds_layer(in, dt); }
    kneel_layer(in, speed);
    impact_layer(in,dt);
    arms(in);
    if (can_traverse && !stepping) traversal_layer(in, dt);
    rt.local_to_model(*ctx_, pose_, model_);
    if (tuning.debug_head) dbg_.head_stage[3] = head_pitch_on_chest();      // (+ the shouldered pose)
    }
    rest_layer(in);                       // (forearms on a counter in front: hold_layer.cpp)
    hold_layer(in, dt);                   // (hands on what is carried: hold_layer.cpp)
    if (in.traffic.weight>0 && !in.seated && !in.first_person && !in.swimming && in.dying<=0 && in.injury.low<.1f)
        traffic_layer(in);
    if (in.injury.weight > 0.f && !in.seated && !in.first_person && !in.swimming && in.dying <= 0.f)
        injury_layer(in);
    if (in.fall_take >= 0) fall_layer(in);
    // A CHANGE OF THE LEVEL OF DETAIL (post_): carried over, not popped. (From level 3 there is nothing
    // shown to carry over from.)
    // A matched walk has foot plants and a stride warp that the loop
    // doesn't. Carry their final correction across the change of source.
    const bool carry = source_cut_ && tuning.carry_cuts && in.held == HeldItem::None && !in.first_person && in.dying <= 0.0f;
    if (started_ && post_lod_>=0 && post_lod_<3 && (post_lod_!=in.lod || change_source || travel_cut_ || carry) && !in.teleported) {
        post_.transition_still(pose_);
        post_half_ = carry ? tuning.cut_halflife : tuning.lod_halflife;
        // (who stands takes longer over a hand that has far to go: at most about cut_hand_speed. From talking to waiting it went 0.8 m at 4 m/s)
        if (carry && have_good_ && speed < 0.2f) {
            float way = 0.0f;
            for (const Role h : { Role::LeftHand, Role::RightHand })
                if (const int b = rt.rig()[h]; b >= 0) way = std::max(way, glm::distance(glm::vec3(model_[size_t(b)][3]), glm::vec3(good_model_[size_t(b)][3])));
            post_half_ = std::clamp(0.51f * way / tuning.cut_hand_speed, tuning.cut_halflife, 0.5f);      // (a critically damped spring's highest speed is 0.51 x the way / its half-life)
        }
    }
    travel_cut_ = source_cut_ = false;
    post_.apply(pose_, dt, post_half_, pose_);
    if (post_.active()) rt.local_to_model(*ctx_, pose_, model_);
    post_lod_ = in.lod;
    if (tuning.debug_head) dbg_.head_stage[4] = head_pitch_on_chest();      // (the pose handed on)

    // A pose that is not finite is never handed on: the last good one stands in, and it is counted.
    if (!pose_is_valid(pose_) || !pose_is_valid(model_)) {
        ++dbg_.invalid_poses;
        if (have_good_) { pose_ = good_; model_ = good_model_; }
        else { rt.rest_pose(pose_); rt.local_to_model(*ctx_, pose_, model_); }
        inert_.reset(rt.skeleton().size());
        post_.reset(rt.skeleton().size());
    } else {
        good_ = pose_;
        good_model_ = model_;
        have_good_ = true;
    }
    if (pedestrian) {
        const auto feet=ankle_delta(rt.rig(),model_);
        motion_.feet_speed=motion_.feet_valid && dt>1e-4f ?
            std::clamp((feet.x-motion_.feet.x)/dt,-5.f,5.f) : 0.f;
        motion_.feet=feet;
    }
    motion_.feet_valid=pedestrian;
    motion_.loop=walk_loop;
    dbg_.inertial_energy = inert_.energy();
    dbg_.update_ms = float(now_ms() - t0);
}

// On a seat (CharacterAnimationInput::seated): from the rest pose. Where the car says where its
// things are (seat_wheel, seat_feet, seat_back - jeep.cpp reads them from the car's file, which
// has them measured from its model) the body is fitted to THEM: the back against the backrest,
// the heels on the floor and the right foot on the accelerator, the hands round the rim.
// Without them: the thighs forward, the shins down, the wrists where the caller says.
void CharacterAnimator::seated(const CharacterAnimationInput& in) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const SkeletonDef& sk = rt.skeleton();
    rt.rest_pose(pose_);
    rt.local_to_model(*ctx_, pose_, model_);
    const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f);
    const int hands[2] = { rig[Role::LeftHand], rig[Role::RightHand] };
    glm::vec3 fingers[2]{};
    glm::quat rest_rot[2]{};
    for (int s = 0; s < 2; ++s) {
        if (hands[s] < 0) continue;
        const glm::vec3 d = sk.rest_tail[size_t(hands[s])] - sk.rest_pos[size_t(hands[s])];
        fingers[s] = glm::dot(d, d) > 1e-8f ? glm::normalize(d) : glm::vec3(s == 0 ? -1.0f : 1.0f, 0.0f, 0.0f);
        rest_rot[s] = model_rotation(hands[s]);
    }
    auto turn = [&](Role r, float deg, const glm::vec3& axis) {
        const int j = rig[r];
        if (j >= 0) rotate_in_model(j, glm::angleAxis(glm::radians(deg), axis));
    };
    // (about +X a bone that hangs down swings forward, one that stands up leans back)
    const float legs = std::clamp(in.seat_legs, 0.0f, 1.0f);
    const float thigh = glm::mix(78.0f, 84.0f, legs), shin = glm::mix(-62.0f, -30.0f, legs);
    float back = in.seat_back >= 0.0f ? in.seat_back : glm::mix(9.0f, 22.0f, legs);
    const Role arm[2][3] = { { Role::LeftArm, Role::LeftForeArm, Role::LeftHand }, { Role::RightArm, Role::RightForeArm, Role::RightHand } };
    const Role leg[2][3] = { { Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, { Role::RightUpLeg, Role::RightLeg, Role::RightFoot } };
    // The feet at rest: how high the ankle stands over the sole, which way the sole points.
    glm::quat foot_rest[2]{};
    glm::vec3 sole0[2]{};
    float ankle_h[2] = { 0.09f, 0.09f };
    for (int s = 0; s < 2; ++s) {
        const int f = rig[leg[s][2]];
        if (f < 0) continue;
        foot_rest[s] = model_rotation(f);
        ankle_h[s] = std::clamp(model_[size_t(f)][3].y, 0.05f, 0.16f);
        glm::vec3 d = sk.rest_tail[size_t(f)] - sk.rest_pos[size_t(f)];
        d.y = 0.0f;
        sole0[s] = glm::dot(d, d) > 1e-8f ? glm::normalize(d) : glm::vec3(0.0f, 0.0f, -1.0f);
    }
    // WHERE THE HANDS GO. On a wheel (seat_wheel): the palm on the outside of the rim, the
    // knuckles along it, the fingers forward round it - the wrist is worked back from there, as
    // for a weapon's grip (arms()). Otherwise the caller's points are the wrists (on the knees).
    glm::vec3 wrist[2] = { in.seat_hand_l, in.seat_hand_r }, a1[2]{}, n1[2]{}, rim_up[2]{};
    bool grip[2] = { false, false };
    // (the hands and arms of the body this is drawn on: hand_wear.h own_hand)
    AnimationSet::Hand mine[2] = { set_.hand[0], set_.hand[1] };
    thread_local std::vector<Transform> mine_rest;
    const std::span<const glm::vec3> own = in.seat_wheel && in.body_rest.size() >= pose_.size() ? in.body_rest : std::span<const glm::vec3>();
    if (in.seat_wheel) {
        mine_rest.resize(pose_.size()); rt.rest_pose(mine_rest);
        for (int s = 0; s < 2; ++s) mine[s] = own_hand(set_.hand[s], rig[arm[s][2]], own, sk.parents, mine_rest);
    }
    if (in.seat_wheel && glm::dot(in.seat_axis, in.seat_axis) > 1e-6f) {
        const glm::vec3 ax = glm::normalize(in.seat_axis);
        for (int s = 0; s < 2; ++s) {
            const AnimationSet::Hand& H = mine[s];
            if (!H.ok) continue;
            const glm::vec3 P = s == 0 ? in.seat_hand_l : in.seat_hand_r;
            glm::vec3 er = (P - in.seat_hub) - ax * glm::dot(P - in.seat_hub, ax);
            if (glm::dot(er, er) < 1e-8f) continue;
            er = glm::normalize(er);
            glm::vec3 up = glm::cross(ax, er);                  // (along the rim, the way that goes up)
            if (up.y < 0.0f) up = -up;
            a1[s] = glm::normalize(-ax + up * rim::kUp);
            n1[s] = glm::normalize(-er - a1[s] * glm::dot(-er, a1[s]));
            rim_up[s] = up;
            wrist[s] = P - a1[s] * (H.palm * rim::kAlong) - n1[s] * (rim::kSkin + rim::kRim);
            grip[s] = true;
        }
    }
    // THE TRUNK: against the backrest - unless the arms then do not reach the wheel with the
    // elbows still bent: then it comes forward off the backrest as far as it takes (a driver
    // whose wheel is far away sits up to it). Twice is enough: the reach changes little.
    auto trunk = [&](float lean) {
        rt.rest_pose(pose_);
        rt.local_to_model(*ctx_, pose_, model_);
        turn(Role::Spine, lean, X);
        rt.local_to_model(*ctx_, pose_, model_);
    };
    trunk(back);
    for (int it = 0; it < 3 && (grip[0] || grip[1]); ++it) {
        float short_by = 0.0f, lever = 0.4f;
        for (int s = 0; s < 2; ++s) {
            const int a = rig[arm[s][0]], b = rig[arm[s][1]], c = rig[arm[s][2]], sp = rig[Role::Spine];
            if (!grip[s] || a < 0 || b < 0 || c < 0) continue;
            glm::vec3 pa(model_[size_t(a)][3]);
            float reach = (glm::length(glm::vec3(model_[size_t(b)][3]) - pa) + glm::length(glm::vec3(model_[size_t(c)][3]) - glm::vec3(model_[size_t(b)][3]))) * 0.95f;
            if (const int h = rig[Role::Hips], ch = rig[Role::Spine2]; !own.empty() && h >= 0 && ch >= 0) {      // (this body's own shoulder and arm)
                pa += model_rotation(ch) * ((own[size_t(a)] - own[size_t(h)]) - (sk.rest_pos[size_t(a)] - sk.rest_pos[size_t(h)]));
                reach = std::min(reach, (glm::distance(own[size_t(a)], own[size_t(b)]) + glm::distance(own[size_t(b)], own[size_t(c)])) * 0.95f);
            }
            short_by = std::max(short_by, glm::length(wrist[s] - pa) - reach);
            if (sp >= 0) lever = std::max(pa.y - model_[size_t(sp)][3].y, 0.2f);
        }
        if (short_by < 0.004f) break;
        const float fwd = glm::degrees(short_by / lever) * 1.15f;
        const float to = std::max(back - fwd, -8.0f);
        if (to >= back - 0.05f) break;
        back = to;
        trunk(back);
    }
    const float ph = float(in.variation % 1024u) * 0.0061f;
    // Somebody who sits somewhere (not at a wheel) and stays: the life layers - the posture of
    // this person, breathing, the look (life_layers.cpp). At a wheel: as it was.
    const bool alive = in.life_on_clip && !in.seat_wheel;
    if (alive) {
        // the head stays level - but somebody LYING (seat_lie_*) lets it rest back with the trunk (held level it was
        // craned off the backrest: a sit-up)
        turn(Role::Neck, -back * (in.seat_feet && in.seat_lie_l + in.seat_lie_r > 0.0f ? 0.25f : 0.8f), X);
        life_layers(in, 1);
        face_layer(in);
    } else {
    turn(Role::Spine1, 0.5f * std::sin(time_ * 1.6f + ph), X);                 // breathing
    turn(Role::Neck, -back * 0.8f, X);                                         // the head stays level
    // (the head: into the bend with the wheel, and never quite still)
    turn(Role::Neck, -in.seat_steer * 7.0f + 1.5f * std::sin(time_ * 0.31f + ph), Y);
    turn(Role::Head, -in.seat_steer * 11.0f + 2.5f * std::sin(time_ * 0.23f + ph * 2.0f), Y);
    turn(Role::Head, 1.2f * std::sin(time_ * 0.41f + ph * 3.0f), X);
    }
    rt.local_to_model(*ctx_, pose_, model_);
    // THE LEGS. Where the feet have places (seat_feet): the heel on the floor, the sole from
    // there to where the ball of the foot presses, the knee up between. A leg too short for
    // its pedal keeps its heel on the floor and stops short of it (never a straight leg).
    if (in.seat_feet) {
        for (int s = 0; s < 2; ++s) {
            const int a = rig[leg[s][0]], b = rig[leg[s][1]], c = rig[leg[s][2]];
            if (a < 0 || b < 0 || c < 0) continue;
            const glm::vec3 heel = s == 0 ? in.seat_heel_l : in.seat_heel_r, ball = s == 0 ? in.seat_ball_l : in.seat_ball_r;
            glm::vec3 f1 = ball - heel;
            f1 = glm::dot(f1, f1) > 1e-8f ? glm::normalize(f1) : glm::vec3(0.0f, 0.0f, -1.0f);
            glm::vec3 up = glm::cross(X, f1);
            up = glm::dot(up, up) > 1e-8f ? glm::normalize(up) : Y;
            if (up.y < 0.0f) up = -up;
            glm::vec3 ankle = heel + f1 * 0.055f + up * ankle_h[s];
            const glm::vec3 pa(model_[size_t(a)][3]);
            const float len = glm::length(glm::vec3(model_[size_t(b)][3]) - pa) + glm::length(glm::vec3(model_[size_t(c)][3]) - glm::vec3(model_[size_t(b)][3]));
            const float most = len * 0.965f;
            const float lie = s == 0 ? in.seat_lie_l : in.seat_lie_r;
            if (lie > 0.0f && glm::length(ankle - pa) > 1e-3f) {
                // (lying: the leg out along its line, as far as this body's own leg goes)
                ankle = pa + glm::normalize(ankle - pa) * (len * std::clamp(lie, 0.5f, 0.98f));
            } else if (glm::length(ankle - pa) > most) {
                const float dx = ankle.x - pa.x, dy = ankle.y - pa.y;
                ankle.z = pa.z - std::sqrt(std::max(most * most - dx * dx - dy * dy, 0.01f));      // (forward is -z)
            }
            const glm::vec3 pole(s == 0 ? -0.22f : 0.22f, 1.0f, -0.10f);
            fit_limb(a, b, c, ankle, &pole);
            rt.local_to_model(*ctx_, pose_, model_);
            const glm::mat3 F0(sole0[s], Y, glm::cross(sole0[s], Y)), F1(f1, up, glm::cross(f1, up));
            const glm::quat want = glm::quat_cast(F1 * glm::transpose(F0)) * foot_rest[s];
            pose_[size_t(c)].r = glm::normalize(glm::inverse(model_rotation(b)) * want);
            rt.local_to_model(*ctx_, pose_, model_);
        }
    } else {
        // (how this person places the feet: wider or closer, out in front or tucked under the seat)
        const float own = std::clamp(in.individuality, 0.0f, 1.0f);
        const float apart = 7.0f + std::clamp(style_.feet_apart * 130.0f, -5.0f, 6.0f) * own;
        const float out = std::clamp(style_.feet_fwd * 150.0f, -11.0f, 15.0f) * own;
        turn(Role::LeftUpLeg, thigh, X);  turn(Role::RightUpLeg, thigh, X);
        turn(Role::LeftUpLeg, apart, Y);  turn(Role::RightUpLeg, -apart, Y);       // knees a little apart
        rt.local_to_model(*ctx_, pose_, model_);
        turn(Role::LeftLeg, shin + out, X); turn(Role::RightLeg, shin + out * 0.8f, X);
        rt.local_to_model(*ctx_, pose_, model_);
        turn(Role::LeftFoot, -(thigh + shin) * 0.6f, X); turn(Role::RightFoot, -(thigh + shin) * 0.6f, X);
        rt.local_to_model(*ctx_, pose_, model_);
    }
    // Roll the shoulders before solving to the armrests, including while
    // fading out. A hand gesture still needs the fitted arms as its base.
    const bool gestures = alive && in.lod <= 1;
    const bool roll = gestures && (gest_ == Gesture::ShoulderRoll ||
        (gest_ == Gesture::None && in.gesture == Gesture::ShoulderRoll &&
         in.gesture_seq && in.gesture_seq != gesture_seq_));
    if (roll) {
        gesture_layer(in, std::clamp(in.dt, 0.0f, 0.1f), in.dying <= 0.0f, true, false);
        rt.local_to_model(*ctx_, pose_, model_);
    }
    // THE ARMS: the elbows down and out.
    for (int s = 0; s < 2; ++s) {
        const int a = rig[arm[s][0]], b = rig[arm[s][1]], c = rig[arm[s][2]];
        if (a < 0 || b < 0 || c < 0) continue;
        const glm::vec3 pole(s == 0 ? -0.55f : 0.55f, -1.0f, 0.25f);
        // (an arm a clip layer has - somebody on a bench with a phone - belongs to the layer, not to the knee)
        const float layered = grip[s] ? 0.0f : layer_eff_ * set_.mask[int(layer_mask_)][size_t(a)];
        const glm::quat la = pose_[size_t(a)].r, lb = pose_[size_t(b)].r, lc = pose_[size_t(c)].r;
        fit_limb(a, b, c, wrist[s], &pole, grip[s]);
        rt.local_to_model(*ctx_, pose_, model_);
        if (grip[s]) grip_pin_[s] = 1.0f;          // (a hand on the wheel: every build's own arm reaches this wrist - engine/build_fit.h)
        if (grip[s]) {
            // The hand round the rim (its rest frame on to the grip's, as arms() does), the fingers closed.
            const AnimationSet::Hand& H = mine[s];
            const glm::mat3 F0(H.a0, H.n0, H.b0), F1(a1[s], n1[s], glm::cross(a1[s], n1[s]));
            pose_[size_t(c)].r = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(b)]))) * glm::quat_cast(F1 * glm::transpose(F0)));
            if (in.lod < 2) hold_rim(s, H, mine_rest, F0 * glm::transpose(F1) * rim_up[s]);
        } else {
            // A hand that lies somewhere (a knee): its fingers forward, down a little and inward.
            // (a hand whose lie is given - lying on a sunbed: the fingers along seat_fingers_*, the palm on seat_palm_*)
            const glm::vec3 lay_a = s == 0 ? in.seat_fingers_l : in.seat_fingers_r, lay_n = s == 0 ? in.seat_palm_l : in.seat_palm_r;
            if (const AnimationSet::Hand& HL = set_.hand[s]; HL.ok && glm::dot(lay_a, lay_a) > 1e-6f && glm::dot(lay_n, lay_n) > 1e-6f) {
                const glm::vec3 fa = glm::normalize(lay_a);
                glm::vec3 fn = lay_n - fa * glm::dot(lay_n, fa);
                if (glm::dot(fn, fn) > 1e-8f) {
                    fn = glm::normalize(fn);
                    const glm::mat3 F0(HL.a0, HL.n0, HL.b0), F1(fa, fn, glm::cross(fa, fn));
                    pose_[size_t(c)].r = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(b)]))) * glm::quat_cast(F1 * glm::transpose(F0)));
                    // (the fingers a little bent, as a hand at rest has them)
                    if (in.lod < 2) wear_hand(s, lying_hand(in.variation, s, time_), 1.0f);
                }
            } else {
            const glm::vec3 cur = glm::normalize(model_rotation(c) * glm::inverse(rest_rot[s]) * fingers[s]);
            const glm::vec3 want = in.seat_desk ? glm::normalize(glm::vec3(s == 0 ? 0.20f : -0.20f, -0.10f, -0.97f))
                                 : in.seat_wheel || in.seat_feet ? glm::normalize(glm::vec3(s == 0 ? 0.22f : -0.22f, -0.20f, -0.95f))
                                                                 : glm::normalize(glm::vec3(s == 0 ? 0.22f : -0.22f, -0.28f, -0.93f));      // (lying on the thigh: forward, down along it, a little inward - it was up and forward, a hand held out)
            const glm::vec3 ax = glm::cross(cur, want);
            const float sl = glm::length(ax), cl = glm::dot(cur, want);
            if (sl > 1e-5f) rotate_in_model(c, glm::angleAxis(std::atan2(sl, cl), ax / sl));
            if (in.lod < 2 && layered < 0.5f) wear_hand(s, lying_hand(in.variation, s, time_), 1.0f);
            }
            // At a desk: the fingers a little bent over the keys - and, typing, each going down
            // and up at its own moment, in bursts (a pause now and then, as somebody thinks).
            const AnimationSet::Hand& H = set_.hand[s];
            if (in.seat_desk && H.ok && in.lod < 2) {
                const float busy = std::clamp(in.seat_typing, 0.0f, 1.0f) * (0.5f + 0.5f * std::sin(time_ * 0.9f + ph * 5.0f) > 0.22f ? 1.0f : 0.0f);
                for (int f = 0; f < 4; ++f) {
                    const float tap = busy * std::max(0.0f, std::sin(time_ * (9.0f + 2.3f * float(f)) + float(f) * 1.9f + float(s) * 2.6f + ph * 3.0f));
                    for (int j = 0; j < 3; ++j)
                        if (H.finger[f][j] >= 0) pose_[size_t(H.finger[f][j])].r = glm::angleAxis((j == 0 ? 0.22f + 0.30f * tap : 0.34f + 0.10f * tap), H.b0);
                }
            }
        }
        if (layered > 1e-3f) {
            pose_[size_t(a)].r = glm::normalize(glm::slerp(pose_[size_t(a)].r, la, layered));
            pose_[size_t(b)].r = glm::normalize(glm::slerp(pose_[size_t(b)].r, lb, layered));
            pose_[size_t(c)].r = glm::normalize(glm::slerp(pose_[size_t(c)].r, lc, layered));
        }
        rt.local_to_model(*ctx_, pose_, model_);
    }
    // (a hand to the head, a look at the wrist: over the arms as they were just placed)
    if (gestures && !roll) gesture_layer(in, std::clamp(in.dt, 0.0f, 0.1f), in.dying <= 0.0f, true, false);
    // (through the inertialiser: no pop from the end of "sitting down" into this, or out of it)
    src_ = pose_;
    if ((last_mode_ != 1 || frame_jump_) && started_ && !in.teleported) {
        inert_.transition(src_, src_, 0.0f);
        // (the hips' warp of the clip before - sitting down - was over the pose that was shown: carried too)
        const int hp = set_.runtime->rig()[Role::Hips];
        if (last_mode_ == 2 && warp_had_ && hp >= 0) inert_.add_offset(size_t(hp), glm::inverse(src_[0].r) * warp_last_);
        warp_had_ = false; warp_carry_ = glm::vec3(0.0f);
    }
    last_mode_ = 1;
    inert_.apply(src_, std::clamp(in.dt, 0.0f, 0.1f), tuning.inertial_halflife, pose_);
    started_ = true;
    rt.local_to_model(*ctx_, pose_, model_);
    dbg_.mode = "seated";
}

// An action clip (CharacterAnimationInput::action_clip): sampled at the caller's time, with its
// own travel from its first frame; inertialised in; the hips warped to where they must end.
// A HAND PUT ON THE POSE: the fingers' turns, the thumb taken to what it touches; `w`: how much of it, over what is there
void CharacterAnimator::wear_hand(int side, const HandPose& p, float w) {
    const AnimationSet::Hand& H = set_.hand[side];
    if (!H.ok || w <= 1e-3f) return;
    glm::quat was[5][3];
    if (w < 0.999f) for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) { const int b = f < 4 ? H.finger[f][j] : H.thumb[j]; if (b >= 0) was[f][j] = pose_[size_t(b)].r; }
    for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) if (H.finger[f][j] >= 0) pose_[size_t(H.finger[f][j])].r = finger_turn(H, p, f, j);
    for (int j = 0; j < 3; ++j) if (H.thumb[j] >= 0) pose_[size_t(H.thumb[j])].r = thumb_turn(H, p, side, j);
    if (whole_hand(H)) oppose_thumb(pose_, H, p.touch, 0.008f);
    if (w < 0.999f) for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) if (const int b = f < 4 ? H.finger[f][j] : H.thumb[j]; b >= 0) pose_[size_t(b)].r = glm::slerp(was[f][j], pose_[size_t(b)].r, w);
}

void CharacterAnimator::hold_rim(int side, const AnimationSet::Hand& H, const std::vector<Transform>& rest, glm::vec3 up) {
    if (!H.ok) return;
    if (!rim_[side] || std::abs(rim_[side]->palm - H.palm) > 1e-5f) {      // (once for this body: where the rim lies in the hand is always the same)
        rim_[side] = std::make_shared<const RimGrip>(rim_grip(H, rest, glm::normalize(up)));
    }
    const RimGrip& g = *rim_[side];
    if (!g.ok) { rim_[side].reset(); wear_hand(side, closed_hand(0.98f), 1.0f); return; }
    for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) pose_[size_t(H.finger[f][j])].r = g.finger[f][j];
    for (int j = 0; j < 3; ++j) pose_[size_t(H.thumb[j])].r = g.thumb[j];
}

namespace {
constexpr float kFingerWeight = .68f;
bool free_for_track(const CharacterAnimationInput& in, int side) {
    return in.lod < 2 && !in.free_hands && in.dying <= 0.f &&
           ((in.hold_hands | in.rest_hands) & (1u << side)) == 0;
}
}  // namespace

// An arm can have its own take, e.g. a conversation over a seated pose. Follow that
// take's clock, mask and fade, including when its time runs backwards. Gestures come last.
void CharacterAnimator::layer_fingers(const CharacterAnimationInput& in, int side) {
    if (layer_eff_ <= 0.f || set_.fingers.empty() || !free_for_track(in, side) || in.held != HeldItem::None) return;
    const int wrist = set_.runtime->rig()[side ? Role::RightHand : Role::LeftHand];
    if (wrist < 0) return;
    const float w = layer_eff_ * set_.mask[int(layer_mask_)][size_t(wrist)];
    HandPose key;
    if (w > 0.f && set_.fingers.sample(layer_clip_, layer_t_, side, in.action_mirror, key))
        wear_hand(side, key, w * kFingerWeight);
}

// A HAND THAT HOLDS NOTHING: what the caller says it does (free_hands: a dancer), else a living hand's own (anim/live_hands.h); the fingers and the
// wrist trail behind a hand that is swung - against its own way through the air they open, with it they close. model_ is the pose without it.
void CharacterAnimator::free_hand_at(const CharacterAnimationInput& in, int side, float dt, ClipId take,
                                     float seconds, bool mirror) {
    const AnimationSet::Hand& H = set_.hand[side];
    const int hd = set_.runtime->rig()[side == 0 ? Role::LeftHand : Role::RightHand];
    if (!H.ok || hd < 0) return;
    const glm::vec3 at(model_[size_t(hd)][3]);
    const float since = time_ - free_t_[side];
    if (dt > 1e-4f) {
        const float out = since >= 0.0f && since < 0.15f && !in.teleported ? glm::dot((at - free_at_[side]) / dt, glm::mat3(model_[size_t(hd)]) * H.n0) : 0.0f;
        free_drag_[side] += (std::clamp(-0.16f * out, -0.34f, 0.34f) - free_drag_[side]) * (1.0f - std::exp(-dt * 0.69314718f / 0.05f));
    }
    free_at_[side] = at; free_t_[side] = time_;
    const float drag = free_drag_[side], pace = glm::length(glm::vec2(in.velocity.x, in.velocity.z)), going = std::clamp(std::max(pace, in.action_in_place && !in.free_hands ? 1.0f : 0.0f), 0.0f, 1.0f);
    HandPose p = in.free_hands ? in.free_hand[side] : idle_hand(in.variation, side, time_, in.dying > 0.0f ? 0.0f : 1.0f - going);
    // A take suggests the shape in the air. Contact, signs, an explicit pose and item IK
    // still own their fingers. The learned wrist is never applied, even to a free hand.
    float& weight = finger_weight_[side];
    if (!free_for_track(in, side) || take == kNoClip) weight = 0.f;
    else if (!set_.fingers.empty()) {
        HandPose key;
        const bool found = set_.fingers.sample(take, seconds, side, mirror, key);
        const bool reset = since < 0.f || since >= .15f || in.teleported || frame_jump_;
        if (reset) weight = 0.f;
        if (found || weight > 0.f) {
            const float k = reset ? 1.f : 1.f - std::exp(-dt * 16.f);
            if (found) finger_pose_[side] = weight == 0.f ? key : mix(finger_pose_[side], key, k);
            weight += ((found ? kFingerWeight : 0.f) - weight) * k;
            if (!found && weight < .001f) weight = 0.f;
            if (weight > 0.f) p = mix(p, finger_pose_[side], weight);
        }
    }
    // (what it lies on, and the words: anim/hand_sense.h)
    float say_flex = 0.0f, say_aside = 0.0f; glm::vec3 lies(0.0f);
    static const bool kOldHands = std::getenv("VIBE_OLD_HANDS") != nullptr;      // VIBE_OLD_HANDS=1: free hands that do not know where they are, and no habits of both hands (to compare)
    if (!in.free_hands && !kOldHands && in.lod < 2 && in.dying <= 0.0f && pace < 2.2f) {
        const Rig& rig = set_.runtime->rig();
        const int jt[2][4] = { { rig[Role::LeftHand], rig[Role::LeftForeArm], rig[Role::LeftArm], 0 }, { rig[Role::RightHand], rig[Role::RightForeArm], rig[Role::RightArm], 0 } }, mid[3] = { rig[Role::Hips], rig[Role::Spine2], rig[Role::Head] };
        if (jt[0][0] >= 0 && jt[0][1] >= 0 && jt[0][2] >= 0 && jt[1][0] >= 0 && jt[1][1] >= 0 && jt[1][2] >= 0 && mid[0] >= 0 && mid[1] >= 0 && mid[2] >= 0) {
            const auto pos = [&](int j) { return glm::vec3(model_[size_t(j)][3]); };
            sense::Body b; b.hips = pos(mid[0]); b.chest = pos(mid[1]); b.head = pos(mid[2]); b.seated = in.action_warp_full;
            for (int s = 0; s < 2; ++s) {
                const AnimationSet::Hand& Hs = set_.hand[s]; b.wrist[s] = pos(jt[s][0]); b.elbow[s] = pos(jt[s][1]); b.shoulder[s] = pos(jt[s][2]);
                b.hand[s] = b.wrist[s] + glm::mat3(model_[size_t(jt[s][0])]) * (0.080f * Hs.a0 + 0.020f * Hs.n0);
            }
            free_say_[side] += (in.hands_say - free_say_[side]) * (1.0f - std::exp(-dt * 0.69314718f / 0.22f));
            const sense::Where w = sense::where(b, side); const sense::Said s = sense::hand(b, w, in.variation, side, time_, free_say_[side], p);
            p = s.pose; say_flex = s.flex; say_aside = s.aside; lies = w.to * (1.0f - w.w[sense::kChin]);
        }
    }
    if (const float own = stance_fingers(side, p); own > 0.0f) { say_flex *= 1.0f - own; say_aside *= 1.0f - own; lies *= 1.0f - own; }      // (a posture's own: stance.h fingers)
    // (running: the hands close, loosely. 2026-12-31: they were a fist, four fingers rolled in)
    if (!in.free_hands && pace > 1.6f) p = mix(p, shapes::kShape[shapes::kRun], 0.85f * std::clamp((pace - 1.6f) / 1.2f, 0.0f, 1.0f));
    for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) p.curl[f][j] = std::clamp(p.curl[f][j] + drag * (j == 1 ? 0.8f : 0.5f), -0.10f, 1.6f);
    wear_hand(side, p, 1.0f);
    if (const float l = glm::length(lies); l > 1e-3f) {      // (the palm toward what it lies on: some of the way, never against the wrist)
        const glm::mat3 R(model_[size_t(hd)]); const glm::vec3 n = glm::normalize(R * H.n0), to = lies / l, ax = glm::cross(n, to); const float sn = glm::length(ax), ang = std::atan2(sn, glm::dot(n, to));
        if (sn > 1e-3f) { const float by = std::min(0.6f * ang, 0.50f) * std::min(l, 1.0f) * (1.0f - sense::ease(1.7f, 2.5f, ang)); glm::quat& r = pose_[size_t(hd)].r; r = glm::normalize(r * glm::angleAxis(by, glm::normalize(glm::transpose(R) * (ax / sn)))); }
    }
    const float flex = (in.free_hands ? in.free_flex[side] : say_flex) + 0.7f * drag, aside = in.free_hands ? in.free_aside[side] : say_aside;
    if (flex != 0.0f || aside != 0.0f) { glm::quat& r = pose_[size_t(hd)].r; r = glm::normalize(r * glm::angleAxis(-H.index_side * aside, H.n0) * glm::angleAxis(flex, H.b0)); }
}

void CharacterAnimator::action(const CharacterAnimationInput& in) {
    if (in.stance.row && stand(in)) return;      // (a posture: stance_layer.cpp)
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const SkeletonDef& sk = rt.skeleton();
    const ClipInfo& ci = rt.clip(in.action_clip);
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const float last = std::max(ci.duration - 1e-3f, 0.0f);
    // (2026-12-01, "a man at the bus stop with his arms held straight out": the CMU database's takes all
    //  begin with one frame of the performer's calibration T-pose - measured on all 69 action takes, frame 0
    //  is 50 - 110 degrees off the take at both shoulders, frame 1 is the motion. Sampled from 0, every start
    //  and every loop of such a clip blended through the T (and the inertialiser took its 40 rad/s jump as
    //  the motion's speed). The first two cooked frames of a CMU clip were never played.)
    // (2026-12-08, the clip audit: the cook drops those frames now - offline/bvh.cpp parse_bvh, "A CALIBRATION FRAME" -
    //  and closes the loops' seams on frame 0, so every frame is played again - skipping two would put a two-frame jump at every wrap of a closed loop.)
    const float lead = 0.0f;
    const float t = std::clamp(in.action_time, lead, last);
    const int hips = rig[Role::Hips];
    const WalkCycle* cycle = nullptr;
    if (in.action_in_place && in.walk_rate > 0.0f) for (const WalkCycle& w : set_.walks) if (w.clip == in.action_clip) { cycle = &w; break; }
    auto sample_at = [&](int slot, float tt, std::vector<Transform>& p) {
        if (in.share_sample && in.lod==2 && slot==0 && in.action_in_place && set_.distant)
            dbg_.shared_sample=set_.distant->sample(rt,*ctx_,in.action_clip,tt,p);
        else rt.sample(*ctx_, slot, in.action_clip, tt, p);
        p[0] = in.action_in_place ? Transform{} : rt.root_motion(*ctx_, in.action_clip, lead, tt);          // (the clip's travel since its first frame - its first played one)
        if (in.action_mirror) mirror_pose(rig, p, scratch_);             // (left for right, its travel too)
        // (round and round on the spot: each step's own swing was in the travel that is left out, and the feet come down wide - AnimTuning::step_sway, step_in)
        if (cycle && hips >= 0 && p[0].t == glm::vec3(0.0f)) {
            const glm::vec2 s = tuning.step_sway * (in.action_mirror ? -1.0f : 1.0f) * cycle->sway_at(tt);
            Transform& h = p[size_t(hips)];
            const glm::quat q = quat_yaw(-s.y);
            h.t = q * h.t + glm::vec3(s.x, 0.0f, 0.0f);
            h.r = glm::normalize(q * h.r);
            const float in_by = std::min(tuning.step_in, 0.5f * std::max(cycle->wide - 2.0f * tuning.step_in_least, 0.0f)) / 0.86f;
            if (in_by > 1e-4f) for (int side = 0; side < 2; ++side) {
                const int thigh = rig[side ? Role::RightUpLeg : Role::LeftUpLeg];
                if (thigh >= 0 && sk.parents[size_t(thigh)] == hips)
                    p[size_t(thigh)].r = glm::normalize(glm::inverse(h.r) * glm::angleAxis(side ? -in_by : in_by, glm::vec3(0.0f, 0.0f, 1.0f)) * h.r * p[size_t(thigh)].r);
            }
        }
    };
    sample_at(0, t, src_);
    const float u = ci.duration > 0.05f ? t / ci.duration : 1.0f;
    if (in.action_end_at_origin) {
        const Transform all = rt.root_motion(*ctx_, in.action_clip, lead, last);
        const float k = smooth01(u);
        src_[0].t.x -= (in.action_mirror ? -all.t.x : all.t.x) * k; src_[0].t.z -= all.t.z * k;
    }
    const bool from_action = last_mode_ == 2;
    const bool new_clip = !from_action || action_clip_ != in.action_clip || action_mirror_ != in.action_mirror;
    const float advance = t - action_last_t_;
    // A replay, a short loop or a skipped section can change the pose without changing the clip ID.
    const bool seek = !new_clip && (advance < -std::max(.08f,2.f*dt) || advance > std::max(.25f,3.f*dt));
    // ROUND AND ROUND, AND FROM ONE DANCE INTO ANOTHER (action_fade, character_animator.h)
    const bool danced = in.action_fade > 0.0f && from_action && dances_ && started_ && !in.teleported && !frame_jump_;
    // (a way of walking goes round the same: its loop is closed - offline/bvh.cpp. Taken for a cut, everybody stood still for one picture at every second or third step; 2027-01-02)
    const bool strides = in.action_in_place && in.walk_rate > 0.0f && !new_clip && started_ && !in.teleported && !frame_jump_;
    const bool round = (danced || strides) && seek && advance < 0.0f && advance + ci.duration < std::max(.25f, 3.f * dt);
    const bool jumps = new_clip || (seek && !round), leaves = danced && jumps && fade_left_ <= 0.0f && dt > 0.0f;      // (the music jumps too: another place in the same dance)
    const bool enters = !leaves && jumps && in.action_fade > 0.0f && started_ && !in.teleported && !frame_jump_ && inert_.shown_from(src_[0], fade_held_);
    if (enters) { fade_clip_ = kNoClip; fade_left_ = fade_len_ = in.action_fade; }
    else if (leaves) { fade_clip_ = action_clip_; fade_mirror_ = action_mirror_; fade_t_ = action_last_t_; fade_rate_ = action_rate_; fade_left_ = fade_len_ = in.action_fade; }
    else if (jumps || in.action_fade <= 0.0f) fade_left_ = 0.0f;
    if (new_clip || !danced) action_rate_ = 1.0f;
    else if (dt > 1e-4f && (!seek || round)) action_rate_ += (std::clamp((round ? advance + ci.duration : advance) / dt, 0.0f, 3.0f) - action_rate_) * .2f;
    dances_ = in.action_fade > 0.0f;
    const bool cut = new_clip || frame_jump_ || (seek && !round);
    action_last_t_ = t;
    // (2026-12-31, a bowler's leg thrown up behind his back: the clock was 0.2 s ahead for one frame, too little for a cut, and back in the next, which is one.
    //  What that one frame had moved was taken for the body's speed - 40 rad/s in every joint - and carried on.)
    const bool hopped = action_hopped_; action_hopped_ = !cut && !round && advance > std::max(.06f, 2.5f * dt);
    // (2026-12-01, the owner: "still people weirdly waving their arms when waiting". Measured
    //  (VIBE_LOG_NPC_ARMS): at each change of a waiting person's clip - every 13 s - and at each loop
    //  of it the hands went from one pose to the other at 6 - 20 m/s: the 85 ms half-life made for
    //  the motion-matched walk snapped the arms over. Somebody who stays (life_on_clip) changes over
    //  a 0.3 s half-life for 1.5 s - the hands at under 2 m/s.)
    const bool walk=in.action_in_place && in.walk_rate>0.f;
    const bool calm = in.life_on_clip && !walk;
    // (2026-12-24: getting up from a table's clip the legs went from under the bench into the rise at 25 rad/s - the walk's
    //  half-life again. 0.18 s, for as long as the change is seen.)
    if (new_clip) rises_ = from_action && was_calm_ && !calm && in.action_warp && in.action_warp_from_start;
    was_calm_ = calm;
    const float stay_half = rises_ ? 0.18f : 0.3f;
    if (cut) {
        source_cut_ = true;
        action_mirror_ = in.action_mirror;
        if (started_ && !in.teleported && !leaves && !enters) {
            const float next_t = std::min(t + 1.f/30.f,last);
            sample_at(1, next_t, next_);
            // The input clock advances at the walker's actual cadence.
            if (hopped && from_action) inert_.transition_still(src_); else inert_.transition(src_, next_, (next_t-t)/(walk ? in.walk_rate : 1.f), dt);
            calm_blend_ = calm ? 1.5f : rises_ ? 1.0f : 0.f;
        }
        action_clip_ = in.action_clip;
        last_mode_ = 2;
        if (hips >= 0 && (new_clip || frame_jump_)) {
            sample_at(1, in.action_warp_from_start ? lead : last, next_);
            rt.local_to_model(*ctx_, next_, model_);
            action_ref_hips_ = glm::vec3(model_[size_t(hips)][3]);
        }
    }
    if (fade_left_ > 0.0f) {      // (the dance that is leaving goes on under the one that comes in; into the first one: out of the pose he had)
        fade_left_ = std::max(0.0f, fade_left_ - dt);
        if (fade_clip_ != kNoClip) {
            const float len = std::max(rt.clip(fade_clip_).duration, 0.05f); fade_t_ = std::fmod(fade_t_ + dt * fade_rate_, len);
            rt.sample(*ctx_, 1, fade_clip_, std::min(fade_t_, len - 1e-3f), next_);
            next_[0] = in.action_in_place ? Transform{} : rt.root_motion(*ctx_, fade_clip_, 0.0f, std::min(fade_t_, len - 1e-3f));
            if (fade_mirror_) mirror_pose(rig, next_, scratch_);
        }
        const std::vector<Transform>& old = fade_clip_ != kNoClip ? next_ : fade_held_;
        const float w = smooth01(1.0f - fade_left_ / fade_len_);
        for (size_t j = 0; j < src_.size() && j < old.size(); ++j) { src_[j].t = glm::mix(old[j].t, src_[j].t, w); src_[j].r = glm::normalize(glm::slerp(old[j].r, src_[j].r, w)); }
        if (enters) inert_.transition_still(src_);      // (whatever was left of an older change is in that pose already)
    }
    inert_.apply(src_, dt, calm_blend_ > 0.0f ? std::max(tuning.inertial_halflife, stay_half) : tuning.inertial_halflife, pose_);
    calm_blend_ = std::max(0.0f, calm_blend_ - dt);
    started_ = true;
    rt.local_to_model(*ctx_, pose_, model_);
    // The feet as the clip has them, before anything moves the hips: a foot that stands (an
    // ankle near the ground) stays there through the shifts of weight of the life layers and
    // through the warp.
    const Role leg[2][3] = { { Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, { Role::RightUpLeg, Role::RightLeg, Role::RightFoot } };
    glm::vec3 foot[2]{};
    bool stands[2] = { false, false };
    for (int s = 0; s < 2; ++s) {
        const int f = rig[leg[s][2]];
        if (f < 0) continue;
        foot[s] = glm::vec3(model_[size_t(f)][3]);
        stands[s] = foot[s].y < 0.30f;
    }
    // THE HANDS. The action clips come from a body without fingers (22 joints): as sampled,
    // every hand is the rest pose's - flat, the fingers straight and spread, a doll's hand on a
    // body that walks. A hand that holds nothing hangs with its fingers a little curled (as a
    // free arm's does in arms()); a gesture then does what it likes with its own hand.
    // Since 2026-12-24 every one lives (anim/live_hands.h), also far away: flat hands were what showed there.
    if (in.held == HeldItem::None && in.lod < 3)
        for (int side = 0; side < 2; ++side) free_hand_at(in, side, dt, in.action_clip, t, in.action_mirror);
    // The life layers (life_layers.cpp): posture always; the rest for somebody who stays.
    if (in.action_in_place && tuning.balance_walk && in.lod==0 && !in.first_person) {
        if (in.teleported) balance_={};
        pedestrian_layer(in,dt);
    } else balance_={};
    life_layers(in, 2);
    if (in.life_on_clip || hlook_w_ > 1e-3f) face_layer(in);      // (a held look moves the eyes too: hold_look)
    rt.local_to_model(*ctx_, pose_, model_);
    glm::vec3 delta(0.0f);
    const bool warp = in.action_warp && hips >= 0;
    float steps = 0.0f; glm::vec3 step_by[2]{}, carried(0.0f);
    if (warp) {
        float w = smooth01(u);
        if (in.action_warp_from_start) w = 1.0f - w;
        if (in.action_warp_full) w = 1.0f;
        delta = (in.action_hips - action_ref_hips_) * w;
        // WALKED, NOT CARRIED (action_steps): the way over the ground in the half of the clip he is on his feet in, one foot after the other, the
        // one on the side he goes to first. The height goes with the sitting down itself, as ever.
        if (in.action_steps && !in.action_warp_full) {
            const glm::vec3 all = in.action_hips - action_ref_hips_;
            const glm::vec2 over(all.x, all.z);
            steps = glm::smoothstep(0.12f, 0.28f, glm::length(over));
            const bool up = in.action_warp_from_start;
            auto part = [&](float a, float b) { return smooth01(std::clamp((u - a) / (b - a), 0.0f, 1.0f)); };
            const float on = up ? 1.0f - part(0.46f, 0.98f) : part(0.02f, 0.52f);
            delta.x = all.x * glm::mix(w, on, steps); delta.z = all.z * glm::mix(w, on, steps);
            const int lead = (up ? -all.x : all.x) > 0.0f ? 1 : 0;      // (the body's right is +x)
            for (int s = 0; s < 2; ++s) {
                const float a = (up ? 0.48f : 0.03f) + (s == lead ? 0.0f : 0.25f), b = a + 0.25f, k = part(a, b);
                step_by[s] = glm::vec3(all.x, 0.0f, all.z) * (up ? 1.0f - k : k);
                step_by[s].y = 0.07f * std::min(glm::length(over) / 0.4f, 1.0f) * std::sin(3.14159265f * std::clamp((u - a) / (b - a), 0.0f, 1.0f));
            }
        }
        // ON A SEAT FOR GOOD (action_warp_full, 2026-12-02): the hips are held on it where they are now, not
        // where the clip has them at its end - a seated clip that wanders (its travel and its hips drift by
        // decimetres over a loop) slid the body about the seat and back at every wrap, and getting up began
        // half a metre off the seat. The clip's own up and down is kept.
        if (in.action_warp_full) {
            const glm::vec3 now(model_[size_t(hips)][3]);
            delta = glm::vec3(in.action_hips.x - now.x, in.action_hips.y - action_ref_hips_.y, in.action_hips.z - now.z);
        }
        // (2026-12-02) The warp of the clip before is carried into this one and let go: two clips' hips stand
        // apart at their reference frames, and at every change of a seated person's clip (every 15 s) the hips
        // jumped by that difference (2.5 - 2.9 m/s for a frame; VIBE_LOG_NPC_ANIM).
        // It is let go as a critically damped spring from rest, x0 (1 + w t) e^(-w t) (half at the halflife):
        // let go at once (x0 e^(-t/T)) the hips set off at their fastest in the first frame - 1.3 m/s from
        // standing still on the seat as getting up began (2026-12-02).
        if (cut && from_action && warp_had_ && started_) { warp_carry_ = warp_last_ - delta; warp_carry_t_ = 0.0f; }
        else warp_carry_t_ += dt;
        // (2026-12-28: from anything but an action - the wheel, getting out of a car - the inertialiser has the whole way from the
        //  pose shown to the clip's own hips, and the warp went on top of it: the way was gone twice, the driver stood a metre
        //  behind his seat in the first frame of getting out. The warp is taken out of what fades, so it is there when that is gone)
        const glm::vec3 late = cut && !from_action && started_ && !in.teleported ? delta : glm::vec3(0.0f);
        if (late != glm::vec3(0.0f)) inert_.add_offset(size_t(hips), glm::inverse(src_[0].r) * -late);
        {
            const float x = warp_carry_t_ * 1.6783f / std::max(calm || rises_ ? stay_half : tuning.inertial_halflife, 1e-3f);
            carried = warp_carry_ * ((1.0f + x) * std::exp(-x));
            delta += carried;
        }
        warp_last_ = delta; warp_had_ = true;
        delta -= late;      // (this frame's pose was made before it was taken out)
        const int par = sk.parents[size_t(hips)];
        const glm::mat3 P = par >= 0 ? glm::mat3(model_[size_t(par)]) : glm::mat3(1.0f);
        pose_[size_t(hips)].t += glm::transpose(P) * delta;
        rt.local_to_model(*ctx_, pose_, model_);
    }
    if (!warp) { warp_had_ = false; warp_carry_ = glm::vec3(0.0f); }
    if (warp || (std::abs(hips_shift_) > 1e-4f && !in.action_in_place)) {
        // (on a seat for good: how this person places the feet)
        const float own = in.action_warp_full ? std::clamp(in.individuality, 0.0f, 1.0f) : 0.0f;
        for (int s = 0; s < 2; ++s) {
            const int a = rig[leg[s][0]], b = rig[leg[s][1]], c = rig[leg[s][2]];
            if (!stands[s] || a < 0 || b < 0 || c < 0) continue;
            // (A foot stays where the clip put it while the hips are moved a little - sitting
            //  down on a chair a hand further back. Moved far - into a car seat a metre to
            //  the side - the feet go with the body: pinned, a leg stayed outside the car,
            //  through the door.)
            const float go = glm::smoothstep(0.18f, 0.55f, glm::length(glm::vec2(delta.x, delta.z)));
            const glm::vec3 place((s == 0 ? -1.0f : 1.0f) * style_.feet_apart * own, 0.0f, -style_.feet_fwd * own);
            // (how much it stands: eased from 0.18 to 0.30 m up - a foot counted as standing or not by one
            //  height switched the leg's fitting on and off as the clip's ankle passed it: the knee jumped
            //  25 - 29 rad/s while getting up, 2026-12-02)
            const float pin = 1.0f - glm::smoothstep(0.18f, 0.30f, foot[s].y);
            // (the knee: the way the clip bends it, and a little forward - getting up, the foot held while the
            //  hips rise straightens the leg, and a straight leg's own bend is a few millimetres that change
            //  sides: the leg rolled half a turn in a frame, 111 rad/s at 1.9 s of stand_up; 2026-12-02. Forward
            //  is the body's, not the toes': a foot lifted points its toes down and their way flat swings.)
            const glm::vec3 pa(model_[size_t(a)][3]), pb(model_[size_t(b)][3]);
            const glm::vec3 knee_pole = (pb - pa) + glm::vec3(0.0f, 0.0f, -0.06f);
            glm::vec3 held = foot[s] + delta * go + place;
            if (steps > 0.0f) held = glm::mix(held, foot[s] + step_by[s] + carried * glm::smoothstep(0.18f, 0.55f, glm::length(glm::vec2(carried.x, carried.z))), steps);
            if (in.action_feet_up && in.action_warp_full) held.y = foot[s].y + delta.y;      // (a stool: the feet up with the hips, on its ring - action_feet_up)
            fit_limb(a, b, c, glm::mix(foot[s] + delta, held, pin), &knee_pole);
            rt.local_to_model(*ctx_, pose_, model_);
        }
    }
    dbg_.mode = "action";
    dbg_.clip = in.action_clip;
    dbg_.clip_time = t;
}

float CharacterAnimator::walk_phase(ClipId clip, bool mirror, float fallback, float rate, float dt) const {
    // Re-enter only once. The caller integrates subsequent ticks, including wraps.
    if (!motion_.feet_valid || rate<=0.f || clip<0 || (last_mode_==2 &&
        action_clip_==clip && action_mirror_==mirror)) return fallback;
    for (const auto& cycle:set_.walks)
        if (cycle.clip==clip) return cycle.entry(motion_.feet,motion_.feet_speed,mirror,rate,dt);
    return fallback;
}

// An action clip's travel from its first frame to `t` (for whoever places the model: how far
// it goes, and how far it turns).
Transform CharacterAnimator::action_root(ClipId clip, float t) const {
    return set_.runtime->root_motion(*ctx_, clip, 0.0f, t);
}

void CharacterAnimator::lower_body(
const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float yaw_rate, float ground_dist) {
    terrain_ = {};

    const IAnimationRuntime& rt = *set_.runtime;
    const MotionDatabase& db = set_.db;
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const bool airborne = !in.grounded && !in.swimming;
    const glm::vec2 wish(in.desired_velocity.x, in.desired_velocity.z);
    // THE STRAFE SET (2026-12-13, agent "strafe"; anim/offline/strafe_set.h, docs/animation/locomotion_data.md): a rifle aimed,
    // standing, the set in the database - while the body moves, only its clips (8 directions: the diagonal snap below is to
    // eighths and there is no run on turned legs) at the set's own paces; else never them. Not faster than 1.4 times the set's
    // fastest pace (the game caps aiming at 1.8 m/s; an aiming NPC that runs, or a caller that leaves `aiming` at its default
    // true, runs on the plain set - a walk played at 3x is no run).
    constexpr float kStrafeSetMaxPace = 1.4f;
    const float strafe_top = std::max({ db.strafe_cruise(0), db.strafe_cruise(1), db.strafe_cruise(2) });
    const bool strafing = db.has_tag(kTagStrafe) && in.aiming && in.held == HeldItem::Rifle && in.crouch < 0.5f && !in.swimming &&
                          !(speed < 0.25f && glm::length(wish) < 0.1f) &&
                          std::max(speed, glm::length(wish)) < kStrafeSetMaxPace * strafe_top;
    // Game speeds are mapped onto what the capture sustains in the direction of travel (its
    // back-pedal is slower than its run): asking for more finds single fast moments, never a
    // whole step, and the search would jump back to that moment for ever.
    MatcherParams mp = tuning.matcher;
    {
        const float ang = std::atan2(v_local.x, v_local.y);                    // 0 = backward, pi = forward
        const float a = std::abs(snap_on_ ? snap_axis_ : ang);
        const int axis = a > 2.36f ? 0 : a > 0.79f ? 1 : 2;
        const float cruise = strafing && db.strafe_cruise(axis) > 0.0f ? db.strafe_cruise(axis) : db.cruise_speed(in.crouch > 0.5f, axis);
        if (cruise > 0.0f) {
            mp.run_speed = cruise;
            // (2026-12-01: the game's paces are a human's now - asked for 1:1 up to 90 % of what the
            //  capture sustains, eased toward it above. Was 0.6 x: at 8 / 12 m/s everything had to be squeezed.)
            mp.walk_speed = 0.9f * cruise;
        }
    }
    const float k = speed > 1e-3f ? capture_speed(speed, mp) / speed : 1.0f;

    AirborneInput ai;
    ai.dt = dt;
    ai.airborne = airborne && tuning.airborne_pose_strength > 0.0f;
    ai.vertical_speed = in.velocity.y;
    ai.ground_distance = ground_dist;
    ai.gravity = in.gravity;
    ai.velocity = v_local;
    ai.wants_move = in.wants_jump || glm::length(wish) > 1.0f;
    const AirborneOutput ao = update_airborne(db, air_, ai, tuning.air, k);
    dbg_.air_phase = air_.phase;
    dbg_.time_to_contact = air_.time_to_contact;
    dbg_.flights = air_.flights;

    const bool outside = in.player_motion && !in.first_person && !in.base_override && tuning.jump_pose > 0.0f;
    jump::update(jump_, in.grounded || in.swimming, outside && !in.swimming && in.dying <= 0.0f && !in.teleported, in.position.y, in.velocity.y, speed, air_.time_to_contact, dt);

    bool switched = false;
    if (ao.landed) {
        // The pelvis gives under the landing: a visual dip only, the controller is not slowed.
        float peak = std::min(ao.impact * tuning.land_dip, tuning.max_land_dip);
        if (outside) peak = glm::mix(peak, std::min(ao.impact * jump::kLandDip, jump::kLandMost), tuning.jump_pose * (1.0f - smooth01((speed - 0.6f) / 2.6f)));
        const float y = 4.0f * 0.69314718f / kDipHalflife * 0.5f;
        dip_v_ += peak * y * 2.7182818f;
        if (in.first_person && fp_init_) fp_land_v_ -= std::min(ao.impact * .11f, 2.f);
        dbg_.impact = ao.impact;
    }
    if (ao.active) {
        switched = ao.started;
        match_.frame = ao.frame;
        match_.frac = ao.frac;
        match_.mirrored = ao.mirrored;
        cur_ = matcher_output(db, match_);
        stand_hips_ = ao.stand_hips;
        dbg_.mode = air_.phase == AirPhase::Land ? "land" : "air";
    } else {
        TrajectoryInput ti;
        ti.velocity = glm::vec2(in.velocity.x, in.velocity.z);
        ti.desired_velocity = wish;
        ti.facing_yaw = in.facing_yaw;
        ti.yaw_rate = yaw_rate;
        ti.grounded = !airborne;
        if (in.pace) {      // (anim/pace_sync.h: the drawn body's human pace, not the capsule's)
            ti.pace = true;
            ti.velocity = glm::vec2(in.pace_vel.x, in.pace_vel.z);
            ti.pace_acc = glm::vec2(in.pace_acc.x, in.pace_acc.z);
            ti.pace_y_start = pace_y(in.pace_start_time);
            ti.pace_y_stop = pace_y(in.pace_stop_time);
            ti.pace_turn_rate = in.pace_turn_rate;
        }
        ti.slow_push = tuning.predict_slow_push;
        ti.face_travel = in.face_travel;
        ti.face_halflife = in.face_halflife;
        ti.view_yaw_rate = in.view_yaw_rate;
        const float hz[MotionSchema::kHorizons] = { db.horizon(0), db.horizon(1), db.horizon(2) };
        MatcherInput mi;
        mi.traj = in.has_future ? in.future : predict_trajectory(ti, tuning.move, hz);      // (the caller's way ahead: anim/future_path.h)
        mi.velocity = v_local;
        if (speed<.35f && std::abs(shift_)>.01f && in.grounded)
            mi.start_support=shift_>0.f ? 1 : 0;
        // Diagonals: the capture has forward, sideways and backward takes and nothing in between.
        // A request in between is turned onto the nearest of those for the search; the orientation
        // warp then turns the legs back to the way the character really goes. The direction in use
        // is kept until the request is well past the middle (W+D is exactly the middle).
        if (tuning.orient_warp && speed > 1.0f) {
            const float kQuarter = 1.57079633f;
            const float ang = std::atan2(v_local.x, v_local.y);
            const float step = strafing ? 0.5f * kQuarter : kQuarter;      // (the strafe set: eighths, kept to 27.5 degrees past the middle)
            float axis = std::round(ang / step) * step;
            if (snap_on_ && std::abs(wrap_angle(ang - snap_axis_)) < (strafing ? 0.48f : 0.96f)) axis = snap_axis_;       // 55 degrees
            // A fast sidestep is not something legs do: the capture's sidestep is 1.4 m/s, and at
            // 8 the feet would have to cross four times a second, a stride each. At speed the
            // character runs instead, on legs turned the way it goes, the torso twisted back
            // onto the aim (forward when it goes sideways or ahead, backward otherwise).
            strafe_run_ = !strafing && in.crouch < 0.5f && speed > (strafe_run_ ? tuning.strafe_run_speed - 1.0f : tuning.strafe_run_speed);
            if (strafe_run_ && std::abs(std::abs(axis) - kQuarter) < 0.1f) axis = std::abs(ang) > kQuarter - 0.09f ? 2.0f * kQuarter : 0.0f;
            snap_axis_ = axis;
            snap_on_ = true;
            const float w = wrap_angle(ang - axis), c = std::cos(-w), sn = std::sin(-w);
            auto turn = [&](glm::vec2 v) { return glm::vec2(v.x * c + v.y * sn, -v.x * sn + v.y * c); };
            mi.velocity = turn(mi.velocity);
            mi.traj.vel_end = turn(mi.traj.vel_end);
            for (int h = 0; h < MotionSchema::kHorizons; ++h) mi.traj.pos[h] = turn(mi.traj.pos[h]);
        } else {
            snap_on_ = false;
            strafe_run_ = false;
        }
        mi.require_tags = in.crouch > 0.5f ? uint32_t(kTagCrouch) : uint32_t(kTagLocomotion);
        // Standing still with no input is the idle, nothing else: a walk frozen in mid-step is not standing.
        if (speed < 0.25f && glm::length(wish) < 0.1f && !in.swimming) mi.require_tags |= kTagIdle;
        // And the other way: who walks gets a walk (2027-01-02: at half a metre a second the idle came nearest, and its feet shuffled along under him, the knees snapping 3.6 cm).
        else if (speed > 0.3f && glm::length(wish) > 0.3f && !in.swimming && !strafing) mi.exclude_tags |= kTagIdle;
        if (speed > 0.2f && speed < 2.5f && !strafing && !in.swimming && -v_local.y > 0.9f * speed && glm::dot(wish, glm::vec2(in.velocity.x, in.velocity.z)) >= 0.0f) mi.exclude_tags |= kTagAside;
        // (2026-12-11) LaFAN1's aimed takes (a rifle up in both hands) only for a character aiming a long gun.
        if (!(in.aiming && in.held == HeldItem::Rifle)) mi.exclude_tags |= kTagArmed;
        if (strafing) mi.require_tags |= kTagStrafe;      // (THE STRAFE SET, above)
        else mi.exclude_tags |= kTagStrafe;
        // Sprint starts match the short path out of idle even for a walk.
        // Use the requested pace during acceleration and actual pace while braking.
        if (std::max(speed, glm::length(wish)) < 5.0f) mi.exclude_tags |= kTagSprint;
        mi.rate = rate_;
        mi.force_search = ao.finished;
        if (in.lod == 1) { mp.search_interval *= 3.0f; mp.change_interval *= 3.0f; }
        else if (in.lod >= 2) { mp.search_interval = 0.5f; mp.change_interval = 0.25f; }
        // THE PLANT PIVOT OF A TURN ABOUT (2026-12-12, "gait4"; AnimTuning::turn_pivot_time): the way the body goes turns more than
        // turn_pivot_angle from the way it faces at a pace - a reversal. The search is held off for turn_pivot_time (it thrashed
        // there: the path-only fallback jumped every 0.05 - 0.1 s, each jump a blend of 5 - 7 and the held feet let go), the
        // planted foot is held as a pivot (feet(): pivot_turn_), the body turns over it, and the search re-enters after it.
        {
            const float travel = speed > 0.3f ? std::abs(std::atan2(v_local.x, -v_local.y)) : 0.0f;      // (0: ahead, pi: behind)
            const float wish_l = glm::length(wish);
            const glm::vec2 wl = wish_l > 0.1f ? world_to_facing(wish, in.facing_yaw) / wish_l : glm::vec2(0.0f);
            const float wish_off = wish_l > 0.1f ? std::abs(std::atan2(wl.x, -wl.y)) : 0.0f;
            pivot_turn_ = std::max(0.0f, pivot_turn_ - dt);
            pivot_cool_ = std::max(0.0f, pivot_cool_ - dt);
            // (2026-12-12, "gait5") flat ground only, and never under MotionBricks: on the stairs a pivot held a foot on one
            // tread while the body went on to the next, and let go of it there (the stairs' pop 18 -> 34 cm)
            bool flat = in.base_override == nullptr;
            if (flat && in.ground_height) {
                const float h0 = in.ground_height(in.ground_user, in.position.x, in.position.z);
                // Reuse the four level checks for a directional slope estimate.
                const bool profile = tuning.balance_walk && !in.first_person && in.lod==0 && speed>.3f;
                const glm::vec2 direction = glm::vec2(in.velocity.x,in.velocity.z)/std::max(.3f,speed);
                float ahead=0.f, behind=0.f;
                for (glm::vec2 axis : {glm::vec2(1,0),glm::vec2(-1,0),glm::vec2(0,1),glm::vec2(0,-1)}) {
                    if (!flat && !profile) break;
                    const float h=in.ground_height(in.ground_user,in.position.x+.6f*axis.x,in.position.z+.6f*axis.y)-h0;
                    flat = flat && std::abs(h)<tuning.turn_pivot_flat;
                    const float d=glm::dot(direction,axis);
                    ahead+=h*std::max(0.f,d);
                    behind+=h*std::max(0.f,-d);
                }
                if (profile && !flat) terrain_=ground_profile(ahead,behind);
            }
            if (!flat) pivot_turn_ = 0.0f;
            level_ = flat;      // (also feet(): the run's stance width, on level ground only - gait6)
            // (2026-12-12, "gait5") a reversal, not a start: the way the body went a moment ago (its velocity, eased over 0.3 s)
            // at a pace, and the way it goes or is asked to go now more than turn_pivot_angle from it. A start from rest the
            // other way (the back-pedal's: the body turns round as it sets off) pivoted, and slid 0.9 -> 2.7 cm/s
            const glm::vec2 vw(in.velocity.x, in.velocity.z);
            if (glm::length(vw) > 15.0f) pivot_lag_v_ = glm::vec2(0.0f);      // (a teleport, not a pace: the lab puts the body at each spot)
            else pivot_lag_v_ += (vw - pivot_lag_v_) * (1.0f - std::exp(-dt / 0.3f));
            bool reversal = false;
            // (still going the old way; turn_pivot_setoff also takes a stop, a turn in place and a set-off the other way - in the lab
            //  the ramp's turn at its end 19.2 -> 4.7 cm/s, but the stairs' top landing 4.3 -> 6.1 cm/s and pop 18 -> 24 cm: off)
            if (glm::length(pivot_lag_v_) > tuning.turn_pivot_speed && (tuning.turn_pivot_setoff || glm::dot(vw, pivot_lag_v_) > 0.0f)) {
                const glm::vec2 now_dir = wish_l > 0.1f ? wish : vw;
                if (glm::length(now_dir) > 1e-3f)
                    reversal = std::acos(std::clamp(glm::dot(glm::normalize(now_dir), glm::normalize(pivot_lag_v_)), -1.0f, 1.0f)) > tuning.turn_pivot_angle;
            }
            if (tuning.turn_pivot_time > 0.0f && flat && reversal && (tuning.turn_pivot_air || cur_.contact[0] || cur_.contact[1]) && in.face_travel && pivot_turn_ <= 0.0f && pivot_cool_ <= 0.0f && !airborne && in.crouch < 0.5f &&
                speed > tuning.turn_pivot_speed && std::max(travel, wish_off) > tuning.turn_pivot_angle) {
                pivot_turn_ = tuning.turn_pivot_time;
                pivot_cool_ = tuning.turn_pivot_time + 0.4f;
            }
            if (pivot_turn_ > 0.0f) {
                match_.since_search = 0.0f;
                mi.force_search = false;
                if (pivot_turn_ <= dt) match_.since_search = 1e9f;      // (the last frame of it: the search re-enters)
            }
            dbg_.pivot = pivot_turn_ > 0.0f;
        }
        const double s0 = now_ms();
        cur_ = update_matcher(db, match_, mi, mp, dt);
        if (cur_.searched) dbg_.search_ms = float(now_ms() - s0);
        switched = cur_.switched || ao.finished;
        // DISTANCE-MATCHED STOPS (2026-12-12, "gait4"; AnimTuning::stop_match): the keys let go, the stop the clip playing has
        // ahead is played by the way left, not by the clock - the frame whose remaining travel to its standstill is the
        // controller's remaining travel to its own (its friction, stepped as game/player.cpp steps it). The feet then cover the
        // ground the body covers, and stand where it stands; no search jumps out of it on the way.
        dbg_.stop_match = false;
        if (tuning.stop_match && !in.swimming && in.grounded && glm::length(wish) < 0.1f && speed > 0.2f && in.lod <= 1 && match_.frame >= 0) {
            // the controller's way to a standstill (game m/s; the capture's scale k is 1 at these paces)
            float left = 0.0f;
            {
                glm::vec3 v(speed, 0.0f, 0.0f);
                const float h = 1.0f / 120.0f;
                for (int i = 0; i < 480 && glm::length(v) > 0.05f; ++i) {
                    v = physics::apply_friction(v, tuning.move.ground_friction, tuning.move.stop_speed, h, 0.05f);
                    left += glm::length(v) * h;
                }
            }
            // the clip's way from each frame on to where its root speed falls under stop_speed_end
            const MotionRange& r = db.range_of(uint32_t(match_.frame));
            const int end = int(r.first + r.count) - 2;
            int stop_at = -1;
            for (int f = match_.frame; f <= end; ++f) {
                const MotionFrameInfo& fi = db.info(uint32_t(f));
                if (std::sqrt(fi.root_vel_x * fi.root_vel_x + fi.root_vel_z * fi.root_vel_z) < tuning.stop_match_end) { stop_at = f; break; }
            }
            const float inv = 1.0f / db.sample_rate();
            float total = 0.0f;                          // (the clip's way to its standstill from where it plays)
            for (int f = match_.frame; f < stop_at; ++f) {
                const MotionFrameInfo& fi = db.info(uint32_t(f));
                total += std::sqrt(fi.root_vel_x * fi.root_vel_x + fi.root_vel_z * fi.root_vel_z) * inv;
            }
            // (only a stop near enough to be this one: a clip that walks on for strides first is left to the search - skipping
            //  ahead to its stop would be a jump no blend hides)
            if (stop_at > match_.frame && total <= left + tuning.stop_match_reach) {
                // walk back from the standstill until the clip's way left reaches the controller's
                float acc = 0.0f;
                int g = stop_at;
                while (g > match_.frame) {
                    const MotionFrameInfo& fi = db.info(uint32_t(g - 1));
                    const float step = std::sqrt(fi.root_vel_x * fi.root_vel_x + fi.root_vel_z * fi.root_vel_z) * inv;
                    if (acc + step > left) break;
                    acc += step;
                    --g;
                }
                // (the clip had more way left than the body: on to the frame with as much left; never back)
                if (g > match_.frame) {
                    if (g > match_.frame + 2) switched = true;      // (more than a frame or two ahead: a jump, blended)
                    match_.frame = g; match_.frac = 0.0f;
                }
                match_.since_search = 0.0f;              // (no search out of the stop)
                cur_ = matcher_output(db, match_);
                dbg_.stop_match = true;
            }
        }
        dbg_.traj = mi.traj;
        dbg_.mode = in.swimming ? "swim" : "ground";
    }
    dbg_.clip = cur_.clip;
    dbg_.clip_time = cur_.time;
    dbg_.mirrored = cur_.mirrored;
    dbg_.match = match_.last_match;
    dbg_.current_cost = match_.last_current_cost;
    dbg_.fallback = match_.last_fallback;
    dbg_.searches = match_.searches;
    dbg_.switches = match_.switches;
    dbg_.contact[0] = cur_.contact[0];
    dbg_.contact[1] = cur_.contact[1];
    if (cur_.clip < 0) { rt.rest_pose(pose_); motion_={}; return; }

    const int hips = rt.rig()[Role::Hips];
    const bool jump_clip = match_.frame >= 0 && (db.range_of(uint32_t(match_.frame)).tags & kTagJump) != 0;
    // (the swing of each step that the root took with it is the walker's own: back on the hips, motion_db.h StepSway. Not under a gun held on
    //  the target or behind his own eyes.)
    const float swing = in.first_person || in.swimming || jump_clip ? 0.0f : tuning.step_sway * (1.0f - smooth01(aim_w_)) * (in.grounded ? 1.0f : 0.0f) * (1.0f - 0.35f * smooth01((speed - 1.35f) / 0.6f)) * (1.0f - smooth01((speed - 4.8f) / 0.8f));      // (quicker, people sway less; none given back to a sprint: on a slope across it slid the feet)
    swung_ = swing * cur_.sway_x;
    auto prepare = [&](std::vector<Transform>& p, const MatcherOutput& at) {
        if (cur_.mirrored) mirror_pose(rt.rig(), p, scratch_);
        p[0] = Transform{};                                     // the controller owns where the character is and faces
        if (swing > 0.0f) {
            const glm::quat q = quat_yaw(-swing * at.sway_yaw);      // (+ right)
            Transform& h = p[size_t(hips)];
            h.t = q * h.t + glm::vec3(swing * at.sway_x, 0.0f, 0.0f);
            h.r = glm::normalize(q * h.r);
        }
        // In a captured jump the performer really leaves the ground. The controller already
        // carries the body through the flight, so the capture's own rise is taken out: the hips
        // stay at standing height and keep half of the dip of the push-off and the landing.
        if (jump_clip) p[size_t(hips)].t.y = set_.stand_hips + 0.5f * std::min(p[size_t(hips)].t.y - stand_hips_, 0.0f);
    };
    if (in.share_sample && in.lod==2 && !jump_clip && !switched && set_.distant)
        dbg_.shared_sample=set_.distant->sample(rt,*ctx_,cur_.clip,cur_.time,src_);
    else rt.sample(*ctx_, 0, cur_.clip, cur_.time, src_);
    prepare(src_, cur_);
    const bool interrupted=last_mode_>=1;
    const bool from_warp = last_mode_ == 2 && warp_had_;
    if (frame_jump_) switched = true;
    if (interrupted) {
        switched = source_cut_ = true;
        // A slow conversation blend must not hold back the first stride.
        const bool moving=motion_.loop || (in.pedestrian_motion && (speed>.25f || glm::length(wish)>.25f));
        calm_blend_ = last_mode_==2 && in.life_on_clip && !moving ? 1.5f : 0.f;
        last_mode_ = 0;
        action_clip_ = kNoClip;
    }
    if (switched && started_) {
        const float h = 1.0f / db.sample_rate();
        if (ao.active) inert_.transition(src_, src_, 0.0f);     // (a scrubbed flight has no pace of its own)
        else {
            rt.sample(*ctx_, 1, cur_.clip, cur_.time + h, next_);
            MatcherState then;
            then.frame = match_.frame < 0 ? -1 : std::min(match_.frame + 1, int(db.range_of(uint32_t(match_.frame)).first + db.range_of(uint32_t(match_.frame)).count) - 1);
            then.frac = match_.frac; then.mirrored = match_.mirrored;
            prepare(next_, matcher_output(db, then));
            inert_.transition(src_, next_, h / std::max(rate_, 0.1f), dt);
        }
        if (interrupted && !in.teleported && in.held==HeldItem::None) {
            const auto& rig=rt.rig();
            inert_.release_arm(rig[Role::LeftArm],rig[Role::LeftForeArm],rig[Role::LeftHand]);
            inert_.release_arm(rig[Role::RightArm],rig[Role::RightForeArm],rig[Role::RightHand]);
        }
        // (the hips' warp of the action before was over the pose that was shown: carried too)
        if (from_warp && hips >= 0) inert_.add_offset(size_t(hips), glm::inverse(src_[0].r) * warp_last_);
    }
    if (from_warp) { warp_had_ = false; warp_carry_ = glm::vec3(0.0f); }
    // The crouched take contributes part of the bend. Its procedural complement
    // follows the same spring through the cut, including a reversal halfway down.
    const float crouched = match_.frame >= 0 && (db.range_of(uint32_t(match_.frame)).tags & kTagCrouch) ? 1.f : 0.f;
    if (!started_ || in.teleported) {
        crouch_capture_ = crouched;
        crouch_capture_v_ = 0.f;
    } else {
        spring_to(crouch_capture_,crouch_capture_v_,crouched,tuning.inertial_halflife,dt);
    }
    // Give planted walking turns longer to settle. At a run that extra
    // delay pulls the trailing foot behind the capsule during reversals.
    const float turn = in.face_travel && in.grounded && !in.swimming && !in.pace && level_ &&
                       glm::length(wish) > .65f && glm::length(wish) < 2.5f
        ? smooth01((std::abs(in.view_yaw_rate)-4.f)/1.5f) * smooth01((speed-.65f)/.5f)
          * (1.f-smooth01((speed-2.f)/.65f)) : 0.f;
    const float blend = tuning.inertial_halflife * (1.f+.30f*turn);
    inert_.apply(src_, dt, calm_blend_ > 0.0f ? std::max(blend, 0.3f) : blend, pose_);
    calm_blend_ = std::max(0.0f, calm_blend_ - dt);
    started_ = true;

    // A personal walk follows the matched feet. Fade it through an arrival
    // or acceleration, but never carry it into somebody else's pose or IK.
    if (in.walk_style!=WalkStyle::Natural || motion_.walk!=WalkStyle::Natural) {
        const bool available = in.lod<=1 && tuning.foot_ik && tuning.stride_warp &&
            in.grounded && !in.first_person && !in.swimming && !in.aiming && !in.base_override &&
            in.held==HeldItem::None && in.crouch<.25f && in.dying<=0.f &&
            in.traffic.weight<=0.f && in.injury.weight<=0.f && in.fall_take<0 &&
            in.traversal.move==game::Traverse::None && !ao.active;
        if (available && in.walk_style!=WalkStyle::Natural) motion_.walk=in.walk_style;
        const float target = in.walk_style==WalkStyle::Natural ? 0.f :
            smooth01((-v_local.y-.27f)/.66f) * (1.f-smooth01((speed-1.6f)/.72f)) *
            (1.f-smooth01((std::abs(yaw_rate_)-.75f)/1.9f)) *
            (in.stop_in<0.f ? 1.f : smooth01(in.stop_in/.7f));
        motion_.weight+=(target-motion_.weight)*(1.f-std::exp(-dt/.105f));
        if (!available || (target==0.f && motion_.weight<.001f)) {
            motion_.walk=WalkStyle::Natural;
            motion_.weight=motion_.support=motion_.support_v=0.f;
        } else {
            const float support=float(cur_.contact[1])-float(cur_.contact[0]);
            spring_to(motion_.support,motion_.support_v,support,.065f,dt);
        }
    }

    // ---- how the capture is fitted to the real speed and direction ----
    const float as = glm::length(cur_.root_vel);
    float rate_t = 1.0f, stride_t = 1.0f, warp_t = 0.0f;
    if (!ao.active && speed > 0.3f && as > 0.3f) {
        rate_t = std::clamp(speed / as, tuning.min_rate, tuning.max_rate);
        if (motion_.walk!=WalkStyle::Natural)
            rate_t=std::clamp(rate_t*glm::mix(1.f,walk_profile(motion_.walk).cadence,motion_.weight),
                              tuning.min_rate,tuning.max_rate);
        // Divide the remaining approach between two shorter steps. Preserve
        // horizontal speed by changing cadence and stride together.
        if (in.has_future && speed>.45f && speed<3.f && in.grounded) {
            const float stop=in.stop_in<0.f ? 0.f : smooth01((.8f-in.stop_in)/.55f);
            const float bend=glm::dot(v_local,in.future.vel_end)/std::max(.1f,speed*glm::length(in.future.vel_end));
            const float cut=smooth01((-bend-.3f)/.5f);
            rate_t=std::min(tuning.max_rate,rate_t*(1.f+.16f*stop+.20f*cut));
        }
        // (a take that hardly travels is not striding: stretched to a run's length - 4 times, through a turn about - its little
        //  steps threw the feet a metre out and back)
        const float longest = glm::mix(std::min(tuning.slow_clip_stride, tuning.max_stride), tuning.max_stride, smooth01((as - 0.9f) / 1.1f));
        stride_t = std::clamp(speed / (as * rate_t), tuning.min_stride, longest);
        // After release the matcher can already be in the catch step
        // while the controller is still coasting at a run. Scaling that
        // slow footfall by the remaining speed stretches both legs apart.
        // Ease to a short final step using the normal stride filter below.
        if (in.player_motion && in.grounded && glm::dot(wish,wish)<.01f)
            stride_t=std::min(stride_t,1.16f);
        // (against the way the take goes without its steps' swing: followed, that turned the hips to and fro under the chest - 36 degrees of
        //  shoulders against pelvis where people have 18)
        const glm::vec2 way = glm::mix(cur_.root_vel, cur_.way, swing);
        warp_t = std::clamp(wrap_angle(std::atan2(v_local.x, v_local.y) - std::atan2(way.x, way.y)),
                            -tuning.max_orient_warp, tuning.max_orient_warp);
        // (which way a take travels says nothing while it hardly does - the middle of a pivot, where the direction swings right
        //  round in three frames and took the hips with it: what was asked before stays, and gives way to the straight)
        if (speed > 1.0f) warp_t = glm::mix(warp_want_ * std::exp(-dt * 3.0f), warp_t, smooth01((as / speed - 0.12f) / 0.25f));
    }
    warp_want_ = warp_t;
    // (stopping, the stride and rate come back to the capture's at once: easing them out under feet that
    //  already stand moved those feet over the ground - 0.2 - 0.7 m/s after a stop, 2026-12-01)
    const float e = 1.0f - std::exp(-dt * (speed < 0.5f && glm::length(wish) < 0.1f ? 30.0f : 10.0f));      // (stopping only: a start is as it was)
    rate_ += (rate_t - rate_) * e;
    stride_ += ((tuning.stride_warp ? stride_t : 1.0f) - stride_) * e;
    const float warp_was = hips_warp_;
    spring_to_limited(warp_, warp_v_, tuning.orient_warp ? warp_t : 0.0f, tuning.warp_halflife, tuning.warp_max_rate, 400.0f, dt);
    if (std::abs(warp_) > tuning.max_orient_warp) { warp_ = std::copysign(tuning.max_orient_warp, warp_); warp_v_ = 0.0f; }
    // (2026-12-02) The hips and legs take the warp up to max_hips_warp; what is beyond it the FEET take
    // (feet(): their offsets from the hips turned by foot_warp_, so they step along the way the body really
    // goes - a crossover - while the hips stay within a human twist of the chest; was: the legs turned 83
    // degrees under a chest kept on the aim)
    hips_warp_ = std::clamp(warp_, -tuning.max_hips_warp, tuning.max_hips_warp);
    foot_warp_ = warp_ - hips_warp_;
    warp_rate_ = dt > 1e-4f ? (hips_warp_ - warp_was) / dt : 0.0f;
    dbg_.rate = rate_;
    dbg_.stride = stride_;
    dbg_.warp = warp_;
    dbg_.anim_speed = as;
}

// Shared by motion matching and the dedicated pedestrian walk loops.
void CharacterAnimator::pedestrian_layer(const CharacterAnimationInput& in, float dt) {
    balance_.pedestrian(in.pass_side,in.give_way,dt);
    const float squeeze=balance_.squeeze;
    spring_to(bump_,bump_v_,std::clamp(in.bump,-1.f,1.f),.044f,dt);
    queue_+=(in.queue-queue_)*(1.f-std::exp(-dt*8.f));
    for (int side=0;side<2;++side)
        wall_[side]+=(in.wall[side]-wall_[side])*(1.f-std::exp(-dt*13.f));
    if (std::abs(squeeze)+balance_.settle+std::abs(bump_)+queue_+wall_[0]+wall_[1]<=1e-4f) return;
    const Rig& rig=set_.runtime->rig();
    auto turn=[&](Role role,glm::quat q) {
        if (rig[role]>=0) rotate_in_model(rig[role],q);
    };
    // Draw the near shoulder back while the head keeps its bearing.
    turn(Role::Spine,glm::angleAxis(.038f*squeeze,glm::vec3(0,0,1)));
    turn(Role::Spine1,quat_yaw(-.065f*squeeze)*rot_x(-.030f*balance_.settle));
    turn(Role::Spine2,quat_yaw(-.085f*squeeze));
    turn(Role::Neck,quat_yaw(.095f*squeeze));
    const float weight=queue_*std::sin(time_*2.2f+float(in.variation%13));
    turn(Role::Spine,glm::angleAxis(.025f*weight,glm::vec3(0,0,1)));
    for (int side=0;side<2;++side) {
        const float sign=side ? 1.f : -1.f;
        const float close=std::max(0.f,sign*squeeze);
        const float hit=std::max(0.f,sign*bump_);
        turn(side ? Role::RightShoulder : Role::LeftShoulder,
             quat_yaw(-sign*(.14f*close+.22f*hit))*rot_x(-.08f*hit));
        if (in.hold_hands & (1<<side)) continue;
        const float narrow=std::max(wall_[side],.45f*close);
        if (narrow<=.001f) continue;
        const auto arm=side ? Role::RightArm : Role::LeftArm;
        const auto hand=side ? Role::RightHand : Role::LeftHand;
        if (rig[hand]<0 || rig[arm]<0) continue;
        const glm::vec3 d=glm::vec3(model_[rig[hand]][3]-model_[rig[arm]][3]);
        if (d.y<-.12f) turn(arm,rot_x(.55f*narrow*std::atan2(d.z,-d.y)) *
            glm::angleAxis(-sign*.09f*narrow,glm::vec3(0,0,1)));
    }
}

// What the turn he is in, and the one that is coming, asks him to lean: a / g, radians, + to his right.
// (from the acceleration as it is this moment: the smoothed one the feet go by is a tenth of a second old, and he leaned after the turn)
float CharacterAnimator::walker_bank(const CharacterAnimationInput& in, float speed) {
    float a = world_to_facing(glm::vec2(accel_now_.x, accel_now_.z), in.facing_yaw).x;
    dbg_.bank = bank_; dbg_.bank_now = dbg_.bank_ahead = a / 9.81f;
    if (in.has_future) {
        const float h0 = std::max(set_.db.ok() ? set_.db.horizon(0) : 1.0f / 3.0f, 0.05f), turn = std::atan2(in.future.dir[0].x, -in.future.dir[0].y);
        dbg_.bank_ahead = speed * turn / h0 / 9.81f;
        a = glm::mix(a, std::clamp(speed * turn / h0, -6.0f, 6.0f), std::clamp(tuning.turn_lean_mix, 0.0f, 1.0f));
    }
    return std::clamp(a / 9.81f, -tuning.bank_most, tuning.bank_most) * smooth01((speed - 0.25f) / 0.6f);
}

void CharacterAnimator::pelvis_and_warp(const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float, glm::vec2 a_local) {
    const Rig& rig = set_.runtime->rig();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const int hips = rig[Role::Hips];
    const bool airborne = !in.grounded && !in.swimming;

    const bool balance = tuning.balance_walk && !in.first_person && !in.swimming &&
        !airborne && !in.base_override && in.dying<=0.f && in.lod==0 && in.crouch<.5f;
    if (!balance || in.teleported || !started_) balance_ = {};
    if (balance) {
        const auto wish=world_to_facing(glm::vec2(in.desired_velocity.x,in.desired_velocity.z),in.facing_yaw);
        const float support=float(cur_.contact[1])-float(cur_.contact[0]);
        const float bank=std::clamp(lock_[1].ground-lock_[0].ground,-.18f,.18f);
        balance_.update(v_local,wish,a_local,terrain_,support,(1.f-smooth01(in.crouch*2.f))*(1.f-aim_w_),dt,bank);
    }

    // Crouch depth beyond what the capture has, and the dip of a landing.
    // (on the knee the hips are the knee's - kneel_layer -: what he was crouched by goes out as he goes down, and comes back as he gets up)
    // (walking so, more of it by the trunk and less by the knees: bent double, not squatting)
    float drop = std::max(in.stand_eye_height - in.eye_local.y, 0.0f) * glm::mix(.62f, tuning.posture_tp && !in.first_person ? glm::mix(.50f, .30f, smooth01((speed - 0.3f) / 0.8f)) : .50f, crouch_capture_);
    if (in.kneel && kneel_.u < 1.0f) drop = kneel_squat_;
    else if (in.kneel) drop = kneel_squat_ = 0.0f;
    else if (kneel_.u > 0.0f) drop = kneel_squat_ += (drop * (1.0f - smooth01(kneel_.u)) - kneel_squat_) * (1.0f - std::exp(-16.0f * dt));
    else kneel_squat_ = drop;
    decay_spring(dip_, dip_v_, kDipHalflife, dt);
    // (2026-12-01) The hips go down by bending the knees: feet() puts the feet back on the ground by
    // this much (pelvis_drop_). Never lower than a deep squat (hips 0.42 m up) - the legs cannot fold
    // further, and below that the feet had gone into the ground (the crawl: 0.5 m under it).
    // Let the knees take some weight in a stationary third-person pose.
    // Fade back to the captured leg motion as the first step starts.
    const float settle = balance && tuning.foot_ik && held_ == HeldItem::Rifle
        ? .010f * smooth01(aim_w_) * (1.f-smooth01(speed/1.2f)) *
          (1.f-smooth01(in.crouch*2.f)) * smooth01(equip_t_) * (1.f-reload_w_) : 0.f;
    const float total_drop = std::min(drop + settle + std::max(dip_, 0.0f), std::max(pose_[size_t(hips)].t.y - 0.42f, 0.0f));
    pelvis_drop_ = airborne ? 0.0f : total_drop;
    pose_[size_t(hips)].t.y -= total_drop;
    if (jump_.hips > 0.0f) { pose_[size_t(hips)].t.y -= jump_.hips * tuning.jump_pose; if (!airborne) pelvis_drop_ += jump_.hips * tuning.jump_pose; }      // (jump_pose.h)
    pose_[size_t(hips)].t.z += 0.10f * std::clamp(in.crouch, 0.0f, 1.0f);
    dbg_.pelvis_offset = -total_drop;
    if (in.dying > 0.0f) {
        const float d = std::clamp(in.dying, 0.0f, 1.0f);
        // (2026-12-04: by the knees, as a crouch's drop - feet() puts the feet back on the ground. The feet went
        //  down with the hips: a dying body stood up to 38 cm IN the ground, and the ragdoll that took the pose
        //  over kept its shins under the ground - ragdoll.cpp "THE CAUSE OF BODIES SINK")
        const float dd = std::min(0.38f * d * d, std::max(pose_[size_t(hips)].t.y - 0.42f, 0.0f));    // (slow to start, then it goes)
        pose_[size_t(hips)].t.y -= dd;
        if (!airborne) pelvis_drop_ += dd;
        pose_[size_t(hips)].t.z += 0.10f * d;
    }

    // Orientation warp: hips and legs turn to the way the character really goes; the spine
    // turns back in three steps so the chest stays on the aim.
    if (std::abs(hips_warp_) > 1e-4f) {
        const glm::quat w = quat_yaw(hips_warp_);
        pose_[size_t(hips)].t = glm::vec3((w * glm::vec3(pose_[size_t(hips)].t.x, 0.0f, pose_[size_t(hips)].t.z)).x, pose_[size_t(hips)].t.y,
                                          (w * glm::vec3(pose_[size_t(hips)].t.x, 0.0f, pose_[size_t(hips)].t.z)).z);
        rotate_in_model(hips, w);
        const glm::quat back = quat_yaw(-hips_warp_ / 3.0f);
        for (Role r : { Role::Spine, Role::Spine1, Role::Spine2 }) rotate_in_model(rig[r], back);
    }

    // Shift toward the supporting leg before the foot constraints run.
    // Split the lead across the spine so the shoulder line follows the cut.
    if (balance && !in.aiming && in.traversal.move==game::Traverse::None) {
        pedestrian_layer(in,dt);
        const float side=balance_.load.z-.035f*balance_.squeeze;
        // A widened running stance already offsets the feet. Adding a hip
        // shift as the runner slows into a pivot can break the plant.
        pose_[size_t(hips)].t.x+=tuning.support_shift*side*(1.f-smooth01((speed-1.6f)/.9f));
        rotate_in_model(rig[Role::Spine1],quat_yaw(.6f*balance_.turn));
        rotate_in_model(rig[Role::Spine2],quat_yaw(.4f*balance_.turn) *
                        glm::angleAxis(.42f*side,glm::vec3(0,0,1)));
    }

    // Lean: into acceleration (turning at speed included) and a little into the direction of
    // travel. Visual only; from the base of the spine up, so the feet stay where they are.
    // (seen from outside the trunk's lean with the pace comes from trunk_lean below, and the lean spring is put on
    //  AFTER the chest is brought over the feet - before, that step took 65 % of it straight out again)
    const bool tp = tuning.posture_tp && !in.first_person && !in.swimming;
    float roll_t = 0.0f, pitch_t = 0.0f, bank_t = 0.0f;
    const bool banks = tp && in.pedestrian_motion && !airborne && !in.aiming && in.held == HeldItem::None && in.injury.weight <= 0.0f;
    if (tuning.lean_strength > 0.0f && !in.swimming) {
        const float g = airborne ? 0.4f : 1.0f;
        roll_t = -(a_local.x * tuning.accel_lean + v_local.x * tuning.speed_lean) * g;
        if (in.has_future && !airborne && speed > 0.3f) {
            // THE TURN THAT IS COMING (2026-12-11): the sideways acceleration of the way ahead over its first horizon - speed x
            // the rate the facing turns there - leans the trunk in before the body turns (a person leans into a corner as
            // he enters it; leaning only on what the velocity does now came a step late and was 2 degrees at a walk)
            const float h0 = std::max(set_.db.ok() ? set_.db.horizon(0) : 1.0f / 3.0f, 0.05f);
            const float turn = std::atan2(in.future.dir[0].x, -in.future.dir[0].y);       // (+ right; the frame's forward is -z)
            const float a_ahead = std::clamp(speed * turn / h0, -6.0f, 6.0f);
            roll_t = glm::mix(roll_t, -a_ahead * tuning.turn_lean_ahead, std::clamp(tuning.turn_lean_mix, 0.0f, 1.0f));
        }
        bank_t = banks ? walker_bank(in, speed) : 0.0f;
        if (banks) roll_t = -tuning.bank_trunk * bank_t;
        pitch_t = (a_local.y * tuning.accel_lean + (tp ? 0.0f : v_local.y * tuning.speed_lean)) * g - balance_.load.y;
        roll_t -= balance_.load.z;
        roll_t = std::clamp(roll_t * tuning.lean_strength, -tuning.max_lean, tuning.max_lean);
        // (2026-12-13, "leanback": BACK - a stop's braking - at most max_lean_back: a person stopping keeps his weight over his
        //  feet; the full 12.6 degrees put on a stop frame that already leans back read as falling backwards)
        pitch_t = std::clamp(pitch_t * tuning.lean_strength, -tuning.max_lean, std::min(tuning.max_lean, tuning.max_lean_back));
    }
    if (in.swimming) pitch_t = -std::min(0.12f * speed, 0.7f);              // stretched out along the stroke
    spring_to(lean_roll_, lean_roll_v_, roll_t, 0.12f, dt);
    spring_to(bank_, bank_v_, bank_t, 0.06f, dt);
    spring_to(lean_pitch_, lean_pitch_v_, pitch_t, 0.12f, dt);
    auto put_lean = [&] {
        if (std::abs(lean_roll_) + std::abs(lean_pitch_) > 1e-4f)
            rotate_in_model(rig[Role::Spine], glm::angleAxis(lean_roll_, glm::vec3(0.0f, 0.0f, 1.0f)) * rot_x(lean_pitch_));
        if (std::abs(bank_) > 1e-4f) rotate_in_model(rig[Role::Neck], glm::angleAxis(0.55f * tuning.bank_trunk * bank_, glm::vec3(0.0f, 0.0f, 1.0f)));
    };
    if (!tp) put_lean();
    // The chest stays near its place over the feet. What is carried hangs in the view, which
    // does not lean: a captured run leans the torso far enough forward to put the shoulder on
    // the weapon's grip, and an arm with no room folds to nothing and flips. Most of the lean
    // is taken back out at the base of the spine (the hips and legs keep theirs).
    if (tuning.chest_keep < 1.0f && !in.swimming) {
        const IAnimationRuntime& rt = *set_.runtime;
        rt.local_to_model(*ctx_, pose_, model_, posture_init_ ? hips : 0);      // (the first picture after a clip: the clip's root is still in model_ - the turn came a picture later, at once, the head 12 cm back)
        const int base = rig[Role::Spine], neck = rig[Role::Neck];
        const SkeletonDef& sk = rt.skeleton();
        const glm::vec3 pn(model_[size_t(neck)][3]), pb(model_[size_t(base)][3]);
        const float h = std::max(pn.y - pb.y, 0.15f);
        const float ex = pn.x - sk.rest_pos[size_t(neck)].x - swung_;      // (not against the walk's own sway: the chest goes with the hips)
        const float ez = pn.z - (sk.rest_pos[size_t(neck)].z + 0.10f * std::clamp(in.crouch, 0.0f, 1.0f));
        const float k = (1.0f - std::clamp(tuning.chest_keep, 0.0f, 1.0f)) / h;
        float fwd_turn = std::clamp(-ez * k, -0.6f, 0.6f);
        if (tp) {
            // THE LEAN OF THE PACE (posture.h): the clip's trunk lean (base of the spine -> neck, + forward) eased
            // over 0.3 s, and that slow part moved onto trunk_lean_target - the takes lean 9 - 48 degrees at the
            // same pace; the step-to-step rocking on top of it stays the capture's. Moving, on the ground, not crouched.
            // (the trunk as seen: hips -> neck; turned at the base of the spine, which is above the hips - the
            //  turn is scaled up by how much longer the whole line is than the part above that joint)
            const glm::vec3 ph(model_[size_t(hips)][3]);
            const float L = std::atan2(-(pn.z - ph.z), std::max(pn.y - ph.y, 0.05f));
            const float gain = std::clamp(glm::length(pn - ph) / std::max(glm::length(pn - pb), 0.05f), 1.0f, 1.6f);
            if (!posture_init_) lean_lp_ = L;
            lean_lp_ += (L - lean_lp_) * (1.0f - std::exp(-dt / 0.3f));
            const float w = airborne ? 0.0f : smooth01((speed - 0.3f) / 0.9f) * (1.0f - smooth01((in.crouch - 0.1f) / 0.4f));
            // A cut from upright idle looks like a large forward rock until lean_lp_
            // catches up. Preserve small stride oscillations and ease larger ones
            // towards a six-degree allowance above the pace and acceleration lean.
            const float excess = std::max(0.0f, L - lean_lp_ - 0.05f);
            const float correction = excess * excess / (0.05f + excess);
            // INTO THE HILL (2026-12-23): uphill the weight goes over the front foot - 13 degrees at 45 - and down a bank a
            // little back. The player's body only; two looks at the ground along the way.
            float hill = 0.f;
            if (in.player_motion && !airborne && in.ground_height && in.lod == 0 && speed > .3f) {
                const glm::vec2 d = .6f * glm::vec2(in.velocity.x, in.velocity.z) / speed;
                const float a = in.ground_height(in.ground_user, in.position.x + d.x, in.position.z + d.y);
                const float b = in.ground_height(in.ground_user, in.position.x - d.x, in.position.z - d.y);
                if (std::isfinite(a) && std::isfinite(b) && std::abs(a - b) < 2.4f) hill = std::clamp((a - b) / 1.2f, -1.f, 1.f);
            }
            spring_to(hill_, hill_v_, hill, .16f, dt);
            const float into = hill_ > 0.f ? .23f * hill_ : .06f * hill_;
            const float want = (trunk_lean_target(tuning.trunk_lean, speed, -v_local.y) * (1.0f - 0.17f * smooth01(aim_w_)) + into - lean_lp_ - correction) * gain;
            fwd_turn = glm::mix(fwd_turn, std::clamp(-want, -0.8f, 0.8f), w);         // (rot_x(-a) leans forward by a)
            // CROUCHED the trunk goes forward over the knees (the chest brought over the feet held it bolt upright): less what the aim layer bends him by after this
            if (const float c = airborne ? 0.0f : smooth01(in.crouch) * (1.0f - smooth01(kneel_.u)); c > 0.0f) {
                const float bend = glm::mix(.55f, .25f, crouch_capture_) * std::clamp(in.crouch, 0.f, 1.f);
                const float lean = glm::mix(tuning.crouch_lean_still, tuning.crouch_lean, smooth01((speed - 0.2f) / 0.9f)) * (1.0f - 0.25f * smooth01(aim_w_)) + into;
                fwd_turn = glm::mix(fwd_turn, std::clamp(-(lean - bend - lean_lp_ - correction) * gain, -0.8f, 0.8f), c);
            }
            // (down onto the knee and up from it the chest goes forward over the front foot: he let himself fall back onto it)
            if (!airborne && kneel_.u > 0.0f && kneel_.u < 1.0f) fwd_turn -= 0.42f * 4.0f * kneel_.u * (1.0f - kneel_.u) * gain;
            // (jumping: over the knees as he pushes off and as they give on landing - jump_pose.h)
            if (in.player_motion && !in.base_override && tuning.jump_pose > 0.0f) fwd_turn -= tuning.jump_pose * (jump_.lean + 1.1f * std::max(dip_, 0.0f) * (1.0f - smooth01((speed - 0.6f) / 2.6f))) * gain;
        }
        rotate_in_model(base, glm::angleAxis(std::clamp(ex * k, -0.6f, 0.6f), glm::vec3(0.0f, 0.0f, 1.0f)) * rot_x(fwd_turn));
    }
    if (tp) put_lean();
    // The upper chest follows the planted step into a start or a cut.
    // Carry a little forward momentum into a stop as the knees take it.
    if (in.player_motion && !in.first_person && !in.base_override && in.grounded) {
        const glm::vec3 load=player_.load*(1.f-smooth01(aim_w_));
        const float pitch=-.048f*load.y-.043f*load.z;
        if (std::abs(pitch)+std::abs(load.x)>1e-4f) {
            rotate_in_model(rig[Role::Spine1],rot_x(pitch)*glm::angleAxis(-.042f*load.x,glm::vec3(0,0,1)));
            rotate_in_model(rig[Role::Spine2],quat_yaw(-.064f*load.x));
            if (rig[Role::Neck]>=0) rotate_in_model(rig[Role::Neck],rot_x(-.55f*pitch)*quat_yaw(.038f*load.x));
        }
    }

    // THE TRUNK NO FURTHER BACK THAN trunk_back_max (2026-12-13, agent "leanback"; the owner, third person: "often the character is
    // almost falling backwards"). Hips -> neck against the vertical, less the rest pose's own, in the body's frame: what leans
    // back past it is turned forward at the base of the spine (the legs keep theirs). The data had it - a generated sprint
    // stop 14 degrees back over feet behind the hips, a walk's stop frame 8 - and the stop's braking lean added up to 12.6.
    if (tuning.trunk_back_max >= 0.0f && !in.swimming && !airborne && in.dying <= 0.0f) {
        const IAnimationRuntime& rt = *set_.runtime;
        rt.local_to_model(*ctx_, pose_, model_, hips);
        const int base = rig[Role::Spine], neck = rig[Role::Neck];
        if (base >= 0 && neck >= 0) {
            const SkeletonDef& sk = rt.skeleton();
            const glm::vec3 pn(model_[size_t(neck)][3]), ph(model_[size_t(hips)][3]), pb(model_[size_t(base)][3]);
            const glm::vec3 r0 = sk.rest_pos[size_t(neck)] - sk.rest_pos[size_t(hips)];
            const float back = std::atan2(pn.z - ph.z, std::max(pn.y - ph.y, 0.05f)) - std::atan2(r0.z, std::max(r0.y, 0.05f));      // (+ back: the model's forward is -z)
            if (back > tuning.trunk_back_max) {
                const float gain = std::clamp(glm::length(pn - ph) / std::max(glm::length(pn - pb), 0.05f), 1.0f, 1.6f);
                rotate_in_model(base, rot_x(-std::min((back - tuning.trunk_back_max) * gain, 0.6f)));
            }
        }
    }
    dbg_.lean_roll = lean_roll_;

    dbg_.lean_pitch = lean_pitch_;

    // A long fall is not a still picture: the limbs keep working a little, more the longer it lasts.
    if (airborne && air_.air_time > 0.35f && tuning.air_sway > 0.0f) {
        const float a = tuning.air_sway * 0.10f * std::min((air_.air_time - 0.35f) * 0.8f, 1.0f);
        for (int side = 0; side < 2; ++side) {
            const float ph = side == 0 ? 0.0f : kPi;
            const int up = rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg], lo = rig[side == 0 ? Role::LeftLeg : Role::RightLeg];
            pose_[size_t(up)].r = glm::normalize(pose_[size_t(up)].r * rot_x(a * std::sin(time_ * 5.1f + ph)));
            pose_[size_t(lo)].r = glm::normalize(pose_[size_t(lo)].r * rot_x(a * 0.8f * (1.0f + std::sin(time_ * 4.3f + ph + 0.7f))));
        }
        rotate_in_model(rig[Role::Spine1], glm::angleAxis(a * 0.35f * std::sin(time_ * 3.1f), glm::vec3(0.0f, 0.0f, 1.0f)));
    }
}

// TURN IN PLACE. Standing, a turn of the facing (the view, the aim, an NPC's new heading) is first
// taken by the spine: the hips and legs stay as they face in the world (legs_yaw_, + right of the
// facing). Past turn_start, or a smaller twist held while the body is still, the hips turn after
// it at turn_rate (easing in the last quarter radian), and feet() steps each foot that falls
// behind its place. Moving, the motion matcher and the orientation warp have the legs again: the
// twist is let go within a tenth of a second.
void CharacterAnimator::turn_in_place(const CharacterAnimationInput& in, float speed) {
    const Rig& rig = set_.runtime->rig();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const glm::vec2 wish(in.desired_velocity.x, in.desired_velocity.z);
    const bool standing = tuning.turn_in_place && in.grounded && !in.swimming && speed < 0.6f &&
                          glm::length(wish) < 0.1f && in.dying <= 0.0f && air_.phase == AirPhase::Ground;
    if (std::abs(dyaw_) > 1e-4f || speed > 0.2f) still_t_ = 0.0f;
    else still_t_ += dt;
    if (!standing) {
        legs_turning_ = false;
        legs_yaw_ *= std::exp(-dt * 0.69314718f / 0.08f);
    } else {
        legs_yaw_ = wrap_angle(legs_yaw_ - dyaw_);
        const float a = std::abs(legs_yaw_);
        if (a > (in.turn_start >= 0.0f ? in.turn_start : tuning.turn_start) || (a > 0.15f && still_t_ > 0.5f)) legs_turning_ = true;
        if (legs_turning_ && support_pivot_<0) {
            // Prefer a locked leg with room for the knee to bend.
            auto reserve=[&](int side) {
                const int knee=rig[side ? Role::RightLeg : Role::LeftLeg];
                const int thigh=rig[side ? Role::RightUpLeg : Role::LeftUpLeg];
                const int foot=rig[side ? Role::RightFoot : Role::LeftFoot];
                auto pos=[&](int j){ return glm::vec3(model_[size_t(j)][3]); };
                const auto k=pos(knee), h=pos(thigh), f=pos(foot);
                return (lock_[side].on ? .3f : 0.f)+glm::distance(k,h)+glm::distance(k,f)
                    -glm::distance(h,f)-glm::length(lock_[side].off);
            };
            support_pivot_=reserve(1)>reserve(0) ? 1 : 0;
        }
        if (legs_turning_) {
            const float s = std::min(a, tuning.turn_rate * dt * std::clamp(a / 0.25f, 0.35f, 1.0f));
            legs_yaw_ -= std::copysign(s, legs_yaw_);
            if (std::abs(legs_yaw_) < 0.02f) legs_turning_ = false;
        }
        legs_yaw_ = std::clamp(legs_yaw_, -tuning.turn_max, tuning.turn_max);
    }
    if (!legs_turning_) support_pivot_=-1;
    if (std::abs(legs_yaw_) < 1e-4f) return;
    const int hips = rig[Role::Hips];
    const glm::quat q = quat_yaw(-legs_yaw_);
    const glm::vec3 h = q * glm::vec3(pose_[size_t(hips)].t.x, 0.0f, pose_[size_t(hips)].t.z);
    pose_[size_t(hips)].t.x = h.x;
    pose_[size_t(hips)].t.z = h.z;
    rotate_in_model(hips, q);
    const glm::quat back = quat_yaw(legs_yaw_ / 3.0f);
    for (Role r : { Role::Spine, Role::Spine1, Role::Spine2 }) rotate_in_model(rig[r], back);
}

float CharacterAnimator::rnd() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return float(rng_ & 0xFFFFFFu) / float(0x1000000);
}

// POSTURE SEEN FROM OUTSIDE (posture.h), on the locomotion pose before the aim is put on it:
//   the chest's twist under a rifle held in both hands - a captured run swings the shoulders 19 - 40
//   degrees with free arms; holding a rifle a soldier keeps the chest on the way he faces: carry_twist_damp
//   of its yaw from the facing is taken out (over the two upper spine joints);
//   the chest's swing that is left (its fast part) is kept for arms(): the rifle at the ready moves with it;
//   the head steadied: head_steady of its fast swing taken out while moving (the gaze stays level, as a
//   runner's does - it was 1.2 - 1.5 rad/s rms at a run).
void CharacterAnimator::posture_steady(const CharacterAnimationInput& in) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const int s1 = rig[Role::Spine1], s2 = rig[Role::Spine2], head = rig[Role::Head];
    if (s1 < 0 || s2 < 0 || head < 0) return;
    if (rest_model_q_.size() != pose_.size()) {
        std::vector<Transform> rp(pose_.size());
        std::vector<glm::mat4> rm(model_.size());
        rt.rest_pose(rp);
        rt.local_to_model(*ctx_, rp, rm);
        rest_model_q_.resize(rm.size());
        for (size_t j = 0; j < rm.size(); ++j) rest_model_q_[j] = glm::normalize(glm::quat_cast(glm::mat3(rm[j])));
    }
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const bool tp = tuning.posture_tp && !in.first_person && !in.swimming;
    const float moving = smooth01((dbg_.speed - 0.3f) / 0.9f);
    if (tp && held_ == HeldItem::Rifle && tuning.carry_twist_damp > 0.0f) {
        const float yaw = yaw_of_turn(model_rotation(s2) * glm::inverse(rest_model_q_[size_t(s2)]));
        const float k = std::clamp(tuning.carry_twist_damp, 0.0f, 1.0f) * smooth01(equip_t_) * (1.0f - smooth01(std::clamp(in.dying, 0.0f, 1.0f)));
        const glm::quat q = quat_yaw(0.5f * k * yaw);            // (+ turns left: back toward the facing)
        rotate_in_model(s1, q);
        rotate_in_model(s2, q);
    }
    // COUNTER-ROTATION (round 3, 2026-12-02): in a run the shoulders turn AGAINST the hips' swing. The CMU run the player
    // plays turns them together (pelvis-chest correlation +0.90, vibe_animbench posture), the generated sprint already
    // against. So the take is MEASURED as it plays: beta = how much of the hips' fast swing (high-passed yaw) the chest
    // follows (running regression over ~0.6 s), and only (beta + counter_rotation) of that swing is taken out of the chest,
    // which leaves the chest at -counter_rotation of the hips' swing; a take that already counters is left alone.
    if (const int hips = rig[Role::Hips]; hips >= 0) {
        const auto wrap = [](float a) { return std::remainder(a, 2.0f * kPi); };
        const float py = yaw_of_turn(model_rotation(hips) * glm::inverse(rest_model_q_[size_t(hips)]));
        const float cy = yaw_of_turn(model_rotation(s2) * glm::inverse(rest_model_q_[size_t(s2)]));
        if (!posture_init_) { pelvis_yaw_lp_ = py; chest_yaw_lp_ = cy; swing_hh_ = 0.0f; swing_ch_ = 0.0f; }
        const float a = 1.0f - std::exp(-dt / std::max(tuning.chest_swing_tau, 1e-3f));
        pelvis_yaw_lp_ = wrap(pelvis_yaw_lp_ + wrap(py - pelvis_yaw_lp_) * a);
        chest_yaw_lp_ = wrap(chest_yaw_lp_ + wrap(cy - chest_yaw_lp_) * a);
        const float hh = wrap(py - pelvis_yaw_lp_), ch = wrap(cy - chest_yaw_lp_);
        const float b = 1.0f - std::exp(-dt / 0.6f);
        swing_hh_ += (hh * hh - swing_hh_) * b;
        swing_ch_ += (ch * hh - swing_ch_) * b;
        const float beta = swing_ch_ / std::max(swing_hh_, 1e-4f);
        const float run = smooth01((dbg_.speed - 1.5f) / 1.5f);
        const float w = tp && tuning.counter_rotation > 0.0f ? run * (1.0f - smooth01(std::clamp(in.dying, 0.0f, 1.0f))) : 0.0f;
        const float take = w * std::clamp(beta + std::clamp(tuning.counter_rotation, 0.0f, 1.0f), 0.0f, 1.5f);
        if (take > 1e-3f) {   // half on each of Spine1 / Spine2 (Spine2 gets both); quat_yaw turns the other way to yaw_of_turn
            const glm::quat q = quat_yaw(0.5f * take * hh);
            rotate_in_model(s1, q);
            rotate_in_model(s2, q);
        }
    }
    // THE SHOULDERS DRIVE THE RUN (2026-12-24, the owner: "the running of our character looks a bit weird"). With a gun in both hands the
    // chest stood still over running legs - a plank with legs under it. A runner's shoulders answer the legs: the left foot forward, the right
    // shoulder forward, and the shoulder over the standing foot a little down. The step is read from the feet as they are played (how far one is
    // in front of the other), so it is in time with any take; the chest's own fast swing is brought to it, not added to.
    if (const int hips = rig[Role::Hips], lf = rig[Role::LeftFoot], rf = rig[Role::RightFoot]; tp && tuning.shoulder_drive > 0.0f && hips >= 0 && lf >= 0 && rf >= 0) {
        const glm::vec3 d = glm::vec3(model_[size_t(lf)][3]) - glm::vec3(model_[size_t(rf)][3]);
        const glm::vec2 v(in.velocity.x, in.velocity.z);
        const float s = std::sin(in.facing_yaw), c = std::cos(in.facing_yaw), fwd = glm::length(v) > 0.3f ? std::max((v.x * s - v.y * c) / glm::length(v), 0.0f) : 0.0f;
        spring_to(drive_, drive_v_, std::clamp(-d.z / 0.75f, -1.2f, 1.2f), 0.035f, dt);
        const float run = smooth01((dbg_.speed - 2.2f) / 1.8f), fast = smooth01((dbg_.speed - 4.5f) / 2.0f);
        const float w = run * fwd * (1.0f - smooth01(aim_w_)) * (1.0f - smooth01(std::clamp(in.dying, 0.0f, 1.0f))) * (held_ == HeldItem::Rifle ? 1.0f : 0.5f) * std::min(tuning.shoulder_drive, 1.0f);
        if (w > 1e-3f) {
            const float now = std::remainder(yaw_of_turn(model_rotation(s2) * glm::inverse(rest_model_q_[size_t(s2)])) - chest_yaw_lp_, 2.0f * kPi);
            const float want = glm::mix(0.15f, 0.22f, fast) * drive_;      // (+: to the left, the right shoulder forward)
            const float turn = w * std::clamp(want + now, -0.35f, 0.35f);      // (yaw_of_turn counts the other way)
            const glm::quat q = quat_yaw(0.5f * turn), tip = glm::angleAxis(-0.5f * w * 0.05f * drive_, glm::vec3(0.0f, 0.0f, 1.0f));
            rotate_in_model(s1, tip * q);
            rotate_in_model(s2, tip * q);
        }
    }
    const glm::quat cd = glm::normalize(model_rotation(s2) * glm::inverse(rest_model_q_[size_t(s2)]));
    const glm::quat hq = glm::normalize(model_rotation(head));
    if (!posture_init_) { chest_lp_ = cd; head_lp_ = hq; }
    chest_swing_ = high_pass(chest_lp_, cd, dt, tuning.chest_swing_tau);
    const glm::quat hs = high_pass(head_lp_, hq, dt, tuning.head_steady_tau);
    const float w = tp ? std::clamp(tuning.head_steady, 0.0f, 1.0f) * moving : 0.0f;
    if (w > 1e-3f) rotate_in_model(head, turn_share(glm::inverse(hs), w));
    // Let the neck take part of the gait's rotation. Ease the shoulder
    // line against the supporting leg, leaving the underlying arm swing.
    if (tp && tuning.balance_walk) {
        const float sway=balance_.load.z;
        if (rig[Role::Neck]>=0)
            rotate_in_model(rig[Role::Neck],rot_x(.45f*balance_.load.y)*glm::angleAxis(.5f*sway,glm::vec3(0,0,1)));
        for (Role r : {Role::LeftShoulder,Role::RightShoulder})
            if (rig[r]>=0) rotate_in_model(rig[r],glm::angleAxis(.65f*sway,glm::vec3(0,0,1)));
    }
    posture_init_ = true;
}

// THE CAPTURED AIM (2026-12-11, agent "lafan"; the owner: "use LaFAN1's aim posture as the base for holding / aiming the
// gun - the current aim pose still has a wrong shoulder position"). Aiming a long gun, the upper body is first put in the
// pose of a real aim - lafan_aim_stand, a performer standing with a rifle shouldered (anim/offline/lafan.cpp aim_stand_span,
// cooked on this machine) - and then arms() fits the hands to the grips as before: the collarbones and so the shoulders' place
// come from the capture, the hands (and with them the arms) from the gun. The spine is taken in the root's frame with the capture's gun line turned
// onto the facing (the performer's chest is bladed against the gun as a shooter's is; the aim's pitch and yaw are added
// after, in upper_body); collarbones against the chest as captured. Not the spine in first person (the camera
// is the controller's eye: a bladed chest would bring the collar into the picture). Weight: the aim's own ease.
void CharacterAnimator::aim_data_layer(const CharacterAnimationInput& in) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    if (aim_clip_ == -2) {
        constexpr const char* names[] = {"lafan_aim_stand", "lafan_aim_stand_s2",
                                         "lafan_aim_stand_s3", "lafan_aim_stand_s4"};
        const int performer = std::clamp(tuning.aim_performer, 1, 4);
        aim_clip_ = rt.find_clip(names[performer-1]);
        if (aim_clip_ < 0 && performer != 1) aim_clip_ = rt.find_clip(names[0]);
        if (aim_clip_ >= 0) {
            // the gun line: from the trigger hand to the support hand, across the clip (its mean, so it does not wobble)
            aim_src_.resize(pose_.size());
            aim_model_.resize(pose_.size());
            glm::vec2 sum(0.0f);
            const float dur = rt.clip(aim_clip_).duration;
            for (int i = 0; i < 8; ++i) {
                rt.sample(*ctx_, 2, aim_clip_, dur * float(i) / 8.0f, aim_src_);
                aim_src_[0] = Transform{};
                rt.local_to_model(*ctx_, aim_src_, aim_model_);
                const glm::vec3 d = glm::vec3(aim_model_[size_t(rig[Role::LeftHand])][3]) - glm::vec3(aim_model_[size_t(rig[Role::RightHand])][3]);
                const float l = std::sqrt(d.x * d.x + d.z * d.z);
                if (l > 1e-4f) sum += glm::vec2(d.x, d.z) / l;
            }
            aim_delta_ = glm::length(sum) > 1e-3f ? std::atan2(sum.x, -sum.y) : 0.0f;
        }
    }
    if (held_ != HeldItem::Rifle) return;
    const float w = std::clamp(tuning.aim_data, 0.0f, 1.0f) * smooth01(aim_w_) * smooth01(equip_t_) * (1.0f - reload_w_) * std::clamp(weapon.stock, 0.0f, 1.0f);
    if (w < 1e-3f) return;
    if (aim_clip_ < 0) {
        // The procedural pose inherits a rounded idle spine. Open the upper
        // chest a little and preserve the original head orientation.
        if (!in.first_person && tuning.balance_walk && rig[Role::Spine2]>=0 && rig[Role::Neck]>=0) {
            rotate_in_model(rig[Role::Spine2],rot_x(.07f*w));
            rotate_in_model(rig[Role::Neck],rot_x(-.07f*w));
        }
        return;
    }
    const float dur = std::max(rt.clip(aim_clip_).duration, 0.1f);
    aim_clip_t_ = std::fmod(aim_clip_t_ + std::clamp(in.dt, 0.0f, 0.1f), 2.f*dur);
    // The extracted hold is a window into a take. Its endpoints don't match.
    // Traverse the interior in both directions with zero speed at the ends.
    const float sample_t = dur * (.5f - .35f * std::cos(kPi * aim_clip_t_ / dur));
    rt.sample(*ctx_, 2, aim_clip_, sample_t, aim_src_);
    aim_src_[0] = Transform{};
    auto mix = [&](int j, const glm::quat& to, float k) {
        if (j < 0 || k <= 0.0f) return;
        glm::quat t = to;
        if (glm::dot(t, pose_[size_t(j)].r) < 0.0f) t = -t;
        pose_[size_t(j)].r = glm::normalize(glm::slerp(pose_[size_t(j)].r, t, k));
    };
    if (!in.first_person) {
        // the spine in the root's frame, the capture's gun line turned onto the facing
        rt.local_to_model(*ctx_, aim_src_, aim_model_);
        const glm::quat C = quat_yaw(aim_delta_);
        const int spine[] = {rig[Role::Spine],rig[Role::Spine1],rig[Role::Spine2]};
        glm::quat original[3];
        for (int i=0; i<3; ++i)
            if (spine[i]>=0) original[i]=model_rotation(spine[i]);
        for (int i=0; i<3; ++i) {
            const int j = spine[i];
            if (j < 0) continue;
            glm::quat want = C * glm::normalize(glm::quat_cast(glm::mat3(aim_model_[size_t(j)])));
            // the blade (the joint's turn about the vertical against the gun line) at tuning.aim_blade of the capture's: the
            // performer's 30 degrees bent the wrists 26 - 32 degrees on the grips (the [hold] test's bound is 25)
            const glm::vec3 fj = want * glm::vec3(0.0f, 0.0f, -1.0f);
            if (fj.x * fj.x + fj.z * fj.z > 1e-6f) want = quat_yaw((1.0f - std::clamp(tuning.aim_blade, 0.0f, 1.0f)) * std::atan2(fj.x, -fj.z)) * want;
            const int p = rt.skeleton().parents[size_t(j)];
            const glm::quat parent = p>=0 ? model_rotation(p) : glm::quat(1,0,0,0);
            // The authored aim grid adds its own lean. Retain the capture's
            // rhythm without stacking its entire torso tilt on the grid.
            if (in.sight_aim) want = glm::slerp(glm::quat(1,0,0,0), want, 1.f - .45f * std::clamp(tuning.aim_grid, 0.f, 1.f));
            pose_[size_t(j)].r = blend_model_joint(original[i],want,parent,w);
        }
    }
    // the collarbones against the chest as captured (the arms below them are fitted to the grips by arms(): taken from the capture
    // too, their twist bent the wrists 26 - 32 degrees on the grips - the hands come from the gun)
    for (Role r : { Role::LeftShoulder, Role::RightShoulder })
        if (rig[r]>=0) mix(rig[r], aim_src_[size_t(rig[r])].r, in.first_person ? w : .55f*w);
}

// The controller and matcher own the feet, pelvis and world travel. Only
// sample the generated upper body, before view offsets and the final arm fit.
void CharacterAnimator::moving_aim_layer(const CharacterAnimationInput& in, glm::vec2 local, float speed) {
    if (in.first_person || tuning.moving_aim <= 0.f || held_ != HeldItem::Rifle ||
        (set_.moving_aim[0] < 0 && set_.moving_aim[1] < 0)) {
        motion_weight_[0] = motion_weight_[1] = 0.f;
        return;
    }
    const auto& rt = *set_.runtime;
    const auto& rig = rt.rig();
    const float dt = std::clamp(in.dt, 0.f, .1f);
    const float forward = smooth01((-local.y / std::max(speed, .1f) - .72f) / .24f);
    const float moving = in.grounded && !in.swimming && in.dying <= 0.f
        ? forward * smooth01((speed-.45f)/.8f) * (1.f-smooth01(in.crouch*2.f)) : 0.f;
    const float run = smooth01((speed-2.f)/1.4f);
    const float strength = smooth01(aim_w_) * smooth01(equip_t_) * (1.f-reload_w_) *
        std::clamp(tuning.moving_aim * weapon.stock, 0.f, 1.f);
    if (strength < .001f) {
        motion_weight_[0] = motion_weight_[1] = thigh_lead_ = 0.f;
        return;
    }
    // Local -Z is forward. Measure which thigh leads before foot IK. Use
    // both crossings to steer the torso clock without snapping on a switch.
    const float lead = (model_rotation(rig[Role::RightUpLeg]) * pose_[rig[Role::RightLeg]].t).z
                     - (model_rotation(rig[Role::LeftUpLeg]) * pose_[rig[Role::LeftLeg]].t).z;
    const float delta = dt > .0001f ? (lead-thigh_lead_)/dt : 0.f;
    thigh_lead_ = lead;
    const Role torso[] = {Role::Spine, Role::Spine1, Role::Spine2, Role::LeftShoulder, Role::RightShoulder};
    glm::quat target_pose[5]{};
    for (int i=0; i<2; ++i) {
        const ClipId clip = set_.moving_aim[i];
        if (clip < 0) continue;
        const float target = moving * (i ? run : 1.f-run);
        motion_weight_[i] += (target-motion_weight_[i]) * (1.f-std::exp(-dt/.105f));
        const float weight = strength * motion_weight_[i];
        if (weight < .001f) continue;
        const float duration = rt.clip(clip).duration;
        if (!(duration > .5f)) continue;
        dbg_.moving_aim[i] = weight;
        moving_blend_ += weight;
        // The run was closed in the cook. Crossfade the walk's unmatched
        // ends over the last 200 ms, continuing from the overlapped start.
        const float overlap = i ? 0.f : .2f;
        const float period = duration-overlap;
        float& time = motion_time_[i];
        // Each take contains three strides. The left knee passes the
        // right at source frames 20 (run) and 49 (walk), measured at 60 Hz.
        const float stride = period / 3.f;
        const float crossing = (i ? 20.f : 49.f)/60.f - overlap;
        const float cadence = i ? .71f : .91f;
        const float rate = stride / cadence * std::clamp(speed/(i ? 4.f : 1.8f), .65f, 1.2f);
        float correction = 0.f;
        if (std::abs(lead) + std::abs(delta)*.1f > .05f) {
            const float phase = std::atan2(lead, delta*cadence/(2.f*kPi))/(2.f*kPi);
            const float error = std::remainder(phase - (time-crossing)/stride, 1.f);
            correction = std::clamp(3.f*error, -.45f, .45f);
        }
        time = std::fmod(time + dt*rate*(1.f+correction), period);
        aim_src_.resize(pose_.size());
        aim_model_.resize(model_.size());
        rt.sample(*ctx_, 2, clip, time+overlap, aim_src_);
        if (overlap > 0.f && time > period-overlap) {
            const float t = time-(period-overlap);
            rt.sample(*ctx_, 2, clip, t, scratch_);
            const float a = smooth01(t/overlap);
            for (size_t j=1; j<pose_.size(); ++j)
                aim_src_[j].r = glm::slerp(aim_src_[j].r, scratch_[j].r, a);
        }
        aim_src_[0] = Transform{};
        rt.local_to_model(*ctx_, aim_src_, aim_model_);
        // Mix the two sources before applying the layer. Applying them in
        // sequence weakens the torso at mid-stride and biases it towards run.
        for (int k=0; k<5; ++k) {
            const int j = rig[torso[k]];
            if (j < 0) continue;
            const auto source = k == 0 ? glm::normalize(glm::quat_cast(glm::mat3(aim_model_[j]))) : aim_src_[j].r;
            target_pose[k] = moving_blend_ == weight ? source :
                glm::slerp(target_pose[k], source, weight/moving_blend_);
        }
    }
    if (moving_blend_ <= 0.f) return;
    const float blend = .70f * std::min(moving_blend_, 1.f);
    for (int k=0; k<5; ++k) {
        const int j = rig[torso[k]];
        if (j < 0) continue;
        if (k == 0) {
            // Model space at the base prevents adding pelvis lean twice.
            const int parent = rt.skeleton().parents[j];
            const auto base = parent >= 0 ? model_rotation(parent) : glm::quat(1,0,0,0);
            pose_[j].r = blend_model_joint(model_rotation(j), target_pose[k], base, blend);
        } else {
            pose_[j].r = glm::normalize(glm::slerp(pose_[j].r, target_pose[k], blend));
        }
    }
}

void CharacterAnimator::upper_body(const CharacterAnimationInput& in) {
    posture_steady(in);
    // The captured torso replaces the walk's spine, but the original neck
    // still counter-rotates against that walk. Recenter before the aim grid
    // supplies its own tilt. Keep a little of the performer's movement.
    if ((aim_clip_ >= 0 || moving_blend_ > 0.f) && in.sight_aim && !in.first_person && held_ == HeldItem::Rifle) {
        const float amount = aim_clip_ < 0 ? moving_blend_ :
            smooth01(aim_w_) * smooth01(equip_t_) * (1.f - reload_w_) * std::clamp(tuning.aim_data * weapon.stock, 0.f, 1.f);
        const auto& rig = set_.runtime->rig();
        for (Role role : {Role::Neck, Role::Head}) {
            const int j = rig[role];
            if (j < 0 || amount <= 0.f || rest_model_q_.size() != pose_.size()) continue;
            const int parent = set_.runtime->skeleton().parents[j];
            const glm::quat base = parent >= 0 ? model_rotation(parent) : glm::quat(1,0,0,0);
            pose_[j].r = blend_model_joint(model_rotation(j), rest_model_q_[j], base, amount * .72f);
        }
    }
    aim_spread(in, false);
    // Not aiming, a character is not a statue: its own posture, breathing, the weight from one
    // leg to the other, a hand to the head, the head looking about (life_layers.cpp). All of it
    // stops the moment the aim comes up or a shot is fired.
    life_layers(in, 0);
    upper_body_rest(in);
}

// THE AIM'S PART OF THE UPPER BODY (2026-12-13, agent "pistol": cut out of upper_body so that an action clip with
// in.arms_over_clip takes it too). on_clip: the clip is the pose - only what the aim asks is added (by the aim's own eased
// weight: at the ready the trunk, neck and head stay the clip's), no crouch fold.
// The pistol's kick now: the last shot's, and what was left of the one before.
glm::vec2 CharacterAnimator::kick_now() const {
    if (since_shot_ >= 1.0f) return glm::vec2(0.0f);
    // (shots on top of each other: he holds against the next one - three in a row had the muzzle 25 degrees up and the arms over his head)
    return glm::min(kick_gain_ * pistol::kick(since_shot_) + kick_left_ * std::exp(-since_shot_ / 0.06f), glm::vec2(1.0f));
}

void CharacterAnimator::aim_spread(const CharacterAnimationInput& in, bool on_clip) {
    const Rig& rig = set_.runtime->rig();
    const float clip_k = on_clip ? smooth01(aim_w_) : 1.0f;
    const float pitch_all = std::clamp(in.aim_pitch, -tuning.aim_pitch_down, tuning.aim_pitch_up) * clip_k;
    const float share = in.first_person ? tuning.spine_pitch_share_fp : tuning.spine_pitch_share;
    // The aim's pitch over the spine (and neck and head for those who see the character from
    // outside); folded forward when crouched; a shot rocks the chest back a little.
    // AIM OFFSET: the aim's yaw from the hips (in.aim_yaw) twists the spine by the same weights;
    // the pitch is then about the TURNED chest's right axis (with yaw 0 this is rot_x, as before).
    const float yaw_all = std::clamp(in.aim_yaw, -tuning.aim_yaw_max, tuning.aim_yaw_max) * clip_k;
    // THE AIM POSE GRID (anim/aim_grid.h, 2026-12-12): a rifle shouldered and aimed, seen from outside, takes the authored
    // upper body for the part of the aim the grid covers (+-60 degrees), by the aim's own weight (eased: no pop in or out);
    // the procedural spread below is left what the grid does not take - all of it at the ready, in the own view, beyond
    // the grid. arms() then fits the rifle to the eye and the butt to the shoulder, and puts the barrel on the aim point.
    grid_w_ = 0.0f;
    if (!in.first_person && in.sight_aim && held_ == HeldItem::Rifle && tuning.aim_grid > 0.0f)
        grid_w_ = std::clamp(tuning.aim_grid, 0.0f, 1.0f) * smooth01(aim_w_) * smooth01(equip_t_) * (1.0f - reload_w_) *
                  (1.0f - smooth01(stow_w_)) * (1.0f - smooth01(carry_w_)) * (1.0f - smooth01(std::clamp(in.dying, 0.0f, 1.0f)));
    // (2026-12-13, agent "pistol": BY WEAPON CLASS - a stocked rifle's grid or the pistol's, two hands out; a holstered gun
    //  takes it as far as it is drawn)
    const aimgrid::Class grid_cls = aimgrid::class_of(weapon.stock);
    if (grid_cls == aimgrid::Class::Rifle) grid_w_ *= std::clamp(weapon.stock, 0.0f, 1.0f);
    if (weapon.holster) grid_w_ *= smooth01(std::clamp((draw_u_ - 0.5f) / 0.5f, 0.0f, 1.0f));
    const float grid_pitch = aimgrid::covered_pitch(pitch_all), grid_yaw = aimgrid::covered_yaw(yaw_all);
    const float pitch = pitch_all - grid_w_ * grid_pitch, yaw = yaw_all - grid_w_ * grid_yaw;      // (the procedural spread's part)
    if (grid_w_ > 1e-4f) {
        const aimgrid::Pose gp = aimgrid::sample(grid_cls, grid_pitch, grid_yaw, grid_w_);
        for (int j = 0; j < aimgrid::kJoints; ++j)
            if (const int jj = rig[aimgrid::kRole[j]]; jj >= 0) rotate_in_model(jj, aimgrid::increment(gp, j));
    }
    const glm::vec3 ax = quat_yaw(-yaw_all) * glm::vec3(1.0f, 0.0f, 0.0f), az = quat_yaw(-yaw_all) * glm::vec3(0.0f, 0.0f, 1.0f);
    auto pitch_q = [&](float a) { return glm::angleAxis(a, ax); };
    const float kick = recoil_curve(recoil_t_, weapon.recoil_duration);
    const float crouch_bend = on_clip ? 0.f : glm::mix(.55f,.25f,crouch_capture_) * std::clamp(in.crouch, 0.f, 1.f);
    {
        const Role spine[3] = { Role::Spine, Role::Spine1, Role::Spine2 };
        const float* w = tuning.spine_aim_weights;
        const float wsum = std::max(w[0] + w[1] + w[2], 1e-3f);
        if (std::abs(yaw) > 1e-5f)
            for (int i = 0; i < 3; ++i) rotate_in_model(rig[spine[i]], quat_yaw(-yaw * w[i] / wsum));
        for (int i = 0; i < 3; ++i) rotate_in_model(rig[spine[i]], pitch_q(share * pitch * w[i] / wsum - crouch_bend / 3.0f));
    }
    if (weapon.kick_flip > 0.0f && !in.first_person && held_ == HeldItem::Rifle) rotate_in_model(rig[Role::Spine2], pitch_q(0.030f * kick_now().y));
    else if (kick > 0.0f && held_ == HeldItem::Rifle) rotate_in_model(rig[Role::Spine2], pitch_q(0.02f * kick));
    if (std::abs(in.lean) > 1e-4f && !on_clip) {      // (out past a corner: the trunk goes over, the head stays nearer level)
        const Role part[5] = { Role::Spine, Role::Spine1, Role::Spine2, Role::Neck, Role::Head };
        constexpr float kShare[5] = { 0.38f, 0.34f, 0.28f, -0.30f, -0.25f };
        for (int i = 0; i < 5; ++i) rotate_in_model(rig[part[i]], glm::angleAxis(-in.lean * kShare[i], az));
    }
    if (in.stoop > 1e-4f && !on_clip) {
        const Role part[5] = { Role::Spine, Role::Spine1, Role::Spine2, Role::Neck, Role::Head };
        constexpr float kShare[5] = { 0.42f, 0.33f, 0.25f, -0.20f, -0.30f };
        for (int i = 0; i < 5; ++i) rotate_in_model(rig[part[i]], pitch_q(-in.stoop * kShare[i]));
    }
    if (!in.first_person) {
        rotate_in_model(rig[Role::Neck], pitch_q(0.20f * pitch));
        rotate_in_model(rig[Role::Head], pitch_q(0.30f * pitch));
        // Aiming a rifle, the head leans over to the stock and down to the sights.
        // (shouldered - in.sight_aim - the head stays nearly upright: arms() brings the rifle to the eye)
        const float sight = held_ == HeldItem::Rifle ? tuning.head_to_sights * smooth01(equip_t_) * (1.0f - reload_w_) * smooth01(aim_w_) * (in.sight_aim ? 0.0f : 1.0f) : 0.0f;
        if (sight > 1e-3f) {
            rotate_in_model(rig[Role::Neck], glm::angleAxis(-0.10f * sight, az));
            rotate_in_model(rig[Role::Head], glm::angleAxis(-0.12f * sight, az) * pitch_q(-0.07f * sight));
        }
        // BENT FORWARD, HE LOOKS WHERE HE GOES (2027-01-01): the recorded runs carry the chin high, and with the trunk's bend taken back by the
        // neck he ran looking at the sky. The face nearly level whatever the trunk and the run do, half of the turn in the neck.
        if (in.stoop > 1e-4f && !on_clip && rig[Role::Head] >= 0) {
            const glm::vec3 face = model_rotation(rig[Role::Head]) * glm::vec3(0.0f, 0.0f, -1.0f);
            const float off = std::clamp(-0.07f - std::asin(std::clamp(face.y, -1.0f, 1.0f)), -0.65f, 0.55f);
            const float a = 0.85f * off * smooth01(std::min(in.stoop / 0.10f, 1.0f)) * (1.0f - smooth01(aim_w_));
            rotate_in_model(rig[Role::Neck], pitch_q(0.5f * a));
            rotate_in_model(rig[Role::Head], pitch_q(0.5f * a));
        }
        // THE GUN DOWN, THE FACE UP (2026-12-24): the captured ready stances look 17 degrees down, at the ground. A player's face
        // goes where he looks, up to a few degrees under it; half of the turn in the neck. Aimed, arms() has the face (face_below_line).
        const float up = in.sight_aim && !on_clip && !in.swimming ? tuning.ready_face * (1.0f - smooth01(aim_w_)) * (1.0f - reload_w_) *
                         (1.0f - smooth01(std::clamp(in.dying, 0.0f, 1.0f))) : 0.0f;
        if (up > 1e-3f && rig[Role::Head] >= 0) {
            const glm::vec3 face = model_rotation(rig[Role::Head]) * glm::vec3(0.0f, 0.0f, -1.0f);
            const float low = std::clamp(pitch_all, -0.6f, 0.35f) - 0.06f - std::asin(std::clamp(face.y, -1.0f, 1.0f));
            if (low > 0.0f) {
                const float a = up * std::min(low, 0.45f);
                rotate_in_model(rig[Role::Neck], pitch_q(0.5f * a));
                rotate_in_model(rig[Role::Head], pitch_q(0.5f * a));
            }
        }
    }
}

// (the rest of upper_body: dying, the hit flinch, the face)
void CharacterAnimator::upper_body_rest(const CharacterAnimationInput& in) {
    const Rig& rig = set_.runtime->rig();
    if (in.dying > 0.0f) {
        const float d = smooth01(std::clamp(in.dying, 0.0f, 1.0f));
        glm::vec2 hd(in.hit_dir.x, in.hit_dir.z);
        const float hl = glm::length(hd);
        hd = hl > 1e-4f ? hd / hl : glm::vec2(0.0f, -1.0f);
        // (shot from the front: over backward; from behind: folding forward; from a side: toward the other)
        const glm::quat fold = glm::angleAxis(-0.30f * hd.x * d, glm::vec3(0.0f, 0.0f, 1.0f)) * rot_x((hd.y > 0.0f ? 0.42f : -0.60f) * std::abs(hd.y) * d - 0.12f * d);
        rotate_in_model(rig[Role::Spine], glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), fold, 0.5f));
        rotate_in_model(rig[Role::Spine2], glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), fold, 0.5f));
        rotate_in_model(rig[Role::Neck], rot_x(-0.25f * d));
        rotate_in_model(rig[Role::Head], rot_x(-0.35f * d) * glm::angleAxis(0.20f * hd.x * d, glm::vec3(0.0f, 0.0f, 1.0f)));
    }
    flinch_layer(in);
    face_layer(in);
}

bool CharacterAnimator::flinch_layer(const CharacterAnimationInput& in) {
    const Rig& rig=set_.runtime->rig();
    // A hit: the torso gives the way the shot went and comes back (a look only: the controller
    // is not moved, the aim is not thrown).
    {
        const float dt = std::clamp(in.dt, 0.0f, 0.1f);
        const bool changed=in.hit_seq!=hit_seq_;
        hit_seq_=in.hit_seq;
        struck_ = changed && in.hit_power > 0.0f ? 0.8f : std::max(struck_ - dt, 0.0f);
        if (changed && in.hit_power>0.f) {
            const float kHalf = 0.09f;
            glm::vec2 d(in.hit_dir.x, in.hit_dir.z);
            const float dl = glm::length(d);
            d = dl > 1e-4f ? d / dl : glm::vec2(0.0f, 1.0f);
            float peak = tuning.flinch * std::clamp(in.hit_power, 0.2f, 2.0f);
            if (!in.first_person && !in.impact_limp && (in.vehicle_bump || in.impact_site.zone!=bodyhit::Zone::None)) {
                peak *= reaction_.start(in.impact_site,in.vehicle_bump,d,in.impact_point.x,
                                        peak/.22f,in.variation,in.hit_seq);
            } else {
                dip_v_ += 0.03f * (4.0f * 0.69314718f / kDipHalflife * 0.5f) * 2.7182818f;
            }
            const float kickv = peak * (4.0f * 0.69314718f / kHalf * 0.5f) * 2.7182818f;
            flinch_pitch_v_ = std::clamp(flinch_pitch_v_ + d.y * kickv, -3.0f * kickv, 3.0f * kickv);
            flinch_roll_v_ = std::clamp(flinch_roll_v_ + d.x * kickv, -3.0f * kickv, 3.0f * kickv);
        }
        reaction_.advance(dt);
        const bool catch_weight = reaction_.active() && !in.first_person;
        decay_spring(flinch_pitch_, flinch_pitch_v_, 0.09f, dt);
        decay_spring(flinch_roll_, flinch_roll_v_, 0.09f, dt);
        if (std::abs(flinch_pitch_) + std::abs(flinch_roll_) > 1e-4f) {
            // A second impulse may arrive before the first has settled.
            // Soften the combined angle past the ordinary single-hit peak.
            const float angle=std::sqrt(flinch_pitch_*flinch_pitch_+flinch_roll_*flinch_roll_);
            const float limit=angle>.22f ? (.22f+.09f*std::tanh((angle-.22f)/.09f))/angle : 1.f;
            const float share=(in.first_person ? .35f : 1.f)*limit;
            const glm::quat q = glm::angleAxis(-flinch_roll_ * share, glm::vec3(0.0f, 0.0f, 1.0f)) * rot_x(flinch_pitch_ * share);
            rotate_in_model(rig[Role::Spine1], q);
            // The head initially trails the shoulders, then the chin tucks.
            if (!in.first_person) rotate_in_model(rig[Role::Head], glm::slerp(glm::quat(1,0,0,0), q, catch_weight ? -.36f : .6f));
            if (!catch_weight) return true;
        }
        if (catch_weight) {
            const auto roll=[](float angle) { return glm::angleAxis(angle,glm::vec3(0,0,1)); };
            const auto bend=[&](Role role,glm::quat delta) {
                if (rig[role]>=0) rotate_in_model(rig[role],delta);
            };
            // Yield through the lower back first. A low crawl or the release
            // into a fall takes over progressively from this standing response.
            const float w = (1.f-smooth01(in.injury.low))*(1.f-smooth01(in.fall_phase));
            const float fold=w*reaction_.fold(), twist=w*reaction_.twist(), lean=w*reaction_.lean();
            bend(Role::Spine, roll(lean*.53f)*rot_x(-fold*.58f));
            bend(Role::Spine1, quat_yaw(twist*.45f)*rot_x(-fold*.42f));
            bend(Role::Spine2, roll(lean*.47f)*quat_yaw(twist*.55f));
            bend(Role::Neck, quat_yaw(-twist*.42f)*rot_x(-w*reaction_.tuck()+fold*.21f));
            // Let the later hand constraints own a prop or a wheel. Leave
            // the opposite hand free to brace even if one hand is occupied.
            if (!in.seated && in.held==HeldItem::None && in.traffic.weight<=0.f) {
                for (int i=0;i<2;++i) {
                    if ((in.hold_hands|in.rest_hands)&(1<<i)) continue;
                    const float arm=w*reaction_.guard(i);
                    const float side=i ? 1.f : -1.f;
                    bend(i ? Role::RightShoulder : Role::LeftShoulder,roll(side*.16f*arm));
                    bend(i ? Role::RightArm : Role::LeftArm,roll(side*.13f*arm)*rot_x(.24f*arm));
                    bend(i ? Role::RightForeArm : Role::LeftForeArm,quat_yaw(side*.42f*arm)*rot_x(.86f*arm));
                }
            }
            return true;
        }
    }
    return false;
}

// Additional motion during loss of balance, after the localized impact.
void CharacterAnimator::fall_layer(const CharacterAnimationInput& in) {
    if (in.fall_take >= reaction::count) return;
    const auto& rt = *set_.runtime;
    const auto& rig = rt.rig();
    const auto& take = reaction::takes[in.fall_take];
    const float t = std::clamp(in.fall_phase,0.f,1.f);
    if (t <= 0.f) return;
    const float side = in.fall_side;
    const float caught = glm::smoothstep(0.f,take.catch_at,t);
    // Let the wrists and head lag the trunk. The knees are still yielding
    // at release, so the first physics step inherits downward velocity.
    const auto sample = [&](float reaction::Key::*field, float delay=0.f) {
        const float u = std::max(0.f,(t-delay)/(1.f-delay));
        const float a = glm::smoothstep(0.f,take.catch_at,u);
        const float b = glm::smoothstep(take.catch_at,1.f,u);
        return glm::radians(glm::mix(a*(take.catch_pose.*field),take.release.*field,b));
    };
    using K = reaction::Key;
    const float fold = -sample(&K::fold), lean = -side*sample(&K::lean), twist = side*sample(&K::twist);
    const auto roll = [](float angle) { return glm::angleAxis(angle,glm::vec3(0,0,1)); };
    const auto rotate = [&](Role r, glm::quat q) { if (rig[r]>=0) rotate_in_model(rig[r],q); };
    for (Role r : {Role::Spine,Role::Spine1,Role::Spine2})
        rotate(r,roll(lean/3.f)*quat_yaw(twist/3.f)*rot_x(fold/3.f));
    rotate(Role::Neck,roll(lean*.22f)*rot_x(-sample(&K::chin,.06f)*.55f));
    rotate(Role::Head,quat_yaw(-twist*.23f)*rot_x(-sample(&K::chin,.09f)*.45f));
    for (int i=0; i<2; ++i) {
        const float s = i ? 1.f : -1.f;
        const bool near_side = s==side;
        const float out = sample(near_side ? &K::arm : &K::other_arm,near_side ? .01f : .07f);
        const float reach = sample(near_side ? &K::reach : &K::other_reach,.07f);
        rotate(i ? Role::RightArm : Role::LeftArm,roll(s*out)*rot_x(reach*.77f));
        rotate(i ? Role::RightForeArm : Role::LeftForeArm,rot_x(reach*.23f));
    }

    const int hips = rig[Role::Hips];
    if (hips>=0 && take.drop>0.f && !in.seated) {
        const float sink = t*t*(.75f+.25f*caught);
        const float drop = std::min(take.drop*sink,std::max(0.f,model_[hips][3].y-.46f));
        if (drop>.0001f) {
            glm::vec3 ankle[2]{};
            const int foot[2] = {rig[Role::LeftFoot],rig[Role::RightFoot]};
            for (int i=0;i<2;++i) if (foot[i]>=0) ankle[i]=glm::vec3(model_[foot[i]][3]);
            const int parent = rt.skeleton().parents[hips];
            const glm::mat3 P = parent<0 ? glm::mat3(1.f) : glm::mat3(model_[parent]);
            pose_[hips].t += glm::transpose(P)*glm::vec3(-side*drop*.22f,-drop,drop*.16f);
            rt.local_to_model(*ctx_,pose_,model_);
            for (int i=0;i<2;++i) {
                const int a=rig[i ? Role::RightUpLeg : Role::LeftUpLeg];
                const int b=rig[i ? Role::RightLeg : Role::LeftLeg];
                if (a<0 || b<0 || foot[i]<0) continue;
                const float s = i ? 1.f : -1.f;
                if (s==side) ankle[i].z += take.slide*(drop/take.drop);
                const glm::vec3 upper(model_[a][3]), lower(model_[b][3]);
                const glm::vec3 pole = lower-upper+glm::vec3(.025f*s,0,-.085f);
                fit_limb(a,b,foot[i],ankle[i],&pole);
            }
        }
    }
    rt.local_to_model(*ctx_,pose_,model_);
}

// A BULLET'S IMPACT (2026-11-30, the owner: "more bullet effect when hitting someone, like real
// physics"). Where it struck and which way it went: the bone it struck and those it hangs from
// are each given a turn about their own joint as a body takes a blow - the angular impulse r x J
// (r from the joint to where the bullet struck) over that joint's reach (its moment of inertia,
// which grows with r squared), less the further up the chain (more of the body to move): a shot
// to the head snaps it back, one to a shoulder twists the trunk, one low on a leg buckles the
// knee, one in the chest bends the spine at every vertebra a little. Then each springs back as
// muscles hold it - quickly, a little past and back - or, dying, hardly: the blow goes on into
// the fall (npc_dying_pose hands the parts' motion on to the ragdoll). Resolve hand targets afterwards.
void CharacterAnimator::impact_layer(const CharacterAnimationInput& in, float dt) {
    const IAnimationRuntime& rt = *set_.runtime;
    const SkeletonDef& sk = rt.skeleton();
    const size_t nb = size_t(sk.size());
    if (in.impact_seq != impact_seq_) {
        impact_seq_ = in.impact_seq;
        const float dl = glm::length(in.impact_dir);
        if (in.impact_power > 0.0f && dl > 1e-4f && model_.size() == nb) {
            const glm::vec3 P = in.impact_point, d = in.impact_dir / dl;
            const auto role = struck_joint(in.impact_site.zone);
            int best = role==Role::Count ? -1 : rt.rig()[role];
            // Only unclassified events need a search. The root-to-hips
            // transform spans empty space between the legs.
            const bool search = best<0 && !in.vehicle_bump;
            float bd = 1e9f;
            for (size_t c = 0; search && c < nb; ++c) {
                const int p = sk.parents[c];
                if (p < 0 || p==rt.rig()[Role::Root]) continue;
                const glm::vec3 a(model_[size_t(p)][3]), ab = glm::vec3(model_[c][3]) - a;
                const float l2 = glm::dot(ab, ab);
                if (l2 < 0.03f * 0.03f) continue;                       // (fingers, the face's small bones)
                const float t = std::clamp(glm::dot(P - a, ab) / l2, 0.0f, 1.0f);
                const glm::vec3 delta = P - (a + ab * t);
                const float dd = glm::dot(delta, delta);
                if (dd < bd) { bd = dd; best = p; }
            }
            // Let the weight shift and flinch take the blow on constrained
            // limbs. Local torque would pull the foot or wrist off its target.
            const bool constrained = !in.impact_limp && (in.impact_site.leg() ||
                (in.impact_site.arm() && (in.seated || in.held!=HeldItem::None ||
                    ((in.hold_hands|in.rest_hands)&(in.impact_site.side()>0 ? 2 : 1)))));
            if (best >= 0 && !constrained) {
                // (J: a rifle bullet's push, as a game shows it - the momentum itself, 3.6 N s,
                //  would hardly be seen; the bones' "reach" is in m^2 plus a stiffness at the joint)
                const glm::vec3 J = d * (3.0f * std::min(in.impact_power, 3.0f));
                float share = 1.0f;
                for (int j = best, depth = 0; j >= 0 && depth < 6; j = sk.parents[size_t(j)], ++depth) {
                    // Preserve the stance of a living character. Rotating
                    // the pelvis after foot IK would drag both feet sideways.
                    if (j==rt.rig()[Role::Root] || (!in.impact_limp && j==rt.rig()[Role::Hips])) break;
                    const glm::vec3 r = P - glm::vec3(model_[size_t(j)][3]);
                    auto it = std::find_if(responses_.begin(), responses_.end(),
                        [j](const JointResponse& response) { return response.joint == j; });
                    auto& response = it == responses_.end() ? responses_.emplace_back(JointResponse{j}) : *it;
                    response.velocity += share * glm::cross(r, J) / (glm::dot(r, r) + 0.02f);
                    share *= 0.45f;
                }
            }
        }
    }
    if (responses_.empty()) return;
    // Exact underdamped spring step. All affected joints share the same coefficients.
    const float w0 = 2.f * kPi * (in.impact_limp ? 1.4f : 2.2f);
    const float damping = w0 * (in.impact_limp ? .9f : .55f);
    const float wd = std::sqrt(w0*w0 - damping*damping);
    const float decay = std::exp(-damping*dt);
    const float c = decay * std::cos(wd*dt), s = decay * std::sin(wd*dt) / wd;
    const float xx = c + damping*s, vv = c - damping*s, vx = -w0*w0*s;
    bool changed = false;
    size_t kept = 0;
    for (auto& response : responses_) {
        auto& x = response.angle;
        auto& v = response.velocity;
        const auto initial = x;
        x = xx * initial + s * v;
        v = vx * initial + vv * v;
        float angle = glm::length(x);
        if (angle > .6f) {
            const auto axis = x / angle;
            angle = .6f;
            x = angle * axis;
            v -= axis * std::max(0.f, glm::dot(v, axis));
        }
        if (angle < 1e-5f && glm::dot(v,v) < 1e-8f) continue;
        if (angle > 1e-5f && in.lod < 3) {
            rotate_in_model(response.joint, glm::angleAxis(angle, x / angle));
            changed = true;
        }
        responses_[kept++] = response;
    }
    responses_.resize(kept);
    if (changed) rt.local_to_model(*ctx_, pose_, model_);
}

// The face: blinks, eyes that get where the head is going before it does and dart about a little
// in between, a jaw that drops when hit or out of breath, brows that go up with a hit. Seen from
// outside at full detail only; the joints are optional (AnimationSet::face).
void CharacterAnimator::face_layer(const CharacterAnimationInput& in) {
    const AnimationSet::Face& F = set_.face;
    if (!F.ok || in.first_person || in.lod > 0 || tuning.face <= 0.0f) return;
    if (!rng_seeded_) return;                                   // (the idle layer seeds the sequence)
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const float dying = std::clamp(in.dying, 0.0f, 1.0f);
    // ---- blinking: every few seconds, a quarter of a second; sometimes twice; with a large turn of the eyes ----
    blink_left_ -= dt * std::clamp(tuning.blink_rate, 0.0f, 4.0f);
    if (std::abs(gaze_want_yaw_ - gaze_was_) > 0.35f) {      // (a chance of its own, not rnd(): that sequence moves the body too, and a glance must leave the stride as it was)
        gaze_was_ = gaze_want_yaw_;
        if (blink_t_ < 0.0f && hand_hash(uint32_t(blinks_) + 1u, uint32_t(time_ * 60.0f)) < 0.6f) { blink_t_ = 0.0f; ++blinks_; }
    }
    else gaze_was_ += (gaze_want_yaw_ - gaze_was_) * (1.0f - std::exp(-dt / 0.5f));
    if (blink_left_ <= 0.0f && blink_t_ < 0.0f) {
        blink_t_ = 0.0f;
        ++blinks_;
        blink_left_ = rnd() < 0.15f ? 0.30f + 0.15f * rnd() : 2.0f + 4.5f * rnd();
    }
    float shut = 0.0f;
    if (blink_t_ >= 0.0f) {
        blink_t_ += dt;
        // (2027-01-01, measured blinks: the lid is down in 75 - 100 ms and takes twice as long to go up, the last part slowly.
        //  It was 55 and 110: a flicker)
        const float kDown = 0.080f, kShut = 0.020f, kUp = 0.20f;
        const float up = std::clamp((blink_t_ - kDown - kShut) / kUp, 0.0f, 1.0f);
        shut = blink_t_ < kDown ? smooth01(blink_t_ / kDown) : (1.0f - up) * (1.0f - up) * (1.0f + 2.0f * up) * (1.0f - 0.35f * up);
        if (up >= 1.0f) { blink_t_ = -1.0f; shut = 0.0f; }
    }
    shut = std::max({ shut, smooth01(dying) * 0.85f, std::clamp(tuning.blink_hold, 0.0f, 1.0f) });
    lid_ = shut;
    // ---- eyes: at the target at once (the head follows), and small darts while nothing is looked at ----
    dart_left_ -= dt;
    if (dart_left_ <= 0.0f) {
        dart_left_ = 0.5f + 2.2f * rnd();
        dart_yaw_ = (rnd() - 0.5f) * 0.16f;
        dart_pitch_ = (rnd() - 0.5f) * 0.07f;
    }
    float ey = (gaze_want_yaw_ - gaze_yaw_) + dart_yaw_ * gaze_w_ + hlook_eye_yaw_;      // (+ the held look's share: hold_look)
    float ep = (gaze_want_pitch_ - gaze_pitch_) + dart_pitch_ * gaze_w_ + hlook_eye_pitch_;
    ey = std::clamp(ey + tuning.eyes_hold, -0.55f, 0.55f);
    ep = std::clamp(ep, -0.35f, 0.30f);
    // (an eye moves in a few hundredths of a second: no easing to speak of)
    const float ke = 1.0f - std::exp(-dt / 0.025f);
    eye_yaw_ += (ey - eye_yaw_) * ke;
    eye_pitch_ += (ep - eye_pitch_) * ke;
    // ---- jaw and brows: a hit, dying, out of breath ----
    const float hurt = std::clamp((std::abs(flinch_pitch_) + std::abs(flinch_roll_)) / std::max(tuning.flinch, 1e-3f), 0.0f, 1.0f);
    const float speed = glm::length(glm::vec2(in.velocity.x, in.velocity.z));
    const float breath = speed > 9.5f ? 0.035f + 0.02f * std::sin(time_ * 6.0f) : 0.0f;
    spring_to(jaw_, jaw_v_, std::max({ 0.16f * hurt, 0.22f * smooth01(dying), breath, tuning.jaw_hold, in.face_jaw }), 0.06f, dt);
    spring_to(brow_, brow_v_, std::max(hurt, 0.6f * smooth01(dying)) + in.face_brow, 0.06f, dt);
    spring_to(face_lid_, face_lid_v_, std::clamp(in.face_lid, -1.0f, 1.0f), 0.10f, dt);

    const float k = std::clamp(tuning.face, 0.0f, 1.0f);
    const glm::vec3 kY(0.0f, 1.0f, 0.0f);
    for (int side = 0; side < 2; ++side) {
        // (+yaw looks right: about -Y; +pitch looks up: about +X; a lid comes down about -X)
        rotate_in_model(F.eye[side], glm::angleAxis(-eye_yaw_ * k, kY) * rot_x(eye_pitch_ * k));
        // the lids go with the eye's height, and shut
        // (the expression's lids: narrowed - the upper down, the lower up -, or wide: the upper lifted)
        const float el = face_lid_ > 0.0f ? 0.62f * face_lid_ : 0.30f * face_lid_;
        const float lu = std::max(lid_, el), ll = std::max(lid_, std::max(face_lid_, 0.0f) * 1.6f);
        rotate_in_model(F.lid_up[side], rot_x((0.6f * eye_pitch_ - 0.50f * lu) * k));
        if (F.lid_lo[side] >= 0) rotate_in_model(F.lid_lo[side], rot_x((0.3f * eye_pitch_ + 0.10f * ll) * k));
        if (F.brow[side] >= 0) pose_[size_t(F.brow[side])].t.y += 0.0045f * brow_ * k;
    }
    if (F.jaw >= 0) rotate_in_model(F.jaw, rot_x(-jaw_ * k));
}


void CharacterAnimator::feet(const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float accel) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const bool on_ground = in.grounded && !in.swimming;
    const bool full = in.lod == 0;
    const int hips = rig[Role::Hips];
    const glm::vec3 hipP(model_[size_t(hips)][3]);
    const glm::vec2 mdir = speed > 0.3f ? v_local / speed : glm::vec2(0.0f, -1.0f);
    const float w = std::clamp(tuning.foot_ik_weight, 0.0f, 1.0f);
    glm::vec3 target[2];
    float slope[2] = { 0.0f, 0.0f }, roll[2] = { 0.0f, 0.0f };
    float lowest = 0.0f, pre_drop=0.f;
    recovery_time_=std::max(0.f,recovery_time_-dt);
    if (!on_ground && (in.wants_jump || in.swimming || air_.phase!=AirPhase::Ground || in.velocity.y< -2.f)) {
        lost_support_=false;
        recovery_time_=0.f;
    }
    if (on_ground && lost_support_) {
        if (air_.phase==AirPhase::Ground && speed>.35f && speed<3.f && !in.teleported)
            recovery_time_=.23f;
        lost_support_=false;
    }
    const WalkProfile gait=walk_profile(motion_.walk);
    const float personal=motion_.walk==WalkStyle::Natural ? 0.f : motion_.weight;
    // (how much he goes the way he faces: neither to the side nor in a turn about does a leg fold further)
    const float ahead = speed > 0.1f ? smooth01((-world_to_facing(glm::vec2(in.velocity.x, in.velocity.z), in.facing_yaw).y / speed - 0.80f) / 0.15f) * (pivot_cool_ <= 0.0f ? 1.0f : 0.0f) * (1.0f - smooth01((std::abs(dyaw_) / std::max(dt, 1e-3f) - 1.5f) / 2.0f)) : 0.0f;
    bool  any_planted = false;
    for (int side = 0; side < 2; ++side) {
        const int ft = rig[side == 0 ? Role::LeftFoot : Role::RightFoot];
        glm::vec3 base(model_[size_t(ft)][3]);
        // THE SWINGING LEG OF A WALK folds as far as a person's (2027-01-01: 62 degrees and the heel 12 cm up, recorded 72 and 20): the shin
        // turned on about the knee's own hinge, the more the further it is bent already; the foot keeps its turn.
        const bool folds = tuning.swing_fold > 0.0f && on_ground && level_ && !cur_.contact[side] && ahead > 0.0f && speed > 0.4f && speed < 5.2f;
        float& fold = fold_[side][0];
        if (!folds && fold < 1e-4f) fold = fold_[side][1] = 0.0f;
        else {
            const glm::vec3 pk(model_[size_t(rig[side == 0 ? Role::LeftLeg : Role::RightLeg])][3]), thigh = pk - glm::vec3(model_[size_t(rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg])][3]), shin = base - pk;
            const glm::vec3 hinge = glm::cross(thigh, shin);
            const float sine = glm::length(hinge);
            if (sine > 1e-5f) {
                const float bend = std::atan2(sine, glm::dot(thigh, shin));
                // (a runner's further up still - recorded joggers fold to 111 degrees, the takes to 96; the sprint's takes have their own form)
                const float runs = smooth01((speed - 2.0f) / 0.8f);
                const float more = !folds ? 0.0f : ahead * tuning.swing_fold * (1.0f + 0.6f * runs) * smooth01((bend - glm::mix(0.30f, 1.00f, runs)) / glm::mix(0.95f, 0.75f, runs)) * smooth01((glm::mix(1.50f, 2.20f, runs) - bend) / 0.35f) * smooth01((speed - 0.4f) / 0.4f) * (1.0f - smooth01((speed - 4.4f) / 0.8f));
                spring_to(fold, fold_[side][1], more, 0.030f, dt);      // (it grows from the lift-off on: there at once, the knee snapped; gone as the foot lands, or the foot slides as the knee gives it back)
                base = pk + glm::angleAxis(std::max(fold, 0.0f), hinge / sine) * shin;
            }
        }
        base.y += pelvis_drop_;                // (the crouch's and the landing's hips drop is taken by the knees, not the feet)
        if (!on_ground && jump_.t >= 0.0f) { base.y += (jump_.hips + jump_.foot[side]) * tuning.jump_pose; base.z += jump_.back * tuning.jump_pose; }      // (jumping: the feet stay behind, then are drawn up - jump_pose.h)
        glm::vec3 t = base;
        // Stride warp: the feet reach further along the way the character goes, so a foot on the
        // ground travels back under the body as fast as the ground does. A leg is only so long:
        // where the stride asks for more, the foot leaves the ground (it rises on the circle the
        // leg can reach) instead of being dragged over it. Contact gets shorter and the step gets a
        // flight, which is what running faster is. The hips come down a little to lengthen it.
        glm::vec2 rel(t.x - hipP.x, t.z - hipP.z);
        if (std::abs(foot_warp_) > 1e-4f) {           // (the warp beyond the hips': the feet step along the real way - lower_body)
            const glm::vec3 r3 = quat_yaw(foot_warp_) * glm::vec3(rel.x, 0.0f, rel.y);
            rel = glm::vec2(r3.x, r3.z);
        }
        // (2026-12-12, "gait6") THE RUN'S STANCE WIDTH: the captured runs set the feet 2 cm either side of the hips' line and a
        // planted foot crossed to the other side in 9 - 18 % of the frames - from behind, a run on a tightrope. Each foot is kept
        // at least step_half_min out from the line of travel, on its own side (swing and plant alike: the path stays whole),
        // from 2.2 m/s, fully at 3 (the walks stand 18 cm wide of their own), and not while the body turns fast (the sideways way
        // swings with it: a walking turn about slid 1.2 -> 3.5 cm/s)
        if (tuning.step_half_min > 0.0f && speed > 2.2f && !in.swimming && level_) {      // (level ground: on the 10-degree ramp it slid 1.4 -> 2.1 cm/s in the lab)
            const glm::vec2 n(-mdir.y, mdir.x);                          // (to the right of the way it goes)
            const float sgn = side == 0 ? -1.0f : 1.0f;
            const float out = sgn * glm::dot(rel, n);
            const float k = smooth01((speed - 2.2f) / 0.8f) * (1.0f - smooth01((std::abs(yaw_rate_) - 1.0f) / 2.0f));
            // (set in the swing, kept from touchdown to lift-off: a planted foot's offset changing with the pace slid it sideways -
            //  the 10-degree ramp 1.4 -> 2.1 cm/s in the lab)
            if (!cur_.contact[side]) wide_off_[side] = out < tuning.step_half_min ? n * (sgn * (tuning.step_half_min - out) * k) : glm::vec2(0.0f);
            rel += wide_off_[side];
        } else {
            // (A WALK'S the other way, 2027-01-01: the takes' performers are slighter than the game's people, and on the game's hips their feet
            //  came down 19 - 21 cm apart - recorded people of that build have 8 - 11 - 16. In the swing, kept on the ground, as above.)
            if (!cur_.contact[side]) {
                wide_off_[side] = glm::vec2(0.0f);      // (off from the next swing; a planted foot keeps its place)
                if (tuning.step_in > 0.0f && speed > 0.4f && !in.swimming) {
                    const glm::vec2 n(-mdir.y, mdir.x);
                    const float sgn = side == 0 ? -1.0f : 1.0f, out = sgn * glm::dot(rel, n);
                    const float k = smooth01((speed - 0.4f) / 0.4f) * (1.0f - smooth01((speed - 2.0f) / 0.6f)) * smooth01((std::abs(mdir.y) - 0.75f) / 0.2f) * (1.0f - smooth01(aim_w_)) *
                                    (1.0f - smooth01(2.0f * in.crouch)) * (1.0f - smooth01((std::abs(yaw_rate_) - 1.0f) / 2.0f));
                    wide_off_[side] = n * (-sgn * std::min(tuning.step_in * k, std::max(out - tuning.step_in_least, 0.0f)));
                }
            }
            rel += wide_off_[side];
        }
        if (full && in.has_future && on_ground && !cur_.contact[side] && speed>.45f && speed<3.f) {
            const float reversing=smooth01((-glm::dot(v_local,in.future.vel_end)/std::max(.1f,speed*glm::length(in.future.vel_end))-.3f)/.5f);
            const float swing=smooth01((base.y-.08f)/.10f);
            const glm::vec2 right(-mdir.y,mdir.x);
            const float sign=side ? 1.f : -1.f;
            const float inward=std::clamp(.065f-sign*glm::dot(rel,right),0.f,.10f);
            const float shorten=std::clamp(1.f-stride_,0.f,.2f)*(1.f-personal);
            rel+=swing*(right*(sign*inward*reversing)-mdir*(glm::dot(rel,mdir)*shorten));
        }
        if (personal>0.f) {
            // Shorten the path along travel only. The stance width and
            // world lock are independent of how quickly this person steps.
            rel-=mdir*(glm::dot(rel,mdir)*std::max(0.f,1.f-stride_)*personal);
            if (!cur_.contact[side]) {
                // Add clearance in mid-swing. Ease off before heel strike.
                const float arc=smooth01((base.y-.095f)/.080f);
                t.y+=gait.lift*arc*personal*std::clamp(lock_[side].free_w,0.f,1.f);      // (from the lift-off on)
            }
        }
        if (stride_ > 1.0f) {
            const int up = rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg], lo = rig[side == 0 ? Role::LeftLeg : Role::RightLeg];
            const glm::vec3 pu = glm::vec3(model_[size_t(up)][3]) + glm::vec3(0.0f, pelvis_ik_, 0.0f);
            const float reach = (glm::length(glm::vec3(model_[size_t(lo)][3]) - glm::vec3(model_[size_t(up)][3])) +
                                 glm::length(base - glm::vec3(model_[size_t(lo)][3]))) * 0.985f;
            // (measured from under the foot's own hip joint: the width of the stance is not stride)
            rel += mdir * (glm::dot(glm::vec2(t.x - pu.x, t.z - pu.z), mdir) * (stride_ - 1.0f));
            glm::vec2 d(hipP.x + rel.x - pu.x, hipP.z + rel.y - pu.z);
            float dl = glm::length(d);
            const float cap = tuning.stride_reach * reach;
            if (dl > cap) {
                d *= cap / dl;
                rel = glm::vec2(pu.x + d.x - hipP.x, pu.z + d.y - hipP.z);
                dl = cap;
            }
            // (the circle of a leg that keeps a bend in the knee - a leg driven to its full length
            // snaps straight and back - or of the leg as long as the capture has it at this moment)
            const float own = std::min(glm::length(base - glm::vec3(model_[size_t(up)][3])), reach);
            const float allow = std::max(tuning.stride_leg * reach, own);
            t.y = std::max(t.y, pu.y - std::sqrt(std::max(allow * allow - dl * dl, 0.0f)));
        }
        if (full && on_ground && side==recovery_side_ && recovery_time_>0.f && !cur_.contact[side]) {
            const float arc=std::sin(kPi*recovery_time_/.23f);
            rel+=mdir*(.045f*arc);
            t.y+=.035f*arc;
        }
        // A FIGHTER'S FEET (2027-01-01): on film nobody aims standing with his feet side by side - the support side's is a foot ahead, the
        // other a little back. The place changes at once and the held foot steps to it (STEPS below); moving, it eases away.
        {
            const bool aims = tuning.aim_stance > 0.0f && full && on_ground && held_ == HeldItem::Rifle && !in.first_person && aim_w_ > 0.5f && speed < 0.15f &&
                              glm::length(in.desired_velocity) < 0.1f && in.crouch < 0.1f && !in.kneel && !in.seated && in.dying <= 0.0f && in.action_clip < 0 && in.base_override == nullptr;
            glm::vec2 place = aims ? tuning.aim_stance * (side == 0 ? glm::vec2(-0.010f, -0.135f) : glm::vec2(0.020f, 0.080f)) : glm::vec2(0.0f);
            // (on a slope too; not onto another tread or over an edge)
            if (aims && in.ground_height) {
                const glm::vec3 at(hipP.x + rel.x, 0.0f, hipP.z + rel.y);
                if (std::abs(ground_at(in, at + glm::vec3(place.x, 0.0f, place.y)) - ground_at(in, at)) > 0.07f) place = glm::vec2(0.0f);
            }
            if (in.teleported || (lock_[side].on && speed < 0.15f)) stance_[side] = place;
            else if (lock_[side].step < 0.0f || speed >= 0.15f) stance_[side] += (place - stance_[side]) * (1.0f - std::exp(-dt / 0.10f));
            rel += stance_[side];
        }
        t.x = hipP.x + rel.x;
        t.z = hipP.z + rel.y;
        // Foot lock: a foot the capture has on the ground stays where it stands in the world
        // (on what it stands on, if that moves); let go, the difference eases away. Never in
        // the air, at speed, or through a hard start or stop: that would pull like rubber.
        Lock& lk = lock_[side];
        // The extra height from stride warp can change discontinuously on
        // a cut. Limit that correction only, never the captured swing or floor.
        float extra = t.y-base.y;
        if (lk.have_drawn && !in.teleported && on_ground) {
            // Leave room for fast toe clearance but settle back at 2.4 m/s.
            extra = std::clamp(extra, lk.stride_lift-2.4f*dt, lk.stride_lift+7.5f*dt);
            t.y = base.y+extra;
        }
        lk.stride_lift = extra;
        // (a pivot: the body accelerating hard - see pivot_break below)
        // (2026-12-12, "gait4") THE PLANT PIVOT OF A TURN ABOUT: the body spinning (its yaw rate over pivot_yaw_rate, fully at
        // twice half of it) is a pivot too - the planted foot is held through it whatever the legs' warp does (the body turns over
        // it), and let go far behind it steps instead of sliding back (pivot_step_min)
        const bool walking_turn = tuning.balance_walk && level_ && in.face_travel && speed>1.f &&
                                  speed<2.5f && glm::length(in.desired_velocity)>.65f && glm::length(in.desired_velocity)<2.6f;
        const float pivot_rate = walking_turn && tuning.pivot_yaw_rate<=0.f ? 7.f : tuning.pivot_yaw_rate;
        const float spin = std::max(pivot_rate > 0.0f ? smooth01((std::abs(yaw_rate_) - 0.5f * pivot_rate) / (0.5f * pivot_rate)) : 0.0f,
                                    pivot_turn_ > 0.0f ? 1.0f : 0.0f);      // (a turn about's plant pivot: lower_body)
        const float pivot = std::max(smooth01((accel - tuning.pivot_accel) / std::max(tuning.pivot_accel, 1e-3f)), spin);
        const float warp_limit = glm::mix(glm::mix(tuning.lock_max_warp_rate, std::max(tuning.pivot_warp_rate, tuning.lock_max_warp_rate), pivot), 1e4f, spin);
        const bool want = full && tuning.foot_lock && cur_.contact[side] && on_ground && air_.phase == AirPhase::Ground &&
                          speed < tuning.foot_lock_max_speed && accel < tuning.foot_lock_max_accel &&
                          std::abs(warp_rate_) < warp_limit;
        const glm::vec3 tw = in.position + model_to_world_vec(t, in.facing_yaw);
        // STEPS (standing: a turn in place, a shift of the stance): a held foot that has fallen
        // behind its place is not dragged there - it is lifted and set down at it, one foot at a
        // time. The lift comes first and the foot travels while it is up.
        const bool standing = full && on_ground && tuning.foot_lock && speed < 1.0f && air_.phase == AirPhase::Ground && in.dying <= 0.0f;
        float lift = 0.0f;
        // A start may interrupt a standing adjustment. Replant at the last
        // displayed position before the root begins its rapid change of yaw.
        if (lk.step>=0.f && lk.from_rest && !lk.quick && want && lk.have_drawn && speed>.25f &&
            glm::length(in.desired_velocity)>2.f && in.face_travel) {
            glm::vec3 correction=lk.drawn-tw;
            correction.y=0.f;
            if (glm::length(correction)<.24f) {
                lk.step=-1.f;
                lk.off=correction;
                lk.landing_lift=lk.last_lift;
                lk.interrupted=.40f;
                lk.broken=false;
            }
        }
        if (lk.step >= 0.0f) {
            lk.step += dt / std::max(lk.quick ? std::max(tuning.recover_step_time, glm::length(lk.step_from) / std::max(tuning.recover_step_speed, 0.1f)) : tuning.step_time, 0.05f);   // (a long way back takes longer: round 3)
            const float s = std::min(lk.step, 1.0f);
            // (the foot holds its place in the world until it lifts, then travels: measured from the held
            //  point each frame - a fixed offset carried it along with the pose for the first frames)
            glm::vec3 hold = lk.world - tw;
            hold.y = 0.0f;
            // (lifted for the way it has to go NOW: the body may turn on after it began - 22 cm at the lift of 5 is a drag)
            if (glm::length(hold) > glm::length(lk.step_from)) lk.step_from = hold;
            lk.off = hold * (1.0f - smooth01((s - 0.12f) / std::max(tuning.step_plant - 0.12f, 0.1f)));
            lk.off_v = glm::vec3(0.0f);
            // A stance adjustment needs clearance before the foot moves across the
            // ground. Ease the toe off, carry it clear, then lower it onto the plant.
            const float arc = lk.quick || !lk.from_rest ? std::sin(kPi*s) :
                smooth01(s/.29f) * smooth01((1.f-s)/.34f);
            lift = std::min(tuning.step_height, .025f + .45f*glm::length(lk.step_from)) * arc;
            // THE STEP LANDS IN THE WORLD (2026-12-25). Its way is done at step_plant; for the rest of it the foot was put where the
            // pose has it - carried along with the body, sole down, until the next frame's hold: the slide of every start, stop,
            // kerb and turn on the spot (60 - 350 cm/s for three to five frames).
            const bool down = want && s >= tuning.step_plant;
            // (begun standing, and the body sets off: finished as a quick one - given up in the middle, the rest of its way was a drag)
            if (!standing && !lk.quick && on_ground && cur_.contact[side]) lk.quick = true;
            if (down || lk.step >= 1.f || (!standing && !lk.quick) || !on_ground) {
                if (on_ground) lk.landing_lift = lift;
                lk.step = -1.f;
                lk.quick = lk.from_rest = false;
                if (down) {      // (where it is drawn, what it is still carried by included)
                    const glm::vec3 c = model_to_world_vec(glm::vec3(lk.carry.x, 0.0f, lk.carry.z), in.facing_yaw);
                    lk.on = true; lk.broken = false;
                    lk.off += c;
                    lk.world = tw + lk.off;
                    lk.carry.x = lk.carry.z = lk.carry_v.x = lk.carry_v.z = 0.0f;
                }
            }
        } else {
        // (a lock given up because the body turned or was pushed away is taken up again where the
        // foot now stands, once the body is at rest)
        if (!want || (speed < 0.2f && std::abs(yaw_rate_) < 0.3f && glm::length(lk.off) < 0.02f)) lk.broken = false;
        if (lk.on) lk.world += in.ground_velocity * dt;
        {
            const int toe = rig[side == 0 ? Role::LeftToe : Role::RightToe];
            const float pace = tuning.roll_over * (1.0f - smooth01((speed - 2.4f) / 0.8f));
            if (toe >= 0 && pace > 0.0f && full && in.base_override == nullptr) {
                // (with the heel well up only - set down flat or on the heel, the ankle is what stands still; and no more than the ankle comes
                //  nearer the ball as seen from above: a turn of the foot is none)
                const glm::vec3 to = model_to_world_vec(glm::vec3(model_[size_t(toe)][3]) - glm::vec3(model_[size_t(ft)][3]), in.facing_yaw);
                const float far_ = glm::length(glm::vec2(to.x, to.z));
                if (!lk.on || !lk.sole_had) lk.sole_low = base.y; else lk.sole_low = std::min(lk.sole_low, base.y);
                const float up = pace * smooth01((base.y - lk.sole_low - 0.03f) / 0.03f);
                if (lk.on && lk.sole_had && up > 0.0f && far_ > 0.02f) lk.world += glm::vec3(to.x, 0.0f, to.z) * (up * std::clamp(lk.sole_far - far_, 0.0f, 0.03f) / far_);
                lk.sole_far = far_; lk.sole_had = on_ground && !in.teleported;
            } else lk.sole_had = false;
        }
        if (want && !lk.on && !lk.broken) {
            lk.on = true; lk.world = tw + lk.off; lk.off_v = glm::vec3(0.0f);
            // TOUCHDOWN (round 3, 2026-12-02): held where it was drawn the frame before - the pose's foot often still moves on the
            // frame the capture sets it down (after a clip change, a warp), and that frame was the worst planted slide of a
            // strafe flip, 2.6 m/s. The difference (a few cm) is the offset, eased away when the foot lifts.
            // (at most touchdown_share of what the lock may lag at this pace: a whole frame at a sprint is 11 cm, past the
            //  lock's own limit there - it let go, and the steady sprint slid 0.55 m/s)
            if (tuning.touchdown && lk.have_drawn) {
                glm::vec3 d = lk.drawn - lk.world;
                d.y = 0.0f;
                const float dl = glm::length(d);
                const float most = std::max(tuning.touchdown_share * glm::mix(tuning.foot_lock_break, tuning.foot_lock_break_fast, std::clamp((speed - 2.5f) / 3.0f, 0.0f, 1.0f)),
                                            glm::length(glm::vec2(lk.carry.x, lk.carry.z)) > 0.01f ? glm::length(glm::vec2(lk.carry.x, lk.carry.z)) + tuning.carry_plant : 0.0f);      // (still carried: it stands where it is)
                const float take = dl > 1e-5f ? std::min(dl, most) / dl : 1.0f;
                lk.world += d * take;
                // (what the plant did not take of a carried foot still dies away: dropped, it was a jump of its whole length)
                const float was = glm::length(glm::vec2(lk.carry.x, lk.carry.z)), left = dl * (1.0f - take);
                const glm::vec3 r = left > 1e-5f ? world_to_model_vec(d, in.facing_yaw) * ((1.0f - take) * std::min(1.0f, was / left)) : glm::vec3(0.0f);
                lk.carry.x = r.x; lk.carry.z = r.z;
                lk.carry_v.x = lk.carry_v.z = 0.0f;
            }
        }
        if (lk.on) {
            lk.off = lk.world - tw;
            lk.off.y = 0.0f;
            // (standing, a foot steps long before it would be let go: the far limit is for a push)
            const float brk0 = standing && tuning.turn_in_place ? std::max(tuning.foot_lock_break, .40f)
                             : glm::mix(tuning.foot_lock_break, tuning.foot_lock_break_fast, std::clamp((speed - 2.5f) / 3.0f, 0.0f, 1.0f));
            // (2026-12-02) THE PLANT OF A CHANGE OF DIRECTION: while the body is turned round hard (a strafe flip,
            // a reversal, a cut at a run) the foot on the ground is the one it pushes off from - held up to
            // pivot_break instead of the short break of a steady gait, then a recovery step if still far behind.
            const float reach_limit = tuning.balance_walk && !in.first_person && !in.base_override &&
                level_ && !walking_turn && std::abs(in.view_yaw_rate)<.5f && std::abs(yaw_rate_)>1.f && glm::length(in.desired_velocity)>3.f ? std::min(tuning.pivot_break,.30f) : tuning.pivot_break;
            const float brk = std::max(brk0, reach_limit * pivot);
            // (and a held foot goes no further from its hip than a leg reaches: held past it the knee snapped
            //  straight and round - 86 rad/s through a sprint reversal, vibe_animbench moves)
            bool overreach = false;
            if (tuning.lock_reach > 0.0f) {
                const int up = rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg], lo = rig[side == 0 ? Role::LeftLeg : Role::RightLeg];
                const glm::vec3 pu = glm::vec3(model_[size_t(up)][3]);
                const float leg = glm::length(glm::vec3(model_[size_t(lo)][3]) - pu) + glm::length(base - glm::vec3(model_[size_t(lo)][3]));
                const glm::vec3 held = t + world_to_model_vec(lk.off, in.facing_yaw);
                overreach = glm::length(glm::vec2(held.x - pu.x, held.z - pu.z)) > tuning.lock_reach * leg;
            }
            if (!want || glm::length(lk.off) > brk || overreach) {
                lk.on = false; lk.broken = want && speed < 0.2f;     // (moving: taken up again at once - or the recovery step below)
                // RECOVERY STEP (2026-12-01): a held foot let go far from where the pose has it (a clip
                // switch, a hard stop or reversal) is lifted and set down there, not slid over the ground
                // (the release spring dragged it at up to 6 m/s through a stop).
                // (through a pivot even a short lag is stepped out: let slide back, it showed as 2 m/s skates)
                // (and at rest any lag worth seeing: let go under a body still turning, the foot rode round with it flat on the floor)
                const float rmin = std::min(glm::mix(tuning.recover_step_min, tuning.pivot_step_min, pivot), speed < 0.2f ? 0.04f : 1.0f);
                if (full && on_ground && cur_.contact[side] && glm::length(lk.off) > rmin) {
                    lk.step = 0.0f; lk.step_from = lk.off; lk.quick = true; lk.broken = false;
                }
            }
        }
        // (not a step a start has just cut short and set down: lifted again at once, it crossed the ground low)
        if (lk.on && standing && tuning.turn_in_place && lk.interrupted <= 0.0f && lock_[side ^ 1].step < 0.0f) {
            const float trig = legs_turning_ ? (support_pivot_==side ? .052f : .045f) : still_t_ > 0.6f ? 0.06f : tuning.step_trigger;
            if (glm::length(lk.off) > trig) {
                lk.on=false; lk.broken=false; lk.step=0.f; lk.step_from=lk.off;
                lk.from_rest=glm::length(in.desired_velocity)<.25f;
            }
        }
        if (!lk.on && lk.step < 0.0f) decay_spring(lk.off, lk.off_v, tuning.foot_release_halflife, dt);
        }
        // (round 3) A FOOT NOT HELD STAYS WITHIN REACH: stepping back from a lag, or easing back after a let-go, the offset keeps
        // the foot within lock_reach of its hip (or no further than the pose has it). Held in the world through the first of a
        // recovery step while the body ran on, the leg was stretched to 1.26 times its length and the knee snapped as the foot
        // came back, 44 - 49 rad/s through a start (vibe_animbench moves, real-asset test).
        // (not the let-go feet of a sprint, from 5 m/s: their stride is longer than that - pulled in, a steady sprint slid
        //  0.18 m/s; only in the air - the swing - or only in a recovery step, the sideways sprint's knee went 52 - 78 rad/s)
        if (tuning.reach_keep && !lk.on && (speed < 5.0f || (lk.step >= 0.0f && !cur_.contact[side])) && tuning.lock_reach > 0.0f && glm::dot(lk.off, lk.off) > 1e-8f) {
            const int up = rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg], lo = rig[side == 0 ? Role::LeftLeg : Role::RightLeg];
            const glm::vec3 pu = glm::vec3(model_[size_t(up)][3]);
            const float leg = glm::length(glm::vec3(model_[size_t(lo)][3]) - pu) + glm::length(base - glm::vec3(model_[size_t(lo)][3]));
            const glm::vec3 held = t + world_to_model_vec(lk.off, in.facing_yaw);
            const glm::vec2 h(held.x - pu.x, held.z - pu.z), a(t.x - pu.x, t.z - pu.z);
            const float most = std::max(tuning.lock_reach * leg, glm::length(a)), hl = glm::length(h);
            if (hl > most) {
                const glm::vec2 e = h * (1.0f - most / hl);      // (at once: eased in over 1/15 s the knee went 78 rad/s)
                lk.off -= model_to_world_vec(glm::vec3(e.x, 0.0f, e.y), in.facing_yaw);
            }
        }
        // (a stepping foot is as high as the way it has gone and still has to go asks for: the reach above may pull it off its
        //  place before the step's own lift has come, and it crossed the ground sole down - 2.6 - 4.5 m/s at a landing's edge)
        if (lk.step >= 0.0f && tuning.step_clear > 0.0f) {
            glm::vec3 gone = lk.world - tw - lk.off;
            gone.y = 0.0f;
            const float way = std::min(glm::length(gone), glm::length(lk.off));
            lift = std::max(lift, std::min(tuning.step_height, tuning.step_clear * way));
        }
        lk.drawn = tw + lk.off;            // (TOUCHDOWN above: where it was drawn)
        dbg_.lock_lag[side] = glm::length(lk.off);
        lk.have_drawn = true;
        t += world_to_model_vec(lk.off, in.facing_yaw) * w;
        // A new stride can interrupt a weight shift while the toe is still up.
        // Carry the remaining height into the stride, even if it takes a quick step.
        if (!on_ground) lk.landing_lift=0.f;
        lk.landing_lift=std::max(0.f,lk.landing_lift-std::min(1.6f,.15f+22.f*lk.landing_lift)*dt);      // (the last of it gently: let down at 1.6 m/s to the floor, the knee stopped with a snap)
        lk.last_lift=std::max(lift,lk.landing_lift);
        t.y += lk.last_lift * w;
        // The ground under the foot: up a step or a slope, down into a dip, within reach.
        if (!lk.on || !on_ground || !full || !in.ground_height) lk.surface_valid=false;
        float tread=0.f;
        float g = 0.0f;
        if (full && on_ground && in.ground_height) {
            // (ground further away than a leg can follow is a drop or a wall beside the foot, not
            // something to stand on: the foot stays level with the body)
            g = ground_at(in, t);
            if (lk.on && lk.surface_valid) {
                lk.surface_y+=in.ground_velocity.y*dt;
                const float anchor=lk.surface_y-in.position.y;
                const float delta=std::abs(anchor-g);
                if (delta>.065f && delta<.32f && std::abs(anchor)<tuning.foot_ground_range)
                    g=anchor;
                else lk.surface_y=in.position.y+g;
            } else lk.surface_y=in.position.y+g;
            lk.surface_valid=lk.on;
            const float reach = std::max(tuning.foot_ground_range,0.f);
            const auto follow = [reach](float h) {
                return 1.f-smooth01((std::abs(h)-.75f*reach)/std::max(.25f*reach,1e-5f));
            };
            const float influence = follow(g);
            if (influence>0.f && cur_.contact[side]) {
                const float gt = ground_at(in, t + glm::vec3(0.0f, 0.0f, -0.16f));
                const float toe = std::min(influence, follow(gt));
                if (toe > 0.f) slope[side] = toe * sole_tilt(g, gt, .16f, .5f, [&] {
                    return ground_at(in, t + glm::vec3(0.f, 0.f, -.08f));
                });
                // (and across: a foot on a side slope rolls with it, the sole flat on the ground)
                const float gs = ground_at(in, t + glm::vec3(0.10f, 0.0f, 0.0f));
                const float across = std::min(influence, follow(gs));
                if (across > 0.f) roll[side] = across * sole_tilt(g, gs, .10f, .4f, [&] {
                    return ground_at(in, t + glm::vec3(.05f, 0.f, 0.f));
                });
            }
            // Look ahead from each free ankle on uneven ground. Probe
            // width and midpoint only when the projected landing is higher.
            if (tuning.balance_walk && !level_ && !in.first_person && !in.base_override &&
                !lk.on && !cur_.contact[side] && speed>.35f && speed<4.f && influence>.95f) {
                const glm::vec3 step=glm::vec3(mdir.x,0,mdir.y)*std::clamp(.14f*speed,.18f,.42f);
                const float rise=ground_at(in,t+step)-g;
                if (rise<-.07f && rise>-.36f && cur_.contact[1-side] &&
                    std::abs(ground_at(in,t+.5f*step)-g)<.04f)
                    pre_drop=std::min(.032f,-rise*.13f);
                if (rise>.055f && rise<=.45f) {
                    const glm::vec3 width=glm::vec3(-mdir.y,0,mdir.x)*(side ? .065f : -.065f);
                    const float middle=ground_at(in,t+.5f*step)-g;
                    const float beside=ground_at(in,t+step+width)-g;
                    tread=tread_clearance(rise,middle,beside);
                    if (tread>0.f && std::abs(ground_at(in,t+.75f*step)-g-rise)<.035f)
                        tread=std::min(.10f,tread*1.16f);
                }
            }
            g *= influence;
            // (a heel already swung up behind the body needs no lift for the hill it leaves: AnimTuning::heel_ground)
            if (g > 0.0f && !lk.on)
                g *= 1.0f - tuning.heel_ground * smooth01((base.y - 0.16f) / 0.30f) * smooth01(-(t.x * mdir.x + t.z * mdir.y) / 0.30f);
        }
        spring_to(lk.ground, lk.ground_v, g, 0.05f, dt);
        // (the sole's tilt eased too: it came and went with the capture's contact flag in one frame
        //  - 50 rad/s at the ankle running up a 20 degree slope, vibe_animbench moves)
        spring_to(lk.pitch, lk.pitch_v, slope[side], 0.05f, dt);
        spring_to(lk.roll, lk.roll_v, roll[side], 0.05f, dt);
        slope[side] = lk.pitch;
        roll[side] = lk.roll;
        // Lift through the middle of the swing only. Use the captured
        // ankle height as a phase signal so touchdown stays in place.
        const float swing = lk.on ? 0.f : smooth01((base.y-.10f)/.13f);
        spring_to(lk.tread,lk.tread_v,tread,.035f,dt);
        t.y += (lk.ground + std::max(balance_.clearance,lk.tread)*swing) * w;
        // (the hips follow the lower of the feet that STAND - a swinging foot over a slope is no reason to
        //  drop them: running up a 20 degree ramp the hips went down and up 20 cm a step, 48 rad/s at the knee)
        if (cur_.contact[side] || speed < 1.0f) { lowest = std::min(lowest, lk.ground * w); any_planted = true; }
        lk.interrupted=std::max(0.f,lk.interrupted-dt);
        // THE FREE FOOT IS CARRIED (AnimTuning::carry_accel_walk): its own place plus what is left of the jumps it did not follow.
        // (TOUCHDOWN above takes it into the foot's place on the ground.)
        if (tuning.carry_accel_walk > 0.0f && full && on_ground && air_.phase == AirPhase::Ground && lk.carried && dt > 1e-4f) {
            decay_spring(lk.carry, lk.carry_v, tuning.carry_halflife, dt);
            t += lk.carry;
            {
                const glm::vec3 v = (t - lk.previous_target) / dt;      // (previous_delta: m/s)
                glm::vec3 dv = v - lk.previous_delta;
                if (lk.on) dv = glm::vec3(0.0f, std::min(dv.y, 0.0f), 0.0f);      // (held: where it stands is the ground's to say, but it is let down on it, not dropped - 3 cm in a frame; 2027-01-02)
                if (cur_.contact[side] && dv.y > 0.0f) dv.y = 0.0f;     // (a foot leaving the ground late gets off it at once: held back it scrapes)
                const float most = glm::mix(level_ ? tuning.carry_accel_walk : std::max(tuning.carry_accel_walk, 130.0f) /* (stairs, a slope: the next tread does not wait) */, tuning.carry_accel_run, std::clamp((speed - 1.5f) / 4.0f, 0.0f, 1.0f)) * dt, l = glm::length(dv);
                if (l > most) {
                    const glm::vec3 back = dv * (most / l - 1.0f);
                    t += back * dt;
                    lk.carry += back * dt;
                    lk.carry_v += back;
                    if (const float cl = glm::length(lk.carry); cl > tuning.carry_max) {      // (no further behind than this)
                        const glm::vec3 n = lk.carry / cl;
                        t -= n * (cl - tuning.carry_max);
                        lk.carry = n * tuning.carry_max;
                        lk.carry_v -= n * std::max(glm::dot(lk.carry_v, n), 0.0f);
                    }
                }
            }
            const glm::vec3 c = model_to_world_vec(lk.carry, in.facing_yaw);      // (drawn there: what a touchdown takes hold of)
            lk.drawn += glm::vec3(c.x, 0.0f, c.z);
        } else lk.carry = lk.carry_v = glm::vec3(0.0f);
        lk.previous_delta = lk.carried && dt > 1e-4f ? (t - lk.previous_target) / dt : glm::vec3(0.0f);
        lk.carried = true;
        lk.previous_target = t;
        target[side] = t;
        dbg_.locked[side] = lk.on;
        dbg_.foot_target[side] = t;
    }
    // Pelvis compensation: when a foot has to go down, the hips go with it so the other leg is not
    // stretched; and a long stride is taken lower.
    // Hold the previous support through the flight phase of a running
    // stride only. In real flight the spring returns the hips to neutral.
    if (!on_ground || !full || !in.ground_height) lowest = 0.f;
    else if (!any_planted) lowest = pelvis_ik_target_;
    if (any_planted) lowest-=pre_drop;
    pelvis_ik_target_ = lowest;
    if (on_ground) lowest -= std::clamp((stride_ - 1.0f) * tuning.stride_drop, 0.0f, tuning.max_stride_drop);
    // THE BODY SINKS INTO A LEG THAT IS USED UP (2026-12-25). Coming to rest over feet still held well behind or before it, the leg
    // stood stiff at its full length and its foot scraped after the body: the hips give those few centimetres instead.
    if (full && on_ground && !in.first_person && tuning.sink_max > 0.0f && speed < 3.0f) {
        float sink = 0.0f;
        for (int side = 0; side < 2; ++side) {
            if (!lock_[side].on) continue;
            const glm::vec3 pu(model_[size_t(rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg])][3]), pl(model_[size_t(rig[side == 0 ? Role::LeftLeg : Role::RightLeg])][3]),
                            pf(model_[size_t(rig[side == 0 ? Role::LeftFoot : Role::RightFoot])][3]);
            const float reach = tuning.sink_reach * (glm::length(pl - pu) + glm::length(pf - pl)), flat = glm::length(glm::vec2(target[side].x - pu.x, target[side].z - pu.z));
            const float high = std::sqrt(std::max(reach * reach - flat * flat, 0.0f));      // (as high over the foot as the hip may be)
            // (only for a foot held away from its place: a straight leg as it was captured is nothing to give in to)
            sink = std::max(sink, std::min(pu.y + lowest - target[side].y - high, tuning.sink_max) * smooth01((glm::length(lock_[side].off) - 0.05f) / 0.08f));
        }
        lowest -= sink * (1.0f - smooth01((speed - 1.0f) / 2.0f));
    }
    spring_to(pelvis_ik_, pelvis_ik_v_, lowest, 0.08f, dt);
    // Compress after computing locks so the extra knee bend cannot change
    // the stride limit and force a planted foot to release early.
    float offset = pelvis_ik_ - balance_.load.x;
    // Both ankle targets are fixed now. Settle into heel strike and
    // travel over the planted leg during single support.
    float shift = gait.sway*motion_.support*personal + motion_.change.body.y*w + tuning.bank_hips*bank_*w;
    offset-=motion_.change.body.x*w;
    if (in.player_motion && !in.first_person && !in.base_override && on_ground) {
        const glm::vec3 load=player_.load*w*(1.f-.8f*smooth01(aim_w_));
        shift-=.017f*load.x;
        offset-=.014f*load.y+.034f*load.z+.012f*std::abs(load.x);
    }
    offset-=gait.sink*(1.f-.7f*motion_.support*motion_.support)*personal;
    // (walking with a gun up: the strafe takes go at 0.88 legs, people on film at 0.95 - docs/systems/gameplay.md "Measured on real film")
    if (full && on_ground && !in.first_person && held_ == HeldItem::Rifle)
        offset += tuning.aim_walk_up * w * smooth01(aim_w_) * smooth01((speed-.3f)/.9f) * (1.f-smooth01((speed-2.6f)/1.f)) * (1.f-smooth01(2.f*in.crouch)) * (1.f-smooth01(kneel_.u));
    if (reaction_.active() && on_ground && !in.first_person && air_.phase==AirPhase::Ground) {
        // Move the hips only after capturing both ankle targets. The other
        // leg takes the weight while the original stride continues.
        const float amount=w*(1.f-smooth01(in.injury.low))*(1.f-smooth01(in.fall_phase))*
                           (1.f-.52f*smooth01(speed/5.f));
        const float sink=std::min(amount*reaction_.sink(),std::max(0.f,hipP.y+offset-.42f));
        shift=amount*reaction_.shift()*smooth01(sink/.022f);
        offset-=sink;
    }
    if (std::abs(offset)+std::abs(shift) > 1e-4f) {
        pose_[size_t(hips)].t.y += offset;
        if (shift!=0.f) {
            const int parent=rt.skeleton().parents[hips];
            const glm::vec3 delta(shift,0,0);
            pose_[size_t(hips)].t += parent<0 ? delta : glm::transpose(glm::mat3(model_[parent]))*delta;
        }
        rt.local_to_model(*ctx_, pose_, model_, hips);
    }
    for (int side = 0; side < 2; ++side) {
        const int up = rig[side == 0 ? Role::LeftUpLeg : Role::RightUpLeg], lo = rig[side == 0 ? Role::LeftLeg : Role::RightLeg],
                  ft = rig[side == 0 ? Role::LeftFoot : Role::RightFoot];
        // Which way the knee points: as the capture has it while its leg is bent; a leg the capture
        // has (nearly) straight says nothing about that - its knee lies on the line from hip to
        // foot, and whatever is left over swings round from frame to frame once the foot is moved.
        // There the knee points where the hips face.
        const glm::vec3 pa(model_[size_t(up)][3]), pk(model_[size_t(lo)][3]), pf(model_[size_t(ft)][3]);
        const float leg = glm::length(pk - pa) + glm::length(pf - pk);
        const float straight = smooth01((glm::length(pf - pa) / std::max(leg, 1e-4f) - 0.90f) / 0.07f);
        const glm::vec3 fwd = glm::mat3(model_[size_t(hips)]) * glm::vec3(0.0f, 0.0f, -1.0f);
        glm::vec3 own = pk - (pa + pf) * 0.5f;
        const float own_len = glm::length(own);
        own = own_len > 1e-4f ? own / own_len : fwd;
        const glm::vec3 knee = glm::mix(own, fwd, straight);
        // Sprint strides reach full extension much faster. Round off the
        // final part of that reach without changing walking or running.
        const float sprint = smooth01((speed-4.5f)/2.f);
        const float step = in.traversal.move==game::Traverse::Step ? smooth01(in.traversal.weight) : 0.f;
        // A trailing ankle can still be well behind the hip at toe-off.
        // Ease the free knee through extension while that offset fades.
        // (grown into: there whole in the frame the foot came off, a trailing knee snapped 3 - 7 cm forward at every step; 2027-01-02)
        const float release_to = !lock_[side].on && !cur_.contact[side] && full && on_ground
            ? smooth01((glm::length(lock_[side].off)-.04f)/.14f) : 0.f;
        spring_to(lock_[side].ease_w, lock_[side].ease_v, release_to, 0.06f, dt);
        const float release = std::clamp(lock_[side].ease_w, 0.0f, 1.0f);
        const float run = full ? smooth01((speed-2.2f)/1.2f) : 0.f;
        const float soft = tuning.leg_soft + std::max(std::max(run*std::min(tuning.leg_soft_run,1.5f*tuning.leg_soft),std::max(sprint,step)*std::min(.035f,1.75f*tuning.leg_soft)),
                                                       release*std::min(.06f,3.f*tuning.leg_soft));
        // A FOOT THAT IS NOT HELD ASKS NO MORE OF ITS LEG THAN A LEG GIVES (AnimTuning::free_leg, fold_leg; 2026-12-25)
        // THE HEEL NO HIGHER THAN A MAN'S IN SHOES AND A BELT FULL OF THINGS (2027-01-01, the owner: "the legs are flying"): the recorded runs
        // fold the trailing knee to 127 degrees, a sprinter's; filmed soldiers on the run fold it to 97 - 112. Only with something in the hands.
        if (full && on_ground && held_ != HeldItem::None && !in.first_person && run > 0.0f && !lock_[side].on && !cur_.contact[side]) {
            const float l1 = glm::length(pk - pa), l2 = glm::length(pf - pk), most = tuning.run_fold + 0.30f * smooth01((speed - 5.2f) / 1.6f);
            const float least = std::sqrt(std::max(l1 * l1 + l2 * l2 + 2.0f * l1 * l2 * std::cos(most), 0.0f)), gives = 0.10f * (l1 + l2);
            const glm::vec3 d = target[side] - pa; const float len = glm::length(d);
            if (len > 1e-3f && len < least + gives) {      // (eased in over the last of it: no stop)
                const float x = std::max(least + gives - len, 0.0f), by = gives * (1.0f - std::exp(-x / gives));
                target[side] = pa + d / len * glm::mix(len, std::max(len, least + gives - by), run);
            }
        }
        if (full && on_ground && leg > 1e-3f) {
            spring_to(lock_[side].free_w, lock_[side].free_v, lock_[side].on ? 0.0f : 1.0f, 0.05f, in.dt);
            const float own_ext = glm::length(pf - pa) / leg, fw = std::clamp(lock_[side].free_w, 0.0f, 1.0f);
            const glm::vec3 d = target[side] - pa;
            const float flat = glm::length(glm::vec2(d.x, d.z)), far_ = glm::mix(1.1f, std::max(tuning.free_leg, own_ext), fw) * leg;
            if (glm::length(d) > far_) {      // (up on the circle the leg can reach; what lies beyond it comes in as well)
                const float in_ = std::min(flat, 0.80f * far_), y = pa.y - std::sqrt(far_ * far_ - in_ * in_);
                if (flat > 1e-4f) { target[side].x = pa.x + d.x * in_ / flat; target[side].z = pa.z + d.z * in_ / flat; }
                target[side].y = std::max(target[side].y, y);
            }
        }
        // THE KNEE HAS A SPEED OF ITS OWN (AnimTuning::knee_accel; 2027-01-02). Near its full length a leg turns a centimetre at the foot into
        // five at the knee: a foot put down a little behind the body, the leg running out of length, and the knee snapped back 3 - 7 cm in one
        // picture. It follows as fast as a knee can, the foot up to a centimetre out of place meanwhile, and the rest is caught up within a twentieth of a second.
        // (not while he is struck - there a knee does give way at once, over a foot that stays -, nor scrambling up a steep slope, nor aiming: his feet come first)
        float ease = soft;
        Lock& kn = lock_[side];
        if (full && on_ground && !in.first_person && !in.aiming && tuning.knee_accel > 0.0f && leg > 1e-3f && dt > 1e-4f && struck_ <= 0.0f && !reaction_.active() && std::abs(slope[side]) < 0.45f) {
            const float l1 = glm::length(pk - pa), l2 = glm::length(pf - pk), L = l1 + l2, two = 2.0f * l1 * l2;
            const glm::vec3 d = target[side] - pa; const float len = glm::length(d); float r = len;
            if (soft > 0.0f) { const float s = soft * L, ds = L - s; if (r > ds) r = ds + s * (1.0f - std::exp(-(r - ds) / s)); }      // (as fit_limb has it)
            r = std::clamp(r, std::abs(l1 - l2) + 0.01f, L * 0.998f);
            const auto bent = [&](float way) { return std::acos(std::clamp((way * way - l1 * l1 - l2 * l2) / two, -1.0f, 1.0f)); };
            const float want = bent(r);
            if (kn.knee_on) {
                spring_to(kn.knee_off, kn.knee_off_v, 0.0f, 0.05f, dt);
                float now = want + kn.knee_off; const float dv = (now - kn.knee) / dt - kn.knee_v, most = tuning.knee_accel * (1.0f + 3.0f * smooth01((speed - 1.5f) / 2.5f)) * dt;
                if (std::abs(dv) > most) { const float back = std::copysign(most, dv) - dv; now += back * dt; kn.knee_off += back * dt; kn.knee_off_v += back; }
                const float give = kn.on ? 0.006f : 0.010f;      // (a foot that stands: less, or it is seen to slide)
                const float out = std::clamp(std::sqrt(std::max(l1 * l1 + l2 * l2 + two * std::cos(std::clamp(now, 0.0f, 3.0f)), 1e-6f)), r - give, std::min(r + give, 0.998f * L));
                if (std::abs(out - r) > 1e-5f && len > 1e-3f) { target[side] = pa + d * (out / len); ease = 0.0f; now = bent(out); kn.knee_off = now - want; } else now = want + kn.knee_off;
                kn.knee_v = (now - kn.knee) / dt; kn.knee = now;
            } else { kn.knee = want; kn.knee_v = kn.knee_off = kn.knee_off_v = 0.0f; kn.knee_on = true; }
        } else kn.knee_on = false;
        fit_limb(up, lo, ft, target[side], &knee, false, ease);
        if (std::abs(slope[side]) + std::abs(roll[side]) > 1e-3f) {      // the sole follows the slope
            rotate_in_model(ft, rot_x(slope[side] * w) * glm::angleAxis(roll[side] * w, glm::vec3(0.0f, 0.0f, 1.0f)));
            rt.local_to_model(*ctx_, pose_, model_, ft);
        }
    }
}

// FIRST-PERSON WEAPON MOTION: the player's own weapon is not nailed to the camera. A view-space
// transform put before the weapon's offset (the hands are fitted to the result, so they go with it):
//   look lag   - turning the view, the weapon trails behind (a turn about a point behind the grip)
//   inertia    - speeding up, slowing down, side to side: it lags the body's acceleration
//   bob        - the hips' own rise and sway in the played gait, high-passed: in step with the feet
//   strafe     - canted a little into a sideways run
//   sprint     - at a sprint, not aiming: turned in across the chest, muzzle down
//   air / land - lower going up, higher coming down; the landing's pelvis dip pushes it down
// Aiming takes most of it away (the sights stay on the crosshair). Critically damped springs: no
// pop, no oscillation. tuning.fp_motion scales everything (0 = none).
glm::mat4 CharacterAnimator::fp_weapon_motion(const CharacterAnimationInput& in) {
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const float k = std::clamp(tuning.fp_motion, 0.0f, 2.0f);
    const int hips = set_.runtime->rig()[Role::Hips];
    const glm::vec3 hp(model_[size_t(hips)][3]);
    if (!fp_init_) { fp_hips_mean_ = hp; fp_init_ = true; }
    fp_hips_mean_ += (hp - fp_hips_mean_) * (1.0f - std::exp(-dt / 0.22f));
    const glm::vec3 bob = hp - fp_hips_mean_;
    const glm::vec2 v = world_to_facing(glm::vec2(in.velocity.x, in.velocity.z), in.facing_yaw);     // (x right, y back)
    const glm::vec2 a = world_to_facing(glm::vec2(accel_.x, accel_.z), in.facing_yaw);
    const float speed = glm::length(v);
    const bool ground = in.grounded && !in.swimming;
    const float steady = 1.0f - 0.80f * smooth01(aim_w_);              // aiming: a fifth of it
    // look lag (radians): behind the turn, both ways
    const glm::vec2 sway_t = glm::clamp(glm::vec2(yaw_rate_, pitch_rate_) * 0.022f, glm::vec2(-0.09f), glm::vec2(0.09f));
    spring_to(fp_sway_.x, fp_sway_v_.x, sway_t.x, 0.07f, dt);
    spring_to(fp_sway_.y, fp_sway_v_.y, sway_t.y, 0.07f, dt);
    // inertia (metres, view space): opposite to the acceleration; the air's vertical speed
    glm::vec3 lag_t(-a.x * 0.0011f, 0.0f, -a.y * 0.0011f);
    lag_t = glm::clamp(lag_t, glm::vec3(-0.025f), glm::vec3(0.025f));
    spring_to(fp_lag_, fp_lag_v_, lag_t, 0.09f, dt);
    spring_to(fp_air_, fp_air_v_, ground ? 0.0f : std::clamp(-in.velocity.y * 0.0030f, -0.025f, 0.025f), 0.10f, dt);
    const float free=(1.f-smooth01(aim_w_))*(1.f-reload_w_)*(1.f-smooth01(stow_w_));
    const float sp=held_==HeldItem::Rifle ? player_.tuck*free : 0.f;
    const glm::vec3 load=held_==HeldItem::Rifle ? player_.load*free : glm::vec3(0.f);
    // CAMERA BOB from the foot plants: a foot the capture sets down (its contact flag rises) on the
    // ground, at a pace, kicks the camera down, toward that foot and into a hair of roll; critically
    // damped springs (0.12 s) bring it back. About 1 cm down at the run (4 m/s), 2 at the sprint.
    {
        const float kb = std::clamp(tuning.fp_camera_bob, 0.0f, 2.0f) * (1.0f - 0.8f * smooth01(aim_w_));
        for (int side = 0; side < 2; ++side) {
            const bool c = cur_.contact[side];
            if (c && !cam_contact_[side] && ground && air_.phase == AirPhase::Ground && speed > 0.8f && kb > 0.0f) {
                const float s = std::min(speed, 8.0f);
                const float toward = side == 0 ? -1.0f : 1.0f;          // (0 left foot: the camera goes a little left)
                cam_bob_v_ += glm::vec4(0.028f * s * toward, -0.085f * s, 0.0f, 0.030f * s * -toward) * kb;
            }
            cam_contact_[side] = c;
        }
        for (int i = 0; i < 4; ++i) decay_spring(cam_bob_[i], cam_bob_v_[i], 0.12f, dt);
        if (kb <= 0.0f) cam_bob_ = cam_bob_v_ = glm::vec4(0.0f);
        cam_bob_ = glm::clamp(cam_bob_, glm::vec4(-0.03f, -0.04f, -0.03f, -0.02f), glm::vec4(0.03f, 0.04f, 0.03f, 0.02f));
    }
    // (the bob is the GAIT's: standing, the hips' breathing, a flinch or a landing are not steps)
    const float ground_w = (ground ? 1.0f : 0.3f) * smooth01((speed - 0.5f) / 2.0f);
    decay_spring(fp_land_, fp_land_v_, 0.10f, dt);               // (a landing only: a hit dips the pelvis too, but the weapon stays on the view)
    const float dip = std::max(-fp_land_, 0.0f);
    // translation (view space: x right, y up, z back)
    glm::vec3 tr = fp_lag_ * steady;
    tr.x += (bob.x * 0.30f) * steady * ground_w;
    tr.y += (bob.y * 0.35f * ground_w - dip * 1.0f + fp_air_) * steady;
    tr += glm::vec3(-0.035f, -0.030f, 0.025f) * sp;
    // The forearms absorb a change of pace. Leave the camera alone.
    tr.y-=.009f*load.y+.017f*load.z;
    tr.z+=.009f*load.y-.011f*load.z;
    // rotation about the right hand's grip
    const float roll = std::clamp(-v.x * 0.0055f, -0.06f, 0.06f) * steady + bob.x * 0.6f * steady * ground_w - 0.30f * sp - .038f*load.x;
    const float yaw = fp_sway_.x * steady + 0.38f * sp;                     // (+ = muzzle to the left)
    const float pitch = -fp_sway_.y * steady - dip * 1.2f * steady - 0.16f * sp;
    const glm::vec3 pv = weapon.grip_r;
    const glm::quat q = quat_yaw(yaw * k) * rot_x(pitch * k) * glm::angleAxis(roll * k, glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::translate(glm::mat4(1.0f), tr * k) * glm::translate(glm::mat4(1.0f), pv) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -pv);
}

// THE SHOULDER STAYS UP OVER A HANGING ARM (2026-12-26, the owner: "our character has lowered shoulders too much"). The bodies
// were made with the arms half raised and their collarbones as low as that pose has them; with the arm down the flesh over the
// joint comes down with it and the shoulders slope from the neck. So the collarbone of side s is raised by tuning.shoulder_up
// as far as the upper arm hangs, and the arm goes on hanging as the pose has it. Over a moving body (arms()) and over an action
// clip that hangs its arm all the way down - so nobody's shoulders change height between the two. True: the arm was moved.
bool CharacterAnimator::shoulder_up(const CharacterAnimationInput& in, int s) {
    const Rig& rig = set_.runtime->rig();
    const int c = rig[s == 0 ? Role::LeftShoulder : Role::RightShoulder], u = rig[s == 0 ? Role::LeftArm : Role::RightArm];
    const int fa = rig[s == 0 ? Role::LeftForeArm : Role::RightForeArm], hd = rig[s == 0 ? Role::LeftHand : Role::RightHand];
    if (tuning.shoulder_up == 0.0f || in.first_person || in.seated || c < 0 || u < 0 || fa < 0 || hd < 0) return false;
    const auto at = [&](int j) { return glm::vec3(model_[size_t(j)][3]); };
    // (none at 29 degrees under level - an aim, a reach -, all of it from 63; none with a rifle in the hands: its hold is
    //  fitted to the shoulders as they are)
    float hang = smooth01((-girdle::elevation(at(fa) - at(u)) - 0.5f) / 0.6f);
    // (an action's hands may lie on something - a table, a hip, a phone: they stay there. Only an arm that hangs all the way down)
    if (in.action_clip >= 0) hang *= smooth01((-girdle::elevation(at(hd) - at(fa)) - 0.6f) / 0.5f);
    // (an arm with a heavy bag in its hand is hung straight down afterwards, whatever the clip has it do: hold_layer.cpp)
    hang = std::max(hang, std::clamp(in.hold_hang[s], 0.0f, 1.0f) * hold_w_[s]);
    const float up = tuning.shoulder_up * hang * (held_ == HeldItem::Rifle ? 1.0f - smooth01(equip_t_) : 1.0f);
    if (up < 1e-4f) return false;
    const glm::vec3 from = glm::normalize(at(u) - at(c));
    const glm::quat q = quat_from_to(from, girdle::limit_drop(from, from, girdle::elevation(from) + up));
    rotate_in_model(c, q);
    set_.runtime->local_to_model(*ctx_, pose_, model_, c);
    rotate_in_model(u, glm::inverse(q));
    set_.runtime->local_to_model(*ctx_, pose_, model_, u);
    return true;
}

void CharacterAnimator::arms(const CharacterAnimationInput& in) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const float capture = in.first_person || held_ != HeldItem::Rifle ? 0.f
        : in.arms_over_clip && in.action_clip >= 0 ? 1.f
        : aim_clip_ >= 0 ? std::clamp(tuning.aim_data, 0.f, 1.f) : 0.f;
    const float fitted = capture * std::clamp(weapon.stock, 0.f, 1.f);
    // Both sources can already have a shrug before the arm fit adds its reach.
    // Ease high clavicles towards level while retaining the direction of the
    // reach, natural stride variation and the lower shoulder of a tilted torso.
    const float moving = moving_blend_;
    const float relax = std::max(moving, fitted * smooth01(aim_w_) * smooth01(equip_t_) * (1.f - reload_w_));
    if (in.arms_over_clip)
        right_clav_lift_ = glm::mix(tuning.clav_lift_max, std::min(tuning.clav_lift_max, 0.095f), fitted * smooth01(aim_w_));
    // THE COLLARBONES' FLOOR (anim/shoulder_girdle.h): each collarbone's elevation as the pose has it before any reach, less
    // tuning.clav_drop_max - the shouldered pose and the girdle below turn it forward and up, never further down than that
    float clav_floor[2] = { girdle::kNoFloor, girdle::kNoFloor }, clav_ceil[2] = { girdle::kNoCeil, girdle::kNoCeil };      // (ceiling: tuning.clav_lift_max over the pose's own)
    out_of_line([&] {
    for (int s = 0; s < 2; ++s) {
        const int c = rig[s == 0 ? Role::LeftShoulder : Role::RightShoulder], u = rig[s == 0 ? Role::LeftArm : Role::RightArm];
        dbg_.clav_e0[s] = 0.0f;
        if (c < 0 || u < 0) continue;
        glm::vec3 d = glm::vec3(model_[size_t(u)][3]) - glm::vec3(model_[size_t(c)][3]);
        if (relax > 0.f && glm::dot(d,d) > 1e-8f) {
            const float elevation = girdle::elevation(d);
            // In radians, leave more room for the right side's subsequent lift.
            const float neutral = in.arms_over_clip ? (s == 0 ? -0.12f : -0.22f)
                                                    : (s == 0 ? -0.09f : held_ == HeldItem::Rifle ? -0.30f : -0.09f);      // (2026-12-26: the right one lower only under a rifle's butt - it hung 8 degrees under the left at every walk)
            const float target = neutral + 0.075f * std::tanh((elevation - neutral) / 0.075f);
            const float angle = glm::mix(elevation, target, relax);
            if (std::abs(angle - elevation) > 1e-5f) {
                const glm::vec3 direction = glm::normalize(d);
                const glm::vec3 adjusted = angle < elevation ? girdle::limit_rise(direction, direction, angle)
                                                            : girdle::limit_drop(direction, direction, angle);
                rotate_in_model(c, quat_from_to(direction, adjusted));
                rt.local_to_model(*ctx_, pose_, model_, c);
                d = glm::vec3(model_[size_t(u)][3]) - glm::vec3(model_[size_t(c)][3]);
            }
        }
        if (shoulder_up(in, s)) d = glm::vec3(model_[size_t(u)][3]) - glm::vec3(model_[size_t(c)][3]);
        dbg_.clav_e0[s] = girdle::elevation(d);
        if (tuning.clav_drop_max >= 0.0f) clav_floor[s] = dbg_.clav_e0[s] - tuning.clav_drop_max;
        if (tuning.clav_lift_max >= 0.0f) {
            // Fitted actions already carry the shoulder rise of the source pose.
            // Keep its stride motion and allow only a small additional shrug.
            const float lift = s == 1 ? right_clav_lift_ : tuning.clav_lift_max;
            clav_ceil[s] = dbg_.clav_e0[s] + lift;
        }
    }
    });
    // THE BODY THIS POSE IS DRAWN ON (2026-12-10, agent "guns2"; in.body_rest). The pose is made on the canonical skeleton
    // and then put on a build's own joints (player_body.cpp body_push_pose): its shoulder joints stand elsewhere, its arms
    // and palms have other lengths. Everything below that asks "can the arm reach this" or "where does the forearm come
    // from" asks it of THAT body: own_pos (a joint as body_push_pose will place it), own_arm (upper arm, forearm) and
    // own_palm (its palm against the canonical one). Empty: the canonical skeleton's own.
    const SkeletonDef& skd = rt.skeleton();
    const std::span<const glm::vec3> own = in.body_rest.size() >= model_.size() ? in.body_rest : std::span<const glm::vec3>();
    auto own_pos = [&](int j) {
        if (own.empty() || j < 0) return glm::vec3(model_[size_t(std::max(j, 0))][3]);
        int chain[40]; int n = 0;
        for (int x = j; x >= 0 && n < 40; x = skd.parents[size_t(x)]) chain[n++] = x;
        glm::vec3 pb(0.0f);
        for (int i = n - 1; i >= 0; --i) {
            const size_t c = size_t(chain[i]);
            const int p = skd.parents[c];
            const glm::vec3 pc(model_[c][3]);
            if (p < 0) { pb = pc + glm::mat3(model_[c]) * (own[c] - skd.rest_pos[c]); continue; }
            const glm::mat3 Rp(model_[size_t(p)]);
            pb += Rp * (own[c] - own[size_t(p)]) + (pc - glm::vec3(model_[size_t(p)][3]) - Rp * (skd.rest_pos[c] - skd.rest_pos[size_t(p)]));
        }
        return pb;
    };
    float own_l1[2], own_l2[2], own_palm[2];
    for (int s = 0; s < 2; ++s) {
        const int ua = rig[s == 0 ? Role::LeftArm : Role::RightArm], fa = rig[s == 0 ? Role::LeftForeArm : Role::RightForeArm], hd = rig[s == 0 ? Role::LeftHand : Role::RightHand];
        const std::span<const glm::vec3> g = own.empty() ? std::span<const glm::vec3>(skd.rest_pos) : own;
        own_l1[s] = ua >= 0 && fa >= 0 ? glm::distance(g[size_t(ua)], g[size_t(fa)]) : 0.28f;
        own_l2[s] = fa >= 0 && hd >= 0 ? glm::distance(g[size_t(fa)], g[size_t(hd)]) : 0.26f;
        const int k = set_.hand[s].finger[1][0];
        own_palm[s] = 1.0f;
        if (!own.empty() && k >= 0 && hd >= 0) {
            const float c = glm::distance(skd.rest_pos[size_t(k)], skd.rest_pos[size_t(hd)]);
            if (c > 1e-4f) own_palm[s] = std::clamp(glm::distance(own[size_t(k)], own[size_t(hd)]) / c, 0.7f, 1.5f);
        }
    }
    // (the wrist that puts a hand's palm centre on `grip`: 0.8 of this body's palm back along the hand, 2.8 cm out of the palm)
    auto wrist_at = [&](int s, glm::vec3 grip, glm::vec3 a1, glm::vec3 n1) { return grip - a1 * (set_.hand[s].palm * own_palm[s] * 0.80f) - n1 * 0.028f; };
    // (a two-bone arm's elbow: shoulder, wrist, the two lengths, bent toward `pole`)
    auto elbow_of = [](glm::vec3 s, glm::vec3 w, float l1, float l2, glm::vec3 pole) {
        glm::vec3 d = w - s;
        float dist = glm::length(d);
        if (dist < 1e-4f) return s;
        const glm::vec3 u = d / dist;
        dist = std::clamp(dist, std::abs(l1 - l2) + 0.01f, (l1 + l2) * 0.998f);
        const float ca = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
        glm::vec3 pp = pole - u * glm::dot(pole, u);
        if (glm::dot(pp, pp) < 1e-8f) return s + u * (l1 * ca);
        return s + u * (l1 * ca) + glm::normalize(pp) * (l1 * std::sqrt(std::max(0.0f, 1.0f - ca * ca)));
    };
    // THE RIFLE'S TWO HANDS ON IT (weapon frame -> model by Wm): the grip point, the hand's long axis and the palm's normal.
    // The grip leaves a hand some freedom and the wrist uses it (2026-12-10, agent "guns2"; the owner: "The wrist for the
    // machine gun is still wrong. Too much bent"): `along` is where the forearm comes from (elbow -> wrist, model space; zero:
    // the nominal hand).
    //   the support hand may go ROUND the fore-end (the palm stays on its surface, facing its axis; up to l_roll from the
    //   nominal place under it) and point more or less ALONG it (between l_along_min and l_along_max from the bore toward
    //   the muzzle) - so its long axis is the forearm's as nearly as a hand round a fore-end can be;
    //   the trigger hand turns on the pistol grip about its palm's normal, at most r_follow.
    struct RifleHand { glm::vec3 grip, a1, n1; };
    float l_roll_now = 0.0f;      // (the support hand's place round the fore-end, radians about the bore from l_palm's - chosen below)
    bool  l_roll_set = false;
    auto rifle_hand = [&](int s, const glm::mat4& Wm, glm::vec3 along, float k) {
        const glm::mat3 R(Wm);
        auto pt = [&](glm::vec3 v) { return glm::vec3(Wm * glm::vec4(v, 1.0f)); };
        RifleHand h;
        if (s == 1) {
            h.grip = pt(weapon.grip_r);
            h.a1 = glm::normalize(R * weapon.r_fingers);
            h.n1 = glm::normalize(R * weapon.r_palm);
            h.n1 = glm::normalize(h.n1 - h.a1 * glm::dot(h.n1, h.a1));
            glm::vec3 t = along - h.n1 * glm::dot(along, h.n1);
            if (k > 1e-3f && weapon.r_follow > 0.0f && glm::dot(t, t) > 1e-6f) {
                t = glm::normalize(t);
                const float ang = std::atan2(glm::dot(glm::cross(h.a1, t), h.n1), glm::dot(h.a1, t));
                h.a1 = glm::angleAxis(std::clamp(ang, -weapon.r_follow, weapon.r_follow) * k, h.n1) * h.a1;
            }
            return h;
        }
        const glm::vec3 zb = glm::normalize(R * glm::vec3(0.0f, 0.0f, 1.0f));          // (the bore, toward the butt)
        glm::vec3 n = glm::normalize(R * weapon.l_palm);
        n = glm::normalize(n - zb * glm::dot(n, zb));                                  // (radial: from the palm to the axis)
        glm::vec3 a = glm::normalize(R * weapon.l_fingers);
        a = glm::normalize(a - n * glm::dot(a, n));
        if (l_roll_set) { const glm::quat q = glm::angleAxis(l_roll_now, zb); n = q * n; a = q * a; }
        out_of_line([&] {
        if (k > 1e-3f && weapon.l_follow > 0.0f && glm::dot(along, along) > 1e-6f) {
            // round the fore-end: where the choice below put it (an arm a person has); without one, the palm's normal square
            // to the forearm as far as l_roll allows
            glm::vec3 want = glm::cross(zb, along);
            if (!l_roll_set && glm::dot(want, want) > 1e-4f) {
                want = glm::normalize(want);
                if (glm::dot(want, n) < 0.0f) want = -want;
                const float ang = std::atan2(glm::dot(glm::cross(n, want), zb), glm::dot(n, want));
                const glm::quat q = glm::angleAxis(std::clamp(ang, -weapon.l_roll, weapon.l_roll) * k * weapon.l_follow, zb);
                n = q * n; a = q * a;
            }
            // along it: the hand's axis toward the forearm's line in the palm's plane, between the two limits from the bore
            const glm::vec3 fwd = -zb, across = glm::normalize(glm::cross(n, fwd)) * (glm::dot(glm::cross(n, fwd), a) >= 0.0f ? 1.0f : -1.0f);
            glm::vec3 t = along - n * glm::dot(along, n);
            if (glm::dot(t, t) > 1e-6f) {
                const float now = std::atan2(glm::dot(a, across), glm::dot(a, fwd));
                const float to = std::clamp(std::atan2(glm::dot(t, across), glm::dot(t, fwd)), weapon.l_along_min, weapon.l_along_max);
                const float g = glm::mix(now, to, k * weapon.l_follow);
                a = glm::normalize(fwd * std::cos(g) + across * std::sin(g));
            }
        }
        });
        const glm::vec3 axis_pt = pt(weapon.grip_l + glm::vec3(0.0f, weapon.fore_r, 0.0f));
        h.grip = weapon.fore_r > 0.0f ? axis_pt - n * weapon.fore_r : pt(weapon.grip_l);
        h.a1 = a; h.n1 = n;
        return h;
    };
    // STOWED (in.stow; 2026-12-10, agent "guns2"): eased; the left arm as the layers below have it is kept, to be given back
    const bool one = one_w_ > 0.5f && !in.stow;
    // (into one hand unhurried, up to both at once)
    spring_to(stow_w_, stow_v_, (in.stow || one) && held_ != HeldItem::None ? 1.0f : 0.0f, one ? 0.15f : tuning.stow_halflife, std::clamp(in.dt, 0.0f, 0.1f));
    stow_w_ = std::clamp(stow_w_, 0.0f, 1.0f);
    const float stow = smooth01(stow_w_);
    if (left_arm_.empty() && rig[Role::LeftShoulder] >= 0)
        for (int j = 0; j < skd.size(); ++j)
            for (int x = j; x >= 0; x = skd.parents[size_t(x)]) if (x == rig[Role::LeftShoulder]) { left_arm_.push_back(j); break; }
    thread_local std::vector<Transform> left_clip;
    if (stow > 1e-3f) { left_clip.resize(left_arm_.size()); for (size_t i = 0; i < left_arm_.size(); ++i) left_clip[i] = pose_[size_t(left_arm_[i])]; }
    // A HOLSTERED HANDGUN (WeaponDef::holster; 2026-12-13, agent "pistol"). draw_u_ runs 0 (in the holster on the right hip, the
    // hands free - the arms as the layers below have them) .. 1 (drawn: where the stance has it, both hands on it):
    //   0 .. 0.35     the trigger hand goes to the gun in its holster (arm_k[1]: the arm from the clip's to the grip);
    //   0.35 .. 1     the gun comes out and up to the stance (gun_k: the frame from the holster's to the stance's, in an arc);
    //   0.60 .. 1     the support hand comes onto it (arm_k[0]).
    // Holstering is the same run backward. Both arms - collarbone to fingertips - as the layers below had them are kept here
    // and given back at the end by what is left of each weight.
    const bool hol = weapon.holster && held_ == HeldItem::Rifle && !in.first_person;
    const float du = hol ? std::clamp(draw_u_, 0.0f, 1.0f) : 1.0f;
    const float gun_k = smooth01(std::clamp((du - 0.35f) / 0.65f, 0.0f, 1.0f));
    const float arm_k[2] = { smooth01(std::clamp((du - 0.60f) / 0.40f, 0.0f, 1.0f)), smooth01(std::clamp(du / 0.35f, 0.0f, 1.0f)) };
    thread_local std::vector<Transform> arm_clip[2];
    if (du < 1.0f) out_of_line([&] {
        if (right_arm_.empty() && rig[Role::RightShoulder] >= 0)
            for (int j = 0; j < skd.size(); ++j)
                for (int x = j; x >= 0; x = skd.parents[size_t(x)]) if (x == rig[Role::RightShoulder]) { right_arm_.push_back(j); break; }
        for (int s = 0; s < 2; ++s) {
            const std::vector<int>& chain = s == 0 ? left_arm_ : right_arm_;
            arm_clip[s].resize(chain.size());
            for (size_t i = 0; i < chain.size(); ++i) arm_clip[s][i] = pose_[size_t(chain[i])];
        }
    });
    // ---- the weapon's frame: the view frame (gameplay aim), moved by recoil, reload and equip ----
    // (a pistol seen from outside: the muzzle flips about the wrists, the arms rise about the shoulders - anim/pistol_kick.h)
    const glm::vec2 snap2 = held_ == HeldItem::Rifle && weapon.kick_flip > 0.0f && !in.first_person ? kick_now() : glm::vec2(0.0f);
    const float kick = held_ != HeldItem::Rifle ? 0.0f : weapon.kick_flip > 0.0f && !in.first_person ? (std::max(snap2.x, snap2.y) > 0.02f ? 1.0f : 0.0f) : recoil_curve(recoil_t_, weapon.recoil_duration);
    const float climbs = weapon.kick_flip > 0.0f && !in.first_person ? snap2.x * weapon.kick_flip + snap2.y * weapon.kick_rise : weapon.recoil_pitch,
                comes_up = snap2.y * weapon.kick_rise * 0.60f, comes_back = weapon.kick_flip > 0.0f && !in.first_person ? snap2.x * weapon.recoil_stroke : weapon.recoil_stroke;
    const float lowered = std::max(1.0f - smooth01(equip_t_), smooth01(std::clamp(in.dying, 0.0f, 1.0f)));
    const float tilt = held_ == HeldItem::Rifle ? reload_w_ * smooth01(std::min(reload_u_ / 0.12f, (1.0f - reload_u_) / 0.12f)) : 0.0f;
    // (the turn is about the right hand's grip, so the hand stays on it)
    const glm::vec3 pivot = weapon.grip_r;
    auto offset_for = [&](float k) {
        glm::mat4 o(1.0f);
        o[3] = glm::vec4(0.0f, k * comes_up - 0.22f * lowered - 0.03f * tilt, k * comes_back, 1.0f);
        const glm::quat rq = rot_x(k * climbs - 0.5f * lowered + 0.22f * tilt) * glm::angleAxis(0.45f * tilt, glm::vec3(0.0f, 0.0f, 1.0f));
        if (weapon.break_action && tilt > 0.f) {
            // Present the breech to the support hand, with a wrist snap on closing.
            const float swing = rook::opened(reload_u_);
            const float snap = rook::ease(.78f,.866f,reload_u_)-rook::ease(.866f,.963f,reload_u_);
            o[3] += glm::vec4(-.064f, .061f + .026f*swing, -.084f, 0.f)*tilt;
            const auto pose = glm::angleAxis(-.16f*tilt,glm::vec3(0,1,0)) *
                rot_x(k*weapon.recoil_pitch + tilt*(.04f+.13f*swing+.105f*snap)) *
                glm::angleAxis(.19f*tilt,glm::vec3(0,0,1));
            return o * glm::translate(glm::mat4(1),pivot) * glm::mat4_cast(pose) * glm::translate(glm::mat4(1),-pivot);
        }
        return o * glm::translate(glm::mat4(1.0f), pivot) * glm::mat4_cast(rq) * glm::translate(glm::mat4(1.0f), -pivot);
    };
    glm::mat4 off = offset_for(kick);
    // Aiming or at the ready. `ready`: how far the weapon is down from the aim; `sunk`: how far
    // its muzzle hangs (not while a shot from the hip is fresh, a reload runs or it is being drawn).
    const float ready = held_ == HeldItem::Rifle ? (1.0f - smooth01(aim_w_)) * (1.0f - lowered) : 0.0f;
    // (a shot from the hip snaps the weapon level - a quick spring, so it is a snap and not a jump)
    spring_to(level_s_, level_v_, 1.0f - smooth01(std::clamp((since_shot_ - weapon.hip_fire_hold) / 0.35f, 0.0f, 1.0f)), 0.03f, std::clamp(in.dt, 0.0f, 0.1f));
    level_s_ = std::clamp(level_s_, 0.0f, 1.0f);
    const float level = level_s_;
    const float sunk = ready * (1.0f - level) * (1.0f - reload_w_);
    auto about = [](glm::vec3 p, const glm::quat& q) {
        return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -p);
    };
    const glm::vec3 kUp(0.0f, 1.0f, 0.0f), kBack(0.0f, 0.0f, 1.0f);
    // (the player's own view, aiming: to the middle of the screen)
    const float ads = in.first_person && held_ == HeldItem::Rifle ? smooth01(aim_w_) * (1.0f - lowered) * (1.0f - reload_w_) : 0.0f;
    if (ads > 1e-4f) off = glm::translate(glm::mat4(1.0f), weapon.ads_shift_fp * ads) * off;
    // Blend between the two weapon poses. Adding both downward angles
    // would send the barrel into the player's legs. The pistol already
    // has its own two-handed ready pose.
    const float tuck=in.player_motion && !in.first_person ?
        .82f*player_.tuck*sunk*std::clamp(weapon.stock,0.f,1.f) : 0.f;
    out_of_line([&] {
    if (ready > 1e-4f) {
        if (in.first_person) {
            off = glm::translate(glm::mat4(1.0f), weapon.ready_shift_fp * ready) * off *
                  about(weapon.grip_r, glm::angleAxis(weapon.ready_yaw_fp * sunk, kUp) * rot_x(weapon.ready_pitch_fp * sunk) *
                                       glm::angleAxis(weapon.ready_roll_fp * ready, kBack));
        } else {
            // (2026-12-04, "the gun sticks inside the body": a rifle that hangs at the ready takes half of a look up
            //  or down, between 52 degrees down and 14 up - it followed all of it, and with a look down stood on
            //  its muzzle inside the belly; crouched it hangs less, clear of the thighs)
            const float hang = std::clamp(0.5f * in.aim_pitch + weapon.ready_pitch * (1.0f - 0.8f * std::clamp(in.crouch, 0.0f, 1.0f)), -0.9f, 0.25f) - in.aim_pitch;
            const float low=std::max(0.f,sunk-tuck);
            off = off * about(weapon.butt, glm::angleAxis(weapon.ready_yaw * low, kUp) * rot_x(hang * low));
        }
    }
    });
    dbg_.recoil = kick;
    dbg_.reload = reload_t_ >= 0.0f ? reload_u_ : 0.0f;
    dbg_.equip = lowered;

    // (carried low: across the body whatever the head does - the view's pitch is not followed)
    const float carry = held_ == HeldItem::Rifle && !in.first_person ?
        std::max(smooth01(carry_w_) * (1.f - lowered),tuck) : 0.f;
    if (carry > 1e-4f)
        off = off * about(weapon.butt, glm::angleAxis(weapon.carry_yaw * carry, kUp) * rot_x(weapon.carry_pitch * carry) *
                                       glm::angleAxis(weapon.carry_roll * carry, kBack));
    // (level whatever the view's pitch: the view frame is the one the weapon is drawn in, so the pitch is taken out here)
    if (carry > 1e-4f) off = glm::mat4_cast(rot_x(-in.aim_pitch * carry)) * off;
    // (the player's own weapon moves with his body: lag, bob, sprint, landing - fp_weapon_motion)
    // (stowed, the player's own view: down out of the picture, the muzzle dropped - the hands go with it)
    if (in.first_person && stow > 1e-3f && held_ != HeldItem::Torch)
        off = glm::translate(glm::mat4(1.0f), glm::vec3(0.02f, -0.42f, 0.06f) * stow) * off * about(weapon.grip_r, rot_x(-0.95f * stow));
    if (in.first_person && tuning.fp_motion > 0.0f) off = fp_weapon_motion(in) * off;
    // The view frame in model space: the aim's pitch, and its yaw from the hips (in.aim_yaw; the
    // caller's view frame is facing_yaw + aim_yaw, so what it draws at view * weapon_offset agrees).
    const glm::mat4 V = glm::translate(glm::mat4(1.0f), in.eye_local) *
                        glm::mat4_cast(quat_yaw(-std::clamp(in.aim_yaw, -tuning.aim_yaw_max, tuning.aim_yaw_max)) * rot_x(in.aim_pitch));
    if (in.gun_lift > 1e-3f) off[3] += glm::vec4(glm::transpose(glm::mat3(V)) * glm::vec3(0.0f, in.gun_lift, 0.0f) + glm::vec3(0.0f, 0.0f, in.gun_back), 0.0f);
    glm::mat4 W = V * off;
    const glm::mat3 ready_frame(glm::mat3_cast(quat_yaw(-std::clamp(in.aim_yaw, -tuning.aim_yaw_max, tuning.aim_yaw_max))));      // (the view's frame without its pitch)
    // Seen from outside, a rifle is held into the shoulder. The frame above is the one the
    // player sees his own weapon in: beside and below the eye, which on a body is a rifle
    // floating in front of the face at arm's length. For everybody else the weapon keeps its
    // direction (the aim) and is moved so that its butt sits in the right shoulder.
    out_of_line([&] {
    if (!in.first_person && held_ == HeldItem::Rifle && tuning.shoulder_weapon) {
        const glm::vec3 shoulder(model_[size_t(rig[Role::RightArm])][3]);
        // (2026-12-04: the ready's shift in the body's LEVEL frame turned to the aim - in the view's frame a look
        //  down carried the butt back through the chest: 23 cm under the shoulder became 18 cm behind it)
        const glm::vec3 anchor = shoulder + glm::mat3(V) * (weapon.shoulder_offset + weapon.carry_shift * carry) + ready_frame * (weapon.ready_shift * ready * (1.0f - carry));
        // (where the butt is without the recoil: the kick still drives the weapon back from there)
        const glm::vec3 butt(V * offset_for(0.0f) * glm::vec4(weapon.butt, 1.0f));
        W[3] += glm::vec4(anchor - butt, 0.0f);
        // (2026-12-02) ... and it moves with the chest: the chest's swing of the gait (posture_steady) turns
        // it about its butt - rifle_follow of it while it hangs at the ready or is carried low; none aimed or
        // fired from the hip (on the aim, as before). It hung fixed in the view's
        // direction while the chest swung 19 - 40 degrees under it: a rifle floating, the arms absorbing all.
        if (tuning.posture_tp && tuning.rifle_follow > 0.0f && posture_init_) {
            const float f = tuning.rifle_follow * std::max(sunk, carry) * (1.0f - lowered);
            if (f > 1e-3f) {
                W = about(glm::vec3(W * glm::vec4(weapon.butt, 1.0f)), turn_share(chest_swing_, f)) * W;
            }
        }
        off = glm::inverse(V) * W;
    }
    });
    // The tablet likewise: seen from outside it is held in front of the chest, not at the eye.
    if (!in.first_person && held_ == HeldItem::Tablet && tuning.shoulder_weapon) {
        const glm::vec3 anchor = glm::vec3(model_[size_t(rig[Role::Neck])][3]) + weapon.tablet_chest;
        W[3] += glm::vec4(anchor - glm::vec3(W * glm::vec4(weapon.tablet_centre, 1.0f)), 0.0f);
        off = glm::inverse(V) * W;
    }
    // ON THE AIM POINT: the rifle turned about its butt until its bore (through the muzzle, along
    // the weapon frame's -z) passes through in.aim_point - three fixed-point steps (the muzzle moves
    // as the rifle turns; at 2 m and beyond the third step is below a hundredth of a degree). As
    // much as the rifle is up: not while it hangs at the ready, is carried low, drawn or reloaded.
    // (2026-12-10, the owner: "the machine gun is also not pointed to where we shoot to") IN THE PLAYER'S OWN VIEW too: the
    // weapon was drawn parallel to the view, 20 - 25 cm right of and below the eye, so its bore passed the point the shot
    // goes to (the view ray's first hit) by that much at every distance - the tracer leaving the muzzle at an angle to the
    // barrel. Now the bore converges on that point (the caller keeps it 4 m out at least: a wall at the nose turns the gun
    // by 3.5 degrees at most). Not while aiming down the sight: there the sight is on the crosshair, as it was.
    glm::mat4 corr(1.0f);
    out_of_line([&] {
    if (in.has_aim_point && held_ == HeldItem::Rifle) {
        // (2026-12-14, agent "crosshair"; the owner: "the aim mode is again not exactly following the crosshair") AIMING DOWN THE SIGHT TOO:
        // it was left out (the sight on the crosshair, the bore parallel to it 4 - 8 cm under) - in the lab's own view the barrel passed
        // the crosshair's point by 0.4 degrees on average and 2.2 - 3.7 at a near point (a wall, the floor looking down). Now the bore
        // converges there aimed as well, the gun turned about its REAR SIGHT (the eye stays behind it: the sight line moves by the same
        // small angle) - about the butt at the hip, eased between by the aim (kCrosshairOff = 1: as before).
        static const bool kCrosshairOff = std::getenv("VIBE_FP_ADS_PARALLEL") != nullptr;      // VIBE_FP_ADS_PARALLEL=1: aimed in the own view, the bore parallel to the sight line (as before 2026-12-14)
        const float w = in.first_person ? (1.0f - lowered) * (1.0f - reload_w_) * (kCrosshairOff ? 1.0f - ads : 1.0f)
                                        : (in.aim_point_always ? 1.0f : 1.0f - sunk) * (1.0f - lowered) * (1.0f - reload_w_) * (1.0f - carry);
        const glm::vec3 pivot_m(W * glm::vec4(in.first_person && !kCrosshairOff ? glm::mix(weapon.butt, weapon.sight, ads) : weapon.butt, 1.0f));
        glm::quat C(1.0f, 0.0f, 0.0f, 0.0f);
        // (2026-12-13, agent "aimdown": faded, not switched - a point less than a metre along the bore fades the turn out
        //  from 1 m to 0.5 (it was dropped below 0.5), a turn from 20 to 30 degrees fades out (it was dropped over 20): looking steeply
        //  down, the floor point passed both, and the gun and both arms jumped 10 - 16 cm in one 0.5 degree step of the view)
        float near_k = 1.0f;
        if (w > 1e-3f)
            for (int it = 0; it < 3; ++it) {
                const glm::mat4 Wc = about(pivot_m, C) * W;
                const glm::vec3 m(Wc * glm::vec4(weapon.muzzle, 1.0f));
                const glm::vec3 d = glm::normalize(glm::mat3(Wc) * glm::vec3(0.0f, 0.0f, -1.0f));
                const glm::vec3 to = in.aim_point - m;
                const float along = glm::dot(to, d);
                if (it == 0) near_k = std::clamp((along - 0.5f) / 0.5f, 0.0f, 1.0f);
                if (along < 0.05f) break;
                C = glm::normalize(quat_from_to(d, glm::normalize(to)) * C);
            }
        if (w * near_k > 1e-3f) {
            // (never more than 20 degrees: a point that far off the aim is not what the aim is on)
            if (C.w < 0.0f) C = -C;
            const float ang = 2.0f * std::acos(std::clamp(C.w, 0.0f, 1.0f));
            const float far_k = std::clamp((0.52f - ang) / 0.17f, 0.0f, 1.0f);      // (all of it to 20 degrees, none from 30)
            const float k = w * near_k * near_k * (3.0f - 2.0f * near_k) * far_k * far_k * (3.0f - 2.0f * far_k);
            corr = about(pivot_m, glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), C, k));
            W = corr * W;
            off = glm::inverse(V) * W;
        }
    }
    });
    // THE SHOULDERED POSE (in.sight_aim and aiming, seen from outside) - a modern upright stance,
    // the rifle brought UP to the eye, not the head down to the rifle. A small chain:
    //   a  the chest square to the target, the upper body leaning forward a little (about 8 degrees);
    //   b  the head nearly upright: down about 9 degrees and a touch toward the stock;
    //   c  the rifle: its rear sight eye_relief in front of the right eye, its line of sight
    //      (along -z through weapon.sight) from the eye through the aim point;
    //   d  the shoulder comes up to the butt: the collarbone turns (up to 0.9 rad) to bring the
    //      shoulder's pocket (weapon.shoulder_pocket) under it - the KICKED butt, so the shoulder
    //      takes the recoil while the head stays still;
    //   e  what the shoulder cannot reach, the rifle slides toward the pocket (at most 5 cm, the eye
    //      relief gives);
    //   f  the arms fitted to the rifle (below): the right elbow down and out, the support elbow down.
    // A critically damped spring blends it with the hip pose (sight_halflife): no pop either way.
    glm::mat4 W_sight0(1.0f);
    float sw = 0.0f;
    auto blend_frames = [](const glm::mat4& a, const glm::mat4& b, float k) {     // (rigid frames: turn and place)
        const glm::quat q = glm::slerp(glm::quat_cast(glm::mat3(a)), glm::quat_cast(glm::mat3(b)), k);
        glm::mat4 m = glm::mat4_cast(q);
        m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), k), 1.0f);
        return m;
    };
    out_of_line([&] {      // (2026-12-13, "armsplit": the shouldered pose, compiled as a function of its own)
        const float dts = std::clamp(in.dt, 0.0f, 0.1f);
        const bool can = in.sight_aim && !in.first_person && held_ == HeldItem::Rifle && !in.stow;
        spring_to(sight_w_, sight_w_v_, can && in.aiming ? 1.0f : 0.0f, glm::mix(tuning.pistol_halflife, tuning.sight_halflife, std::clamp(weapon.stock, 0.0f, 1.0f)), dts);
        sight_w_ = std::clamp(sight_w_, 0.0f, 1.0f);
        if (!can) { sight_w_ = 0.0f; sight_w_v_ = 0.0f; }
        sw = glm::mix(sight_w_, smooth01(sight_w_), std::clamp(weapon.stock, 0.0f, 1.0f)) * (1.0f - lowered) * (1.0f - reload_w_) * (1.0f - carry) * gun_k;
        eye_sight_ = butt_shoulder_ = eye_line_ = butt_joint_ = eye_side_ = eye_up_ = 0.0f;
        if (sw > 1e-3f) {
            // (2026-12-13, aimdown: the shouldered pose is made in the view's frame with its pitch eased onto the held line's
            //  floor - AnimTuning::aim_line_down, held_point below: past it nothing here follows the view further down)
            const glm::mat4 Vs = eased_view(V, tuning.aim_line_down, tuning.aim_line_knee);
            const int ej = set_.face.eye[1], shj = rig[Role::RightArm], neck = rig[Role::Neck], head = rig[Role::Head];
            auto eye_now = [&]() {
                return ej >= 0 ? glm::vec3(model_[size_t(ej)][3])
                               : glm::vec3(model_[size_t(head)][3]) + glm::mat3(Vs) * glm::vec3(0.03f, 0.07f, -0.08f);
            };
            const glm::vec3 axr = glm::normalize(glm::mat3(Vs) * glm::vec3(1.0f, 0.0f, 0.0f)), axf = glm::normalize(glm::mat3(Vs) * glm::vec3(0.0f, 0.0f, -1.0f));
            // a: square chest (no turn toward the gun), the upper body a little forward
            const float stock = std::clamp(weapon.stock, 0.0f, 1.0f);      // (0: a pistol - no butt in the shoulder)
            rotate_in_model(rig[Role::Spine1], glm::angleAxis(-0.07f * sw * (0.5f + 0.5f * stock), axr));
            rotate_in_model(rig[Role::Spine2], glm::angleAxis(-0.07f * sw * (0.5f + 0.5f * stock), axr));
            rt.local_to_model(*ctx_, pose_, model_, rig[Role::Spine1]);
            // b: the head nearly upright - down a little, a touch toward the stock
            // (2026-12-13, agent "pistol": a gun without a stock - stock 0, a pistol held out in two hands - is brought up to the
            //  eye's own line: the head is not taken down to it here, and the gun does not slide to a "pocket" below, e)
            if (neck >= 0) rotate_in_model(neck, glm::angleAxis(-0.03f * sw * stock, axr));
            if (head >= 0) rotate_in_model(head, glm::angleAxis(0.12f * sw * stock, axf) * glm::angleAxis(-0.06f * sw * stock, axr));      // (a cant of about 7 degrees over to the stock, a little down)
            if (neck >= 0) rt.local_to_model(*ctx_, pose_, model_, neck);
            // b2: DOWN ONTO THE STOCK (2026-12-12, agent "aimgrid2"; docs/animation/aim_grid.md "The shoulder"). With the rifle's
            //     sight at the eye, its butt is only the sight's height (plus the pocket) under the eye; the skeleton's eye stands
            //     17 cm over the shoulder joint with the head upright. That difference was all the collarbone's (step d: 25 - 50
            //     degrees of shrug). A shooter brings the face down onto the stock instead: here what the collarbone may not give
            //     (tuning.clav_lift_max) is taken by pitching the chest, the neck and the head forward - each by its share and
            //     its own reach (radians of eye drop against the shoulder per radian), within kWeld's limits; two rounds.
            // THE LINE THE GUN IS HELD ON (2026-12-13, agent "aimdown"; AnimTuning::aim_line_down): from the eye `e` to the aim point,
            // its pitch eased onto a floor - x above the knee as it is, below it -k (1 - e^(x/k)): continuous with its slope, never
            // under the floor. Its heading is the way to the point's, the view's for a point straight under the eye. Returns the
            // point on it as far from the eye as the aim point.
            auto held_point = [&](glm::vec3 e) {
                const glm::vec3 Tp = in.has_aim_point && glm::length(in.aim_point - e) > 1.0f ? in.aim_point : e + glm::mat3(Vs) * glm::vec3(0.0f, 0.0f, -60.0f);
                if (tuning.aim_line_down < 0.0f) return Tp;
                const glm::vec3 to = Tp - e;
                const float dist = glm::length(to);
                const glm::vec3 d0 = to / dist;
                const float p0 = std::asin(std::clamp(d0.y, -1.0f, 1.0f)), k = std::max(tuning.aim_line_knee, 1e-3f), knee = -tuning.aim_line_down + k;
                if (p0 >= knee) return Tp;
                const float p = knee - k * (1.0f - std::exp((p0 - knee) / k));
                // (the heading goes over to the view's below the knee: aiming steeply down the floor point passes under the drawn
                //  eye - which leans out over the gun - and the way to it turned round, the gun and both arms with it)
                glm::vec3 vf = glm::mat3(Vs) * glm::vec3(0.0f, 0.0f, -1.0f);
                vf.y = 0.0f;
                vf = glm::dot(vf, vf) > 1e-8f ? glm::normalize(vf) : glm::vec3(0.0f, 0.0f, -1.0f);
                const float t = 1.0f - std::exp((p0 - knee) / k);
                glm::vec3 hz = vf * (t + 1e-3f) + glm::vec3(d0.x, 0.0f, d0.z) * (1.0f - t);
                hz = glm::dot(hz, hz) > 1e-10f ? glm::normalize(hz) : vf;
                return e + (hz * std::cos(p) + glm::vec3(0.0f, std::sin(p), 0.0f)) * dist;
            };
            const int clav = rig[Role::RightShoulder];
            out_of_line([&] {
            if (clav >= 0 && stock > 1e-3f && tuning.stock_weld > 0.0f && tuning.clav_lift_max >= 0.0f && neck >= 0 && head >= 0) {
                struct Weld { int j; float share, most; bool carries_shoulder; };
                const Weld kWeld[3] = { { rig[Role::Spine2], 0.30f, 0.14f, true }, { neck, 0.35f, 0.24f, false }, { head, 0.35f, 0.20f, false } };
                float done[3] = { 0.0f, 0.0f, 0.0f };
                // (aimgrid3: stock_weld scales the neck's and the head's part only - the face; the chest leans its full share: with less of it the
                //  shoulders stand further back from the gun and the support wrist bends past 25 degrees on some bodies)
                const float k_weld = std::clamp(tuning.stock_weld, 0.0f, 1.0f) * sw * stock, k_chest = sw * stock;
                for (int it = 0; it < 2; ++it) {
                    const glm::vec3 e = eye_now();
                    const glm::vec3 Tt = held_point(e);
                    const glm::vec3 dd = glm::normalize(Tt - e);
                    glm::vec3 rr = glm::cross(dd, glm::vec3(0.0f, 1.0f, 0.0f));
                    rr = glm::length(rr) > 1e-4f ? glm::normalize(rr) : glm::vec3(1.0f, 0.0f, 0.0f);
                    const glm::vec3 uu = glm::cross(rr, dd);
                    glm::mat4 Ab(glm::vec4(rr, 0.0f), glm::vec4(uu, 0.0f), glm::vec4(-dd, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
                    Ab[3] = glm::vec4(e + dd * weapon.eye_relief - glm::mat3(Ab) * weapon.sight, 1.0f);
                    const glm::vec3 want_j = glm::vec3(Ab * offset_for(0.0f) * glm::vec4(weapon.butt, 1.0f)) - glm::mat3(Ab) * weapon.shoulder_pocket;
                    const glm::vec3 pc(model_[size_t(clav)][3]), ps(model_[size_t(shj)][3]);
                    // (what the collarbone may still give: its joint raised to the ceiling, along the rifle's up)
                    const glm::vec3 cd = ps - pc;
                    const float cl = glm::length(cd), ce = girdle::elevation(cd);
                    const float give = cl * std::max(0.0f, std::sin(std::max(ce, clav_ceil[1])) - std::sin(ce));
                    const float need = glm::dot(want_j - ps, uu) - give;
                    if (need < 0.003f) break;
                    float left = need;
                    for (int w = 0; w < 3; ++w) {
                        const Weld& W1 = kWeld[w];
                        if (W1.j < 0) continue;
                        const glm::vec3 pj(model_[size_t(W1.j)][3]);
                        // (a forward pitch is a turn about -axr: the eye's motion against the shoulder per radian, along -uu)
                        const glm::vec3 rel = W1.carries_shoulder ? e - ps : e - pj;
                        const float rate = -glm::dot(glm::cross(-axr, rel), uu);
                        // (2026-12-13, aimdown: faded out between a reach of 0.06 and 0.02, not cut at 0.02 - aiming steeply down the
                        //  head's reach falls through it, and the face, the butt and both arms jumped 5 cm in one 0.5 degree step at -76)
                        const float fade = std::clamp((rate - 0.02f) / 0.04f, 0.0f, 1.0f);
                        if (fade <= 0.0f) continue;
                        const float th = std::min(W1.most * (W1.carries_shoulder ? k_chest : k_weld) - done[w], W1.share * need / rate) * fade * fade * (3.0f - 2.0f * fade);
                        if (th <= 1e-4f) continue;
                        done[w] += th;
                        left -= th * rate;
                        rotate_in_model(W1.j, glm::angleAxis(-th, axr));
                        rt.local_to_model(*ctx_, pose_, model_, W1.j);
                    }
                    if (left < 0.003f) break;
                }
            }
            });
            // THE FACE NO LOWER THAN THE LINE OF SIGHT LESS tuning.face_below_line (2026-12-12, agent "aimgrid5"; the lab: "the chin on the
            // chest, the back of the neck showing"). Every step that brings the eye to the sight - the stance's own head (LaFAN's
            // aiming idles: 13 degrees down on the chest), b, b2 and f - pitched the HEAD down to move the EYE, and nothing looked at
            // where the face then pointed: at a level aim 46 degrees under the horizon (the drawn soldier's chin on his chest). A
            // shooter's face on the stock looks along it, a little down. After f (below) the head is turned up about its own right
            // axis to that floor; the eye it lifts stays a couple of centimetres over the sight's line (an optic's height). (Done
            // BEFORE the rifle is placed from the eye, the rifle rose with it and the support wrist went past 25 degrees on one body.)
            auto face_floor = [&](glm::vec3 line) {
                if (head < 0 || tuning.face_below_line < 0.0f || glm::dot(line, line) < 1e-8f) return;
                const glm::vec3 hf = model_rotation(head) * glm::vec3(0.0f, 0.0f, -1.0f);
                // (WITH A PISTOL NO HIGHER THAN THE LINE EITHER, 2027-01-01: running at somebody uphill he had his nose 15 degrees over his sights; filmed, the chin is
                //  down and the eyes look up over them)
                const float line_p = std::asin(std::clamp(glm::normalize(line).y, -1.0f, 1.0f));
                const float fp = std::asin(std::clamp(hf.y, -1.0f, 1.0f)), hi = weapon.stock < 0.5f ? line_p - 0.13f : 2.0f, lo = std::min(std::asin(std::clamp(glm::normalize(line).y, -1.0f, 1.0f)), 0.35f) - tuning.face_below_line;      // (aiming up, the floor stops at 20 degrees less that: a head tips back only so far, the eye then turns up)
                glm::vec3 ax = glm::cross(hf, glm::vec3(0.0f, 1.0f, 0.0f));
                if ((fp >= lo && fp <= hi) || glm::dot(ax, ax) < 1e-8f) return;
                rotate_in_model(head, glm::angleAxis(((fp < lo ? lo : hi) - fp) * sw, glm::normalize(ax)));
                rt.local_to_model(*ctx_, pose_, model_, head);
            };
            // the aim point (other players' copies: 60 m along their aim)
            const glm::vec3 eye0 = eye_now();
            const glm::vec3 T = held_point(eye0);      // (aimdown: on the held line - the aim point itself above the knee)
            // c: the rifle up to the eye: the rear sight eye_relief in front of it, the line of sight through T
            const glm::vec3 d = glm::normalize(T - eye0);
            glm::vec3 r = glm::cross(d, glm::vec3(0.0f, 1.0f, 0.0f));
            r = glm::length(r) > 1e-4f ? glm::normalize(r) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::cross(r, d);
            glm::mat4 A(glm::vec4(r, 0.0f), glm::vec4(u, 0.0f), glm::vec4(-d, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            A[3] = glm::vec4(eye0 + d * weapon.eye_relief - glm::mat3(A) * weapon.sight, 1.0f);
            const glm::vec3 shoulder(model_[size_t(shj)][3]);
            glm::vec3 shoulder_now = shoulder;
            // d: the shoulder up to the (kicked) butt
            const glm::vec3 butt_k(A * offset_for(kick) * glm::vec4(weapon.butt, 1.0f));
            if (clav >= 0 && stock > 1e-3f) {
                const glm::vec3 want_joint = butt_k - glm::mat3(A) * weapon.shoulder_pocket;
                const glm::vec3 pc(model_[size_t(clav)][3]), a = shoulder - pc, b = want_joint - pc;
                if (glm::dot(a, a) > 1e-6f && glm::dot(b, b) > 1e-6f) {
                    const glm::quat q = quat_from_to(glm::normalize(a), glm::normalize(b));
                    const float ang = 2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f));
                    // (up and forward to the butt, never down more than girdle::kMaxDrop: anim/shoulder_girdle.h)
                    rotate_in_model(clav, glm::normalize(glm::quat_cast(girdle::turn(a, b, std::min(ang, 0.9f) * sw * stock, clav_floor[1], clav_ceil[1]))));
                    rt.local_to_model(*ctx_, pose_, model_, clav);
                }
                shoulder_now = glm::vec3(model_[size_t(shj)][3]);
            }
            // e: what the raised shoulder does not reach, the rifle goes to: the butt seated in the
            //    pocket (at most 7 cm of slide) ...
            {
                glm::vec3 gap = (shoulder_now + glm::mat3(A) * weapon.shoulder_pocket) - butt_k;
                const float gl = glm::length(gap);
                if (gl > 0.07f) gap *= 0.07f / gl;
                A[3] += glm::vec4(gap * (sw * stock), 0.0f);
            }
            // e2: A GUN WITHOUT A STOCK COMES BACK ALONG THE LINE OF SIGHT TO WHERE BOTH ARMS HOLD IT (2026-12-13, agent "pistol").
            //     Held out at eye_relief the pistol is at arm's length when the aim is level; aiming up, or on a body whose
            //     shoulders the clip has further back, it is past the reach and the hands stopped short of it (20 cm at +60
            //     degrees). It slides toward the eye - still on the line, the sights still at the eye - by what the shorter arm
            //     lacks (this body's own shoulders and lengths), at most 30 cm.
            out_of_line([&] {
            if (stock < 0.5f) {
                const int sj[2] = { rig[Role::LeftArm], rig[Role::RightArm] };
                float back = 0.0f;
                for (int it = 0; it < 3 && sj[0] >= 0 && sj[1] >= 0; ++it) {
                    glm::mat4 Ab = A;
                    Ab[3] -= glm::vec4(d * back, 0.0f);
                    const glm::mat4 Wb = Ab * offset_for(0.0f);
                    float lack = 0.0f;
                    for (int s2 = 0; s2 < 2; ++s2) {
                        const RifleHand hh = rifle_hand(s2, Wb, glm::vec3(0.0f), 0.0f);
                        const glm::vec3 wr = wrist_at(s2, hh.grip, hh.a1, hh.n1), S = own_pos(sj[s2]);
                        // (filmed, three shooters, 2027-01-01: the firing arm bent 18 - 26 degrees, the supporting one 31 - 37. It was 55 and 46)
                        const float L = (own_l1[s2] + own_l2[s2]) * (s2 == 1 ? 0.980f : 0.962f) + tuning.pistol_girdle * (1.0f - 0.45f * std::clamp(std::abs(d.y) / 0.87f, 0.0f, 1.0f));      // (the shoulders come forward to the gun afterwards - steeply up or down less)
                        const float dist = glm::distance(wr, S);
                        if (dist <= L) continue;
                        // (how far back along d brings the wrist to L from the shoulder)
                        const glm::vec3 r0 = wr - S;
                        const float b = glm::dot(r0, d), c = glm::dot(r0, r0) - L * L, disc = b * b - c;
                        lack = std::max(lack, disc > 0.0f ? b - std::sqrt(disc) : dist - L);
                    }
                    if (lack < 0.002f) break;
                    back = std::min(back + lack, 0.30f);
                }
                A[3] -= glm::vec4(d * (back * sw), 0.0f);
            }
            });
            // f: ... and the eye onto the line of sight: neck and head turned a little (at most 0.10 and
            //    0.14 rad) to bring the right eye eye_relief behind the rear sight
            {
                const glm::vec3 s_now(A * glm::vec4(weapon.sight, 1.0f));
                const glm::vec3 want_eye = s_now - d * weapon.eye_relief;
                auto turn_to = [&](int j, float limit) {
                    if (j < 0) return;
                    const glm::vec3 pj(model_[size_t(j)][3]), e = eye_now();
                    const glm::vec3 a = e - pj, b = want_eye - pj;
                    if (glm::dot(a, a) < 1e-6f || glm::dot(b, b) < 1e-6f) return;
                    const glm::quat q = quat_from_to(glm::normalize(a), glm::normalize(b));
                    const float ang = 2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f));
                    rotate_in_model(j, glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q, std::min(1.0f, ang > 1e-5f ? limit / ang : 1.0f) * sw));
                    rt.local_to_model(*ctx_, pose_, model_, j);
                };
                turn_to(head, 0.16f);          // (the head alone: the neck would add pitch)
                face_floor(d);                 // (the face no lower than the line less face_below_line: above, aimgrid5)
            }
            // g: what is left of the eye's offset from the line of sight, by its direction in the
            //    rifle's frame: SIDEWAYS a roll at the base of the neck about the line (at most 0.20 rad - 0.13 until 2026-12-12: the face now
            //    lies lower on the stock, aimgrid2 - the head leaned over to the stock, no pitch); UP / DOWN and SIDEWAYS the rifle itself (its butt with
            //    it, at most 2 cm of give in the pocket).
            {
                const glm::vec3 rr = glm::normalize(glm::mat3(A) * glm::vec3(1.0f, 0.0f, 0.0f)), uu = glm::normalize(glm::mat3(A) * glm::vec3(0.0f, 1.0f, 0.0f));
                auto eye_off = [&]() {
                    const glm::vec3 sp(A * glm::vec4(weapon.sight, 1.0f));
                    glm::vec3 v = eye_now() - sp;
                    return v - d * glm::dot(v, d);
                };
                if (neck >= 0) {
                    // (2026-12-13, aimdown: the roll's way from what a roll about the line does to the eye - `rate`, metres sideways per
                    //  radian - damped where that is small (least squares, 3 cm). It was tried one way and, if worse, turned the
                    //  other: aiming steeply down the neck lies nearly along the line, the test flipped, and the head and both arms
                    //  jumped 4 - 8 cm sideways in a 0.5 degree step at -80.)
                    const float lat = glm::dot(eye_off(), rr);
                    const float rate = glm::dot(glm::cross(d, eye_now() - glm::vec3(model_[size_t(neck)][3])), rr);
                    const float ang = std::clamp(-lat * rate / (rate * rate + 0.03f * 0.03f), -0.20f, 0.20f) * sw;
                    rotate_in_model(neck, glm::angleAxis(ang, d));
                    rt.local_to_model(*ctx_, pose_, model_, neck);
                }
                // The authored grid and the walking torso can already tilt
                // the head. Soften their combined roll around the face normal
                // without changing where the character looks. Fade near vertical
                // where the horizontal reference becomes ambiguous.
                if (head >= 0 && relax > 0.f && !in.first_person) {
                    const auto q = model_rotation(head);
                    const auto up = glm::inverse(q) * glm::vec3(0,1,0);
                    const float level = smooth01((up.y-.35f)/.35f);
                    const float roll = std::atan2(up.x, up.y);
                    const float relaxed = .205f * std::tanh(roll/.205f);
                    const float correction = (relaxed-roll)*level*relax;
                    pose_[head].r = glm::normalize(pose_[head].r * glm::angleAxis(correction, glm::vec3(0,0,1)));
                    rt.local_to_model(*ctx_, pose_, model_, head);
                }
                const glm::vec3 eo = eye_off();
                const float up = std::clamp(glm::dot(eo, uu), -0.02f, 0.02f), side = std::clamp(glm::dot(eo, rr), -0.02f, 0.02f);
                A[3] += glm::vec4((uu * up + rr * side) * sw, 0.0f);
            }
            // h: THE BORE THROUGH THE AIM POINT (2026-12-12, agent "aimgrid3"; docs/animation/aim_grid.md "The barrel"). Steps
            //    c - g put the LINE OF SIGHT through T; the bore runs parallel to it the sight's height under it (and the pocket's
            //    and the lean's give beside it), so at a near point - the floor 1.8 m away aiming 60 degrees down, a dummy at 5 m -
            //    the barrel passed the crosshair by 2 - 4 degrees (the lab's aim sweeps). The rifle is turned about its rear sight
            //    (the eye stays behind it) until the bore goes through T, never more than 20 degrees.
            //    (2026-12-13, agent "aimdown": in one step, exactly - the bore is a line at |o| from the rear sight; turned about the
            //    sight it passes T when its point |T - sight| away is turned onto T. The fixed-point steps this replaces went wrong
            //    aiming steeply down, the floor under a metre from the muzzle: they ran away to the 20 degree cap (the barrel 19
            //    degrees off at -72), then dropped the turn at once when T came nearer than 0.5 m along the bore (13 degrees; every
            //    joint of both arms 3 - 6 cm in one 0.5 degree step of the view). A turn over the cap is cut to it, not dropped.)
            if (in.has_aim_point && tuning.bore_to_point > 0.0f) {
                const glm::vec3 rs(A * glm::vec4(weapon.sight, 1.0f)), mz(A * glm::vec4(weapon.muzzle, 1.0f));
                const glm::vec3 db = glm::normalize(glm::mat3(A) * glm::vec3(0.0f, 0.0f, -1.0f)), tt = T - rs;
                const glm::vec3 o = (mz - rs) - db * glm::dot(mz - rs, db);      // (the bore's nearest point to the sight)
                const float D = glm::length(tt), h2 = glm::dot(o, o);
                if (D > 0.05f && D * D > 4.0f * h2) {
                    const glm::vec3 on = o + db * std::sqrt(D * D - h2);          // (the bore's point D from the sight, before the turn)
                    glm::quat C = quat_from_to(glm::normalize(on), tt / D);
                    if (C.w < 0.0f) C = -C;
                    const float c_ang = 2.0f * std::acos(std::clamp(C.w, 0.0f, 1.0f));
                    if (c_ang > 1e-6f) A = about(rs, glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), C, std::min(1.0f, 0.35f / c_ang))) * A;
                }
            }
            line_pitch_ = std::asin(std::clamp(d.y, -1.0f, 1.0f));
            if (head >= 0) {         // (where the head looks: its rotation from the rest pose, applied to the model's forward)
                if (!rest_head_ok_) {
                    std::vector<Transform> rp(pose_.size());
                    std::vector<glm::mat4> rm(model_.size());
                    rt.rest_pose(rp);
                    rt.local_to_model(*ctx_, rp, rm);
                    rest_head_q_ = glm::quat_cast(glm::mat3(rm[size_t(head)]));
                    rest_head_ok_ = true;
                }
                const glm::quat rel = glm::quat_cast(glm::mat3(model_[size_t(head)])) * glm::inverse(rest_head_q_);
                const glm::vec3 hf = glm::normalize(rel * glm::vec3(0.0f, 0.0f, -1.0f));
                head_pitch_ = std::asin(std::clamp(hf.y, -1.0f, 1.0f));
            }
            // (OVER HIS COVER, not before his eye: in.gun_lift up and in.gun_back toward him - and no further than both arms hold it,
            //  their elbows still a little bent)
            if (in.gun_lift > 1e-3f) out_of_line([&] {
                A[3] += glm::vec4(glm::vec3(0.0f, in.gun_lift, 0.0f) - glm::normalize(d) * in.gun_back, 0.0f);
                const int sj[2] = { rig[Role::LeftArm], rig[Role::RightArm] };
                for (int it = 0; it < 6 && sj[0] >= 0 && sj[1] >= 0; ++it)
                    for (int s2 = 0; s2 < 2; ++s2) {
                        const RifleHand hh = rifle_hand(s2, A * offset_for(0.0f), glm::vec3(0.0f), 0.0f);
                        const glm::vec3 r0 = wrist_at(s2, hh.grip, hh.a1, hh.n1) - own_pos(sj[s2]);
                        const float over = glm::length(r0) - (own_l1[s2] + own_l2[s2]) * 0.94f;
                        if (over > 0.0f) A[3] -= glm::vec4(glm::normalize(r0) * over, 0.0f);
                    }
            });
            W = blend_frames(W, A * offset_for(kick), sw);
            off = glm::inverse(V) * W;
            W_sight0 = A * offset_for(0.0f);             // (no recoil: where a shot leaves)
            const glm::vec3 e = eye_now(), sw_pt(W * glm::vec4(weapon.sight, 1.0f)), dl = glm::normalize(glm::mat3(W) * glm::vec3(0.0f, 0.0f, -1.0f));
            eye_sight_ = glm::distance(e, sw_pt);
            eye_line_ = glm::length((e - sw_pt) - dl * glm::dot(e - sw_pt, dl));
            {   // (... sideways, + to the rifle's right, and up, + above its line)
                const glm::vec3 off = (e - sw_pt) - dl * glm::dot(e - sw_pt, dl);
                eye_side_ = glm::dot(off, glm::normalize(glm::mat3(W) * glm::vec3(1.0f, 0.0f, 0.0f)));
                eye_up_ = glm::dot(off, glm::normalize(glm::mat3(W) * glm::vec3(0.0f, 1.0f, 0.0f)));
            }
            // (the pocket of the shoulder where it is now - the collarbone may have raised it)
            butt_shoulder_ = glm::distance(glm::vec3(W * glm::vec4(weapon.butt, 1.0f)), shoulder_now + glm::mat3(A) * weapon.shoulder_pocket);
            butt_joint_ = glm::distance(glm::vec3(W * glm::vec4(weapon.butt, 1.0f)), shoulder_now);
        }
    });
    // THE GUN COMES TO THE ARMS (2026-12-10, agent "guns2"; the owner's tour: every guard's rifle hung in front of the body
    // with the left hand open beside it). Seen from outside the gun's place came from the right shoulder alone (the butt's
    // anchor) - whether the arms of the body that is drawn could hold it there was nobody's question: the collarbone used to
    // be swung down to it (the shoulders sank out of the clothes: anim/shoulder_girdle.h), and since that is forbidden the
    // support hand stopped short of the fore-end. Now, by this body's own shoulder joints and arm lengths (in.body_rest):
    //   the support hand out of reach - at the ready or carried the gun TURNS about its butt toward that shoulder (the
    //   muzzle comes up and across, at most gun_turn_max), then MOVES toward it (at most gun_move_max);
    //   the trigger hand out of reach, or folded onto its own shoulder (nearer than gun_near) - the gun moves to / from it.
    // Shouldered (on the sight's line) it does neither: there the support hand slides back along the fore-end (below).
    // (the answer is EASED - gun_halflife: a shot's kick is not undone by it, the arms' swing of a walk does not wag the gun; and a
    //  gun that does not hang at the ready - ready_pitch and ready_yaw 0: it points where the view does - is moved, never turned)
    glm::vec3 gun_shift(0.0f);
    const bool gun_solve = !in.first_person && held_ == HeldItem::Rifle && tuning.hand_ik && tuning.gun_to_arms && tuning.shoulder_weapon && in.lod < 3;
    if (!gun_solve) gun_init_ = false;
    if (gun_solve) out_of_line([&] {      // ("armsplit": the gun brought to the arms)
        const glm::mat4 W0 = W;
        const bool hangs = std::abs(weapon.ready_pitch) + std::abs(weapon.ready_yaw) > 1e-3f;
        // (only a gun that is down - at the ready, carried: aimed, its butt is in the shoulder and stays there; not while it is drawn or put away)
        const float free = (1.0f - sw) * (1.0f - reload_w_) * (1.0f - lowered) * std::max(ready, carry), turn_w = free * std::max(hangs ? sunk : 0.0f, carry);
        const int ual = rig[Role::LeftArm], uar = rig[Role::RightArm];
        out_of_line([&] {
        for (int it = 0; it < 3 && free > 1e-3f && ual >= 0 && uar >= 0; ++it) {
            out_of_line([&] {
            {   // the support hand
                const RifleHand h = rifle_hand(0, W, glm::vec3(0.0f), 0.0f);
                // (the hand may slide gun_slide back along the fore-end and the shoulder comes forward a little - both happen below;
                //  only what is short beyond those is the gun's to make up)
                const glm::vec3 back = glm::normalize(glm::mat3(W) * glm::vec3(0.0f, 0.0f, 1.0f));
                const glm::vec3 wr = wrist_at(0, h.grip, h.a1, h.n1) + back * tuning.gun_slide, S = own_pos(ual), B(W * glm::vec4(weapon.butt, 1.0f));
                const float L = (own_l1[0] + own_l2[0]) * tuning.gun_arm_reach + tuning.gun_girdle;
                if (glm::distance(wr, S) > L) {
                    const glm::vec3 p = wr - B, s = S - B;
                    const float r = glm::length(p), d = glm::length(s);
                    if (turn_w > 1e-3f && r > 0.05f && d > 0.05f) {
                        const float c = std::clamp((r * r + d * d - L * L) / (2.0f * r * d), -1.0f, 1.0f);
                        const float th = std::acos(std::clamp(glm::dot(p, s) / (r * d), -1.0f, 1.0f)), need = th - std::acos(c);
                        const glm::vec3 ax = glm::cross(p, s);
                        if (need > 1e-4f && glm::dot(ax, ax) > 1e-10f)
                            W = about(B, glm::angleAxis(std::min(need, tuning.gun_turn_max) * turn_w, glm::normalize(ax))) * W;
                    }
                    const RifleHand h2 = rifle_hand(0, W, glm::vec3(0.0f), 0.0f);
                    const glm::vec3 w2 = wrist_at(0, h2.grip, h2.a1, h2.n1) + glm::normalize(glm::mat3(W) * glm::vec3(0.0f, 0.0f, 1.0f)) * tuning.gun_slide;
                    const float ex = glm::distance(w2, S) - L;
                    if (ex > 0.0f) W[3] -= glm::vec4(glm::normalize(w2 - S) * (std::min(ex, tuning.gun_move_max) * free), 0.0f);
                }
            }
            });
            {   // the trigger hand
                const RifleHand h = rifle_hand(1, W, glm::vec3(0.0f), 0.0f);
                const glm::vec3 wr = wrist_at(1, h.grip, h.a1, h.n1), S = own_pos(uar);
                const float L = (own_l1[1] + own_l2[1]) * tuning.gun_arm_reach, dist = glm::distance(wr, S);
                if (dist > L) W[3] -= glm::vec4((wr - S) / dist * (std::min(dist - L, tuning.gun_move_max) * free), 0.0f);
                else if (dist < tuning.gun_near && dist > 1e-3f) {
                    // (away from the shoulder, level and forward: never up into the face or down)
                    glm::vec3 out = glm::mat3(V) * glm::vec3(0.0f, 0.0f, -1.0f);
                    out.y = 0.0f;
                    if (glm::dot(out, out) > 1e-6f) W[3] += glm::vec4(glm::normalize(out) * (std::min(tuning.gun_near - dist, tuning.gun_move_max) * free), 0.0f);
                }
            }
        }
        });
        {
            const glm::vec3 B0(W0 * glm::vec4(weapon.butt, 1.0f));
            const glm::vec3 mov = glm::vec3(W * glm::vec4(weapon.butt, 1.0f)) - B0;
            const glm::vec3 rot = quat_to_scaled_axis(glm::normalize(glm::quat_cast(glm::mat3(W) * glm::transpose(glm::mat3(W0)))));
            if (!gun_init_ || in.teleported) { gun_mov_s_ = mov; gun_rot_s_ = rot; gun_mov_v_ = gun_rot_v_ = glm::vec3(0.0f); gun_mov_t_ = mov; gun_rot_t_ = rot; gun_free_ = free; gun_turnw_ = turn_w; gun_init_ = true; }
            const float dts = std::clamp(in.dt, 0.0f, 0.1f);
            // (a shot's kick is the gun's own: the answer waits for it to be over - what it was by the weights of then, and they go on: 2027-01-01,
            //  it all stood still until the kick was over, which in automatic fire is the end of the magazine; a rifle that had hung across
            //  the body fired thirty rounds 13 degrees aside, and aimed it lay 12 cm too high, on top of the shoulder)
            const bool burst = kick >= 1e-3f && kick_gain_ < 1.0f;
            if (kick < 1e-3f || burst) { gun_mov_t_ = mov; gun_rot_t_ = rot; gun_free_ = free; gun_turnw_ = turn_w; }
            spring_to(gun_mov_s_, gun_mov_v_, gun_mov_t_ * std::clamp(free / std::max(gun_free_, 1e-3f), 0.0f, 1.0f), tuning.gun_halflife, dts);
            spring_to(gun_rot_s_, gun_rot_v_, gun_rot_t_ * std::clamp(turn_w / std::max(gun_turnw_, 1e-3f), 0.0f, 1.0f), turn_w > 1e-3f ? tuning.gun_halflife : 0.03f, dts);      // (level to fire: as quick as it comes up)
            const float ra = glm::length(gun_rot_s_);
            const glm::quat q = ra > 1e-6f ? glm::angleAxis(ra, gun_rot_s_ / ra) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            W = glm::translate(glm::mat4(1.0f), gun_mov_s_) * about(B0, q) * W0;
            gun_shift = gun_mov_s_;
        }
        off = glm::inverse(V) * W;
    });
    // STOWED, seen from outside (2026-12-10, agent "guns2"; the owner's tour: in a talk the player held his gun level at the
    // bartender): the rifle hangs at the right side in the trigger hand - the arm nearly straight down from this body's own
    // shoulder, the hand's line along the forearm, the muzzle to the ground just in front of the foot, the gun's top forward.
    // The support arm is given back to the clip below.
    if (!in.first_person && stow > 1e-3f && held_ == HeldItem::Rifle && rig[Role::RightArm] >= 0) {
        const glm::quat q = quat_yaw(-0.10f) * rot_x(-1.62f);
        glm::mat4 A = glm::mat4_cast(q);
        const glm::vec3 a1 = glm::normalize(q * weapon.r_fingers);
        glm::vec3 n1 = glm::normalize(q * weapon.r_palm);
        n1 = glm::normalize(n1 - a1 * glm::dot(n1, a1));
        const glm::vec3 wrist = own_pos(rig[Role::RightArm]) + glm::vec3(0.055f, -(own_l1[1] + own_l2[1]) * 0.95f, -0.035f);
        const glm::vec3 grip = wrist + a1 * (set_.hand[1].palm * own_palm[1] * 0.80f) + n1 * 0.028f;
        A[3] = glm::vec4(grip - q * weapon.grip_r, 1.0f);
        if (in.one_hand && weapon.stock < 0.5f) A = one_hand_frame(own_pos(rig[Role::RightArm]), own_l1[1] + own_l2[1], set_.hand[1].palm * own_palm[1], in);
        W = blend_frames(W, A, stow);
        off = glm::inverse(V) * W;
    }
    // IN THE HOLSTER (above): on the right hip, carried by the pelvis - the mouth weapon.holster_at from the hip joint, the gun
    // muzzle down (the bore along the holster's -y), the grip back, raked; as far as it is not drawn the gun's frame is that.
    out_of_line([&] {
    if (du < 1.0f && rig[Role::Hips] >= 0 && rig[Role::RightUpLeg] >= 0) {
        const glm::vec3 hip_joint = own_pos(rig[Role::RightUpLeg]);
        out_of_line([&] {
            const glm::mat3 Rh(model_[size_t(rig[Role::Hips])]);
            const glm::mat3 Rk = Rh * glm::mat3_cast(rot_x(weapon.holster_rake));
            glm::mat3 G;
            G[0] = Rk[0]; G[1] = -Rk[2]; G[2] = Rk[1];
            const glm::vec3 mouth = hip_joint + Rh * weapon.holster_at;
            glm::mat4 Hm(G);
            Hm[3] = glm::vec4(mouth + Rk * glm::vec3(0.012f, -0.155f, 0.004f) - G * weapon.muzzle, 1.0f);
            const glm::quat q = glm::slerp(glm::quat_cast(glm::mat3(Hm)), glm::quat_cast(glm::mat3(W)), gun_k);
            const glm::vec3 p = glm::mix(glm::vec3(Hm[3]), glm::vec3(W[3]), gun_k);
            W = glm::mat4_cast(q);
            // (out of it and up in an arc: clear of the hip, not through the belly)
            W[3] = glm::vec4(p + Rh * glm::vec3(0.05f, 0.03f, -0.03f) * std::sin(3.14159265f * gun_k), 1.0f);
            off = glm::inverse(V) * W;
        });
    }
    });
    weapon_offset_ = off;
    // Where a shot leaves from: this stance, level, before the recoil. (A weapon at the ready is
    // level by the time the shot shows: the shot itself brings it up.)
    out_of_line([&] {
    {
        glm::mat4 f = offset_for(0.0f);
        if (ads > 1e-4f) f = glm::translate(glm::mat4(1.0f), weapon.ads_shift_fp * ads) * f;
        if (ready > 1e-4f && in.first_person)
            f = glm::translate(glm::mat4(1.0f), weapon.ready_shift_fp * ready) * f * about(weapon.grip_r, glm::angleAxis(weapon.ready_roll_fp * ready, kBack));
        glm::mat4 Wf = V * f;
        if (!in.first_person && held_ == HeldItem::Rifle && tuning.shoulder_weapon) {
            const glm::vec3 shoulder(model_[size_t(rig[Role::RightArm])][3]);
            const glm::vec3 anchor = shoulder + glm::mat3(V) * weapon.shoulder_offset + ready_frame * (weapon.ready_shift * ready);
            Wf[3] += glm::vec4(anchor - glm::vec3(V * offset_for(0.0f) * glm::vec4(weapon.butt, 1.0f)), 0.0f);
        }
        Wf[3] += glm::vec4(gun_shift, 0.0f);      // (where the arms hold it: THE GUN COMES TO THE ARMS)
        Wf = corr * Wf;                     // (on the aim point too)
        if (sw > 1e-3f) Wf = blend_frames(Wf, W_sight0, sw);      // (and through the sight)
        weapon_fire_offset_ = glm::inverse(V) * Wf;
    }
    });
    mag_visible_ = false;
    const glm::mat3 Wr(W), Vr(V);
    weapon_frame_ = W;
    auto wpt =[&](glm::vec3 v) { return glm::vec3(W * glm::vec4(v, 1.0f)); };
    muzzle_pos_ = wpt(weapon.muzzle);
    muzzle_dir_ = glm::normalize(Wr * glm::vec3(0.0f, 0.0f, -1.0f));
    if (!tuning.hand_ik || in.lod >= 3) return;

    for (int side = 0; side < 2; ++side) out_of_line([&] {      // ("armsplit": each hand onto its grip, compiled as a function of its own; a `return` is the next side)
        const AnimationSet::Hand& H = set_.hand[side];
        const int sh = rig[side == 0 ? Role::LeftShoulder : Role::RightShoulder], ua = rig[side == 0 ? Role::LeftArm : Role::RightArm],
                  fa = rig[side == 0 ? Role::LeftForeArm : Role::RightForeArm], hd = rig[side == 0 ? Role::LeftHand : Role::RightHand];
        if (!H.ok) return;
        const float sx = side == 0 ? -1.0f : 1.0f;
        glm::vec3 grip(0.0f), a1(0.0f, 0.0f, -1.0f), n1(0.0f, -1.0f, 0.0f);
        glm::vec3 pole(sx * 0.9f, -1.0f, 0.5f);
        // (shouldered: the right elbow down and out - about 40 degrees - the support elbow down, not winged)
        if (sw > 1e-3f && held_ == HeldItem::Rifle) pole = glm::mix(pole, side == 1 ? glm::vec3(0.8f, -0.75f, 0.3f) : glm::vec3(-0.45f, -1.0f, 0.25f), sw);
        float curl[3] = { 0.9f, 1.15f, 0.8f };
        float index_curl = 1.0f;
        bool free_arm = false, grip_thumb = false, flat_hand = false;
        glm::quat hand_q(1.0f, 0.0f, 0.0f, 0.0f);
        glm::vec3 hand_p(0.0f);
        HandPose loading;
        const HandPose* hp = nullptr;                          // (the fingers one by one, where what is held has a pose for them)
        out_of_line([&] {
        if (held_ == HeldItem::Torch && side == 1) {
            // Fist round the torch body, thumb forward along it.
            const glm::vec3 f = glm::normalize(in.torch_fwd), r = glm::normalize(in.torch_right), u = glm::cross(r, f);
            grip = in.torch_pos - f * 0.030f + r * 0.012f;
            pole = glm::vec3(0.30f, -1.0f, 0.85f);
            a1 = glm::normalize(f * 0.80f - u * 0.60f);
            n1 = -r;
            curl[0] = 1.15f; curl[1] = 1.35f; curl[2] = 0.9f;
        } else if (held_ == HeldItem::Rifle && side == 1) {
            // Right hand on the pistol grip, index finger on the trigger.
            const RifleHand h0 = rifle_hand(1, W, glm::vec3(0.0f), 0.0f);
            grip = h0.grip; a1 = h0.a1; n1 = h0.n1;
            index_curl = 0.45f;
            hp = &weapon.pose_r;
        } else if (held_ == HeldItem::Rifle && side == 0) {
            // Left hand round the fore-end; during a reload it goes to the magazine and back.
            // (the palm's centre on the fore-end's surface, facing its axis: grip_l is the middle of its underside)
            const glm::vec3 lp = glm::normalize(weapon.l_palm);
            const glm::vec3 on_gun = weapon.fore_r > 0.0f ? weapon.grip_l + glm::vec3(0.0f, weapon.fore_r, 0.0f) - lp * weapon.fore_r : weapon.grip_l;
            const RifleHand h0 = rifle_hand(0, W, glm::vec3(0.0f), 0.0f);
            grip = h0.grip;
            out_of_line([&] {
            if (reload_w_ > 1e-3f) {
                // THE RELOAD (2026-12-13, agent "reload"; the pistol's from agent "pistol"): the support hand's path over the
                // reload's phases (WeaponDef reload_mag_out .. reload_chamber; reload_phase()). MagOut: to the magazine in its
                // well (mag_well) and strips it down - let go at reload_mag_out (the game drops the old one). Fetch: to the
                // pouch on the belt (reload_belt, from the left hip joint) - the fresh one taken at reload_grab - and back under
                // the well. MagIn: pushed up and home (seated at reload_mag_in). Chamber: a long gun's bolt slapped from the
                // left (reload_slap, reload_bolt); a handgun's hand straight back to the grip (the slide stop under the thumb).
                // Done: back on the fore-end / grip. The gun stays in the trigger hand, canted (tilt).
                const bool belt_ok = rig[Role::Hips] >= 0 && rig[Role::LeftUpLeg] >= 0;
                const glm::vec3 hip_joint = belt_ok ? own_pos(rig[Role::LeftUpLeg]) : glm::vec3(0.0f);
                const glm::vec3 a = weapon.holster ? h0.grip : wpt(on_gun);
                out_of_line([&] {
                    const glm::vec3 well = wpt(weapon.mag_well), under = wpt(weapon.mag_well + glm::vec3(0.0f, -0.09f, 0.015f));
                    const glm::vec3 belt = belt_ok ? hip_joint + glm::mat3(model_[size_t(rig[Role::Hips])]) * weapon.reload_belt : wpt(weapon.reload_hand);
                    const glm::vec3 bolt = wpt(weapon.reload_bolt), bolt_off = wpt(weapon.reload_bolt + glm::vec3(-0.07f, 0.01f, 0.0f));
                    const ReloadTimes T = reload_times(weapon);
                    const float u = reload_u_, reach = 0.55f * T.mag_out, dwell = 0.04f;
                    auto seg = [](float u0, float u1, float x) { return u1 > u0 ? smooth01(std::clamp((x - u0) / (u1 - u0), 0.0f, 1.0f)) : 1.0f; };
                    glm::vec3 path;
                    if (weapon.break_action) {
                        const glm::vec3 pouch = glm::vec3(glm::inverse(W)*glm::vec4(belt,1.f));
                        path = wpt(weapon.grip_r + rook::hand(u, on_gun-weapon.grip_r, pouch-weapon.grip_r));
                    } else if (u < reach) path = glm::mix(a, well, seg(0.0f, reach, u));
                    else if (u < T.mag_out) path = glm::mix(well, under, seg(reach, T.mag_out, u));
                    else if (u < T.grab - dwell) path = glm::mix(under, belt, seg(T.mag_out, T.grab - dwell, u));
                    else if (u < T.grab + dwell) path = belt;
                    else if (u < T.fetch) path = glm::mix(belt, under, seg(T.grab + dwell, T.fetch, u));
                    else if (u < T.mag_in) path = glm::mix(under, well, seg(T.fetch, T.mag_in, u));
                    else if (weapon.reload_slap) {
                        const float mid = T.mag_in + 0.6f * (T.chamber - T.mag_in);
                        if (u < mid) path = glm::mix(well, bolt_off, seg(T.mag_in, mid, u));
                        else if (u < T.chamber) path = glm::mix(bolt_off, bolt, seg(mid, T.chamber, u));
                        else path = glm::mix(bolt, a, seg(T.chamber, 1.0f, u));
                    }
                    else path = glm::mix(well, a, seg(T.mag_in, T.chamber, u));
                    grip = glm::mix(grip, path, reload_w_);
                    // (the fresh magazine only: from the pouch to the well - the old one is the game's, dropped at MagOut)
                    mag_visible_ = reload_t_ >= 0.0f && reload_w_ > 0.5f && u >= T.grab && u < T.mag_in;      // (interrupted: let go)
                    mag_pos_ = glm::vec3(glm::inverse(W) * glm::vec4(path, 1.0f));
                });
            }
            });
            a1 = h0.a1;
            n1 = h0.n1;
            curl[0] = 1.05f; curl[1] = 1.30f; curl[2] = 0.85f;
            grip_thumb = true;
            hp = &weapon.pose_l;
            out_of_line([&] {
            if (weapon.break_action && reload_w_ > .001f) {
                // Follow the moving fore-end. Roll over to cradle both shells,
                // opening the fingers on the way to the belt and after seating.
                const float u = reload_u_;
                const float carry = (rook::ease(.21f,.375f,u)-rook::ease(.68f,.805f,u))*reload_w_;
                const float pinch = (rook::ease(.355f,rook::grab,u)-rook::ease(.64f,.69f,u))*reload_w_;
                const float open = (rook::ease(.16f,.26f,u)-rook::ease(.74f,.813f,u))*reload_w_;
                const glm::mat3 moving = Wr * glm::mat3(rook::barrels(u));
                const glm::vec3 along = moving * glm::vec3(.84f,-.19f,-.50f);
                const glm::vec3 inward = moving * glm::vec3(.27f,.96f,0.f);
                a1 = glm::normalize(glm::mix(a1,along,reload_w_));
                n1 = glm::normalize(glm::mix(n1,inward,reload_w_));
                a1 = glm::normalize(glm::mix(a1,moving*glm::vec3(.34f,.78f,-.54f),carry));
                n1 = glm::normalize(glm::mix(n1,moving*glm::vec3(.93f,-.32f,.11f),carry));
                loading = weapon.pose_l;
                for (int finger=0; finger<4; ++finger) {
                    const float close = pinch * (1.f+.045f*finger);
                    for (int j=0; j<3; ++j)
                        loading.curl[finger][j] *= 1.f-.73f*open+.63f*close;
                }
                loading.thumb[0] += .43f*pinch;
                loading.thumb[2] += .24f*pinch;
                hp = &loading;
            }
            });
        } else if (held_ == HeldItem::Tablet && side == 1) {
            // The tablet lies on the right hand.
            // (2026-12-10, guns2: the fingers lie flat under it - curled 14 - 17 degrees their tips came up through the screen: "loose
            //  fingertip blobs ... with no hand attached" in the player's own view; the hand a finger's thickness lower)
            grip = wpt(weapon.tablet_centre + glm::vec3(0.015f, -0.047f, 0.025f));
            a1 = glm::normalize(Vr * glm::vec3(-0.35f, 0.55f, -0.75f));
            n1 = glm::normalize(Vr * glm::vec3(-0.25f, 0.70f, 0.65f));
            if (weapon.tablet_roll != 0.0f) n1 = glm::angleAxis(weapon.tablet_roll, a1) * n1;
            curl[0] = 0.04f; curl[1] = 0.05f; curl[2] = 0.03f;
            flat_hand = true;
        } else {
            free_arm = true;                                    // swings as the capture has it
            pole_prev_ok_[side] = false;
            curl[0] = 0.35f; curl[1] = 0.45f; curl[2] = 0.3f;
        }
        });
        if (!free_arm) {
            n1 = glm::normalize(n1 - a1 * glm::dot(n1, a1));
            glm::vec3 wrist = wrist_at(side, grip, a1, n1);
            // (the arm that has to reach it: the drawn body's own - its shoulder joint, its lengths)
            const float reach = (own_l1[side] + own_l2[side]) * 0.985f;
            // THE HAND IN LINE WITH THE FOREARM (2026-12-10, agent "guns2"): a rifle's hand takes the turn on its grip that
            // the forearm asks for (rifle_hand above) - the forearm as this body's arm will come to it, its elbow where
            // anim/arm_swivel.h puts it. Two rounds: the hand's turn moves the wrist, which moves the forearm a little.
            const bool rifle_grip = held_ == HeldItem::Rifle && (side == 1 || weapon.fore_r > 0.0f);
            const float follow_k = rifle_grip ? (side == 1 ? 1.0f : 1.0f - reload_w_) * (1.0f - lowered) : 0.0f;      // (the trigger hand stays as it is through a reload)
            const float turn_k = follow_k * (in.first_person ? weapon.fp_follow : 1.0f);      // (how far the hand turns on its grip: less in the own view, where the shoulder does it)
            const float elbow_top = side == 0 ? weapon.l_elbow_top : weapon.r_elbow_top, inline_k = side == 0 ? weapon.l_inline : weapon.r_inline * (in.first_person ? 1.0f : glm::mix(weapon.r_inline_low, 1.0f, std::clamp(sw, 0.0f, 1.0f)));
            // (an arm a person has - anim/arm_swivel.h arm_pole: the forearm's pronation and the upper arm's twist inside their ranges)
            float fp_top_y = 1e9f;      // (the own view: the support elbow's top, model y - under the picture, set with the shoulder below)
            const int chest_j = rig[Role::Spine2];
            const glm::mat3 chest_r = chest_j >= 0 ? glm::mat3(model_[size_t(chest_j)]) : glm::mat3(1.0f);
            // (the player's own view: the shoulder joint is where the view needs it - its twist against the chest is nobody's to see)
            const glm::vec3 arm_a0 = in.first_person ? glm::vec3(0.0f) : own.empty() ? skd.rest_pos[size_t(fa)] - skd.rest_pos[size_t(ua)] : own[size_t(fa)] - own[size_t(ua)];
            // (of two places as good, the one the elbow had last frame: no flip between them from frame to frame)
            glm::vec3 pole_hint = pole_prev_ok_[side] && held_ == HeldItem::Rifle ? pole_prev_[side] : pole;
            elbow_weight_ = sw * std::max(fitted, moving);
            auto arm_pole = [&](glm::vec3 s, glm::vec3 w, glm::vec3 hand, glm::vec3 palm) {
                if (!(held_ == HeldItem::Rifle && inline_k > 0.0f)) return pole;
                const glm::vec3 p_in = swivel::arm_pole(s, w, own_l1[side], own_l2[side], hand, palm, sx, chest_r, arm_a0,
                                                        pole_hint, std::min(s.y + elbow_top, fp_top_y), 48, true, elbow_weight_);
                return glm::mix(pole, p_in * glm::length(pole), inline_k);
            };
            // IN THE PLAYER'S OWN VIEW THE SHOULDER GOES WHERE THE FOREARM NEEDS IT (2026-12-10, agent "guns2"). The view decides
            // where the gun is - the trigger hand's wrist 6 - 12 cm from its own shoulder joint at the ready: an arm folded
            // double, the forearm coming from anywhere but along the hand (the trigger wrist 25 - 48 degrees on the builds).
            // Nobody sees his own shoulder joint: it is moved (at most fp_shoulder_move) to where an elbow one forearm behind
            // the wrist, along the hand, is one upper arm away - then the forearm IS the hand's line and the hand keeps the
            // turn on its grip that the owner approved.
            bool fp_planned = false;
            glm::vec3 fp_elbow(0.0f);
            out_of_line([&] {
            if (in.first_person && follow_k > 1e-3f && weapon.fp_shoulder_move > 0.0f) {
                const glm::vec3 s = own_pos(ua);
                glm::vec3 e = wrist - a1 * own_l2[side];
                if (side == 0) {
                    // (the support elbow stays UNDER the picture - the owner, grip5: "Lower arm is too high" -: in the view's
                    //  frame no higher than fp_elbow_under of its distance out below the eye's line, the forearm rising to the hand)
                    // (2026-12-13, aimdown: in the view's frame with its pitch eased as the body's - AnimTuning::aim_line_down. In
                    //  the view itself, looking steeply down, "under the picture" is back toward the chest, and the elbow was
                    //  pushed up and over the top - past the joint limits by 60 degrees, 10 cm a 0.5 degree step at -72)
                    const glm::mat4 Ve = eased_view(V, tuning.aim_line_down, tuning.aim_line_knee), Vi = glm::inverse(Ve);
                    glm::vec3 ev(Vi * glm::vec4(e, 1.0f));
                    const glm::vec3 wv(Vi * glm::vec4(wrist, 1.0f));
                    const float top = std::min(-weapon.fp_elbow_under * glm::mix(1.0f, weapon.fp_aim_view, ads) * std::max(-ev.z, 0.0f), wv.y - 0.03f);      // (aimed the view is narrower: its lower edge nearer the eye line - fp_aim_view)
                    if (ev.y > top) {
                        ev.y = top;
                        e = glm::vec3(Ve * glm::vec4(ev, 1.0f));
                        const glm::vec3 d = e - wrist;
                        if (glm::dot(d, d) > 1e-8f) e = wrist + glm::normalize(d) * own_l2[side];
                    }
                    fp_top_y = e.y + 0.02f;
                }
                // ... and where the FOREARM can hold the hand so (the owner: "an impossible rotation of the arm"): the upper arm is
                // laid in the plane that gives the forearm a pronation it has (fp_pron: the support hand supinated, palm up and
                // in; the trigger hand near the neutral) - anim/arm_swivel.h arm_twist read backward: the hinge from the palm's
                // normal, then the upper arm bent back from the forearm about it by the flexion that moves the joint least.
                {
                    const glm::vec3 f = glm::normalize(wrist - e);
                    glm::vec3 p = n1 - f * glm::dot(n1, f);
                    if (glm::dot(p, p) > 1e-6f) {
                        p = glm::normalize(p);
                        const float t = glm::radians(side == 0 ? glm::mix(weapon.fp_pron_l, weapon.fp_pron_l_aimed, ads) : weapon.fp_pron_r);
                        const glm::vec3 m = glm::angleAxis(sx * t, f) * p, h = -sx * m;
                        // (2026-12-13, aimdown: the eleven flexions weighed softly - a soft minimum, 1 cm wide - not the best one taken: the
                        //  best one changed from one sample to the next as the view went down, and the shoulder stepped 3 cm with it)
                        glm::vec3 cand[11]; float cd[11]; float bd = 1e9f;
                        for (int i = 0; i <= 10; ++i) {
                            const float th = glm::radians(40.0f + 10.0f * float(i));
                            const glm::vec3 a = glm::angleAxis(-th, h) * f;
                            const glm::vec3 sc = e - a * own_l1[side];
                            // (the shoulder over its elbow rather than under, and BEHIND the eye: in front of it the upper arm lay
                            //  across the lower left of the picture - seen in the first run)
                            const float sz = glm::vec3(glm::inverse(V) * glm::vec4(sc, 1.0f)).z;
                            const float dd = glm::distance(sc, s) + (sc.y < e.y ? 2.0f * (e.y - sc.y) : 0.0f) + (sz < 0.04f ? 4.0f * (0.04f - sz) : 0.0f);
                            cand[i] = sc; cd[i] = dd; bd = std::min(bd, dd);
                        }
                        glm::vec3 best_s(0.0f); float wsum = 0.0f;
                        for (int i = 0; i <= 10; ++i) { const float wgt = std::exp(-(cd[i] - bd) / 0.01f); best_s += cand[i] * wgt; wsum += wgt; }
                        best_s /= wsum;
                        glm::vec3 d = best_s - s;
                        const float dl = glm::length(d);
                        const float move_max = glm::mix(weapon.fp_shoulder_move, weapon.fp_shoulder_move_aimed, ads);
                        if (dl > move_max) d *= move_max / dl;
                        pose_[size_t(ua)].t += glm::inverse(model_rotation(sh)) * (d * follow_k);
                        rt.local_to_model(*ctx_, pose_, model_, sh);
                    }
                }
                fp_planned = true; fp_elbow = e;
            }
            });
            glm::vec3 grip_base = follow_k > 1e-3f ? rifle_hand(side, W, glm::vec3(0.0f), 0.0f).grip : grip;
            // THE SUPPORT HAND'S PLACE ROUND THE FORE-END, CHOSEN FOR AN ARM A PERSON HAS (2026-12-10, agent "guns2"; the owner: the
            // support arm "weirdly twisted, like an impossible rotation of the arm"). Palm up under the gun is a forearm turned
            // right over (supination -90): held so with the elbow out at the side it is past what a forearm turns, and the
            // skin showed it. Thirteen places round the fore-end are tried (l_roll_twist either way of l_palm's); for each the elbow
            // is put by anim/arm_swivel.h arm_pole (coarse) and the hand laid along the forearm as far as it may; the place
            // with the least wrist bend AND the forearm's pronation and the upper arm's twist inside a person's ranges is
            // taken, a place near l_palm's preferred. Eased over time (a choice among thirteen would step).
            if (side == 0 && follow_k > 1e-3f && weapon.fore_r > 0.0f && weapon.l_roll_twist > 0.0f && in.lod == 0 && !in.first_person) {
                const glm::vec3 s = own_pos(ua);
                float best = 0.0f, bc = 1e30f, cost13[13]; int bi = 6;
                for (int i = 0; i < 13; ++i) {
                    l_roll_set = true; l_roll_now = weapon.l_roll_twist * (float(i) - 6.0f) / 6.0f;
                    RifleHand h = rifle_hand(0, W, glm::vec3(0.0f), 1.0f);
                    glm::vec3 wr = wrist_at(0, h.grip, h.a1, h.n1), e = s;
                    for (int it = 0; it < 2; ++it) {
                        const glm::vec3 p = inline_k > 0.0f ? swivel::arm_pole(s, wr, own_l1[0], own_l2[0], h.a1, h.n1, sx, chest_r, arm_a0, pole_hint, s.y + elbow_top, 24, false, elbow_weight_) : pole;
                        e = elbow_of(s, wr, own_l1[0], own_l2[0], p);
                        if (glm::distance(wr, e) < 1e-4f) break;
                        h = rifle_hand(0, W, glm::normalize(wr - e), turn_k);
                        wr = wrist_at(0, h.grip, h.a1, h.n1);
                    }
                    const float bend = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(wr - e), h.a1), -1.0f, 1.0f)));
                    const swivel::ArmTwist t = swivel::arm_twist(s, e, wr, h.n1, sx, chest_r, arm_a0);
                    const float pe = std::max({ 0.0f, t.pron - (swivel::kPronMax - swivel::kTwistEase), (swivel::kPronMin + swivel::kTwistEase) - t.pron }), ue = std::max(0.0f, std::abs(t.upper) - (swivel::kUpperTwistMax - swivel::kTwistEase));
                    const float c = bend * bend + 6.0f * pe * pe + 6.0f * ue * ue + 0.02f * glm::degrees(l_roll_now) * glm::degrees(l_roll_now);
                    cost13[i] = c;
                    if (c < bc) { bc = c; best = l_roll_now; bi = i; }
                }
                // (2026-12-13, aimdown: the place kept until another is clearly better - 15 % and 10 under it: two places nearly as good
                //  traded the lead back and forth as the aim went down, and the hand slid round the fore-end and back. A neighbour
                //  is taken as before: one step, 0.35 rad, eased by the spring below - 2 - 3 cm at the hand in the slow sweep.
                //  Tried and dropped: the bottom of the parabola between the places - smooth, but the drawn body's support wrist
                //  then bent 25.3 degrees on one of the cast, over the rule's 25: the hold test)
                if (l_roll_init_ && l_roll_pick_ >= 0 && std::abs(l_roll_pick_ - bi) > 1 && !(bc < 0.85f * cost13[l_roll_pick_] - 10.0f)) bi = l_roll_pick_;
                l_roll_pick_ = bi;
                best = weapon.l_roll_twist * (float(bi) - 6.0f) / 6.0f;
                if (!l_roll_init_ || in.teleported) { l_roll_s_ = best; l_roll_v_ = 0.0f; l_roll_init_ = true; }
                spring_to(l_roll_s_, l_roll_v_, best, 0.10f, std::clamp(in.dt, 0.0f, 0.1f));
                l_roll_now = l_roll_s_ * follow_k; l_roll_set = true;
                dbg_.l_roll = l_roll_now; dbg_.l_roll_best = best;
            } else if (side == 0) { l_roll_set = false; l_roll_init_ = false; l_roll_pick_ = -1; }
            if (follow_k > 1e-3f)
                for (int it = 0; it < 2; ++it) {
                    const glm::vec3 s = own_pos(ua);
                    const glm::vec3 e = elbow_of(s, wrist, own_l1[side], own_l2[side], arm_pole(s, wrist, a1, n1));
                    if (glm::distance(wrist, e) < 1e-4f) break;
                    const RifleHand h = rifle_hand(side, W, glm::normalize(wrist - e), turn_k);
                    grip += (h.grip - grip_base) * (1.0f - reload_w_);      // (the palm's place goes round the fore-end with it)
                    grip_base = h.grip;
                    a1 = h.a1; n1 = h.n1;
                    wrist = wrist_at(side, grip, a1, n1);
                }
            // The shoulder girdle goes a little of the way toward a far reach.
            // and as far as it takes (within what a shoulder can do) when the arm alone is too short.
            float budget = 0.55f;
            if (side == 1 && held_ == HeldItem::Rifle) budget *= 1.0f - sw * std::clamp(weapon.stock, 0.0f, 1.0f);      // (shouldered: the butt is in this shoulder - it stays where it is)
            out_of_line([&] {
            for (int it = 0; it < 3 && budget > 1e-3f; ++it) {
                const glm::vec3 ps(model_[size_t(sh)][3]), pa(model_[size_t(ua)][3]);
                const glm::vec3 d0 = pa - ps, d1 = wrist - ps;
                if (glm::dot(d0, d0) < 1e-8f || glm::dot(d1, d1) < 1e-8f) break;
                const glm::vec3 full = quat_to_scaled_axis(quat_from_to(glm::normalize(d0), glm::normalize(d1)));
                const float full_len = glm::length(full);
                if (full_len < 1e-4f) break;
                const float deficit = glm::length(wrist - own_pos(ua)) - reach;
                float ang = it == 0 ? 0.18f * full_len : 0.0f;
                if (deficit > 0.0f) ang = std::max(ang, 1.3f * deficit / glm::length(d0));
                ang = std::min({ ang, full_len, budget });
                if (ang < 1e-4f) break;
                budget -= ang;
                // (forward toward the wrist, never DOWN to it: anim/shoulder_girdle.h - at the low ready the hands are well
                //  under the shoulder, and a straight turn sank the shoulder out from under the jacket and vest)
                rotate_in_model(sh, glm::normalize(glm::quat_cast(girdle::turn(d0, d1, ang, clav_floor[side], clav_ceil[side]))));
                rt.local_to_model(*ctx_, pose_, model_, sh);
                if (deficit <= 0.0f) break;
            }
            });
            // (2026-12-10, grip3: the support hand slides BACK along the fore-end - never off it - by what the arm still
            //  cannot reach, up to 6 cm: seen from outside at the low ready the hand stopped 5 cm short of its grip in
            //  the air. The fingers close on the same fore-end wherever the hand is along it.)
            if (side == 0 && held_ == HeldItem::Rifle && weapon.fore_r > 0.0f && reload_w_ < 1.0f) {
                // (2026-12-10, guns2: this body's own shoulder and arm; shouldered - the gun stays on the sight's line, it cannot
                //  come to the arm - up to 12 cm)
                const glm::vec3 pa = own_pos(ua), back = glm::normalize(Wr * glm::vec3(0.0f, 0.0f, 1.0f));
                const float most = 0.09f + 0.03f * sw;
                float s = 0.0f;
                while (s < most && glm::length(wrist + back * s - pa) > reach) s += 0.005f;
                s *= 1.0f - reload_w_;
                wrist += back * s;
                grip += back * s;
            }
            // (2026-12-04, the player's own view: what the arm still cannot reach - crouched, the body stands a
            //  quarter of a metre behind the eye; a look up lifts the weapon away over the shoulders - the
            //  shoulder joint itself goes to. Nobody sees his own shoulder; a hand that hangs short of the
            //  weapon, its fingers closed on air, is in the middle of the picture.)
            if (in.first_person) {
                const glm::vec3 pa = own_pos(ua);
                const float far = glm::length(wrist - pa) - reach;
                if (far > 0.0f) {
                    pose_[size_t(ua)].t += glm::inverse(model_rotation(sh)) * (glm::normalize(wrist - pa) * far);
                    rt.local_to_model(*ctx_, pose_, model_, sh);
                }
            }
            // (2026-12-10, grip5: the support elbow round the shoulder-wrist line to where the forearm is in line with the
            //  hand, no higher than the shoulder - anim/arm_swivel.h. A fixed "down and out" pole made the forearm rise
            //  steeply into a hand that points across the fore-end: the wrist bent 63 degrees in the player's own view.)
            // (2026-12-10, guns2: the trigger arm too, and by the drawn body's own shoulder and lengths; on that body the elbow is
            //  put there again as drawn - engine/build_fit.h inline_elbow)
            // (2026-12-14, agent "fpaim") THE OWN VIEW'S ELBOW IS THE ONE ITS SHOULDER WAS PLACED FOR. Above, the shoulder was moved so
            // an elbow one forearm behind the wrist along the hand (under the picture for the support arm) is one upper arm away -
            // a place that moves smoothly with the view. Then arm_pole chose the elbow afresh round the shoulder-wrist line, with
            // no upper-arm twist in its cost (arm_a0 0 in the own view): looking steeply down its two valleys traded places, and the
            // support elbow swung over the top - 9 - 16 cm in a 0.5 degree step past -72, the joint limits 60 - 140 degrees. Now the
            // pole is that planned elbow, as far as follow_k has the arm on its grip, looking down (below).
            pole = arm_pole(own_pos(ua), wrist, a1, n1);
            // (Looking up and level the chooser's elbow is the better one - the planned place is where the shoulder was asked to go, and
            //  up there it cannot go all the way; so the planned pole comes in from 45 down to 65 degrees of the view, before either
            //  ready or aimed view reaches the valleys' crossing at -72 .. -82.)
            out_of_line([&] {
            if (fp_planned && side == 0 && glm::dot(pole, pole) > 1e-8f) {
                const float kdown = smooth01((-in.aim_pitch - glm::radians(45.0f)) / glm::radians(20.0f)) * follow_k;
                const glm::vec3 s = own_pos(ua);
                glm::vec3 u = wrist - s;
                if (kdown > 1e-4f && glm::dot(u, u) > 1e-8f) {
                    u = glm::normalize(u);
                    glm::vec3 pe = fp_elbow - s; pe -= u * glm::dot(pe, u);
                    glm::vec3 pc = pole - u * glm::dot(pole, u);
                    if (glm::dot(pe, pe) > 1e-8f && glm::dot(pc, pc) > 1e-8f) {
                        const glm::vec3 p = glm::mix(glm::normalize(pc), glm::normalize(pe), kdown);
                        if (glm::dot(p, p) > 1e-6f) pole = glm::normalize(p) * glm::length(pole);
                    }
                }
            }
            });
            out_of_line([&] {
            if (held_ == HeldItem::Rifle && glm::dot(pole, pole) > 1e-8f) {
                // (the elbow goes round at an arm's pace - 6 rad/s at most: where two places are as good and the body's sway tips the
                //  choice from one to the other - a sprint - the forearm snapped across in a frame, 96 rad/s)
                const glm::vec3 pn = glm::normalize(pole);
                glm::vec3 to = pn;
                if (pole_prev_ok_[side]) {
                    const float ang = std::acos(std::clamp(glm::dot(pole_prev_[side], pn), -1.0f, 1.0f)), most = 6.0f * std::clamp(in.dt, 0.0f, 0.1f);
                    if (ang > most && ang > 1e-4f) {
                        glm::vec3 ax = glm::cross(pole_prev_[side], pn);
                        if (glm::dot(ax, ax) < 1e-10f) ax = glm::cross(pole_prev_[side], glm::normalize(wrist - own_pos(ua)));
                        if (glm::dot(ax, ax) > 1e-10f) to = glm::angleAxis(most, glm::normalize(ax)) * pole_prev_[side];
                    }
                }
                pole = to * glm::length(pole);
                pole_prev_[side] = to; pole_prev_ok_[side] = !in.teleported;
            }
            });
            inline_w_[side] = held_ == HeldItem::Rifle ? inline_k * (1.0f - reload_w_) : 0.0f;
            inline_top_[side] = std::min(elbow_top, fp_top_y - own_pos(ua).y);      // (over the shoulder joint as it is now: the drawn body's rule)
            fit_limb(ua, fa, hd, wrist, &pole, true);
            // The hand's orientation: its rest frame (fingers, palm) onto the grip's.
            const glm::mat3 F0(H.a0, H.n0, H.b0), F1(a1, n1, glm::cross(a1, n1));
            const glm::quat G = glm::quat_cast(F1 * glm::transpose(F0));
            const glm::quat Rf = glm::quat_cast(glm::mat3(model_[size_t(fa)]));
            pose_[size_t(hd)].r = glm::normalize(glm::inverse(Rf) * G);
            // (2026-12-12, aimgrid2) the arm's bones turned about themselves as the drawn body's are (anim/arm_swivel.h
            // settle_rolls): half the hand's turn about the forearm in the forearm, the upper arm's hinge in the arm's plane.
            // The whole turn sat in the wrist - the support hand 110 - 150 degrees round a fore-end - and the run-time joint
            // limits turned the hand off its grip to undo it.
            out_of_line([&] {
            if (held_ == HeldItem::Rifle && tuning.arm_settle > 0.0f && sh >= 0) {
                glm::quat Ru, Rf2;
                const float ks = swivel::settle_rolls(glm::vec3(model_[size_t(ua)][3]), glm::vec3(model_[size_t(fa)][3]), glm::vec3(model_[size_t(hd)][3]),
                                                      skd.rest_pos[size_t(fa)] - skd.rest_pos[size_t(ua)], skd.rest_pos[size_t(hd)] - skd.rest_pos[size_t(fa)], G, 0.5f, Ru, Rf2) *
                                 std::clamp(tuning.arm_settle, 0.0f, 1.0f) * (rifle_grip ? follow_k : weapon.stock < 0.5f ? (1.0f - reload_w_) * (1.0f - lowered) : 0.0f) * sw;      // (a pistol's support arm too - no fore-end, follow_k 0: its elbow stood 10 - 30 degrees sideways, agent "pistol")      // (shouldered: the ready and the run keep their rolls - shared, a sprint rolled the forearm at 51 rad/s)
                if (ks > 1e-3f) {
                    auto toward = [&](const glm::quat& from, glm::quat to) { if (glm::dot(from, to) < 0.0f) to = -to; return glm::normalize(glm::slerp(from, to, ks)); };
                    const glm::quat Ps = model_rotation(sh);
                    const glm::quat Ru1 = toward(glm::normalize(glm::quat_cast(glm::mat3(model_[size_t(ua)]))), Ru);
                    const glm::quat Rf1 = toward(Rf, Rf2);
                    pose_[size_t(ua)].r = glm::normalize(glm::inverse(Ps) * Ru1);
                    pose_[size_t(fa)].r = glm::normalize(glm::inverse(Ru1) * Rf1);
                    pose_[size_t(hd)].r = glm::normalize(glm::inverse(Rf1) * G);
                    rt.local_to_model(*ctx_, pose_, model_, ua);
                }
            }
            });
            hand_q = G;
            hand_p = glm::vec3(model_[size_t(hd)][3]);
            dbg_.hand_target[side] = wrist;
            dbg_.grip_point[side] = grip;
            grip_pin_[side] = 1.0f;
        } else {
            dbg_.hand_target[side] = glm::vec3(model_[size_t(hd)][3]);
            dbg_.grip_point[side] = dbg_.hand_target[side];
        }
        if (in.lod >= 2) return;
        if (hp) {
            // THE SUPPORT FINGERS CLOSE ON THE FORE-END (2026-12-10, grip3; one curl per finger since grip4): each finger curls
            // (weapon.wrap_share) until its tip lies on the fore-end's surface (its axis through grip_l + fore_r up, along the
            // bore; weapon.finger_r off it) or a joint rests on it - a thin gun is gripped as tightly as a thick one, whatever
            // this skeleton's finger lengths (a build's own are closed again as drawn: engine/build_fit.h wrap_fingers). The
            // pose's curl while the hand is away for a reload or the gun is lowered.
            const float close = side == 0 && held_ == HeldItem::Rifle && weapon.fore_r > 0.0f && !free_arm ? (1.0f - reload_w_) * (1.0f - lowered) : 0.0f;
            const glm::vec3 ax_p = wpt(weapon.grip_l + glm::vec3(0.0f, weapon.fore_r, 0.0f)), ax_d = glm::normalize(Wr * glm::vec3(0.0f, 0.0f, 1.0f));
            const wrap::Cyl cyl{ ax_p, ax_d, weapon.fore_r + weapon.finger_r, weapon.fore_r + 0.3f * weapon.finger_r };      // (the tip on the surface; a joint may lie on it, pressed in)
            if (side == 0 && close > 1e-3f) { wrap_cyl_ = cyl; wrap_w_ = close; }
            // THE FINGERS GO ROUND, THE HAND MAY LIE ALONG (2026-12-10, agent "guns2"): the hand now takes the forearm's line and may
            // point 35 - 45 degrees off the bore; fingers that go with it lie along the fore-end and cannot close on it (a
            // finger laid along a rod has nowhere to curl: they came out straight - "pointing"). All four are turned at the
            // knuckle (as fingers spread) toward ACROSS the gun, up to wrap_fan, so that they point wrap_across off the bore
            // as they did when the hand itself lay so.
            float fan_all = 0.0f;
            if (side == 0 && close > 1e-3f && weapon.wrap_fan > 0.0f) {
                const glm::vec3 ha = glm::normalize(hand_q * H.a0);
                const float along = std::acos(std::clamp(std::abs(glm::dot(ha, ax_d)), 0.0f, 1.0f));
                const float g = std::clamp(weapon.wrap_across - along, 0.0f, weapon.wrap_fan) * close;
                if (g > 1e-3f) {
                    const float up = std::abs(glm::dot(glm::normalize(hand_q * (glm::angleAxis(g, H.n0) * H.a0)), ax_d));
                    const float dn = std::abs(glm::dot(glm::normalize(hand_q * (glm::angleAxis(-g, H.n0) * H.a0)), ax_d));
                    fan_all = up < dn ? g : -g;
                }
            }
            float held[3] = { 0.0f, 0.0f, 0.0f }; bool have = false;      // (the finger before's bends)
            out_of_line([&] {
            for (int f = 0; f < 4; ++f) {
                const float fan = hp->spread[f] * (f <= 1 ? 1.0f : -1.0f) * H.index_side;
                const glm::quat base = glm::angleAxis(fan + fan_all, H.n0);
                // (2026-12-10, grip4: ONE curl per finger - its bends in the shares weapon.wrap_share, scaled together until the
                //  tip, a joint or a bone touches the fore-end (anim/finger_wrap.h). Was each joint by itself, its bone laid on
                //  the surface: the index came out straight along the gun - "pointing" - the others bent at the knuckle only.)
                float bend[3] = { hp->curl[f][0], hp->curl[f][1], hp->curl[f][2] };
                const bool whole = H.finger[f][0] >= 0 && H.finger[f][1] >= 0 && H.finger[f][2] >= 0;
                if (close > 1e-3f && whole) {
                    wrap::Finger F;
                    F.parent = glm::mat3_cast(hand_q);
                    F.knuckle = hand_p + hand_q * pose_[size_t(H.finger[f][0])].t;
                    F.pre[0] = base;
                    F.b = H.b0;
                    for (int j = 0; j < 3; ++j) { F.c[j] = 0.0f; F.share[j] = weapon.wrap_share[j]; }
                    F.bone[0] = pose_[size_t(H.finger[f][1])].t; F.bone[1] = pose_[size_t(H.finger[f][2])].t; F.bone[2] = H.tip[f];
                    const float s = wrap::close(F, cyl, 0.0f, 0.0f, 1.6f);
                    // (2026-12-23: a finger that finds nothing to close on - the little one, past the fore-end's edge - closes as far
                    //  as the finger beside it, not into a ball under the gun)
                    const bool lost = have && !wrap::touches(F, cyl, s);
                    for (int j = 0; j < 3; ++j) { const float b = lost ? held[j] : wrap::bend_at(F, j, s); held[j] = b; bend[j] = glm::mix(bend[j], b, close); }
                    have = true;
                }
                for (int j = 0; j < 3; ++j)
                    if (H.finger[f][j] >= 0) pose_[size_t(H.finger[f][j])].r = (j == 0 ? base : glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) * glm::angleAxis(bend[j], close > 1e-3f && whole ? H.b0 : H.bf[f]);
                if (side == 1 && f == 0 && held_ == HeldItem::Rifle && whole) {      // (the index finger on the trigger: WeaponDef::trigger)
                    wrap::Finger F;
                    F.parent = glm::mat3_cast(hand_q);
                    F.knuckle = hand_p + hand_q * pose_[size_t(H.finger[f][0])].t;
                    F.pre[0] = base; F.b = H.bf[f];
                    F.c[0] = bend[0];
                    F.bone[0] = pose_[size_t(H.finger[f][1])].t; F.bone[1] = pose_[size_t(H.finger[f][2])].t; F.bone[2] = H.tip[f];
                    glm::quat q[3];
                    wrap::point_at(F, wpt(weapon.grip_r + weapon.trigger), 1.0f, q);
                    for (int j = 0; j < 3; ++j) pose_[size_t(H.finger[f][j])].r = q[j];
                }
            }
            });
            for (int j = 0; j < 3; ++j)
                if (H.thumb[j] >= 0)
                    pose_[size_t(H.thumb[j])].r = glm::angleAxis(-sx * (j == 0 ? hp->thumb[0] : 0.0f), H.a0) * glm::angleAxis(j == 0 ? hp->thumb[1] : hp->thumb[2], H.b0);
            // THE SUPPORT HAND'S THUMB ALONG THE FORE-END (2026-12-10; the owner: "the hand is not holding the gun properly").
            // The turns above are about the hand's own axes from the skeleton's rest thumb, which stands well out of the palm:
            // it stood straight up beside the fore-end - an open hand, plain to see on a bare hand (the soldier's glove hid
            // it). The thumb's first bone is turned (the smallest turn, at most 70 degrees) to lie along the weapon toward
            // the muzzle (weapon.l_thumb, weapon frame), whatever the skeleton's rest thumb is; its outer joints as the pose.
            if (side == 0 && held_ == HeldItem::Rifle && H.thumb[0] >= 0 && H.thumb[1] >= 0) {
                const float k = (1.0f - reload_w_) * (1.0f - lowered);
                const glm::vec3 cur = model_rotation(H.thumb[0]) * pose_[size_t(H.thumb[1])].t;
                if (k > 1e-3f && glm::dot(cur, cur) > 1e-10f) {
                    const glm::quat q = quat_from_to(glm::normalize(cur), glm::normalize(Wr * weapon.l_thumb));
                    const float ang = 2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f));
                    rotate_in_model(H.thumb[0], glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q, k * std::min(1.0f, ang > 1e-5f ? 1.22f / ang : 1.0f)));
                }
            }
            return;
        }
        if (free_arm) {
            free_hand_at(in, side, std::clamp(in.dt, 0.0f, 0.1f), cur_.clip, cur_.time, cur_.mirrored);
            layer_fingers(in, side);
            return;
        }
        // Fingers close round the grip; the thumb swings in over them.
        for (int f = 0; f < 4; ++f) {
            const float k = f == 0 ? index_curl : 1.0f;
            for (int j = 0; j < 3; ++j)
                if (H.finger[f][j] >= 0)      // (2026-12-23: about the finger's own axis, its splay mostly gone in a fist: the little finger stood out under the grip)
                    pose_[size_t(H.finger[f][j])].r = (j == 0 ? glm::angleAxis(0.6f * H.splay[f] * std::min(1.0f, curl[0] * k), H.n0) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) * glm::angleAxis(curl[j] * k, H.bf[f]);
        }
        for (int j = 0; j < 3; ++j) {
            if (H.thumb[j] < 0) continue;
            if (flat_hand) { pose_[size_t(H.thumb[j])].r = glm::angleAxis(sx * (j == 0 ? weapon.tablet_thumb : 0.0f), H.a0) * glm::angleAxis(weapon.tablet_thumb_bend * (j == 0 ? 0.6f : 1.0f), H.b0); continue; }
            pose_[size_t(H.thumb[j])].r = grip_thumb
                ? glm::angleAxis(-sx * (j == 0 ? 0.85f : 0.0f), H.a0) * glm::angleAxis(j == 0 ? 0.35f : 0.55f, H.b0)
                : glm::angleAxis(-sx * (j == 0 ? 0.35f : 0.0f), H.a0) * glm::angleAxis(sx * (j == 0 ? 0.10f : 0.30f) * (flat_hand ? 0.5f : 1.0f), H.n0);
        }
    });
    // STOWED: the support arm - collarbone to fingertips - back to what the layers below had, as far as the rifle is stowed;
    // it is no longer held to the fore-end (the drawn body's hold, finger wrap and elbow rule let go with it)
    if (stow > 1e-3f && held_ == HeldItem::Rifle && !in.first_person && !left_arm_.empty() && left_clip.size() == left_arm_.size()) {
        for (size_t i = 0; i < left_arm_.size(); ++i) {
            Transform& t = pose_[size_t(left_arm_[i])];
            t.r = glm::normalize(glm::slerp(t.r, glm::dot(t.r, left_clip[i].r) < 0.0f ? -left_clip[i].r : left_clip[i].r, stow));
            t.t = glm::mix(t.t, left_clip[i].t, stow);
        }
        rt.local_to_model(*ctx_, pose_, model_, left_arm_[0]);
        grip_pin_[0] *= 1.0f - stow; wrap_w_ *= 1.0f - stow; inline_w_[0] *= 1.0f - stow;
        dbg_.hand_target[0] = dbg_.grip_point[0] = glm::vec3(model_[size_t(rig[Role::LeftHand])][3]);
    }
    // A HOLSTERED HANDGUN (above): each arm back to what the layers below had by what is left of its weight - the hands free
    // while it is in the holster, the trigger hand on its way to it, the support hand not yet on it
    if (du < 1.0f) out_of_line([&] {
        for (int s = 0; s < 2; ++s) {
            const std::vector<int>& chain = s == 0 ? left_arm_ : right_arm_;
            const float back = 1.0f - arm_k[s];
            if (back <= 1e-4f || chain.empty() || arm_clip[s].size() != chain.size()) continue;
            for (size_t i = 0; i < chain.size(); ++i) {
                Transform& t = pose_[size_t(chain[i])];
                t.r = glm::normalize(glm::slerp(t.r, glm::dot(t.r, arm_clip[s][i].r) < 0.0f ? -arm_clip[s][i].r : arm_clip[s][i].r, back));
                t.t = glm::mix(t.t, arm_clip[s][i].t, back);
            }
            grip_pin_[s] *= arm_k[s]; inline_w_[s] *= arm_k[s];
            if (s == 0) wrap_w_ *= arm_k[0];
        }
        rt.local_to_model(*ctx_, pose_, model_);
        for (int s = 0; s < 2; ++s)
            if (arm_k[s] < 0.999f) {
                const int hd = rig[s == 0 ? Role::LeftHand : Role::RightHand];
                if (hd >= 0) dbg_.hand_target[s] = glm::mix(glm::vec3(model_[size_t(hd)][3]), dbg_.hand_target[s], arm_k[s]);
            }
    });
}

// A HANDGUN IN ONE HAND (CharacterAnimationInput::one_hand): when, and which of its three ways.
void CharacterAnimator::one_hand(const CharacterAnimationInput& in, float speed, float dt) {
    const bool can = in.one_hand && !in.first_person && in.held == HeldItem::Rifle && weapon.stock < 0.5f && !in.stow && !in.aiming &&
                     !in.holstered && reload_t_ < 0.0f && since_shot_ > (in.one_hand_now ? 0.15f : kOneHandAfter) && draw_u_ > 0.99f;
    if (in.aiming) one_t_ = 0.0f;
    if (can) one_t_ += dt;
    // (after an aim the second hand stays on for a moment: he may aim again)
    const bool on = can && (one_w_ > 0.5f || one_t_ > (started_ && !in.one_hand_now ? 0.9f : 0.0f));
    if (!on) {
        if (one_w_ > 0.5f) { ++one_n_; one_t_ = 0.0f; }
        one_w_ = 0.0f;
        if (in.stow) for (float& w : one_way_) w *= std::exp(-dt / 0.22f);      // (put down for a talk: along the leg)
        return;
    }
    const bool moving = speed > 0.4f;
    static constexpr int kTurn[8] = { 0, 1, 0, 2, 0, 1, 2, 1 };      // (along the leg most often)
    if (one_w_ < 0.5f) {
        one_pick_ = kTurn[one_n_ & 7u]; one_t_ = 0.0f;
    } else if (!moving && one_t_ > 9.0f + float((one_n_ * 5u) % 7u)) {      // (standing about: another way every 9 - 15 s)
        ++one_n_; one_pick_ = kTurn[one_n_ & 7u]; one_t_ = 0.0f;
    }
    one_w_ = 1.0f;
    // (at a run it is in the swinging hand, whatever it was before)
    const float run = smooth01(std::clamp((speed - 2.2f) / 1.2f, 0.0f, 1.0f)), k = 1.0f - std::exp(-dt / 0.22f);
    for (int i = 0; i < 2; ++i) one_way_[i] += ((one_pick_ == i + 1 ? 1.0f - run : 0.0f) - one_way_[i]) * k;
}

// The gun's frame for it. ALONG THE LEG it is in the hand the clip swings: the hand's place is the clip's own, a little further out so that
// it clears the leg, and the bore goes on along the forearm (down while the arm hangs, forward at a run). The other two are places from
// this body's own shoulder: low in front of the hip, the muzzle down and ahead; and up by the shoulder, the muzzle to the sky.
glm::mat4 CharacterAnimator::one_hand_frame(const glm::vec3& shoulder, float arm, float palm, const CharacterAnimationInput&) const {
    const Rig& rig = set_.runtime->rig();
    auto at = [&](Role r) { return glm::vec3(model_[size_t(rig[r])][3]); };
    const glm::vec3 kFwd(0.0f, 0.0f, -1.0f), kUp(0.0f, 1.0f, 0.0f);
    const glm::vec3 cs = at(Role::RightArm), cw = at(Role::RightHand), ce = at(Role::RightForeArm);
    const float clip_arm = std::max(glm::distance(cs, ce) + glm::distance(ce, cw), 0.1f);
    struct Way { glm::vec3 wrist, bore; } w[3];
    glm::vec3 down = glm::normalize(cw - ce); down.x = std::clamp(down.x, -0.12f, 0.20f);
    w[0] = { shoulder + (cw - cs) * (arm / clip_arm), glm::normalize(down) };
    w[0].wrist.x = std::max(w[0].wrist.x, shoulder.x + 0.045f);
    w[1] = { shoulder + arm * glm::vec3(0.02f, -0.66f, -0.36f), glm::normalize(glm::vec3(-0.18f, -0.62f, -0.76f)) };
    w[2] = { shoulder + arm * glm::vec3(0.22f, -0.10f, -0.42f), glm::normalize(glm::vec3(0.06f, 0.93f, -0.36f)) };
    const float k[3] = { std::max(0.0f, 1.0f - one_way_[0] - one_way_[1]), one_way_[0], one_way_[1] };
    glm::vec3 wrist(0.0f), bore(0.0f);
    for (int i = 0; i < 3; ++i) { wrist += w[i].wrist * k[i]; bore += w[i].bore * k[i]; }
    bore = glm::length(bore) > 0.2f ? glm::normalize(bore) : kFwd;
    // (its top: up while it points ahead, forward while it points down, back while it points up)
    glm::vec3 top = kUp * glm::dot(bore, kFwd) + kFwd * -bore.y;
    top = glm::normalize(top - bore * glm::dot(top, bore));
    glm::mat3 G; G[2] = -bore; G[1] = top; G[0] = glm::cross(G[1], G[2]);
    const glm::vec3 a1 = glm::normalize(G * weapon.r_fingers);
    glm::vec3 n1 = glm::normalize(G * weapon.r_palm);
    n1 = glm::normalize(n1 - a1 * glm::dot(n1, a1));
    glm::mat4 A(G);
    A[3] = glm::vec4(wrist + a1 * (palm * 0.80f) + n1 * 0.028f - G * weapon.grip_r, 1.0f);
    return A;
}

}  // namespace vibe::anim
