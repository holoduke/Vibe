// THIRD PERSON: the over-the-shoulder camera (T toggles it, the middle mouse button swaps the
// shoulder; setting `third_person`, saved). On foot and swimming only - in a car, an aircraft,
// getting in or out, the rocket camera, the views keep their own cameras (hud_mode() is OnFoot).
//
//  - The camera: behind and to the right of the body, a little above the head (3.3 m back, 0.65 m
//    to the side), looking the way the view looks (mouse / look stick as always). Aiming (right
//    mouse) brings it in to 1.25 m over the shoulder and narrows the view (world_render.cpp).
//    Something between the head and the camera (the physics' bodies - walls, cars, rocks - the
//    player's static colliders, the ground) pulls it in at once; it eases back out. Placed from
//    the interpolated eye of the frame (compute_frame_view), so it follows without jitter.
//  - The crosshair stays in the middle of the screen. Where it points is the first thing the ray
//    from the camera meets BEYOND the body (aim_point); a shot leaves the body's eye toward that
//    point (shot_aim), so it goes where the crosshair is, the barrel's own place only shaping the
//    tracer (combat.cpp).
//  - The body: the local player's own animator, posed as other players see it (first_person off:
//    the rifle shouldered, the head drawn), drawn by the path that draws another player
//    (draw_viewmodel with mp_->draw = this body: motion vectors of its own, the gun in its hands).
//    It turns to the aim when aiming or for 1.5 s after a shot, else to where it goes; standing
//    still it keeps its way. The keys move along the VIEW (player_body.cpp: the wish).
//  - Multiplayer (2026-12-13, protocol 56): what drives this body (engine/body_drive.h Drive: body_drive_local) is what
//    is sent, and every other machine turns and aims its copy by the same rule (net_anim.h remote_body_input).
//
// Test hooks: VIBE_TEST_TPS=1 / 0 (on / off, whatever the setting says), VIBE_TEST_TPS_LEFT=1
// (the left shoulder), VIBE_LOG_TPS=1 (camera, distance, aim point once a second),
// VIBE_LOG_HEIGHTS=1 (the player's eye and the nearest drawn person's head, every 2 s).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/arrest.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/vk_engine/internal.h"
#include "anim/character_animator.h"
#include "anim/pistol_hold.h"
#include "game/break_action.h"
#include "anim/arm_swivel.h"
#include "engine/fp_body.h"
#include "engine/vk_engine/hud_mode.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/physics_world.h"
#include "engine/window.h"
#include "engine/log.h"
#include "engine/vk_engine/player/mbricks_player.h"
#include "engine/vk_engine/player/walk_course.h"
#include "game/collision.h"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {
// The camera's place over the shoulder (metres): back along the view, to the side, above the eye.
// (2026-12-03, "show a little more of the character. slightly zoomed out": 2.7 m back / 0.22 m up before -
// the body was cut at the calves; 22 % further back and 8 cm higher shows it to the feet. Aiming is as it was.)
constexpr float kBack = 3.3f, kSide = 0.65f, kUp = 0.30f;
constexpr float kBackAds = 1.25f, kSideAds = 0.5f, kUpAds = 0.10f;
constexpr float kMargin = 0.22f;          // kept between the camera and what it would meet
constexpr float kAimRange = 1500.0f;      // the crosshair's ray (beyond: a point that far out)
// (how long the body keeps facing the aim after a shot, when the hips turn in place: engine/body_drive.h)

float ease(float dt, float tau) { return 1.0f - std::exp(-dt / std::max(tau, 1e-4f)); }
using body_drive::wrap_pi;
using body_drive::spring;          // (a critically damped spring: no overshoot, no jitter)
}  // namespace

void BodySys::tps_destroy() { delete eng.tps_; eng.tps_ = nullptr; }

bool BodySys::tps_active() const {
    // (a talk - people/talk.cpp - shows the body too: its film camera stands round the two, over the player's shoulder)
    if (eng.sys<TalkSys>().talk_active() && eng.body_animator_ && !eng.body_bones_.empty()) return true;
    if (eng.sys<ArrestSys>().mine() && eng.body_animator_ && !eng.body_bones_.empty()) return true;      // (an arrest: people/arrest_world.cpp)
    return (eng.game_.third_person || eng.sys<PartySys>().party_dancing() || (eng.tps_ && eng.tps_->chute.active)) && eng.body_animator_ && !eng.body_bones_.empty() && !eng.fly_mode_ && !eng.sys<PilotSys>().pilot_flying() && !eng.sys<CharterSys>().aboard() &&
           eng.sys<HudSys>().hud_mode() == HudMode::OnFoot;
}

