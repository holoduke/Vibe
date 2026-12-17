// THE RELOAD'S PHASES AND PATH (2026-12-13, agent "reload"; WeaponDef reload_mag_out .. reload_chamber, CharacterAnimator::
// reload_phase(), docs/animation/reload.md): the phases in order and adding up, the magazine in the hand only from the pouch to
// the well, and the support hand reaching the magazine, the pouch and (a long gun) the bolt - rifle and pistol, first and third
// person.
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "anim/rook_hold.h"
#include "fixtures.h"
#include "game/player.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {

CharacterAnimationInput standing(bool first_person) {
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.grounded = true;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.held = HeldItem::Rifle;
    in.first_person = first_person;
    return in;
}

WeaponDef rifle() { WeaponDef w = default_rifle(); reload_points(w, true); return w; }

}  // namespace

TEST_CASE("reload: the phases are in order, add up to the reload and follow the weapon's times", "[anim][reload]") {
    for (const WeaponDef& w : { default_rifle(), rifle(), pistol::def() }) {
        const ReloadTimes t = reload_times(w);
        CHECK(0.0f < t.mag_out);
        CHECK(t.mag_out < t.grab);
        CHECK(t.grab < t.fetch);
        CHECK(t.fetch < t.mag_in);
        CHECK(t.mag_in < t.chamber);
        CHECK(t.chamber < 1.0f);
        // every phase in turn, each once, over 0 .. 1
        std::vector<ReloadPhase> seen;
        for (int i = 0; i <= 1000; ++i) {
            const ReloadPhase p = reload_phase_at(w, float(i) / 1000.0f);
            if (seen.empty() || seen.back() != p) seen.push_back(p);
        }
        CHECK(seen == std::vector<ReloadPhase>{ ReloadPhase::MagOut, ReloadPhase::Fetch, ReloadPhase::MagIn, ReloadPhase::Chamber, ReloadPhase::Done });
    }
    // out-of-order times are put in order, never crossed
    WeaponDef bad = default_rifle();
    bad.reload_mag_out = 0.5f; bad.reload_grab = 0.2f; bad.reload_fetch = 0.1f; bad.reload_mag_in = 2.0f; bad.reload_chamber = -1.0f;
    const ReloadTimes t = reload_times(bad);
    CHECK(t.mag_out < t.grab);
    CHECK(t.grab < t.fetch);
    CHECK(t.fetch < t.mag_in);
    CHECK(t.mag_in < t.chamber);
    CHECK(t.chamber < 1.0f);
}

TEST_CASE("reload: the animator's phase follows the clock; the magazine is in the hand from the pouch to the well only", "[anim][reload]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    for (int i = 0; i < 30; ++i) a.update(in);
    CHECK(a.reload_phase() == ReloadPhase::None);
    in.reload_seq = 1;
    in.reloading = true;
    const ReloadTimes t = reload_times(a.weapon);
    int last = 0, in_hand = 0, wrong = 0;
    for (float s = 0.0f; s < a.weapon.reload_time + 0.3f; s += in.dt) {
        a.update(in);
        const int p = int(a.reload_phase());
        if (a.reloading_now()) {
            CHECK(p >= last);                                // (never back)
            last = p;
            const float u = a.reload_progress();
            const bool want = u >= t.grab && u < t.mag_in;
            if (a.magazine_in_hand() != want) ++wrong;
            if (a.magazine_in_hand()) ++in_hand;
        }
    }
    CHECK(last == int(ReloadPhase::Done));
    CHECK(wrong <= 2);                                       // (the blend's first frames)
    CHECK(in_hand > 20);
    CHECK(a.reload_phase() == ReloadPhase::None);            // over
    CHECK_FALSE(a.magazine_in_hand());
    // interrupted: None at once, no magazine
    in.reload_seq = 2;
    for (int i = 0; i < int(0.5f * a.weapon.reload_time * 60.0f); ++i) a.update(in);
    CHECK(a.reload_phase() != ReloadPhase::None);
    in.reloading = false;
    a.update(in);
    CHECK(a.reload_phase() == ReloadPhase::None);
    CHECK_FALSE(a.magazine_in_hand());
}

