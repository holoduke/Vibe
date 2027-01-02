#include "anim/gait_harness.h"
#include "anim/walk_contact.h"

#include "anim/mbricks_hook.h"
#include "anim/mbricks_policy.h"
#include "game/animlab_script.h"
#include "game/player.h"
#include "game/slope_contact.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vibe::anim::gait {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDeg = 57.2957795f;

float wrap_pi(float a) { return std::remainder(a, 2.0f * kPi); }

// tps.cpp's springs (critically damped, by half-life)
void spring(float& x, float& v, float target, float halflife, float dt) {
    const float y = 2.0f * 0.69314718f / std::max(halflife, 1e-4f);
    const float j0 = x - target, j1 = v + j0 * y;
    const float e = std::exp(-y * dt);
    x = e * (j0 + j1 * dt) + target;
    v = e * (v - j1 * y * dt);
}
void spring_angle(float& x, float& v, float target, float halflife, float dt) {
    spring(x, v, x + wrap_pi(target - x), halflife, dt);
    x = wrap_pi(x);
}

float ramp(float t, float a, float b) { return std::clamp((t - a) / std::max(b - a, 1e-4f), 0.0f, 1.0f); }

// ---- the scenarios ----
// (paces: the stick at 0.45 is the 1.8 m/s walk the test scripts use; a key is the 4 m/s run; sprint 6.8; aiming walks at 1.8 or runs at 4 with Shift)
Keys k_walk(float) { Keys k; k.ay = 0.45f; return k; }
Keys k_run(float) { Keys k; k.ay = 1.0f; return k; }
Keys k_sprint(float) { Keys k; k.ay = 1.0f; k.sprint = true; return k; }
Keys k_start_stop(float t) { Keys k; if (t >= 1.0f && t < 4.0f) k.ay = 0.45f; return k; }
Keys k_run_start_stop(float t) { Keys k; if (t >= 1.0f && t < 3.5f) k.ay = 1.0f; return k; }
Keys k_turn90(float t) { Keys k; k.ay = 0.45f; k.view_yaw = 0.5f * kPi * ramp(t, 1.0f, 1.4f); return k; }
Keys k_turn180(float t) { Keys k; k.ay = 0.45f; k.view_yaw = kPi * ramp(t, 1.0f, 1.5f) * 0.999f; return k; }
Keys k_strafe(float t) { Keys k; k.ax = t < 3.0f ? 0.45f : -0.45f; return k; }
Keys k_strafe_run(float t) { Keys k; k.ax = t < 3.0f ? 1.0f : -1.0f; return k; }
Keys k_aim_walk(float t) { Keys k; k.aiming = true; k.ay = t < 3.0f ? 1.0f : -1.0f; return k; }
Keys k_slope(float) { Keys k; k.ay = 0.45f; return k; }

