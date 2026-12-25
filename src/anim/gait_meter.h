#pragma once
// THE MOTION HARNESS'S METER (2026-12-12, agent "gait2"): one drawn frame of the animator at a time -> the animation lab's
// numbers (anim/gait_metrics.h: the SAME definitions, fed the way vk_engine/player/animlab.cpp feeds them) plus two of
// its own:
//   turn pop    the largest change of a body joint's per-frame TURN (local rotation) between two frames, degrees - it
//               sees a knee that snaps about a still foot, which a position pop of the ankle does not (gait2 found the
//               legs' IK stop this way)
//   knee        the mean bend of the straighter knee (the leg the body stands on), degrees - the upright posture of
//               c23fe74c must not be given away by a fix to the motion
#include "anim/character_animator.h"
#include "anim/gait_metrics.h"

#include <map>
#include <span>
#include <string>
#include <vector>

namespace vibe::anim::gait {

struct Metrics {
    int   frames = 0;
    float speed = 0.0f;                                  // mean ground speed, m/s
    int slide_pairs = 0, conflicts = 0, claims = 0, peak_side = -1, peak_clip = -1;
    float peak_time = 0, peak_clip_time = 0, peak_ground_delta = 0;
    float heel_speed = 0, toe_speed = 0;
    int heel_pairs = 0, toe_pairs = 0;
    float slide = 0.0f, slide_worst = 0.0f, planted = 0.0f;   // cm/s, cm/s, % of foot-frames (gait_metrics.h FootSlide)
    float hip_rms = 0.0f, hip_p2p = 0.0f;                // cm (Wobble)
    float switches_ps = 0.0f, flips_ps = 0.0f;           // (Rate)
    float pop_cm = 0.0f;                                 // (PosePop, the lab's joints)
    std::string pop_joint;
    float pop_time = 0.0f;                               // (when, s)
    int   pop_frames = 0;                                // frames with a pop over kPopFrame
    float turn_pop = 0.0f, turn_pop_p99 = 0.0f;          // degrees (above)
    std::string turn_pop_joint;
    float turn_pop_time = 0.0f;
    float knee_deg = 0.0f;
    float mbricks = 0.0f;                                // % of frames (the caller's: Share)
    // (2026-12-13, "falls") the airborne model: flights it took over (a jump's or a fall's pose), landings it played, seconds in it
    int   flights = 0, landings = 0;
    float air_s = 0.0f;
    float off_ground_s = 0.0f, off_ground_longest = 0.0f, drop_max = 0.0f;      // ("hills") the capsule not on the ground: seconds, its longest stretch, the largest drop to the ground under it (m)
    // (2026-12-12, "gait6") THE STEP'S WIDTH: each planted foot's side offset from the hips (model x, cm; left -, right +), the
    // width between them, and the share of planted foot-frames on the other foot's side of the hips (a foot crossing over)
    float foot_side[2] = { 0.0f, 0.0f }, step_width = 0.0f, cross_pct = 0.0f;
    // (gait7) at a run (over 2 m/s): the mean side distance (cm, model x, right minus left) between the hip joints (UpLeg), the
    // knees (Leg) and the ankles (Foot), and the knees' minimum - from behind, legs together read as a tightrope
    float hip_w = 0.0f, knee_w = 0.0f, ankle_w = 0.0f, knee_w_min = 0.0f;
    float chest_roll_sd = 0.0f, chest_roll_p2p = 0.0f;      // (gait7) degrees: the chest's roll at a run, its spread and its range
    float trunk_lean = 0.0f, trunk_lean_max = 0.0f;      // ("scenewalk") degrees: the hips-to-neck line's tilt to the side (+ right), mean and the worst
    float body_lean = 0.0f, body_lean_max = 0.0f;        // ("scenewalk") degrees: the feet's middle to the head, to the side (+ right) - the whole figure
    float hips_off = 0.0f, hips_off_max = 0.0f;          // ("lean") metres: the hips to the side of the feet's middle (+ right), mean and the worst
    float shoulder_tilt = 0.0f, shoulder_tilt_max = 0.0f;   // ("scenewalk") degrees: the shoulder line's tilt (+ the right one higher), mean and the worst
    std::string top_clip;                                // the clip played most, with its share
};

class GaitMeter {
public:
    static constexpr float kPopFrame = 7.0f;             // cm: over it a frame is one an eye catches (one worst frame says little about a whole run)
    using GroundFn = float (*)(void* user, float x, float z);

