// THE LIFE LAYERS: what is put on top of whatever made the pose - locomotion, an action clip,
// the seat - so that a character is somebody and is alive, and so that two people who play the
// same clip are not the same picture (docs/animation/actions.md "Life layers").
//
//   a  posture     the person's own way of carrying the body: constant offsets (PersonStyle)
//   b  clip layer  a clip over part of the body (a mask a joint), eased in and out
//   c  breathing, and the weight going from one side to the other, on the person's own clocks
//   d  a gesture   a hand to the head, to the neck, a look at the wrist, a shift on the seat, a
//                  wave, an arm that points at something, a hand that talks: one arm solved to
//                  a place on the body (or toward the thing) and blended over what it did
//   e  the look    head, neck, chest (and eyes: face_layer) to what is worth a look, within
//                  what a neck can do, at a head's pace, with glances away
//
// Everything here is cheap (a few joint rotations; one clip sample for b, one arm for d), keeps
// its own state in the animator, and never snaps: every weight is eased. What fits the body to
// the world comes after it (the callers: feet, the seat's hips, hands on a weapon or a wheel).
#include "anim/character_animator.h"
#include "anim/seat_rest.h"
#include "anim/stance_layer.h"
#include "anim/free_arm.h"
#include "anim/live_hands.h"
#include "anim/look_split.h"
#include "anim/shoulder_girdle.h"
#include "anim/walk_gaze.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kPointDown = 0.12f;      // Gesture::Point: the arm at least this far (sin) under the level - never up into the air
const glm::vec3 kX(1.0f, 0.0f, 0.0f), kY(0.0f, 1.0f, 0.0f), kZ(0.0f, 0.0f, 1.0f);

float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
glm::quat rot_x(float a) { return glm::angleAxis(a, kX); }
// (about +Z: a trunk that stands leans to the LEFT, a bone that points right goes UP)
glm::quat rot_z(float a) { return glm::angleAxis(a, kZ); }

// Two poses of one joint blended, frame after frame, WITHOUT a jump. The shortest way from a
// to b is not always the same way: an arm at the mouth and the same arm solved to the head can
// be half a turn apart, and as the clip moves the shorter side changes - at half weight the arm
// would snap from one to the other. So the way round is chosen once, when the blend begins
// (`fresh`), and kept: each pose is held on the side it was on the frame before (pa, pb).
glm::quat blend_kept(glm::quat a, glm::quat b, float k, glm::quat& pa, glm::quat& pb, bool fresh) {
    if (!fresh) {
        if (glm::dot(a, pa) < 0.0f) a = -a;
        if (glm::dot(b, pb) < 0.0f) b = -b;
    }
    // (begun, or the two have come to be the same turn written both ways: the short way)
    if ((fresh && glm::dot(a, b) < 0.0f) || glm::dot(a, b) < -0.92f) b = -b;
    pa = a; pb = b;
    return glm::normalize(glm::mix(a, b, std::clamp(k, 0.0f, 1.0f)));
}

// WHERE A HAND THAT SPEAKS IS (2027-01-01; the owner: "don't let the arms move so erratically", and of hands held up and still: "like zombies"). Hands do not swing
// with the words in sines: one goes to a place, dips a little on the stressed word, and rests there until the next - a second to two each. Metres, for stance::Aim::by; both hands on the same words, nearly alike.
glm::vec3 word_place(uint32_t key, int side, float t) {
    const float each = 1.15f; const float x = std::max(t, 0.0f) / each; const uint32_t n = uint32_t(x); const float in = (x - float(n)) * each;
    const auto place = [&](uint32_t k) {
        const uint32_t h = key * 31u + k * 7u; const float own = 0.3f * (hand_hash(h + uint32_t(side), 975u) - 0.5f);
        return glm::vec3(0.085f * (hand_hash(h, 971u) - 0.5f + own), 0.060f * (hand_hash(h, 972u) - 0.5f + own), 0.090f * (hand_hash(h, 973u) - 0.4f));
    };
    const float go = smooth01(in / 0.48f), dip = in < 0.62f ? std::sin(kPi * in / 0.62f) : 0.0f;
    return glm::mix(n ? place(n - 1u) : glm::vec3(0.0f), place(n), go) - glm::vec3(0.0f, 0.022f * dip * dip * (0.5f + hand_hash(key + n, 974u)), 0.0f);
}

}  // namespace

// A weight a joint for each LayerMask. Feathered where the body carries on below the part: an
// upper body that is laid over other legs takes the lower spine only partly, or it would hinge
// at the hips.
void AnimationSet::build_masks() {
    const SkeletonDef& s = runtime->skeleton();
    const Rig& rig = runtime->rig();
    const size_t n = size_t(s.size());
    auto under = [&](int j, int top) {
        if (top < 0) return false;
        for (int p = j; p >= 0; p = s.parents[size_t(p)]) if (p == top) return true;
        return false;
    };
    for (std::vector<float>& m : mask) m.assign(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const int j = int(i);
        float up = under(j, rig[Role::Spine2]) ? 1.0f : 0.0f;
        if (j == rig[Role::Spine2]) up = 0.85f;
        else if (j == rig[Role::Spine1]) up = 0.55f;
        else if (j == rig[Role::Spine]) up = 0.30f;
        mask[int(LayerMask::UpperBody)][i] = up;
        mask[int(LayerMask::Head)][i] = j == rig[Role::Neck] ? 0.6f : under(j, rig[Role::Head]) ? 1.0f : 0.0f;
        const float al = j == rig[Role::LeftShoulder] ? 0.5f : under(j, rig[Role::LeftShoulder]) ? 1.0f : 0.0f;
        const float ar = j == rig[Role::RightShoulder] ? 0.5f : under(j, rig[Role::RightShoulder]) ? 1.0f : 0.0f;
        mask[int(LayerMask::ArmLeft)][i] = al;
        mask[int(LayerMask::ArmRight)][i] = ar;
        mask[int(LayerMask::Arms)][i] = std::max(al, ar);
    }
}

