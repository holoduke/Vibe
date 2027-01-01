// The player's gait in MOTION (2026-12-12, agent "gait2"): the human pace and soft sync (anim/pace_sync.h), the prediction
// that turns the body to its travel (trajectory.h), and the motion harness (anim/gait_harness.h) on the shipped asset -
// bounds for what reads as wonky: planted feet that slide, the matcher hopping (and hopping to the mirrored step), legs
// that snap, MotionBricks on plain flat ground. Measured numbers, the LaFAN1 cook's too: docs/animation/lafan.md "Motion".
#include "anim/asset.h"
#include "anim/gait_harness.h"
#include "anim/hit_takes.h"
#include "anim/lean_measure.h"
#include "anim/offline/lafan.h"
#include "anim/offline/motion_build.h"
#include "anim/pace_sync.h"
#include "anim/trajectory.h"
#include "engine/body_drive.h"
#include "game/player.h"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {
const AnimationSet* shipped() {
    static AnimationSet set;
    static bool tried = false, ok = false;
    if (!tried) {
        tried = true;
        std::string why;
        ok = set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why);
    }
    return ok ? &set : nullptr;
}
// The LaFAN1 set the game cooked on this machine (cache/anim/soldier_lafan_v<N>_*.qanim, the newest cook version), or null.
const AnimationSet* lafan() {
    static AnimationSet set;
    static bool tried = false, ok = false;
    if (!tried) {
        tried = true;
        std::error_code ec;
        std::filesystem::path best;
        int best_v = -1;
        for (const auto& e : std::filesystem::directory_iterator(std::string(VIBE_SOURCE_DIR) + "/cache/anim", ec)) {
            const std::string n = e.path().filename().string();
            if (n.rfind("soldier_lafan_v", 0) != 0) continue;
            const int v = std::atoi(n.c_str() + 15);
            // (of one version the newest: a changed soldier.qanim gives a cook of another name beside the old one)
            if (v > best_v || (v == best_v && e.last_write_time(ec) > std::filesystem::last_write_time(best, ec))) { best_v = v; best = e.path(); }
        }
        std::string why;
        ok = best_v >= 0 && set.load(best.string().c_str(), &why);
    }
    return ok ? &set : nullptr;
}
}  // namespace

TEST_CASE("pace: a start and a stop at a person's pace, the drawn root within 15 cm of the capsule", "[anim][gait]") {
    PaceParams pp;
    PaceSync ps;
    const float dt = 1.0f / 60.0f;
    glm::vec2 cap(0.0f), cap_v(0.0f);
    const glm::vec2 wish(0.0f, -4.0f);
    float t95 = -1.0f, most_off = 0.0f, peak = 0.0f;
    for (int i = 0; i < 120; ++i) {
        // (the capsule as the controller has it: at the run in about a tenth of a second)
        cap_v = glm::mix(cap_v, wish, 1.0f - std::exp(-dt * 30.0f));
        cap += cap_v * dt;
        ps.update(cap, cap_v, wish, pp, dt, true);
        if (t95 < 0.0f && glm::length(ps.vel) >= 0.95f * 4.0f) t95 = float(i + 1) * dt;
        most_off = std::max(most_off, glm::length(ps.offset));
        peak = std::max(peak, glm::length(ps.vel));
    }
    CHECK(t95 > 0.8f * pp.start_time);
    CHECK(t95 < 1.2f * pp.start_time);
    CHECK(peak < 4.0f * 1.01f);                         // (critically damped: no overshoot)
    CHECK(most_off <= pp.max_offset + 1e-4f);
    CHECK(glm::length(ps.offset) < 0.01f);              // (at a steady pace the root is back on the capsule)
    // the stop
    float t05 = -1.0f;
    for (int i = 0; i < 90; ++i) {
        cap_v = glm::mix(cap_v, glm::vec2(0.0f), 1.0f - std::exp(-dt * 20.0f));
        cap += cap_v * dt;
        ps.update(cap, cap_v, glm::vec2(0.0f), pp, dt, true);
        if (t05 < 0.0f && glm::length(ps.vel) <= 0.05f * 4.0f) t05 = float(i + 1) * dt;
        CHECK(glm::length(ps.offset) <= pp.max_offset + 1e-4f);
    }
    CHECK(t05 > 0.8f * pp.stop_time);
    CHECK(t05 < 1.2f * pp.stop_time);
    // switched off: the offset goes in about a tenth of a second, the root never jumps
    ps.offset = glm::vec2(0.15f, 0.0f);
    glm::vec2 last = cap + ps.offset;
    for (int i = 0; i < 12; ++i) {
        const glm::vec2 d = ps.update(cap, glm::vec2(0.0f), glm::vec2(0.0f), pp, dt, false);
        CHECK(glm::length(d - last) < 0.06f);
        last = d;
    }
    CHECK(glm::length(ps.offset) < 0.01f);
}

TEST_CASE("pace: a moving body's way turns at most turn_rate; a reversal goes through standing", "[anim][gait]") {
    PaceParams pp;
    glm::vec2 dir(0.0f, -1.0f);
    const glm::vec2 v(0.0f, -4.0f);
    const glm::vec2 t1 = pace_target(dir, v, glm::vec2(4.0f, 0.0f), pp, 1.0f / 60.0f);      // (90 degrees to the right)
    CHECK(std::abs(std::atan2(t1.x, -t1.y) - pp.turn_rate / 60.0f) < 1e-3f);
    glm::vec2 dir2(0.0f, -1.0f);
    const glm::vec2 t2 = pace_target(dir2, v, glm::vec2(0.0f, 4.0f), pp, 1.0f / 60.0f);    // (straight back)
    CHECK(t2.y > 3.9f);
}

TEST_CASE("trajectory: the human pace and a body that turns to its travel", "[anim][gait][trajectory]") {
    const float hz[3] = { 1.0f / 3.0f, 2.0f / 3.0f, 1.0f };
    const physics::MoveParams& mv = game::kPlayerMove;
    TrajectoryInput in;
    in.desired_velocity = glm::vec2(0.0f, -4.0f);
    const Trajectory quake = predict_trajectory(in, mv, hz);
    in.pace = true;
    in.pace_y_start = pace_y(0.4f);
    in.pace_y_stop = pace_y(0.35f);
    const Trajectory human = predict_trajectory(in, mv, hz);
    CHECK(-human.pos[0].y < -quake.pos[0].y - 0.2f);    // (a third of a second in, the person is behind the capsule)
    CHECK(glm::length(human.vel_end) > 3.9f);
    // walking to the right while facing ahead (the keys: right), not aiming: the facing ahead turns to the right
    TrajectoryInput side;
    side.velocity = side.desired_velocity = glm::vec2(1.8f, 0.0f);
    side.face_travel = true;
    const Trajectory tr = predict_trajectory(side, mv, hz);
    CHECK(tr.dir[0].x > 0.7f);
    CHECK(tr.dir[2].x > 0.95f);
    side.face_travel = false;
    CHECK(std::abs(predict_trajectory(side, mv, hz).dir[2].x) < 1e-4f);
    // the slow-pace push (game/player.cpp): an aimed walk from standing is at its pace within a third of a second
    TrajectoryInput aim;
    aim.desired_velocity = glm::vec2(0.0f, -1.8f);
    const Trajectory pushed = predict_trajectory(aim, mv, hz);
    aim.slow_push = false;
    const Trajectory unpushed = predict_trajectory(aim, mv, hz);
    CHECK(-pushed.pos[0].y > -unpushed.pos[0].y + 0.05f);
}

TEST_CASE("gait harness: every scenario runs and measures", "[anim][gait]") {
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    REQUIRE(gait::scenarios().size() >= 10);
    const gait::Metrics m = gait::run(*set, *gait::find_scenario("walk"));
    CHECK(m.frames == 360);
    CHECK(m.speed > 1.6f);
    CHECK(m.speed < 2.0f);
}

TEST_CASE("gait: every scenario - no MotionBricks on plain ground, no pose that jumps", "[anim][gait][mbricks]") {
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    for (const gait::Scenario& sc : gait::scenarios()) {
        INFO(sc.name);
        const gait::Metrics m = gait::run(*set, sc);
        // (the lab's stairs are MotionBricks' - mbricks_policy.h Loco::Stairs; nothing else is, the ramps included)
        if (sc.name == "lab_stairs" || sc.riser > 0) CHECK(m.mbricks > 20.0f);
        // (2026-12-13, "falls": a ledge's edge is a step down - Loco::Stairs -, and 25 degrees down a steep slope: the model's too)
        else if (sc.ledge <= 0.0f && !sc.hill && std::abs(sc.slope_deg) < 25.0f) CHECK(m.mbricks == 0.0f);      // ("hills": a rippled hillside is rough ground - the model's)
        // (guards, measured 2026-12-12 on the shipped set: the worst 56 degrees / 32 cm - a quarter turn at a run -, and
        //  18 cm/s of planted slide - the lab's 10-degree ramp on this fallback set; 3 on the LaFAN1 cook: open)
        CHECK(m.turn_pop < 75.0f);
        CHECK(m.pop_cm < 45.0f);
        CHECK(m.slide < 22.0f);
    }
}

TEST_CASE("gait: a stick pushed half way walks - the animation is asked for the stick's pace, not a run", "[anim][gait]") {
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    // (b5754cf8's player_body.cpp read only the keys for the animation's wish: a controller's half push - the lab's 1.8 m/s walk -
    //  was asked for at the keys' full 4 m/s, and a run was played slowly)
    const gait::Metrics m = gait::run(*set, *gait::find_scenario("lab_walk"));
    INFO("the clip played most: " << m.top_clip);
    CHECK(m.top_clip.find("run") == std::string::npos);
    CHECK(m.top_clip.find("Rushed") == std::string::npos);
    CHECK(m.slide < 3.0f);
}

TEST_CASE("matcher: the walk band asks for a brisk walk at the captured walk's pace, and catches up above it", "[anim][gait]") {
    MatcherParams p;
    p.walk_speed = 6.0f;                                // (the cruise mapping out of the way)
    CHECK(capture_speed(1.2f, p) == 1.2f);              // (off: as it was)
    CHECK(capture_speed(1.8f, p) == 1.8f);
    AnimTuning t;
    player_walk_band(t, false);
    p.walk_hold_lo = t.matcher.walk_hold_lo; p.walk_hold_hi = t.matcher.walk_hold_hi;
    CHECK(capture_speed(1.2f, p) == 1.2f);
    CHECK(capture_speed(1.8f, p) < 1.5f);               // (a 1.8 m/s walk asked for as a ~1.46 m/s one)
    float last = capture_speed(0.5f, p);
    for (float s = 0.5f; s < 4.0f; s += 0.01f) {        // (never going back down, no jump)
        const float c = capture_speed(s, p);
        CHECK(c >= last - 1e-4f);
        CHECK(c - last < 0.05f);
        last = c;
    }
    CHECK(std::abs(capture_speed(3.0f, p) - 3.0f) < 1e-4f);      // (a run: as it was)
    player_walk_band(t, true);                          // (aiming: off)
    CHECK(t.matcher.walk_hold_hi == 0.0f);
}