    explicit GaitMeter(const IAnimationRuntime& rt) : rt_(rt) {
        const SkeletonDef& sk = rt.skeleton();
        hips_ = sk.find("Hips");
        chest_ = sk.find("Spine2");
        neck_ = sk.find("Neck");
        head_ = sk.find("Head");
        arm_[0] = sk.find("LeftArm"); arm_[1] = sk.find("RightArm");
        toe_[0] = sk.find("LeftToeBase"); toe_[1] = sk.find("RightToeBase");
        foot_[0] = sk.find("LeftFoot"); foot_[1] = sk.find("RightFoot");
        up_[0] = sk.find("LeftUpLeg"); up_[1] = sk.find("RightUpLeg");
        lo_[0] = sk.find("LeftLeg"); lo_[1] = sk.find("RightLeg");
        for (const char* n : { "Hips", "Spine2", "Neck", "Head", "LeftArm", "RightArm", "LeftForeArm", "RightForeArm", "LeftHand", "RightHand",
                               "LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg", "LeftFoot", "RightFoot" })      // (animlab.cpp's list)
            if (const int j = sk.find(n); j >= 0) { pop_j_.push_back(j); }
        for (int j = 1; j < sk.size(); ++j) if (body_joint(sk.names[size_t(j)])) body_.push_back(j);
        prev_r_.resize(size_t(sk.size()));
        prev2_r_.resize(size_t(sk.size()));
    }