void CharacterAnimator::life_layers(const CharacterAnimationInput& in, int base) {
    const Rig& rig = set_.runtime->rig();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    if (in.variation != style_of_) { style_of_ = in.variation; style_ = person_style(in.variation); }
    const bool sitting = base == 1 || (base == 2 && in.action_warp_full);
    hips_shift_ = 0.0f;
    layer_eff_ = 0.0f;

    posture_layer(in, sitting);                                   // a
    if (in.first_person || in.lod > 2) return;
    clip_layer(in, dt);                                           // b
    // On a matched walk arms() supplies the free hand later. On a seat or a
    // full-body action the upper-body layer has just replaced the base fingers.
    if (base != 0 && layer_eff_ > 0.f)
        for (int side = 0; side < 2; ++side) layer_fingers(in, side);
    seat_rest_layer(in, dt, sitting);
    if (in.lod > 1) return;

    // Conversation and weather are independent of clip phase. Keep the
    // feet and the root untouched when an exchange is interrupted.
    if (in.teleported) nod_=nod_v_=tuck_=tuck_v_=0;
    spring_to(nod_,nod_v_,in.listen_nod,.045f,dt);
    spring_to(tuck_,tuck_v_,in.weather_tuck,.18f,dt);
    if (!sitting && !in.aiming && (nod_>.001f || tuck_>.001f)) {
        if (rig[Role::Neck]>=0) rotate_in_model(rig[Role::Neck],rot_x(-.105f*nod_-.05f*tuck_));
        if (rig[Role::Spine2]>=0) rotate_in_model(rig[Role::Spine2],rot_x(-.038f*tuck_));
        if (rig[Role::LeftShoulder]>=0) rotate_in_model(rig[Role::LeftShoulder],rot_z(-.054f*tuck_));
        if (rig[Role::RightShoulder]>=0) rotate_in_model(rig[Role::RightShoulder],rot_z(.054f*tuck_));
    }
    if (!rng_seeded_) {
        rng_seeded_ = true;
        rng_ = 0x9E3779B9u ^ (in.variation * 0x85EBCA6Bu + 0x1234567u);
        if (rng_ == 0) rng_ = 1;
        for (int i = 0; i < 4; ++i) rnd();
        gaze_left_ = 0.5f + 2.5f * rnd();
        shift_left_ = 2.0f + 5.0f * rnd();
        fidget_left_ = 2.0f + 12.0f * style_.phase;               // (not from rnd(): its sequence is the look's)
    }
    const float speed = glm::length(glm::vec2(in.velocity.x, in.velocity.z));
    const bool moving = speed > 0.6f || (base == 2 && in.action_in_place);
    // Keep the scheduling threshold for gestures, but never switch the
    // breathing or the support shift on a single frame at that threshold.
    const float pace = base==2 && in.action_in_place ? std::max(1.2f,speed) : speed;
    if (motion_.pace<0.f) motion_.pace=pace;
    motion_.pace+=(pace-motion_.pace)*(1.f-std::exp(-dt/.12f));
    const float walking=smooth01((motion_.pace-.12f)/1.02f);
    // Locomotion: all of it stops the moment the aim comes up or a shot is fired. An action clip
    // or the seat: only where the caller says this is somebody who stays (life_on_clip), not
    // something done once.
    const bool busy = base == 0 ? (in.dying > 0.0f || in.aiming || since_shot_ < 1.6f || reload_w_ > 0.05f || held_ != in.held || in.swimming || !in.grounded)
                                : (!in.life_on_clip || in.dying > 0.0f);
    const float want = busy ? 0.0f : 1.0f;
    gaze_w_ += (want - gaze_w_) * (1.0f - std::exp(-dt / (busy ? 0.08f : 0.35f)));

    // ---- c: breathing, and the weight from one side to the other now and then ----
    const float still = gaze_w_ * (1.f-walking) * tuning.idle_sway;
    const float own = std::clamp(in.individuality, 0.0f, 1.0f);
    // Vary the depth of a relaxed weight shift and recenter for a turn.
    const float rest = base==0 && tuning.balance_walk ? 1.f-own : 0.f;
    const float settle = 1.f-std::clamp(std::abs(in.view_yaw_rate),0.f,1.f);
    const float shift_scale = glm::mix(1.f,settle*(.82f+.18f*std::sin(.63f*time_)),rest);
    spring_to(shift_, shift_v_, shift_t_ * still * shift_scale, 0.40f, dt);
    // (seated or standing, eased over a quarter of a second: the standing shift moves the hips 2 cm to a
    //  side, and switched on in one frame at the change from the seat's clip to getting up it was a step;
    //  2026-12-02)
    if (sit_w_ < 0.0f || in.teleported) sit_w_ = sitting ? 1.0f : 0.0f;
    sit_w_ += ((sitting ? 1.0f : 0.0f) - sit_w_) * (1.0f - std::exp(-dt / 0.25f));
    if (std::abs(shift_) > 1e-4f) {
        const float sw = sit_w_, st = (1.0f - sit_w_) * (1.0f - (standing_ ? standing_->style : 0.0f));      // (a posture stands on one leg or both, and sways itself)
        if (sw > 1e-3f) {
            // (on a seat the hips stay: the trunk goes over to one side, the head stays up)
            rotate_in_model(rig[Role::Spine], rot_z(-0.030f * shift_ * sw));
            rotate_in_model(rig[Role::Spine2], rot_z(-0.015f * shift_ * sw));
            rotate_in_model(rig[Role::Neck], rot_z(0.030f * shift_ * sw));
        }
        if (st > 1e-3f) {
            pose_[size_t(rig[Role::Hips])].t.x += tuning.shift_hips * shift_ * st;      // (the feet stay: they are held, or solved again)
            hips_shift_ += tuning.shift_hips * shift_ * st;
            rotate_in_model(rig[Role::Hips], rot_z(-0.035f * shift_ * st));
            rotate_in_model(rig[Role::Spine1], rot_z(0.045f * shift_ * st));
        }
    }
    // THE MASS CARRIES ON (AnimTuning::settle): a light spring the body's own acceleration pulls at. A stop goes a centimetre
    // past its place and comes back once; the head stays level. (The player's own body has player_motion.h for it.)
    if (base == 0 && !in.player_motion && !in.first_person && tuning.settle > 0.0f && dt > 0.0f) {
        constexpr float w0 = 8.0f, damp = 0.5f;
        const glm::vec2 a = world_to_facing(glm::vec2(accel_.x, accel_.z), in.facing_yaw);
        const glm::vec2 pull = -a * std::min(1.0f, 6.0f / std::max(glm::length(a), 1e-3f)) * 0.13f;
        settle_v_ += (pull - w0 * w0 * settle_ - 2.0f * damp * w0 * settle_v_) * dt;      // (semi-implicit: stable to dt 0.1)
        settle_ += settle_v_ * dt;
        const float k = tuning.settle * gaze_w_ * (1.0f - sit_w_);
        const glm::vec2 s = settle_ * k;
        if (glm::length(s) > 1e-4f) {
            pose_[size_t(rig[Role::Hips])].t += glm::vec3(s.x, 0.0f, s.y);
            rotate_in_model(rig[Role::Spine1], rot_x(1.6f * s.y) * rot_z(-1.2f * s.x));
            rotate_in_model(rig[Role::Neck], rot_x(-1.2f * s.y) * rot_z(0.9f * s.x));
        }
    } else settle_ = settle_v_ = glm::vec2(0.0f);
    {
        // (walking, only somebody in particular breathes visibly: the players' soldiers are as they were)
        const float w = gaze_w_ * tuning.idle_sway * glm::mix(1.f,.5f*own,walking);
        if (w > 1e-3f) {
            // (nobody in particular breathes as everybody did: the traits count as far as `individuality` says)
            breath_run_ = std::fmod(breath_run_ + 1.5f * effort_ * dt, 6.2831853f * 100.0f);      // (out of breath: quicker, easing back as effort_ does)
            const float phase = (time_ + style_.clock * own) * glm::mix(1.7f, style_.breath_rate, own) + float(in.variation & 7u) + breath_run_;
            // Quicker inhale, longer release. A slow modulation varies the
            // breath length without consuming gesture RNG or drifting in time.
            const float breath = phase + std::max(rest,own)*(.21f*std::sin(phase)+.16f*std::sin(.23f*phase));
            const float b = std::sin(breath);
            const float depth = glm::mix(1.0f, style_.breath_depth, own) * (sitting ? 1.3f : 1.0f)
                              * (1.f+.65f*effort_);
            rotate_in_model(rig[Role::Spine2], rot_x(0.012f * w * depth * b));
            const float expansion=own+.45f*rest;
            if (expansion > 0.0f && in.held == HeldItem::None) {
                // the chest fills: the shoulders rise with it and come down again
                rotate_in_model(rig[Role::Spine1], rot_x(0.007f * w * depth * expansion * b));
                const float rise=.014f*w*depth*expansion*std::sin(breath-.18f);
                rotate_in_model(rig[Role::LeftShoulder], rot_z(-rise));
                rotate_in_model(rig[Role::RightShoulder], rot_z(rise));
            }
        }
    }

    // ---- d, e ----
    // (the seat pose fits its arms after this: it calls gesture_layer itself, when they are done)
    // (the look first: a hand on the neck or in the hair is put on the head as it is turned now)
    look_layer(in, dt, busy, moving, sitting);
    if (base != 1) gesture_layer(in, dt, !busy, sitting, moving);
    if (!busy && !sitting && (base==0 || in.action_in_place))
        free_motion(in,dt,walking);
    else motion_.following=false;
    // (which side the weight goes to next: drawn after the look has drawn, as it always was -
    //  the two share one sequence of chances, and its order is part of who somebody is)
    shift_left_ -= dt;
    if (shift_left_ <= 0.0f) {
        const float r = rnd();
        shift_t_ = r < 0.38f ? -1.0f : r < 0.76f ? 1.0f : 0.0f;
        shift_left_ = 3.5f + 6.0f * rnd();
    }
}

// Follow the sampled stride rather than adding a second walk cycle. Only
// local upper-body rotations change, before the hand and foot constraints.
void CharacterAnimator::free_motion(const CharacterAnimationInput& in, float dt, float walking) {
    const float strength=std::clamp(tuning.follow_through,0.f,1.f);
    if (strength<=0.f || in.held!=HeldItem::None ||
        in.traffic.weight>0.f || in.injury.weight>0.f || in.fall_take>=0 || in.action_warp ||
        in.traversal.move!=game::Traverse::None || in.crouch>.25f || in.aiming || in.swimming) {
        motion_.following=false;
        return;
    }
    const Rig& rig=set_.runtime->rig();
    const auto at=[&](Role role) { return glm::vec3(model_[rig[role]][3]); };
    const float stride=at(Role::RightFoot).z-at(Role::LeftFoot).z;
    const glm::vec2 back(-std::sin(in.facing_yaw),std::cos(in.facing_yaw));
    const float brake=glm::dot(glm::vec2(accel_.x,accel_.z),back);
    const glm::vec3 target=glm::clamp(glm::vec3(stride*1.65f*walking,yaw_rate_*.34f,brake*.14f),-1.f,1.f);
    const bool continuous=motion_.following && have_good_ && post_lod_==in.lod;
    if (!continuous) { motion_.step=target; motion_.rate={}; }
    else spring_to(motion_.step,motion_.rate,target,.052f,dt);
    motion_.following=true;

    // The trunk lags a turn and carries on a little as the feet stop.
    // Let the neck take up most of the difference to keep the gaze steady.
    const float free=strength*(1.f-smooth01(gest_w_))*(1.f-smooth01(layer_eff_));
    const float turn=.082f*motion_.step.y*free;
    const auto& change=motion_.change;
    const float dip=(.046f*motion_.step.z-change.body.z)*free;
    if (change.move!=PedestrianMotion::Move::None) {
        const float roll=1.6f*change.body.y*free;
        rotate_in_model(rig[Role::Spine],rot_z(roll));
        rotate_in_model(rig[Role::Neck],rot_z(-.78f*roll));
    }
    rotate_in_model(rig[Role::Spine1],glm::angleAxis(turn,kY)*rot_x(-dip));
    rotate_in_model(rig[Role::Neck],glm::angleAxis(-.78f*turn,kY)*rot_x(.72f*dip));

    // A hanging arm follows gravity. Reduce excessive splay only where
    // the wrist has room beside the hip. Leave raised hands and runs alone.
    const float relaxed=free*(1.f-smooth01((motion_.pace-1.8f)/1.6f));
    const float own=std::clamp(in.individuality,0.f,1.f);
    const float style=(style_.phase-.5f)*own;
    const float step=motion_.step.x;
    const WalkProfile gait=walk_profile(motion_.walk);
    const float personal=motion_.walk==WalkStyle::Natural ? 0.f : motion_.weight;
    if (personal>0.f) {
        // Counter the leading leg with the opposite shoulder. The neck
        // absorbs most of the turn so the eyes keep their target.
        const float w=personal*relaxed;
        const float twist=gait.twist*step*w;
        const float roll=-gait.roll*motion_.support*w;
        const float pitch=gait.pitch*w;
        rotate_in_model(rig[Role::Spine],rot_z(roll)*rot_x(.6f*pitch));
        rotate_in_model(rig[Role::Spine2],glm::angleAxis(twist,kY)*rot_x(.4f*pitch));
        rotate_in_model(rig[Role::Neck],rot_x(-.82f*pitch)*rot_z(-.75f*roll)*glm::angleAxis(-.83f*twist,kY));
    }
    const auto response=[&](float tau) {
        return continuous && relaxed>1e-3f ? std::exp(-dt/(tau*relaxed)) : 0.f;
    };
    const float filter[]={response(.015f),response(.025f),response(.032f),response(.039f)};
    for (int i=0;i<2;++i) {
        const float s=i ? 1.f : -1.f;
        const Role arm=i ? Role::RightArm : Role::LeftArm;
        const Role elbow=i ? Role::RightForeArm : Role::LeftForeArm;
        const Role hand=i ? Role::RightHand : Role::LeftHand;
        const auto d=at(hand)-at(arm);
        const float hang=smooth01((-d.y-.21f)/.23f);
        const float w=relaxed*hang*(1.f-smooth01(hand_pin(i)));
        // Take up the excess angle from a wide capture. Preserve space
        // at the hip even when the shoulder is turned across the body.
        const float room=s*(at(hand).x-at(Role::Hips).x)-.24f;
        const float excess=std::min(room,s*d.x-.055f);
        const float spread=std::clamp(excess*1.65f,0.f,.32f);
        const float forward=std::max(0.f,s*step);
        float swing=s*step*(.11f+.045f*style*s);
        float bend=.085f+.09f*forward+.035f*style*s;
        // (an arm nearly straight all the way - the strolling takes' performer has 5 - 12 degrees at the elbow, recorded people 23 - 31 - 47)
        if (tuning.stroll_elbow>0.f) {
            const glm::vec3 upper=at(elbow)-at(arm), fore=at(hand)-at(elbow);
            const float have=std::atan2(glm::length(glm::cross(upper,fore)),glm::dot(upper,fore));
            bend+=std::max(0.f,tuning.stroll_elbow+.10f*forward-bend-have)*smooth01((motion_.pace-.35f)/.5f);
        }
        if (personal>0.f) {
            // The forearm trails through the passing pose, then folds as
            // the wrist comes forward. Leave room for a wall or a passerby.
            const float space=1.f-std::max(wall_[i],std::max(0.f,s*balance_.squeeze));
            const float trail=std::clamp(motion_.rate.x*gait.lag,-.42f,.42f);
            swing+=personal*space*s*gait.swing*(step-trail);
            bend+=personal*space*(gait.elbow+gait.flex*forward-.22f*s*trail);
        }
        // Keep the push and braking poses through a run where the
        // relaxed swing fades out. A phone, pocket or grip owns its arm.
        const float move=(in.fidget_arms & (1<<i)) && !(in.hold_hands & (1<<i)) ?
            free*hang*(1.f-smooth01(hand_pin(i)))*(1.f-wall_[i]) : 0.f;
        const float flex=move*change.arms.x;
        const float reach=move*change.arms.y*s*step;
        rotate_in_model(rig[arm],rot_z(s*(change.arms.z*move-spread*w)) *
            rot_x(w*(swing-.36f*bend+s*turn*.63f)+reach-.34f*flex));
        rotate_in_model(rig[elbow],rot_x(w*bend+flex));
        rotate_in_model(rig[hand],rot_x(-w*(bend*.34f+.004f*s*motion_.rate.x)-.24f*flex));
        // Distal joints settle last. Filter before IK so that picking up
        // a phone never feeds its solved grip into the next arm swing.
        const Role joints[]={i ? Role::RightShoulder : Role::LeftShoulder,arm,elbow,hand};
        for (int k=0;k<4;++k) {
            auto& q=pose_[rig[joints[k]]].r;
            auto& prev=motion_.arm[i][k];
            if (filter[k]>0.f) q=glm::normalize(glm::slerp(q,prev,filter[k]));
            prev=q;
        }
    }
    if (!continuous) motion_.own[0]=motion_.own[1]=-1.f;
    ease_free_arms(in,dt,free);
}