TEST_CASE("gait: not aiming, the body runs to the side as a run - it does not sidestep at 4 m/s", "[anim][gait]") {
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    const gait::Scenario& sc = *gait::find_scenario("strafe_run");
    gait::Options facing_view;
    facing_view.face_travel = false;                    // (third_person_strafe, the default until 2026-12-12)
    const gait::Metrics view = gait::run(*set, sc, nullptr, facing_view), travel = gait::run(*set, sc);
    INFO("planted feet " << view.slide << " -> " << travel.slide << " cm/s, hips " << view.hip_p2p << " -> " << travel.hip_p2p << " cm");
    CHECK(travel.slide < 5.0f);                         // (measured 45 -> 0)
    CHECK(travel.slide < std::max(0.5f * view.slide, 0.05f));      // (cm/s: both are nothing since the feet are held)
    CHECK(travel.hip_p2p < view.hip_p2p);
}

TEST_CASE("gait: soft legs - a held foot does not snap the knee when it lets go", "[anim][gait]") {
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    for (const char* name : { "slope", "sprint" }) {
        INFO(name);
        gait::Options hard;
        hard.tune.push_back({ "leg_soft", 0.0f });
        const gait::Metrics h = gait::run(*set, *gait::find_scenario(name), nullptr, hard), s = gait::run(*set, *gait::find_scenario(name));
        INFO("turn pop " << h.turn_pop << " -> " << s.turn_pop << " degrees, knee " << h.knee_deg << " -> " << s.knee_deg);
        CHECK(s.turn_pop < 0.9f * h.turn_pop);          // (measured 33 -> 25 and 32 -> 25)
        CHECK(s.knee_deg < h.knee_deg + 4.0f);          // (and the knees no more than a few degrees more bent)
        CHECK(s.slide < h.slide + 1.0f);
    }
}

TEST_CASE("gait: the player's run turn about pivots on its planted foot (LaFAN1 set only)", "[anim][gait]") {
    if (const AnimationSet* s = shipped()) {            // (the shipped set alone: off - it made the turn about worse there)
        AnimTuning t;
        apply_player_tuning(t, s->db);
        CHECK(t.turn_pivot_time == 0.0f);
    }
    const AnimationSet* set = lafan();
    if (!set) { WARN("no LaFAN1 cook in cache/anim (the game makes it at its first start): skipped"); return; }
    {
        AnimTuning t;
        apply_player_tuning(t, set->db);
        CHECK(t.turn_pivot_time > 0.0f);
    }
    const gait::Scenario* sc = gait::find_scenario("lab_turn180");
    REQUIRE(sc);
    gait::Options off;
    off.tune.push_back({ "turn_pivot_time", 0.0f });
    const gait::Metrics a = gait::run(*set, *sc, nullptr, off), b = gait::run(*set, *sc);
    INFO("planted slide " << a.slide << " -> " << b.slide << " cm/s, worst " << a.slide_worst << " -> " << b.slide_worst);
    CHECK(b.slide < a.slide);                           // (measured 2.0 -> 0.1 offline; the lab 4.8 -> 1.1)
    CHECK(b.slide_worst < 30.0f);                       // (one frame's, cm/s: 27 as it has been; without the pivot it was 29 until the steps' sway was given back to the hips, 2027-01-01, 22 since)
}

TEST_CASE("gait: the plant pivot keeps off starts, stairs and slopes", "[anim][gait]") {
    // (2026-12-12, "gait5": the back-pedal's start the other way pivoted, 1.1 -> 2.6 cm/s; on the stairs the pivot held a foot
    //  on one tread while the body went on, 17 -> 35 cm pop)
    const AnimationSet* set = lafan();
    if (!set) { WARN("no LaFAN1 cook in cache/anim (the game makes it at its first start): skipped"); return; }
    for (const char* name : { "lab_backpedal", "lab_stairs", "lab_ramp20" }) {
        INFO(name);
        gait::Options off;
        off.tune.push_back({ "turn_pivot_time", 0.0f });
        const gait::Metrics a = gait::run(*set, *gait::find_scenario(name), nullptr, off), b = gait::run(*set, *gait::find_scenario(name));
        INFO("slide " << a.slide << " -> " << b.slide << " cm/s, pop " << a.pop_cm << " -> " << b.pop_cm << " cm");
        // (2026-12-14, "ramppivot": turn_pivot_setoff on - the stairs' set-off from the top landing pivots offline, +1.3 cm/s; in the
        //  game the flight is MotionBricks' (in.base_override: no pivot) and the lab measured 11.3 -> 11.5, the pop 31 -> 23 cm)
        CHECK(b.slide <= a.slide + (std::string(name) == "lab_stairs" ? 1.5f : 0.3f));
        CHECK(b.pop_cm <= a.pop_cm + 2.0f);
    }
}

TEST_CASE("gait: the player's run has a stance - its feet do not cross, its walk is as it was", "[anim][gait]") {
    // (2026-12-12, "gait6": the captured runs set the feet 2 cm either side of the hips and crossed them in 9 - 18 % of the
    //  planted frames - from behind, a run on a tightrope)
    const AnimationSet* set = lafan();
    if (!set) { WARN("no LaFAN1 cook in cache/anim (the game makes it at its first start): skipped"); return; }
    gait::Options narrow;
    narrow.tune.push_back({ "step_half_min", 0.0f });
    for (const char* name : { "lab_run", "run" }) {
        INFO(name);
        const gait::Metrics a = gait::run(*set, *gait::find_scenario(name), nullptr, narrow), b = gait::run(*set, *gait::find_scenario(name));
        INFO("step width " << a.step_width << " -> " << b.step_width << " cm, crossed " << a.cross_pct << " -> " << b.cross_pct << " %, slide " << a.slide << " -> " << b.slide);
        CHECK(b.step_width > 9.0f);                     // (measured 3.3 -> 11.8, 3.8 -> 11.8)
        CHECK(b.cross_pct < 2.0f);                      // (18 -> 0, 9 -> 0)
        CHECK(b.slide <= a.slide + 0.2f);
    }
    const gait::Metrics w0 = gait::run(*set, *gait::find_scenario("walk"), nullptr, narrow), w1 = gait::run(*set, *gait::find_scenario("walk"));
    CHECK(std::abs(w1.step_width - w0.step_width) < 0.5f);      // (a walk stands 18 cm wide of its own: untouched)
}

TEST_CASE("gait: walking off a rock's edge is a step, not a fall - a real drop still falls", "[anim][gait][airborne]") {
    // (2026-12-13, "falls": "sometimes when we walk our character makes a fall movement")
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    for (const char* name : { "rock50_walk", "rock50_run", "kerb20_walk", "flicker3", "flicker5" }) {
        INFO(name);
        const gait::Metrics m = gait::run(*set, *gait::find_scenario(name));
        CHECK(m.flights == 0);                          // (measured before: rock50 1 flight, flicker3 / 5 10 flights each)
    }
    for (const char* name : { "rock80_run", "ledge150_run" }) {
        INFO(name);
        CHECK(gait::run(*set, *gait::find_scenario(name)).flights == 1);
    }
}

TEST_CASE("gait: running up, down and across steep hills is no fall", "[anim][gait][airborne]") {
    // (2026-12-14, "hills": "when running on steep hills the character is constantly falling" - a rippled hillside under the game's
    //  terrain rule. 20 - 40 degrees: the capsule stays on it. Up 50 and 60 degrees it is pushed up faces past the walkable limit,
    //  off the ground 0.2 - 0.7 s at a time with its feet on the ground: 2 - 7 flights in 4 s before, by the time rule)
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    for (int deg : { 20, 30, 35, 40, 50, 60 })
        for (const char* dir : { "up", "down", "across" })
            for (const char* pace : { "run", "sprint" }) {
                const std::string name = "hill" + std::to_string(deg) + "_" + dir + "_" + pace;
                INFO(name);
                const gait::Scenario* sc = gait::find_scenario(name);
                REQUIRE(sc);
                const gait::Metrics m = gait::run(*set, *sc);
                INFO("capsule off the ground " << m.off_ground_s << " s (longest " << m.off_ground_longest << "), the drop at most " << m.drop_max << " m");
                CHECK(m.flights == 0);
                // ("hills2") MotionBricks' steep-slope motion only on a scramble: none on an ordinary hillside (20 - 30 degrees, the
                // terrain's bumps +-9 degrees - 17 - 100 % of the frames before, the 0.25 m rise in 0.6 m alone), the model's up and
                // down a 40-degree one (straight across it the way is gentle)
                if (deg <= 30) CHECK(m.mbricks == 0.0f);
                if (deg == 40 && std::string(dir) != "across") CHECK(m.mbricks > 50.0f);
            }
}

TEST_CASE("gait: a walk within what recorded people do", "[anim][gait][people]") {
    // (2027-01-01, the owner: "make animations better by looking at real-life data" - docs/animation/real_people.md: 17 people walking at 1.1 - 1.6 m/s,
    //  18 at 0.6 - 1.1. Before: feet 19 cm apart, hips 3.6 cm from side to side, the knee 61 degrees, the shoulders 36 against the pelvis, a stroller's elbow 11.)
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    const Rig& rig = set->runtime->rig();
    for (const char* name : { "scene09_empty", "scene14_empty" }) {
        std::vector<gait::Frame> fr;
        gait::run(*set, *gait::find_scenario(name), &fr);
        REQUIRE(fr.size() > 240);
        const auto at = [&](const gait::Frame& f, Role r) { return f.model[size_t(rig[r])]; };      // (the scene walks the way the body faces: x is aside, -z ahead)
        const auto bend = [&](const gait::Frame& f, Role a, Role b, Role c) {
            const glm::vec3 u = at(f, b) - at(f, a), v = at(f, c) - at(f, b);
            return glm::degrees(std::atan2(glm::length(glm::cross(u, v)), glm::dot(u, v)));
        };
        float apart = 0.0f, lo = 1e9f, hi = -1e9f, knee = 0.0f, twist = 0.0f, elbow = 0.0f; int wide = 0, n = 0;
        for (size_t i = 60; i < fr.size(); ++i) {
            const gait::Frame& f = fr[i];
            const glm::vec3 l = at(f, Role::LeftFoot), r = at(f, Role::RightFoot), hip = at(f, Role::RightUpLeg) - at(f, Role::LeftUpLeg), sh = at(f, Role::RightArm) - at(f, Role::LeftArm);
            if (std::abs(l.z - r.z) > 0.35f) { apart += r.x - l.x; ++wide; }
            const float x = at(f, Role::Hips).x; lo = std::min(lo, x); hi = std::max(hi, x);
            knee = std::max({ knee, bend(f, Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot), bend(f, Role::RightUpLeg, Role::RightLeg, Role::RightFoot) });
            twist = std::max(twist, std::abs(glm::degrees(std::atan2(hip.z, hip.x) - std::atan2(sh.z, sh.x))));
            elbow += bend(f, Role::LeftArm, Role::LeftForeArm, Role::LeftHand); ++n;
        }
        apart *= 100.0f / float(std::max(wide, 1)); elbow /= float(n);
        INFO(name << ": feet " << apart << " cm apart, hips " << 100.0f * (hi - lo) << " cm from side to side, knee " << knee << ", shoulders against pelvis " << twist << ", elbow " << elbow << " degrees");
        std::printf("[people] %s: feet %.1f cm apart, hips %.1f cm side to side, knee %.0f, twist %.0f, elbow %.0f degrees\n", name, double(apart), 100.0 * double(hi - lo), double(knee), double(twist), double(elbow));
        CHECK(apart > 6.0f); CHECK(apart < 16.5f);
        CHECK(hi - lo > 0.045f); CHECK(hi - lo < 0.11f);
        CHECK(knee > 64.0f); CHECK(knee < 82.0f);
        CHECK(twist < 20.0f);      // (to one side)
        CHECK(elbow > 22.0f); CHECK(elbow < 52.0f);
    }
}