void BodySys::tps_keys(InputFrame& in) {
    if (!eng.tps_) eng.tps_ = new TpsState();
    TpsState& S = *eng.tps_;
    static bool test_done = false;
    if (!test_done) {
        test_done = true;
        if (const char* e = std::getenv("VIBE_TEST_TPS")) eng.game_.third_person = std::atoi(e) != 0;
        if (const char* e = std::getenv("VIBE_TEST_TPS_LEFT")) eng.game_.third_person_left = std::atoi(e) != 0;
    }
    if (eng.state_ == State::Playing) {
        if (in.tps_key && !S.prev_key) {
            eng.game_.third_person = !eng.game_.third_person;
            log::infof("[tps] third person %s (T)", eng.game_.third_person ? "on" : "off");
        }
        if (in.shoulder_key && !S.prev_shoulder && tps_active()) eng.game_.third_person_left = !eng.game_.third_person_left;
    }
    S.prev_key = in.tps_key;
    S.prev_shoulder = in.shoulder_key;
    // VIBE_TEST_STAGES=<start>,<frames>:<stage>/<stage>/..: several views of the held weapon in ONE run - stage k from frame
    // start + k * frames (the first from the beginning), each "<weapon><f|t>[<orbit>]": the weapon in the hand (as
    // VIBE_TEST_WEAPON: 0, 2; 3 empty hands), first person or third, and in third person the picture's camera as
    // VIBE_TEST_TPS_ORBIT says (e.g. "2t90,1.3,0.35"), then "!" (the weapon lowered) and / or "^" (aimed), and "@<n>" at the end: the
    // player's body (settings player_mh). With VIBE_SHOT_SEQ=<frames>,<stages-1>: a picture at the end of each.
    if (static const char* st = std::getenv("VIBE_TEST_STAGES"); st && eng.state_ == State::Playing) {      // VIBE_TEST_STAGES=<start>,<frames>:<weapon><f|t>[<orbit>][@<body>]/..: several views of the held weapon in one run (weapon, first or third person, the picture camera, the body)
        static int start = 0, every = 0;
        static std::vector<std::string> stages;
        if (every == 0) {
            const char* c = std::strchr(st, ':');
            if (std::sscanf(st, "%d,%d", &start, &every) != 2 || !c) every = -1;
            for (const char* q = c ? c + 1 : nullptr; q && *q;) {
                const char* e = std::strchr(q, '/');
                stages.emplace_back(q, e ? size_t(e - q) : std::strlen(q));
                q = e ? e + 1 : nullptr;
            }
        }
        if (every > 0 && !stages.empty()) {
            const int k = std::min(std::max(int(eng.frame_number_) - start, 0) / every, int(stages.size()) - 1);
            std::string g = stages[size_t(k)];
            // ("...@<n>": the player's body for that stage, as the setting player_mh - 0 soldier, 1 man, 2 woman)
            if (const size_t at = g.find('@'); at != std::string::npos) { eng.game_.player_mh = std::atoi(g.c_str() + at + 1); g.resize(at); }
            // ("...!" last: the held weapon lowered for that stage - vk_engine.h set_weapon_lowered; before "@<n>")
            // ("...^" last: aimed through the sight for that stage, as the right mouse held - 2026-12-10, guns3; "!" and "^" in either order)
            bool lower = false, aim = false;
            while (!g.empty() && (g.back() == '!' || g.back() == '^')) { (g.back() == '!' ? lower : aim) = true; g.pop_back(); }
            eng.set_weapon_lowered(lower);
            if (aim && eng.gun_in_hand()) eng.body_aim_ = true;
            if (g.size() >= 2) {
                eng.weapon_ = std::clamp(g[0] - '0', 0, 5); eng.holstered_ = eng.weapon_ == 3; if (eng.holstered_ || eng.weapon_ == 0) eng.weapon_ = 2; else if (eng.weapon_ >= 4) --eng.weapon_;
                eng.game_.third_person = g[1] == 't';
                S.test_orbit = g.size() > 2 ? g.substr(2) : std::string();
            }
        }
    }
    // VIBE_TEST_TPS_AIM=<pitch>,<yaw> (degrees): the view held at that pitch and that yaw from where
    // the game started, aiming (right mouse held); the hips stay on the starting yaw (up to kTurnAt).
    if (static const char* ta = std::getenv("VIBE_TEST_TPS_AIM"); ta) {
        if (!S.test_aim) {
            float p = 0.0f, y = 0.0f; int up = 1;
            std::sscanf(ta, "%f,%f,%d", &p, &y, &up);
            S.test_aim = true; S.test_pitch = glm::radians(p); S.test_yaw = glm::radians(y); S.test_base = eng.player_.yaw; S.test_up = up != 0;
        }
        eng.player_.yaw = S.test_base + S.test_yaw;
        eng.player_.pitch = S.test_pitch;
        eng.body_aim_ = S.test_up;              // (a third number 0: the same view at the hip, not aimed)
    }
    // VIBE_TEST_TPS_SHOT=<frame>: one shot's kick at that frame (the body's recoil and hip fire only:
    // nothing leaves the gun) - mid-recoil captures; the "[tps] sight:" line is then logged every frame for 12.
    if (static const int shot_at = std::getenv("VIBE_TEST_TPS_SHOT") ? std::atoi(std::getenv("VIBE_TEST_TPS_SHOT")) : -1; shot_at >= 0 && int(eng.frame_number_) == shot_at)
        ++eng.body_shot_seq_;
    // VIBE_TEST_TPS_WALK=<keys>[,<frame>]: from that frame on (default 120) the movement keys held -
    // any of f b l r (forward, back, left, right) - the view not turned (run without VIBE_TEST_HOLD).
    if (eng.state_ == State::Playing) mbricks_player::test_keys(in, eng.player_.yaw, eng.player_.pitch, eng.frame_number_);      // (VIBE_TEST_MBRICKS: player/mbricks_player.h)
    if (bool third = true; eng.state_ == State::Playing && mbricks_player::test_view(eng.frame_number_, third)) eng.game_.third_person = third;
    if (glm::vec3 tp; eng.state_ == State::Playing && mbricks_player::test_teleport(eng.frame_number_, tp, eng.player_.yaw)) {      // (VIBE_TEST_MBRICKS2=<f>,mall: on to the beach stairway)
        eng.player_.position = tp; eng.player_.velocity = glm::vec3(0.0f); eng.player_.on_ground = false; eng.player_.vault = {};
    }
    if (eng.state_ == State::Playing && walk_course::on()) {      // (VIBE_TEST_COURSE: player/walk_course.h)
        std::string shot;
        if (walk_course::keys(in, eng.player_, eng.frame_number_, S.test_orbit, shot, [](void* u, float x, float z) { return static_cast<const VulkanEngine*>(u)->sample_terrain_height(x, z); }, &eng)) {
            eng.player_.on_ground = false;
            // (a yaw of 900 + d: before the nearest rail or wall of a road, d m from it, facing it)
            if (float d = walk_course::rail_ahead(); d >= 0.0f) {
                std::vector<game::Bar> bars; eng.sys<RoadFurnitureSys>().hw_bars(eng.player_.position, 40.0f, bars);
                glm::vec3& p = eng.player_.position; const game::Bar* best = nullptr;
                const auto far_ = [&](const game::Bar& b) { return glm::distance(glm::vec2(b.foot.x, b.foot.z), glm::vec2(p.x, p.z)); };
                for (const game::Bar& b : bars) if (!best || far_(b) < far_(*best)) best = &b;
                if (best) {
                    glm::vec2 n = best->normal(); if (glm::dot(n, glm::vec2(best->foot.x - p.x, best->foot.z - p.z)) < 0.0f) n = -n;
                    p.x = best->foot.x - n.x * (best->thick + d); p.z = best->foot.z - n.y * (best->thick + d);
                    eng.player_.yaw = std::atan2(n.x, -n.y);
                    p.y = std::max(eng.sample_terrain_height(p.x, p.z), best->foot.y) + game::Player::kHalfExtents.y + 0.05f;
                    log::infof("[course] before the rail at %.1f %.1f, top %.2f, yaw %.0f", double(best->foot.x), double(best->foot.z), double(best->high), double(glm::degrees(eng.player_.yaw)));
                } else log::infof("[course] no rail within 40 m");
            }
        }
        if (!shot.empty() && eng.pending_screenshot_path_.empty()) eng.pending_screenshot_path_ = shot;
    }
    if (static const char* tw = std::getenv("VIBE_TEST_TPS_WALK"); tw && eng.state_ == State::Playing) {
        static const int from = std::strchr(tw, ',') ? std::atoi(std::strchr(tw, ',') + 1) : 120;
        if (int(eng.frame_number_) >= from)
            for (const char* c = tw; *c && *c != ','; ++c) {
                if (*c == 'f') in.fwd = true;
                if (*c == 'b') in.back = true;
                if (*c == 'l') in.left = true;
                if (*c == 'r') in.right = true;
                if (*c == 'c') in.crawl = true;        // (crouched)
                if (*c == 's') in.sprint = true;
            }
    }

    // VIBE_LOG_HEIGHTS=1: how tall the player stands against the people drawn near (by numbers).
    static const bool log_h = std::getenv("VIBE_LOG_HEIGHTS") != nullptr;
    // (VIBE_LOG_HEIGHTS=<metres> above 1: the range in which people are measured - 25 m when it is just set; 2026-12-11, agent cast3fix)
    static const float kHeightsRange = log_h && std::atof(std::getenv("VIBE_LOG_HEIGHTS")) > 1.0 ? float(std::atof(std::getenv("VIBE_LOG_HEIGHTS"))) : 25.0f;
    if (log_h && eng.frame_number_ % 240 == 0) {
        const float eye_feet = game::Player::kHalfExtents.y + eng.player_.eye_offset_y();
        const float ground = eng.sample_terrain_height(eng.player_.position.x, eng.player_.position.z);
        const int head = body_bone("Head");
        log::infof("[heights] player: eye %.3f m above the feet (capsule %.2f m, crouch %.2f), eye %.2f m above the ground here; mesh scale %.3f (model eye %.2f m) x the player's %.3f -> "
                   "the player's soldier's crown %.3f m; field of view %.0f across at 16:9 = %.1f vertical, %.0f across this %ux%u window",
                   double(eye_feet), double(2.0f * game::Player::kHalfExtents.y), double(eng.player_.crouch_factor),
                   double(eng.player_.eye_position().y - ground), double(eng.body_scale_), double(game::Player::kBodyEyeHeight), double(game::Player::kBodyScale),
                   double(1.891f * eng.body_scale_ * game::Player::kBodyScale),
                   double(eng.rt_.fov_horizontal_deg), double(eng.rt_.fov_vertical_deg()),
                   double(glm::degrees(2.0f * std::atan(std::tan(glm::radians(eng.rt_.fov_vertical_deg()) * 0.5f) * float(eng.swapchain_extent_.width) / float(std::max(1u, eng.swapchain_extent_.height))))),
                   eng.swapchain_extent_.width, eng.swapchain_extent_.height);
        const MpAvatar* best = nullptr; float bd = 12.0f;
        for (const MpAvatar& a : eng.npc_bodies_) {
            if (!a.drawn) continue;
            const float d = glm::distance(glm::vec3(a.model[3]), eng.player_.position);
            if (d < bd) { bd = d; best = &a; }
        }
        if (best && head >= 0 && best->pose_rows.size() >= size_t(head + 1) * 3) {
            const MpAvatar& a = *best;
            const PersonLook L = a.person ? people_look(a.person, a.dress) : people_soldier_look();
            const glm::mat4 bm = a.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
            const glm::vec4* r = &a.pose_rows[size_t(head) * 3];
            const bool built = a.build > 0 && a.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[a.build].size() > size_t(head);
            const glm::vec3 rest = built ? eng.people_->build_joints[a.build][size_t(head)] : eng.body_bones_[size_t(head)].head;
            const glm::vec3 posed(glm::dot(glm::vec3(r[0]), rest) + r[0].w, glm::dot(glm::vec3(r[1]), rest) + r[1].w, glm::dot(glm::vec3(r[2]), rest) + r[2].w);
            const glm::vec3 hw(bm * glm::vec4(posed, 1.0f));
            const float feet = a.model[3].y;
            // (the crown over the head joint and the eye over it, from the meshes: 1.891 and 1.771 against the joint's 1.736 model units)
            log::infof("[heights] nearest person %.1f m away (%s, build %d, height x%.3f): head joint %.3f m above its feet -> eye ~%.3f, crown ~%.3f m",
                       double(bd), L.female ? "a woman" : "a man", int(a.build), double(L.height), double(hw.y - feet),
                       double(hw.y - feet + 0.035f * eng.body_scale_ * L.height), double(hw.y - feet + 0.155f * eng.body_scale_ * L.height));
        }
        // (and every person drawn within 25 m who is not seated: their eyes over their feet, men and women apart)
        if (head >= 0) {
            float sum[2] = { 0.0f, 0.0f }; int n[2] = { 0, 0 };
            for (const MpAvatar& a : eng.npc_bodies_) {
                if (!a.drawn || a.seated || a.corpse || !a.person || a.pose_rows.size() < size_t(head + 1) * 3) continue;
                if (glm::distance(glm::vec3(a.model[3]), eng.player_.position) > kHeightsRange) continue;
                const PersonLook L = people_look(a.person, a.dress);
                const glm::mat4 bm = a.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
                const glm::vec4* r = &a.pose_rows[size_t(head) * 3];
                const bool built = a.build > 0 && a.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[a.build].size() > size_t(head);
                const glm::vec3 rest = built ? eng.people_->build_joints[a.build][size_t(head)] : eng.body_bones_[size_t(head)].head;
                const glm::vec3 posed(glm::dot(glm::vec3(r[0]), rest) + r[0].w, glm::dot(glm::vec3(r[1]), rest) + r[1].w, glm::dot(glm::vec3(r[2]), rest) + r[2].w);
                const float eye = glm::vec3(bm * glm::vec4(posed, 1.0f)).y - a.model[3].y + 0.035f * eng.body_scale_ * L.height;
                sum[L.female ? 1 : 0] += eye; ++n[L.female ? 1 : 0];
                // (who is out of the adult range: an eye under 1.45 or over 1.83 m - a person 1.55 .. 1.95 m tall)
                if (eye < 1.45f || eye > 1.83f) {
                    // (and its hips: a short trunk or bent knees; and the head joint at rest, from the build's own joints)
                    const int hips = body_bone("Hips");
                    float hy = 0.0f;
                    if (hips >= 0 && a.pose_rows.size() >= size_t(hips + 1) * 3) {
                        const glm::vec4* rh = &a.pose_rows[size_t(hips) * 3];
                        const glm::vec3 hr = built ? eng.people_->build_joints[a.build][size_t(hips)] : eng.body_bones_[size_t(hips)].head;
                        hy = glm::vec3(bm * glm::vec4(glm::dot(glm::vec3(rh[0]), hr) + rh[0].w, glm::dot(glm::vec3(rh[1]), hr) + rh[1].w, glm::dot(glm::vec3(rh[2]), hr) + rh[2].w, 1.0f)).y - a.model[3].y;
                    }
                    log::warnf("[heights] person %u (%s, build %d, MetaHuman %d, dress %d, outfit %d, height x%.3f, seated %d, anim level %d, mesh level %d) at %.1f m: eye %.3f m over the feet, hips %.3f; at rest its head joint %.3f",
                               a.person, L.female ? "a woman" : "a man", int(a.build), int(L.mh), int(a.dress), int(L.outfit), double(L.height), int(a.seated), int(a.lod), int(a.mesh_lod),
                               double(glm::distance(glm::vec3(a.model[3]), eng.player_.position)), double(eye), double(hy), double(rest.y * L.height));
                }
            }
            if (n[0] + n[1] > 0)
                log::infof("[heights] people on their feet within 25 m: %d men, eye %.3f m on average; %d women, eye %.3f; all %.3f m (the player's %.3f)",
                           n[0], n[0] ? double(sum[0] / float(n[0])) : 0.0, n[1], n[1] ? double(sum[1] / float(n[1])) : 0.0,
                           double((sum[0] + sum[1]) / float(n[0] + n[1])), double(eye_feet));
        }
    }
}