// THE ARMS OF WHO WALKS OR RUNS (anim/free_arm.h): the elbow behind and not out to the side, the arm let go as it swings back, the palm to the thigh, the hand on
// with the forearm. Only an arm that is free - nothing in the hand, no pocket, no gesture - and only on the way: somebody who stands may well hold his elbows out.
void CharacterAnimator::ease_free_arms(const CharacterAnimationInput& in, float dt, float free) {
    static const bool kOff = std::getenv("VIBE_OLD_ARMS") != nullptr;      // VIBE_OLD_ARMS=1: the free arms of walkers and runners as the clips have them (to compare)
    const float ease = std::clamp(tuning.loose_arms, 0.0f, 1.0f), moving = ease * smooth01((motion_.pace - 0.45f) / 0.65f), run = smooth01((motion_.pace - 1.9f) / 1.1f);
    const Rig& rig = set_.runtime->rig(); const auto& up = set_.runtime->skeleton().parents;
    if (kOff || ease <= 0.0f) return;
    // (the pose as the layers have left it by now: model_ is from before them)
    const auto now = [&](int j) { int c[32], n = 0; for (int k = j; k >= 0 && n < 32; k = up[size_t(k)]) c[n++] = k; Transform t{}; t.t = glm::vec3(0.0f); t.r = glm::quat(1.0f, 0.0f, 0.0f, 0.0f); while (n--) { const Transform& p = pose_[size_t(c[n])]; t.t += t.r * p.t; t.r = t.r * p.r; } return t; };
    // THE CHIN LEVEL: who walks looks where he goes. Four of the ways of walking lifted it by 10 to 28 degrees (tests/anim/test_free_arms.cpp) - a street of people looking at the
    // sky. Only as high as what he looks at; down as far as he likes. With nothing to look at a little down, at the ground ten metres on (2027-01-02: a quarter of what was
    // too much was let through, and who strolled was hardly held at all: chins 7 to 11 degrees up in the mall).
    const float going = ease * smooth01((motion_.pace - 0.12f) / 0.40f);
    if (const int hd = rig[Role::Head], nk = rig[Role::Neck]; going > 1e-3f && hd >= 0 && nk >= 0) {
        const Transform head = now(hd); const glm::vec3 face = head.r * glm::vec3(0.0f, 0.0f, -1.0f); const float chin = std::asin(std::clamp(face.y, -1.0f, 1.0f)) / freearm::kDeg;
        const glm::vec3 to = in.look_at - head.t; const float high = in.has_look_at ? std::atan2(to.y, std::max(glm::length(glm::vec2(to.x, to.z)), 0.3f)) / freearm::kDeg : -4.0f;
        motion_.high += (std::clamp(high, -4.0f, 40.0f) - motion_.high) * (1.0f - std::exp(-dt / 0.30f));
        const float by = (freearm::kept(chin, -90.0f, motion_.high, 0.08f, 3.5f) - chin) * freearm::kDeg * going;
        if (by < -1e-4f) {
            const glm::vec3 ax = freearm::unit(glm::cross(glm::vec3(face.x, 0.0f, face.z), glm::vec3(0.0f, 1.0f, 0.0f)));      // (about it, + lifts the face)
            const Transform neck = now(nk); const glm::quat pn = neck.r * glm::inverse(pose_[size_t(nk)].r);
            pose_[size_t(nk)].r = glm::normalize(glm::inverse(pn) * glm::angleAxis(0.5f * by, ax) * neck.r);
            const Transform h2 = now(hd); const glm::quat ph = h2.r * glm::inverse(pose_[size_t(hd)].r); pose_[size_t(hd)].r = glm::normalize(glm::inverse(ph) * glm::angleAxis(0.5f * by, ax) * h2.r);
        }
    }
    glm::vec3 sh[2]; freearm::Trunk trunk; bool ready = false;
    for (int i = 0; i < 2; ++i) {
        const float want = (in.fidget_arms & (1 << i)) && !(in.hold_hands & (1 << i)) ? 1.0f - wall_[i] : 0.0f;
        float& own = motion_.own[i]; own = own < 0.0f ? want : own + (want - own) * (1.0f - std::exp(-dt / 0.24f));
        const float w = free * moving * smooth01(own) * (1.0f - smooth01(hand_pin(i))); const AnimationSet::Hand& H = set_.hand[i];
        if (w <= 1e-3f || !H.ok) continue;
        if (!ready) {
            sh[0] = now(rig[Role::LeftArm]).t; sh[1] = now(rig[Role::RightArm]).t; const glm::vec3 hips = now(rig[Role::Hips]).t, neck = now(rig[Role::Neck]).t;
            trunk.up = freearm::unit(neck - hips); trunk.side = freearm::unit(freearm::square_to(sh[1] - sh[0], trunk.up)); trunk.mid = hips; ready = true;
        }
        const int ja = rig[i ? Role::RightArm : Role::LeftArm], je = rig[i ? Role::RightForeArm : Role::LeftForeArm], jh = rig[i ? Role::RightHand : Role::LeftHand];
        const Transform a = now(ja), e = now(je), h = now(jh); freearm::Arm arm{ a.t, e.t, h.t, a.r, e.r, h.r }; const glm::quat root = a.r * glm::inverse(pose_[size_t(ja)].r);
        float& busy = motion_.busy[i]; busy += (freearm::at_work(arm, run) - busy) * (1.0f - std::exp(-dt / 0.25f));
        freearm::ease(arm, trunk, i ? 1.0f : -1.0f, H.n0, H.a0, run, w, busy);
        pose_[size_t(ja)].r = glm::normalize(glm::inverse(root) * arm.upper); pose_[size_t(je)].r = glm::normalize(glm::inverse(arm.upper) * arm.fore); pose_[size_t(jh)].r = glm::normalize(glm::inverse(arm.fore) * arm.hand);
    }
}