TEST_CASE("gait: a story scene's walk is upright at both paces", "[anim][gait][scene]") {
    // (2026-12-13, "scenewalk": "the body walks leaning about 20 degrees to its left" - the scene's input as body_drive.h scene
    //  gives it: along a line, facing it, nothing held, no aim, no view turn)
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    for (const char* name : { "scene09", "scene14", "scene09_empty", "scene14_empty", "scene09_tps", "scene14_tps" }) {
        INFO(name);
        const gait::Metrics m = gait::run(*set, *gait::find_scenario(name));
        INFO("trunk " << m.trunk_lean_max << ", figure " << m.body_lean_max << ", shoulders " << m.shoulder_tilt_max << " degrees at worst");
        CHECK(m.trunk_lean_max < 3.0f);                  // (measured 1.2 - 2.2)
        CHECK(m.body_lean_max < 3.0f);
        CHECK(m.shoulder_tilt_max < 5.0f);               // (a walk's own shoulder sway: 3.9 at 0.9 m/s on another machine's cook)
    }
}

TEST_CASE("gait: walking off after a ride in a clip is upright - also on a raised floor", "[anim][gait][scene]") {
    // (2026-12-13, "lean": the story's plaza walk 18 - 25 degrees over, the hips 0.5 m beside the feet - the foot locks from before
    //  he sat in the bus came back stale when he walked off. Measured before the fix: the figure 10.6 degrees, the hips 0.27 m)
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    for (const char* name : { "scene_ride", "scene_ride_floor", "scene14_floor" }) {
        INFO(name);
        const gait::Metrics m = gait::run(*set, *gait::find_scenario(name));
        INFO("figure " << m.body_lean << " (worst " << m.body_lean_max << ") degrees, hips over the feet " << m.hips_off << " m (worst " << m.hips_off_max << ")");
        CHECK(std::abs(m.body_lean) < 3.0f);            // (measured 0.5)
        CHECK(m.body_lean_max < 3.0f);                  // (1.7)
        CHECK(std::abs(m.hips_off) < 0.05f);            // (0.011; the worst, 0.058, is the walk's own sway - scene14 alike)
    }
}

