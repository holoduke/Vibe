#pragma once
// VIBE_LOG_NPC_ANIM=1: THE TRANSITION LOG of the NPC people's animation (2026-12-02, the owner:
// "sometimes somebody sits down twice, or moves erratically").
//
// For every body npc_pose poses (npc_world.cpp), each frame it is really posed:
//   * a line for every change of what it is told - pose, act, style, mood, the clip, the clip over part
//     of the body, the seat pose on / off, the level of detail - with this machine's time;
//   * a SPIKE line when a joint of the body turns faster than kSpinMax in the world, or the hips move
//     faster than the person walks plus kHipsSlack: what changed in the last 0.3 s is printed with it
//     (that is the cause: an un-blended change of clip, frame or level);
//   * a RE-SIT when a person begins to sit down on a seat it began to get up from less than 20 s before;
//   * HOW FAR THEIR FEET SLIDE (2026-12-30, the owner: "people walking to the plane are sliding too much, moving too fast"): of everybody
//     who walks, how fast the lower one of the two toes goes over the ground (it stands: 0 is right), and by how much the body goes
//     faster than what the animation is told; the passengers of the charter apart from the rest;
// and every 10 s HOW ALIVE THEY ARE (2026-12-24): of everybody who stays where he is, in stretches of 5 s, how far the hips, the
// head and the busier hand go and how often a foot is put elsewhere, by the clip that plays; a STATUE is a stretch with hips
// under 1.5 cm, head under 6 degrees, hands under 4 cm;
// and every 10 s a census: changes a person-minute, clip changes a person-second, spikes, the fastest
// joint, re-sits. Only this file and the hook in npc_pose; nothing here changes what is shown.
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "anim/character_animator.h"
#include "engine/log.h"
#include "npc/npc.h"

namespace vibe::npc_anim_log {

constexpr float kSpinMax = 14.0f;       // rad/s: faster than any limb of somebody who is not running turns
constexpr float kHipsSlack = 2.2f;      // m/s over the person's own speed

struct Track {
    int pose = -1, act = -1, style = -1, mood = -1, clip = -2, layer = -2, lod = -1, seated = -1;
    glm::vec3 hips{0.0f};
    std::vector<glm::quat> rot;
    std::vector<glm::quat> mrot;         // (the same in the model's own frame: what the animator did, the body's turn left out)
    float yaw = 0.0f;                    // the model frame's heading
    double last_change = -1e9, up_at = -1e9, seen = -1e9;
    uint32_t mm_switches = 0;            // the animator's motion-matching switches so far
    glm::vec3 up_aim{0.0f};
    std::string recent;                  // what changed in the last 0.3 s
    double still_from = -1.0;            // HOW ALIVE: the stretch being measured began here
    std::string still_clip;
    glm::vec3 lo[4]{}, hi[4]{};          // (hips, head's forward, left hand, right hand)
    glm::vec3 foot[2]{};
    glm::vec3 toe[2]{};                  // HOW FAR THEIR FEET SLIDE: where they were; how many frames in a row
    int walked = 0;
    bool stepped = false;
};

struct Census {
    double person_s = 0.0, matched_s = 0.0;
    long mm_switches = 0;                // motion-matching jumps (walking and standing without a clip)
    long changes = 0, clip_changes = 0, spikes = 0, resits = 0, sit_downs = 0;
    float worst_spin = 0.0f; std::string worst_what;
};

struct Slide { double s = 0.0, slip = 0.0, bad = 0.0, went = 0.0, told = 0.0; };      // s; m; s over 0.35 m/s; m the hips went; m by the speed the animation has
struct Alive { int n = 0, statues = 0, steps = 0; double hips = 0.0, head = 0.0, hand = 0.0; };

inline bool on() { static const bool b = std::getenv("VIBE_LOG_NPC_ANIM") != nullptr; return b; }

struct Log {
    std::unordered_map<uint32_t, Track> tracks;
    Census c;
    double next_census = 10.0, next_alive = 20.0;
    std::map<std::string, Alive> alive;
    std::map<std::string, Slide> slide;
    double next_slide = 5.0;