// a: the person's own posture. Constant, so it is there at every level of detail and through
// every clip - somebody does not straighten up to sit down.
void CharacterAnimator::posture_layer(const CharacterAnimationInput& in, bool sitting) {
    const Rig& rig = set_.runtime->rig();
    // STANDING TALL (posture.h upright_turns): the back straight, the chest open, the shoulders back, the chin level
    if (in.presence > 0.0f && !sitting) {
        const Upright u = upright_turns(in.presence);
        rotate_in_model(rig[Role::Spine], rot_x(u.spine));
        rotate_in_model(rig[Role::Spine1], rot_x(u.spine1));
        rotate_in_model(rig[Role::Spine2], rot_x(u.spine2));
        rotate_in_model(rig[Role::Neck], rot_x(u.neck));
        rotate_in_model(rig[Role::Head], rot_x(u.head));
        // (the girdle back about the up axis; the arms hang as they did - the shoulders' turn taken out again)
        rotate_in_model(rig[Role::LeftShoulder], glm::angleAxis(u.shoulders_back, kY));
        rotate_in_model(rig[Role::RightShoulder], glm::angleAxis(-u.shoulders_back, kY));
        rotate_in_model(rig[Role::LeftArm], glm::angleAxis(-u.shoulders_back, kY));
        rotate_in_model(rig[Role::RightArm], glm::angleAxis(u.shoulders_back, kY));
    }
    const float k = std::clamp(in.individuality, 0.0f, 1.5f) * (1.0f - (standing_ ? standing_->style : 0.0f));      // (a posture has his own differences in it: stance.h own_of)
    if (k <= 0.0f) return;
    const PersonStyle& p = style_;
    // The back: rounded from the bottom up, the neck forward with it, the head lifted again by
    // half of that (somebody who slouches still looks ahead, a little from under the brows).
    const float s = p.slouch * k * (sitting ? 1.15f : 1.0f);
    rotate_in_model(rig[Role::Spine], rot_z(-p.lean * k) * rot_x(-0.35f * s));
    rotate_in_model(rig[Role::Spine1], rot_x(-0.35f * s));
    rotate_in_model(rig[Role::Spine2], rot_x(-0.30f * s));
    rotate_in_model(rig[Role::Neck], rot_z(0.5f * p.lean * k) * rot_x(-0.25f * s));
    rotate_in_model(rig[Role::Head], glm::angleAxis(-p.head_turn * k, kY) * rot_z(-p.head_tilt * k) * rot_x(0.55f * s + p.head_nod * k));
    // The shoulders (up, dropped, one higher) and how far the arms are held from the body. Not
    // with something in the hands: those arms are fitted to it.
    if (in.held == HeldItem::None) {
        float up_l = (p.shoulders - p.shoulder_tilt) * k, up_r = (p.shoulders + p.shoulder_tilt) * k;
        // (2026-12-10, agent "shoulder"; the owner: "With some NPCs the shoulders are too low as well. Not natural." The trait
        //  dropped a shoulder up to 0.13 rad - 7 degrees, 2 cm at the joint - on top of the clips' own 4: a person's shoulders
        //  go UP (a shrug, one higher than the other), never more than kStyleDrop down. anim/shoulder_girdle.h; < 0: as before)
        if (tuning.clav_drop_max >= 0.0f) { up_l = std::max(up_l, -girdle::kStyleDrop); up_r = std::max(up_r, -girdle::kStyleDrop); }
        rotate_in_model(rig[Role::LeftShoulder], rot_z(-up_l));
        rotate_in_model(rig[Role::RightShoulder], rot_z(up_r));
        // (the arm hangs as it did - the shoulder's turn taken out again - and a little outward)
        rotate_in_model(rig[Role::LeftArm], rot_z(up_l - p.arms_out * k));
        rotate_in_model(rig[Role::RightArm], rot_z(-up_r + p.arms_out * k));
    }
}

// b: a clip over part of the body. The animator owns its time and its weight: asked for, it
// comes in over a few tenths of a second; no longer asked for, or another one asked for, it
// goes out first. Where the clip wraps it lets go for a moment (the clips are not made to loop).
void CharacterAnimator::clip_layer(const CharacterAnimationInput& in, float dt) {
    const IAnimationRuntime& rt = *set_.runtime;
    const ClipId want = (in.layer_clip >= 0 && in.layer_clip < rt.num_clips() && in.layer_weight > 0.0f) ? in.layer_clip : kNoClip;
    const bool timed = in.layer_time >= 0.0f;      // (the caller's clock: the clip may change at once, the weight carries on)
    if ((want != layer_clip_ || (want >= 0 && in.layer_mask != layer_mask_)) && (layer_w_ < 0.02f || (timed && want >= 0))) {
        layer_clip_ = want;
        layer_mask_ = in.layer_mask;
        layer_t_ = want >= 0 ? style_.phase * rt.clip(want).duration : 0.0f;
        if (!timed) layer_w_ = layer_wv_ = 0.0f;
    }
    const float target = (want >= 0 && want == layer_clip_ && in.layer_mask == layer_mask_) ? std::clamp(in.layer_weight, 0.0f, 1.0f) : 0.0f;
    spring_to(layer_w_, layer_wv_, target, tuning.layer_halflife, dt);
    layer_w_ = std::clamp(layer_w_, 0.0f, 1.0f);
    const bool fresh = layer_prev_eff_ < 0.02f;
    layer_prev_eff_ = 0.0f;
    if (layer_clip_ < 0 || layer_w_ < 1e-3f) return;
    const float dur = std::max(rt.clip(layer_clip_).duration, 0.1f);
    float w = layer_w_;
    if (timed) layer_t_ = std::clamp(in.layer_time, 0.0f, dur - 1e-3f);
    else {
        layer_t_ += dt * in.layer_rate;
        if (layer_t_ >= dur) layer_t_ = std::fmod(layer_t_, dur);
        w *= smooth01(std::min(layer_t_, dur - layer_t_) / 0.4f);
    }
    if (w < 1e-3f) return;
    rt.sample(*ctx_, 2, layer_clip_, layer_t_, next_);
    if (in.action_mirror) mirror_pose(rt.rig(), next_, scratch_);
    const std::vector<float>& m = set_.mask[int(layer_mask_)];
    for (size_t j = 0; j < m.size() && j < pose_.size(); ++j) {
        const float k = m[j] * w;
        if (k > 1e-4f) pose_[j].r = blend_kept(pose_[j].r, next_[j].r, k, layer_pa_[j], layer_pb_[j], fresh);
    }
    layer_eff_ = layer_prev_eff_ = w;
}

// The trunk against the back of the seat (seat_rest.h): pelvis, small of the back, chest, neck, each turned forward as far as the next joint would be in
// it; the legs stay, the face does not sink, hands that lie in the lap stay in it.
void CharacterAnimator::seat_rest_layer(const CharacterAnimationInput& in, float dt, bool sitting) {
    const bool on = sitting && in.action_warp_full && in.back_rest_at >= 0.0f;
    if (seat_rest_w_ < 0.0f || in.teleported) seat_rest_w_ = on ? 1.0f : 0.0f;
    seat_rest_w_ += ((on ? 1.0f : 0.0f) - seat_rest_w_) * (1.0f - std::exp(-dt / 0.18f));
    if (!on || seat_rest_w_ < 1e-3f) return;
    namespace sr = seatrest;
    const IAnimationRuntime& rt = *set_.runtime; const Rig& rig = rt.rig();
    const int hips = rig[Role::Hips], s0 = rig[Role::Spine], s2 = rig[Role::Spine2], neck = rig[Role::Neck], head = rig[Role::Head];
    if (hips < 0 || s0 < 0 || s2 < 0 || neck < 0 || head < 0) return;
    const auto at = [&](int j) { return glm::vec3(model_[size_t(j)][3]); };
    const auto pitch = [&] { return std::asin(std::clamp(-model_[size_t(head)][2].y, -1.0f, 1.0f)); };      // (the face over the level)
    rt.local_to_model(*ctx_, pose_, model_);
    const glm::vec3 h0 = at(hips); const float face = pitch();
    const int hand[2] = { rig[Role::LeftHand], rig[Role::RightHand] }; const glm::vec3 lay[2] = { at(hand[0]), at(hand[1]) };
    const sr::Back b{ in.back_rest_at + std::max(sr::kHipsDeep - in.back_rest_at, 0.0f), in.back_rest_lean };      // (npc_world.cpp brings the hips forward by as much)
    bool any = false;
    // (a bone comes forward and what is above it goes with it upright, as it was: the small of the back straightens, nobody bows)
    const auto step = [&](int j, int c, float flesh, bool upright) {
        const glm::vec3 p = at(j) - h0, q = at(c) - h0;
        const float a = seat_rest_w_ * sr::turn(b, p.y + sr::kHipsOver, p.z, q.y - p.y, q.z - p.z, flesh);
        if (a < 1e-4f) return;
        any = true;
        rotate_in_model(j, rot_x(-a)); rt.local_to_model(*ctx_, pose_, model_);
        if (j == hips) for (const Role leg : { Role::LeftUpLeg, Role::RightUpLeg }) rotate_in_model(rig[leg], rot_x(a));
        if (upright) rotate_in_model(c, rot_x(a));
        rt.local_to_model(*ctx_, pose_, model_);
    };
    step(hips, s0, sr::kLow, true);
    step(s0, s2, sr::kChest, true);
    step(s2, neck, sr::kNeck, false);
    if (!any) return;
    // (the face: it goes down with the trunk no further than level)
    const float now = pitch(), want = std::clamp(0.0f, std::min(face, now), std::max(face, now));
    if (want - now > 1e-3f) {
        rotate_in_model(neck, rot_x(0.4f * (want - now))); rt.local_to_model(*ctx_, pose_, model_);
        rotate_in_model(head, rot_x(0.6f * (want - now))); rt.local_to_model(*ctx_, pose_, model_);
    }
    // (hands in the lap: under 12 cm over the hips they stay where they lay, from 22 cm up they go with the trunk)
    const int arm[2][2] = { { rig[Role::LeftArm], rig[Role::LeftForeArm] }, { rig[Role::RightArm], rig[Role::RightForeArm] } };
    for (int s = 0; s < 2; ++s) {
        const float low = 1.0f - smooth01((lay[s].y - h0.y - 0.12f) / 0.10f);
        if (low < 1e-3f || arm[s][0] < 0 || arm[s][1] < 0) continue;
        const glm::vec3 is = at(hand[s]); const glm::quat wrist = pose_[size_t(hand[s])].r;
        fit_limb(arm[s][0], arm[s][1], hand[s], is + (lay[s] - is) * low, nullptr); pose_[size_t(hand[s])].r = wrist;      // (the hand goes with its forearm)
    }
    rt.local_to_model(*ctx_, pose_, model_);
}

