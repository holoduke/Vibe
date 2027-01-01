// HOW THE ARMS AND HANDS OF PEOPLE ON FOOT HANG AND SWING (docs/animation/hands.md "The arms of who walks and runs"). 2026-12-31, the owner: "continue working on
// animations in general. Hand and arm positions, fingers ... For walking people. Running people". Everybody's walk (the matcher's plain one, npc/walk_ways.h, the
// styles of anim/walk_style.h) and run, as the crowd plays them, measured in the trunk's own frame. VIBE_TEST_ARMS=1 prints the table.
#include <catch2/catch_test_macros.hpp>

#include "anim/arm_swivel.h"
#include "anim/character_animator.h"
#include "anim/free_arm.h"
#include "anim/pedestrian_motion.h"
#include "anim/person_style.h"
#include "anim/seat_rest.h"
#include "fixtures.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {

struct Range { float lo = 1e9f, hi = -1e9f, sum = 0.0f; int n = 0; void add(float v) { lo = std::min(lo, v); hi = std::max(hi, v); sum += v; ++n; } float mean() const { return n ? sum / float(n) : 0.0f; } };
// (degrees and centimetres; [0] left, [1] right)
struct Arms {
    Range fore[2], out[2], beside[2], elbow[2], wrist[2], flex[2], inward[2], behind[2], thigh[2], across[2], ahead[2], height[2], curl[2][4], thumb[2];
    Range chin, back;      // the face over the level (+ up); the trunk from the hips to the neck, + leaning forward
};

void measure(const AnimationSet& set, std::span<const glm::mat4> m, Arms& r) {
    const Rig& rig = set.runtime->rig();
    const auto at = [&](Role j) { return glm::vec3(m[size_t(rig[j])][3]); };
    const glm::vec3 up = glm::normalize(at(Role::Neck) - at(Role::Hips)), ls = at(Role::LeftArm), rs = at(Role::RightArm);
    glm::vec3 side = rs - ls; side = glm::normalize(side - up * glm::dot(side, up)); const glm::vec3 ahead = glm::cross(up, side);
    const float D = 57.29578f;
    { const glm::vec3 face = glm::normalize(glm::mat3(m[size_t(rig[Role::Head])]) * glm::vec3(0.0f, 0.0f, -1.0f)); r.chin.add(D * std::asin(std::clamp(face.y, -1.0f, 1.0f))); r.back.add(D * std::atan2(-up.z, up.y)); }
    for (int h = 0; h < 2; ++h) {
        const float s = h ? 1.0f : -1.0f; const AnimationSet::Hand& H = set.hand[h];
        const glm::vec3 sh = h ? rs : ls, el = at(h ? Role::RightForeArm : Role::LeftForeArm), wr = at(h ? Role::RightHand : Role::LeftHand);
        const glm::mat3 R(m[size_t(rig[h ? Role::RightHand : Role::LeftHand])]);
        const glm::vec3 u = glm::normalize(el - sh), f = glm::normalize(wr - el), n = glm::normalize(R * H.n0), a = glm::normalize(R * H.a0), kn(m[size_t(H.finger[1][0])][3]);
        r.fore[h].add(D * std::atan2(glm::dot(u, ahead), -glm::dot(u, up))); r.out[h].add(D * std::asin(std::clamp(s * glm::dot(u, side), -1.0f, 1.0f)));
        { const freearm::Trunk t{ up, side, at(Role::Hips) }; const freearm::Arm q{ sh, el, wr, glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0), glm::quat_cast(R) }; r.beside[h].add(freearm::look(q, t, s, H.n0, H.a0).elbow_out); }
        r.elbow[h].add(D * std::acos(std::clamp(glm::dot(u, f), -1.0f, 1.0f)));
        r.wrist[h].add(swivel::wrist_bend_deg(el, wr, kn)); r.flex[h].add(D * std::asin(std::clamp(glm::dot(glm::normalize(kn - wr), n) - glm::dot(f, n), -1.0f, 1.0f)));      // (+ bent to the palm)
        // (which way the palm looks, seen along the forearm: 0 to the body, + turned back)
        const glm::vec3 in = -s * side; const glm::vec3 pn = glm::normalize(n - f * glm::dot(n, f)), pi = glm::normalize(in - f * glm::dot(in, f)); const glm::vec3 pb = glm::cross(f, pi) * (h ? 1.0f : -1.0f);
        r.inward[h].add(D * std::atan2(glm::dot(pn, pb), glm::dot(pn, pi)));
        const glm::vec3 mid = wr + a * 0.08f, hip = at(h ? Role::RightUpLeg : Role::LeftUpLeg), kne = at(h ? Role::RightLeg : Role::LeftLeg), d = kne - hip;
        r.thigh[h].add(100.0f * glm::length(mid - hip - d * std::clamp(glm::dot(mid - hip, d) / glm::dot(d, d), 0.0f, 1.0f)));
        r.across[h].add(100.0f * s * glm::dot(mid - at(Role::Hips), side)); r.ahead[h].add(100.0f * glm::dot(mid - at(Role::Hips), ahead)); r.height[h].add(100.0f * glm::dot(wr - at(Role::Hips), up));
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 last = glm::normalize(glm::mat3(m[size_t(H.finger[k][2])]) * H.tip[k]); r.curl[h][k].add(D * std::acos(std::clamp(glm::dot(last, a), -1.0f, 1.0f)));
        }
    }
}

