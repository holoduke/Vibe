// HOW A BODY WITH A GUN HOLDS ITSELF, against what people on film do (docs/systems/gameplay.md "Measured on real film"): the trunk's lean,
// the face, the hips' height - standing and aiming, walking, running and firing, sidestepping, going back; a pistol and a rifle.
#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "engine/body_drive.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <tuple>

using namespace vibe;
using namespace vibe::anim;

namespace {
struct Seen { float fold = 0.0f, lean = 0.0f, lean_lo = 90.0f, lean_hi = -90.0f, face = 0.0f, face_hi = -90.0f, hips = 0.0f, hips_lo = 9.0f; int n = 0; };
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
        for (const auto& [u, l, ft] : { std::tuple{ Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, std::tuple{ Role::RightUpLeg, Role::RightLeg, Role::RightFoot } })
            s.fold = std::max(s.fold, 180.0f - std::acos(std::clamp(glm::dot(glm::normalize(at(u) - at(l)), glm::normalize(at(ft) - at(l))), -1.0f, 1.0f)) * 57.29578f);
        s.lean += lean; s.lean_lo = std::min(s.lean_lo, lean); s.lean_hi = std::max(s.lean_hi, lean);
        s.face += face; s.face_hi = std::max(s.face_hi, face); s.hips += h; s.hips_lo = std::min(s.hips_lo, h); ++s.n;
    }
    s.lean /= float(s.n); s.face /= float(s.n); s.hips /= float(s.n);
    return s;
}
// The set the game plays: the one it cooked on this machine where there is one (cache/anim), or else the shipped one; `own` false: the shipped one.
bool load_set(AnimationSet& set, bool own) {
    const std::string root = VIBE_SOURCE_DIR, dir = root + "/assets/character/";
    std::string from = dir + "soldier.qanim", why;
    if (own) {
        from.clear();
        std::error_code ec; std::filesystem::file_time_type best{};
        for (const auto& e : std::filesystem::directory_iterator(root + "/cache/anim", ec))
            if (e.path().filename().string().starts_with("soldier_lafan_v") && (from.empty() || e.last_write_time(ec) > best)) { from = e.path().string(); best = e.last_write_time(ec); }
        if (from.empty()) return false;
    }
    return set.load(from.c_str(), &why, (dir + "player_motion.qanim").c_str());
}
}  // namespace

TEST_CASE("with a gun he leans into it and looks along it, never back at the sky", "[posture][fight][asset]") {
    for (const bool own : { false, true }) {
    AnimationSet set;
    if (!load_set(set, own)) { WARN((own ? "no set cooked on this machine: skipped" : "the clips are not loaded: skipped")); continue; }
    std::printf("%s\n", own ? "-- the set cooked on this machine (the game's)" : "-- the shipped set");
    for (const bool player : { true, false })
        for (const bool pistol : { true, false })
            for (const Way& w : kWays) {
                const Seen s = watch(set, w, pistol, player);
                char line[200];
                std::snprintf(line, sizeof line, "%-7s %-7s %-16s lean %5.1f (%5.1f ..%5.1f)  face %5.1f (to %5.1f)  hips %.2f (from %.2f)  knee to %3.0f", player ? "player" : "officer", pistol ? "pistol" : "rifle", w.name,
                              double(s.lean), double(s.lean_lo), double(s.lean_hi), double(s.face), double(s.face_hi), double(s.hips), double(s.hips_lo), double(s.fold));
                std::printf("%s\n", line);
                INFO(line);
                CHECK(s.lean > (w.v.y > 3.0f ? 9.0f : w.reload ? 6.5f : 8.5f)); CHECK(s.lean < 26.0f);
                if (w.v.y > 3.0f) { CHECK(s.fold > 92.0f); CHECK(s.fold < 124.0f); CHECK(s.hips > 0.86f); }      // (runners on film: 97 - 115; the made sprint had 77, and hips at 0.85)
                CHECK(s.face < 4.0f); CHECK(s.face_hi < 9.0f); CHECK(s.face > -34.0f);
            }
    }
}