// d: a gesture. One arm is solved from its rest to a place on the body (the side of the head,
// the back of the neck, in front of the chest, up beside the head) and blended over what the
// arm was doing, in and out; or the weight is moved on the seat. The animator starts one by
// itself now and then (a fidget) where the caller allows it, and any can be asked for.
void CharacterAnimator::gesture_layer(const CharacterAnimationInput& in, float dt, bool alive, bool sitting, bool moving) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    gest_look_yaw_ = gest_look_pitch_ = gest_touch_ = 0.0f;
    const uint8_t available = in.fidget_arms & ~in.hold_hands & 3u;
    const bool hands_free = held_ == HeldItem::None && in.held == HeldItem::None && available != 0;
    const auto contextual = [](Gesture g) { return g >= Gesture::BrushOff && g < Gesture::Count; };
    const bool occupied = moving || !hands_free;
    auto start = [&](Gesture g) {
        if (g != Gesture::Shift && !hands_free) return;
        if (contextual(g) && (occupied || !in.gesture_seq)) return;
        gest_ = g;
        gest_t_ = 0.0f;
        const float r = rnd();
        // (2026-12-01: each half a second longer - the arm goes up and comes down over a second now, see `env`)
        gest_dur_ = g == Gesture::Wave ? 2.8f + 0.9f * r : g == Gesture::CheckWrist ? 3.1f + 1.2f * r : g == Gesture::Shift ? 1.8f + 0.9f * r
                  : g == Gesture::Point ? 3.2f + 1.3f * r : g == Gesture::Talk ? 3.5f + 2.4f * r : 2.9f + 1.8f * r;
        if (contextual(g)) {
            const float length = g == Gesture::Scan ? 5.2f : g == Gesture::ShoulderRoll ? 4.5f :
                                 g == Gesture::BrushOff ? 3.2f : g == Gesture::Counter ? 3.4f : 4.0f;
            gest_dur_ = length + .65f * r;
        }
        // (the wrist that has the watch is the left one, the hand that waves the right - if it is
        //  free; the arm that points is the one on the side the thing is)
        int side = g == Gesture::CheckWrist ? 0 : g == Gesture::Wave ? 1 : (rnd() < 0.5f ? 0 : 1);
        if ((g == Gesture::Point || g == Gesture::Counter) && std::abs(in.gesture_at.x) > 0.12f)
            side = in.gesture_at.x > 0.0f ? 1 : 0;
        if (!(available & (1u << side))) side = 1 - side;
        gest_side_ = side;
        gest_both_ = g == Gesture::Talk && available == 3u && hand_hash(in.variation, in.gesture_seq) < 0.55f;
    };
    if (in.gesture_seq != gesture_seq_) {
        gesture_seq_ = in.gesture_seq;
        if (alive && in.gesture != Gesture::None && in.gesture < Gesture::Count && gest_ == Gesture::None) start(in.gesture);
    }
    if (alive && in.fidgets > 0.0f && !moving && gest_ == Gesture::None) {
        fidget_left_ -= dt * in.fidgets * glm::mix(1.0f, style_.fidget, std::clamp(in.individuality, 0.0f, 1.0f));
        if (fidget_left_ <= 0.0f) {
            fidget_left_ = 15.0f + 25.0f * rnd();          // (2026-12-01: was 7 + 13 s - with the clips' own moves, a hand to the head every few seconds)
            const float r = rnd();
            start(!hands_free ? Gesture::Shift : r < 0.26f ? Gesture::ScratchHead : r < 0.48f ? Gesture::RubNeck : r < 0.66f ? Gesture::CheckWrist : Gesture::Shift);
        }
    }
    const bool fresh = gest_prev_w_ < 0.02f;
    gest_prev_w_ = 0.0f;
    if (gest_ == Gesture::None) { gest_w_ = 0.0f; return; }
    gest_t_ += dt;
    if (!alive || (contextual(gest_) && (occupied || in.gesture != gest_ || !(available & (1u << gest_side_)))))
        gest_dur_ = std::min(gest_dur_, gest_t_ + 0.3f);            // (something came up: let go)
    // (2026-12-01, "people weirdly waving their arms when waiting": in over 0.5 s and out over 0.55 s the hand
    //  went from the hip to the head at 3.5 - 4 m/s (VIBE_LOG_NPC_ARMS) - a fling. A second each way: under 2 m/s.)
    // (2026-12-08, calm talk: the caller may ask for a slower way in and out - gesture_blend - a smaller gesture -
    //  gesture_amp - and a slower stir of the hand - gesture_rate; character_animator.h)
    const float calm_in = in.gesture_blend > 0.0f && gest_ != Gesture::Shift ? std::max(in.gesture_blend, 0.3f) : 0.0f;
    const float g_in = calm_in > 0.0f ? calm_in : gest_ == Gesture::Shift ? 0.5f : 1.0f, g_out = calm_in > 0.0f ? calm_in : gest_ == Gesture::Shift ? 0.55f : 1.0f;
    const float env = gest_t_ >= gest_dur_ ? 0.0f : smooth01(gest_t_ / g_in) * smooth01((gest_dur_ - gest_t_) / g_out);
    gest_w_ += std::clamp(env - gest_w_, -2.0f * dt, 2.0f * dt);            // (never a jump, whatever cut it short)
    if (gest_t_ >= gest_dur_ && gest_w_ < 1e-3f) { gest_ = Gesture::None; gest_w_ = 0.0f; return; }
    // (2027-01-01: a small gesture is a LOW one, near the body, not an arm left half way up: `small`, below)
    const bool says = gest_ == Gesture::Talk || gest_ == Gesture::Explain;
    const float small = says ? 1.0f - std::clamp(in.gesture_amp, 0.0f, 1.0f) : 0.0f;
    const float w = gest_w_ * (gest_ == Gesture::Shift || says ? 1.0f : std::clamp(in.gesture_amp, 0.0f, 1.0f)), t = gest_t_ * (gest_ == Gesture::Shift ? 1.0f : std::clamp(in.gesture_rate, 0.1f, 2.0f));
    const float sx = gest_side_ == 0 ? -1.0f : 1.0f;

    // Use seconds here. An interruption shortens the fade but must never
    // fast-forward a shoulder or a hand through the rest of its path.
    const auto beat = [t = gest_t_](float a, float b) { return smooth01((t - a) / (b - a)); };
    if (gest_ == Gesture::Scan) {
        const float turn = sx * (1.f - 2.f * beat(1.3f, 3.9f));
        rotate_in_model(rig[Role::Spine], rot_x(-.075f * w));
        rotate_in_model(rig[Role::Spine2], glm::angleAxis(-.105f * w * turn, kY));
        gest_look_yaw_ = .30f * w * sx * (1.f - 2.f * beat(.95f, 3.5f));
        gest_look_pitch_ = w * (.065f - .14f * beat(2.5f, 4.f));
        return;
    }
    if (gest_ == Gesture::ShoulderRoll) {
        // Lift first, draw the shoulder blades back, then lower one side
        // before the other. The wrists stay on their desk or chair supports.
        const float open = beat(.45f, 1.55f) - beat(2.55f, 4.f);
        const float tilt = sx * (1.f - 2.f * beat(1.45f, 3.45f));
        rotate_in_model(rig[Role::Spine2], rot_x(.065f * w * open));
        rotate_in_model(rig[Role::Neck], rot_z(.16f * w * tilt) * rot_x(-.09f * w));
        for (int side : {-1, 1}) {
            const float lag = side * sx > 0.f ? .24f : 0.f;
            const float up = beat(.1f + lag, 1.1f + lag) - beat(1.3f + lag, 2.45f + lag);
            const int joint = rig[side < 0 ? Role::LeftShoulder : Role::RightShoulder];
            if (joint >= 0) rotate_in_model(joint, rot_z(side * .18f * up * w) *
                glm::angleAxis(-side * .14f * open * w, kY));
        }
        return;
    }

    if (gest_ == Gesture::Shift) {
        // One way and back the other, the back straightened on the way (on a seat: lifted a little).
        const float u = std::clamp(t / std::max(gest_dur_, 0.1f), 0.0f, 1.0f);
        const float sway = std::sin(u * 2.0f * kPi) * w;
        const int hips = rig[Role::Hips];
        pose_[size_t(hips)].t.x += 0.018f * sx * sway;
        hips_shift_ += 0.018f * sx * sway;
        if (sitting) pose_[size_t(hips)].t.y += 0.010f * w;
        rotate_in_model(rig[Role::Spine], rot_z(-0.05f * sx * sway) * rot_x(-0.06f * w));
        rotate_in_model(rig[Role::Spine2], rot_x(0.07f * w));
        return;
    }

    // WHERE THE HAND GOES (2027-01-01: on this body's own skin and turned as a hand lies there - anim/stance.h reach; before, each gesture had a place
    // for the wrist and a guess for the elbow, and the hand hung in the air beside the neck)
    stance::Aim aim; float curl = 0.5f;
    switch (gest_) {
    case Gesture::BrushOff: {
        // A light pass, lift away from the cloth, then a smaller second pass.
        const float stroke = beat(.87f, 1.32f) - .8f * beat(1.34f, 1.71f) + .62f * beat(1.77f, 2.2f);
        const float lift = beat(1.29f, 1.49f) - beat(1.49f, 1.76f);
        aim = { stance::Spot::Chest, glm::vec3(-.035f + .05f * stroke, .05f - .13f * stroke, .035f * lift) };
        gest_look_pitch_ = -.37f * w;
        gest_look_yaw_ = .05f * sx * w;
        break;
    }
    case Gesture::Consider: {
        const float adjust = beat(1.35f, 2.1f) - beat(2.65f, 3.25f);
        aim = { stance::Spot::Chin, glm::vec3(-.014f * adjust, .004f * adjust, .0f) };
        gest_look_pitch_ = -.07f * w;
        break;
    }
    case Gesture::Counter: {
        const float invite = beat(.75f, 1.55f) - beat(2.04f, 2.92f);
        aim = { stance::Spot::Offer, glm::vec3(-.05f + .11f * invite, -.02f + .035f * invite, -.09f + .12f * invite) };
        curl = .44f - .26f * invite;
        gest_look_pitch_ = -.21f * w * (beat(.35f, .92f) - beat(1.65f, 2.4f));
        break;
    }
    case Gesture::Explain: {
        const float out = beat(1.f, 2.2f) - beat(2.55f, 3.6f);
        const float arc = beat(.9f, 1.52f) - beat(1.52f, 2.33f);
        aim = { stance::Spot::Speak, glm::vec3(-.085f + .15f * out, .01f + .06f * arc, -.11f + .14f * out) };
        curl = .58f - .37f * out;
        gest_look_pitch_ = -.075f * w * (beat(1.35f, 1.65f) - beat(1.65f, 2.05f));
        break;
    }
    case Gesture::ScratchHead:      // (the finger tips go to and fro on the scalp, mostly from the fingers: below)
        aim = { stance::Spot::Scalp, glm::vec3(0.006f * std::sin(t * 11.0f + 1.3f), 0.006f * std::sin(t * 11.0f), 0.0f) };
        gest_look_pitch_ = -0.10f * w; gest_look_yaw_ = -0.05f * sx * w;
        break;
    case Gesture::RubNeck:          // (the palm round the neck, drawn forward and back over it; the head bows a little into it, away from the elbow)
        aim = { stance::Spot::Nape, glm::vec3(0.013f * std::sin(t * 3.4f), 0.005f * std::sin(t * 3.4f + 1.0f), 0.0f) };
        gest_look_pitch_ = -0.20f * w; gest_look_yaw_ = -0.07f * sx * w;
        break;
    case Gesture::CheckWrist:
        aim = { stance::Spot::Watch, glm::vec3(0.0f) };
        gest_look_yaw_ = -sx * 0.05f * w;
        gest_look_pitch_ = -0.46f * w;                           // (the head goes down to it)
        break;
    case Gesture::Point: {
        // (the arm out toward the thing, not quite straight; it holds there and stirs a little -
        //  "this here" - and the head goes with it)
        rt.local_to_model(*ctx_, pose_, model_);
        const glm::vec3 shoulder(model_[size_t(rig[sx < 0.0f ? Role::LeftArm : Role::RightArm])][3]), to = in.gesture_at - shoulder;
        const float len = glm::length(to);
        glm::vec3 dir = len > 1e-3f ? to / len : glm::vec3(0.0f, 0.0f, -1.0f);
        // (never up into the air - 2026-12-09, the owner: "pointing in the air. Don't let them do that": something higher
        //  than the shoulder is pointed at along the level, the hand a little under the shoulder)
        if (dir.y > -kPointDown) {
            const glm::vec2 h(dir.x, dir.z);
            const float hl = glm::length(h);
            const glm::vec2 hd = hl > 1e-4f ? h / hl : glm::vec2(0.0f, -1.0f);
            const float c = std::sqrt(1.0f - kPointDown * kPointDown);
            dir = glm::vec3(hd.x * c, -kPointDown, hd.y * c);
        }
        aim = { stance::Spot::Point, glm::vec3(0.010f * std::sin(t * 4.1f), 0.012f * std::sin(t * 6.5f), 0.0f), shoulder + dir * 4.0f };
        break; }
    case Gesture::Talk:
        // (the forearm up in front of the body, the palm half up: the hand goes to a place, dips on the word and stays there until the next one)
        aim = { stance::Spot::Speak, word_place(in.variation ^ (in.gesture_seq * 977u), gest_side_, t) * (1.0f - 0.45f * small) + glm::vec3(0.02f, -0.085f, -0.085f) * small };
        curl = 0.28f;
        break;
    default:   // Wave
        aim = { stance::Spot::Wave, glm::vec3(0.085f * std::sin(t * 8.5f), 0.02f * std::cos(t * 8.5f), 0.0f) };
        curl = 0.10f;
        break;
    }
    const auto arm_of = [&](int k, int out[4]) {
        const Role r[4] = { k ? Role::RightShoulder : Role::LeftShoulder, k ? Role::RightArm : Role::LeftArm, k ? Role::RightForeArm : Role::LeftForeArm, k ? Role::RightHand : Role::LeftHand };
        for (int i = 0; i < 4; ++i) { out[i] = rig[r[i]]; if (out[i] < 0) return false; } return true;
    };
    const stance::Body mine{ &rt.skeleton(), &rig, in.body_rest, in.stance.flesh, in.stance.hull, in.stance.skull };
    int arm4[4]; if (!arm_of(gest_side_, arm4)) return;
    const auto put = [&](int k, const stance::Aim& at, const int j[4]) {
        stance::Reached to; if (!stance::reach(mine, pose_, k, at, to)) return false;
        // (a hand to the head goes up close to the body: the elbow bends first and then comes up - and the other way round going down. All at one pace the hand
        //  swung out beside the head, as in a wave)
        const bool high = at.spot == stance::Spot::Nape || at.spot == stance::Spot::Scalp || at.spot == stance::Spot::Chin;
        const float lifts = high ? std::pow(w, 1.9f) : w, bends = high ? std::pow(w, 0.62f) : w; const float u[4] = { lifts, lifts, bends, w };
        for (int i = 0; i < 4; ++i) {
            // (what was worked out is gone to at a pace, whatever the body does under it: somebody who leans over his plate can have his elbow find another way from
            //  one picture to the next. 0.05 s behind, 7 radians a second at most)
            glm::quat& at_now = gest_to_[k][i]; glm::quat want = to.turn[i];
            if (!fresh) { if (glm::dot(want, at_now) < 0.0f) want = -want; const float off = 2.0f * std::acos(std::clamp(glm::dot(want, at_now), -1.0f, 1.0f)); want = glm::slerp(at_now, want, std::min(1.0f - std::exp(-dt / 0.05f), 7.0f * dt / std::max(off, 1e-4f))); }
            at_now = glm::normalize(want);
            pose_[size_t(j[i])].r = blend_kept(pose_[size_t(j[i])].r, at_now, u[i], gest_pa_[k][i], gest_pb_[k][i], fresh);
        }
        return true;
    };
    if (!put(gest_side_, aim, arm4)) return;
    int other[4]; const bool both = gest_both_ && says && arm_of(1 - gest_side_, other);
    if (both) { stance::Aim o = aim; o.by = word_place(in.variation ^ (in.gesture_seq * 977u), 1 - gest_side_, std::max(0.0f, t - 0.05f)) * (1.0f - 0.45f * small) + glm::vec3(0.02f, -0.085f, -0.085f) * small; put(1 - gest_side_, o, other); }
    gest_prev_w_ = w;
    gest_touch_ = gest_ == Gesture::RubNeck || gest_ == Gesture::ScratchHead || gest_ == Gesture::Consider ? w : 0.0f;
    const AnimationSet::Hand& H = set_.hand[gest_side_];
    if (H.ok && in.lod < 2) {      // (every gesture has a hand of its own; the fingers move in it: anim/live_hands.h)
        using namespace shapes;
        const auto wave = [&](float rate, int f, float lag) { return std::sin(t * rate - lag * float(f)); };
        HandPose p = mix(kShape[kLoose], kShape[kHalf], std::clamp((curl - 0.3f) / 0.7f, 0.0f, 1.0f));
        switch (gest_) {
        case Gesture::Point: p = kShape[kFist]; for (int j = 0; j < 3; ++j) p.curl[0][j] = j == 0 ? 0.05f + 0.05f * std::sin(t * 6.5f) : 0.07f; break;
        case Gesture::Talk: case Gesture::Explain: case Gesture::Counter: {      // (opening with a word, closing, now and then the first finger to the thumb)
            const float open = gest_ == Gesture::Talk ? 0.45f + 0.35f * std::sin(t * 2.1f + 0.4f) : std::clamp(1.5f - 2.4f * curl, 0.0f, 1.0f), fine = std::clamp(1.6f * std::sin(t * 1.15f + 2.2f * float(gest_side_)) - 0.75f, 0.0f, 1.0f);
            p = mix(mix(kShape[kLoose], kShape[kOpen], open), kShape[kRing], gest_ == Gesture::Counter ? 0.0f : 0.85f * fine);
            for (int f = 0; f < 4; ++f) p.curl[f][0] += 0.07f * wave(4.6f, 3 - f, 0.45f);
            break; }
        case Gesture::ScratchHead: p = stance::fingers(stance::Arm::Low, in.variation, gest_side_, 0.0f); for (int f = 0; f < 4; ++f) { const float go = 0.10f * wave(11.0f, f, 0.4f); p.curl[f][0] = 0.24f + 0.5f * go; p.curl[f][1] = 0.32f + go; p.curl[f][2] = 0.18f; } break;      // (claws, the tips on the scalp)
        case Gesture::RubNeck: p = stance::fingers(stance::Arm::Low, in.variation, gest_side_, 0.0f); for (int f = 0; f < 4; ++f) { p.curl[f][0] += 0.06f; p.curl[f][1] += 0.05f * wave(3.4f, f, 0.3f); } break;      // (round the neck)
        case Gesture::BrushOff: p = stance::fingers(stance::Arm::Flat, in.variation, gest_side_, 0.0f); break;
        case Gesture::Consider: p = stance::fingers(stance::Arm::Chin, in.variation, gest_side_, t); break;
        case Gesture::CheckWrist: p = stance::fingers(stance::Arm::Hang, in.variation, gest_side_, t); break;
        default: p = mix(kShape[kOpen], kShape[kFlat], 0.35f); for (int f = 0; f < 4; ++f) { p.curl[f][0] += 0.10f + 0.10f * wave(8.5f, f, 0.35f); p.curl[f][1] += 0.05f; } break;      // (a wave: the fingers go with it)
        }
        wear_hand(gest_side_, p, w);
        if (both) wear_hand(1 - gest_side_, p, w);
    }
    rt.local_to_model(*ctx_, pose_, model_, both ? rig[Role::Spine2] : arm4[0]);
}