struct Case { std::string name; const char* clip; float speed; WalkStyle style; uint32_t who; };

Arms walk(const AnimationSet& set, const Case& c) {
    const IAnimationRuntime& rt = *set.runtime; Arms r; CharacterAnimator a(set); a.tuning.balance_walk = true;
    CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.held = HeldItem::None; in.aiming = false; in.variation = c.who; in.individuality = 1.0f; in.fidget_arms = 3; in.grounded = true;
    in.ground_height = [](void*, float, float) { return 0.0f; }; in.aim_pitch = pedestrian_pitch(c.speed, 0.26f); in.walk_style = c.style; in.pedestrian_motion = true;
    in.velocity = in.desired_velocity = glm::vec3(0.0f, 0.0f, -c.speed);
    const ClipId clip = c.clip ? rt.find_clip(c.clip) : kNoClip;
    if (clip != kNoClip) { in.action_clip = clip; in.action_in_place = in.life_on_clip = true; in.walk_rate = 1.0f; }
    for (int i = 0; i < 60 * 9; ++i) {
        in.position += in.velocity * in.dt; if (clip != kNoClip) in.action_time = std::fmod(float(i) * in.dt, rt.clip(clip).duration);
        a.update(in); if (i >= 120) measure(set, a.model(), r);
    }
    return r;
}

// Somebody who stands and waits, talks or listens (npc/stand_life.h), as the crowd plays the clip.
Arms stand(const AnimationSet& set, const char* name, uint32_t who) {
    const IAnimationRuntime& rt = *set.runtime; Arms r; const ClipId clip = rt.find_clip(name); if (clip == kNoClip) return r;
    CharacterAnimator a(set); CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.held = HeldItem::None; in.aiming = false; in.variation = who; in.individuality = 1.0f; in.fidget_arms = 3; in.fidgets = 0.0f; in.grounded = true;
    in.ground_height = [](void*, float, float) { return 0.0f; }; in.action_clip = clip; in.action_in_place = in.life_on_clip = true;
    const float dur = rt.clip(clip).duration; const int n = std::min(int(60.0f * dur), 60 * 24);
    for (int i = 0; i < n; ++i) { in.action_time = std::fmod(float(i) * in.dt, dur); a.update(in); if (i >= 60) measure(set, a.model(), r); }
    return r;
}

const AnimationSet* crowd() {
    static AnimationSet set; static int ok = -1;
    if (ok < 0) { const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why; ok = set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str()) ? 1 : 0; if (!ok) WARN("the clips are not loaded: " << why); }
    return ok ? &set : nullptr;
}

}  // namespace