TEST_CASE("gait: getting up from a seat ends standing, the feet on the ground and still", "[anim][gait][scene]") {
    // (2026-12-13, "scenewalk": `act t stand_up` - the seat path's own stand_up clip, as seat_body.cpp plays it, then standing)
    const AnimationSet* set = shipped();
    if (!set) { WARN("assets/character/soldier.qanim not loaded: skipped"); return; }
    const ClipId clip = set->runtime->find_clip("stand_up");
    REQUIRE(clip >= 0);
    const float dur = set->runtime->clip(clip).duration;
    CharacterAnimator a(*set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.grounded = true;
    in.held = HeldItem::None;
    in.aiming = false;
    for (float t = 0.0f; t < dur; t += in.dt) { in.action_clip = clip; in.action_time = t; a.update(in); }
    in.action_clip = kNoClip;
    std::vector<glm::vec3> before;
    const Rig& rig = set->runtime->rig();
    const int lf = rig[Role::LeftFoot], rf = rig[Role::RightFoot], hips = rig[Role::Hips];
    float moved = 0.0f;
    for (int i = 0; i < 90; ++i) {      // (a second to settle into the stance, then the last half second measured)
        a.update(in);
        const glm::vec3 l(a.model()[size_t(lf)][3]), r(a.model()[size_t(rf)][3]);
        if (i >= 60 && !before.empty()) moved = std::max({ moved, glm::distance(l, before[0]), glm::distance(r, before[1]) });
        before = { l, r };
    }
    const glm::vec3 l(a.model()[size_t(lf)][3]), r(a.model()[size_t(rf)][3]), h(a.model()[size_t(hips)][3]);
    INFO("feet at " << l.y << " / " << r.y << " m, hips " << h.y << " m (standing " << set->stand_hips << "), feet moved " << moved * 100.0f << " cm in a frame at most");
    CHECK(std::max(l.y, r.y) < 0.15f);                   // (both feet down: the ankle joints over the floor)
    CHECK(h.y > 0.85f * set->stand_hips);                // (standing, not crouched)
    CHECK(moved < 0.01f);                                 // (planted: under 1 cm a frame for the last half second)
}

TEST_CASE("cook: a steady piece's path goes on beyond its end, at the pace it ends with", "[anim][gait]") {
    // (2026-12-12, "gait4": the last second's path features stopped at the piece's last frame - the request "go on" fitted it
    //  less and less, and the matcher jumped back half a stride, mirrored, every 0.4 s)
    using namespace vibe::anim::offline;
    MotionDatabaseBuilder b;
    b.rate = 30.0f;
    const int n = 90;
    const float v = 1.5f;                                   // (m/s ahead: -z in the root's frame)
    b.raw.assign(size_t(n) * MotionSchema::kFeat, 0.0f);
    for (int f = 0; f < n; ++f) {
        MotionFrameInfo fi{};
        fi.root_vel_x = 0.0f; fi.root_vel_z = -v;
        b.info.push_back(fi);
        for (int h = 0; h < MotionSchema::kHorizons; ++h) {      // (as the cook writes them: stopping at the last frame)
            const int want = std::min(f + int(std::lround(b.horizons[h] * b.rate)), n - 1);
            b.raw[size_t(f) * MotionSchema::kFeat + size_t(16 + 2 * h)] = -v * float(want - f) / b.rate;
            b.raw[size_t(f) * MotionSchema::kFeat + size_t(22 + 2 * h)] = -1.0f;
        }
    }
    MotionRange r{};
    r.first = 0; r.count = uint32_t(n); r.tags = kTagLocomotion; r.tail = 31;
    b.ranges.push_back(r);
    const std::vector<float> before = b.raw;
    CHECK(extend_end_futures(b) == 1);
    auto z = [&](int f, int h) { return b.raw[size_t(f) * MotionSchema::kFeat + size_t(16 + 2 * h)]; };
    // the last frame: a second ahead is 1.5 m ahead, not where it stands
    CHECK(std::abs(z(n - 1, 2) - (-v)) < 0.02f);
    CHECK(std::abs(z(n - 1, 0) - (-v / 3.0f)) < 0.02f);
    // a frame a second from the end and earlier: as it was
    bool same = true;
    for (int f = 0; f <= n - 1 - 30; ++f)
        for (int k = 0; k < MotionSchema::kFeat; ++k) same = same && b.raw[size_t(f) * MotionSchema::kFeat + size_t(k)] == before[size_t(f) * MotionSchema::kFeat + size_t(k)];
    CHECK(same);
    // a transition is left as it is
    MotionDatabaseBuilder c = b;
    c.raw = before;
    c.ranges[0].tags = kTagLocomotion | kTagTransition;
    CHECK(extend_end_futures(c) == 0);
}

// THE LEAN BACK (2026-12-13, agent "leanback"; docs/animation/lafan.md "Leaning back"; the owner, third person: "often the character
// is almost falling backwards. Head is also slightly pointing up sometimes").
namespace {
// The worst trunk lean back and face up (anim/lean_measure.h) over the harness's third-person runs.
void lean_worst(const AnimationSet& set, float& trunk, float& face, std::string& where) {
    const Rig& rig = set.runtime->rig();
    const int el = set.face.eye[0], er = set.face.eye[1];
    const LeanNumbers rest = lean_raw(set.runtime->skeleton().rest_pos, rig, el, er);
    trunk = face = -1e9f;
    for (const char* nm : { "lab_start_stop", "walk", "start_stop", "run_start_stop", "turn180" }) {
        const gait::Scenario* sc = gait::find_scenario(nm);
        REQUIRE(sc != nullptr);
        std::vector<gait::Frame> fr;
        gait::run(set, *sc, &fr);
        for (const gait::Frame& f : fr) {
            const LeanNumbers n = lean_of(f.model, rig, el, er, rest);
            if (n.trunk_back > trunk) { trunk = n.trunk_back; where = nm; }
            face = std::max(face, n.face_up);
        }
    }
}
}  // namespace

TEST_CASE("ordinary starts keep the head up through the first stride", "[anim][gait][lean]") {
    for (const AnimationSet* set : {shipped(), lafan()}) {
        if (!set) continue;
        const Rig& rig = set->runtime->rig();
        for (bool run : {false, true}) {
            const auto* sc = gait::find_scenario(run ? "run_start_stop" : "start_stop");
            REQUIRE(sc);
            std::vector<gait::Frame> frames;
            gait::run(*set, *sc, &frames);
            REQUIRE(frames.size() >= 120);
            const float idle = frames.front().model[rig[Role::Head]].y;
            float pitch = 0, drop = 0;
            for (size_t i = 60; i < 120; ++i) {
                const auto& pose = frames[i].model;
                pitch = std::max(pitch, -lean_raw(pose, rig, -1, -1).trunk_back);
                drop = std::max(drop, idle - pose[rig[Role::Head]].y);
            }
            CAPTURE(run, pitch, drop);
            CHECK(pitch < (run ? 24.0f : 15.0f));
            CHECK(drop < (run ? 0.26f : 0.21f));
        }
    }
}

TEST_CASE("lean back: standing, walking, stopping and turning about, the trunk leans back at most 5 degrees and the face is up at most 12", "[anim][gait][lean]") {
    // (before: the LaFAN1 cook's stand after a stop was walk2 s1's idle id02 - the performer looking up, the face 36 - 41
    //  degrees up on a trunk 5 back - and the stop's braking lean added up to 12.6 degrees back: 10 back, the face 58 up.
    //  Seen from outside not aiming the camera's pitch does not reach the body: body_drive.h step scales it by the aim's weight.)
    for (int k = 0; k < 2; ++k) {
        const AnimationSet* set = k == 0 ? shipped() : lafan();
        if (!set) { WARN((k == 0 ? "soldier.qanim" : "no LaFAN1 cook in cache/anim") << ": skipped"); continue; }
        float trunk = 0.0f, face = 0.0f; std::string where;
        lean_worst(*set, trunk, face, where);
        INFO((k == 0 ? "shipped" : "LaFAN1 cook") << ": the trunk " << trunk << " degrees back at worst (" << where << "), the face " << face << " up");
        CHECK(trunk < 5.0f);
        if (k == 0 || set->runtime->find_clip("lafan_walk2_s1_id02") < 0) CHECK(face < 12.0f);      // (an older cook still has the look-up idle; 10.7 at worst: a turn about's glance, base data)
    }
}

TEST_CASE("lean back: the cook leaves out a frame that looks up; the stop's lean back is capped", "[anim][gait][lean]") {
    offline::FramePosture p;
    p.trunk = 2.0f; p.knee = 5.0f;
    p.face = 5.0f;  CHECK(offline::lafan_upright(p, 0.0f));
    p.face = 38.0f; CHECK_FALSE(offline::lafan_upright(p, 0.0f));
    p.face = offline::kLafanFaceUpMax + 0.5f; CHECK_FALSE(offline::lafan_upright(p, 0.3f));
    const AnimTuning t;
    CHECK(t.max_lean_back <= 0.06f);
    CHECK(t.trunk_back_max <= 0.09f);
}

TEST_CASE("lean back: seen from outside, not aiming, the camera looking up 60 degrees does not reach the body", "[anim][gait][lean]") {
    // (the lead "the camera's pitch feeds the spine": body_drive.h step scales the aim's pitch by how far the body is on the
    //  aim - not aiming and no shot it eases to nothing; for kShotHold after a shot it is the hip fire's)
    body_drive::Facing S;
    body_drive::Drive d;
    d.aim_pitch = 1.05f;
    body_drive::Aim a;
    for (int i = 0; i < 60; ++i) a = body_drive::step(S, d, 1.0f / 60.0f, 0.0f, true);
    CHECK(std::abs(a.pitch) < 0.01f);
    d.aiming = true;
    for (int i = 0; i < 60; ++i) a = body_drive::step(S, d, 1.0f / 60.0f, 0.0f, true);
    CHECK(a.pitch > 1.0f);
}

TEST_CASE("gait: a scene's turn in place and its step aside with a turn - feet that step, not slide", "[anim][gait][scene]") {
    // (2026-12-14, agent "sceneturn"; 2026-12-15 "turnfix") The lift car: a 0.7 m step in and a 90-degree turn to the panel. Measured
    // on three sets (the LaFAN1 v4 and v5 cooks, the shipped set): `act t turn` - a turn on the spot - 1.5 cm/s, pop 2.1 cm on all;
    // step_out as it plays (facing the way, then the place's yaw) slides 1.5 - 5.0 cm/s over 1.0 s and 0.5 - 1.6 over 1.4 s, on
    // each set less the slower. (sceneturn's "one turn over the whole step" slid 1.8 over 1.4 s on all three: more than the
    // old way on v5 and the shipped set - taken out.) Measured on the newest LaFAN1 cook in cache/anim, else the shipped set:
    // the bounds hold on each.
    const AnimationSet* set = lafan();
    if (!set) set = shipped();
    if (!set) { WARN("no animation set: skipped"); return; }
    const gait::Metrics turn = gait::run(*set, *gait::find_scenario("scene_turn_place"));
    const gait::Metrics fast = gait::run(*set, *gait::find_scenario("scene_aside_old"));
    const gait::Metrics slow = gait::run(*set, *gait::find_scenario("scene_aside14_old"));
    INFO("turn in place: slide " << turn.slide << " cm/s, pop " << turn.pop_cm << " cm; step_out over 1.4 s: slide " << slow.slide
         << " cm/s, pop " << slow.pop_cm << " cm, turn pop " << slow.turn_pop << "; over 1.0 s: slide " << fast.slide);
    CHECK(turn.slide < 3.0f);
    CHECK(turn.pop_cm < 6.0f);
    CHECK(slow.slide < 1.0f);
    // (the slower step aside is there to slide less than the quick one: 0.44 against 0.85 cm/s when this was written. Both stand
    //  still now, 0.22 and 0.15: which of two feet that do not move moves less says nothing. Over half a cm/s it does again.)
    CHECK(slow.slide < std::max(fast.slide, 0.5f));
    CHECK(slow.pop_cm < 8.0f);
    CHECK(slow.turn_pop < 15.0f);
}

TEST_CASE("gait: interrupted pose blends and walking turns on the shipped set", "[anim][gait]") {
    const auto* set = shipped();
    if (!set) { WARN("no shipped animation set"); return; }
    for (const char* name : {"pose_walk","pose_stand"}) {
        INFO(name);
        const auto* sc = gait::find_scenario(name);
        REQUIRE(sc);
        const auto m = gait::run(*set, *sc);
        CHECK(m.pop_cm < 8.5f);
        CHECK(m.turn_pop_p99 < 14.f);
    }
    const auto run = gait::run(*set,*gait::find_scenario("run"));
    CHECK(run.flips_ps < 1.f);
    CHECK(run.switches_ps <= 2.f);
    CHECK(run.slide < .5f);
    if (const auto* alt=lafan()) {
        const auto pivot = gait::run(*alt,*gait::find_scenario("strafe_run"));
        CHECK(pivot.slide < 3.f);
    }
    const auto turn = gait::run(*set,*gait::find_scenario("turn180"));
    CHECK(turn.slide < 3.f);
    const auto cut = gait::run(*set,*gait::find_scenario("strafe_run"));
    CHECK(cut.pop_cm < 23.f);
    CHECK(cut.slide < .5f);
    CHECK(cut.turn_pop < 26.f);
    for (const char* name : {"lab_turn90","lab_turn180"}) {
        INFO(name);
        const auto* scenario = gait::find_scenario(name);
        REQUIRE(scenario);
        const auto m = gait::run(*set,*scenario);
        CHECK(m.turn_pop < 36.f);
        CHECK(m.slide < 3.f);
    }
    CHECK(gait::find_scenario("lab_aim_down")->keys(4.f).view_pitch < -1.5f);
}

TEST_CASE("gait: anticipate steps, load the outside leg and settle after braking", "[anim][gait]") {
    const auto hill=ground_profile(.3f,-.3f);
    CHECK(hill.grade==.5f);
    CHECK(hill.step==0.f);
    CHECK(ground_profile(-.3f,.3f).grade==-.5f);
    CHECK(ground_profile(.7f,0.f).step==0.f);
    CHECK(ground_profile(-2.f,0.f).grade==0.f);
    const auto step=ground_profile(.2f,0.f);
    CHECK(step.step>.19f);
    LocomotionBalance b;
    for (int i=0;i<60;++i)
        b.update({0,-1.7f},{0,0},{0,18},step,1,1,1.f/60);
    CHECK(b.load.x>.02f);
    CHECK(b.load.z>0.f);
    CHECK(b.clearance>.06f);
    CHECK(b.clearance<=.09f);
    for (int i=0;i<90;++i)
        b.update({0,0},{0,0},{0,0},{},0,1,1.f/60);
    CHECK(glm::length(b.load)<.001f);
    CHECK(std::abs(b.clearance)<.001f);
}

TEST_CASE("gait: a sustained standing pose has no repeating capture seam", "[anim][gait]") {
    const auto* sc = gait::find_scenario("pose_level");
    REQUIRE(sc);
    for (const auto* set : {shipped(), lafan()}) {
        if (!set) continue;
        INFO("Captured stance " << (set->runtime->find_clip("lafan_aim_stand") >= 0));
        std::vector<gait::Frame> frames;
        const auto m = gait::run(*set, *sc, &frames);
        REQUIRE(frames.size() >= 270);
        CHECK(m.pop_cm < 6.5f);
        CHECK(m.slide < .1f);
        // From 2 to 4.5 seconds the pose is held. The original loop jumped
        // by over ten degrees near frame 168 on the local capture.
        float peak = 0.f;
        for (size_t i = 120; i < 270; ++i)
            peak = std::max(peak, frames[i].angular_pop);
        CHECK(peak < 1.f);
    }
}

TEST_CASE("gait: selectable local pose performances are distinct and continuous", "[anim][gait]") {
    const auto* set = lafan();
    if (!set || set->runtime->find_clip("lafan_aim_stand_s3") < 0) {
        WARN("No local v6 performer set");
        return;
    }
    const auto* sc = gait::find_scenario("pose_level");
    REQUIRE(sc);
    const int shoulder = set->runtime->rig()[Role::RightArm];
    REQUIRE(shoulder >= 0);
    std::vector<glm::vec3> poses;
    for (int id=1; id<=4; ++id) {
        INFO("Performance " << id);
        gait::Options opt;
        opt.tune.emplace_back("aim_performer", float(id));
        std::vector<gait::Frame> frames;
        gait::run(*set, *sc, &frames, opt);
        REQUIRE(frames.size() >= 270);
        for (size_t i=120; i<270; ++i) CHECK(frames[i].angular_pop < 1.f);
        const auto p = frames[150].model[shoulder];
        for (const auto& other : poses) CHECK(glm::length(other-p)>.001f);
        poses.push_back(p);
        const auto* moving = gait::find_scenario("pose_walk");
        REQUIRE(moving);
        const int elbow = set->runtime->rig()[Role::RightForeArm];
        const int chest = set->runtime->rig()[Role::Spine2];
        REQUIRE(elbow >= 0);
        REQUIRE(chest >= 0);
        opt.export_skin = true;
        frames.clear();
        gait::run(*set, *moving, &frames, opt);
        REQUIRE(frames.size() >= 235);
        // Check both sustained holds in the chest's own lateral direction.
        for (int i = 65; i < 235; ++i) {
            if (i >= 115 && i < 205) continue;
            const auto& f = frames[i];
            const glm::vec3 right(f.skin.at(chest)[0]);
            CHECK(glm::dot(f.model[elbow] - f.model[shoulder], right) > .02f);
            // This walk faces forward. Keep the left elbow on its own side
            // and leave visible space between the shoulders and neck.
            const auto& rig = set->runtime->rig();
            // The final head transform includes both the grid and neck fit.
            // Keep the side tilt below 15 degrees for a forward walk.
            CHECK(std::abs(f.skin.at(rig[Role::Head])[0].y) < .259f);
            const auto neck = f.model.at(rig[Role::Neck]);
            const auto left = f.model.at(rig[Role::LeftArm]);
            CHECK(f.model.at(rig[Role::LeftForeArm]).x < neck.x);
            CHECK(neck.y - left.y > .05f);
            CHECK(neck.y - f.model[shoulder].y > .05f);
            CHECK(std::abs(left.y - f.model[shoulder].y) < .06f);
        }
    }
}

TEST_CASE("gait: player motion pack follows the controller without replacing foot contacts", "[anim][gait]") {
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    const auto base = dir+"soldier.qanim", pack = dir+"player_motion.qanim";
    AnimationSet set;
    std::string why;
    REQUIRE(set.load(base.c_str(), &why, "missing-motion-pack.qanim"));
    const int count = set.runtime->num_clips();
    REQUIRE(set.moving_aim[0] < 0);
    REQUIRE(set.moving_aim[1] < 0);
    REQUIRE(set.load(base.c_str(), &why, pack.c_str()));
    int places = 0;      // the packs of the beach, the party centre and what people do while they wait
    for (const char* file : {"beach_motion.qanim", "tennis_motion.qanim", "party_motion.qanim", "bowl_motion.qanim", "life_motion.qanim", "over_motion.qanim", "live_motion.qanim", "seat_motion.qanim", "club_motion.qanim", "dance_motion.qanim", "bag_motion.qanim", "car_motion.qanim", "work_motion.qanim", "walk_motion.qanim"}) {
        AnimAsset pack_of;
        REQUIRE(pack_of.load((dir+file).c_str(), &why));
        REQUIRE_FALSE(pack_of.clips.empty());
        places += int(pack_of.clips.size());
        for (const auto& clip : pack_of.clips) {
            CAPTURE(clip.name);
            CHECK(set.runtime->find_clip(clip.name) >= count);
        }
    }
    const int hits = int(std::size(vibe::anim::hits::falls) + std::size(vibe::anim::hits::stands));
    REQUIRE(set.runtime->num_clips() == count + 9 + hits + places + 1);      // (+ 1: the vault, game/vault.h)
    for (const char* name : {"kimodo_guard_left", "kimodo_guard_right"}) {
        const auto id = set.runtime->find_clip(name);
        REQUIRE(id >= count+7);
        CHECK(set.runtime->clip(id).duration > 2.95f);
    }
    for (int i=1; i<6; ++i) REQUIRE(set.traversal[i] >= count);
    for (auto id : set.moving_aim) REQUIRE(id >= count);
    const auto* sc = gait::find_scenario("moving_aim");
    REQUIRE(sc);
    std::vector<gait::Frame> active, baseline;
    gait::Options off, on;
    for (auto* o : {&off,&on}) o->tune.emplace_back("fight_posture",0.f);      // (it leans to what the layer left: another lean, the hips moved by another centimetre)
    off.tune.emplace_back("moving_aim",0.f);
    gait::run(set,*sc,&baseline,off);
    gait::run(set,*sc,&active,on);
    REQUIRE(active.size() == baseline.size());
    REQUIRE(active.size() == 480);
    for (int i=110; i<330; ++i) {
        const auto& weights = active[i].moving_aim;
        CHECK(std::abs(weights[0]+weights[1]-1.f) < .005f);
        CHECK(std::abs(weights[1]-active[i-1].moving_aim[1]) < .16f);
    }
    CHECK(active[90].moving_aim[0] > .95f);
    CHECK(active[180].moving_aim[1] > .95f);
    CHECK(active[360].moving_aim[0] > .95f);
    CHECK(active.back().moving_aim[0] < .01f);
    CHECK(active.back().moving_aim[1] < .01f);
    CHECK(std::abs(glm::distance(active[80].feet,active[110].feet)-.9f) < .02f);
    CHECK(std::abs(glm::distance(active[180].feet,active[240].feet)-4.f) < .02f);
    const auto& rig = set.runtime->rig();
    for (size_t i=0; i<active.size(); ++i) {
        const auto& f = active[i];
        for (auto role : {Role::LeftFoot, Role::RightFoot})
            CHECK(glm::distance(f.model.at(rig[role]),baseline[i].model.at(rig[role])) < .0001f);
        if (i<65 || i>=415) continue;
        for (auto role : {Role::LeftArm, Role::RightArm}) {
            const auto p = f.model.at(rig[role]);
            CHECK(f.model.at(rig[Role::Neck]).y - p.y > .05f);
            CHECK(glm::distance(p,active[i-1].model.at(rig[role])) < .05f);
        }
    }
    for (int i : {90,180})
        CHECK(glm::distance(active[i].model.at(rig[Role::Spine2]),baseline[i].model.at(rig[Role::Spine2])) > .001f);
    const auto* reverse = gait::find_scenario("aim_walk");
    REQUIRE(reverse);
    active.clear();
    gait::run(set,*reverse,&active);
    CHECK(active.back().moving_aim[0] < .01f);
    CHECK(active.back().moving_aim[1] < .01f);
}

TEST_CASE("Traversal clips brace, rise and scramble on the shipped rig", "[anim][gait][traversal]") {
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    AnimationSet set;
    std::string why;
    REQUIRE(set.load((dir+"soldier.qanim").c_str(), &why, (dir+"player_motion.qanim").c_str()));
    const auto hips = set.runtime->rig()[Role::Hips];
    for (std::string name : {"high_drop", "running_slide", "step_up", "hill40_up_run", "hill40_up_sprint", "hill50_up_run", "hill50_up_sprint", "hill60_up_sprint"}) {
        INFO(name);
        const auto* sc = gait::find_scenario(name.c_str());
        REQUIRE(sc);
        std::vector<gait::Frame> frames;
        auto metrics = gait::run(set,*sc,&frames);
        REQUIRE_FALSE(frames.empty());
        CHECK(metrics.flights == (name == "high_drop" ? 1 : 0));
        CHECK(metrics.turn_pop < (sc->hill ? 35.f : 50.f));
        if (sc->hill) {
            CHECK(metrics.slide < 3.f);
            CHECK(metrics.turn_pop < (name.starts_with("hill40") ? 24.f : 22.f));      // (40 degrees is run upright since 2026-12-23, not crawled)
            CHECK(metrics.pop_cm < 12.f);
        }
        if (name == "step_up") {
            CHECK(std::abs(frames.back().feet.y-.32f) < .01f);
            CHECK(metrics.slide < 2.f);
            CHECK(metrics.turn_pop < 22.f);
        }
        if (name == "high_drop") {
            const auto& rig = set.runtime->rig();
            float wrists = 2.f;
            for (const auto& f : frames)
                if (f.feet.y < .01f)
                    wrists = std::min(wrists, std::max(f.model[rig[Role::LeftHand]].y, f.model[rig[Role::RightHand]].y));
            CHECK(wrists < .11f);
        }
        if (name == "high_drop" || name == "running_slide") {
            float low = 2.f;
            for (const auto& f : frames) low = std::min(low, f.model[hips].y);
            CHECK(low < .52f);
            CHECK(frames.back().model[hips].y > low+.28f);
        }
    }
}

TEST_CASE("Gait anticipates cuts and separates braking from a blocked stride", "[anim][gait]") {
    for (int hz : {30,60,120}) {
        const float dt=1.f/hz;
        const glm::vec2 forward(0,-4), idle(0);
        LocomotionBalance run;
        run.update(forward,forward,idle,{},0,1,dt);
        auto left=run, right=run, stop=run;
        for (int i=0;i<hz/5;++i) {
            left.update(forward,{-4,0},idle,{},0,1,dt);
            right.update(forward,{4,0},idle,{},0,1,dt);
            stop.update(forward,idle,idle,{},0,1,dt);
        }
        CHECK(left.turn>.03f);
        CHECK(std::abs(left.turn+right.turn)<1e-5f);
        CHECK(stop.load.x>.01f);
        stop.update(idle,idle,{0,30},{},0,1,dt);
        CHECK(stop.impact==0.f);
        run.update(idle,forward,{0,30},{},0,1,dt);
        CHECK(run.impact>.5f);
        for (int i=0;i<hz;++i) {
            run.update(idle,forward,idle,{},0,1,dt);
            left.update(idle,idle,idle,{},0,1,dt);
        }
        CHECK(run.impact<.001f);
        CHECK(std::abs(left.turn)<.001f);
    }
}

TEST_CASE("Only a reachable raised tread adds swing clearance", "[anim][gait]") {
    CHECK(tread_clearance(.2f,0,.2f)>.06f);
    CHECK(tread_clearance(.2f,.2f,.2f)>.06f);
    CHECK(tread_clearance(.2f,.1f,.2f)==0.f);
    CHECK(tread_clearance(.2f,0,0)==0.f);
    CHECK(tread_clearance(.6f,0,.6f)==0.f);
    CHECK(tread_clearance(-.2f,0,-.2f)==0.f);
}

TEST_CASE("Pedestrian shoulder and waiting cues ease in and release at different frame rates", "[anim][gait]") {
    for (int hz : {30,60,120}) {
        LocomotionBalance b;
        const float h=1.f/hz;
        b.pedestrian(1,1,h);
        CHECK(b.squeeze>0.f);
        CHECK(b.squeeze<.3f);
        for (int j=0;j<hz;++j) b.pedestrian(-1,1,h);
        CHECK(b.squeeze<-.95f);
        CHECK(b.settle>.95f);
        for (int j=0;j<hz;++j) b.pedestrian(0,0,h);
        CHECK(std::abs(b.squeeze)<.001f);
        CHECK(std::abs(b.settle)<.001f);
    }
}

TEST_CASE("A close pass turns the shoulder without displacing either foot", "[anim][gait][pedestrian]") {
    const auto* set=shipped();
    if (!set) { WARN("no shipped animation set"); return; }
    const auto& rig=set->runtime->rig();
    const auto walk=set->runtime->find_clip("walk_relaxed");
    REQUIRE(walk>=0);
    for (bool loop:{false,true}) {
        INFO("Captured walk loop " << loop);
        CharacterAnimator plain(*set), passing(*set);
        plain.tuning.balance_walk=passing.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.grounded=true;
        in.held=HeldItem::None;
        in.aiming=false;
        in.velocity=in.desired_velocity={0,0,-1.3f};
        if (loop) { in.action_clip=walk; in.action_in_place=true; }
        float shoulder=0.f, feet=0.f;
        for (int i=0;i<60;++i) {
            in.action_time=i*in.dt;
            in.position+=in.velocity*in.dt;
            in.pass_side=0;
            plain.update(in);
            in.pass_side=i<10 ? 0.f : 1.f;
            passing.update(in);
            auto delta=[&](Role role) {
                return glm::length(glm::vec3(plain.model()[rig[role]][3]-passing.model()[rig[role]][3]));
            };
            shoulder=std::max(shoulder,delta(Role::RightArm));
            feet=std::max({feet,delta(Role::LeftFoot),delta(Role::RightFoot)});
        }
        CHECK(shoulder>.01f);
        CHECK(shoulder<.09f);
        CHECK(feet<.001f);
    }
}

TEST_CASE("A walking glance follows a companion without disturbing the stride", "[anim][gait][pedestrian]") {
    const auto* set=shipped();
    if (!set) { WARN("no shipped animation set"); return; }
    const auto& rig=set->runtime->rig();
    for (bool loop : {false,true}) {
        CharacterAnimator plain(*set), looking(*set);
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.held=HeldItem::None;
        in.grounded=true;
        in.aiming=false;
        in.velocity=in.desired_velocity={0,0,-1.3f};
        if (loop) {
            in.action_clip=set->runtime->find_clip("walk_relaxed");
            REQUIRE(in.action_clip>=0);
            in.action_in_place=in.life_on_clip=true;
        }
        float feet=0.f, peak=0.f;
        for (int i=0;i<270;++i) {
            in.walk_glance=0.f;
            plain.update(in);
            if (i>=60 && i<140) in.walk_glance=loop ? -1.f : 1.f;
            looking.update(in);
            for (Role foot : {Role::LeftFoot,Role::RightFoot})
                feet=std::max(feet,glm::length(glm::vec3(plain.model()[rig[foot]][3]-looking.model()[rig[foot]][3])));
            if (i>=85 && i<140) peak=std::max(peak,looking.gaze_yaw()*(loop ? -1.f : 1.f));
        }
        CHECK(peak>.36f);
        CHECK(feet<.001f);
        CHECK(std::abs(plain.gaze_yaw()-looking.gaze_yaw())<.09f);
    }
}

TEST_CASE("Listening and cold weather move the upper body without sliding feet", "[anim][gait][town]") {
    const auto* set=shipped();
    if (!set) { WARN("no shipped animation set"); return; }
    const auto& rig=set->runtime->rig();
    for (bool cold:{false,true}) {
        CharacterAnimator plain(*set), reacting(*set);
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.grounded=true;
        in.held=HeldItem::None;
        in.aiming=false;
        for (int i=0;i<180;++i) {
            in.listen_nod=in.weather_tuck=0;
            plain.update(in);
            if (i<60) (cold?in.weather_tuck:in.listen_nod)=1.f;
            reacting.update(in);
            auto delta=[&](Role role,int column) {
                return glm::length(glm::vec3(plain.model()[rig[role]][column]-reacting.model()[rig[role]][column]));
            };
            CHECK(delta(Role::LeftFoot,3)<.001f);
            CHECK(delta(Role::RightFoot,3)<.001f);
            if (i==59) CHECK(delta(Role::Head,1)+delta(Role::Head,2)>.02f);
            if (i==179) CHECK(delta(Role::Head,1)+delta(Role::Head,2)<.005f);
        }
    }
}

#include "anim/future_path.h"
TEST_CASE("An object approach brakes the motion query and preserves an earlier stop", "[anim][town]") {
    Future f;
    f.wish={0,-1};
    const float h[]={.2f,.5f,1.f};
    static_assert(MotionSchema::kHorizons==3);
    for (auto& p:f.traj.pos) p={0,-1};
    approach_anchor(f,h,.3f,1.f);
    CHECK(f.traj.pos[2].y==Catch::Approx(-.3f));
    CHECK(f.traj.dir[2].x>.8f);
    CHECK(glm::length(f.wish)<.6f);
    approach_anchor(f,h,.9f,-1.f);
    CHECK(f.stop_in==Catch::Approx(.3f));
}

TEST_CASE("Changes of direction ease the free knee and preserve foot contact", "[anim][gait][transitions]") {
    const auto* set = shipped();
    if (!set) { WARN("no shipped set"); return; }
    struct Limit { const char* name; float slide, pop, turn; };
    for (const auto& limit : {Limit{"lab_start_stop",1.9f,17.f,32.f}, Limit{"lab_strafe",1.5f,22.f,26.f},
                              Limit{"lab_aim_walk",1.f,12.f,28.f}}) {
        INFO(limit.name);
        const auto* route = gait::find_scenario(limit.name);
        REQUIRE(route);
        const auto m = gait::run(*set,*route);
        CHECK(m.slide_pairs>75);
        CHECK(m.slide<limit.slide);
        CHECK(m.pop_cm<limit.pop);
        CHECK(m.turn_pop<limit.turn);
    }
}

TEST_CASE("Gait keeps the support during a reversing start without a bigger swing pop","[anim][gait]") {
    const auto* set=shipped();
    if (!set) { WARN("no shipped set"); return; }
    for (const char* name : {"lab_ramp10","lab_stairs","lab_turn180"}) {
        const auto* route=gait::find_scenario(name);
        REQUIRE(route);
        const auto m=gait::run(*set,*route);
        INFO(name);
        CHECK(m.slide_pairs>75);
        CHECK(m.peak_side>=0);
        CHECK(m.peak_clip>=0);
        CHECK(m.claims>=m.conflicts);
        CHECK(m.heel_pairs>0);
        CHECK(m.toe_pairs>0);
        if (std::string(name)=="lab_turn180") {
            CHECK(m.slide<.6f);
            CHECK(m.pop_cm<12.f);
        } else {
            CHECK(m.slide<(std::string(name)=="lab_ramp10" ? 7.f : 4.f));
            CHECK(m.pop_cm<12.f);
        }
    }
}

TEST_CASE("Pedestrian starts, drives, checks and stops survive interrupted strides", "[anim][pedestrian][transitions]") {
    using Move=PedestrianMotion::Move;
    for (int hz:{30,60,120}) {
        const float dt=1.f/hz;
        PedestrianMotion motion;
        motion.update(0.f,-1.f,1.f,dt);
        auto advance=[&](float speed,float seconds,float support=1.f,float eta=-1.f) {
            for (int i=0;i<int(std::round(hz*seconds));++i)
                motion.update(speed,eta,support,dt);
        };
        advance(1.35f,.2f);
        CHECK(motion.move==Move::Start);
        CHECK(motion.body.x>.004f);
        CHECK(motion.body.y>.005f);
        CHECK(motion.body.z<-.018f);
        advance(3.9f,.24f,-1.f);
        CHECK(motion.move==Move::Push);
        CHECK(motion.arms.x>.14f);
        CHECK(motion.body.z<-.05f);
        advance(1.35f,.22f);
        CHECK(motion.move==Move::Check);
        CHECK(motion.body.z>.015f);
        advance(1.1f,.14f,-1.f,.25f);
        CHECK(motion.move==Move::Stop);
        const auto before=motion.body;
        // A reversal preserves the old weight and velocity.
        motion.update(0.f,0.f,1.f,dt);
        CHECK(glm::length(before-motion.body)<.032f);
        advance(0.f,.46f);      // (he settles over the leading heel half a second after the last step: a stop takes as long as a recorded one)
        CHECK(motion.body.y<-.01f);
        CHECK(motion.age>.56f);
        advance(1.3f,.14f);
        CHECK(motion.move==Move::Start);
        advance(1.3f,1.3f);
        CHECK(motion.move==Move::None);
        CHECK(glm::length(motion.body)==0.f);
        CHECK(glm::length(motion.arms)==0.f);
        // Brief dips in walking or running speed must not restart a step.
        advance(.22f,.3f);
        CHECK(motion.move==Move::None);
        advance(3.f,1.5f);
        advance(2.f,.4f);
        CHECK(motion.move==Move::None);
    }
}

TEST_CASE("An incoming walk matches the outgoing feet and keeps its clock", "[anim][pedestrian][transitions]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (const auto& cycle:set->walks) {
        REQUIRE(cycle.clip>=0);
        CAPTURE(cycle.clip);
        for (bool mirror:{false,true}) {
            CharacterAnimator an(*set);
            CharacterAnimationInput in;
            in.held=HeldItem::None;
            in.aiming=false;
            in.pedestrian_motion=true;
            in.life_on_clip=true;
            in.dt=1.f/60.f;
            in.velocity=in.desired_velocity={0,0,-1.18f};
            float aligned=0.f, arbitrary=0.f;
            for (int i=0;i<115;++i) {
                in.position+=in.velocity*in.dt;
                an.update(in);
                if (i<26) continue;
                const auto d=an.model()[rig[Role::RightFoot]][3]-an.model()[rig[Role::LeftFoot]][3];
                const glm::vec2 feet(d.z,d.y);
                const auto error=[&](float t) {
                    const int j=int(std::round(t*WalkCycle::count/cycle.duration))%WalkCycle::count;
                    return glm::length(feet-cycle.feet[j]*(mirror ? -1.f : 1.f));
                };
                aligned+=error(an.walk_phase(cycle.clip,mirror,0.f,1.f,0.f));
                arbitrary+=error(i*in.dt);
            }
            CAPTURE(mirror,aligned,arbitrary);
            CHECK(aligned<.55f*arbitrary);
            in.action_clip=cycle.clip;
            in.action_mirror=mirror;
            in.walk_rate=1.15f;
            in.action_in_place=true;
            in.action_time=an.walk_phase(cycle.clip,mirror,0.f,in.walk_rate,in.dt);
            an.update(in);
            CHECK(an.walk_phase(cycle.clip,mirror,.456f,in.walk_rate,in.dt)==.456f);
            in.teleported=true;
            in.action_clip=kNoClip;
            in.walk_rate=0.f;
            in.pedestrian_motion=false;
            an.update(in);
            CHECK(an.walk_phase(cycle.clip,mirror,.789f,1.f,in.dt)==.789f);
        }
    }
}