// e: the look. Not aiming, a character is not a statue: the head looks about - at what the
// caller says is worth a look (look_at: somebody, a car going by, the plate), off to a side, up
// or down, or nowhere for a while.
//   The turn is ADDED to the head the layers below made, and measured from it: a clip that
//   already has the head turned is not turned twice. What it may come to is limited from the
//   way the chest faces (AnimTuning::look_yaw_max, look_pitch_up / _down); the eyes do the rest.
void CharacterAnimator::look_layer(const CharacterAnimationInput& in, float dt, bool busy, bool moving, bool sitting) {
    const Rig& rig = set_.runtime->rig();
    const int head = rig[Role::Head];
    (void)sitting;
    // the head as it is without the look, and the chest it sits on
    const glm::vec3 hf = model_rotation(head) * glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 cf = model_rotation(rig[Role::Spine1]) * glm::vec3(0.0f, 0.0f, -1.0f);
    const float base_yaw = std::atan2(hf.x, -hf.z), base_pitch = std::asin(std::clamp(hf.y, -1.0f, 1.0f));
    const float chest_yaw = std::atan2(cf.x, -cf.z);
    const float own_yaw = wrap_angle(base_yaw - chest_yaw);       // the head's turn that is already there
    // what to look at next
    gaze_left_ -= dt;
    // (where what is worth a look is, from the head: what has to be added to get there)
    float at_yaw = 0.0f, at_pitch = 0.0f;
    bool can_see = false;
    if (in.has_look_at) {
        const glm::vec3 d = in.look_at - glm::vec3(model_[size_t(head)][3]);
        const float flat = std::sqrt(d.x * d.x + d.z * d.z);
        const float ay = std::atan2(d.x, -d.z);
        at_yaw = wrap_angle(ay - base_yaw);
        at_pitch = std::atan2(d.y, std::max(flat, 1e-3f)) - base_pitch;
        can_see = flat > 0.2f && flat < 60.0f && std::abs(wrap_angle(ay - chest_yaw)) < tuning.look_yaw_max + 0.70f;
    }
    if (in.look_id != look_id_) {
        look_id_ = in.look_id;
        if (can_see) gaze_left_ = in.look_quick ? 0.0f : std::min(gaze_left_, 0.15f + 0.7f * rnd());      // (something new: it catches the eye soon)
    }
    // A head is heavy and mostly in no hurry. Small shifts of attention are made with the
    // eyes; the head follows the larger ones, slowly, and holds for seconds. So: long rests,
    // unhurried turns (a quick one only now and then, when something catches the eye), slow
    // sweeps across the view, and small angles far more often than large ones.
    if (gaze_left_ <= 0.0f || (gaze_mode_ == 2 && !can_see)) {
        const float r = rnd();
        const float p_look = !can_see ? 0.0f : in.look_weight >= 4.0f ? 1.0f
                           : std::min((moving ? 0.16f : 0.28f) * std::max(in.look_weight, 0.0f) * glm::mix(1.0f, style_.curious, std::clamp(in.individuality, 0.0f, 1.0f)), 0.9f);
        const float p_side = moving ? 0.14f : 0.20f;
        const float p_sweep = moving ? 0.10f : 0.18f;
        // how quickly: mostly slow, sometimes ordinary, rarely quick
        const float q = rnd();
        const float slow = 0.45f + 0.25f * rnd(), ordinary = 0.27f + 0.10f * rnd(), quick = 0.13f + 0.04f * rnd();
        gaze_sweep_ = 0.0f;
        if (moving && in.individuality > 0.0f && !(can_see && r < std::max(p_look, std::min(0.26f * in.look_weight * style_.curious, 0.8f)))) {
            // (on foot, at nobody in particular: by his own habit - anim/walk_gaze.h)
            const float draw[5] = { rnd(), rnd(), rnd(), rnd(), rnd() };
            const walkgaze::Look l = walkgaze::next(walkgaze::habit(in.variation), walk_look_, draw);
            walk_look_ = l.to; gaze_half_ = l.half; gaze_left_ = l.secs;
            if (l.to == walkgaze::To::Sweep) {
                gaze_mode_ = 3; gaze_sweep_to_ = l.yaw; gaze_sweep_ = 0.16f + 0.16f * q; gaze_yaw_t_ = gaze_yaw_; gaze_pitch_t_ = l.pitch;
                gaze_left_ += std::abs(gaze_sweep_to_ - gaze_yaw_) / gaze_sweep_;
            } else { gaze_mode_ = 1; gaze_yaw_t_ = l.yaw; gaze_pitch_t_ = l.pitch; }
        } else if (r < p_look || (moving && in.individuality > 0.0f)) {
            gaze_mode_ = 2;                                             // somebody: a little more alert
            gaze_half_ = q < 0.40f ? slow : q < 0.88f ? ordinary : quick;
            gaze_left_ = moving ? 2.0f + 2.5f * rnd() : 3.5f + 5.0f * rnd();
        } else if (r < p_look + p_side) {
            gaze_mode_ = 1;
            gaze_half_ = q < 0.68f ? slow : q < 0.94f ? ordinary : quick;
            const float side = rnd() < 0.5f ? -1.0f : 1.0f;
            const float far_look = rnd() < 0.2f ? 0.45f * rnd() : 0.0f;  // now and then well round
            gaze_yaw_t_ = side * (0.20f + 0.40f * rnd() + far_look) * (moving ? 0.75f : 1.0f);
            // level most of the time; sometimes up at the sky or down at the ground
            const float v = rnd();
            gaze_pitch_t_ = v < 0.27f ? 0.15f + 0.22f * rnd() : v < 0.52f ? -0.14f - 0.22f * rnd() : (rnd() - 0.5f) * 0.12f;
            if (moving) gaze_pitch_t_ *= 0.5f;
            gaze_left_ = moving ? 1.8f + 2.2f * rnd() : 2.5f + 4.0f * rnd();
        } else if (r < p_look + p_side + p_sweep) {
            gaze_mode_ = 3;                                             // a slow look across, from where the head is
            gaze_half_ = 0.30f;
            const float side = gaze_yaw_ > 0.05f ? -1.0f : gaze_yaw_ < -0.05f ? 1.0f : (rnd() < 0.5f ? -1.0f : 1.0f);
            gaze_sweep_to_ = side * (0.30f + 0.45f * rnd()) * (moving ? 0.7f : 1.0f);
            gaze_sweep_ = 0.10f + 0.16f * rnd();                        // 6 - 15 degrees a second
            gaze_yaw_t_ = gaze_yaw_;
            gaze_pitch_t_ = (rnd() - 0.5f) * 0.10f;
            gaze_left_ = std::abs(gaze_sweep_to_ - gaze_yaw_) / gaze_sweep_ + 0.8f + 1.5f * rnd();
        } else {
            gaze_mode_ = 0;
            gaze_half_ = q < 0.75f ? slow : ordinary;
            gaze_left_ = moving ? 4.0f + 6.0f * rnd() : 3.0f + 6.0f * rnd();
        }
    }
    if (in.look_quick && gaze_mode_ == 2) { gaze_half_ = 0.085f; gaze_left_ = std::min(gaze_left_, 0.5f); }
    if (gaze_mode_ == 3) {
        const float step = gaze_sweep_ * dt, d = gaze_sweep_to_ - gaze_yaw_t_;
        gaze_yaw_t_ += std::clamp(d, -step, step);
    }
    float ty = 0.0f, tp = 0.0f;
    if (gaze_mode_ == 2) { ty = at_yaw; tp = at_pitch; }
    else if (gaze_mode_ == 1 || gaze_mode_ == 3) { ty = gaze_yaw_t_; tp = gaze_pitch_t_; }
    // Look through persistent bends. Explicit targets and gestures keep priority.
    const auto dir=in.future.dir[0];
    const float bend=in.has_future && moving && !busy && !sitting && !in.has_look_at &&
        glm::length(dir)>.5f ? std::atan2(dir.x,-dir.y) : 0.f;
    route_time_=std::abs(bend)>.14f && bend*previous_turn_>0.f && std::abs(bend-previous_turn_)<.4f ?
        std::min(.3f,route_time_+dt) : 0.f;
    previous_turn_=bend;
    const float target=route_time_>.09f ? std::clamp(.48f*bend,-.53f,.53f) : 0.f;
    route_look_+=(target-route_look_)*(1.f-std::exp(-dt*12.f));
    if (!busy && !in.has_look_at && moving) ty+=route_look_;
    // A companion's reply has its own short window. Blend over idle gaze
    // before applying the normal neck limits, eye lead and chest follow.
    const float glance = moving && !busy && !sitting && in.look_weight < 4.f ?
        std::clamp(in.walk_glance,-1.f,1.f) : 0.f;
    if (glance != 0.f) {
        ty = glm::mix(ty,std::copysign(.68f,glance)-own_yaw,std::abs(glance));
        tp = glm::mix(tp,-base_pitch,std::abs(glance));
    }
    // THE HEAD GOES FIRST INTO A TURN (AnimTuning::turn_lead), standing or on foot, unless it has something to look at.
    // (+ look = right, yaw_rate_ + = right)
    if (!busy && !sitting && gaze_mode_ != 2 && !in.has_look_at)
        ty += std::clamp(tuning.turn_lead * yaw_rate_, -tuning.turn_lead_max, tuning.turn_lead_max);
    // (never quite still: a degree or two of drift)
    const float ph = float(in.variation & 15u);
    ty += 0.022f * std::sin(time_ * 0.31f + ph) + 0.012f * std::sin(time_ * 0.73f + 2.0f * ph);
    tp += 0.010f * std::sin(time_ * 0.43f + 3.0f * ph);
    // (a gesture takes the head: down to the wrist; and a head with a hand on it does not turn far)
    ty = ty * (1.0f - 0.7f * gest_touch_) + gest_look_yaw_;
    tp = tp * (1.0f - 0.7f * gest_touch_) + gest_look_pitch_;
    // The limits: what the head comes to, the clip's own turn included, from the chest. (A clip
    // that goes beyond them by itself is left as it is: the look adds nothing that way.)
    const float y_lo = std::min(-tuning.look_yaw_max - own_yaw, 0.0f), y_hi = std::max(tuning.look_yaw_max - own_yaw, 0.0f);
    const float p_lo = std::min(-tuning.look_pitch_down - base_pitch, 0.0f), p_hi = std::max(tuning.look_pitch_up - base_pitch, 0.0f);
    ty = std::clamp(ty, y_lo, y_hi) * gaze_w_ * tuning.idle_look;
    tp = std::clamp(tp, p_lo, p_hi) * gaze_w_ * tuning.idle_look;
    // (the aim, a shot: the head is back on it at once, whatever its pace was)
    const float half = busy ? 0.09f : glance != 0.f ? std::min(.115f,gaze_half_) : gaze_half_;
    gaze_want_yaw_ = ty;
    gaze_want_pitch_ = tp;
    // (a head is heavy: its speed and how fast that grows are a body's - AnimTuning::look_speed_max / look_accel_max -
    //  so a quick look does not whip the neck round, and a new target does not jerk it off; the eyes get there first)
    const float vmax = busy ? tuning.look_speed_busy : tuning.look_speed_max, amax = tuning.look_accel_max * (busy ? 2.0f : 1.0f);
    spring_to_limited(gaze_yaw_, gaze_yaw_v_, ty, half, vmax, amax, dt);
    spring_to_limited(gaze_pitch_, gaze_pitch_v_, tp, half * 1.15f, 0.7f * vmax, amax, dt);
    // (the clip turns the head the same way while the look is still on its way back: the limit holds all the same)
    if (gaze_yaw_ < y_lo || gaze_yaw_ > y_hi) { gaze_yaw_ = std::clamp(gaze_yaw_, y_lo, y_hi); gaze_yaw_v_ = 0.0f; }
    if (gaze_pitch_ < p_lo || gaze_pitch_ > p_hi) { gaze_pitch_ = std::clamp(gaze_pitch_, p_lo, p_hi); gaze_pitch_v_ = 0.0f; }
    // The head leads a glance. Let the chest follow more slowly while
    // retaining exactly the gaze angle selected by the look controller.
    const float big=std::copysign(std::max(0.f,std::abs(gaze_yaw_)-tuning.look_chest_from),gaze_yaw_);
    const float share=.12f*gaze_yaw_+tuning.look_chest_share*big;
    if (busy || in.held!=HeldItem::None) { motion_.chest=share; motion_.chest_v=0.f; }
    else spring_to(motion_.chest,motion_.chest_v,share,.092f,dt);
    if (std::abs(gaze_yaw_) + std::abs(gaze_pitch_) + std::abs(motion_.chest) > 1e-4f) {
        // the eyes lead, the neck follows, the chest gives a little (+yaw looks right: about -Y);
        // up and down is about the head's own side-to-side axis as the layers below left it
        const glm::quat pitch_ax = glm::angleAxis(-base_yaw, kY);
        auto turn = [&](float yaw, float pitch) { return glm::angleAxis(-yaw, kY) * pitch_ax * rot_x(pitch) * glm::inverse(pitch_ax); };
        // (a big turn is not all neck: past look_chest_from the chest comes round too - AnimTuning::look_chest_share of the rest)
        const float chest=std::clamp(motion_.chest,share-.10f,share+.10f), rest=gaze_yaw_-chest;
        rotate_in_model(rig[Role::Spine1], glm::angleAxis(-0.35f * chest, kY));
        rotate_in_model(rig[Role::Spine2], glm::angleAxis(-0.65f * chest, kY));
        rotate_in_model(rig[Role::Neck], turn(0.375f * rest, 0.35f * gaze_pitch_));
        rotate_in_model(head, turn(0.625f * rest, 0.65f * gaze_pitch_));
    }
    // (speaking - anim/speak_body.h: a nod about the head's own side-to-side axis as it is now, a tilt about its forward one)
    if (in.head_nod != 0.0f || in.head_tilt != 0.0f) {
        const glm::vec3 f = model_rotation(head) * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 fl = glm::length(glm::vec2(f.x, f.z)) > 1e-3f ? glm::normalize(glm::vec3(f.x, 0.0f, f.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 side = glm::cross(fl, kY);                         // (the head's right)
        const float nod = std::clamp(in.head_nod, -0.4f, 0.4f), tilt = std::clamp(in.head_tilt, -0.35f, 0.35f);      // (who speaks keeps to half of that; a DJ does not)
        rotate_in_model(rig[Role::Neck], glm::angleAxis(-0.3f * nod, side) * glm::angleAxis(-0.3f * tilt, fl));
        rotate_in_model(head, glm::angleAxis(-0.7f * nod, side) * glm::angleAxis(-0.7f * tilt, fl));
    }
    hold_look(in, dt);
}

// THE HELD LOOK (2026-12-11, agent "uniform"; shared out anew 2026-12-12, agent "gaze"; CharacterAnimationInput::head_look_*):
// a story scene turns a seated person's head to a set way and holds it there - Ritler looking out of the bus's window, 50 -
// 70 degrees to his side and a little down. Not the idle look above (that one is off on a seat's clip, and wanders): the way
// is the CALLER's, measured from the BODY's forward, and what the layers below left of the head's own turn is taken into
// account (so a clip that turns the head a little does not add to it).
// How it is shared out is anim/look_split.h's rule (look_split; tests/anim/test_look_split.cpp): a small look as the first
// version had it; a wide one is the eyes first (to 17 degrees), then neck and head (never past 40 together), and the trunk
// for the rest, wound up over the three spine joints so that the shoulders come round with it. (Measured on
// the seat at 60 degrees, the first version: eyes 7, trunk 13, neck + head 43 - the owner's "the shoulders and neck"; now
// eyes 17, trunk 13, neck + head 33.)
// Up and down is about the head's side-to-side axis AS TURNED SO FAR - each joint's part about the axis where the joints
// under it have put it - so a look down to a side stays a nod and is not a tilt of the head (the first version nodded every
// joint about the axis the head had before the turn: at 60 / -10 degrees the head rolled 2.5 degrees, more for a deeper nod).
// Limits: look::kYawMax (75 degrees), kPitchUp / kPitchDown.
// Easing: the weight comes and goes over about half a second (a spring), the way follows at a head's pace (look_speed_max,
// look_accel_max) - a new way set in one frame still turns as a head turns, and does not whip; the eyes are there first.
void CharacterAnimator::hold_look(const CharacterAnimationInput& in, float dt) {
    // (a player's crosshair, 2026-12-24: CharacterAnimationInput::head_look_aim)
    const bool aim = in.head_look_aim;
    const bool off = aim && (in.seated || in.action_clip >= 0 || in.dying > 0.0f || in.swimming);
    const float up = aim ? look::kAimUp : look::kPitchUp, down = aim ? look::kAimDown : look::kPitchDown;
    const float vmax = aim ? tuning.look_speed_busy : 0.6f * tuning.look_speed_max, amax = tuning.look_accel_max * (aim ? 2.0f : 1.0f);
    const float want_w = off ? 0.0f : std::clamp(in.head_look_w, 0.0f, 1.0f);
    const float ty = std::clamp(in.head_look_yaw, -look::kYawMax, look::kYawMax);
    const float tp = std::clamp(in.head_look_pitch, -down, up);
    if ((hlook_w_ < 1e-3f && want_w > 0.0f) || !hlook_set_ || in.teleported) {      // (from nothing: only the weight comes in, the way is the new one)
        hlook_yaw_ = ty; hlook_pitch_ = tp; hlook_yaw_v_ = hlook_pitch_v_ = 0.0f; hlook_set_ = true;
        if (in.teleported) { hlook_w_ = want_w; hlook_wv_ = 0.0f; }
    }
    spring_to(hlook_w_, hlook_wv_, want_w, aim ? 0.09f : 0.20f, dt);
    spring_to_limited(hlook_yaw_, hlook_yaw_v_, ty, aim ? 0.09f : 0.30f, vmax, amax, dt);
    spring_to_limited(hlook_pitch_, hlook_pitch_v_, tp, aim ? 0.10f : 0.35f, vmax * (aim ? 0.8f : 2.0f / 3.0f), amax, dt);
    hlook_eye_yaw_ = hlook_eye_pitch_ = 0.0f;
    const float w = std::clamp(hlook_w_, 0.0f, 1.0f);
    if (w < 1e-3f) return;
    const Rig& rig = set_.runtime->rig();
    const int head = rig[Role::Head];
    // THE NECK UPRIGHT UNDER A WIDE LOOK: a seat's clip may carry the neck leaning to a side under a level head (sit_idle:
    // 11 degrees to the left, the head set straight again on top of it). Facing ahead that reads as a relaxed neck; with the
    // head turned 45 degrees the other way it is a neck that leans away from where he looks. Past look::kSmall the lean to
    // the side is taken out of the neck (and given back to the head, which stays as level as the clip had it).
    if (const float wide = w * smooth01((std::abs(hlook_yaw_) - look::kSmall) / look::kSmall); wide > 1e-3f) {
        const int nk = rig[Role::Neck];
        const glm::vec3 u = model_rotation(nk) * kY;
        const glm::vec3 flat(0.0f, u.y, u.z);
        if (const float fl = glm::length(flat); fl > 0.5f) {
            const glm::vec3 ax = glm::cross(u, flat / fl);
            if (const float sl = glm::length(ax); sl > 1e-5f) {
                const glm::quat q = glm::angleAxis(std::asin(std::min(sl, 1.0f)) * wide, ax / sl);
                rotate_in_model(nk, q);
                rotate_in_model(head, glm::inverse(q));
            }
        }
    }
    const LookSplit now = look_split(hlook_yaw_, hlook_pitch_, up, down);       // where the head is on its way to the look
    // the head as the layers below left it, from the body's forward (model -Z)
    const glm::vec3 hf = model_rotation(head) * glm::vec3(0.0f, 0.0f, -1.0f);
    const float cur_yaw = std::atan2(hf.x, -hf.z), cur_pitch = std::asin(std::clamp(hf.y, -1.0f, 1.0f));
    // the trunk's part as the rule gives it; neck and head whatever is then left of the way from where the head is
    const float add_yaw = wrap_angle(now.body() - cur_yaw) * w, add_pitch = (now.body_p() - cur_pitch) * w;
    const float sp0 = now.spine * w, sp1 = now.spine1 * w, sp2 = now.spine2 * w;
    const float rest = add_yaw - (sp0 + sp1 + sp2), neck_y = look::kNeckShare * rest, head_y = rest - neck_y;
    const float chest_p = 0.10f * add_pitch, neck_p = 0.35f * (add_pitch - chest_p), head_p = add_pitch - chest_p - neck_p;
    // (+yaw to the right: about -Y; a joint's nod about the head's side-to-side axis where the turn so far has put it)
    auto turn = [&](float yaw, float pitch, float before) {
        const glm::quat side_ax = glm::angleAxis(-(cur_yaw + before + yaw), kY);
        return side_ax * rot_x(pitch) * glm::inverse(side_ax) * glm::angleAxis(-yaw, kY);
    };
    rotate_in_model(rig[Role::Spine], glm::angleAxis(-sp0, kY));
    rotate_in_model(rig[Role::Spine1], glm::angleAxis(-sp1, kY));
    rotate_in_model(rig[Role::Spine2], turn(sp2, chest_p, sp0 + sp1));
    rotate_in_model(rig[Role::Neck], turn(neck_y, neck_p, sp0 + sp1 + sp2));
    rotate_in_model(head, turn(head_y, head_p, sp0 + sp1 + sp2 + neck_y));
    // the eyes: their own part of the look, and ahead of the head while it turns (face_layer adds these to its own)
    hlook_eye_yaw_ = w * std::clamp(ty - now.body(), -0.50f, 0.50f);
    hlook_eye_pitch_ = w * (tp - now.body_p());
}

}  // namespace vibe::anim