TEST_CASE("real asset: the arms of people who walk and run hang and swing as a person's do", "[anim][animator][asset][freearms]") {
    const AnimationSet* set = crowd(); if (!set) return;
    std::vector<Case> cases;
    for (const char* w : { "brisk", "light", "easy", "wide", "tired", "behind", "pockets", "pocket", "phone", "text" }) cases.push_back({ w, nullptr, 1.2f, WalkStyle::Natural, 7919u * 41u });
    static std::vector<std::string> names; names.clear(); for (const Case& c : cases) names.push_back("kimodo_walk_" + c.name);
    for (size_t i = 0; i < cases.size(); ++i) cases[i].clip = names[i].c_str();
    const std::pair<const char*, WalkStyle> styles[] = { { "natural", WalkStyle::Natural }, { "stroll", WalkStyle::Stroll }, { "purposeful", WalkStyle::Purposeful }, { "compact", WalkStyle::Compact }, { "loose", WalkStyle::Loose } };
    for (const auto& s : styles) for (float v : { 1.0f, 1.35f }) cases.push_back({ std::string("plain ") + s.first + (v < 1.2f ? " slow" : ""), nullptr, v, s.second, 7919u * 57u });
    for (float v : { 2.2f, 3.0f, 4.0f, 5.2f, 6.5f }) for (uint32_t who : { 57u, 58u }) { char b[48]; std::snprintf(b, sizeof b, "run %.1f who %u", double(v), who); cases.push_back({ b, nullptr, v, WalkStyle::Natural, 7919u * who }); }
    const bool say = std::getenv("VIBE_TEST_ARMS") != nullptr;
    if (say) for (int h = 0; h < 2; ++h) for (int k = 0; k < 4; ++k) { const AnimationSet::Hand& H = set->hand[h]; std::printf("%s finger %d at rest %.0f degrees off the hand's line\n", h ? "right" : "left", k, double(57.29578f * std::acos(std::clamp(glm::dot(glm::normalize(H.tip[k]), H.a0), -1.0f, 1.0f)))); }
    if (say) std::printf("%-22s %-1s %-17s %-11s %-13s %-13s %-9s %-12s %-15s %-9s %-11s %-13s %-13s %s\n", "", "", "upper arm fore", "out", "elbow round", "elbow", "wrist", "to palm", "palm (- back)", "off thigh", "out from mid", "hand ahead", "hand height", "fingers (first..little)");
    for (const Case& c : cases) {
        const Arms r = walk(*set, c);
        if (say) for (int h = 0; h < 2; ++h)
            std::printf("%-22s %c %4.0f %4.0f %4.0f   %3.0f %3.0f   %4.0f %4.0f %4.0f   %3.0f %3.0f %3.0f   %3.0f %3.0f   %4.0f %4.0f   %4.0f %4.0f %4.0f   %3.0f %3.0f   %3.0f %3.0f   %4.0f %4.0f   %4.0f %4.0f   %3.0f %3.0f %3.0f %3.0f\n", h ? "" : c.name.c_str(), h ? 'R' : 'L',
                        double(r.fore[h].lo), double(r.fore[h].mean()), double(r.fore[h].hi), double(r.out[h].lo), double(r.out[h].hi), double(r.beside[h].lo), double(r.beside[h].mean()), double(r.beside[h].hi), double(r.elbow[h].lo), double(r.elbow[h].mean()), double(r.elbow[h].hi), double(r.wrist[h].mean()), double(r.wrist[h].hi),
                        double(r.flex[h].lo), double(r.flex[h].hi), double(r.inward[h].lo), double(r.inward[h].mean()), double(r.inward[h].hi), double(r.thigh[h].lo), double(r.thigh[h].hi), double(r.across[h].lo), double(r.across[h].hi), double(r.ahead[h].lo), double(r.ahead[h].hi), double(r.height[h].lo), double(r.height[h].hi),
                        double(r.curl[h][0].mean()), double(r.curl[h][1].mean()), double(r.curl[h][2].mean()), double(r.curl[h][3].mean()));
        if (say) std::printf("%-22s   chin %4.0f %4.0f %4.0f   trunk forward %4.0f %4.0f %4.0f\n", "", double(r.chin.lo), double(r.chin.mean()), double(r.chin.hi), double(r.back.lo), double(r.back.mean()), double(r.back.hi));
        // THE LIMITS (what they were before free_arm.h: a walker's elbow up to 58 degrees round to the side, palms turned 39 to the front, an upper arm 44 up in front, chins 28
        // over the level, runners' fingers rolled in 170). An arm that does something else - behind the back, at a phone - is not held to them.
        const bool runs = c.speed > 1.9f; CAPTURE(c.name); CHECK(r.chin.hi < 15.0f + (runs ? 8.0f : 0.0f));
        for (int h = 0; h < 2; ++h) {
            if (c.name == "behind" || (h == 1 && (c.name == "phone" || c.name == "text"))) continue;
            CAPTURE(h); CHECK(r.fore[h].n > 400);
            CHECK(r.out[h].hi < (runs ? 34.0f : 24.0f)); CHECK(r.beside[h].hi < 41.0f); CHECK(r.wrist[h].hi < 24.0f); CHECK(r.inward[h].hi < (runs ? 26.0f : 13.0f)); CHECK(r.thigh[h].lo > 11.5f);
            if (!runs) { CHECK(r.fore[h].hi < 33.0f); CHECK(r.fore[h].lo > -36.0f); CHECK(r.elbow[h].hi < 60.0f); }
            for (int k = 0; k < 4; ++k) CHECK(r.curl[h][k].mean() < (runs ? 142.0f : 126.0f));
        }
    }
}