// Automatic fire out of the low ready (the owner's film, 2027-01-01): what moves and turns a hanging gun to the hands stood still as long as the
// kick went on - to the end of the magazine. He fired 13 degrees aside, and aiming the rifle lay on top of the shoulder beside the ear.
TEST_CASE("firing on, the gun points where he aims and the stock is in the shoulder", "[posture][fight][sidestep][asset]") {
    for (const bool own : { false, true }) {
    AnimationSet set;
    if (!load_set(set, own)) { WARN((own ? "no set cooked on this machine: skipped" : "the clips are not loaded: skipped")); continue; }
    for (const float way : { 1.0f, -1.0f, 0.0f }) {
        CharacterAnimator an(set);
        body_drive::tune_new(an, set.db);
        an.weapon = default_rifle();
        const auto& rig = set.runtime->rig();
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f; in.held = HeldItem::Rifle; in.player_motion = true; in.sight_aim = true; in.head_look_aim = true; in.head_look_w = 1.0f;
        in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
        in.stand_eye_height = game::Player::kBodyEyeHeight; in.teleported = true;
        glm::vec3 v(0.0f);
        for (int i = 0; i < 330; ++i) {
            const bool aim = i >= 200;
            body_drive::tune_frame(an, aim);
            in.aiming = aim; in.has_aim_point = aim; in.aim_point = glm::vec3(0.0f, 1.5f, -25.0f);
            const glm::vec3 want = i < 30 ? glm::vec3(0.0f) : !aim ? glm::vec3(0.0f, 0.0f, -4.0f) : way == 0.0f ? glm::vec3(0.0f, 0.0f, 1.8f) : glm::vec3(1.8f * way, 0.0f, 0.0f);
            const glm::vec3 dv = want - v; const float step = 20.0f * in.dt, l = glm::length(dv);
            v += l > step ? dv / l * step : dv;
            in.velocity = v; in.desired_velocity = want; in.position += v * in.dt;
            in.head_look_w = i >= 80 ? std::max(0.0f, in.head_look_w - 0.12f) : 1.0f;
            if (i >= 80 && i % 6 == 0) ++in.shot_seq;
            an.update(in); in.teleported = false;
            const auto at = [&](Role r) { return glm::vec3(an.model()[size_t(rig[r])][3]); };
            const glm::mat4 w = an.weapon_frame();
            const float aside = glm::degrees(std::asin(std::clamp(-w[2][0], -1.0f, 1.0f))), over = w[3][1] - at(Role::RightArm).y;
            INFO("way " << way << " frame " << i << ": the gun " << aside << " deg aside, " << over << " m over the shoulder");
            if (i >= 110 && i < 200) { CHECK(std::abs(aside) < 3.0f); CHECK(over < 0.14f); }
            if (i >= 220) { CHECK(std::abs(aside) < 3.0f); CHECK(over < 0.29f); CHECK(over > 0.18f); }
        }
    }
    }
}