// The first thing on the segment a -> a + dir * len: the physics' bodies, the player's static
// colliders, the ground. Returns the free length.
static float tps_free_len(const VulkanEngine* e, const PhysicsWorld* ph, const std::vector<collision::AABB>& boxes, size_t n_static,
                          glm::vec3 a, glm::vec3 dir, float len, float (VulkanEngine::*ground)(float, float) const) {
    float best = len;
    if (ph) {
        const PhysicsWorld::RayHit h = ph->raycast(a, dir, len);
        if (h.hit) best = std::min(best, h.distance);
    }
    const glm::vec3 b = a + dir * len;
    for (size_t i = 0; i < std::min(n_static, boxes.size()); ++i) {
        float t;
        if (collision::segment_aabb(a, b, boxes[i].min, boxes[i].max, t) && t > 0.0f) best = std::min(best, t * len);
    }
    // the ground: a few samples along it (the camera stays a little above it)
    const int n = 6;
    for (int i = 1; i <= n; ++i) {
        const float s = best * float(i) / float(n);
        const glm::vec3 p = a + dir * s;
        if (p.y < (e->*ground)(p.x, p.z) + 0.15f) { best = std::max(0.0f, best * float(i - 1) / float(n)); break; }
    }
    return best;
}

// What the crosshair is on: from the camera along the view, beyond the body.
static glm::vec3 tps_aim_point(const VulkanEngine* e, const PhysicsWorld* ph, glm::vec3 cam, glm::vec3 fwd, glm::vec3 eye,
                               float (VulkanEngine::*ground)(float, float) const) {
    const float t0 = std::max(0.0f, glm::dot(eye - cam, fwd)) + 0.3f;
    const glm::vec3 a = cam + fwd * t0;
    float hit = kAimRange;
    if (ph) {
        const PhysicsWorld::RayHit h = ph->raycast(a, fwd, kAimRange);
        if (h.hit) hit = h.distance;
    }
    // the ground (where the physics has no ground: the world beyond the home tile)
    float s = 0.0f, step = 1.0f, prev = 0.0f;
    while (s < std::min(hit, 600.0f)) {
        s = std::min(s + step, std::min(hit, 600.0f));
        const glm::vec3 p = a + fwd * s;
        if (p.y < (e->*ground)(p.x, p.z)) {
            float lo = prev, hi = s;
            for (int k = 0; k < 6; ++k) { const float m = 0.5f * (lo + hi); const glm::vec3 q = a + fwd * m; if (q.y < (e->*ground)(q.x, q.z)) hi = m; else lo = m; }
            hit = hi;
            break;
        }
        prev = s;
        step = std::min(step * 1.12f, 12.0f);
    }
    return a + fwd * hit;
}