TEST_CASE("real asset: the arms and hands of people who stand, talk and listen", "[anim][animator][asset][standarms]") {
    const AnimationSet* set = crowd(); if (!set) return;
    const bool say = std::getenv("VIBE_TEST_ARMS") != nullptr; int found = 0;
    for (const char* c : { "wait_a", "wait_b", "wait_c", "wait_d", "wait_e", "wait_f", "wait_g", "wait_h", "talk_a", "talk_b", "talk_c", "talk_d", "talk_e", "talk_f", "listen_a", "listen_b", "listen_c", "listen_laugh", "habit_neck" }) {
        const std::string name = std::string("kimodo_live_") + c; const Arms r = stand(*set, name.c_str(), 7919u * 41u); if (r.fore[0].n == 0) continue; ++found;
        if (say) for (int h = 0; h < 2; ++h)
            std::printf("%-14s %c fore %4.0f %4.0f %4.0f  out %3.0f %3.0f  round %4.0f %4.0f %4.0f  elbow %3.0f %3.0f %3.0f  wrist %3.0f %3.0f %3.0f  flex %4.0f %4.0f  palm %4.0f %4.0f %4.0f  thigh %3.0f  height %4.0f %4.0f  curl %3.0f %3.0f %3.0f %3.0f  chin %3.0f %3.0f\n", h ? "" : c, h ? 'R' : 'L',
                double(r.fore[h].lo), double(r.fore[h].mean()), double(r.fore[h].hi), double(r.out[h].lo), double(r.out[h].hi), double(r.beside[h].lo), double(r.beside[h].mean()), double(r.beside[h].hi), double(r.elbow[h].lo), double(r.elbow[h].mean()), double(r.elbow[h].hi),
                double(r.wrist[h].lo), double(r.wrist[h].mean()), double(r.wrist[h].hi), double(r.flex[h].lo), double(r.flex[h].hi), double(r.inward[h].lo), double(r.inward[h].mean()), double(r.inward[h].hi), double(r.thigh[h].lo), double(r.height[h].lo), double(r.height[h].hi),
                double(r.curl[h][0].mean()), double(r.curl[h][1].mean()), double(r.curl[h][2].mean()), double(r.curl[h][3].mean()), double(r.chin.lo), double(r.chin.hi));
        // (they were fine as they are, 2026-12-31: held so)
        CAPTURE(name); CHECK(r.chin.hi < 20.0f); for (int h = 0; h < 2; ++h) { CHECK(r.wrist[h].hi < 42.0f); CHECK(r.out[h].hi < 40.0f); }
    }
    CHECK(found > 10);
}