    // One body after it was posed. `dt`: the time this pose covers (a skipped frame's included).
    void body(uint32_t id, const npc::View& v, const anim::CharacterAnimationInput& in, const glm::mat4& model,
              const anim::CharacterAnimator& an, double now, float dt) {
        Track& t = tracks[id];
        const bool fresh = now - t.seen > 0.5;          // (not posed for a while: its old numbers say nothing)
        t.seen = now;
        const auto& rt = *an.set().runtime;
        auto clip_name = [&](int clip) { return clip >= 0 && clip < rt.num_clips() ? rt.clip(anim::ClipId(clip)).name.c_str() : (clip == -1 ? "-" : "?"); };
        const int clip = in.action_clip, layer = in.layer_clip, seated = in.seated ? 1 : 0;
        const int mood = int(v.mood), pose = int(v.pose), act = int(v.act), style = int(v.style);
        char line[768];
        std::string what;
        auto change = [&](const char* nm, int from, int to, const char* a = nullptr, const char* b = nullptr) {
            if (fresh || from == to) return;
            char buf[160];
            if (a) std::snprintf(buf, sizeof buf, " %s %s->%s", nm, a, b);
            else std::snprintf(buf, sizeof buf, " %s %d->%d", nm, from, to);
            what += buf;
        };
        change("pose", t.pose, pose); change("act", t.act, act); change("style", t.style, style); change("mood", t.mood, mood);
        if (!fresh && t.clip != clip) { std::string a = clip_name(t.clip), b = clip_name(clip); change("clip", t.clip, clip, a.c_str(), b.c_str()); if (act == 0 && t.act == act) ++c.clip_changes; }
        if (!fresh && t.layer != layer) { std::string a = clip_name(t.layer), b = clip_name(layer); change("layer", t.layer, layer, a.c_str(), b.c_str()); }
        change("seated", t.seated, seated); change("lod", t.lod, in.lod);
        if (!what.empty()) {
            ++c.changes;
            log::infof("[npc-anim] %.2f person %u%s", now, id, what.c_str());
            if (now - t.last_change > 0.3) t.recent.clear();
            t.recent += what; t.last_change = now;
        } else if (now - t.last_change > 0.3) t.recent.clear();
        // re-sits
        if (!fresh && act != t.act && v.act == npc::Act::SitDown) {
            ++c.sit_downs;
            if (now - t.up_at < 20.0 && glm::distance(v.aim, t.up_aim) < 0.5f) {
                ++c.resits;
                log::infof("[npc-anim] %.2f person %u RE-SIT: sits down again %.1f s after it began to get up from the same seat", now, id, now - t.up_at);
            }
        }
        if (!fresh && act != t.act && v.act == npc::Act::StandUp) { t.up_at = now; t.up_aim = v.aim; }
        // the world motion of the body's joints
        const anim::Rig& rig = rt.rig();
        const auto& M = an.model();
        const glm::mat3 R0(model);
        const int roles = int(anim::Role::Count);
        if (int(t.rot.size()) != roles) { t.rot.assign(size_t(roles), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); }
        const int hj = rig[anim::Role::Hips];
        const glm::vec3 hips = hj >= 0 && size_t(hj) < M.size() ? glm::vec3(model * M[size_t(hj)][3]) : glm::vec3(model[3]);
        float spin = 0.0f; int spin_j = -1;
        std::vector<glm::quat> rot(static_cast<size_t>(roles), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        std::vector<glm::quat> mrot(static_cast<size_t>(roles), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        if (t.mrot.size() != size_t(roles)) t.mrot.assign(size_t(roles), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        const float yaw = std::atan2(model[2][0], model[2][2]);
        for (int r = 1; r < roles; ++r) {
            const int j = rig[anim::Role(r)];
            if (j < 0 || size_t(j) >= M.size()) continue;
            glm::mat3 W = R0 * glm::mat3(M[size_t(j)]);
            for (int k = 0; k < 3; ++k) W[k] = glm::normalize(W[k]);
            rot[size_t(r)] = glm::quat_cast(W);
            { glm::mat3 Mj(M[size_t(j)]); for (int k = 0; k < 3; ++k) Mj[k] = glm::normalize(Mj[k]); mrot[size_t(r)] = glm::quat_cast(Mj); }
            if (!fresh && t.lod >= 0 && t.lod < 3 && in.lod < 3 && dt > 1e-4f) {
                const glm::quat d = rot[size_t(r)] * glm::inverse(t.rot[size_t(r)]);
                const float ang = 2.0f * std::acos(std::min(std::abs(d.w), 1.0f));
                const float w = ang / dt;
                if (w > spin) { spin = w; spin_j = r; }
            }
        }
        const float hv = (!fresh && t.lod >= 0 && t.lod < 3 && dt > 1e-4f) ? glm::length(hips - t.hips) / dt : 0.0f;
        const bool running = v.pose == npc::Pose::Run;
        if (!running && (spin > kSpinMax || hv > std::abs(v.speed) + kHipsSlack)) {
            ++c.spikes;
            // (round 4, 2026-12-03: how much of it is the joint in the model's own frame, and how fast the frame itself turns)
            float own = 0.0f, turn = 0.0f;
            if (spin_j > 0 && dt > 1e-4f) {
                const glm::quat d = mrot[size_t(spin_j)] * glm::inverse(t.mrot[size_t(spin_j)]);
                own = 2.0f * std::acos(std::min(std::abs(d.w), 1.0f)) / dt;
                turn = std::abs(std::remainder(yaw - t.yaw, 6.2831853f)) / dt;
            }
            char extra[96];
            std::snprintf(extra, sizeof extra, " (own %.1f, the frame turns %.1f rad/s)", double(own), double(turn));
            std::snprintf(line, sizeof line, "[npc-anim] %.2f person %u SPIKE: %s %.1f rad/s%s, hips %.2f m/s (walks %.2f); pose %d act %d (%.2f s) clip %s lod %d seated %d; hands held %u (%.2f / %.2f), on a counter %.2f / %.2f, right grip (%.2f %.2f %.2f); changed:%s",
                          now, id, spin_j > 0 ? anim::role_name(anim::Role(spin_j)) : "-", double(spin), extra, double(hv), double(v.speed), pose, act, double(v.act_t),
                          clip_name(clip), in.lod, seated, unsigned(in.hold_hands), double(an.hold_weight(0)), double(an.hold_weight(1)), double(an.rest_weight(0)), double(an.rest_weight(1)),
                          double(in.hold_grip[1].x), double(in.hold_grip[1].y), double(in.hold_grip[1].z), t.recent.empty() ? " nothing" : t.recent.c_str());
            log::infof("%s", line);
        }
        if (!running && spin > c.worst_spin) {
            c.worst_spin = spin;
            std::snprintf(line, sizeof line, "%s of person %u (clip %s, changed:%s)", spin_j > 0 ? anim::role_name(anim::Role(spin_j)) : "-", id, clip_name(clip), t.recent.empty() ? " nothing" : t.recent.c_str());
            c.worst_what = line;
        }
        {   // motion matching: its jumps while it has the body (no clip, not seated)
            const uint32_t sw = an.debug().switches;
            if (!fresh && clip < 0 && !in.seated && in.lod < 3) { c.mm_switches += long(sw - t.mm_switches); c.matched_s += double(dt); }
            t.mm_switches = sw;
        }
        {   // how far the feet of a walker slide
            const auto at = [&](anim::Role r) { const int j = rig[r]; return j >= 0 && size_t(j) < M.size() ? glm::vec3(model * M[size_t(j)][3]) : hips; };
            const glm::vec3 f[2] = { at(anim::Role::LeftToe), at(anim::Role::RightToe) };
            const bool walks = !fresh && v.pose == npc::Pose::Walk && v.act == npc::Act::None && in.lod < 2 && dt > 1e-4f && dt < 0.1f && std::abs(v.speed) > 0.3f;
            t.walked = walks ? t.walked + 1 : 0;
            if (t.walked > 20) {
                const auto over = [&](glm::vec3 a, glm::vec3 b) { return double(glm::length(glm::vec2(a.x - b.x, a.z - b.z))); };
                const int low = f[0].y < f[1].y ? 0 : 1; const double d = over(f[low], t.toe[low]);
                const uint32_t cast = (v.cast ? v.cast - 1u : 0u) >> 8;
                Slide& q = slide[std::string(cast >= 640 && cast < 648 ? "charter " : "others  ") + (std::abs(v.speed) < 0.9f ? "under 0.9 m/s" : std::abs(v.speed) < 1.25f ? "0.9 - 1.25" : "over 1.25")];
                q.s += double(dt); q.slip += d; q.bad += d / double(dt) > 0.35 ? double(dt) : 0.0; q.went += over(hips, t.hips); q.told += double(std::abs(v.speed) * dt);
            }
            for (int i = 0; i < 2; ++i) t.toe[i] = f[i];
            if (now >= next_slide) {
                next_slide = now + 5.0;
                for (const auto& [k, q] : slide) if (q.s > 0.5)
                    log::infof("[npc-slide] at %.0f s: %-22s %6.1f s walked at %.2f m/s (told %.2f), the standing foot slides %.3f m/s, over 0.35 for %.0f%% of the time", now, k.c_str(), q.s, q.went / q.s, q.told / q.s, q.slip / q.s, 100.0 * q.bad / q.s);
            }
        }
        {   // how alive somebody is who stays where he is
            const auto at = [&](anim::Role r) { const int j = rig[r]; return j >= 0 && size_t(j) < M.size() ? glm::vec3(model * M[size_t(j)][3]) : hips; };
            const int hd = rig[anim::Role::Head];
            const glm::vec3 look = hd >= 0 && size_t(hd) < M.size() ? glm::normalize(R0 * -glm::vec3(M[size_t(hd)][2])) : glm::vec3(0.0f);
            const glm::vec3 p[4] = { hips, look, at(anim::Role::LeftHand), at(anim::Role::RightHand) };
            const glm::vec3 f[2] = { at(anim::Role::LeftFoot), at(anim::Role::RightFoot) };
            const bool stays = std::abs(v.speed) < 0.05f && v.act == npc::Act::None && (v.pose == npc::Pose::Stand || v.pose == npc::Pose::Sit || v.pose == npc::Pose::Work) && in.lod < 2;
            const std::string key = std::string(v.pose == npc::Pose::Stand ? "stand " : v.pose == npc::Pose::Sit ? "sit " : "work ") + std::to_string(style) + " " + clip_name(clip);
            if (!stays || fresh) t.still_from = -1.0;
            else if (t.still_from < 0.0 || key != t.still_clip) {
                t.still_from = now; t.still_clip = key; t.stepped = false;
                for (int i = 0; i < 4; ++i) t.lo[i] = t.hi[i] = p[i];
                for (int i = 0; i < 2; ++i) t.foot[i] = f[i];
            } else {
                for (int i = 0; i < 4; ++i) { t.lo[i] = glm::min(t.lo[i], p[i]); t.hi[i] = glm::max(t.hi[i], p[i]); }
                for (int i = 0; i < 2; ++i) t.stepped |= glm::length(glm::vec2(f[i].x - t.foot[i].x, f[i].z - t.foot[i].z)) > 0.05f;
                if (now - t.still_from >= 5.0) {
                    const auto span = [&](int i) { return double(glm::length(t.hi[i] - t.lo[i])); };
                    Alive& a = alive[key];
                    const double h = 100.0 * span(0), l = 57.3 * span(1), g = 100.0 * std::max(span(2), span(3));
                    ++a.n; a.hips += h; a.head += l; a.hand += g; a.steps += t.stepped; a.statues += h < 1.5 && l < 6.0 && g < 4.0;
                    t.still_from = -1.0;
                }
            }
            if (now >= next_alive) {
                next_alive = now + 10.0;
                int n = 0, s = 0;
                for (const auto& [k, a] : alive) { n += a.n; s += a.statues; }
                log::infof("[npc-alive] at %.0f s: %d stretches of 5 s, %.0f%% statues", now, n, 100.0 * s / std::max(n, 1));
                for (const auto& [k, a] : alive)
                    log::infof("[npc-alive]   %-34s %4d x  hips %5.1f cm  head %5.1f deg  hand %5.1f cm  steps %3.0f%%  statues %3.0f%%", k.c_str(), a.n, a.hips / a.n, a.head / a.n, a.hand / a.n, 100.0 * a.steps / a.n, 100.0 * a.statues / a.n);
            }
        }
        t.rot.swap(rot); t.hips = hips;
        t.mrot.swap(mrot); t.yaw = yaw;
        t.pose = pose; t.act = act; t.style = style; t.mood = mood; t.clip = clip; t.layer = layer; t.seated = seated; t.lod = in.lod;
        c.person_s += double(dt);
        if (now >= next_census) {
            next_census = now + 10.0;
            const double pm = std::max(c.person_s / 60.0, 1e-6);
            log::infof("[npc-anim] census at %.0f s: %.1f person-minutes posed, %.2f changes a person-minute, %.3f clip changes a person-second, %ld spikes (%.2f a person-minute), %ld sit-downs, %ld re-sits; motion matching %.2f jumps a second (%.1f s matched); fastest joint %.1f rad/s: %s",
                       now, pm, double(c.changes) / pm, double(c.clip_changes) / std::max(c.person_s, 1e-6), c.spikes, double(c.spikes) / pm, c.sit_downs, c.resits,
                       double(c.mm_switches) / std::max(c.matched_s, 1e-6), c.matched_s, double(c.worst_spin), c.worst_what.c_str());
        }
    }
};

inline Log& get() { static Log l; return l; }

}  // namespace vibe::npc_anim_log