// On film nobody fires standing with his feet side by side: the support side's is a foot ahead. He steps there, one foot after the other,
// and back when he lets go - no foot crosses the ground flat.
TEST_CASE("standing and aiming, one foot stands ahead of the other, and he steps to it", "[posture][stance][asset]") {
    for (const bool own : { false, true }) {
        AnimationSet set;
        if (!load_set(set, own)) { WARN("no such set: skipped"); continue; }
        for (const bool pistol : { true, false }) for (const bool player : { true, false }) {
            CharacterAnimator an(set);
            if (player) body_drive::tune_new(an, set.db);
            an.weapon = pistol ? pistol::def() : default_rifle();
            const auto& rig = set.runtime->rig();
            CharacterAnimationInput in;
            in.dt = 1.0f / 60.0f; in.held = HeldItem::Rifle; in.player_motion = player; in.sight_aim = true;
            in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
            in.stand_eye_height = game::Player::kBodyEyeHeight; in.teleported = true;
            glm::vec3 was[2]{}; float drag = 0.0f, up[2]{}, ahead = 0.0f, before = 0.0f, after = 0.0f, low[2] = { 9.0f, 9.0f }; int n = 0;
            for (int i = 0; i < 560; ++i) {
                in.aiming = i >= 120 && i < 340;
                in.has_aim_point = in.aiming; in.aim_point = glm::vec3(0.0f, 1.5f, -25.0f);
                if (player) body_drive::tune_frame(an, in.aiming);
                an.update(in); in.teleported = false;
                const glm::vec3 p[2] = { glm::vec3(an.model()[size_t(rig[Role::LeftFoot])][3]), glm::vec3(an.model()[size_t(rig[Role::RightFoot])][3]) };
                for (int s = 0; s < 2; ++s) {
                    if (i < 110) low[s] = std::min(low[s], p[s].y);
                    if (i > 110 && p[s].y < low[s] + 0.008f && was[s].y < low[s] + 0.008f) drag = std::max(drag, glm::length(glm::vec2(p[s].x - was[s].x, p[s].z - was[s].z)) * 60.0f);
                    up[s] = std::max(up[s], i > 110 ? p[s].y - low[s] : 0.0f); was[s] = p[s];
                }
                const float d = p[1].z - p[0].z;      // (+: the left foot ahead)
                if (i == 115) before = d;
                if (i == 555) after = d;
                if (i > 260 && i < 335) { ahead += d; ++n; }
            }
            ahead /= float(n);
            INFO((own ? "own" : "shipped") << (pistol ? " pistol " : " rifle ") << (player ? "player" : "officer") << ": left foot ahead " << before << " -> " << ahead << " -> " << after << " m, flat on the ground at most " << drag << " m/s, lifted " << up[0] << " / " << up[1]);
            std::printf("stance %s %s %s: left ahead %.3f -> %.3f -> %.3f, drag %.2f m/s, lifted %.3f %.3f\n", own ? "own" : "shipped", pistol ? "pistol" : "rifle", player ? "player" : "officer", double(before), double(ahead), double(after), double(drag), double(up[0]), double(up[1]));
            CHECK(ahead > before + 0.13f);
            CHECK(ahead > 0.12f); CHECK(ahead < 0.36f);
            CHECK(std::abs(after - before) < 0.06f);
            CHECK(drag < 0.35f);
        }
    }
}

// A pistol held low in both hands (the owner's own character on film, 2027-01-01): the firing elbow was inside his belly, standing and running.
TEST_CASE("a pistol held low: both elbows are outside the trunk, standing, walking and running", "[posture][pistol][asset]") {
    for (const bool own : { false, true }) {
        AnimationSet set;
        if (!load_set(set, own)) { WARN("no such set: skipped"); continue; }
        for (const float v : { 0.0f, 2.0f, 4.0f, 6.72f }) {
            CharacterAnimator an(set);
            body_drive::tune_new(an, set.db);
            an.weapon = pistol::def();
            const auto& rig = set.runtime->rig();
            CharacterAnimationInput in;
            in.aiming = false; in.dt = 1.0f / 60.0f; in.held = HeldItem::Rifle; in.player_motion = true; in.sight_aim = true; in.head_look_aim = true; in.head_look_w = 1.0f;
            in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
            in.stand_eye_height = game::Player::kBodyEyeHeight; in.teleported = true;
            float least[2] = { 9.0f, 9.0f }, mean[2] = {}; int n = 0;
            for (int i = 0; i < 400; ++i) {
                body_drive::tune_frame(an, false);
                in.sprint_requested = v > 5.0f && i > 40;
                in.velocity = glm::vec3(0.0f, 0.0f, -v) * std::clamp(float(i - 40) / 24.0f, 0.0f, 1.0f);
                in.desired_velocity = glm::vec3(0.0f, 0.0f, i > 40 ? -v : 0.0f);
                in.position += in.velocity * in.dt;
                an.update(in); in.teleported = false;
                if (i < 130) continue;
                const auto at = [&](Role r) { return glm::vec3(an.model()[size_t(rig[r])][3]); };
                const glm::vec3 c = at(Role::Spine1), across = at(Role::RightArm) - at(Role::LeftArm), x = glm::normalize(glm::vec3(across.x, 0.0f, across.z)),
                                u = glm::normalize(at(Role::Neck) - at(Role::Spine)), z = glm::normalize(glm::cross(x, u));
                // (metres outside an ellipse of 0.165 x 0.115 round the trunk, half an arm's thickness taken off)
                const auto outside = [&](glm::vec3 p) {
                    const glm::vec2 q(glm::dot(p - c, x), glm::dot(p - c, z));
                    const float l = glm::length(glm::vec2(q.x / 0.165f, q.y / 0.115f));
                    return (l - 1.0f) * glm::length(q) / std::max(l, 0.01f) - 0.040f;
                };
                for (int s = 0; s < 2; ++s) {
                    const glm::vec3 e = at(s ? Role::RightForeArm : Role::LeftForeArm), w = at(s ? Role::RightHand : Role::LeftHand);
                    const float o = std::min(outside(e), outside(glm::mix(e, w, 0.3f)));
                    least[s] = std::min(least[s], o); mean[s] += o;
                }
                ++n;
            }
            INFO((own ? "own" : "shipped") << " set, " << v << " m/s: outside the trunk, left " << mean[0] / float(n) << " (least " << least[0] << "), right " << mean[1] / float(n) << " (least " << least[1] << ") m");
            CHECK(mean[0] > 0.04f); CHECK(mean[1] > 0.05f);      // (the right one was at -0.015)
            CHECK(least[0] > 0.0f); CHECK(least[1] > 0.0f);      // (-0.086)
        }
    }
}