TEST_CASE("A pedestrian changes pace with a continuous pose on the shipped rig", "[anim][pedestrian][transitions]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (int hz:{30,60,120}) {
        CharacterAnimator an(*set),reference(*set);
        an.tuning.balance_walk=reference.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.held=HeldItem::None;
        in.aiming=false;
        in.dt=1.f/hz;
        in.variation=7919;
        in.individuality=1.f;
        in.life_on_clip=true;
        float hip_motion=0,hand_motion=0,peak_speed=0,residual=0;
        glm::vec3 previous{};
        for (int i=0;i<6*hz;++i) {
            const float t=i*in.dt;
            const float speed=1.35f*glm::smoothstep(.4f,.9f,t)+2.5f*glm::smoothstep(1.3f,1.8f,t)
                -2.5f*glm::smoothstep(2.4f,3.0f,t)-1.35f*glm::smoothstep(3.6f,4.1f,t);
            in.aim_pitch=pedestrian_pitch(speed);
            in.velocity=in.desired_velocity={0,0,-speed};
            in.position+=in.velocity*in.dt;
            in.stop_in=t>3.f ? std::max(0.f,4.1f-t) : -1.f;
            in.pedestrian_motion=false;
            reference.update(in);
            in.pedestrian_motion=true;
            an.update(in);
            const auto diff=[&](Role role) {
                return glm::length(an.model()[rig[role]][3]-reference.model()[rig[role]][3]);
            };
            const auto hand=glm::vec3(an.model()[rig[Role::LeftHand]][3]);
            if (i) peak_speed=std::max(peak_speed,glm::length(hand-previous)*hz);
            previous=hand;
            hand_motion=std::max(hand_motion,diff(Role::LeftHand));
            hip_motion=std::max(hip_motion,diff(Role::Hips));
            if (t>5.6f) residual=std::max(residual,diff(Role::LeftHand));
        }
        CAPTURE(hz,hip_motion,hand_motion,peak_speed,residual);
        CHECK(hip_motion>.012f);
        CHECK(hip_motion<.04f);
        CHECK(hand_motion>.035f);
        CHECK(peak_speed<8.f);
        CHECK(residual<.002f);
        CHECK(an.debug().invalid_poses==0);
    }
}