// HOW FAR BACK A SEATED PERSON'S TRUNK GOES (anim/seat_rest.h; docs/animation/hands.md "Against the back of a seat"). 2026-12-31: a diner's guest "sat back"
// right through the back of the booth. Every way of sitting (npc/seat_life.h) with what may lie over it, as the crowd plays them, on a seat of each kind.
// VIBE_TEST_SEAT=1 prints the table: cm behind the hips' joint (least, most), and how deep the body's own back is in what is behind it.
TEST_CASE("real asset: the trunk of people on a seat rests against its back, never in it", "[anim][animator][asset][seatlean]") {
    const AnimationSet* set = crowd(); if (!set) return;
    const IAnimationRuntime& rt = *set->runtime; const Rig& rig = rt.rig(); const bool say = std::getenv("VIBE_TEST_SEAT") != nullptr;
    // (as the clips are; a diner's booth, straight up 12 cm behind the seat's point; a chair; a stool or a bench without a back)
    const seatrest::Back backs[4] = { { -1.0f, 0.0f }, { 0.12f, 0.0f }, { 0.20f, 0.17f }, { seatrest::kNoBack, 0.0f } };
    const char* legs_all[] = { "kimodo_seat_back", "kimodo_seat_cross", "table_eat", "table_drink", "table_talk", "table_idle" };
    const char* over_all[] = { "", "kimodo_seat_back", "kimodo_seat_lap", "kimodo_seat_arms", "kimodo_live_talk_a", "kimodo_live_listen_a", "kimodo_live_listen_b", "kimodo_live_listen_laugh" };
    const Role R[3] = { Role::Spine, Role::Spine2, Role::Neck }; const float F[3] = { seatrest::kLow, seatrest::kChest, seatrest::kNeck };
    for (const seatrest::Back& b : backs) for (const char* legs : legs_all) for (const char* top : over_all) {
        const ClipId clip = rt.find_clip(legs), lay = *top ? rt.find_clip(top) : kNoClip;
        if (clip == kNoClip || (*top && (lay == kNoClip || std::string(legs).rfind("kimodo", 0) != 0))) continue;
        CharacterAnimator a(*set); CharacterAnimationInput in; in.dt = 1.0f / 30.0f; in.held = HeldItem::None; in.variation = 7919u; in.individuality = 1.0f; in.grounded = true; in.fidgets = 0.0f;
        in.ground_height = [](void*, float, float) { return 0.0f; }; in.action_clip = clip; in.action_warp = true; in.action_warp_full = true; in.action_hips = glm::vec3(0.0f, 0.55f, 0.0f); in.life_on_clip = true;
        in.back_rest_at = b.at; in.back_rest_lean = b.lean;
        if (lay != kNoClip) { in.layer_clip = lay; in.layer_mask = LayerMask::UpperBody; in.layer_weight = 1.0f; }
        Range back[3], deep[3], face, step, wrist[2]; glm::vec3 was(0.0f); const float dur = rt.clip(clip).duration;
        for (int i = 0; i < 30 * 12; ++i) {
            in.action_time = std::fmod(float(i) * in.dt, dur); a.update(in); if (i < 45) continue;
            const auto m = a.model(); const auto at = [&](Role r) { return glm::vec3(m[size_t(rig[r])][3]); }; const glm::vec3 h = at(Role::Hips);
            const seatrest::Back q{ std::max(b.at, seatrest::kHipsDeep), b.lean };      // (npc_world.cpp brings the hips forward)
            for (int k = 0; k < 3; ++k) { const glm::vec3 p = at(R[k]) - h; back[k].add(100.0f * p.z); deep[k].add(100.0f * (p.z + F[k] - seatrest::surface(q, p.y + seatrest::kHipsOver))); }
            face.add(57.3f * std::asin(std::clamp(-m[size_t(rig[Role::Head])][2].y, -1.0f, 1.0f)));
            if (i > 45) step.add(100.0f * glm::length(at(Role::Neck) - h - was));
            was = at(Role::Neck) - h;
            for (int s = 0; s < 2; ++s) { const auto& H = set->hand[s]; wrist[s].add(swivel::wrist_bend_deg(at(s ? Role::RightForeArm : Role::LeftForeArm), at(s ? Role::RightHand : Role::LeftHand), glm::vec3(m[size_t(H.finger[1][0])][3]))); }
        }
        if (say) std::printf("%5.2f %-17s %-24s spine %3.0f %3.0f  chest %3.0f %3.0f  neck %3.0f %3.0f  deep %5.1f %5.1f %5.1f  face %3.0f %3.0f %3.0f  step %4.1f  wrists %3.0f %3.0f\n", double(b.at), legs, top, double(back[0].lo), double(back[0].hi),
            double(back[1].lo), double(back[1].hi), double(back[2].lo), double(back[2].hi), double(deep[0].hi), double(deep[1].hi), double(deep[2].hi), double(face.lo), double(face.mean()), double(face.hi), double(step.hi), double(wrist[0].hi), double(wrist[1].hi));
        if (b.at < 0.0f) continue;
        CAPTURE(legs, top, b.at); CHECK(deep[0].hi < 3.0f); CHECK(deep[1].hi < 1.5f); CHECK(deep[2].hi < 1.5f); if (*legs == 'k') CHECK(back[2].lo > -8.0f);      // (... and nobody bows over the table for it)
        CHECK(step.hi < 4.0f);
    }
}