// Arms out means arms out: on film the firing arm of somebody aiming a pistol is bent 18 - 26 degrees and the supporting one 31 - 37.
TEST_CASE("aiming a pistol both arms are nearly straight, the sights at the eye", "[posture][pistol][asset]") {
    AnimationSet set;
    if (!load_set(set, false)) { WARN("the clips are not loaded: skipped"); return; }
    for (const bool player : { true, false }) for (const float v : { 0.0f, 2.0f, -1.8f }) for (const float h : { 1.5f, 6.0f, -3.0f }) {
        CharacterAnimator an(set);
        if (player) body_drive::tune_new(an, set.db);
        an.weapon = pistol::def();
        const auto& rig = set.runtime->rig();
        CharacterAnimationInput in;
        in.aiming = true; in.has_aim_point = true; in.dt = 1.0f / 60.0f; in.held = HeldItem::Rifle; in.player_motion = player; in.sight_aim = true;
        in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
        in.stand_eye_height = game::Player::kBodyEyeHeight; in.teleported = true;
        float bend[2] = {}, most[2] = {}, gap = 0.0f; int n = 0;
        for (int i = 0; i < 240; ++i) {
            if (player) body_drive::tune_frame(an, true);
            in.velocity = glm::vec3(0.0f, 0.0f, -v) * std::clamp(float(i - 40) / 24.0f, 0.0f, 1.0f); in.desired_velocity = in.velocity;
            in.position += in.velocity * in.dt;
            in.aim_point = in.position + glm::vec3(0.0f, h, -12.0f); in.aim_pitch = std::atan2(h - 1.6f, 12.0f);
            an.update(in); in.teleported = false;
            if (i < 120) continue;
            const auto at = [&](Role r) { return glm::vec3(an.model()[size_t(rig[r])][3]); };
            for (int s = 0; s < 2; ++s) {
                const glm::vec3 u = at(s ? Role::RightArm : Role::LeftArm), e = at(s ? Role::RightForeArm : Role::LeftForeArm), w = at(s ? Role::RightHand : Role::LeftHand);
                const float b = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(e - u), glm::normalize(w - e)), -1.0f, 1.0f)));
                bend[s] += b; most[s] = std::max(most[s], b);
                gap = std::max(gap, glm::distance(an.debug().hand_target[s], w));
            }
            ++n;
        }
        INFO((player ? "player " : "officer ") << v << " m/s, aim at " << h << " m: support arm bent " << bend[0] / float(n) << " (to " << most[0] << "), firing arm " << bend[1] / float(n) << " (to " << most[1] << "), a hand off its grip by " << gap);
        CHECK(gap < 0.012f);
        CHECK(bend[1] / float(n) < 40.0f); CHECK(bend[0] / float(n) < (v > 0.0f ? 52.0f : 40.0f));      // (walking the shoulder swings back and forth under it)
        CHECK(bend[1] / float(n) > 8.0f); CHECK(bend[0] / float(n) > 10.0f);
    }
}