bool BodySys::tps_camera(glm::mat4& view) {
    if (!eng.tps_) eng.tps_ = new TpsState();
    TpsState& S = *eng.tps_;
    S.body_ok = false;
    S.on = tps_active();
    if (!S.on) { S.dist = S.shoulder_room = S.corner_room = -1.0f; S.f.body_yaw_set = false; S.have_prev = false; S.depth_set = false; S.f.aim_set = false; return false; }
    const float dt = glm::clamp(eng.last_frame_dt_, 0.0f, 0.1f);
    glm::vec3 eye = eng.player_.eye_position();                // (the caller has the interpolated position in place)
    {   // (a landing: state/tps.h land_off)
        const bool air = !eng.player_.on_ground;
        if (S.was_air && !air && S.air_v < -4.0f && S.dist >= 0.0f) S.land_v = glm::max(S.air_v, -16.0f) * 0.5f;
        if (air) S.air_v = eng.player_.velocity.y;
        S.was_air = air;
        constexpr float w = 13.0f;
        const float c = S.land_v + w * S.land_off, e = std::exp(-w * dt);
        S.land_off = (S.land_off + c * dt) * e;
        S.land_v = (S.land_v - w * c * dt) * e;
        S.land_off = glm::clamp(S.land_off, -0.35f, 0.0f);
        eye.y += S.land_off;
    }
    const glm::vec3 own = eye;      // (the body's eye; below, the camera's: in a jump it stays with the body as it is drawn)
    anim::jump::update(S.jump, eng.player_.on_ground || eng.player_swimming_, !eng.player_.vault.active && !S.chute.active, eng.player_.position.y, eng.player_.velocity.y,
                       glm::length(glm::vec2(eng.player_.velocity.x, eng.player_.velocity.z)), 1.0e9f, dt);
    eye.y -= S.jump.behind;
    const glm::vec3 fwd = eng.player_.forward();
    const glm::vec3 right = eng.player_.right();
    S.ads += ((eng.body_aim_ ? 1.0f : 0.0f) - S.ads) * ease(dt, 0.08f);
    S.side += ((eng.game_.third_person_left ? -1.0f : 1.0f) - S.side) * ease(dt, 0.12f);
    // Keep the entire span and the landing zone in frame, still subject
    // to the normal camera collision sweeps. Leave the saved view alone.
    const float wing = S.chute.active ? glm::smoothstep(0.f, .75f, S.chute.age) : 0.f;
    const float glide_dist = S.chute.active ?
        glm::clamp(2.f + 5.25f/std::tan(glm::radians(eng.rt_.fov_vertical_deg())*.5f),10.f,24.f) : 0.f;
    const float back = glm::mix(glm::mix(kBack, kBackAds, S.ads), glide_dist, wing);
    const float side = glm::mix(kSide, kSideAds, S.ads) * S.side * (1.f - wing);
    const float up = glm::mix(glm::mix(kUp, kUpAds, S.ads), 2.55f, wing);
    const auto ground = &VulkanEngine::sample_terrain_height;
    const PhysicsWorld* ph = eng.physics_.get();
    const size_t ns = eng.tick_static_count_;
    // the head, then out to the shoulder (a wall beside the head keeps the camera nearer the middle) ...
    // The shoulder rays must start below a low ceiling. Lifting the pivot
    // unconditionally could start all five rays on the other side of a slab.
    const glm::vec3 vertical(0, 1, 0);
    const float headroom = tps_free_len(&eng, ph, eng.tick_aabbs_, ns, eye, vertical, up + kMargin, ground);
    const glm::vec3 pivot = eye + vertical * glm::clamp(headroom - kMargin, 0.f, up);
    float side_len = std::abs(side);
    if (side_len > 1e-3f) {
        const glm::vec3 sd = right * (side > 0.0f ? 1.0f : -1.0f);
        side_len = std::max(0.0f, tps_free_len(&eng, ph, eng.tick_aabbs_, ns, pivot, sd, side_len + kMargin, ground) - kMargin);
    }
    // Obstructions retract the rig immediately. Release lateral and diagonal
    // limits gradually so crossing a door jamb cannot kick the view sideways.
    const bool cut = S.dist < 0.f || glm::distance(own, S.eye) > 3.f;
    auto recover = [&](float& room, float limit, float half_life) {
        if (cut || room < 0.f || limit < room) room = limit;
        else room += (limit - room) * ease(dt, half_life);
        return room;
    };
    side_len = recover(S.shoulder_room, side_len, .10f);
    const glm::vec3 shoulder = pivot + right * (side > 0.0f ? side_len : -side_len);
    // ... then back along the view: the nearest of five rays (the middle and four round it), so
    // the camera's own few centimetres do not reach into a wall
    const glm::vec3 cup = glm::normalize(glm::cross(right, fwd));
    float free_back = back + kMargin;
    const glm::vec3 offs[5] = { glm::vec3(0.0f), right * 0.12f, -right * 0.12f, cup * 0.12f, -cup * 0.12f };
    for (const glm::vec3& o : offs) free_back = std::min(free_back, tps_free_len(&eng, ph, eng.tick_aabbs_, ns, shoulder + o, -fwd, back + kMargin, ground));
    const float want = std::max(0.0f, std::min(back, free_back - kMargin));
    // in at once (never through a wall), out gently
    recover(S.dist, want, S.chute.active ? .09f : .30f);
    glm::vec3 cam = shoulder - fwd * S.dist;
    // A diagonal can intersect the corner between the three legs of the rig.
    const float reach = glm::distance(eye, cam);
    if (reach > 0.001f) {
        const auto axis = (cam - eye) / reach;
        const float safe = tps_free_len(&eng, ph, eng.tick_aabbs_, ns, eye, axis, reach + kMargin, ground);
        const float fraction = glm::clamp((safe - kMargin) / reach, 0.f, 1.f);
        cam = eye + axis * reach * recover(S.corner_room, fraction, .14f);
    } else S.corner_room = 1.f;
    S.cam = cam;
    S.eye = own;
    S.aim_point = tps_aim_point(&eng, ph, cam, fwd, eye, ground);
    {   // the depth the body aims at, eased (on the camera's ray: the crosshair stays on it)
        const float raw = std::log(std::max(glm::dot(S.aim_point - cam, fwd), 0.5f));
        if (!S.depth_set) { S.depth_log = raw; S.depth_v = 0.0f; S.depth_set = true; }
        spring(S.depth_log, S.depth_v, raw, 0.09f, dt);
        S.aim_smooth = cam + fwd * std::exp(S.depth_log);
    }
    // VIBE_TEST_TPS_ORBIT=<degrees>: the picture only is taken from the camera turned that far round
    // the head (the aim, the body and the shots are the unturned camera's) - to see a pose from the side.
    glm::vec3 vcam = cam, vfwd = fwd;
    static const char* orb_env = std::getenv("VIBE_TEST_TPS_ORBIT");
    if (const char* orb = !S.test_orbit.empty() ? S.test_orbit.c_str() : orb_env; orb) {
        const glm::quat q = glm::angleAxis(glm::radians(-float(std::atof(orb))), glm::vec3(0.0f, 1.0f, 0.0f));
        vcam = pivot + q * (cam - pivot);
        vfwd = q * fwd;
        // a second and third number: the picture's camera that many metres from the chest, level, and
        // looking at a point that far (metres) below the eye (close-ups of how the weapon is held)
        // (a fourth: the camera that many metres higher than that point, looking down at it - from above)
        float od = 0.0f, drop = 0.45f, high = 0.0f;
        std::sscanf(orb, "%*f,%f,%f,%f", &od, &drop, &high);
        if (od > 0.0f) {
            const glm::vec3 mid = eye - glm::vec3(0.0f, drop, 0.0f);
            vfwd = q * glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z) + glm::vec3(1e-5f, 0.0f, 0.0f));
            vcam = mid - vfwd * od + glm::vec3(0.0f, high, 0.0f);
            vfwd = glm::normalize(mid - vcam);
        }
        S.cam = vcam;
    }
    // (a talk's film camera: people/talk.cpp)
    {
        glm::mat4 tv; float tf = 0.0f;
        if (eng.sys<TalkSys>().talk_view(vcam, tv, tf)) { S.cam = vcam; view = tv; return true; }
    }
    // (in double precision, as Player::view_matrix: far from the origin a float turns the view in steps)
    const glm::dvec3 c(vcam);
    view = glm::mat4(glm::lookAt(c, c + glm::dvec3(vfwd), glm::dvec3(0.0, 1.0, 0.0)));
    static const bool lg = std::getenv("VIBE_LOG_TPS") != nullptr;
    if (lg && eng.frame_number_ % 60 == 0)
        log::infof("[tps] camera (%.2f %.2f %.2f) %.2f m behind the shoulder (wanted %.2f), side %+.2f, aim %.2f; eye (%.2f %.2f %.2f); crosshair on (%.1f %.1f %.1f), %.1f m",
                   double(cam.x), double(cam.y), double(cam.z), double(S.dist), double(back), double(side), double(S.ads), double(eye.x), double(eye.y), double(eye.z),
                   double(S.aim_point.x), double(S.aim_point.y), double(S.aim_point.z), double(glm::distance(eye, S.aim_point)));
    return true;
}

glm::vec3 BodySys::tps_camera_pos() const { return eng.tps_ ? eng.tps_->cam : eng.player_.eye_position(); }

glm::vec3 BodySys::shot_aim(glm::vec3& origin) {
    origin = eng.player_.eye_position();
    const glm::vec3 fwd = eng.player_.forward();
    if (!eng.tps_ || !eng.tps_->on) return fwd;
    TpsState& S = *eng.tps_;
    // the camera of the last frame, moved with the player since, along the view of now
    const glm::vec3 cam = S.cam + (origin - S.eye);
    const glm::vec3 p = tps_aim_point(&eng, eng.physics_.get(), cam, fwd, origin, &VulkanEngine::sample_terrain_height);
    // (somebody under the crosshair, before what the physics knows: to him, not to the wall behind him)
    glm::vec3 who = p;
    {
        const float t0 = std::max(0.0f, glm::dot(origin - cam, fwd)) + 0.3f;
        const glm::vec3 a = cam + fwd * t0;
        glm::vec3 q;
        if (eng.sys<InjurySys>().person_aim(a, fwd, std::min(glm::distance(a, p), 300.0f), 0.03f, q)) who = q;
    }
    const glm::vec3 d = who - origin;
    const float l = glm::length(d);
    if (l < 0.5f) return fwd;
    const glm::vec3 dir = d / l;
    return glm::dot(dir, fwd) > 0.2f ? dir : fwd;      // (what the crosshair is on lies behind the eye: along the view)
}

// THE AIM OFFSET: engine/body_drive.h Facing / step - the hips, the chest's twist and the body's pitch from this frame's
// Drive (body_drive_local below). The same rule turns every other player's copy of this body (net_anim.h
// remote_body_input), from the Drive as it was sent.
bool BodySys::tps_body_frame(const body_drive::Drive& d, float& yaw, float& pitch, float& aim_yaw) {
    if (!eng.tps_ || !eng.tps_->on) return false;
    TpsState& S = *eng.tps_;
    const body_drive::Aim a = body_drive::step(S.f, d, eng.last_frame_dt_, S.test_aim ? S.test_base : eng.player_.yaw);
    yaw = a.yaw; pitch = a.pitch; aim_yaw = a.twist;
    S.look = a;
    if (S.chute.active) {
        yaw = S.chute.heading;
        pitch = -.15f;
        aim_yaw = 0.f;
    }
    return true;
}

void BodySys::tps_head_look(body_drive::Aim& a) const {
    a.look_yaw = eng.tps_->look.look_yaw; a.look_pitch = eng.tps_->look.look_pitch;
    a.look_w = eng.tps_->chute.active ? 0.0f : eng.tps_->look.look_w;
    if (!eng.tps_->chute.active) { a.knee = eng.tps_->look.knee; a.knee_w = eng.tps_->look.knee_w; }
}