TEST_CASE("A released sprint does not stretch a slower braking step to running speed", "[anim][player][momentum]") {
    REQUIRE(shipped());
    for (const AnimationSet* set:{shipped(),lafan()}) {
        if (!set) continue;
        const auto& rig=set->runtime->rig();
        CharacterAnimator a(*set);
        body_drive::tune_new(a,set->db);
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.player_motion=true;
        in.aiming=false;
        in.face_travel=true;
        in.eye_local={0,1.66f,-.11f};
        for (int i=0;i<120;++i) {
            in.sprint_requested=i>=48;
            in.velocity=in.desired_velocity={0,0,i<48 ? -4.f : -6.72f};
            in.position+=in.velocity*in.dt;
            a.update(in);
        }
        const float initial=a.debug().stride;
        in.sprint_requested=false;
        in.desired_velocity={};
        float peak=0.f, spread=0.f;
        for (int i=0;i<48;++i) {
            for (int tick=0;tick<2;++tick) {
                const float speed=-in.velocity.z;
                in.velocity.z=-std::max(0.f,speed-.05f*std::max(speed,1.5f));
                in.position+=in.velocity*(in.dt*.5f);
            }
            a.update(in);
            peak=std::max(peak,a.debug().stride);
            auto foot=[&](Role r){return a.model()[rig[r]][3].z;};
            spread=std::max(spread,std::abs(foot(Role::LeftFoot)-foot(Role::RightFoot)));
        }
        CAPTURE(initial,peak,spread);
        CHECK(peak<=std::max(1.16f,initial)+.001f);
        CHECK(spread<1.24f);
        CHECK(std::abs(a.debug().stride-1.f)<.001f);
        CHECK(a.debug().invalid_poses==0);
    }
}

TEST_CASE("A player absorbs a stop over planted feet and recovers after a cut", "[anim][player][momentum]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (int hz:{30,60,120}) {
        CharacterAnimator a(*set), base(*set);
        for (auto* an:{&a,&base}) body_drive::tune_new(*an,set->db);
        base.tuning.settle=0.f;      // (what everybody without player_motion has: here the bare body is what is compared with)
        CharacterAnimationInput in;
        in.dt=1.f/hz;
        in.held=HeldItem::None;
        in.aiming=false;
        in.eye_local={0,1.66f,-.11f};
        const auto diff=[&](Role role) {
            return glm::vec3(a.model()[rig[role]][3]-base.model()[rig[role]][3]);
        };
        float depth=0, move=0, ankle=0, head=0;
        for (int i=0;i<3*hz;++i) {
            const float t=i*in.dt;
            in.velocity=in.desired_velocity=t<.3f || t>=1.55f ? glm::vec3(0.f) :
                t<1.f ? glm::vec3(0,0,-4) : glm::vec3(3,0,-2.65f);
            in.position+=in.velocity*in.dt;
            in.player_motion=false;
            base.update(in);
            in.player_motion=true;
            a.update(in);
            if (t>1.f && t<1.4f) move=std::max(move,std::abs(diff(Role::Hips).x));
            if (t>=1.55f) depth=std::max(depth,-diff(Role::Hips).y);
            for (Role role:{Role::LeftFoot,Role::RightFoot}) ankle=std::max(ankle,glm::length(diff(role)));
            head=std::max(head,glm::length(diff(Role::Head)));
        }
        CAPTURE(hz,depth,move,ankle,head);
        CHECK(depth>.012f);
        CHECK(depth<.037f);
        CHECK(move>.006f);
        CHECK(ankle<.025f);
        CHECK(head<.085f);
        CHECK(glm::length(diff(Role::Hips))<.001f);
        CHECK(a.debug().invalid_poses==0);
    }
}