std::vector<Scenario> make_scenarios() {
    std::vector<Scenario> s = {
        { "walk",           2.0f, 6.0f, 0.0f, k_walk },
        { "run",            2.0f, 4.0f, 0.0f, k_run },
        { "sprint",         2.0f, 4.0f, 0.0f, k_sprint },
        { "start_stop",     1.0f, 6.0f, 0.0f, k_start_stop },
        { "run_start_stop", 1.0f, 5.0f, 0.0f, k_run_start_stop },
        { "turn90",         2.0f, 4.0f, 0.0f, k_turn90 },
        { "turn180",        2.0f, 4.0f, 0.0f, k_turn180 },
        { "strafe",         2.0f, 6.0f, 0.0f, k_strafe },
        { "strafe_run",     2.0f, 6.0f, 0.0f, k_strafe_run },
        { "aim_walk",       2.0f, 6.0f, 0.0f, k_aim_walk },
        { "slope",          2.0f, 6.0f, 8.0f, k_slope },
        // (2026-12-13, "falls": "sometimes when we walk our character makes a fall movement") downhill, off a kerb and a rock's
        // edge, and a grounded flag that drops out for a few frames
        { "downhill20",     2.0f, 6.0f, -20.0f, k_slope },
        { "downhill25",     2.0f, 6.0f, -25.0f, k_run },
    };
    Scenario step{"step_up", .5f, 2.f, 0.f, k_run};
    step.riser = .32f;
    s.push_back(step);
    s.push_back({"running_slide", 1.f, 3.f, 0.f, [](float t){
        Keys k = k_sprint(t);
        k.crouch = t > .5f && t < .7f;
        return k;
    }});
    s.push_back({"idle", 2.f, 6.f, 0.f, [](float){ return Keys{}; }});
    s.push_back({"moving_aim", 1.f, 8.f, 0.f, [](float t){
        Keys k;
        k.ay = t < 7.f ? 1.f : 0.f;
        k.aiming = t >= .5f && t < 7.5f;
        k.sprint = t >= 2.f && t < 5.f;
        return k;
    }});
    s.push_back({"pose_level", 1.f, 6.f, 0.f, [](float t){
        Keys k;
        k.aiming = t>=1.f && t<4.5f;
        return k;
    }});
    s.push_back({"rotate360", 1.f, 7.f, 0.f, [](float t){
        Keys k;
        k.aiming = true;
        const float u = ramp(t,.5f,5.5f);
        k.view_yaw = 2.f*kPi*u*u*(3.f-2.f*u);
        return k;
    }});
    for (bool moving : {false,true}) {
        s.push_back({moving ? "pose_walk" : "pose_stand", 1.f, 5.f, 0.f, [moving](float t){
            Keys k;
            k.ay = moving ? .45f : 0.f;
            k.aiming = (t>=.5f && t<2.f) || (t>=2.6f && t<2.8f) || (t>=2.9f && t<4.f);
            k.view_pitch = -.35f;
            return k;
        }});
    }
    // (2026-12-14, "hills") a rippled hillside under the game's terrain rule: up, down and diagonally across, running and sprinting
    for (int deg : { 20, 30, 35, 40, 50, 60 })      // (50, 60: past the controller's 56-degree walkable limit in places - no sticky snap there)
        for (const auto& [dir, yaw] : { std::pair{ "up", 0.0f }, std::pair{ "down", kPi }, std::pair{ "across", 0.75f * kPi } })
            for (const auto& [pace, keys] : { std::pair{ "run", k_run }, std::pair{ "sprint", k_sprint } }) {
                Scenario sc{ "hill" + std::to_string(deg) + "_" + dir + "_" + pace, 1.0f, 4.0f, float(deg), keys };
                sc.hill = true; sc.yaw0 = yaw; sc.hill_ripple = deg >= 50 ? 0.25f : 0.10f;
                s.push_back(std::move(sc));
            }
    for (const auto& [name, h, keys] : { std::tuple{ "kerb20_walk", 0.2f, k_walk }, std::tuple{ "kerb20_run", 0.2f, k_run },
                                         std::tuple{ "rock50_walk", 0.5f, k_walk }, std::tuple{ "rock50_run", 0.5f, k_run },
                                         std::tuple{ "rock80_run", 0.8f, k_run }, std::tuple{ "ledge150_run", 1.5f, k_run }, std::tuple{ "high_drop", 12.f, k_run } }) {
        Scenario sc{ name, 0.5f, 4.0f, 0.0f, keys };
        sc.ledge = h;
        s.push_back(std::move(sc));
    }
    // ("scenewalk") a story scene's walk at its two paces, the body facing its line (and turning to its travel; the view turning)
    for (const auto& [name, v, ft, vr] : { std::tuple{ "scene09", 0.9f, false, 0.0f }, std::tuple{ "scene14", 1.4f, false, 0.0f },
                                           std::tuple{ "scene09_tps", 0.9f, true, 0.0f }, std::tuple{ "scene14_tps", 1.4f, true, 0.0f },
                                           std::tuple{ "scene09_view", 0.9f, false, 0.6f }, std::tuple{ "scene14_view", 1.4f, true, 0.6f } }) {
        Scenario sc{ name, 1.0f, 5.0f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = v; sc.scene_face_travel = ft; sc.scene_view_rate = vr;
        s.push_back(std::move(sc));
    }
    {   // ("lean": the story session's plaza walk - a turn of 105 degrees slowing to a stop, then off again)
        Scenario sc{ "scene_turn", 0.5f, 8.5f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = 1.0f; sc.scene_turn = true; sc.scene_empty_hands = true;
        s.push_back(std::move(sc));
    }
    for (const auto& [name, step] : { std::tuple{ "scene_turn_place", 1 }, std::tuple{ "scene_aside_old", 2 }, std::tuple{ "scene_aside", 3 }, std::tuple{ "scene_aside_fwd", 4 }, std::tuple{ "scene_aside14", 5 }, std::tuple{ "scene_aside14_fwd", 6 }, std::tuple{ "scene_step_turn", 7 }, std::tuple{ "scene_turn_step", 8 }, std::tuple{ "scene_aside14_old", 9 } }) {      // ("sceneturn": the lift's turn to the panel)
        Scenario sc{ name, 0.5f, 3.5f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = 1.0f; sc.scene_step = step; sc.scene_empty_hands = true;
        s.push_back(std::move(sc));
    }
    for (const auto& [name, below] : { std::tuple{ "scene_ride", 0.0f }, std::tuple{ "scene_ride_floor", 0.66f } }) {      // ("lean": off the bus, then walking - on a raised floor too)
        Scenario sc{ name, 3.5f, 5.0f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = 1.4f; sc.scene_ride = true; sc.scene_empty_hands = true; sc.scene_ground_below = below;
        s.push_back(std::move(sc));
    }
    for (const auto& [name, v] : { std::tuple{ "scene09_empty", 0.9f }, std::tuple{ "scene14_empty", 1.4f }, std::tuple{ "scene18_empty", 1.8f }, std::tuple{ "scene30_empty", 3.0f }, std::tuple{ "scene42_empty", 4.2f } }) {      // (nothing in his hands)
        Scenario sc{ name, 1.0f, 5.0f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = v; sc.scene_empty_hands = true;
        s.push_back(std::move(sc));
    }
    for (const auto& [name, v] : { std::tuple{ "scene09_floor", 0.9f }, std::tuple{ "scene14_floor", 1.4f } }) {      // (his floor 0.66 m over the ground he is given: the intro at the tower)
        Scenario sc{ name, 1.0f, 5.0f, 0.0f, [](float) { return Keys{}; } };
        sc.scene_speed = v; sc.scene_ground_below = 0.66f;
        s.push_back(std::move(sc));
    }
    for (int f : { 1, 3, 5 }) {
        Scenario sc{ "flicker" + std::to_string(f), 2.0f, 6.0f, 0.0f, k_walk };
        sc.flicker = f;
        s.push_back(std::move(sc));
    }
    // the animation lab's scripts (game/animlab_script.h) on the lab's own floor, from their spots, after its settling second
    for (const game::animlab::Scenario& ls : game::animlab::scenarios()) {
        const game::animlab::Scenario* lp = &ls;
        Scenario sc{ "lab_" + std::string(ls.name), game::animlab::kSettle, game::animlab::duration(ls), 0.0f, [lp](float t) {
            const game::animlab::Cmd c = game::animlab::sample(*lp, t);
            Keys k; k.ax = c.ax; k.ay = c.ay; k.sprint = c.sprint; k.aiming = c.aim; k.view_yaw = c.yaw; k.view_pitch = c.pitch; k.stick = true;
            return k;
        } };
        sc.lab_floor = true;
        sc.start = ls.spot.xz;
        sc.yaw0 = ls.spot.yaw;
        s.push_back(std::move(sc));
    }
    return s;
}

// The ground: an even slope along -z, or the animation lab's floor (its boxes and pads, up to 0.6 m over the feet - as
// player_body.cpp anim_ground_height takes a floor)
struct Ground {
    float tan_slope = 0.0f;
    const std::vector<game::animlab::Box>* boxes = nullptr;
    const std::vector<game::animlab::Pad>* pads = nullptr;
    const std::vector<collision::AABB>* aabbs = nullptr;      // (a ledge scenario: the controller's own boxes)
    float feet_y = 0.0f;
    bool  hill = false;
    float ripple = 0.25f;
};
float ground_fn(void* u, float x, float z) {
    const Ground* g = static_cast<const Ground*>(u);
    if (g->aabbs) {
        float best = -1e9f;
        for (const collision::AABB& b : *g->aabbs)
            if (x >= b.min.x && x <= b.max.x && z >= b.min.z && z <= b.max.z && b.max.y <= g->feet_y + 0.6f) best = std::max(best, b.max.y);
        return best > -1e8f ? best : 0.0f;
    }
    if (g->boxes) return game::animlab::floor_at(*g->boxes, *g->pads, x, z, g->feet_y + 0.6f);
    if (g->hill) return -z * g->tan_slope + g->ripple * std::sin(z * 1.6f) + 0.6f * g->ripple * std::sin(x * 0.9f + z * 0.7f);      // ("hills": ripples - the local slope up to 0.5 steeper or shallower, 25 cm bumps 4 m long: on a 50 - 60 degree hill patches past the 56-degree walkable limit; 0.45 until "hills2" - its bends, 5 cm off a 0.6 m chord, read as steps)
    return -z * g->tan_slope;
}
float pad_top(const std::vector<game::animlab::Pad>& pads, float x, float z) {      // (internal.h sloped_pad_top)
    float g = -1e9f;
    for (const game::animlab::Pad& p : pads)
        if (x >= p.x0 && x <= p.x1 && z >= p.z0 && z <= p.z1) g = std::max(g, p.h0 + (p.h1 - p.h0) * (x - p.x0) / std::max(p.x1 - p.x0, 0.01f));
    return g;
}

void apply_tune(AnimTuning& tu, const std::string& k, float v) {      // (a few switches to find a cause: vibe_animgait --tune.<name>=<v>)
    if (k == "settle") tu.settle = v;
    if (k == "turn_lead") tu.turn_lead = v;
    if (k == "shift_hips") tu.shift_hips = v;
    if (k == "idle_look") tu.idle_look = v;      // (2026-12-13, "leanback")
    else if (k == "max_lean_back") tu.max_lean_back = v;
    else if (k == "trunk_back_max") tu.trunk_back_max = v;
    else if (k == "moving_aim") tu.moving_aim = v;
    else if (k == "aim_walk_up") tu.aim_walk_up = v;
    else if (k == "aim_stance") tu.aim_stance = v;
    else if (k == "fight_posture") tu.fight_posture = v;
    else if (k == "aim_performer") tu.aim_performer = int(std::clamp(v, 1.f, 4.f));
    else if (k == "balance_walk") tu.balance_walk = v != 0.f;
    else if (k == "foot_lock") tu.foot_lock = v != 0.0f;
    else if (k == "foot_ik") tu.foot_ik = v != 0.0f;
    else if (k == "stride_warp") tu.stride_warp = v != 0.0f;
    else if (k == "orient_warp") tu.orient_warp = v != 0.0f;
    else if (k == "touchdown") tu.touchdown = v != 0.0f;
    else if (k == "reach_keep") tu.reach_keep = v != 0.0f;
    else if (k == "lean") tu.lean_strength = v;
    else if (k == "foot_release_halflife") tu.foot_release_halflife = v;
    else if (k == "foot_lock_break") tu.foot_lock_break = v;
    else if (k == "lock_reach") tu.lock_reach = v;
    else if (k == "stride_leg") tu.stride_leg = v;
    else if (k == "stride_reach") tu.stride_reach = v;
    else if (k == "counter_rotation") tu.counter_rotation = v;
    else if (k == "leg_soft") tu.leg_soft = v;
    else if (k == "knee_accel") tu.knee_accel = v;
    else if (k == "roll_over") tu.roll_over = v;
    else if (k == "pivot_break") tu.pivot_break = v;
    else if (k == "recover_step_min") tu.recover_step_min = v;
    else if (k == "lock_max_warp_rate") tu.lock_max_warp_rate = v;
    else if (k == "pivot_yaw_rate") tu.pivot_yaw_rate = v;
    else if (k == "stop_match") tu.stop_match = v != 0.0f;
    else if (k == "stop_match_end") tu.stop_match_end = v;
    else if (k == "stop_match_reach") tu.stop_match_reach = v;
    else if (k == "turn_pivot_time") tu.turn_pivot_time = v;
    else if (k == "turn_pivot_angle") tu.turn_pivot_angle = v;
    else if (k == "turn_pivot_speed") tu.turn_pivot_speed = v;
    else if (k == "turn_pivot_flat") tu.turn_pivot_flat = v;
    else if (k == "turn_pivot_air") tu.turn_pivot_air = v != 0.0f;
    else if (k == "turn_pivot_setoff") tu.turn_pivot_setoff = v != 0.0f;
    else if (k == "step_half_min") tu.step_half_min = v;
    else if (k == "step_sway") tu.step_sway = v;
    else if (k == "step_in") tu.step_in = v;
    else if (k == "step_in_least") tu.step_in_least = v;
    else if (k == "swing_fold") tu.swing_fold = v;
    else if (k == "stroll_elbow") tu.stroll_elbow = v;
    else if (k == "flight_min_time") tu.air.flight_min_time = v;      // ("falls": 0 = the old trigger, every 0.05 s off the ground a flight)
    else if (k == "flight_min_drop") tu.air.flight_min_drop = v;
    else if (k == "pivot_step_min") tu.pivot_step_min = v;
    else if (k == "foot_lock_break_fast") tu.foot_lock_break_fast = v;
    else if (k == "pivot_warp_rate") tu.pivot_warp_rate = v;
    else if (k == "keep_ratio") tu.matcher.keep_ratio = v;
    else if (k == "search_interval") tu.matcher.search_interval = v;
    else if (k == "min_switch_interval") tu.matcher.min_switch_interval = v;
    else if (k == "fallback_traj_cost") tu.matcher.fallback_traj_cost = v;
    else if (k == "fallback_pose_weight") tu.matcher.fallback_pose_weight = v;
    else if (k == "sprint_keep_ratio") tu.matcher.sprint_keep_ratio = v;
    else if (k == "run_keep_ratio") tu.matcher.run_keep_ratio = v;
    else if (k == "inertial_halflife") tu.inertial_halflife = v;
    else if (k == "carry_accel_walk") tu.carry_accel_walk = v;
    else if (k == "carry_accel_run") tu.carry_accel_run = v;
    else if (k == "carry_halflife") tu.carry_halflife = v;
    else if (k == "carry_max") tu.carry_max = v;
    else if (k == "carry_plant") tu.carry_plant = v;
    else if (k == "step_clear") tu.step_clear = v;
    else if (k == "step_height") tu.step_height = v;
    else if (k == "sink_reach") tu.sink_reach = v;
    else if (k == "sink_max") tu.sink_max = v;
    else if (k == "free_leg") tu.free_leg = v;
    else if (k == "heel_ground") tu.heel_ground = v;
    else if (k == "leg_soft_run") tu.leg_soft_run = v;
    else if (k == "step_plant") tu.step_plant = v;
    else if (k == "slow_clip_stride") tu.slow_clip_stride = v;
    else if (k == "warp_halflife") tu.warp_halflife = v;
    else if (k == "warp_max_rate") tu.warp_max_rate = v;
    else if (k == "max_stride") tu.max_stride = v;
    else if (k == "recover_step_time") tu.recover_step_time = v;
    else if (k == "recover_step_speed") tu.recover_step_speed = v;
    else std::fprintf(stderr, "gait: unknown tuning %s\n", k.c_str());
}

}  // namespace

const std::vector<Scenario>& scenarios() { static const std::vector<Scenario> s = make_scenarios(); return s; }

const Scenario* find_scenario(const std::string& name) {
    for (const Scenario& s : scenarios()) if (name == s.name) return &s;
    return nullptr;
}

Metrics run(const AnimationSet& set, const Scenario& sc, std::vector<Frame>* frames, const Options& opt) {
    const IAnimationRuntime& rt = *set.runtime;
    const SkeletonDef& sk = rt.skeleton();
    const Rig& rig = rt.rig();
    const float dt = 1.0f / 60.0f;
    Ground gr;
    gr.tan_slope = std::tan(sc.slope_deg / kDeg);
    std::vector<game::animlab::Box> lab_boxes;
    std::vector<game::animlab::Pad> lab_pads;
    std::vector<collision::AABB> world{ { glm::vec3(-1e5f, -1.0f, -1e5f), glm::vec3(1e5f, 0.0f, 1e5f) } };
    if (sc.lab_floor) {
        game::animlab::layout(lab_boxes, lab_pads);
        world.clear();
        for (const game::animlab::Box& b : lab_boxes) world.push_back({ b.lo, b.hi });
        gr.boxes = &lab_boxes; gr.pads = &lab_pads;
    }
    if (sc.riser > 0.f) {
        world.push_back({glm::vec3(-5,0,-30), glm::vec3(5,sc.riser,-3)});
        gr.aabbs = &world;
    }
    if (sc.ledge > 0.0f) {      // (a ledge: a box under the start, its edge 3 m ahead along the view)
        world.push_back({ glm::vec3(sc.start.x - 5.0f, 0.0f, sc.start.y - 3.0f), glm::vec3(sc.start.x + 5.0f, sc.ledge, sc.start.y + 20.0f) });
        gr.aabbs = &world;
    }
    if (sc.hill) {      // (the hillside is the terrain: no boxes - a floor far below for the controller; game_loop.cpp's rule below)
        gr.hill = true; gr.ripple = sc.hill_ripple;
        world = { { glm::vec3(-1e5f, -2001.0f, -1e5f), glm::vec3(1e5f, -2000.0f, 1e5f) } };
    }
    const bool ctrl_floor = sc.lab_floor || sc.riser > 0.f || sc.ledge > 0.0f || sc.hill;      // (the feet drawn from the controller's height)
    const bool has_ground = ctrl_floor || gr.tan_slope != 0.0f;
    game::Player p;
    p.position = glm::vec3(sc.start.x, game::Player::kHalfExtents.y + sc.ledge, sc.start.y);
    if (sc.hill) p.position.y = ground_fn(&gr, sc.start.x, sc.start.y) + game::Player::kHalfExtents.y;
    WalkContact contact;
    float off_s = 0.0f, off_run = 0.0f, off_longest = 0.0f, drop_max = 0.0f;      // ("hills": the capsule off the ground)
    p.on_ground = true;
    CharacterAnimator an(set);
    if (opt.matcher) an.tuning.matcher = *opt.matcher;
    if (opt.inertial_halflife > 0.0f) an.tuning.inertial_halflife = opt.inertial_halflife;
    if (opt.player_tuning) apply_player_tuning(an.tuning, set.db);      // (player_body.cpp: anim/player_tuning.h)
    an.tuning.predict_slow_push = opt.slow_push;
    for (const auto& [k, v] : opt.tune) apply_tune(an.tuning, k, v);
    {   // the third-person weapon style (tps.cpp tps_weapon_style), as vibe_animbench posture
        WeaponDef& w = an.weapon;
        w.ready_shift = glm::vec3(0.02f, -0.25f, 0.09f); w.ready_pitch = -0.52f; w.ready_yaw = 0.22f;
        w.hip_fire_hold = 0.4f; w.recoil_duration = 0.12f; w.eye_relief = 0.12f;
    }
    // tps.cpp tps_body_frame: the aim springs after the view; the body after the aim (aiming, or third_person_strafe) or
    // after its travel (face_travel: the default since 2026-12-12)
    float aim_yaw = sc.yaw0, aim_v = 0.0f, body_yaw = sc.yaw0, body_v = 0.0f;
    bool turning = false;
    float pitch = 0.f, pitch_v = 0.f;
    float aim_w = opt.face_travel ? 0.0f : 1.0f, aim_w_v = 0.0f, view_rate = 0.0f, last_view = 0.0f;
    PaceSync pace;
    mbricks::PolicyGate gate;
    GaitMeter meter(rt);
    bool mb_on = false;
    float base_w = 0.0f;
    uint32_t last_sw = 0;
    uint32_t flights0 = 0, flights_now = 0;      // (the airborne model's take-overs, its landings and time: "falls")
    int landings = 0;
    float air_s = 0.0f;
    AirPhase last_phase = AirPhase::Ground;

    const int n_pre = int(std::lround(sc.preroll / dt)), n = int(std::lround(sc.seconds / dt));
    for (int i = -n_pre; i < n; ++i) {
        const float t = float(i) * dt;
        Keys k = sc.keys(std::max(t, 0.0f));
        k.view_yaw += sc.yaw0;
        game::PlayerInput pin{};
        pin.ax = k.ax; pin.ay = k.ay; pin.crawl = k.crouch; pin.sprint = k.sprint; pin.aiming = k.aiming;
        p.yaw = k.view_yaw;
        for (int step = 0; step < 2; ++step) {      // (the game's 120 Hz physics)
            const auto previous = p.position;
            const float previous_vy = p.velocity.y;
            const bool was_on_ground = p.on_ground;
            game::update_player(p, pin, world, dt * 0.5f);
            if (sc.lab_floor) {      // (a sloping pad is a floor: game_loop.cpp - snapped up onto it, held down on it)
                const float half = game::Player::kHalfExtents.y, feet_now = p.position.y - half;
                float h0 = pad_top(lab_pads, p.position.x, p.position.z);
                if (h0 < feet_now - 0.7f) h0 = -1e9f;
                if (feet_now < h0) { p.position.y = h0 + half; if (p.velocity.y < 0.0f) p.velocity.y = 0.0f; p.on_ground = true; }
                else if (h0 > -1e8f && was_on_ground && !p.on_ground && p.velocity.y <= 0.5f && feet_now - h0 < 0.45f) {
                    p.position.y = h0 + half; p.velocity.y = 0.0f; p.on_ground = true;
                }
            }
            if (sc.hill) {      // (game_loop.cpp, the terrain: KEEP IN STEP - snapped up; the sticky snap within kStepDown while walkable)
                constexpr float kHalf = 0.9f, kStepDown = 0.45f, kMinGroundN = 0.55f, kD = 1.0f;
                const float gx = p.position.x, gz = p.position.z, h0 = ground_fn(&gr, gx, gz);
                const glm::vec3 nrm = glm::normalize(glm::vec3(-(ground_fn(&gr, gx + kD, gz) - ground_fn(&gr, gx - kD, gz)) / (2.0f * kD), 1.0f,
                                                               -(ground_fn(&gr, gx, gz + kD) - ground_fn(&gr, gx, gz - kD)) / (2.0f * kD)));
                const bool walkable = nrm.y > kMinGroundN;
                const float feet_now = p.position.y - kHalf;
                if (feet_now < h0) { p.position.y = h0 + kHalf; if (p.velocity.y < 0.0f) p.velocity.y = 0.0f; if (walkable) p.on_ground = true; }
                else if (walkable && was_on_ground && !p.on_ground && p.velocity.y <= 0.5f && feet_now - h0 < kStepDown) {
                    p.position.y = h0 + kHalf; p.velocity.y = 0.0f; p.on_ground = true;
                } else if (opt.walk_contact && !p.on_ground &&
                           game::follows_slope(previous,p.position,kHalf,h0,nrm,p.velocity.y,
                               [&](float x,float z){ return ground_fn(&gr,x,z); })) {
                    p.position.y=h0+kHalf;
                    p.velocity.y=0.f;
                    p.on_ground=walkable;
                }
            }
            if (set.traversal[int(game::Traverse::Fall)] >= 0) {
                const auto d = p.position - previous;
                p.traversal.finish(p.on_ground, d.y, glm::length(glm::vec2(d.x,d.z)), previous_vy, dt*.5f);
            }
        }
        // the body frame
        spring(pitch,pitch_v,k.view_pitch,.035f,dt);
        spring_angle(aim_yaw, aim_v, k.view_yaw, 0.035f, dt);
        const glm::vec2 hv(p.velocity.x, p.velocity.z);
        const bool keys = std::abs(k.ax) > 0.0f || std::abs(k.ay) > 0.0f;      // (tps.cpp: the keys or the stick - the lab sets both, a controller the keys over 35 %)
        const bool moving = keys && glm::dot(hv, hv) > 0.36f;
        const bool aim = !opt.face_travel || k.aiming;      // (tps.cpp: third_person_strafe, or the right mouse)
        const float twist = wrap_pi(aim_yaw - body_yaw);
        float target = body_yaw, half = 0.12f;
        if (aim) {
            if (moving) { target = aim_yaw; half = 0.08f; turning = false; }
            else {
                if (std::abs(twist) > 1.13f) turning = true;
                if (turning) { target = aim_yaw; half = 0.10f; if (std::abs(twist) < 0.07f) turning = false; }
            }
        } else {
            turning = false;
            if (moving) target = std::atan2(hv.x, -hv.y);
        }
        spring_angle(body_yaw, body_v, target, half, dt);
        spring(aim_w, aim_w_v, aim ? 1.0f : 0.0f, aim ? 0.05f : 0.12f, dt);
        aim_w = std::clamp(aim_w, 0.0f, 1.0f);
        view_rate += (std::clamp(wrap_pi(k.view_yaw - last_view) / dt, -12.0f, 12.0f) - view_rate) * (1.0f - std::exp(-dt * 10.0f));
        last_view = k.view_yaw;
        const glm::vec3 fwd(std::sin(body_yaw), 0.0f, -std::cos(body_yaw)), right(std::cos(body_yaw), 0.0f, std::sin(body_yaw));
        const glm::vec2 mv = pin.move_axis();
        const glm::vec3 vf(std::sin(k.view_yaw), 0.0f, -std::cos(k.view_yaw)), vr(std::cos(k.view_yaw), 0.0f, std::sin(k.view_yaw));
        const glm::vec3 wish = vf * mv.y + vr * mv.x;
        glm::vec3 desired(0.0f);
        if (glm::dot(wish, wish) > 1e-6f) desired = glm::normalize(wish) * game::kPlayerMove.max_walk_speed * game::pace_mult(k.sprint && !k.crouch, k.crouch, k.aiming) * std::min(glm::length(mv), 1.0f);
        desired *= p.traversal.uphill_speed();
        if (p.traversal.slide > 0) desired = glm::vec3(hv.x,0,hv.y);
        if (p.traversal.bracing()) desired = glm::vec3(0);
        const glm::vec3 capsule_wish = desired;      // (the controller always had the stick)
        if (k.stick && !opt.stick_moves && glm::dot(wish, wish) > 1e-6f)      // (b5754cf8's player_body.cpp read only the keys: the full pace, whatever the stick's push)
            desired = glm::normalize(wish) * game::kPlayerMove.max_walk_speed * game::pace_mult(k.sprint && !k.crouch, k.crouch, k.aiming);
        glm::vec3 feet = p.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f) - fwd * 0.11f;
        // the drawn root's human pace and soft sync (pace_sync.h; player_body.cpp)
        const glm::vec2 drawn = pace.update(glm::vec2(feet.x, feet.z), hv, glm::vec2(capsule_wish.x, capsule_wish.z), opt.pace_params, dt, opt.pace);
        if (opt.pace_sync) { feet.x = drawn.x; feet.z = drawn.y; }
        if (ctrl_floor) feet.y = p.position.y - game::Player::kHalfExtents.y - p.step_smooth_offset;      // (player_body.cpp: the eye less its height)
        else feet.y = ground_fn(&gr, feet.x, feet.z);
        gr.feet_y = feet.y;

        CharacterAnimationInput in;
        in.dt = dt;
        in.position = feet;
        in.velocity = p.velocity;
        if (opt.pace) {
            if (opt.pace_sync) in.velocity = glm::vec3(pace.drawn_vel.x, 0.0f, pace.drawn_vel.y);
            in.pace = true;
            in.pace_vel = glm::vec3(pace.vel.x, 0.0f, pace.vel.y);
            in.pace_acc = glm::vec3(pace.acc.x, 0.0f, pace.acc.y);
            in.pace_start_time = opt.pace_params.start_time; in.pace_stop_time = opt.pace_params.stop_time; in.pace_turn_rate = opt.pace_params.turn_rate;
        }
        in.face_travel = opt.face_travel && !aim;
        in.view_yaw_rate = view_rate;
        if (gr.tan_slope != 0.0f) in.velocity.y = -in.velocity.z * gr.tan_slope;
        if (ctrl_floor) in.velocity.y = p.velocity.y;
        in.desired_velocity = desired;
        in.facing_yaw = body_yaw;
        in.aim_pitch = pitch * aim_w;
        in.aim_yaw = std::clamp(wrap_pi(aim_yaw - body_yaw), -1.55f, 1.55f) * aim_w;
        in.grounded = p.on_ground;
        if (i >= 0) {      // ("hills")
            if (!p.on_ground) { off_s += dt; off_run += dt; off_longest = std::max(off_longest, off_run); } else off_run = 0.0f;
            if (has_ground) drop_max = std::max(drop_max, p.position.y - game::Player::kHalfExtents.y - ground_fn(&gr, p.position.x, p.position.z));
        }
        if (sc.flicker > 0 && t >= 1.0f && (int(std::lround(t / dt)) % 30) < sc.flicker) in.grounded = false;      // (the flag drops out)
        if (opt.walk_contact && (ctrl_floor || sc.flicker)) {
            in.grounded = contact.grounded(in.grounded, pin.jump, p.velocity.y, dt,
                p.position.y-game::Player::kHalfExtents.y, game::Player::kHalfExtents.x*.9f,
                [&](float x,float z){ return ground_fn(&gr,p.position.x+x,p.position.z+z); });
        }
        in.crouch = p.crouch_factor;
        in.traversal = p.traversal.pose();
        in.player_motion = opt.player_layers;      // (the game's own player: body_drive::fill)
        const float S = game::Player::kBodyScale;
        in.eye_local = glm::vec3(0.0f, game::Player::kHalfExtents.y + p.eye_offset_y(), -0.11f) / S;
        in.stand_eye_height = game::Player::kBodyEyeHeight;
        in.first_person = false;
        in.sight_aim = true;
        in.aiming = k.aiming;
        in.held = HeldItem::Rifle;
        in.has_aim_point = true;
        in.aim_point = in.eye_local + 30.f * glm::vec3(std::sin(in.aim_yaw)*std::cos(in.aim_pitch), std::sin(in.aim_pitch), -std::cos(in.aim_yaw)*std::cos(in.aim_pitch));
        if (has_ground) { in.ground_height = ground_fn; in.ground_user = &gr; }
        if (sc.scene_speed > 0.0f) {      // ("scenewalk": a story scene's `act t walk` - put along a line, facing it; player_body.cpp)
            const glm::vec3 f0(std::sin(sc.yaw0), 0.0f, -std::cos(sc.yaw0));
            const glm::vec3 v = f0 * sc.scene_speed;
            in.position = glm::vec3(sc.start.x, 0.0f, sc.start.y) + f0 * (sc.scene_speed * (t + sc.preroll));
            in.velocity = v; in.desired_velocity = v; in.facing_yaw = sc.yaw0; in.grounded = true;
            if (sc.scene_turn) {      // ("lean": the scene turns him - the position stepped along the facing each frame, as story.cpp moves him)
                static glm::vec3 sp(0.0f); static float sy = 0.0f;
                const float tt = t + sc.preroll;
                if (i == -n_pre) { sp = glm::vec3(sc.start.x, 0.0f, sc.start.y); sy = sc.yaw0; }
                auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
                float speed = 0.0f;
                if (tt < 3.0f) speed = 1.7f * ease(tt / 2.0f);
                else if (tt < 4.6f) {
                    speed = 1.7f * (1.0f - ease((tt - 3.0f) / 1.6f));
                    sy = sc.yaw0 + 1.8326f * ease((tt - 3.0f) / 1.6f);
                }
                else if (tt < 5.0f) { speed = 0.0f; }
                else speed = 2.2f * ease((tt - 5.0f) / 1.5f);
                const glm::vec3 fy(std::sin(sy), 0.0f, -std::cos(sy));
                sp += fy * (speed * dt);
                in.position = sp; in.velocity = fy * speed; in.desired_velocity = in.velocity; in.facing_yaw = sy;
            }
            if (sc.scene_step > 0) {      // ("sceneturn": standing 1 s, then the turn / the step aside over 1 s, then standing 2 s - story.cpp's rules)
                const float tt = t + sc.preroll, dur = sc.scene_step >= 5 ? 1.4f : 1.0f, u = std::clamp((tt - 1.0f) / dur, 0.0f, 1.0f), e = u * u * (3.0f - 2.0f * u);
                auto turn = [](float a, float b, float k) { return a + std::remainder(b - a, 6.2831853f) * k; };
                const float y0 = sc.yaw0, y1 = sc.yaw0 + 1.5708f;
                const glm::vec3 base(sc.start.x, 0.0f, sc.start.y);
                // (the step: 0.7 m to the front-right, between the two facings - as at the lift: in through the doors, turned to the panel)
                const float ya = sc.yaw0 + 0.6f;
                const glm::vec3 dir(std::sin(ya), 0.0f, -std::cos(ya)), d = sc.scene_step == 1 ? glm::vec3(0.0f) : dir * 0.7f;
                const float flat = glm::length(d), speed = flat / dur * 6.0f * u * (1.0f - u), yt = flat > 0.05f ? std::atan2(d.x, -d.z) : y0;
                in.position = base + d * e;
                float yaw = turn(y0, y1, e);
                if (sc.scene_step == 2) {
                    const float k_in = std::clamp(u / 0.3f, 0.0f, 1.0f), k_out = std::clamp((u - 0.7f) / 0.3f, 0.0f, 1.0f);
                    yaw = k_out > 0.0f ? turn(yt, y1, k_out * k_out * (3.0f - 2.0f * k_out)) : turn(y0, yt, k_in * k_in * (3.0f - 2.0f * k_in));
                }
                if (sc.scene_step == 9) {      // (as it was, over 1.4 s: the fair comparison)
                    const float k_in = std::clamp(u / 0.3f, 0.0f, 1.0f), k_out = std::clamp((u - 0.7f) / 0.3f, 0.0f, 1.0f);
                    yaw = k_out > 0.0f ? turn(yt, y1, k_out * k_out * (3.0f - 2.0f * k_out)) : turn(y0, yt, k_in * k_in * (3.0f - 2.0f * k_in));
                }
                if (sc.scene_step == 7 || sc.scene_step == 8) {      // (two parts of half the time each: 7 the step, then the turn; 8 the turn, then the step)
                    const float ua = std::clamp(u * 2.0f, 0.0f, 1.0f), ub = std::clamp(u * 2.0f - 1.0f, 0.0f, 1.0f);
                    auto sm = [](float x) { return x * x * (3.0f - 2.0f * x); };
                    const float us = sc.scene_step == 7 ? ua : ub, ur = sc.scene_step == 7 ? ub : ua;      // (step, turn)
                    in.position = base + d * sm(us);
                    yaw = sc.scene_step == 7 ? (ur > 0.0f ? turn(y0, y1, sm(ur)) : y0) : turn(y0, y1, sm(ur));
                    const float sp = (us > 0.0f && us < 1.0f) ? flat / (0.5f * dur) * 6.0f * us * (1.0f - us) : 0.0f;
                    in.facing_yaw = yaw;
                    in.velocity = flat > 0.05f ? d / flat * sp : glm::vec3(0.0f);
                    in.desired_velocity = in.velocity;
                } else {
                in.facing_yaw = yaw;
                in.velocity = (sc.scene_step == 2 || sc.scene_step == 4 || sc.scene_step == 6 || sc.scene_step == 9) ? glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)) * speed : (flat > 0.05f ? d / flat * speed : glm::vec3(0.0f));
                in.desired_velocity = in.velocity;
                }
            }
            if (sc.scene_ride) {      // ("lean": walked 1.5 s, carried 40 m in a clip for 2 s - the bus, the stand-up - then walking on)
                const float tt = t + sc.preroll;
                const float ride = std::clamp((tt - 1.5f) / 2.0f, 0.0f, 1.0f);
                const float walked = std::min(tt, 1.5f) + std::max(tt - 3.5f, 0.0f);
                in.position = glm::vec3(sc.start.x, 0.0f, sc.start.y) + f0 * (sc.scene_speed * walked) + glm::vec3(40.0f * ride, 0.0f, 0.0f);
                if (tt >= 1.5f && tt < 3.5f) {
                    in.velocity = in.desired_velocity = glm::vec3(0.0f);
                    in.action_clip = 0; in.action_time = 0.0f; in.action_in_place = true;
                }
            }
            in.face_travel = sc.scene_face_travel; in.view_yaw_rate = sc.scene_view_rate;
            in.aim_yaw = 0.0f; in.aim_pitch = 0.0f; in.aiming = false; in.has_aim_point = false;
            feet = in.position; body_yaw = in.facing_yaw;
            if (sc.scene_empty_hands) in.held = HeldItem::None;
            if (sc.scene_ground_below > 0.0f) {      // (the floor the scene stands him on is not in the ground he is given)
                static float below = 0.0f;
                below = sc.scene_ground_below;
                in.ground_height = [](void*, float, float) { return -below; };
                in.ground_user = nullptr;
            }
        }
        player_walk_band(an.tuning, k.aiming, opt.walk_band);      // (player_body.cpp: anim/player_tuning.h)
        if (opt.preview_action >= 0) {
            in.action_clip = opt.preview_action;
            in.action_time = std::max(0.f, t);
            in.arms_over_clip = !opt.raw_action;
            in.smooth_action_arms = !opt.raw_action;
            if (opt.raw_action) in.held = HeldItem::None;
        }
        // the MotionBricks policy, as mbricks_player.cpp classifies the player - and, with Options::base_pose, its pose
        {
            mbricks::LocoIn li;
            const glm::vec3 v = glm::length(glm::vec2(in.desired_velocity.x, in.desired_velocity.z)) > 0.1f ? in.desired_velocity : in.velocity;
            li.wish_fwd = glm::dot(v, fwd);
            li.wish_right = glm::dot(v, right);
            li.crouch = opt.base_pose && in.crouch > 0.5f;      // (counted only when the model runs: the policy's numbers without it stay as they were)
            if (glm::length(glm::vec2(v.x, v.z)) > 0.3f) {
                const glm::vec2 d = glm::normalize(glm::vec2(v.x, v.z));
                li.stairs = mbricks::stairs_ahead([&](float s) { return ground_fn(&gr, feet.x + d.x * s, feet.z + d.y * s); });
            }
            const bool on = gate.update(mbricks::uses_model(mbricks::classify(li), opt.base_pose ? opt.base_mode : int(mbricks::kSelective)), dt);
            mb_on = on;
            if (opt.base_pose) {
                const float S = game::Player::kBodyScale;
                const glm::vec3 bf(std::sin(in.facing_yaw), 0.0f, -std::cos(in.facing_yaw)), br(std::cos(in.facing_yaw), 0.0f, std::sin(in.facing_yaw));
                BaseTick bt{ in, an.model(),
                             glm::mat4(glm::vec4(br * S, 0.0f), glm::vec4(0.0f, S, 0.0f, 0.0f), glm::vec4(-bf * S, 0.0f), glm::vec4(in.position, 1.0f)),
                             on && in.grounded && sc.scene_speed <= 0.0f };
                struct G { float (*fn)(void*, float, float); void* user; } g{ ground_fn, &gr };
                if (has_ground) {
                    bt.ground = [](void* u, float x, float z, float) { const G* q = static_cast<const G*>(u); return q->fn(q->user, x, z); };
                    bt.ground_user = &g;
                }
                in.base_override = opt.base_pose(bt);
                base_w = in.base_override ? in.base_override->weight : 0.0f;
            }
        }
        an.update(in);

        // ---- measures ----
        const auto model = an.model();
        const AnimDebug& g = an.debug();
        if (i == 0) flights0 = g.flights;
        if (i >= 0) { if (g.air_phase != AirPhase::Ground) air_s += dt; if (g.air_phase == AirPhase::Land && last_phase != AirPhase::Land) ++landings; }
        last_phase = g.air_phase; flights_now = g.flights;
        meter.frame(model, an.local(), feet, body_yaw, g, glm::length(hv), dt, i >= 0, t, has_ground ? ground_fn : nullptr, &gr, mb_on);
        const bool sw = g.switches != last_sw;
        last_sw = g.switches;
        if (static const char* tr = std::getenv("VIBE_GAIT_TRACE"); tr && i >= 0 && (*tr == '*' || sc.name == tr)) {      // VIBE_GAIT_TRACE=<scenario|*>: every frame of the harness's run on stdout
            float ext[2] = {};      // (each leg's hip-to-ankle distance as a share of its length: 0.998 is the IK's stop)
            for (int s = 0; s < 2; ++s) {
                const int u = rig[s == 0 ? Role::LeftUpLeg : Role::RightUpLeg], l = rig[s == 0 ? Role::LeftLeg : Role::RightLeg], f = rig[s == 0 ? Role::LeftFoot : Role::RightFoot];
                const glm::vec3 pu(model[size_t(u)][3]), pl(model[size_t(l)][3]), pf(model[size_t(f)][3]);
                ext[s] = glm::length(pf - pu) / (glm::length(pl - pu) + glm::length(pf - pl));
            }
            const int pj = meter.last_pop_joint();
            if (g.match.frame >= 0) {      // (the last search's best: how many frames of its piece were left after it)
                const MotionRange& r = set.db.range_of(uint32_t(g.match.frame));
                std::printf("  best %d left %d tail %u cost %.2f cur %.2f%s", g.match.frame, int(r.first + r.count) - g.match.frame, r.tail, double(g.match.cost), double(g.current_cost), g.fallback ? " FB" : "");
            }
            std::printf("  t %.3f cm %5.1f %-12s pop %5.1f %-12s turn %5.1f | %s %.2f%s%s%s%s | lock %d%d contact %d%d lag %.3f %.3f ext %.3f %.3f knee %.1f slide %.0f %.0f | rate %.2f stride %.2f warp %.2f | v %.2f anim %.2f e %.3f\n",
                        double(t), double(meter.last_pop_cm()), meter.last_pop_cm_joint(), double(meter.last_pop()), pj >= 0 ? sk.names[size_t(pj)].c_str() : "-", double(meter.last_turn()), g.clip >= 0 ? rt.clip(g.clip).name.c_str() : "-",
                        double(g.clip_time), g.mirrored ? " M" : "", sw ? " SWITCH" : "", g.stop_match ? " STOPMATCH" : "", g.pivot ? " PIVOT" : "", int(g.locked[0]), int(g.locked[1]), int(g.contact[0]), int(g.contact[1]),
                        double(g.lock_lag[0]), double(g.lock_lag[1]), double(ext[0]), double(ext[1]), double(meter.last_knee()), double(meter.last_slide(0)), double(meter.last_slide(1)),
                        double(g.rate), double(g.stride), double(g.warp), double(g.speed),
                        double(g.anim_speed), double(g.inertial_energy));
        }
        if (frames && i >= 0) {
            Frame f;
            if (opt.export_skin) {
                f.skin.resize(model.size());
                rt.skinning_matrices(model, f.skin);
                f.skin.push_back(an.weapon_frame());
            }
            f.model.resize(model.size());
            for (size_t j = 0; j < model.size(); ++j) f.model[j] = glm::vec3(model[j][3]);
            f.feet = feet;
            f.yaw = body_yaw;
            f.pivot = g.pivot;
            f.angular_pop = meter.last_pop();
            for (int side=0;side<2;++side) {
                f.contact[side]=g.contact[side];
                f.locked[side]=g.locked[side];
                const int joint=rig[side ? Role::RightFoot : Role::LeftFoot];
                if (joint<0) continue;
                const glm::vec3 foot=f.model[size_t(joint)];
                const glm::vec3 world=feet+right*foot.x-fwd*foot.z;
                f.ground[side]=has_ground ? ground_fn(&gr,world.x,world.z)-feet.y : 0.f;
            }
            f.mirrored = g.mirrored;
            f.switched = sw;
            for (int a=0; a<2; ++a) f.moving_aim[a] = g.moving_aim[a];
            f.base_weight = base_w;
            f.clip = g.clip; f.clip_time = g.clip_time;      // (2026-12-13, "leanback": which capture frame)
            frames->push_back(std::move(f));
        }
    }
    Metrics m = meter.result();
    m.flights = int(flights_now - flights0); m.landings = landings; m.air_s = air_s;
    m.off_ground_s = off_s; m.off_ground_longest = off_longest; m.drop_max = drop_max;
    return m;
}

}  // namespace vibe::anim::gait