// WHAT THE OWN BODY IS DRIVEN BY THIS FRAME (engine/body_drive.h Drive): the controller, the view and the crosshair's
// point, in the fields a replicated state carries too. The own body is posed from it (update_player_body) and it is what
// is sent (mp_update: net_anim.h drive_to_state) - so another machine drives its copy of this body with the same numbers.
// Made once a frame (kept in mp_).
void BodySys::body_drive_local(body_drive::Drive& d) {
    if (eng.mp_->drive_frame == uint64_t(eng.frame_number_)) { d = eng.mp_->drive; return; }
    d = body_drive::Drive{};
    const bool tps = eng.tps_ && eng.tps_->on;
    d.eye = tps ? eng.tps_->eye : eng.player_eye_drawn_;
    d.eye_h = game::Player::kHalfExtents.y + eng.player_.eye_offset_y();
    d.velocity = eng.player_.velocity;
    d.view_yaw = eng.player_.yaw;
    if (tps) {
        body_drive::aim_at(d, eng.tps_->eye, eng.tps_->aim_smooth, eng.player_.yaw, eng.player_.pitch);      // (the eased crosshair point: tps_camera)
    } else {
        // (first person, 2026-12-10: the bore converges on what the crosshair is on - the view ray's first hit, at least 4 m out:
        //  CharacterAnimator::arms "ON THE AIM POINT"; VIBE_NO_FP_CONVERGE=1: parallel to the view, as before)
        static const bool kNoConverge = std::getenv("VIBE_NO_FP_CONVERGE") != nullptr;      // VIBE_NO_FP_CONVERGE=1: the weapon in the player's own view is held parallel to the view (as before 2026-12-10), its bore not through the crosshair's point
        d.aim_yaw = eng.player_.yaw; d.aim_pitch = eng.player_.pitch;
        if (!kNoConverge) {
            const glm::vec3 look = body_drive::look_dir(d.aim_yaw, d.aim_pitch);
            d.aim_dist = std::max(glm::dot(view_aim_point(d.eye, look) - d.eye, look), 4.0f);
        }
    }
    // (the wish: the keys OR the stick, as far as it is pushed - 2026-12-12, "gait3": only the keys were read, so with a
    //  controller the animation was never told where the player goes. The keys move the player along the VIEW, whichever
    //  way the body faces.)
    {
        const glm::vec3 view_fwd(std::sin(eng.player_.yaw), 0.0f, -std::cos(eng.player_.yaw)), view_right(std::cos(eng.player_.yaw), 0.0f, std::sin(eng.player_.yaw));
        glm::vec3 w(0.0f);
        if (eng.last_pin_.fwd) w += view_fwd;
        if (eng.last_pin_.back) w -= view_fwd;
        if (eng.last_pin_.right) w += view_right;
        if (eng.last_pin_.left) w -= view_right;
        if (eng.last_pin_.ax != 0.0f || eng.last_pin_.ay != 0.0f) w = view_fwd * eng.last_pin_.ay + view_right * eng.last_pin_.ax;
        if (glm::dot(w, w) > 1e-6f && eng.state_ == State::Playing && !eng.fly_mode_)
            d.wish = glm::normalize(w) * game::kPlayerMove.max_walk_speed * game::pace_mult(eng.last_pin_.sprint && !eng.last_pin_.crawl, eng.last_pin_.crawl, eng.last_pin_.aiming)
                   * std::min(glm::length(w), 1.0f) * eng.last_pin_.wade_pace * eng.last_pin_.stair_pace;
    }
    d.wish_on = eng.last_pin_.fwd || eng.last_pin_.back || eng.last_pin_.left || eng.last_pin_.right || glm::length(glm::vec2(eng.last_pin_.ax, eng.last_pin_.ay)) > 0.1f;
    const auto& travel = eng.player_.traversal;
    d.wish *= travel.uphill_speed();
    if (travel.slide > 0) d.wish = glm::vec3(eng.player_.velocity.x, 0, eng.player_.velocity.z);
    if (travel.bracing()) d.wish = glm::vec3(0);
    d.sprint = eng.last_pin_.sprint && !eng.last_pin_.crawl;
    d.crawl = eng.last_pin_.crawl || travel.slide > 0;
    d.aiming = eng.body_aim_;
    if (const game::VaultPlan& v = eng.player_.vault; v.active && v.climbs()) {      // (over a barrier: square to it, a hand on it)
        d.climbing = true; d.aiming = false; d.wish_on = true;
        d.velocity = glm::vec3(v.dir.x, 0.0f, v.dir.y) * std::max(glm::length(glm::vec2(d.velocity.x, d.velocity.z)), 0.8f);
    }
    // (third_person_strafe: always on the aim - the hips follow the view, the body walks sideways and backwards. Off by
    //  default since 2026-12-12, "gait2": not aiming, the body turns to its travel; facing the view plain walking was a
    //  strafe or a back-pedal on legs warped up to 83 degrees, and the mouse's jitter was in the hips)
    d.face_view = eng.game_.third_person_strafe || eng.sys<PartySys>().party_player_bowl().on || std::getenv("VIBE_TEST_FIRE") != nullptr;
    d.grounded = eng.player_.on_ground;
    d.swimming = eng.player_swimming_;
    d.jump = eng.last_pin_.jump;
    d.reloading = eng.body_reload_left_ > 0.0f;
    d.crouch = glm::clamp(eng.player_.crouch_shown(), 0.0f, 1.0f);
    if (eng.player_.peek_side != 0.0f) d.peek = eng.player_.peek_offset();
    d.held = eng.flashlight_on_ ? anim::HeldItem::Torch : eng.holstered_ ? anim::HeldItem::None : (eng.weapon_ == 1 ? anim::HeldItem::Tablet : anim::HeldItem::Rifle);
    d.shot_seq = eng.body_shot_seq_;
    if (eng.tps_ && eng.tps_->chute.active) {
        d.held = anim::HeldItem::None;
        d.aiming = d.reloading = false;
        d.view_yaw = d.aim_yaw = eng.tps_->chute.heading;
    }
    eng.mp_->drive = d;
    eng.mp_->drive_frame = uint64_t(eng.frame_number_);
}

glm::vec3 BodySys::view_aim_point(glm::vec3 eye, glm::vec3 fwd) const {
    return tps_aim_point(&eng, eng.physics_.get(), eye, fwd, eye, &VulkanEngine::sample_terrain_height);
}

bool BodySys::tps_faces_view() const { return eng.tps_ && eng.tps_->on && eng.tps_->f.faces_view; }

bool BodySys::tps_aim_target(glm::vec3& p) const {
    if (!eng.tps_ || !eng.tps_->on || eng.tps_->f.aim_w < body_drive::kAimPointW) return false;
    p = eng.tps_->aim_smooth;
    return true;
}

// The rear sight of the gun in the hand, in the weapon frame (the frame draw_viewmodel draws it in):
// the rearmost lens's centre (glTF material "Lens"); without one, where the first-person aim puts
// the crosshair (ads_shift_fp), 15 cm in front of the butt.
glm::vec3 BodySys::held_sight(bool rifle) const {
    const bool r = rifle && !eng.rifle_gltf_.empty();
    const std::vector<ViewmodelMesh>& list = r ? eng.rifle_gltf_ : eng.viewmodel_gltf_;
    const glm::mat4& root = r ? eng.rifle_root_offset_ : eng.viewmodel_root_offset_;
    bool found = false;
    glm::vec3 best(0.0f);
    for (const ViewmodelMesh& vm : list) {
        if (!vm.lens) continue;
        const glm::vec3 p(root * glm::vec4(vm.lens_centre, 1.0f));
        if (!found || p.z > best.z) { best = p; found = true; }
    }
    if (found) return best;
    const anim::WeaponDef& w = eng.body_animator_ ? eng.body_animator_->weapon : anim::default_rifle();
    return glm::vec3(-w.ads_shift_fp.x, -w.ads_shift_fp.y, w.butt.z - 0.15f);
}

// THE GUN IN THE HANDS, AS DRAWN (2026-12-10, agent "cops"; the owner: the NPCs' "gun posture is really bad"). Everything an
// animator needs of the gun it fits the hands to, measured from the model that is drawn (props.cpp load_gun): the sight's
// shift in the own view, the fore-end the support hand closes on (grip_l, fore_r), the muzzle and the rear sight; then the
// outside style (tps_weapon_style: the low ready 30 degrees down, hip fire, recoil, eye relief). ONE place for the player's
// own body, every other player's copy (multiplayer.cpp) and the NPC world's armed people (npc_world.cpp): the NPCs had the
// defaults - the support hand fitted to the LR-9's fore-end round an MR-7, the muzzle and sight of neither.
void BodySys::held_weapon_def(anim::WeaponDef& w, bool rifle, bool third_person) const {
    const anim::WeaponDef& d0 = anim::default_rifle();
    const bool mr7 = rifle && !eng.rifle_gltf_.empty();
    w.ads_shift_fp = mr7 ? kRifleAdsShift : d0.ads_shift_fp;
    const glm::vec4 fore = eng.gun_fore_[mr7 ? 1 : 0];
    w.grip_l = fore.w > 0.0f ? glm::vec3(fore) : d0.grip_l;
    w.fore_r = fore.w > 0.0f ? fore.w : d0.fore_r;      // (its half width: the fingers close round it)
    w.muzzle = eng.held_muzzle(rifle);                       // (the bore: through the aim point in third person)
    w.sight = held_sight(rifle);                         // (third person, aiming: the eye behind it)
    // (2026-12-13, agent "reload": where its reload takes the support hand - measured from the models: anim/character_animator.h reload_points)
    anim::reload_points(w, mr7);
    tps_weapon_style(w, third_person);
}