    // One drawn frame. `feet`, `yaw`: where the model stands (world; model -z forward). `count`: false in a run-up (the
    // state goes on, nothing is added). `t`: a clock for the report. `mbricks`: the policy hands this frame to the model.
    void frame(std::span<const glm::mat4> model, std::span<const Transform> local, glm::vec3 feet, float yaw, const AnimDebug& g,
               float ground_speed, float dt, bool count, float t = 0.0f, GroundFn ground = nullptr, void* gu = nullptr, bool mbricks = false) {
        const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
        auto to_world = [&](glm::vec3 m) { return feet + right * m.x + glm::vec3(0.0f, m.y, 0.0f) - fwd * m.z; };
        // per-frame turns (always: the state runs through the run-up)
        last_pop_ = 0.0f; last_turn_ = 0.0f; last_pop_joint_ = -1;
        for (int j : body_) {
            const glm::quat q = local[size_t(j)].r;
            if (have_ >= 1) {
                const glm::vec3 a1 = quat_to_scaled_axis(q * glm::inverse(prev_r_[size_t(j)]));
                last_turn_ = std::max(last_turn_, glm::degrees(glm::length(a1)));
                if (have_ >= 2) {
                    const glm::vec3 a0 = quat_to_scaled_axis(prev_r_[size_t(j)] * glm::inverse(prev2_r_[size_t(j)]));
                    const float pj = glm::degrees(glm::length(a1 - a0));
                    if (pj > last_pop_) { last_pop_ = pj; last_pop_joint_ = j; }
                }
            }
            prev2_r_[size_t(j)] = prev_r_[size_t(j)];
            prev_r_[size_t(j)] = q;
        }
        have_ = std::min(have_ + 1, 2);
        last_knee_ = 180.0f;
        for (int s = 0; s < 2; ++s) {
            if (up_[s] < 0 || lo_[s] < 0 || foot_[s] < 0) continue;
            const glm::vec3 a(model[size_t(up_[s])][3]), b(model[size_t(lo_[s])][3]), c(model[size_t(foot_[s])][3]);
            const glm::vec3 u = b - a, w = c - b;
            if (glm::dot(u, u) < 1e-8f || glm::dot(w, w) < 1e-8f) continue;
            last_knee_ = std::min(last_knee_, glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(u), glm::normalize(w)), -1.0f, 1.0f))));
        }
        joints_.clear();
        for (int j : pop_j_) joints_.push_back(glm::vec3(model[size_t(j)][3]));
        if (!count) {
            // (the lab's measures start fresh at the first counted frame - as animlab.cpp starts them after its settling)
            return;
        }
        // ---- the lab's numbers (animlab.cpp animlab_after_pose) ----
        R_.seconds += dt; ++R_.frames;
        R_.speed_sum += ground_speed;
        for (int k = 0; k < 2; ++k) {
            if (foot_[k] < 0) continue;
            const glm::vec3 p = to_world(glm::vec3(model[size_t(foot_[k])][3]));
            const double before = R_.slide.sum;
            auto floor = [&](glm::vec3 q) { return ground ? ground(gu,q.x,q.z) : feet.y; };
            const float y = floor(p), previous_ground = R_.slide.g_plant[k];
            const float peak = R_.slide.worst;
            R_.slide.add(k,p,y,g.contact[k],dt);
            auto& stats = contact_stats_;
            if (R_.slide.worst > peak) {
                stats.peak_side=k;
                stats.peak_clip=g.clip;
                stats.peak_time=t;
                stats.peak_clip_time=g.clip_time;
                stats.peak_ground_delta=y-previous_ground;
            }
            if (g.contact[k] && measured_[k] && dt_ok(dt)) {
                ++stats.claims;
                if (std::abs(p.y-previous_y_[k]) > .65f*dt ||
                    p.y-y > R_.slide.low[k]+kPlantBand || p.y-y < -kPlantBand) ++stats.conflicts;
            }
            measured_[k]=true;
            previous_y_[k]=p.y;
            if (toe_[k]>=0) {
                const auto toe=to_world(glm::vec3(model[size_t(toe_[k])][3]));
                // Approximate the back of the sole along the ankle-to-toe axis.
                const auto heel=p+.32f*(p-toe);
                heel_.add(k,heel,floor(heel),g.contact[k],dt);
                toe_slide_.add(k,toe,floor(toe),g.contact[k],dt);
            }
            last_slide_[k] = float(R_.slide.sum - before);      // (cm/s this frame, 0 unless planted both frames)
        }
        if (hips_ >= 0) R_.hips.add(model[size_t(hips_)][3].x);
        if (hips_ >= 0 && neck_ >= 0) {      // ("scenewalk": the trunk's tilt to the side)
            const glm::vec3 d = glm::vec3(model[size_t(neck_)][3]) - glm::vec3(model[size_t(hips_)][3]);
            const double l = glm::degrees(std::atan2(double(d.x), double(d.y)));
            lean_s_ += l; ++lean_n_; lean_max_ = std::max(lean_max_, std::abs(l));
            if (head_ >= 0 && foot_[0] >= 0 && foot_[1] >= 0) {
                const glm::vec3 fm = 0.5f * (glm::vec3(model[size_t(foot_[0])][3]) + glm::vec3(model[size_t(foot_[1])][3])), e = glm::vec3(model[size_t(head_)][3]) - fm;
                const double b = glm::degrees(std::atan2(double(e.x), double(e.y)));
                blean_s_ += b; blean_max_ = std::max(blean_max_, std::abs(b));
                const double ho = double(model[size_t(hips_)][3].x - fm.x);
                hoff_s_ += ho; hoff_max_ = std::max(hoff_max_, std::abs(ho));
            }
            if (arm_[0] >= 0 && arm_[1] >= 0) {
                const glm::vec3 s = glm::vec3(model[size_t(arm_[1])][3]) - glm::vec3(model[size_t(arm_[0])][3]);
                const double st = glm::degrees(std::atan2(double(s.y), double(s.x)));
                stilt_s_ += st; stilt_max_ = std::max(stilt_max_, std::abs(st));
            }
        }
        R_.switches.add_count(g.switches, dt);
        R_.flips.add_flag(g.mirrored, dt);
        { const float was = R_.pop.worst; R_.pop.add(joints_, dt); if (R_.pop.worst > was) contact_stats_.pop_time = t; contact_stats_.pop_frames += R_.pop.last > kPopFrame; }
        R_.mbricks.add(mbricks);
        // ---- and the harness's own ----
        if (last_pop_joint_ >= 0 && last_pop_ > turn_pop_) { turn_pop_ = last_pop_; turn_pop_joint_ = last_pop_joint_; turn_pop_time_ = t; }
        pops_.push_back(last_pop_);
        if (last_knee_ < 179.0f) { knee_ += last_knee_; ++knee_n_; }
        if (ground_speed > 2.0f && up_[0] >= 0 && up_[1] >= 0 && lo_[0] >= 0 && lo_[1] >= 0 && foot_[0] >= 0 && foot_[1] >= 0) {
            auto wx = [&](const int (&j)[2]) { return double(model[size_t(j[1])][3].x - model[size_t(j[0])][3].x); };
            hw_ += wx(up_); kw_ += wx(lo_); aw_ += wx(foot_); ++w_n_;
            kmin_ = std::min(kmin_, wx(lo_));
            if (chest_ >= 0) {      // (the chest's roll: its right axis' rise, degrees)
                const glm::vec3 r = glm::normalize(glm::vec3(model[size_t(chest_)][0]));
                const double roll = glm::degrees(std::asin(std::clamp(r.y, -1.0f, 1.0f)));
                roll_s_ += roll; roll_s2_ += roll * roll; roll_lo_ = std::min(roll_lo_, roll); roll_hi_ = std::max(roll_hi_, roll);
            }
        }
        if (hips_ >= 0)
            for (int k = 0; k < 2; ++k)
                if (foot_[k] >= 0 && g.contact[k] && ground_speed > 0.8f) {
                    const float x = model[size_t(foot_[k])][3].x - model[size_t(hips_)][3].x;
                    side_[k] += x; ++side_n_[k];
                    if (k == 0 ? x > 0.0f : x < 0.0f) ++cross_n_;
                }
        ++clips_[g.clip];
    }

    float last_pop() const { return last_pop_; }
    float last_turn() const { return last_turn_; }
    float last_pop_cm() const { return R_.pop.last; }
    const char* last_pop_cm_joint() const { return R_.pop.last_joint >= 0 && size_t(R_.pop.last_joint) < pop_j_.size() ? rt_.skeleton().names[size_t(pop_j_[size_t(R_.pop.last_joint)])].c_str() : "-"; }
    int   last_pop_joint() const { return last_pop_joint_; }
    float last_knee() const { return last_knee_; }
    float last_slide(int k) const { return last_slide_[k]; }      // cm/s of planted slide this frame (traces)
    const Report& report() const { return R_; }

    Metrics result() const {
        Metrics m=contact_stats_;
        m.heel_speed=heel_.mean_cm_s(); m.toe_speed=toe_slide_.mean_cm_s();
        m.heel_pairs=heel_.n; m.toe_pairs=toe_slide_.n;
        m.frames = R_.frames;
        m.speed = R_.mean_speed();
        m.slide_pairs = R_.slide.n;
        m.slide = R_.slide.mean_cm_s(); m.slide_worst = R_.slide.worst; m.planted = R_.slide.planted_pct();
        m.hip_rms = R_.hips.rms_cm(); m.hip_p2p = R_.hips.p2p_cm();
        m.switches_ps = R_.switches.per_s(); m.flips_ps = R_.flips.per_s();
        m.pop_cm = R_.pop.worst;
        if (R_.pop.worst_joint >= 0 && size_t(R_.pop.worst_joint) < pop_j_.size()) m.pop_joint = rt_.skeleton().names[size_t(pop_j_[size_t(R_.pop.worst_joint)])];
        m.mbricks = R_.mbricks.pct();
        m.turn_pop = turn_pop_;
        if (!pops_.empty()) {
            std::vector<float> v = pops_;
            std::sort(v.begin(), v.end());
            m.turn_pop_p99 = v[std::min(v.size() - 1, size_t(0.99f * float(v.size() - 1) + 0.5f))];
        }
        if (turn_pop_joint_ >= 0) { m.turn_pop_joint = rt_.skeleton().names[size_t(turn_pop_joint_)]; m.turn_pop_time = turn_pop_time_; }
        m.knee_deg = knee_n_ ? float(knee_ / knee_n_) : 0.0f;
        for (int k = 0; k < 2; ++k) m.foot_side[k] = side_n_[k] ? 100.0f * float(side_[k] / side_n_[k]) : 0.0f;
        m.step_width = m.foot_side[1] - m.foot_side[0];
        if (lean_n_) { m.trunk_lean = float(lean_s_ / lean_n_); m.trunk_lean_max = float(lean_max_); }
        if (lean_n_) { m.body_lean = float(blean_s_ / lean_n_); m.body_lean_max = float(blean_max_); }
        if (lean_n_) { m.hips_off = float(hoff_s_ / lean_n_); m.hips_off_max = float(hoff_max_); }
        if (lean_n_) { m.shoulder_tilt = float(stilt_s_ / lean_n_); m.shoulder_tilt_max = float(stilt_max_); }
        if (w_n_ && chest_ >= 0) { const double mu = roll_s_ / w_n_; m.chest_roll_sd = float(std::sqrt(std::max(0.0, roll_s2_ / w_n_ - mu * mu))); m.chest_roll_p2p = float(roll_hi_ - roll_lo_); }
        if (w_n_) { m.hip_w = float(100.0 * hw_ / w_n_); m.knee_w = float(100.0 * kw_ / w_n_); m.ankle_w = float(100.0 * aw_ / w_n_); m.knee_w_min = float(100.0 * kmin_); }
        m.cross_pct = side_n_[0] + side_n_[1] > 0 ? 100.0f * float(cross_n_) / float(side_n_[0] + side_n_[1]) : 0.0f;
        int best = -2, bn = 0;
        for (const auto& [c, cnt] : clips_) if (cnt > bn) { bn = cnt; best = c; }
        if (best >= 0) m.top_clip = rt_.clip(best).name + " " + std::to_string(100 * bn / std::max(R_.frames, 1)) + "%";
        return m;
    }

