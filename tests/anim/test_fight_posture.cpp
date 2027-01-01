// HOW A BODY WITH A GUN HOLDS ITSELF, against what people on film do (docs/systems/gameplay.md "Measured on real film"): the trunk's lean,
// the face, the hips' height - standing and aiming, walking, running and firing, sidestepping, going back; a pistol and a rifle.
#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "engine/body_drive.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <string>

using namespace vibe;
using namespace vibe::anim;

namespace {
struct Seen { float lean = 0.0f, lean_lo = 90.0f, lean_hi = -90.0f, face = 0.0f, face_hi = -90.0f, hips = 0.0f, hips_lo = 9.0f; int n = 0; };
struct Way { const char* name; bool aim, fire; glm::vec2 v; bool sprint; bool reload = false; };      // (v: right, ahead; m/s)
constexpr Way kWays[] = {
    { "stand, aiming", true, false, { 0, 0 }, false },      { "stand, firing", true, true, { 0, 0 }, false },
    { "walk, aiming", true, false, { 0, 2.0f }, false },    { "walk, firing", true, true, { 0, 2.0f }, false },
    { "run", false, false, { 0, 4.0f }, false },            { "run, firing", false, true, { 0, 4.0f }, false },
    { "sprint", false, false, { 0, 6.72f }, true },         { "sprint, firing", false, true, { 0, 6.72f }, false },
    { "right, firing", true, true, { 2.0f, 0 }, false },    { "left, firing", true, true, { -2.0f, 0 }, false },
    { "right, hip fire", false, true, { 3.0f, 0 }, false }, { "back, firing", true, true, { 0, -1.8f }, false },
    { "stand, reloading", false, false, { 0, 0 }, false, true }, { "walk, reloading", false, false, { 0, 2.0f }, false, true },
    { "run, reloading", false, false, { 0, 4.0f }, false, true }, { "sprint, reloading", false, false, { 0, 6.72f }, false, true },
};
Seen watch(const AnimationSet& set, const Way& w, bool pistol, bool player) {
    CharacterAnimator an(set);
    if (player) body_drive::tune_new(an, set.db);
    an.weapon = pistol ? pistol::def() : default_rifle();
    const auto& rig = set.runtime->rig();
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.held = HeldItem::Rifle;
    in.player_motion = player;
    in.sight_aim = true;
    in.head_look_aim = player; in.head_look_w = 1.0f;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.teleported = true;
    Seen s;
    for (int i = 0; i < 300; ++i) {
        const bool on = i >= 40;
        if (player) body_drive::tune_frame(an, w.aim);
        in.aiming = w.aim; in.has_aim_point = w.aim; in.aim_point = glm::vec3(0.0f, 1.5f, -25.0f);
        in.sprint_requested = on && w.sprint;
        const float up = on ? std::min(float(i - 40) / 24.0f, 1.0f) : 0.0f;
        in.velocity = glm::vec3(w.v.x, 0.0f, -w.v.y) * up;
        in.desired_velocity = on ? glm::vec3(w.v.x, 0.0f, -w.v.y) : glm::vec3(0.0f);
        in.position += in.velocity * in.dt;
        if (w.aim || (w.fire && i >= 90) || (w.reload && i >= 110)) in.head_look_w = std::max(0.0f, in.head_look_w - 0.12f);      // (the game: on the aim, and firing from the hip, the look lets go)
        if (w.fire && i >= 90 && i % 8 == 0) ++in.shot_seq;
        if (w.reload && i >= 110 && (i - 110) % 170 == 0) ++in.reload_seq;
        in.reloading = w.reload && i >= 110;
        an.update(in); in.teleported = false;
        if (i < 100) continue;
        const auto at = [&](Role r) { return glm::vec3(an.model()[size_t(rig[r])][3]); };
        const glm::vec3 hip = 0.5f * (at(Role::LeftUpLeg) + at(Role::RightUpLeg)), d = at(Role::Neck) - hip;
        const float leg = glm::distance(at(Role::LeftUpLeg), at(Role::LeftLeg)) + glm::distance(at(Role::LeftLeg), at(Role::LeftFoot));
        const float lean = std::atan2(-d.z, d.y) * 57.29578f;
        const glm::vec3 f = glm::normalize(glm::mat3(an.model()[size_t(rig[Role::Head])]) * glm::vec3(0.0f, 0.0f, -1.0f));
        const float face = std::asin(std::clamp(f.y, -1.0f, 1.0f)) * 57.29578f, h = (hip.y - 0.09f) / leg;
        s.lean += lean; s.lean_lo = std::min(s.lean_lo, lean); s.lean_hi = std::max(s.lean_hi, lean);
        s.face += face; s.face_hi = std::max(s.face_hi, face); s.hips += h; s.hips_lo = std::min(s.hips_lo, h); ++s.n;
    }
    s.lean /= float(s.n); s.face /= float(s.n); s.hips /= float(s.n);
    return s;
}
}  // namespace

TEST_CASE("with a gun he leans into it and looks along it, never back at the sky", "[posture][fight][asset]") {
    AnimationSet set; std::string why;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("the clips are not loaded (" << why << "): skipped"); return; }
    for (const bool player : { true, false })
        for (const bool pistol : { true, false })
            for (const Way& w : kWays) {
                const Seen s = watch(set, w, pistol, player);
                char line[200];
                std::snprintf(line, sizeof line, "%-7s %-7s %-16s lean %5.1f (%5.1f ..%5.1f)  face %5.1f (to %5.1f)  hips %.2f (from %.2f)", player ? "player" : "officer", pistol ? "pistol" : "rifle", w.name,
                              double(s.lean), double(s.lean_lo), double(s.lean_hi), double(s.face), double(s.face_hi), double(s.hips), double(s.hips_lo));
                std::printf("%s\n", line);
                INFO(line);
                CHECK(s.lean > (w.v.y > 3.0f ? 9.0f : w.reload ? 6.5f : 8.5f)); CHECK(s.lean < 26.0f);
                CHECK(s.face < 4.0f); CHECK(s.face_hi < 9.0f); CHECK(s.face > -34.0f);
            }
}