// THE SERVICE PISTOL IN TWO HANDS, seen from outside (2026-12-10, agent "kit"; npc.h Item::Pistol - an officer on foot). The
// same chain as a rifle's (CharacterAnimator::arms: the weapon's frame, the hands fitted to grip_r / grip_l, build_fit on
// the body's own joints), with a pistol's measures - there is no stock and no fore-end;
//   anim/pistol_hold.h says where it is held at the ready, aimed and in a reload.
void BodySys::held_pistol_def(anim::WeaponDef& w) const {
    // (2027-01-01: the numbers every officer's has - anim/pistol_hold.h. They were written out here as well, and the low ready of 2026-12-13
    //  and 12-25 went past this copy: at the belly 22 cm nearer, the player's own elbow was inside his chest - only without a holster to draw from)
    w = anim::pistol::def(eng.pistol_muzzle_);
    w.holster = anim::default_rifle().holster; w.draw_time = anim::default_rifle().draw_time;
}

// A LOW READY for a player seen from outside (2026-12-01, the owner: "more natural"): the stock at the
// lower ribs, the muzzle about 30 degrees down and a little across the body; a shot from the hip snaps
// it level for a moment (hip_fire_hold) and it sinks again; the recoil a short kick; the shouldered
// pose's eye relief 9 cm (the rifle up to an upright head). The own third-person body and every other
// player's copy (multiplayer.cpp); off: the defaults (first person, the NPC world).
void BodySys::tps_weapon_style(anim::WeaponDef& w, bool on) const {
    const anim::WeaponDef& d0 = anim::default_rifle();
    // (2026-12-04, "the gun sticks inside the player's body": the butt was 0.02 / -0.25 / 0.09 from the shoulder's
    //  offset - 23 cm under the shoulder joint and 2 cm BEHIND it, in the middle of the ribs: the stock and the
    //  receiver were inside the chest and only the barrel came out of the vest. Now 18 cm under the joint and
    //  15 cm in front of it: the butt lies against the front of the vest, the whole rifle is outside the body.
    //  The shift is taken in the body's level frame and the hang takes half of a look up or down:
    //  character_animator.cpp arms.)
    // (VIBE_READY_TP="x,y,z": another place for the butt at the low ready, from the shoulder's offset - right, up, back)
    static const glm::vec3 kReady = [] { glm::vec3 v(0.00f, -0.20f, -0.08f); if (const char* e = std::getenv("VIBE_READY_TP")) std::sscanf(e, "%f,%f,%f", &v.x, &v.y, &v.z); return v; }();
    w.ready_shift = on ? kReady : d0.ready_shift;
    w.ready_pitch = on ? -0.52f : d0.ready_pitch;
    w.ready_yaw = on ? 0.22f : d0.ready_yaw;
    w.hip_fire_hold = on ? 0.4f : d0.hip_fire_hold;
    w.recoil_duration = on ? 0.12f : d0.recoil_duration;
    w.eye_relief = on ? 0.12f : d0.eye_relief;
}

void BodySys::tps_after_pose(glm::vec3 eye, float yaw, float pitch) {
    if (!eng.tps_ || !eng.tps_->on) return;
    TpsState& S = *eng.tps_;
    MpAvatar& a = S.av;
    a.own = true;
    a.id = 0;
    a.palette = eng.body_palette_;
    a.palette_prev = eng.body_palette_prev_;
    a.prev_model = S.have_prev ? S.prev_model : eng.body_model_;
    a.model = eng.body_model_;
    S.prev_model = eng.body_model_;
    S.have_prev = true;
    // the gun is held at the body's eye along its aim, as other players' are drawn (body_drive.h held_view)
    a.view_inv = body_drive::held_view(eye, yaw, pitch);
    a.eye = eye;
    a.weapon_offset = eng.body_weapon_offset_;
    a.pistol = eng.weapon_ == 3;  // Local avatar uses the same cosmetic mesh selection as the viewmodel.
    a.fire_offset = eng.body_fire_offset_;
    a.mesh_lod = 0;
    a.person = 0;
    a.build = uint8_t(eng.player_build_);       // (the own body: the soldier or a MetaHuman - settings player_mh)
    a.corpse = a.seated = false;
    a.unarmed = S.chute.active || (eng.holstered_ && !eng.flashlight_on_);
    const auto move = eng.player_.traversal.pose().move;
    if (move != game::Traverse::None && move != game::Traverse::Step && eng.anim_set_.traversal[int(move)] >= 0)
        a.unarmed = true; // Hands are committed to the full-body animation.
    if (eng.player_.vault.active) a.unarmed = true;
    a.face_pack = 0.0f;
    a.drawn = eng.body_palette_ >= 0;
    a.present = true;
    S.body_ok = a.drawn;
    // The aim error: the angle at the muzzle between the rifle's line and the way to the crosshair's
    // point (eased, as the body aims; and the camera ray's own point this frame). VIBE_LOG_TPS=1 or
    // VIBE_TEST_TPS_AIM: twice a second.
    static const bool lg = std::getenv("VIBE_LOG_TPS") != nullptr || std::getenv("VIBE_TEST_TPS_AIM") != nullptr || std::getenv("VIBE_TEST_TPS_WALK") != nullptr;
    static const int shot_at = std::getenv("VIBE_TEST_TPS_SHOT") ? std::atoi(std::getenv("VIBE_TEST_TPS_SHOT")) : -1;
    const bool near_shot = shot_at >= 0 && int(eng.frame_number_) >= shot_at && int(eng.frame_number_) < shot_at + 12;
    if ((lg || near_shot) && eng.body_animator_ && (eng.frame_number_ % 10 == 0 || near_shot)) {
        const glm::vec3 m(eng.body_model_ * glm::vec4(eng.body_animator_->muzzle_position(), 1.0f));
        const glm::vec3 d = glm::normalize(glm::mat3(eng.body_model_) * eng.body_animator_->muzzle_direction());
        auto err = [&](glm::vec3 p) { const glm::vec3 t = p - m; const float l = glm::length(t); return l > 1e-3f ? glm::degrees(std::acos(glm::clamp(glm::dot(d, t / l), -1.0f, 1.0f))) : 0.0f; };
        const glm::vec2 v(eng.player_.velocity.x, eng.player_.velocity.z);
        log::infof("[tps] aim: camera yaw %.1f, hips yaw %.1f deg (%+.1f from the camera), chest twist %+.1f deg, pitch %+.1f deg, on the aim %.2f%s%s; moving %.1f m/s toward %.1f deg; muzzle (%.2f %.2f %.2f); aim error %.2f deg (eased point, %.1f m), %.2f deg (this frame's point, %.1f m)",
                   double(glm::degrees(wrap_pi(eng.player_.yaw))), double(glm::degrees(S.f.body_yaw)), double(glm::degrees(wrap_pi(S.f.body_yaw - eng.player_.yaw))),
                   double(glm::degrees(wrap_pi(yaw - S.f.body_yaw))), double(glm::degrees(pitch)), double(S.f.aim_w), S.f.turning ? ", turning" : "", eng.body_aim_ ? ", raised" : ", at the hip",
                   double(glm::length(v)), glm::length(v) > 0.1f ? double(glm::degrees(std::atan2(v.x, -v.y))) : 0.0,
                   double(m.x), double(m.y), double(m.z), double(err(S.aim_smooth)), double(glm::distance(m, S.aim_smooth)), double(err(S.aim_point)), double(glm::distance(m, S.aim_point)));
        {   // (how he holds himself: the trunk's lean from the hips to the neck, where the face points; degrees)
            const auto& rig = eng.anim_set_.runtime->rig(); const auto md = eng.body_animator_->model();
            const auto at = [&](anim::Role r) { return glm::vec3(md[size_t(rig[r])][3]); };
            const auto across = [&](anim::Role l, anim::Role r) { const glm::vec3 x = at(r) - at(l); return glm::degrees(std::atan2(x.z, x.x)); };      // (0: square to the way the body faces, + turned right)
            const glm::vec3 up = at(anim::Role::Neck) - 0.5f * (at(anim::Role::LeftUpLeg) + at(anim::Role::RightUpLeg)), face = glm::normalize(glm::mat3(md[size_t(rig[anim::Role::Head])]) * glm::vec3(0.0f, 0.0f, -1.0f));
            log::infof("[tps] posture: frame %llu lean %.1f face %.1f pitch %.1f hips %.2f reload %.2f; chest turned %.0f, hips %.0f, clip %s", static_cast<unsigned long long>(eng.frame_number_), double(glm::degrees(std::atan2(-up.z, up.y))), double(glm::degrees(std::asin(glm::clamp(face.y, -1.0f, 1.0f)))),
                       double(glm::degrees(pitch)), double(at(anim::Role::Hips).y), double(eng.body_animator_->debug().reload), double(across(anim::Role::LeftArm, anim::Role::RightArm)), double(across(anim::Role::LeftUpLeg, anim::Role::RightUpLeg)),
                       eng.body_animator_->debug().clip >= 0 ? eng.anim_set_.runtime->clip(eng.body_animator_->debug().clip).name.c_str() : "-");
        }
        log::infof("[tps] sight: frame %llu shouldered %.2f; head pitch %+.1f deg, line of sight %+.1f deg (the head %.1f deg down from it); recoil %.2f; eye to the rear sight %.3f m (%.3f m off its line: %+.3f to the side, %+.3f up); butt to the shoulder pocket %.3f m (to the shoulder joint %.3f m); weapon %d",
                   static_cast<unsigned long long>(eng.frame_number_), double(eng.body_animator_->sight_weight()),
                   double(glm::degrees(eng.body_animator_->head_pitch())), double(glm::degrees(eng.body_animator_->sight_line_pitch())),
                   double(glm::degrees(eng.body_animator_->sight_line_pitch() - eng.body_animator_->head_pitch())), double(eng.body_animator_->debug().recoil),
                   double(eng.body_animator_->eye_to_sight()), double(eng.body_animator_->eye_off_sight_line()),
                   double(eng.body_animator_->eye_off_side()), double(eng.body_animator_->eye_off_up()),
                   double(eng.body_animator_->butt_to_shoulder()), double(eng.body_animator_->butt_to_shoulder_joint()), eng.weapon_);
    }
}