TEST_CASE("real asset: the reload takes the support hand to the magazine, the pouch and the bolt - rifle and pistol, first and third person", "[anim][reload][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) { WARN("soldier.qanim not loaded (" << why << "): skipped"); return; }
    const Rig& rig = set.runtime->rig();
    const int hips = rig[Role::Hips], leg = rig[Role::LeftUpLeg], hl = rig[Role::LeftHand];
    REQUIRE(hips >= 0); REQUIRE(leg >= 0); REQUIRE(hl >= 0);
    for (int gun = 0; gun < 2; ++gun) {
        for (bool fp : { true, false }) {
            INFO((gun == 0 ? "rifle" : "pistol") << (fp ? ", first person" : ", third person"));
            CharacterAnimator an(set);
            an.weapon = gun == 0 ? rifle() : pistol::def();
            for (int i = 0; i < 60; ++i) an.update(standing(fp));
            const ReloadTimes t = reload_times(an.weapon);
            float to_well = 1e9f, to_belt = 1e9f, to_bolt = 1e9f, step = 0.0f, wrist_far = 0.0f;
            glm::vec3 prev(an.model()[size_t(hl)][3]);
            const int frames = int(an.weapon.reload_time * 60.0f) + 30;
            for (int i = 0; i < frames; ++i) {
                CharacterAnimationInput in = standing(fp);
                in.reload_seq = 1;
                in.reloading = true;
                an.update(in);
                const auto m = an.model();
                const glm::vec3 palm = an.debug().grip_point[0], wrist(m[size_t(hl)][3]);
                const float u = an.reload_progress();
                const glm::vec3 well(an.weapon_frame() * glm::vec4(an.weapon.mag_well, 1.0f));
                const glm::vec3 belt = glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.reload_belt;
                const glm::vec3 bolt(an.weapon_frame() * glm::vec4(an.weapon.reload_bolt, 1.0f));
                if (an.reloading_now() && u < t.mag_out) to_well = std::min(to_well, glm::distance(palm, well));
                if (an.reloading_now() && u >= t.mag_out && u < t.fetch) to_belt = std::min(to_belt, glm::distance(palm, belt));
                if (an.reloading_now() && u >= t.fetch && u < t.chamber) {
                    if (u < t.mag_in + 0.02f) to_well = std::min(to_well, glm::distance(palm, well));
                    to_bolt = std::min(to_bolt, glm::distance(palm, bolt));
                }
                wrist_far = std::max(wrist_far, glm::distance(wrist, palm));     // (the arm reaches where the path goes)
                step = std::max(step, glm::distance(wrist, prev));
                prev = wrist;
            }
            INFO("palm to the well " << to_well << " m, to the pouch " << to_belt << " m, to the bolt " << to_bolt << " m; wrist from the palm at most " << wrist_far << " m; largest step " << step << " m");
            CHECK(to_well < 0.03f);
            CHECK(to_belt < 0.03f);
            if (an.weapon.reload_slap) CHECK(to_bolt < 0.03f);
            CHECK(wrist_far < 0.16f);
            CHECK(step < 0.10f);
            CHECK(an.reload_phase() == ReloadPhase::None);
        }
    }
}

TEST_CASE("Rook: the support hand carries both shells into the open barrels", "[anim][reload][rook][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("soldier.qanim unavailable (" << why << ")");
        return;
    }
    const int hand = set.runtime->rig()[Role::LeftHand];
    REQUIRE(hand >= 0);
    for (bool fp : {true,false}) {
        INFO("first person " << fp);
        CharacterAnimator an(set);
        an.weapon = rifle();
        fit_rook(an.weapon);
        auto in = standing(fp);
        for (int i=0; i<60; ++i) an.update(in);
        glm::vec3 prev(an.model()[size_t(hand)][3]);
        float step = 0.f, reach = 0.f, gap = 1.f;
        int carried = 0;
        in.reload_seq = 1;
        in.reloading = true;
        for (int i=0; i<126; ++i) {
            an.update(in);
            const float u = an.reload_progress();
            const glm::vec3 wrist(an.model()[size_t(hand)][3]);
            step = std::max(step,glm::distance(prev,wrist));
            prev = wrist;
            CHECK(an.magazine_in_hand() == (u >= rook::grab && u < rook::seat));
            if (!an.magazine_in_hand()) continue;
            ++carried;
            const glm::vec3 at(an.weapon_frame()*glm::vec4(an.magazine_position(),1));
            reach = std::max(reach,glm::distance(at,wrist));
            CHECK(glm::distance(at,an.debug().grip_point[0]) < .003f);
            const glm::vec3 palm = an.magazine_position() - rook::origin;
            for (int side : {-1,1}) {
                const auto base = rook::shell_base(u,side,palm);
                CHECK(glm::distance(base,palm) < .05f);
                gap = std::min(gap,glm::distance(base,rook::socket(u,side)));
            }
        }
        INFO("largest wrist step " << step << ", reach " << reach << ", rim to breech " << gap);
        CHECK(carried >= 26);
        CHECK(step < .10f);
        CHECK(reach < .16f);
        CHECK(gap < .002f);
        CHECK_FALSE(an.reloading_now());
    }
}

TEST_CASE("reload: the magazine is off the gun from the end of MagOut to the end of MagIn, and nowhere else", "[anim][reload]") {
    // (2026-12-13, agent "magpart": props.cpp hides the gun's magazine part by magazine_on_gun())
    fx::SetFixture f;
    for (const WeaponDef& w : { default_rifle(), pistol::def() }) {
        CharacterAnimator a(f.set);
        a.weapon = w;
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        for (int i = 0; i < 30; ++i) { a.update(in); CHECK(a.magazine_on_gun()); }
        in.reload_seq = 1;
        in.reloading = true;
        const ReloadTimes t = reload_times(a.weapon);
        int off = 0, wrong = 0, both = 0;
        for (float s = 0.0f; s < a.weapon.reload_time + 0.3f; s += in.dt) {
            a.update(in);
            const float u = a.reload_progress();
            const bool want = !(a.reloading_now() && u >= t.mag_out && u < t.mag_in);
            if (a.magazine_on_gun() != want) ++wrong;
            if (!a.magazine_on_gun()) ++off;
            if (a.magazine_on_gun() && a.magazine_in_hand()) ++both;      // (never two fresh ones: on the gun and in the hand)
        }
        CHECK(wrong == 0);
        CHECK(both == 0);
        CHECK(off > int((t.mag_in - t.mag_out) * a.weapon.reload_time * 60.0f) - 2);
        CHECK(a.magazine_on_gun());                                         // over
        // interrupted while it is out: back on the gun at once
        in.reload_seq = 2;
        for (int i = 0; i < int(0.5f * (t.mag_out + t.mag_in) * a.weapon.reload_time * 60.0f); ++i) a.update(in);
        CHECK_FALSE(a.magazine_on_gun());
        in.reloading = false;
        a.update(in);
        CHECK(a.magazine_on_gun());
    }
}