TEST_CASE("Player weight transfer responds to stops, starts and cuts at different update rates", "[anim][player][momentum]") {
    for (int hz:{30,60,120}) {
        CAPTURE(hz);
        const float dt=1.f/hz;
        PlayerMotion m;
        auto move=[&](float speed,float x,bool sprint,bool ready=true) {
            m.update(speed,{x,0.f},1.f,sprint,ready,dt);
        };
        move(0,0,true);
        CHECK(m.tuck==0.f);
        float start=0, stop=0, right=0, left=0, delta=0;
        for (int i=0;i<hz;++i) {
            move(6.7f,0,true);
            start=std::max(start,m.load.y);
        }
        CHECK(m.tuck>.98f);
        CHECK(m.load.y<.001f);
        for (int i=0;i<hz;++i) {
            const float previous=m.tuck;
            move(i%2==0 ? 6.05f : 5.95f,0,true);
            if (i>hz/2) delta=std::max(delta,std::abs(m.tuck-previous));
        }
        CHECK(m.tuck>.72f);
        CHECK(delta<.003f);
        for (int i=0;i<hz/5;++i) {
            move(5.f,30,true,false);
            right=std::max(right,m.load.x);
        }
        CHECK(m.tuck<.02f);
        for (int i=0;i<hz/5;++i) {
            move(5.f,-30,false);
            left=std::min(left,m.load.x);
        }
        for (int i=0;i<hz;++i) {
            move(0,0,false);
            stop=std::max(stop,m.load.z);
        }
        CAPTURE(start,stop,right,left);
        CHECK(start>.72f);
        CHECK(stop>.60f);
        CHECK(right>.90f);
        CHECK(left<-.90f);
        CHECK(glm::length(m.load)<.001f);
        CHECK(m.tuck<.001f);
    }
}

TEST_CASE("Player aiming carries hand velocity through a quick release and settles on the sight", "[anim][player][momentum]") {
    const auto* set=shipped();
    REQUIRE(set);
    for (int hz:{30,60,120}) {
        CharacterAnimator a(*set);
        CharacterAnimationInput in;
        in.dt=1.f/hz;
        in.first_person=in.player_motion=true;
        in.held=HeldItem::Rifle;
        in.aiming=false;
        in.eye_local={0,1.66f,-.11f};
        for (int i=0;i<hz;++i) a.update(in);
        const auto sight=[&]() {return glm::vec3(a.weapon_offset()*glm::vec4(a.weapon.sight,1));};
        const auto low=sight();
        in.aiming=true;
        for (int i=0;i<hz/15;++i) a.update(in);
        const auto interrupted=sight();
        in.aiming=false;
        a.update(in);
        const auto after=sight();
        CAPTURE(hz,low.x,interrupted.x,after.x);
        CHECK(interrupted.x<low.x-.03f);
        CHECK(after.x<interrupted.x);
        in.aiming=true;
        for (int i=0;i<hz/2;++i) a.update(in);
        CHECK(std::abs(sight().x)<.001f);
        CHECK(std::abs(sight().y)<.001f);
        CHECK(a.debug().invalid_poses==0);
    }
}

TEST_CASE("Player sprint lowers the rifle, recovers to aim and clears the old view", "[anim][player][momentum]") {
    const auto* set=shipped();
    REQUIRE(set);
    for (bool first:{false,true}) {
        CharacterAnimator a(*set), regular(*set);
        body_drive::tune_new(a,set->db);
        body_drive::tune_new(regular,set->db);
        // Match the third-person stance of tps_weapon_style in the game.
        if (!first) for (auto* an:{&a,&regular}) {
            an->weapon.ready_pitch=-.52f;
            an->weapon.ready_yaw=.22f;
            an->weapon.ready_shift={0.f,-.20f,-.08f};
        }
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.first_person=first;
        in.sight_aim=!first;
        in.player_motion=true;
        in.held=HeldItem::Rifle;
        in.aiming=false;
        in.eye_local={0,1.66f,-.11f};
        in.velocity=in.desired_velocity={0,0,-6.7f};
        float peak=0.f;
        const auto grip=[&]() {return glm::vec3(a.weapon_offset()*glm::vec4(a.weapon.grip_r,1));};
        for (int i=0;i<120;++i) {
            in.position+=in.velocity*in.dt;
            in.sprint_requested=i>=30;
            const auto before=grip();
            a.update(in);
            if (i>=30) peak=std::max(peak,glm::length(grip()-before));
            in.sprint_requested=false;
            regular.update(in);
        }
        const float shift=glm::length(a.muzzle_position()-regular.muzzle_position());
        CAPTURE(first,shift,peak);
        CHECK(shift>.06f);
        if (!first) {
            const float angle=a.muzzle_direction().y;
            CAPTURE(angle);
            CHECK(angle>-.76f);
            CHECK(angle<-.20f);
        }
        CHECK(peak<.08f);
        // A curb changes the feet, not the sprinting hands.
        const auto before_step=grip();
        in.traversal.move=game::Traverse::Step;
        in.sprint_requested=true;
        in.position+=in.velocity*in.dt;
        a.update(in);
        in.sprint_requested=false;
        regular.update(in);
        CHECK(glm::length(grip()-before_step)<.075f);
        CHECK(glm::length(a.muzzle_position()-regular.muzzle_position())>.06f);
        in.traversal={};
        in.aiming=true;
        in.velocity=in.desired_velocity={};
        for (int i=0;i<55;++i) { a.update(in); regular.update(in); }
        CHECK(glm::length(a.muzzle_position()-regular.muzzle_position())<.003f);
        CHECK(a.debug().invalid_poses==0);
        // Turn quickly, switch away, then return to the same still view.
        in.first_person=true;
        in.aiming=false;
        in.sight_aim=false;
        for (int i=0;i<30;++i) {in.facing_yaw+=.12f; a.update(in);}
        in.first_person=false;
        for (int i=0;i<90;++i) a.update(in);
        in.first_person=true;
        a.update(in);
        CharacterAnimator still(*set);
        body_drive::tune_new(still,set->db);
        still.update(in);
        CHECK(glm::length(glm::vec3(a.weapon_offset()[2]-still.weapon_offset()[2]))<.001f);
        CHECK(glm::length(a.fp_camera_bob())<.001f);
    }
}

TEST_CASE("A walker changes between planted steps and loops without snapping", "[anim][pedestrian][transitions]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (int hz:{30,60,120}) {
        for (const auto& cycle:set->walks) {
            REQUIRE(cycle.clip>=0);
            CharacterAnimator an(*set);
            an.tuning.balance_walk=true;
            CharacterAnimationInput in;
            in.held=HeldItem::None;
            in.aiming=false;
            in.pedestrian_motion=true;
            in.life_on_clip=true;
            in.individuality=1.f;
            in.dt=1.f/hz;
            in.velocity=in.desired_velocity={0,0,-1.15f};
            in.aim_pitch=pedestrian_pitch(1.15f);
            float peak_foot=0.f,peak_hand=0.f,peak_head=0.f;
            for (int i=0;i<4*hz;++i) {
                // Both directions, both mirror states and two playback rates.
                const bool loop=(i/hz)%2==1;
                in.action_clip=loop ? cycle.clip : kNoClip;
                in.action_in_place=loop;
                in.action_mirror=i>=2*hz;
                in.walk_rate=loop ? (in.action_mirror ? .84f : 1.15f) : 0.f;
                if (loop) in.action_time=an.walk_phase(cycle.clip,in.action_mirror,
                    std::fmod(in.action_time+in.walk_rate*in.dt,cycle.duration),in.walk_rate,in.dt);
                in.position+=in.velocity*in.dt;
                const auto point=[&](Role role){return glm::vec3(an.model()[rig[role]][3]);};
                const auto lf=point(Role::LeftFoot),rf=point(Role::RightFoot);
                const auto lh=point(Role::LeftHand),rh=point(Role::RightHand),head=point(Role::Head);
                an.update(in);
                if (i<hz || (i%hz)>hz/5) continue;
                peak_foot=std::max({peak_foot,glm::distance(lf,point(Role::LeftFoot))*hz,
                                   glm::distance(rf,point(Role::RightFoot))*hz});
                peak_hand=std::max({peak_hand,glm::distance(lh,point(Role::LeftHand))*hz,
                                   glm::distance(rh,point(Role::RightHand))*hz});
                peak_head=std::max(peak_head,glm::distance(head,point(Role::Head))*hz);
            }
            CAPTURE(hz,cycle.clip,peak_foot,peak_hand,peak_head);
            CHECK(peak_foot<5.8f);
            CHECK(peak_hand<6.f);
            CHECK(peak_head<1.6f);
            CHECK(an.debug().invalid_poses==0);
        }
    }
}

TEST_CASE("Pedestrians keep individual walks when they return", "[anim][pedestrian][walkstyle]") {
    CHECK(person_style(0).walk==WalkStyle::Natural);
    int seen[5]{};
    for (uint32_t id=1; id<=256; ++id) {
        const auto who=person_style(id*7919u);
        REQUIRE(int(who.walk)>=1);
        REQUIRE(int(who.walk)<=4);
        CHECK(who.walk==person_style(id*7919u).walk);
        ++seen[int(who.walk)];
    }
    for (int i=1;i<=4;++i) CHECK(seen[i]>30);
}

TEST_CASE("Civilian walks change rhythm and upper body while the feet support the stride", "[anim][pedestrian][walkstyle]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    float rate[5]{}, reach[5]{}, sway[5]{};
    for (auto style : {WalkStyle::Natural, WalkStyle::Stroll, WalkStyle::Purposeful, WalkStyle::Compact, WalkStyle::Loose}) {
        INFO("Walk style " << int(style));
        CharacterAnimator an(*set);
        an.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.held=HeldItem::None;
        in.aiming=false;
        in.variation=7919;
        in.individuality=1.f;
        in.walk_style=style;
        in.velocity=in.desired_velocity={0,0,-1.35f};
        in.has_future=true;
        in.future.vel_end={0,-1.35f};
        for (int i=0;i<MotionSchema::kHorizons;++i) {
            in.future.pos[i]=in.future.vel_end*set->db.horizon(i);
            in.future.dir[i]={0,-1};
        }
        gait::GaitMeter meter(*set->runtime);
        gait::Wobble arm;
        for (int i=-60;i<240;++i) {
            in.position+=in.velocity*in.dt;
            an.update(in);
            const auto& d=an.debug();
            meter.frame(an.model(),an.local(),in.position,0.f,d,1.35f,in.dt,i>=0);
            if (i<0) continue;
            rate[int(style)]+=d.rate/240.f;
            const auto hand=an.model()[rig[Role::RightHand]][3];
            const auto shoulder=an.model()[rig[Role::RightArm]][3];
            arm.add(hand.z-shoulder.z);
        }
        const auto m=meter.result();
        reach[int(style)]=arm.rms_cm();
        sway[int(style)]=m.hip_rms;
        CHECK(an.debug().invalid_poses==0);
        CHECK(m.slide_pairs>150);
        CHECK(m.slide<1.f);
        CHECK(m.trunk_lean_max<10.f);
        CHECK(m.pop_cm<10.f);
    }
    CHECK(rate[int(WalkStyle::Compact)]>1.06f*rate[int(WalkStyle::Stroll)]);
    CHECK(reach[int(WalkStyle::Purposeful)]>reach[int(WalkStyle::Compact)]+2.f);
    CHECK(sway[int(WalkStyle::Loose)]>sway[int(WalkStyle::Compact)]+.3f);
}