// VIBE_LOG_GRIP=1 (player_body.cpp, every 250 frames): what the hands hold and where the held weapon points.
//  - the weapon as DRAWN (the view - first person the camera, third person the body's aim frame - times weapon_offset) against
//    the weapon the animator fitted the hands to (body_model_ x its W): the muzzle's distance and the bores' angle
//  - the drawn bore against the crosshair's point (first person: the view ray's first hit, third person: tps aim_point):
//    the angle at the muzzle and how far the bore line passes from the point
//  - each held hand: the drawn wrist against the animator's (m), and each finger's bend from the hand (degrees: knuckle,
//    middle, tip) as the animator made it and as drawn
void BodySys::grip_log() {
    if (!eng.body_animator_ || eng.body_bones_.empty()) return;
    const bool third = eng.tps_ && eng.tps_->on && eng.tps_->body_ok;
    const glm::mat4 Vd = third ? eng.tps_->av.view_inv : eng.current_frame_view_.inv_view;
    const glm::mat4 Wd = Vd * (third ? eng.tps_->av.weapon_offset : eng.body_weapon_offset_);
    const glm::vec3 mz_local = eng.weapon_ == 4 ? rook::muzzle : eng.weapon_ == 3 ? eng.pistol_muzzle_ : eng.held_muzzle(eng.weapon_ == 2);
    const glm::vec3 md(Wd * glm::vec4(mz_local, 1.0f));
    const glm::vec3 bd = glm::normalize(glm::mat3(Wd) * glm::vec3(0.0f, 0.0f, -1.0f));
    const glm::vec3 ma(eng.body_model_ * glm::vec4(eng.body_animator_->muzzle_position(), 1.0f));
    const glm::vec3 ba = glm::normalize(glm::mat3(eng.body_model_) * eng.body_animator_->muzzle_direction());
    glm::vec3 P;
    if (third) P = eng.tps_->aim_point;
    else {
        const glm::vec3 eye = glm::vec3(eng.current_frame_view_.inv_view[3]), f = -glm::normalize(glm::vec3(eng.current_frame_view_.inv_view[2]));
        P = view_aim_point(eye, f);
    }
    const glm::vec3 t = P - md;
    const float tl = std::max(glm::length(t), 1e-3f);
    const float ang = glm::degrees(std::acos(glm::clamp(glm::dot(bd, t / tl), -1.0f, 1.0f)));
    const float miss = glm::length(t - bd * glm::dot(t, bd));
    // (on the screen: where the drawn bore line is at the point's distance, and the point itself, pixels from the middle)
    auto scr = [&](glm::vec3 w) { const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(w, 1.0f); return glm::vec2(c.x / c.w, c.y / c.w) * 0.5f * glm::vec2(eng.swapchain_extent_.width, eng.swapchain_extent_.height); };
    const glm::vec2 sb = scr(md + bd * glm::dot(t, bd)), sp = scr(P);
    log::infof("[grip] frame %llu %s weapon %d build %d: drawn muzzle vs the animator's %.3f m, bores %.2f deg apart; bore to the crosshair point (%.1f m) %.2f deg, passes it %.3f m off; on screen bore (%.0f, %.0f) point (%.0f, %.0f) px",
               static_cast<unsigned long long>(eng.frame_number_), third ? "third person" : "first person", eng.weapon_, eng.player_build_,
               double(glm::distance(md, ma)), double(glm::degrees(std::acos(glm::clamp(glm::dot(bd, ba), -1.0f, 1.0f)))),
               double(tl), double(ang), double(miss), double(sb.x), double(sb.y), double(sp.x), double(sp.y));
    const std::span<const glm::mat4> am = eng.body_animator_->model();
    static const char* const kF[5] = { "Thumb", "Index", "Middle", "Ring", "Pinky" };
    for (int s = 0; s < 2; ++s) {
        const std::string side = s == 0 ? "Left" : "Right";
        const int hj = body_bone((side + "Hand").c_str());
        if (hj < 0 || size_t(hj) >= am.size() || size_t(hj) >= eng.body_R_.size()) continue;
        const glm::vec3 wa(eng.body_model_ * glm::vec4(glm::vec3(am[size_t(hj)][3]), 1.0f)), wd(eng.body_model_ * glm::vec4(eng.body_Pb_[size_t(hj)], 1.0f));
        const glm::vec3 tg(eng.body_model_ * glm::vec4(eng.body_animator_->debug().hand_target[s], 1.0f));
        char line[512]; int n = 0;
        n += std::snprintf(line + n, sizeof(line) - size_t(n), "[grip]   %s hand: drawn wrist vs the animator's %.3f m, the animator's vs its target %.3f m; fingers (animator / drawn, deg):",
                           side.c_str(), double(glm::distance(wa, wd)), double(glm::distance(wa, tg)));
        for (int f = 0; f < 5; ++f) {
            n += std::snprintf(line + n, sizeof(line) - size_t(n), " %s", kF[f]);
            int parent_a = hj;
            for (int k = 1; k <= 3; ++k) {
                const int j = body_bone((side + "Hand" + kF[f] + char('0' + k)).c_str());
                if (j < 0 || size_t(j) >= am.size() || size_t(j) >= eng.body_R_.size()) continue;
                auto rel = [&](const glm::mat3& a, const glm::mat3& b) { const glm::quat q = glm::normalize(glm::quat_cast(glm::transpose(a) * b)); return glm::degrees(2.0f * std::acos(std::min(std::abs(q.w), 1.0f))); };
                n += std::snprintf(line + n, sizeof(line) - size_t(n), " %.0f/%.0f", double(rel(glm::mat3(am[size_t(parent_a)]), glm::mat3(am[size_t(j)]))),
                                   double(rel(eng.body_R_[size_t(parent_a)], eng.body_R_[size_t(j)])));
                parent_a = j;
            }
        }
        log::infof("%s", line);
    }
    {   // the support hand ON the fore-end as drawn (this body's own joints): its palm's turn to the eye (+1 facing it), and
        // each finger's middle joint, last joint and tip off the fore-end's surface (cm; - inside), the tip's side (+ far)
        const anim::AnimationSet::Hand& H = eng.anim_set_.hand[0];
        const int hj = body_bone("LeftHand");
        const anim::WeaponDef& w = eng.body_animator_->weapon;
        if (H.ok && hj >= 0 && size_t(hj) < eng.body_Pb_.size() && w.fore_r > 0.0f) {
            const glm::vec3 axp(Wd * glm::vec4(w.grip_l + glm::vec3(0.0f, w.fore_r, 0.0f), 1.0f)), axd = glm::normalize(glm::mat3(Wd) * glm::vec3(0.0f, 0.0f, 1.0f));
            const glm::vec3 side_x = glm::normalize(glm::mat3(Wd) * glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::mat3 M(eng.body_model_);
            auto wpos = [&](int j) { return glm::vec3(eng.body_model_ * glm::vec4(eng.body_Pb_[size_t(j)], 1.0f)); };
            auto off = [&](glm::vec3 p) { glm::vec3 d = p - axp; d -= axd * glm::dot(d, axd); return 100.0f * (glm::length(d) - w.fore_r); };
            const glm::vec3 eye = third ? eng.tps_->cam : glm::vec3(eng.current_frame_view_.inv_view[3]);
            const glm::vec3 pn = glm::normalize(M * (eng.body_R_[size_t(hj)] * H.n0)), pa = glm::normalize(M * (eng.body_R_[size_t(hj)] * H.a0));
            const glm::vec3 pc = wpos(hj) + pa * (H.palm * 0.8f * game::Player::kBodyScale) + pn * 0.028f;
            char line[512]; int n = 0;
            n += std::snprintf(line + n, sizeof(line) - size_t(n), "[grip]   support hand on the fore-end (r %.1f cm): palm centre %.1f cm off it, palm to the eye %.2f; fingers mid/last/tip cm off, tip side cm:",
                               double(100.0f * w.fore_r), double(off(pc)), double(glm::dot(pn, glm::normalize(eye - pc))));
            static const char* const kF[4] = { "Index", "Middle", "Ring", "Pinky" };
            for (int f = 0; f < 4; ++f) {
                const int j2 = body_bone((std::string("LeftHand") + kF[f] + "2").c_str()), j3 = body_bone((std::string("LeftHand") + kF[f] + "3").c_str());
                if (j2 < 0 || j3 < 0 || size_t(std::max(j2, j3)) >= eng.body_Pb_.size()) continue;
                const glm::vec3 tip = wpos(j3) + M * (eng.body_R_[size_t(j3)] * H.tip[f]);
                n += std::snprintf(line + n, sizeof(line) - size_t(n), " %s %.1f/%.1f/%.1f %+.1f", kF[f], double(off(wpos(j2))), double(off(wpos(j3))), double(off(tip)),
                                   double(100.0f * glm::dot(tip - axp, side_x)));
                if (const int j1 = body_bone((std::string("LeftHand") + kF[f] + "1").c_str()); j1 >= 0 && size_t(j1) < eng.body_Pb_.size())      // (the knuckle: anim/finger_wrap.h A KNUCKLE AT THE SURFACE)
                    n += std::snprintf(line + n, sizeof(line) - size_t(n), " (knuckle %.1f)", double(off(wpos(j1))));
            }
            log::infof("%s", line);
        }
    }
    {   // (2026-12-10, grip5) each wrist's bend (anim/arm_swivel.h: forearm against the hand's wrist -> middle knuckle, less the
        // canonical skeleton's own at rest), as the animator made it and as drawn on this body
        const anim::SkeletonDef& sk = eng.anim_set_.runtime->skeleton();
        char line[256]; int n = std::snprintf(line, sizeof(line), "[grip]   wrist bend (deg, animator / drawn):");
        for (int s = 0; s < 2; ++s) {
            const std::string side = s == 0 ? "Left" : "Right";
            const int e = body_bone((side + "ForeArm").c_str()), w = body_bone((side + "Hand").c_str()), k = body_bone((side + "HandMiddle1").c_str());
            if (e < 0 || w < 0 || k < 0 || size_t(std::max({ e, w, k })) >= std::min({ am.size(), eng.body_Pb_.size(), sk.rest_pos.size() })) continue;
            const float rest = anim::swivel::wrist_bend_deg(sk.rest_pos[size_t(e)], sk.rest_pos[size_t(w)], sk.rest_pos[size_t(k)]);
            auto ap = [&](int j) { return glm::vec3(am[size_t(j)][3]); };
            n += std::snprintf(line + n, sizeof(line) - size_t(n), " %s %.1f / %.1f", s == 0 ? "support" : "trigger",
                               double(anim::swivel::wrist_bend_deg(ap(e), ap(w), ap(k), rest)),
                               double(anim::swivel::wrist_bend_deg(eng.body_Pb_[size_t(e)], eng.body_Pb_[size_t(w)], eng.body_Pb_[size_t(k)], rest)));
        }
        log::infof("%s", line);
    }
    {   // (2026-12-10, guns2; the owner: the support arm "weirdly twisted") an arm a person has - anim/arm_swivel.h arm_twist, on the
        // DRAWN joints: each forearm's pronation (+) / supination (-) from the neutral, limits -85 .. +80; each upper arm's
        // twist against where the chest carries it, limit 75; and the hand's turn about the forearm BONE (the skin's twist)
        const anim::SkeletonDef& sk = eng.anim_set_.runtime->skeleton();
        const int chest = body_bone("Spine2");
        char line[320]; int n = std::snprintf(line, sizeof(line), "[grip]   arm twist (deg, drawn; pronation -85..80, upper arm +-75):");
        for (int s = 0; s < 2 && chest >= 0 && size_t(chest) < eng.body_R_.size(); ++s) {
            const std::string side = s == 0 ? "Left" : "Right";
            const int u = body_bone((side + "Arm").c_str()), e = body_bone((side + "ForeArm").c_str()), w = body_bone((side + "Hand").c_str());
            if (u < 0 || e < 0 || w < 0 || size_t(std::max({ u, e, w })) >= std::min({ eng.body_Pb_.size(), eng.body_R_.size(), sk.rest_pos.size() }) || !eng.anim_set_.hand[s].ok) continue;
            const anim::swivel::ArmTwist t = anim::swivel::arm_twist(eng.body_Pb_[size_t(u)], eng.body_Pb_[size_t(e)], eng.body_Pb_[size_t(w)], eng.body_R_[size_t(w)] * eng.anim_set_.hand[s].n0,
                                                                    s == 0 ? -1.0f : 1.0f, eng.body_R_[size_t(chest)], sk.rest_pos[size_t(e)] - sk.rest_pos[size_t(u)]);
            const glm::vec3 f0 = glm::normalize(sk.rest_pos[size_t(w)] - sk.rest_pos[size_t(e)]);
            glm::quat q = glm::normalize(glm::quat_cast(glm::transpose(eng.body_R_[size_t(e)]) * eng.body_R_[size_t(w)]));
            if (q.w < 0.0f) q = -q;
            n += std::snprintf(line + n, sizeof(line) - size_t(n), " %s pronation %.0f, upper arm %.0f, hand on the forearm bone %.0f;", s == 0 ? "support" : "trigger",
                               double(t.pron), double(t.upper), double(glm::degrees(2.0f * std::atan2(glm::dot(glm::vec3(q.x, q.y, q.z), f0), q.w))));
        }
        log::infof("%s", line);
    }
    {   // (2026-12-10, grip4) the trigger hand's index tip in the weapon's frame (cm: right, up, toward the butt; grip_r is the
        // palm), and in the player's own view where the arms are from the camera (m: right, up, back) and on the screen
        // (-1..1 each way), the body's head joint against the camera
        const anim::AnimationSet::Hand& Hr = eng.anim_set_.hand[1];
        const glm::mat3 M(eng.body_model_);
        auto wpos = [&](int j) { return glm::vec3(eng.body_model_ * glm::vec4(eng.body_Pb_[size_t(j)], 1.0f)); };
        const glm::mat4 Wi = glm::inverse(Wd);
        if (Hr.ok && Hr.finger[0][2] >= 0 && size_t(Hr.finger[0][2]) < eng.body_Pb_.size()) {
            const int j3 = Hr.finger[0][2];
            const glm::vec3 tip = wpos(j3) + M * (eng.body_R_[size_t(j3)] * Hr.tip[0]);
            const glm::vec3 ti = glm::vec3(Wi * glm::vec4(tip, 1.0f)) * 100.0f, gr = eng.body_animator_->weapon.grip_r * 100.0f;
            log::infof("[grip]   trigger index tip in the weapon frame (%.1f, %.1f, %.1f) cm; the grip's palm centre (%.1f, %.1f, %.1f)",
                       double(ti.x), double(ti.y), double(ti.z), double(gr.x), double(gr.y), double(gr.z));
        }
        if (!third) {
            const glm::mat4 V = glm::inverse(eng.current_frame_view_.inv_view);
            const float ty = eng.current_frame_view_.proj[1][1] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[1][1]) : 0.56f;
            const float tx = eng.current_frame_view_.proj[0][0] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[0][0]) : 1.0f;
            char line[640]; int n = 0;
            n += std::snprintf(line + n, sizeof(line) - size_t(n), "[grip]   own view (m from the camera; screen):");
            for (const char* name : { "Head", "LeftArm", "LeftForeArm", "LeftHand" }) {
                const int j = body_bone(name);
                if (j < 0 || size_t(j) >= eng.body_Pb_.size()) continue;
                const glm::vec3 v(V * glm::vec4(wpos(j), 1.0f));
                n += std::snprintf(line + n, sizeof(line) - size_t(n), " %s (%.2f %.2f %.2f)", name, double(v.x), double(v.y), double(v.z));
                if (v.z < -0.02f) n += std::snprintf(line + n, sizeof(line) - size_t(n), " [%.2f %.2f]", double(v.x / -v.z / tx), double(v.y / -v.z / ty));
            }
            log::infof("%s", line);
        }
    }
}