private:
    static bool body_joint(const std::string& n) {
        for (const char* s : { "Index", "Middle", "Ring", "Pinky", "Thumb", "Lid", "Eye", "Brow", "Jaw", "Tongue", "Teeth", "Cheek", "Lip", "Nose", "Ear", "Twist", "Root" })
            if (n.find(s) != std::string::npos) return false;
        return true;
    }
    const IAnimationRuntime& rt_;
    int hips_ = -1, foot_[2] = { -1, -1 }, up_[2] = { -1, -1 }, lo_[2] = { -1, -1 };
    std::vector<int> body_, pop_j_;
    std::vector<glm::vec3> joints_;
    std::vector<glm::quat> prev_r_, prev2_r_;
    int have_ = 0, last_pop_joint_ = -1, turn_pop_joint_ = -1, knee_n_ = 0;
    float last_pop_ = 0.0f, last_turn_ = 0.0f, last_knee_ = 0.0f, turn_pop_ = 0.0f, turn_pop_time_ = 0.0f;
    double knee_ = 0.0;
    double side_[2] = { 0.0, 0.0 };       // (step width: the planted feet's side offsets summed, their counts, the crossings)
    int    side_n_[2] = { 0, 0 }, cross_n_ = 0;
    double hw_ = 0.0, kw_ = 0.0, aw_ = 0.0, kmin_ = 1e9;      // (gait7: the leg widths at a run)
    int    w_n_ = 0;
    int    chest_ = -1;
    double roll_s_ = 0.0, roll_s2_ = 0.0, roll_lo_ = 1e9, roll_hi_ = -1e9;      // (gait7: the chest's roll at a run)
    double lean_s_ = 0.0, lean_max_ = 0.0;      // ("scenewalk": the trunk's tilt to the side, every frame)
    int    lean_n_ = 0, neck_ = -1;
    double blean_s_ = 0.0, blean_max_ = 0.0;
    double hoff_s_ = 0.0, hoff_max_ = 0.0;
    double stilt_s_ = 0.0, stilt_max_ = 0.0;
    int    arm_[2] = { -1, -1 };
    int    head_ = -1;
    int toe_[2]{-1,-1};
    FootSlide heel_, toe_slide_;
    Metrics contact_stats_;
    float previous_y_[2]{};
    bool measured_[2]{};
    float last_slide_[2] = { 0.0f, 0.0f };
    std::vector<float> pops_;
    std::map<int, int> clips_;
    Report R_;
};

}  // namespace vibe::anim::gait
