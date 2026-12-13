// THE POSE OVER A FIXED SCRIPT, frame by frame (2026-12-13, agent "armsplit"): for refactors that must not change a pose.
// One script on the real asset - a rifle walked, aimed and swept, fired and reloaded, held in first person, a seat; the
// service pistol drawn from its holster, aimed, swept, put back, and held over an action clip - every joint's model matrix
// every frame. Run as it is it only checks that every pose is valid. With
//   VIBE_POSE_GOLDEN_WRITE=<file>  it writes them all (before a refactor),
//   VIBE_POSE_GOLDEN_READ=<file>   it compares them all with that file: no number more than 1e-6 apart.
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "fixtures.h"
#include "game/player.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {

bool load_golden_set(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}

CharacterAnimationInput base_input() {
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.grounded = true;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.held = HeldItem::Rifle;
    in.first_person = false;
    return in;
}

void aim_at(CharacterAnimationInput& in, float yaw, float pitch) {
    in.aiming = true;
    in.sight_aim = true;
    in.aim_yaw = yaw;
    in.aim_pitch = pitch;
    in.has_aim_point = true;
    in.aim_point = in.eye_local + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)) * 30.0f;
}

// The rifle's script: 9.5 s. Time t, frame i.
CharacterAnimationInput rifle_frame(float t, uint32_t& shots, uint32_t& reloads) {
    CharacterAnimationInput in = base_input();
    const float walk = t < 3.0f ? 1.8f : (t < 4.0f ? 0.6f : 0.0f);
    in.velocity = glm::vec3(0.0f, 0.0f, -walk);
    in.desired_velocity = in.velocity;
    in.position = glm::vec3(0.0f, 0.0f, -1.8f * std::min(t, 3.0f));
    if (t >= 1.5f && t < 5.0f) aim_at(in, 0.6f * std::sin(t * 1.7f), 0.4f * std::sin(t * 1.1f));      // (an aim sweep, walking then standing)
    if (t >= 3.0f && t < 3.6f && int(t * 10.0f) % 2 == 0) ++shots;                                      // (fire)
    in.shot_seq = shots;
    if (t >= 5.0f && t < 5.05f) ++reloads;                                                              // (a reload)
    in.reload_seq = reloads;
    in.reloading = t >= 5.0f && t < 7.0f;
    if (t >= 7.0f && t < 8.0f) { aim_at(in, -0.3f, 0.2f); in.first_person = true; }                    // (first person, aimed)
    if (t >= 8.0f) {                                                                                     // (a seat)
        in.seated = true;
        in.seat_hand_l = glm::vec3(-0.20f, 1.00f, -0.45f);
        in.seat_hand_r = glm::vec3(0.20f, 1.00f, -0.45f);
        in.seat_legs = 0.6f;
    }
    return in;
}

// The pistol's script: 6 s.
CharacterAnimationInput pistol_frame(const AnimationSet& set, float t) {
    CharacterAnimationInput in = base_input();
    in.holstered = t < 0.5f || (t >= 3.5f && t < 4.2f);                 // (drawn at 0.5 s, put back at 3.5, drawn again at 4.2)
    if (t >= 1.2f && t < 3.5f) aim_at(in, 0.5f * std::sin(t * 2.0f), 0.3f * std::sin(t * 1.3f));
    if (t >= 4.8f) {                                                      // (held over an action clip)
        const ClipId c = set.runtime->find_clip("stand_idle");
        if (c >= 0) { in.action_clip = c; in.action_time = t - 4.8f; in.arms_over_clip = true; aim_at(in, 0.2f, 0.1f); }
    }
    return in;
}

}  // namespace

TEST_CASE("pose golden: a fixed script of rifle, pistol, draw, reload and a seat, every joint every frame", "[anim][golden]") {
    AnimationSet set;
    if (!load_golden_set(set)) return;
    std::vector<float> all;
    {   // the rifle
        CharacterAnimator a(set);
        uint32_t shots = 0, reloads = 0;
        for (int i = 0; i < 570; ++i) {
            const CharacterAnimationInput in = rifle_frame(float(i) / 60.0f, shots, reloads);
            a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            for (const glm::mat4& m : a.model()) for (int c = 0; c < 4; ++c) for (int r = 0; r < 3; ++r) all.push_back(m[c][r]);
        }
    }
    {   // the pistol
        CharacterAnimator a(set);
        a.weapon = pistol::def();
        for (int i = 0; i < 360; ++i) {
            const CharacterAnimationInput in = pistol_frame(set, float(i) / 60.0f);
            a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            for (const glm::mat4& m : a.model()) for (int c = 0; c < 4; ++c) for (int r = 0; r < 3; ++r) all.push_back(m[c][r]);
        }
    }
    if (const char* w = std::getenv("VIBE_POSE_GOLDEN_WRITE")) {
        FILE* f = std::fopen(w, "wb");
        REQUIRE(f);
        std::fwrite(all.data(), sizeof(float), all.size(), f);
        std::fclose(f);
        WARN("wrote " << all.size() << " numbers to " << w);
    }
    if (const char* r = std::getenv("VIBE_POSE_GOLDEN_READ")) {
        FILE* f = std::fopen(r, "rb");
        REQUIRE(f);
        std::vector<float> ref(all.size());
        const size_t got = std::fread(ref.data(), sizeof(float), ref.size(), f);
        std::fclose(f);
        REQUIRE(got == all.size());
        double worst = 0.0;
        size_t at = 0, exact = 0;
        for (size_t k = 0; k < all.size(); ++k) {
            const double d = std::abs(double(all[k]) - double(ref[k]));
            if (d > worst) { worst = d; at = k; }
            if (all[k] == ref[k]) ++exact;
        }
        INFO("worst difference " << worst << " at number " << at << "; " << exact << " of " << all.size() << " bit for bit the same");
        CHECK(worst <= 1e-6);
        WARN("against " << r << ": worst " << worst << ", " << exact << " of " << all.size() << " the same");
    }
}