bool BodySys::tps_draw_body(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!eng.tps_ || !eng.tps_->on) return false;
    TpsState& S = *eng.tps_;
    // (the camera pulled in to the head by a wall: nothing drawn - it would be inside it)
    // (in a talk the film camera is the one that counts: people/talk.cpp - S.cam is its eye)
    const float cam_d = glm::distance(S.cam, S.eye);
    // (2026-12-10, agent "guns2": in a talk only a camera IN his head leaves the body out - engine/fp_body.h; at the bar a shot
    //  from close behind his shoulder, under 45 cm from his eye, drew no hero at all. And the HUD's "no viewmodel" setting is
    //  about the player's own view: a talk shows him from outside whatever it says.)
    const bool in_talk = eng.sys<TalkSys>().talk_active();
    // (an arrest is seen by a camera of its own - people/arrest_world.cpp: this one's distance says nothing then)
    const bool arrested = eng.sys<ArrestSys>().mine() && eng.sys<ArrestSys>().cam_ >= 0;
    if (!S.body_ok || (!arrested && (fpbody::body_hidden_by_camera(cam_d, in_talk) || (!eng.sys<HudSys>().hud_set().viewmodel && !in_talk)))) return true;
    const float sv_recoil = eng.recoil_timer_;
    eng.mp_->draw = &S.av;
    eng.sys<PropsSys>().draw_viewmodel(cmd, vp, S.av.view_inv);
    eng.mp_->draw = nullptr;
    eng.recoil_timer_ = sv_recoil;
    return true;
}

}  // namespace vibe