// HANDS THAT HANG STILL IN THE AIR (2027-01-01, the owner: "look at those hands and fingers. Look like zombies", "can't we have proper ones for everything"). Every clip of the crowd,
// ten times a second: a hand held up that does not move and lies on nothing - not the trunk, a thigh, the other arm, the head. VIBE_TEST_AIR=1 prints them, the worst first: what is left
// after the work, the wheel and the table is what to make again.
TEST_CASE("the clips whose hands hang in the air, or are at the head and do not touch it", "[.airhands]") {
    const AnimationSet* set = crowd(); if (!set || !std::getenv("VIBE_TEST_AIR")) return;
    const IAnimationRuntime& rt = *set->runtime; const Rig& rig = rt.rig(); const SkeletonDef& sk = rt.skeleton(); auto ctx = rt.create_context(1);
    std::vector<Transform> L(size_t(sk.size())); std::vector<glm::mat4> M(size_t(sk.size()));
    const auto seg = [](glm::vec3 p, glm::vec3 a, glm::vec3 b) { const glm::vec3 d = b - a; return glm::length(p - a - d * std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f)); };
    struct Row { std::string name; float air[2], head[2]; }; std::vector<Row> rows;
    const int knuckle[2] = { sk.find("LeftHandMiddle1"), sk.find("RightHandMiddle1") };
    for (int c = 0; c < rt.num_clips(); ++c) {
        const ClipInfo& ci = rt.clip(c); if (ci.duration < 0.8f) continue;
        Row r{ ci.name, { 0, 0 }, { 0, 0 } }; glm::vec3 was[2]{}; int n = 0;
        for (float t = 0.0f; t < ci.duration; t += 0.1f, ++n) {
            rt.sample(*ctx, 0, c, t, L); L[0] = Transform{}; rt.local_to_model(*ctx, L, M); const auto at = [&](Role j) { return glm::vec3(M[size_t(rig[j])][3]); };
            for (int k = 0; k < 2; ++k) {
                const glm::vec3 A = at(k ? Role::RightArm : Role::LeftArm), E = at(k ? Role::RightForeArm : Role::LeftForeArm), W = at(k ? Role::RightHand : Role::LeftHand), P = glm::mix(W, glm::vec3(M[size_t(knuckle[k])][3]), 0.72f);
                const glm::vec3 oE = at(k ? Role::LeftForeArm : Role::RightForeArm), oW = at(k ? Role::LeftHand : Role::RightHand), oA = at(k ? Role::LeftArm : Role::RightArm), oK(M[size_t(knuckle[1 - k])][3]), H = glm::vec3(M[size_t(rig[Role::Head])] * glm::vec4(0.0f, 0.08f, -0.01f, 1.0f));
                const float speed = n ? glm::length(P - was[k]) / 0.1f : 9.0f, bend = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(E - A), glm::normalize(W - E)), -1.0f, 1.0f))); was[k] = P;
                const float head = glm::length(P - H), trunk = seg(P, at(Role::Hips), at(Role::Neck)) - 0.14f, arm = std::min({ seg(P, oE, oW), seg(P, oA, oE), seg(P, oW, oK) }) - 0.045f,
                            thigh = std::min(seg(P, at(Role::LeftUpLeg), at(Role::LeftLeg)), seg(P, at(Role::RightUpLeg), at(Role::RightLeg))) - 0.085f;
                if (speed < 0.35f && head > 0.145f && head < 0.26f && W.y > A.y) r.head[k] += 1.0f;
                else if (speed < 0.14f && bend > 48.0f && head > 0.145f && trunk > 0.06f && arm > 0.06f && thigh > 0.06f) r.air[k] += 1.0f;
            }
        }
        for (int k = 0; k < 2; ++k) { r.air[k] *= 100.0f / float(std::max(n, 1)); r.head[k] *= 100.0f / float(std::max(n, 1)); }
        rows.push_back(r);
    }
    const auto worst = [](const Row& r) { return std::max({ r.air[0], r.air[1], r.head[0], r.head[1] }); };
    std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { return worst(a) > worst(b); });
    for (const Row& r : rows) if (worst(r) > 15.0f) std::printf("%-44s air %3.0f %3.0f  head %3.0f %3.0f\n", r.name.c_str(), double(r.air[0]), double(r.air[1]), double(r.head[0]), double(r.head[1]));
}