// THE PLAYER BEHIND SOMETHING (game/peek.h, body_drive.h): crouched he is on one knee, rises over it, leans out past its corner - his eye
// where the camera has it, the feet where they stood, nothing jumps.
TEST_CASE("the player crouched is on one knee; he rises and leans out with his eye where the shots leave from", "[posture][peek][asset]") {
    AnimationSet set;
    if (!load_set(set, false)) { WARN("the clips are not loaded: skipped"); return; }
    for (const bool pistol_held : { false, true }) {
        CharacterAnimator an(set);
        body_drive::tune_new(an, set.db);
        if (pistol_held) an.weapon = pistol::def();
        const auto& rig = set.runtime->rig();
        body_drive::Facing F;
        float crouch = 0.0f, side = 0.0f, rise = 0.0f, fastest = 0.0f, off = 0.0f, slip = 0.0f;
        std::vector<glm::vec3> last;
        glm::vec3 foot[2]{};
        for (int i = 0; i < 560; ++i) {
            const float dt = 1.0f / 60.0f;
            const auto over = [&](int from, int frames) { return glm::smoothstep(0.0f, 1.0f, float(i - from) / float(frames)); };      // (the game's are springs)
            crouch = over(40, 26); rise = 0.25f * (over(180, 22) - over(280, 26)); side = 0.27f * (over(340, 22) - over(460, 26));
            body_drive::Drive d;
            d.crouch = crouch * (1.0f - rise);
            d.eye_h = (game::Player::kBodyEyeHeight + (game::Player::kBodyCrawlEyeHeight - game::Player::kBodyEyeHeight) * d.crouch) * game::Player::kBodyScale;
            if (side > 1e-3f) d.peek = glm::vec3(side, -game::peek::drop_of(side), 0.0f);
            d.eye = glm::vec3(0.0f, d.eye_h, 0.0f) + d.peek;
            d.aiming = i > 150; d.aim_dist = 20.0f;
            const body_drive::Aim a = body_drive::step(F, d, dt, 0.0f);
            const body_drive::Stand st = body_drive::stand(d, a);
            CharacterAnimationInput in;
            in.dt = dt; in.teleported = i == 0;
            body_drive::fill(in, d, a, st.feet, st.back, true, F.faces_view, F.aim_w, 0.0f);
            body_drive::tune_frame(an, in.aiming);
            an.update(in);
            const auto at = [&](Role r) { return glm::vec3(st.model * an.model()[size_t(rig[r])][3]); };
            std::vector<glm::vec3> now;
            for (const Role r : { Role::Hips, Role::Spine2, Role::Head, Role::LeftLeg, Role::RightLeg, Role::LeftForeArm, Role::RightForeArm }) now.push_back(at(r));
            if (i > 20 && !last.empty()) for (size_t k = 0; k < now.size(); ++k) fastest = std::max(fastest, glm::distance(now[k], last[k]) / dt);
            last = now;
            const glm::vec3 eye = at(Role::Head) + glm::vec3(0.0f, 0.06f, 0.0f);      // (the eyes over the head's joint)
            if (i == 140 || i == 330) { INFO("crouched at frame " << i << ": head " << eye.y << " m, the eye " << d.eye.y); CHECK(std::abs(eye.y - d.eye.y) < 0.16f); CHECK(in.kneel); CHECK(std::min(at(Role::LeftLeg).y, at(Role::RightLeg).y) < 0.16f); }
            if (i == 270 || i == 450) {
                off = glm::distance(glm::vec2(eye.x, eye.y), glm::vec2(d.eye.x, d.eye.y));
                INFO((pistol_held ? "pistol" : "rifle") << " at frame " << i << ": head " << eye.x << " " << eye.y << ", the eye " << d.eye.x << " " << d.eye.y);
                CHECK(off < 0.14f);
            }
            if (i == 335) { foot[0] = at(Role::LeftFoot); foot[1] = at(Role::RightFoot); }
            if (i > 335 && i < 460) slip = std::max({ slip, glm::distance(foot[0], at(Role::LeftFoot)), glm::distance(foot[1], at(Role::RightFoot)) });
        }
        INFO((pistol_held ? "pistol" : "rifle") << ": fastest joint " << fastest << " m/s, the feet moved " << slip);
        CHECK(fastest < 4.5f); CHECK(slip < 0.05f);
    }
}