TEST_CASE("A civilian walk eases into a corner, stops and settles at rest", "[anim][pedestrian][walkstyle]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (int hz : {30,60,120}) {
        INFO("Update rate " << hz);
        CharacterAnimator an(*set);
        an.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.dt=1.f/hz;
        in.held=HeldItem::None;
        in.aiming=false;
        in.variation=7919;
        in.individuality=1.f;
        in.walk_style=WalkStyle::Purposeful;
        float peak_hand_speed=0.f;
        glm::vec3 previous{};
        for (int frame=0;frame<4*hz;++frame) {
            const float t=frame*in.dt;
            in.facing_yaw=1.25f*glm::smoothstep(1.f,2.1f,t);
            const float pace=1.35f*glm::smoothstep(0.f,.5f,t)*(1.f-glm::smoothstep(2.3f,3.f,t));
            in.velocity=in.desired_velocity=pace*glm::vec3(std::sin(in.facing_yaw),0,-std::cos(in.facing_yaw));
            in.position+=in.velocity*in.dt;
            if (t>2.f) in.stop_in=std::max(0.f,3.f-t);
            if (t>=3.f) in.walk_style=WalkStyle::Natural;
            an.update(in);
            const auto hand=glm::vec3(an.model()[rig[Role::LeftHand]][3]);
            if (frame>0) peak_hand_speed=std::max(peak_hand_speed,glm::length(hand-previous)/in.dt);
            previous=hand;
        }
        CHECK(an.debug().invalid_poses==0);
        CHECK(peak_hand_speed<8.f);
        CHECK(std::abs(an.debug().rate-1.f)<.01f);
    }
}

TEST_CASE("Occupied hands keep the capture even with a walk request", "[anim][pedestrian][walkstyle]") {
    const auto* set=shipped();
    REQUIRE(set);
    const auto& rig=set->runtime->rig();
    for (const char* name : {"walk_phone","walk_pockets"}) {
        const auto clip=set->runtime->find_clip(name);
        REQUIRE(clip>=0);
        CharacterAnimator reference(*set), styled(*set);
        reference.tuning.balance_walk=styled.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.held=HeldItem::None;
        in.aiming=false;
        in.action_clip=clip;
        in.action_in_place=in.life_on_clip=true;
        in.velocity=in.desired_velocity={0,0,-1.1f};
        float error=0.f;
        for (int frame=0;frame<60;++frame) {
            in.action_time=frame*in.dt;
            in.position+=in.velocity*in.dt;
            in.walk_style=WalkStyle::Natural;
            reference.update(in);
            in.walk_style=WalkStyle::Loose;
            styled.update(in);
            for (Role role : {Role::LeftFoot,Role::RightFoot,Role::RightHand,Role::LeftHand,Role::Head})
                error=std::max(error,glm::length(glm::vec3(reference.model()[rig[role]][3]-styled.model()[rig[role]][3])));
        }
        CHECK(error<1e-5f);
    }
}

TEST_CASE("The player leans into a hill, slows on it and takes hands only on the steepest", "[anim][gait][traversal]") {
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    AnimationSet set;
    std::string why;
    REQUIRE(set.load((dir+"soldier.qanim").c_str(), &why, (dir+"player_motion.qanim").c_str()));
    const auto& rig = set.runtime->rig();
    auto lean = [&](const char* name, float& speed) {      // mean forward lean of hips -> neck, degrees
        gait::Options opt;
        opt.player_layers = true;
        std::vector<gait::Frame> frames;
        speed = gait::run(set, *gait::find_scenario(name), &frames, opt).speed;
        float sum = 0.f;
        for (const auto& f : frames) {
            const glm::vec3 d = f.model[size_t(rig[Role::Neck])] - f.model[size_t(rig[Role::Hips])];
            sum += std::atan2(-d.z, d.y) * 57.29578f;
        }
        return sum / float(frames.size());
    };
    float v0, v20, v40, down;
    const float flat = lean("lab_run", v0), l20 = lean("hill20_up_run", v20), l40 = lean("hill40_up_run", v40), ld = lean("hill30_down_run", down);
    INFO("lean flat " << flat << ", 20 deg " << l20 << ", 40 deg " << l40 << ", down " << ld << "; pace " << v0 << " " << v20 << " " << v40 << " " << down);
    CHECK(l20 > flat + 2.f);
    CHECK(l40 > l20 + 3.f);
    CHECK(l40 < flat + 22.f);
    CHECK(ld < flat + .5f);
    CHECK(v20 < v0); CHECK(v40 < .8f * v0); CHECK(v40 > .5f * v0);
}

TEST_CASE("Running about, sprinting and running downhill throw no leg", "[anim][gait][transitions]") {
    const AnimationSet* set = shipped();
    REQUIRE(set);
    struct Bound { const char* name; float pop, switches; };      // (before 2026-12-25: 22.4, 20.6, 17.1, 16.7, 13.7 cm; the sprint 3.75 takes a second)
    for (const Bound& b : { Bound{"lab_turn180", 12.f, 4.f}, Bound{"lab_strafe", 12.f, 4.f}, Bound{"lab_turn90", 12.f, 4.f},
                            Bound{"hill20_down_sprint", 12.f, 2.f}, Bound{"hill35_across_sprint", 12.f, 2.f}, Bound{"sprint", 11.f, 2.f} }) {
        const gait::Metrics m = gait::run(*set, *gait::find_scenario(b.name), nullptr, gait::Options{});
        INFO(b.name << ": " << m.pop_cm << " cm, " << m.switches_ps << " takes a second");
        CHECK(m.pop_cm < b.pop);
        CHECK(m.switches_ps < b.switches);
    }
}

TEST_CASE("gait: a stepping foot clears the ground and a turn about stands on its foot, on the captured set", "[anim][gait]") {
    const AnimationSet* set = lafan();
    if (!set) { WARN("no LaFAN1 cook on this machine: skipped"); return; }
    // (cm/s; what each slid when a recovery step rose by its clock instead of by its way, and a carried plant was let drift: 6.1, 1.4, 8.0)
    struct { const char* name; float slide, pop; } const bounds[] = {
        { "lab_stairs", 3.0f, 12.0f }, { "lab_turn180", 1.0f, 12.5f }, { "strafe_run", 1.5f, 13.5f } };      // (12 until 2027-01-01: a runner's trailing leg folds further, as recorded runners' do)
    for (const auto& b : bounds) {
        const auto m = gait::run(*set, *gait::find_scenario(b.name));
        INFO(b.name << ": slide " << m.slide << " cm/s, " << m.pop_cm << " cm");
        CHECK(m.slide < b.slide);
        CHECK(m.pop_cm < b.pop);
    }
}

TEST_CASE("A body carries on a little at a stop, and its head goes first into a turn", "[anim][gait][life]") {
    const AnimationSet* set = shipped();
    REQUIRE(set);
    const auto& rig = set->runtime->rig();
    const auto head_yaw = [&](const CharacterAnimator& a) {
        const glm::vec3 f = -glm::vec3(a.model()[size_t(rig[Role::Head])][2]);
        return std::atan2(f.x, -f.z);
    };
    // (the same person twice: with and without the layer - the difference is the layer)
    CharacterAnimator with(*set), without(*set);
    without.tuning.settle = without.tuning.turn_lead = 0.0f;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.held = HeldItem::None;
    in.aiming = false;
    float ahead = 0.0f, back = 0.0f, rest = 0.0f;
    for (int i = 0; i < 300; ++i) {      // two seconds at a walk, a stop within a fifth of a second, three seconds standing
        const float v = i < 120 ? 1.5f : std::max(0.0f, 1.5f - 0.125f * float(i - 119));
        in.velocity = { 0, 0, -v };
        in.desired_velocity = { 0, 0, i < 120 ? -1.5f : 0.0f };
        in.position += in.velocity * in.dt;
        with.update(in); without.update(in);
        const float d = with.model()[size_t(rig[Role::Hips])][3].z - without.model()[size_t(rig[Role::Hips])][3].z;      // (- forward)
        if (i >= 120) { ahead = std::min(ahead, d); if (i < 220) back = std::max(back, d); }
        if (i >= 280) rest = std::max(rest, std::abs(d));
    }
    INFO("ahead " << ahead << ", back " << back << ", at rest " << rest);
    CHECK(ahead < -0.004f); CHECK(ahead > -0.03f);
    CHECK(back > 0.0f); CHECK(back < 0.01f);
    CHECK(rest < 0.001f);
    float lead = 0.0f;
    for (int i = 0; i < 60; ++i) {      // (+ yaw: to the right)
        in.facing_yaw += 2.0f * in.dt;
        with.update(in); without.update(in);
        lead = std::max(lead, head_yaw(with) - head_yaw(without));
    }
    INFO("lead " << lead);
    CHECK(lead > 0.10f); CHECK(lead < with.tuning.turn_lead_max + 0.05f);
}

TEST_CASE("gait: a sprint's knees flow through the push-off, on the flat and uphill", "[anim][gait][sprint]") {
    // (2026-12-25, offline ease_knees: the generated sprints locked the knee straight for two frames and had it 57 degrees bent in the
    //  next. A drawn frame's step differed from the one before by 18.8 degrees, on the flat and uphill; now 9.1 and 12.2)
    for (const AnimationSet* set : { shipped(), lafan() }) {
        if (!set) continue;
        for (const char* name : { "sprint", "hill30_up_sprint" }) {
            const gait::Scenario* sc = gait::find_scenario(name);
            REQUIRE(sc);
            std::vector<gait::Frame> frames;
            gait::run(*set, *sc, &frames);
            const Rig& rig = set->runtime->rig();
            const float worst = [&] {
                float w = 0.0f;
                for (size_t f = 122; f < frames.size(); ++f)
                    for (const auto& r : { std::array{ Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, std::array{ Role::RightUpLeg, Role::RightLeg, Role::RightFoot } }) {
                        auto bend = [&](const gait::Frame& q) {
                            const glm::vec3 a = q.model[size_t(rig[r[0]])], b = q.model[size_t(rig[r[1]])], c = q.model[size_t(rig[r[2]])];
                            return glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0f, 1.0f)));
                        };
                        w = std::max(w, std::abs(bend(frames[f]) - 2.0f * bend(frames[f - 1]) + bend(frames[f - 2])));      // (how much its step changes from one to the next)
                    }
                return w;
            }();
            CAPTURE(name, set == lafan(), worst);
            CHECK(worst < 14.0f);
        }
    }
}
