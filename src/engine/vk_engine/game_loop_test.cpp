// Input that does not come from the player (split out of game_loop.cpp, 2026-11-27 review): the
// --autodemo walk, the VIBE_TEST_* hooks that place, hold or fly the camera and pull the trigger
// for captures, and the --scene teleport. run() calls loop_test_input first in a loop turn
// (game_loop.cpp has the rest: keys, weapons, simulation, upkeep).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/charts.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/player/animlab.h"   // (animlab_active: the lab moves the player itself)
#include "engine/globe.h"
#include "engine/terrain.h"
#include "engine/highway.h"
#include "engine/water_course.h"
#include "engine/region_tile.h"
#include "engine/river_channel.h"   // (world_river_centre - VIBE_TEST_AT_RIVER)
#include "engine/log.h"
#include "npc/npc.h"
#include "engine/net/net.h"          // (VIBE_TEST_LAN_ACT: the session's clock)
namespace vibe { int world_river_course(const glm::vec2*& pts); }      // (engine/terrain.h: the river's polyline - VIBE_TEST_AT_RIVER)

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cstring>
#include <vector>
#include <string>

namespace vibe {
int wanted_fighter(glm::vec3 round, int k, const std::vector<npc::View>& views, glm::vec3& at);      // (people/wanted_world.cpp)
extern int g_vibe_near_mode;      // (core/descriptors.cpp: VIBE_NO_NEAR_OCC; a view of VIBE_TEST_VIEWS sets it)

// Input that does not come from the player: the --autodemo walk, the VIBE_TEST_* hooks that
// hold the camera, fly it or pull the trigger for captures, and the --scene teleport.
void VulkanEngine::loop_test_input(InputFrame& in, float frame_dt, bool autodemo, bool headless,
                                   std::chrono::steady_clock::time_point now,
                                   std::chrono::steady_clock::time_point demo_start) {
    if (autodemo) {
        float demo_t = std::chrono::duration<float>(now - demo_start).count();
        if (demo_t >= opts_.autodemo_seconds) {
            log::infof("[autodemo] elapsed %.2fs — requesting close",
                       demo_t);
            window_->request_close();
        }
        // Synthetic input: walk a calm counter-clockwise lap around the
        // castle on the plateau. Position is TELEPORTED each frame to
        // an orbit point (R=15 m, well inside the plateau and clear of
        // both the castle walls and the water below the plateau edge);
        // yaw points along the tangent so the camera looks straight
        // ahead in the direction of motion; pitch locked at 0 (no
        // head-bob / look-down). No fwd input — position override
        // does the moving, so physics never accelerates us off-orbit.
        // No jump, no fire — this demo is for visual + perf inspection,
        // not for crash repro (use a separate autodemo flavour for that
        // when it returns). y locked at 23 m (~1 m above plateau top).
        in = InputFrame{};
        // --scene N override: park the camera at one of the deferred-
        // renderer reference scenes for deterministic before/after
        // captures. Locks position/yaw/pitch and zeroes velocity each
        // frame. Each scene covers a specific lighting/material case
        // the migration must preserve.
        if (opts_.scene > 0) {
            struct ScenePose { glm::vec3 pos; float yaw; float pitch; };
            static const ScenePose kScenes[] = {
                // 1: castle exterior, north entrance, sun behind us (lit walls).
                // Yaw 0 faces -Z (south, toward the castle from z=+18);
                // the old kPi here faced +Z and framed the voxel tower
                // 100 m north instead of the castle.
                { glm::vec3(0.0f,  23.5f,  18.0f),  0.0f,       0.10f },
                // 2: castle exterior, south side (shadow side), looking north
                { glm::vec3(0.0f,  23.5f, -18.0f),  kPi,        0.10f },
                // 3: castle interior, looking up at the entrance lintel (PCSS)
                { glm::vec3(0.0f,  23.5f,   2.0f),  kPi,        0.55f },
                // 4: voxel tower mid-range (multi-shape, self-shadow)
                { glm::vec3(8.0f,  27.0f,  35.0f),  kPi,        0.10f },
                // 5: grass meadow far from castle (GI fed by terrain)
                { glm::vec3(60.0f, 26.0f,  60.0f), -0.75f,      0.05f },
                // 6: underwater at the bay (water blend chain)
                { glm::vec3(40.0f, 19.0f, -40.0f),  0.5f,      -0.15f },
                // 7: crate spawn zone (TAA + dyn-prop)
                { glm::vec3(0.0f,  24.0f,   0.0f),  kHalfPi,    0.0f  },
            };
            int idx = std::clamp(opts_.scene, 1, 7) - 1;
            player_.position = kScenes[idx].pos;
            player_.yaw      = kScenes[idx].yaw;
            player_.pitch    = kScenes[idx].pitch;
            player_.velocity = glm::vec3(0.0f);
        } else {
            const float R     = 15.0f;
            const float omega = 0.30f;   // rad/s — ~17°/s
            const float ang   = demo_t * omega;
            player_.position  = glm::vec3(R * std::sin(ang),
                                          23.0f,
                                          R * std::cos(ang));
            player_.yaw       = ang + kHalfPi;          // tangent (CCW)
            player_.pitch     = 0.0f;
        }
        in.mouse_dx = 0.0;
        in.mouse_dy = 0.0;
    }
    // Dev hook for headless captures of weapon visuals: VIBE_TEST_FIRE=1
    // pulls the trigger every 8th frame (pair with --screenshot).
    {
        static const bool test_fire = std::getenv("VIBE_TEST_FIRE") != nullptr;
        static int test_fire_n = 0;
        // VIBE_TEST_FIRE=<n > 1>: one single shot at frame n instead.
        static const int test_fire_at = test_fire ? std::atoi(std::getenv("VIBE_TEST_FIRE")) : 0;
        if (test_fire && (test_fire_at > 1 ? (++test_fire_n == test_fire_at) : ((++test_fire_n % 8) == 0))) {
            in.fire = true;
            in.fire_held = true;
        }
        sys<SitesSys>().resi_test_walk(in);                // (residential.cpp: VIBE_TEST_RESI_WALK walks the player through Shoreside's houses)
        sys<InjurySys>().npc_test_input(in);                // (npc_world.cpp: VIBE_TEST_NPC_SHOOT aims at somebody of the NPC world and fires)
        sys<BodySys>().animlab_input(in);                 // (player/animlab.cpp: the animation lab's keys and its scripted scenarios)
        // VIBE_TEST_MOVE=1: real movement keys on a 9 s loop (forward with a jump, sprint,
        // strafe, back, a turning arc) - an unattended player for watching animation and
        // netcode from a second instance.
        static const bool test_move = std::getenv("VIBE_TEST_MOVE") != nullptr;
        if (test_move) {
            static const auto move_t0 = std::chrono::steady_clock::now();
            const float t = std::fmod(std::chrono::duration<float>(std::chrono::steady_clock::now() - move_t0).count(), 9.0f);
            if (t < 3.0f) { in.fwd = true; in.jump = t > 1.2f && t < 1.3f; in.sprint = t > 2.0f; }
            else if (t < 4.5f) in.right = true;
            else if (t < 6.0f) in.back = true;
            else if (t < 8.5f) { in.fwd = true; in.left = t > 7.2f; in.mouse_dx = 6.0; in.jump = t > 7.9f && t < 8.0f; }
        }
        // VIBE_TEST_LAN_ACT="<ms>:<keys>;<ms>:...": a scripted player by the SESSION's clock (two instances: one acts, the
        // other photographs at VIBE_SHOT_AT_MS moments of the same clock - tools/dev/lan_pair.sh). From each moment on the
        // keys named are held: W S A D, B sprint, R aim, F the trigger (a shot every 8th frame), w the stick pushed 45 % forward
    // (a walk); "-" none.
        if (static const char* la = std::getenv("VIBE_TEST_LAN_ACT"); la && net_ && net_->clock_known() && state_ == State::Playing) {      // VIBE_TEST_LAN_ACT="<ms>:<keys>;...": a scripted player by the session's clock - W S A D, B sprint, R aim, F fire (2026-12-13, lananim)
            const double now = net_->session_ms();
            const char* keys = nullptr;
            for (const char* q = la; q && *q;) {
                const double at = std::atof(q);
                const char* c = std::strchr(q, ':');
                if (!c) break;
                if (now >= at) keys = c + 1;
                q = std::strchr(c, ';'); if (q) ++q;
            }
            for (const char* e = keys; e && *e && *e != ';'; ++e) switch (*e) {
                case 'W': in.fwd = true; break;
                case 'w': in.move_y = 0.45f; break;
                case 'S': in.back = true; break;
                case 'A': in.left = true; break;
                case 'D': in.right = true; break;
                case 'B': in.sprint = true; break;
                case 'F': in.fire_held = true; in.fire = frame_number_ % 8 == 0; break;
                case 'R': in.alt_fire_held = true; break;
                default: break;
            }
        }
        // VIBE_TEST_PLAY="<frame>:<keys>[,<turn>[,<pitch>]];<frame>:...": a scripted player (video captures). From each
        // frame on the keys named are held, through the game's own input: W S A D, B sprint, J jump, K crouch, F the trigger,
        // R aim; pressed once, at that frame: L reload, 2 3 4 5 a weapon, 0 the holster, E use (into / out of a car or an aircraft),
        // T third person, C the next camera of a car or an aircraft; "-" none. <turn>, <pitch>: the view turns at that
        // many degrees a second (to the right, upward) while the entry lasts.
        if (static const char* tp = std::getenv("VIBE_TEST_PLAY"); tp && state_ == State::Playing) {      // VIBE_TEST_PLAY="<frame>:<keys>[,<turn>[,<pitch>]];...": a scripted player - W S A D, B sprint, J jump, K crouch, F fire, R aim, L reload, 2 3 4 5 0 weapons, E use, T third person, C next camera
            const char* keys = nullptr; int at = 0;
            for (const char* q = tp; q && *q;) {
                const int f = std::atoi(q);
                const char* c = std::strchr(q, ':');
                if (!c) break;
                if (int(frame_number_) >= f) { keys = c + 1; at = f; }
                q = std::strchr(c, ';'); if (q) ++q;
            }
            if (keys) {
                const bool first = int(frame_number_) == at;
                const char* e = keys;
                for (; *e && *e != ';' && *e != ','; ++e) switch (*e) {
                    case 'W': in.fwd = true; break;
                    case 'S': in.back = true; break;
                    case 'A': in.left = true; break;
                    case 'D': in.right = true; break;
                    case 'B': in.sprint = true; break;
                    case 'J': in.jump = true; break;
                    case 'K': in.crawl = true; break;
                    case 'F': in.fire_held = true; in.fire = first || frame_number_ % 8 == 0; break;
                    case 'R': in.alt_fire_held = true; break;
                    case 'L': in.brush_mode_next = first; break;
                    case '1': in.weapon1 = first; break;
                    case '2': in.weapon2 = first; break;
                    case '3': in.weapon3 = first; break;
                    case '4': in.weapon4 = first; break;
                    case '5': in.weapon5 = first; break;
                    case '0': in.holster = first; break;
                    case 'E': in.edit_key = first; break;
                    case 'T': in.tps_key = first; break;
                    case 'C': in.cam_key = in.mid_mouse = first; break;
                    default: break;
                }
                float turn = 0.0f, pitch = 0.0f;
                if (*e == ',') std::sscanf(e + 1, "%f,%f", &turn, &pitch);
                player_.yaw += glm::radians(turn) * frame_dt;
                player_.pitch = glm::clamp(player_.pitch + glm::radians(pitch) * frame_dt, -1.4f, 1.4f);
            }
        }
        // VIBE_TEST_FIGHT=<frame>[,<k>]: from that frame on the player fights back by himself: the view eases to the nearest (k-th) of
        // the armed people who fight him, aimed, and he fires short bursts with a rest between them
        if (static const char* tf = std::getenv("VIBE_TEST_FIGHT"); tf && state_ == State::Playing) {      // VIBE_TEST_FIGHT=<frame>[,<k>]: from that frame on the player aims at the nearest (k-th) of those who fight him and fires bursts
            int from = 0, nth = 0; std::sscanf(tf, "%d,%d", &from, &nth);
            glm::vec3 at;
            if (int(frame_number_) >= from && wanted_fighter(player_.position, nth, npc_views_, at) >= 0) {
                const glm::vec3 d = at + glm::vec3(0.0f, 1.25f, 0.0f) - player_.eye_position();
                const float yaw = std::atan2(d.x, -d.z), pitch = std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)));
                player_.yaw += std::clamp(std::remainder(yaw - player_.yaw, 6.2831853f) * 0.10f, -0.06f, 0.06f); player_.pitch += (pitch - player_.pitch) * 0.10f;
                const int beat = (int(frame_number_) - from) % 150;
                in.alt_fire_held = true;
                if (beat > 60 && beat < 100) { in.fire_held = true; in.fire = frame_number_ % 8 == 0; }
            }
        }
        // VIBE_DUMP_SOLIDS=<file>: every 500 frames, what stands solid and what is laid on the ground round the home -
        // the level's colliders (L) and the place packages' (P), the paving cars drive on (D), the grass cuts (G), the
        // lamps (A), the car park's bays (B), the roofs (S), the launch site's marks (M) - to <file>_<frame>.txt. A place
        // moved from code into a package is compared with this, before against after (2026-12-13, agent "pkg2").
        if (static const char* ds = std::getenv("VIBE_DUMP_SOLIDS"); ds && frame_number_ > 0 && frame_number_ % 500 == 0 && globe::current().home) {
            if (FILE* fp = std::fopen((std::string(ds) + "_" + std::to_string(frame_number_) + ".txt").c_str(), "w")) {
                for (const collision::AABB& b : world_.aabbs) std::fprintf(fp, "L %.3f %.3f %.3f %.3f %.3f %.3f\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
                for (const collision::AABB& b : sys<PackagesSys>().pkg_colliders_own()) std::fprintf(fp, "P %.3f %.3f %.3f %.3f %.3f %.3f\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
                for (const auto& d : drive_pads_) std::fprintf(fp, "D %.3f %.3f %.3f %.3f %.3f %.3f\n", d.x0, d.z0, d.x1, d.z1, d.h0, d.h1);
                for (const glm::vec4& c : home_grass_cuts_) std::fprintf(fp, "G %.3f %.3f %.3f %.3f\n", c.x, c.y, c.z, c.w);
                for (const glm::vec3& l : lamp_lights_) std::fprintf(fp, "A %.3f %.3f %.3f\n", l.x, l.y, l.z);
                for (const glm::vec4& b : parking_bays_) std::fprintf(fp, "B %.3f %.3f %.3f %.4f\n", b.x, b.y, b.z, b.w);
                for (const Shelter& s : shelters_) std::fprintf(fp, "S %.3f %.3f %.3f %.3f %.3f\n", s.lo.x, s.lo.y, s.hi.x, s.hi.y, s.top);
                std::fprintf(fp, "M gate %.3f %.3f %.3f\nM house %.3f %.3f %.3f\nM button %.3f %.3f %.3f\n", launch_gate_.x, launch_gate_.y, launch_gate_.z,
                             launch_house_.x, launch_house_.y, launch_house_.z, launch_button_.x, launch_button_.y, launch_button_.z);
                std::fclose(fp);
            }
        }
        // VIBE_LOG_LOOK=1: once, the ground point the camera looks at, the ground round it and
        // the highway beside it (for placing things "where I am looking").
        if (static const bool log_look = std::getenv("VIBE_LOG_LOOK") != nullptr; log_look && frame_number_ == 30) {
            const glm::vec3 e = player_.eye_position(), f = player_.forward();
            glm::vec3 hit = e; bool found = false;
            for (float t = 1.0f; t < 2000.0f; t += 0.5f) {
                const glm::vec3 p = e + f * t;
                if (p.y <= sample_terrain_height(p.x, p.z)) { hit = p; found = true; break; }
            }
            log::infof("[look] eye (%.1f, %.1f, %.1f) forward (%.3f, %.3f, %.3f) -> ground (%.1f, %.1f, %.1f)%s",
                       double(e.x), double(e.y), double(e.z), double(f.x), double(f.y), double(f.z),
                       double(hit.x), double(sample_terrain_height(hit.x, hit.z)), double(hit.z), found ? "" : " (none within 2 km)");
            // (VIBE_LOG_LOOK=<metres>: the spacing of the grid of ground heights; 20 m when it is just set)
            const float look_step = std::max(1.0f, float(std::atof(std::getenv("VIBE_LOG_LOOK")))) > 1.5f ? float(std::atof(std::getenv("VIBE_LOG_LOOK"))) : 20.0f;
            for (int j = -3; j <= 3; ++j) {
                char row[256]; int o = 0;
                for (int i = -3; i <= 3; ++i)
                    o += std::snprintf(row + o, sizeof(row) - size_t(o), "%7.1f", double(sample_terrain_height(hit.x + look_step * float(i), hit.z + look_step * float(j))));
                log::infof("[look] ground, z %+6.1f m, x %.0f m apart, -3..+3: %s", double(look_step * float(j)), double(look_step), row);
            }
            float d = 0.0f, h = 0.0f, s = 0.0f;
            if (highway::nearest(hit.x, hit.z, 400.0f, d, h, s)) {
                glm::vec3 hp; glm::vec2 hd;
                highway::point_along(s, hp, hd);
                log::infof("[look] highway: %.1f m away, at %.1f m along it: point (%.1f, %.1f, %.1f) direction (%.3f, %.3f)",
                           double(d), double(s), double(hp.x), double(hp.y), double(hp.z), double(hd.x), double(hd.y));
                for (float ds = -80.0f; ds <= 80.0f; ds += 40.0f) {
                    highway::point_along(s + ds, hp, hd);
                    log::infof("[look] highway at %+.0f m: (%.1f, %.1f, %.1f) direction (%.3f, %.3f)", double(ds), double(hp.x), double(hp.y), double(hp.z), double(hd.x), double(hd.y));
                }
            }
        }
        // VIBE_LOG_GRASS_ROOT=1: once, round the player (7 x 7 points 2 m apart, centred 6 m ahead),
        // the height the GPU grass stands its roots on (the home height grid: tuft_place.comp
        // ground_h) against the drawn ground without its close relief (the formula with the
        // stream's carve + the grid's delta over its baseline: terrainM_lod), in cm, drawn - root.
        if (static const bool log_root = std::getenv("VIBE_LOG_GRASS_ROOT") != nullptr; log_root && frame_number_ == 30) {
            const glm::vec3 e = player_.position;
            glm::vec3 f = player_.forward(); f.y = 0.0f; f = glm::normalize(f + glm::vec3(1e-4f));
            const glm::vec3 rgt(-f.z, 0.0f, f.x);
            const int W = terrain_data_.dim + 1;
            auto base_at = [&](float x, float z) {
                if (!terrain_base_.fits(terrain_data_.heights)) return sample_terrain_height(x, z);
                const float fx = std::clamp((x - terrain_data_.origin_x) / terrain_data_.cell, 0.0f, float(terrain_data_.dim) - 1e-3f);
                const float fz = std::clamp((z - terrain_data_.origin_z) / terrain_data_.cell, 0.0f, float(terrain_data_.dim) - 1e-3f);
                const int ix = int(fx), iz = int(fz); const float tx = fx - float(ix), tz = fz - float(iz);
                auto b = [&](int a, int c) { const size_t i = size_t(c) * size_t(W) + size_t(a); return terrain_base_.at(i, terrain_data_.heights[i]); };
                return (b(ix, iz) * (1.0f - tx) + b(ix + 1, iz) * tx) * (1.0f - tz) + (b(ix, iz + 1) * (1.0f - tx) + b(ix + 1, iz + 1) * tx) * tz;
            };
            const int oct = std::clamp(rt_.terrain_raymarch_octaves, 4, 24);
            log::infof("[grass root] player (%.1f, %.1f, %.1f), grid cell %.2f m, octaves %d", double(e.x), double(e.y), double(e.z), double(terrain_data_.cell), oct);
            for (int j = 3; j >= -3; --j) {
                char row[512]; int o = 0;
                for (int i = -3; i <= 3; ++i) {
                    const glm::vec3 p = e + f * (6.0f + 2.0f * float(j)) + rgt * (2.0f * float(i));
                    const float root = sample_terrain_height(p.x, p.z);
                    const float drawn = world_ground_height(p.x, p.z, rt_.water_level, oct) + (root - region::ground_delta(p.x, p.z) - base_at(p.x, p.z));
                    o += std::snprintf(row + o, sizeof(row) - size_t(o), " %6.0f", double(drawn - root) * 100.0);
                }
                log::infof("[grass root] %+3.0f m ahead, 2 m apart left..right (cm):%s", double(6.0f + 2.0f * float(j)), row);
                o = 0;
                for (int i = -3; i <= 3; ++i) {
                    const glm::vec3 p = e + f * (6.0f + 2.0f * float(j)) + rgt * (2.0f * float(i));
                    o += std::snprintf(row + o, sizeof(row) - size_t(o), " %5.0f/%-5.0f", double(world_ground_height(p.x, p.z, rt_.water_level, oct) - world_ground_height(p.x, p.z, rt_.water_level, 9)) * 100.0,
                                       double(world_ground_height(p.x, p.z, rt_.water_level, 9) - region::ground_delta(p.x, p.z) - base_at(p.x, p.z)) * 100.0);
                }
                log::infof("[grass root]      (the formula: %d octaves less 9 / 9 octaves less the baseline grid, cm):%s", oct, row);
            }
            const glm::vec3 c = e + f * 6.0f;
            log::infof("[grass root] 6 m ahead (%.1f, %.1f): root %.2f, baseline %.2f, formula+carve %.2f, stream dist %.2f",
                       double(c.x), double(c.z), double(sample_terrain_height(c.x, c.z)), double(base_at(c.x, c.z)),
                       double(world_ground_height(c.x, c.z, rt_.water_level, oct)), double(wc::stream_distance(glm::vec2(c.x, c.z), rt_.water_level)));
        }
        // VIBE_TEST_STEEP=<degrees> (2026-12-14, agent "hills2"): at frame 90 the player is put on the terrain within 400 m of where he
        // stands whose slope over 4 m (+-2 m both ways) is nearest that, and above the sea - with VIBE_TEST_WALK=sprint he weaves round
        // it (up, down and across the hill); VIBE_LOG_HILLS says what the ground and the policy did
        if (static const char* steep = std::getenv("VIBE_TEST_STEEP"); steep && frame_number_ == 90) {
            const float want = std::tan(glm::radians(float(std::atof(steep))));
            const glm::vec3 c = player_.position;
            float best = 1e9f; glm::vec3 at = c; float up_yaw = 0.0f;
            for (float dz = -400.0f; dz <= 400.0f; dz += 4.0f)
                for (float dx = -400.0f; dx <= 400.0f; dx += 4.0f) {
                    const float x = c.x + dx, z = c.z + dz, h = sample_terrain_height(x, z);
                    if (h < rt_.water_level + 2.0f) continue;
                    const float gx = (sample_terrain_height(x + 2.0f, z) - sample_terrain_height(x - 2.0f, z)) / 4.0f;
                    const float gz = (sample_terrain_height(x, z + 2.0f) - sample_terrain_height(x, z - 2.0f)) / 4.0f;
                    const float err = std::abs(std::sqrt(gx * gx + gz * gz) - want);
                    if (err < best) { best = err; at = glm::vec3(x, h, z); up_yaw = std::atan2(gx, -gz); }
                }
            player_.position = at + glm::vec3(0.0f, 0.95f, 0.0f);
            player_.velocity = glm::vec3(0.0f);
            player_.yaw = up_yaw;
            log::infof("[hills] put on a %.0f-degree hill (off by %.1f deg) at %.1f %.1f %.1f, facing up it (yaw %.2f)", std::atof(steep),
                       double(glm::degrees(std::atan(want + best)) - glm::degrees(std::atan(want))), double(at.x), double(at.y), double(at.z), double(up_yaw));
        }
        // VIBE_TEST_WALK=1: the forward key held (walk into something; with it the player's
        // place is logged once a second).
        static const bool test_walk = std::getenv("VIBE_TEST_WALK") != nullptr;
        if (static const char* test_fly = std::getenv("VIBE_TEST_FLY"); test_fly) {      // VIBE_TEST_FLY=<degrees up>[,<frame to turn back>]: from frame 60 the fly key is pressed once and forward held, the view that many degrees above level - the player's own free flight, faster the higher (a climb to space; the camera's hold is off with it)
            in.fly_key = frame_number_ == 60;
            if (frame_number_ >= 60) { in.fwd = true; player_.pitch = glm::radians(float(std::atof(test_fly))); }
            // ("<degrees up>,<frame>": from that frame back along the same line - what is streamed goes and comes again)
            static const uint64_t back = std::strchr(test_fly, ',') ? uint64_t(std::atoi(std::strchr(test_fly, ',') + 1)) : 0;
            if (back && uint64_t(frame_number_) == back) player_.yaw += 3.14159265f;
            if (back && uint64_t(frame_number_) >= back) player_.pitch = -player_.pitch;
        }
        static const char* drop = std::getenv("VIBE_TEST_DROP"); // VIBE_TEST_DROP=<metres>: drop the player above the current site at frame 40, press Use on the way down
        if (drop && state_ == State::Playing) {
            static bool released = false;
            if (frame_number_ == 40) {
                fly_mode_ = false;
                player_.position.y = std::max(sample_terrain_height(player_.position.x,player_.position.z), rt_.water_level)
                                   + std::clamp(float(std::atof(drop)), 5.f, 5000.f);
                prev_player_position_ = player_.position;
                player_.on_ground = false;
                player_.velocity = glm::vec3(0);
            }
            if (!released && frame_number_ > 40 && player_.velocity.y < -12.f) {
                in.edit_key = true;
                released = true;
            }
        }
        if (test_walk) {
            in.fwd = true;
            // VIBE_TEST_WALK=sprint: sprinting, the view turning now faster, now slower - a weaving circle of about 30 m
            // (the remote player's error at a sprint: docs/ARCHITECTURE.md "Remote cars: where they really are")
            // VIBE_TEST_WALK=run: sprinting straight on (the stairs' test: docs/ARCHITECTURE.md "Stairs"); =walk: a walk (the stick pushed 45 %: 1.8 m/s)
            if (static const bool run = std::strcmp(std::getenv("VIBE_TEST_WALK"), "run") == 0; run) in.sprint = true;
            if (static const bool walk = std::strcmp(std::getenv("VIBE_TEST_WALK"), "walk") == 0; walk) { in.fwd = false; in.move_y = 0.45f; }
            if (static const bool sprint = std::strcmp(std::getenv("VIBE_TEST_WALK"), "sprint") == 0; sprint) {
                in.sprint = true;
                static float tw = 0.0f; tw += frame_dt;
                player_.yaw += frame_dt * (0.25f + 0.5f * std::sin(tw * 0.9f));
            }
            if (frame_number_ % 60 == 0)
                log::infof("[walk] pos (%.2f, %.2f, %.2f)", double(player_.position.x), double(player_.position.y), double(player_.position.z));
        }
        if (static const bool film_walk = std::getenv("VIBE_FILM_WALK") != nullptr; film_walk && state_ == State::Playing) film_tick(in, false);
        // VIBE_LOG_FEET=1 (2026-12-01, "in the hospital's car park I walk inside the concrete"): every 60 frames
        // from frame 120 the player's feet against what is under them - the terrain, the paved pads' top (the
        // drawn slab: the pads are written from the same boxes as the mesh), the top of the highest collider
        // there, people_ground / car_ground; and the same for the points of VIBE_FEET_AT="x,z;x,z;..." once.
        if (static const bool lf = std::getenv("VIBE_LOG_FEET") != nullptr; lf && frame_number_ >= 120 && frame_number_ % 60 == 0) {
            auto probe = [&](const char* what, float x, float z, float feet) {
                float pad = -1e9f;
                for (const DrivePad& p : drive_pads_)
                    if (x >= p.x0 && x <= p.x1 && z >= p.z0 && z <= p.z1) pad = std::max(pad, glm::mix(p.h0, p.h1, glm::clamp((x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f)));
                const float ter = sample_terrain_height(x, z);
                float box = -1e9f;
                for (const collision::AABB& a : world_.aabbs)
                    if (x >= a.min.x && x <= a.max.x && z >= a.min.z && z <= a.max.z && a.max.y < ter + 1.5f) box = std::max(box, a.max.y);
                log::infof("[feet] %s (%.1f, %.1f): feet %.3f  terrain %.3f  pad %.3f  collider top %.3f  people_ground %.3f  car_ground %.3f",
                           what, double(x), double(z), double(feet), double(ter), double(pad), double(box), double(sys<CarGroundSys>().people_ground(x, z)), double(sys<CarGroundSys>().car_ground(x, z)));
            };
            probe("player", player_.position.x, player_.position.z, player_.position.y - game::Player::kHalfExtents.y);
            // VIBE_FEET_PADS=1: once, every paved pad of the world at five points (its middle and 1 m in from its
            // corners): how far its top lies over what the player stands on there (the terrain or a collider's top)
            static bool pads_once = false;
            if (std::getenv("VIBE_FEET_PADS") && !pads_once) {
                pads_once = true;
                for (size_t k = 0; k < drive_pads_.size(); ++k) {
                    const DrivePad& p = drive_pads_[k];
                    float worst = 0.0f;
                    const float ix = std::min(1.0f, 0.5f * (p.x1 - p.x0)), iz = std::min(1.0f, 0.5f * (p.z1 - p.z0));
                    const glm::vec2 pts[5] = { { 0.5f * (p.x0 + p.x1), 0.5f * (p.z0 + p.z1) }, { p.x0 + ix, p.z0 + iz }, { p.x1 - ix, p.z0 + iz }, { p.x0 + ix, p.z1 - iz }, { p.x1 - ix, p.z1 - iz } };
                    for (const glm::vec2& q : pts) {
                        const float top = glm::mix(p.h0, p.h1, glm::clamp((q.x - p.x0) / std::max(p.x1 - p.x0, 0.01f), 0.0f, 1.0f));
                        float stand = std::max(sample_terrain_height(q.x, q.y), sloped_pad_top(drive_pads_, q.x, q.y));      // (the player's floor: game_loop.cpp ground_at)
                        const std::vector<collision::AABB>* sets[2] = { &world_.aabbs, &sys<PackagesSys>().pkg_colliders() };      // (the airfield's are a place package's)
                        for (const std::vector<collision::AABB>* set : sets)
                            for (const collision::AABB& a : *set)
                                if (q.x >= a.min.x && q.x <= a.max.x && q.y >= a.min.z && q.y <= a.max.z && a.max.y < top + 0.3f) stand = std::max(stand, a.max.y);
                        if (std::abs(top - stand) > std::abs(worst)) worst = top - stand;
                    }
                    log::infof("[feet] pad %zu (%.1f, %.1f)-(%.1f, %.1f) top %.3f..%.3f: top over what the player stands on, worst of 5 points %+.3f m",
                               k, double(p.x0), double(p.z0), double(p.x1), double(p.z1), double(p.h0), double(p.h1), double(worst));
                }
            }
            static bool once = false;
            if (const char* at = std::getenv("VIBE_FEET_AT"); at && !once) {
                once = true;
                for (const char* s = at; s && *s; ) {
                    float x = 0.0f, z = 0.0f;
                    if (std::sscanf(s, "%f,%f", &x, &z) == 2) probe("point", x, z, -1.0f);
                    s = std::strchr(s, ';'); if (s) ++s;
                }
            }
        }
        // VIBE_TEST_HOLD=1: pin the camera at the restored settings
        // pose (no gravity) for aerial / overview captures.
        // (not with VIBE_TEST_STEP_OUT: that hook puts the player on the road, and the hold put him back the same frame)
        static const bool test_hold = std::getenv("VIBE_TEST_HOLD") != nullptr && std::getenv("VIBE_TEST_STEP_OUT") == nullptr && std::getenv("VIBE_TEST_MBRICKS2") == nullptr && std::getenv("VIBE_NAV_TOUR") == nullptr && std::getenv("VIBE_TEST_CARRY") == nullptr && std::getenv("VIBE_TEST_FLY") == nullptr && std::getenv("VIBE_TEST_RACE") == nullptr && std::getenv("VIBE_AIR_CHASE") == nullptr && !animlab_active();      // VIBE_TEST_RACE=run|quick|results|wreck|armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and off with VIBE_AIR_CHASE: spacejets.cpp moves the eye)
        static bool hold_init = false;
        static glm::vec3 hold_pos{0.0f};
        // VIBE_TEST_BOOM=<metres>: ground explosion that far ahead of
        // the camera at frame 40 (headless explosion captures).
        static const char* test_boom = std::getenv("VIBE_TEST_BOOM");
        static int boom_frame = 0;
        if (test_boom && ++boom_frame == 40) {
            glm::vec3 f = player_.forward(); f.y = 0.0f;
            f = glm::normalize(f + glm::vec3(1e-4f));
            glm::vec3 p = player_.eye_position() + f * static_cast<float>(std::atof(test_boom));
            p.y = std::max(sample_terrain_height(p.x, p.z), rt_.water_level);
            sys<SmokeSys>().spawn_explosion(p, 1.0f, true);
        }
        sys<PackagesSys>().join_shots_tick();      // (VIBE_JOIN_SHOTS: the held camera goes round the road joins - join_shots.cpp)
        if (test_hold && !drop) {
            if (!hold_init) {
                hold_pos = player_.position; hold_init = true;
                // VIBE_DUMP_HEIGHTS=<file>: the ground the CPU knows, as raw float32, every 8 m
                // over x -1400..3000, z -1400..1400 (551 x 351, rows of x) - for laying out
                // rivers / roads against the real relief.
                if (const char* dump = std::getenv("VIBE_DUMP_HEIGHTS")) {
                    if (FILE* f = std::fopen(dump, "wb")) {
                        for (int j = 0; j < 351; ++j) for (int i = 0; i < 551; ++i) {
                            const float g = sample_terrain_height(-1400.0f + 8.0f * float(i), -1400.0f + 8.0f * float(j));
                            std::fwrite(&g, sizeof(float), 1, f);
                        }
                        std::fclose(f);
                    }
                }
                // VIBE_TEST_GROUND=1: stand the held camera on the ground the CPU knows there (eye
                // 1.7 m up) - a capture then shows whether that is the ground the GPU draws.
                if (std::getenv("VIBE_TEST_GROUND")) {
                    const float g = sample_terrain_height(hold_pos.x, hold_pos.z);
                    hold_pos.y = std::max(g, rt_.water_level) + 1.7f - 0.75f;   // (position is 0.75 m below the eye)
                    log::infof("[test] ground at (%.0f, %.0f): %.2f m (water %.2f)", hold_pos.x, hold_pos.z, g, rt_.water_level);
                }
                // VIBE_TEST_AT_STREAM=<along>,<side>,<up>,<look along>,<look side>: the held camera by the
                // stream wherever its course now runs (engine/water_course.h point_along): `along` metres
                // down it, `side` across (left of the flow > 0), the eye `up` over the water or the ground,
                // looking at the water's surface at the second point.
                if (const char* e = std::getenv("VIBE_TEST_AT_STREAM")) {
                    float a = 0.0f, s = 0.0f, u = 2.0f, la = 10.0f, ls = 0.0f;
                    int ci = 0;      // (a sixth value: which course of levels/city/world/home.streams, 0 the first)
                    std::sscanf(e, "%f,%f,%f,%f,%f,%d", &a, &s, &u, &la, &ls, &ci);
                    const wc::Course& st = wc::stream(rt_.water_level);
                    glm::vec2 p, q; float sp = 0.0f, sq = 0.0f;
                    if (wc::point_along(st, a, s, p, sp, ci) && wc::point_along(st, la, ls, q, sq, ci)) {
                        const float eye = std::max(sp, sample_terrain_height(p.x, p.y)) + u;
                        hold_pos = glm::vec3(p.x, eye - 0.75f, p.y);
                        const glm::vec3 d = glm::vec3(q.x, sq, q.y) - glm::vec3(p.x, eye, p.y);
                        player_.yaw = std::atan2(d.x, -d.z);
                        player_.pitch = std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)));
                        log::infof("[test] at the stream: eye (%.1f, %.2f, %.1f) yaw %.3f pitch %.3f, looking at (%.1f, %.2f, %.1f)",
                                   double(p.x), double(eye), double(p.y), double(player_.yaw), double(player_.pitch), double(q.x), double(sq), double(q.y));
                    }
                }
                // VIBE_TEST_AT_RIVER=<along>,<side>,<up>,<look along>,<look side>: the same by the river -
                // metres down its polyline (terrain.cpp world_river_course; the channel wanders up to ~17 m
                // off it), the eye `up` over the ground or the water's level there (water_level_off).
                // VIBE_LOG_RIVER_SECTION=<s0>,<s1>,<step>: once, the river's natural channel
                // (river_channel.h) every <step> m of the course from s0 to s1 - the section's bend,
                // pool / riffle, half width, depth, speed - and the ground across it as drawn (CPU),
                // every 2 m from 26 m right of the centre line to 26 m left, against the water.
                if (static bool sec_done = false; !sec_done) {
                    sec_done = true;
                    if (const char* e = std::getenv("VIBE_LOG_RIVER_SECTION")) {
                        float s0 = 600.0f, s1 = 900.0f, ds = 50.0f;
                        std::sscanf(e, "%f,%f,%f", &s0, &s1, &ds);
                        for (float s = s0; s <= s1 + 1e-3f; s += std::max(ds, 1.0f)) {
                            glm::vec2 d; const glm::vec2 c = world_river_centre(s, &d);
                            RiverChannel ch; world_river_channel(c.x, c.y, ch);
                            const float lv = rt_.water_level + water_level_off(c.x, c.y);
                            char row[512]; int n = 0;
                            for (int k = -13; k <= 13 && n < 480; ++k) {
                                const glm::vec2 p = c + glm::vec2(-d.y, d.x) * (2.0f * float(k));
                                n += std::snprintf(row + n, sizeof(row) - size_t(n), " %+.1f", double(sample_terrain_height(p.x, p.y) - lv));
                            }
                            log::infof("[river] s %.0f at (%.1f, %.1f) b %+.2f P %.2f W %.1f Dt %.2f Dm %.2f U %.2f y0 %+.1f | ground - water from 26 m right of the flow to 26 m left:%s",
                                       double(s), double(c.x), double(c.y), double(ch.b), double(ch.P), double(ch.W), double(ch.Dt), double(ch.Dm), double(ch.U), double(ch.y), row);
                        }
                    }
                }
                if (const char* e = std::getenv("VIBE_TEST_AT_RIVER")) {
                    // (a sixth value 1: along and across the channel's WORLD centre line - river_channel.h
                    //  world_river_centre - instead of the polyline)
                    float a = 0.0f, s = 0.0f, u = 2.0f, la = 10.0f, ls = 0.0f, wc_line = 0.0f;
                    std::sscanf(e, "%f,%f,%f,%f,%f,%f", &a, &s, &u, &la, &ls, &wc_line);
                    const glm::vec2* rp = nullptr;
                    const int rn = world_river_course(rp);
                    auto at = [&](float al, float sd) {
                        if (wc_line > 0.5f) { glm::vec2 d; const glm::vec2 c = world_river_centre(al, &d); return c + glm::vec2(-d.y, d.x) * sd; }
                        float cum = 0.0f;
                        for (int i = 0; i + 1 < rn; ++i) {
                            const float L = glm::distance(rp[i], rp[i + 1]);
                            if (cum + L >= al || i + 2 == rn) {
                                const glm::vec2 d = (rp[i + 1] - rp[i]) / std::max(L, 1e-3f);
                                return rp[i] + d * std::clamp(al - cum, 0.0f, L) + glm::vec2(-d.y, d.x) * sd;
                            }
                            cum += L;
                        }
                        return rp[0];
                    };
                    const glm::vec2 p = at(a, s), q = at(la, ls);
                    const float lp = rt_.water_level + water_level_off(p.x, p.y), lq = rt_.water_level + water_level_off(q.x, q.y);
                    const float eye = std::max(lp, sample_terrain_height(p.x, p.y)) + u;
                    const float ty = std::max(lq, sample_terrain_height(q.x, q.y));
                    hold_pos = glm::vec3(p.x, eye - 0.75f, p.y);
                    const glm::vec3 d = glm::vec3(q.x, ty, q.y) - glm::vec3(p.x, eye, p.y);
                    player_.yaw = std::atan2(d.x, -d.z);
                    player_.pitch = std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)));
                    log::infof("[test] at the river: eye (%.1f, %.2f, %.1f) level %.2f, yaw %.3f pitch %.3f, looking at (%.1f, %.2f, %.1f) level %.2f",
                               double(p.x), double(eye), double(p.y), double(lp), double(player_.yaw), double(player_.pitch), double(q.x), double(ty), double(q.y), double(lq));
                }
            }
            if (globe_moved_player_) { hold_pos = player_.position; globe_moved_player_ = false; }    // (re-anchored on the globe)
            // VIBE_TEST_VIEWS=<frames>:<x>,<y>,<z>,<yaw>,<pitch>/<x>,<y>,<z>,<yaw>,<pitch>/..: the held camera stands at each view in turn for <frames> frames, and the log has a `[test] view <n>` line followed by the GPU passes' times when it leaves one - several views measured in ONE run (yaw, pitch in radians)
            if (static const char* views = std::getenv("VIBE_TEST_VIEWS"); views) {
                static int stay = 0, at = -1;
                // (a view "S<course>,<along>,<side>,<up>,<look along>,<look side>": by a stream of levels/city/world/home.streams,
                //  as VIBE_TEST_AT_STREAM - turned into a camera here, once the courses are laid out)
                // (a view "H<x>,<y>,<z>,<yaw>,<pitch>": in HOME coordinates, anywhere on the planet - the camera is carried
                //  there as a jump by the travel menu would: home's chart, then a near chart round the spot when it is beyond
                //  home's reach. 2026-12-10: places in any chart)
                static std::vector<char> home_view;
                // (2026-12-14, agent "carao": a plain view may carry, after the hour, two more numbers - the near occlusion's mode
                //  (0 on, 1 off - VIBE_NO_NEAR_OCC -, 2..4 its debug pictures - VIBE_DEBUG_NEAR_OCC; a before / after in one run) and a weather preset index (-1: leave it) - "..,<pitch>,<hour>,<near occ mode>,<wx>")
                static std::vector<std::array<float, 3>> view_extra;
                static std::vector<std::array<float, 6>> list = [this] {
                    std::vector<std::array<float, 6>> v;
                    const char* c = std::getenv("VIBE_TEST_VIEWS");
                    stay = std::max(1, std::atoi(c));
                    c = std::strchr(c, ':');
                    while (c) {
                        std::array<float, 6> q{}; q[5] = -1.0f;
                        int ci = 0; float a = 0.0f, s = 0.0f, u = 2.0f, la = 10.0f, ls = 0.0f;
                        if (std::sscanf(c + 1, "S%d,%f,%f,%f,%f,%f", &ci, &a, &s, &u, &la, &ls) == 6) {
                            const wc::Course& st = wc::stream(rt_.water_level);
                            glm::vec2 p, t; float sp = 0.0f, sq = 0.0f;
                            if ((a < 0.0f || la < 0.0f) && ci >= 0 && ci < int(st.runs.size())) {      // (negative: metres up from the mouth)
                                float L = 0.0f;
                                for (int k = st.runs[size_t(ci)].first; k < st.runs[size_t(ci)].last; ++k) L += glm::distance(glm::vec2(st.pts[size_t(k)]), glm::vec2(st.pts[size_t(k) + 1]));
                                if (a < 0.0f) a += L;
                                if (la < 0.0f) la += L;
                            }
                            if (wc::point_along(st, a, s, p, sp, ci) && wc::point_along(st, la, ls, t, sq, ci)) {
                                const float eye = std::max(sp, sample_terrain_height(p.x, p.y)) + u;
                                const glm::vec3 d = glm::vec3(t.x, sq, t.y) - glm::vec3(p.x, eye, p.y);
                                q = { p.x, eye - 0.75f, p.y, std::atan2(d.x, -d.z), std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), -1.0f };      // (the hour left alone: without the -1 it was set to midnight)
                                v.push_back(q);
                            }
                        } else if (std::sscanf(c + 1, "G%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]) >= 5) {      // (G: the second number is metres over the ground there)
                            q[1] += sample_terrain_height(q[0], q[2]) - 0.75f; v.push_back(q);
                        } else if (std::sscanf(c + 1, "H%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]) >= 5) { home_view.resize(v.size() + 1, 0); home_view[v.size()] = 1; v.push_back(q); }
                        else if (std::sscanf(c + 1, "A%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]) >= 5) {      // (A: as H, the second number metres over the wild ground there, far from home as well)
                            q[1] += world_ground_at(globe::to_planet(globe::Chart{}, double(q[0]), double(q[2])), rt_.water_level, 9) - 0.75f;
                            home_view.resize(v.size() + 1, 0); home_view[v.size()] = 1; v.push_back(q);
                        }
                        else if (std::array<float, 3> e{ -1.0f, -1.0f, -1.0f }; std::sscanf(c + 1, "%f,%f,%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5], &e[1], &e[2]) >= 5) {      // (a sixth number: the clock's hour at that view - day, dusk and night in one run; 2026-12-13)
                            view_extra.resize(v.size() + 1, { -1.0f, -1.0f, -1.0f }); view_extra[v.size()] = e; v.push_back(q);
                        }
                        c = std::strchr(c + 1, '/');
                    }
                    return v;
                }();
                // (with VIBE_SHOT_WAIT_FULL the views' clock stands still while the full terrain shader is compiling - the
                //  simple one is drawn meanwhile, for as long as the machine's load says; 2026-12-12)
                static const bool views_wait = std::getenv("VIBE_SHOT_WAIT_FULL") != nullptr;
                static uint64_t vclock = 0, vwaited = 0;
                // (... and while the hit pass is (terrain_water_pass_ready): without it the ground is drawn by the plain march - a
                //  run's pictures had none of the hit pass's work; never more than 30 000 frames, so a path without it cannot hang)
                const bool vready = !terrain_shaders_compiling() && (sys<WaterSys>().terrain_water_pass_ready(false) || vwaited > 30000);
                if (!views_wait || vready) ++vclock; else ++vwaited;
                // VIBE_TEST_VIEWS_SHOT=<path.png>: a picture of each view, 20 frames before it ends (<path>_<n>.png)
                if (static const char* vs = std::getenv("VIBE_TEST_VIEWS_SHOT"); vs && at >= 0 && at < int(list.size()) &&
                    int(vclock % uint64_t(stay)) == stay - 20 && pending_screenshot_path_.empty()) {
                    pending_shot_ui_ = std::getenv("VIBE_TEST_VIEWS_UI") != nullptr;
                    const std::string p = vs;
                    const size_t dot = p.rfind('.');
                    pending_screenshot_path_ = p.substr(0, dot) + "_" + std::to_string(at) + (dot == std::string::npos ? std::string(".png") : p.substr(dot));
                }
                const int want = int(vclock / uint64_t(stay));
                if (want != at && !list.empty()) {
                    if (at >= 0 && at < int(list.size())) { log::infof("[test] view %d ends at frame %llu:", at, static_cast<unsigned long long>(frame_number_)); prof_log(); }
                    at = want;
                    if (at < int(list.size())) {
                        const auto& q = list[size_t(at)];
                        hold_pos = glm::vec3(q[0], q[1], q[2]); player_.yaw = q[3]; player_.pitch = q[4];
                        if (q[5] >= 0.0f) rt_.time_of_day = q[5];
                        // (a view's y under -9000: on the ground the CPU knows there, the eye 1.7 m up - as VIBE_TEST_GROUND; 2026-12-12)
                        if (q[1] < -9000.0f) hold_pos.y = std::max(sample_terrain_height(q[0], q[2]), rt_.water_level) + 1.7f - 0.75f;
                        if (size_t(at) < view_extra.size()) {
                            const auto& e = view_extra[size_t(at)];
                            if (e[1] >= 0.0f) g_vibe_near_mode = int(e[1] + 0.5f);
                            if (e[2] >= 0.0f) { rt_.weather_enabled = true; rt_.weather_preset = int(e[2]); }
                        }
                        if (size_t(at) < home_view.size() && home_view[size_t(at)]) {
                            if (!globe::current().home) sys<ChartsSys>().globe_go_home();
                            player_.position = hold_pos; player_.yaw = q[3]; player_.pitch = q[4];
                            if (!globe::near_home(double(q[0]), double(q[2]))) { GlobeChartRef nw; nw.c = globe::near_chart(globe::current(), double(q[0]), double(q[2])); sys<ChartsSys>().globe_enter(nw); }
                            hold_pos = player_.position;
                            // (a y under -9000, as below: q[1] + 10000 metres over the ground there)
                            if (q[1] < -9000.0f) player_.position.y = hold_pos.y = std::max(sample_terrain_height(hold_pos.x, hold_pos.z), rt_.water_level) + (q[1] + 10000.0f) - 0.75f;
                            log::infof("[test] view %d: home (%.0f, %.0f) is (%.1f, %.1f) in the chart", at, double(q[0]), double(q[2]), double(hold_pos.x), double(hold_pos.z));
                        }
                        log::infof("[test] view %d: (%.1f, %.1f, %.1f) yaw %.3f pitch %.3f", at, double(q[0]), double(q[1]), double(q[2]), double(q[3]), double(q[4]));
                    }
                }
            }
            // VIBE_TEST_DOLLY=<vx>,<vy>,<vz>: the held camera travels at that speed (m/s) - for
            // capturing what flickers while walking (consecutive frames of a steady move).
            if (static const char* dolly = std::getenv("VIBE_TEST_DOLLY"); dolly) {
                static glm::vec3 dv = [] { glm::vec3 v(0.0f); std::sscanf(std::getenv("VIBE_TEST_DOLLY"), "%f,%f,%f", &v.x, &v.y, &v.z); return v; }();
                (void)dolly;
                hold_pos += dv * frame_dt;
                // VIBE_TEST_DOLLY_GROUND=<m>: ... with the eye kept that high over the ground the CPU knows (a drive along a line)
                if (static const char* dg = std::getenv("VIBE_TEST_DOLLY_GROUND"); dg)
                    hold_pos.y = std::max(sample_terrain_height(hold_pos.x, hold_pos.z), rt_.water_level) + float(std::atof(dg)) - 0.75f;
            }
            // VIBE_TEST_ROUTE=<from frame>[,<laps>];<m/s>,<eye m>,x,z,x,z,..;<m/s>,<eye m>,x,z,..: the held camera travels
            // leg after leg along each leg's line at that speed, the eye that high over the ground the CPU knows, looking
            // where it goes; a leg starts where the one before ended. `[route]` lines name the frame each leg starts
            // (a loading test: a walk, a drive and a low flight through the same places in one run, lap after lap).
            if (static const char* route = std::getenv("VIBE_TEST_ROUTE"); route) {
                struct Leg { float v = 10.0f, eye = 2.0f; std::vector<glm::vec2> p; };
                static int from = 0, laps = 1, lap = 0, leg = -1, seg = 0;
                static std::vector<Leg> legs = [] {
                    std::vector<Leg> L;
                    const char* c = std::getenv("VIBE_TEST_ROUTE");
                    std::sscanf(c, "%d,%d", &from, &laps);
                    for (c = std::strchr(c, ';'); c; c = std::strchr(c, ';')) {
                        ++c;
                        Leg g; std::vector<float> v;
                        for (const char* s = c; s && *s && *s != ';';) { v.push_back(float(std::atof(s))); while (*s && *s != ',' && *s != ';') ++s; if (*s == ',') ++s; }
                        if (v.size() < 4) continue;
                        g.v = std::max(v[0], 0.1f); g.eye = v[1];
                        for (size_t i = 2; i + 1 < v.size(); i += 2) g.p.push_back({ v[i], v[i + 1] });
                        L.push_back(std::move(g));
                    }
                    return L;
                }();
                if (int(frame_number_) >= from && lap < laps && !legs.empty()) {
                    auto begin_leg = [&](int k) {
                        leg = k; seg = 0;
                        log::infof("[route] lap %d leg %d starts at frame %llu: %.0f m/s, eye %.0f m, from (%.0f, %.0f)", lap, leg, static_cast<unsigned long long>(frame_number_),
                                   double(legs[size_t(k)].v), double(legs[size_t(k)].eye), double(hold_pos.x), double(hold_pos.z));
                    };
                    if (leg < 0) begin_leg(0);
                    float step = legs[size_t(leg)].v * frame_dt;
                    while (step > 0.0f && lap < laps) {
                        const Leg& G = legs[size_t(leg)];
                        const glm::vec2 at(hold_pos.x, hold_pos.z), d = G.p[size_t(seg)] - at;
                        const float L = glm::length(d);
                        if (L > step) {
                            const glm::vec2 n = at + d * (step / L);
                            hold_pos.x = n.x; hold_pos.z = n.y; step = 0.0f;
                            float turn = std::atan2(d.x, -d.y) - player_.yaw;
                            while (turn > kPi) turn -= 2.0f * kPi;
                            while (turn < -kPi) turn += 2.0f * kPi;
                            player_.yaw += glm::clamp(turn, -1.5f * frame_dt, 1.5f * frame_dt);
                            player_.pitch = 0.0f;
                        } else {
                            hold_pos.x = G.p[size_t(seg)].x; hold_pos.z = G.p[size_t(seg)].y; step -= L;
                            if (++seg >= int(G.p.size())) {
                                if (leg + 1 < int(legs.size())) begin_leg(leg + 1);
                                else if (++lap < laps) begin_leg(0);
                                else log::infof("[route] done at frame %llu", static_cast<unsigned long long>(frame_number_));
                            }
                        }
                    }
                    hold_pos.y = std::max(sample_terrain_height(hold_pos.x, hold_pos.z), rt_.water_level) + legs[size_t(std::max(leg, 0))].eye - 0.75f;
                }
            }
            // (not while the player flies an aircraft: the view - and the ear - is the aircraft's camera
            //  then (pilot.cpp pilot_after); pinned here it heard the flown aircraft from where it was
            //  boarded, kilometres off. On leaving it the hold takes the place the player was set down.)
            static bool held_pilot = false;
            if (sys<PilotSys>().pilot_plane()) held_pilot = true;
            else {
                if (held_pilot) { hold_pos = player_.position; held_pilot = false; }
                player_.position = hold_pos;
            }
            // VIBE_TEST_FLIGHT=<y0>,<y1>,<frames>[,<yaw per frame>]: from frame 60 on the
            // held camera flies from altitude y0 to y1 (evenly in the logarithm, so every
            // part of a castle-to-space flight gets its share of frames) while turning.
            // With --frames the time step is fixed, so a given frame is the same in every run.
            static const char* test_flight = std::getenv("VIBE_TEST_FLIGHT");
            if (test_flight) {
                static float fy0 = 0.0f, fy1 = 0.0f, fn = 1.0f, fyaw = 0.0f, fyaw0 = 0.0f, fmove = 0.0f, f0 = 60.0f; static bool fi = false;
                if (!fi) { fi = true; std::sscanf(test_flight, "%f,%f,%f,%f,%f,%f", &fy0, &fy1, &fn, &fyaw, &fmove, &f0); fyaw0 = player_.yaw; }
                // (a fifth number: metres a frame forward, the way the camera first looked - ground_fx's capture strips;
                //  a sixth: the frame the flight starts, 60 when left out - a timing flight waits out the shader compile)
                { const float mv = fmove * std::max(float(frame_number_) - f0, 0.0f); player_.position.x += std::sin(fyaw0) * mv; player_.position.z -= std::cos(fyaw0) * mv; }
                const float k = glm::clamp((float(frame_number_) - f0) / std::max(fn, 1.0f), 0.0f, 1.0f);
                player_.position.y = std::exp(glm::mix(std::log(std::max(fy0, 1.0f)), std::log(std::max(fy1, 1.0f)), k));
                player_.yaw = fyaw0 + fyaw * std::max(float(frame_number_) - f0, 0.0f);
            }

            // VIBE_SHOT_CAM=<kind>,<from frame>,...: the held camera makes a move (captures:
            // places are the player's, as in the settings; a --frames run
            // steps 1/60 s, so a frame is the same picture in every run). Before <from> it waits
            // at the move's start.
            //   orbit,<from>,cx,cy,cz,<radius>,<height>,<degrees at the start>,<degrees a second>
            //         round a point, looking at it (height: over the point; 0 degrees: south of it)
            //   dolly,<from>,<seconds>,x0,y0,z0,x1,y1,z1[,lx,ly,lz]
            //         along a line at an even pace (a crane: a line upward; a push-in, a pull-back);
            //         looking at l when given, else the way the settings look
            //   path,<from>,<seconds>,x,y,z,x,y,z,...   (2 .. 12 points)
            //         through the points on a smooth curve, looking where it goes (a drone)
            if (static const char* shot_cam = std::getenv("VIBE_SHOT_CAM"); shot_cam) {      // VIBE_SHOT_CAM=orbit|dolly|path,...: the held camera makes a move (splash captures)
                static char kind[16] = { 0 }; static std::vector<float> v;
                if (!kind[0]) {
                    std::sscanf(shot_cam, "%15[^,]", kind);
                    for (const char* s = std::strchr(shot_cam, ','); s; s = std::strchr(s, ',')) v.push_back(float(std::atof(++s)));
                }
                const float from = v.empty() ? 0.0f : v[0];
                const float t = std::max(float(frame_number_) - from, 0.0f) / 60.0f;
                auto look_at = [&](const glm::vec3& p) {
                    const glm::vec3 d = p - (player_.position + (player_.eye_position() - player_.position));
                    if (glm::dot(d, d) < 1e-6f) return;
                    player_.yaw = std::atan2(d.x, -d.z);
                    player_.pitch = std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)));
                };
                if (!std::strcmp(kind, "orbit") && v.size() >= 8) {
                    const glm::vec3 c(v[1], v[2], v[3]);
                    const float a = glm::radians(v[6] + v[7] * t);      // (2026-12-05: the numbers were read one place on: the orbit never moved)
                    player_.position = c + glm::vec3(std::sin(a) * v[4], v[5], std::cos(a) * v[4]);
                    look_at(c);
                } else if (!std::strcmp(kind, "cuts") && v.size() >= 8) {
                    //   cuts,<from>,<frames each>,ex,ey,ez,lx,ly,lz,...   from eye to eye, each looking at its l (one run, many pictures: VIBE_SHOT_FRAMES)
                    const size_t n = (v.size() - 2) / 6, i = std::min(size_t(std::max(float(frame_number_) - from, 0.0f) / std::max(v[1], 1.0f)), n - 1), a = 2 + i * 6;
                    player_.position = glm::vec3(v[a], v[a + 1], v[a + 2]) - (player_.eye_position() - player_.position);
                    look_at(glm::vec3(v[a + 3], v[a + 4], v[a + 5]));
                } else if (!std::strcmp(kind, "dolly") && v.size() >= 8) {
                    const float k = glm::clamp(t / std::max(v[1], 0.01f), 0.0f, 1.0f);
                    player_.position = glm::mix(glm::vec3(v[2], v[3], v[4]), glm::vec3(v[5], v[6], v[7]), k);
                    if (v.size() >= 11) look_at(glm::vec3(v[8], v[9], v[10]));
                } else if (!std::strcmp(kind, "path") && v.size() >= 8) {
                    const int n = std::min(int(v.size() - 2) / 3, 12);
                    auto pt = [&](int i) { i = glm::clamp(i, 0, n - 1); return glm::vec3(v[size_t(2 + i * 3)], v[size_t(3 + i * 3)], v[size_t(4 + i * 3)]); };
                    auto at = [&](float k) {
                        const float x = glm::clamp(k, 0.0f, 1.0f) * float(n - 1);
                        const int i = std::min(int(x), n - 2); const float u = x - float(i);
                        const glm::vec3 p0 = pt(i - 1), p1 = pt(i), p2 = pt(i + 1), p3 = pt(i + 2);
                        return 0.5f * ((2.0f * p1) + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u * u + (3.0f * p1 - p0 - 3.0f * p2 + p3) * u * u * u);
                    };
                    const float k = glm::clamp(t / std::max(v[1], 0.01f), 0.0f, 0.94f);
                    player_.position = at(k);
                    look_at(at(k + 0.06f) + (player_.eye_position() - player_.position));
                }
                // (trailer moves)
                //   rise,<from>,<seconds>,x0,y0,z0,x1,y1,z1,lx,ly,lz
                //         a climb even in the logarithm of the height (the ground to space; played backwards:
                //         space to a close-up), eased at both ends, looking at l
                //   pathat,<from>,<seconds>,lx,ly,lz,x,y,z,...   (2 .. 12 points)
                //         through the points like path, looking at l all the way (a drone passing a subject)
                else if (!std::strcmp(kind, "rise") && v.size() >= 11) {
                    float k = glm::clamp(t / std::max(v[1], 0.01f), 0.0f, 1.0f);
                    k = k * k * (3.0f - 2.0f * k);
                    const float ly0 = std::log(std::max(v[3], 1.0f)), ly1 = std::log(std::max(v[6], 1.0f));
                    const float y = std::exp(glm::mix(ly0, ly1, k));
                    const float u = std::abs(ly1 - ly0) > 1e-4f ? (std::log(y) - ly0) / (ly1 - ly0) : k;
                    player_.position = glm::vec3(glm::mix(v[2], v[5], u), y, glm::mix(v[4], v[7], u));
                    look_at(glm::vec3(v[8], v[9], v[10]));
                } else if (!std::strcmp(kind, "pathat") && v.size() >= 11) {
                    const int n = std::min(int(v.size() - 5) / 3, 12);
                    auto pt = [&](int i) { i = glm::clamp(i, 0, n - 1); return glm::vec3(v[size_t(5 + i * 3)], v[size_t(6 + i * 3)], v[size_t(7 + i * 3)]); };
                    const float k = glm::clamp(t / std::max(v[1], 0.01f), 0.0f, 1.0f);
                    const float x = k * float(n - 1);
                    const int i = std::min(int(x), n - 2); const float u = x - float(i);
                    const glm::vec3 p0 = pt(i - 1), p1 = pt(i), p2 = pt(i + 1), p3 = pt(i + 2);
                    player_.position = 0.5f * ((2.0f * p1) + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u * u + (3.0f * p1 - p0 - 3.0f * p2 + p3) * u * u * u);
                    look_at(glm::vec3(v[2], v[3], v[4]));
                }
                //   glide,<from>,<seconds>,<height from>,<height to>,lx,ly,lz,<yaw deg>,<slope low>,<slope high>
                //         space to a landing at l (or the other way round), even in the logarithm of the height above l:
                //         on a slope of <slope low> degrees near the ground, steeper from 15 km up, <slope high> from 3000 km
                else if (!std::strcmp(kind, "glide") && v.size() >= 10) {
                    float k = glm::clamp(t / std::max(v[1], 0.01f), 0.0f, 1.0f);
                    k = k * k * (3.0f - 2.0f * k);
                    const float h = std::exp(glm::mix(std::log(std::max(v[2], 1.0f)), std::log(std::max(v[3], 1.0f)), k));
                    const float up = glm::smoothstep(std::log(1.5e4f), std::log(3.0e6f), std::log(h));
                    const float slope = glm::radians(glm::clamp(glm::mix(v[8], v[9], up), 1.0f, 89.9f)), yaw = glm::radians(v[7]);
                    float d = h / std::tan(slope);
                    d /= std::pow(1.0f + std::pow(d / 6.0e4f, 4.0f), 0.25f);      // (no further than 60 km: past 100 the globe's chart moves on, engine/globe.h)
                    const glm::vec3 l(v[4], v[5], v[6]);
                    player_.position = l + glm::vec3(std::sin(yaw) * d, h, std::cos(yaw) * d);
                    player_.yaw = std::atan2(-std::sin(yaw), std::cos(yaw));
                    player_.pitch = -slope;
                }
                //   stops,<from>,<frames each>,x,y,z,lx,ly,lz,...   (2026-12-11, agent "jx")
                //         stands at each place in turn, looking at its l - several places in one run; with
                //         VIBE_SHOT_SEQ=<frames each>,<stops - 1> and --screenshot-after <from + stops x frames - 10> a still of each
                else if (!std::strcmp(kind, "stops") && v.size() >= 8) {
                    const int n = int(v.size() - 2) / 6;
                    const size_t i = size_t(std::clamp(int(std::max(float(frame_number_) - from, 0.0f) / std::max(v[1], 1.0f)), 0, n - 1)) * 6;
                    player_.position = glm::vec3(v[2 + i], v[3 + i], v[4 + i]);
                    look_at(glm::vec3(v[5 + i], v[6 + i], v[7 + i]));
                }
                hold_pos = player_.position;
                if (frame_number_ % 120 == 0) log::infof("[shotcam] %s frame %llu t %.2f pos (%.1f %.1f %.1f) yaw %.3f pitch %.3f", kind, (unsigned long long)frame_number_, double(t), double(player_.position.x), double(player_.position.y), double(player_.position.z), double(player_.yaw), double(player_.pitch));
            }

            if (std::getenv("VIBE_FILM_CAM") || std::getenv("VIBE_FILM_PATH")) { film_tick(in, true); hold_pos = player_.position; }      // (the film camera: film_view.cpp)
            player_.velocity = glm::vec3(0.0f);
            // VIBE_TEST_PAN=<rad/s>: steady yaw pan (motion artefact captures).
            static const char* test_pan = std::getenv("VIBE_TEST_PAN");
            if (test_pan) player_.yaw += static_cast<float>(std::atof(test_pan)) * frame_dt;
        }
    }
    // --scene N teleport works WITHOUT --autodemo too. Pin the camera
    // each frame so headless captures (--frames N --screenshot) hit the
    // intended pose; without this the camera kept whatever position the
    // settings file had saved from the previous run, silently producing
    // 17%+ SAD against the reference shots.
    if (opts_.scene > 0 && !autodemo) {
        struct ScenePose { glm::vec3 pos; float yaw; float pitch; };
        static const ScenePose kScenes[] = {
            // Keep in lock-step with the autodemo copy above (scene 1/2
            // yaws face the castle, not the voxel tower north of it).
            { glm::vec3(0.0f,  23.5f,  18.0f),  0.0f,       0.10f },
            { glm::vec3(0.0f,  23.5f, -18.0f),  kPi,        0.10f },
            { glm::vec3(0.0f,  23.5f,   2.0f),  kPi,        0.55f },
            { glm::vec3(8.0f,  27.0f,  35.0f),  kPi,        0.10f },
            { glm::vec3(60.0f, 26.0f,  60.0f), -0.75f,      0.05f },
            { glm::vec3(40.0f, 19.0f, -40.0f),  0.5f,      -0.15f },
            { glm::vec3(0.0f,  24.0f,   0.0f),  kHalfPi,    0.0f  },
        };
        int idx = std::clamp(opts_.scene, 1, 7) - 1;
        player_.position = kScenes[idx].pos;
        player_.yaw      = kScenes[idx].yaw;
        player_.pitch    = kScenes[idx].pitch;
        player_.velocity = glm::vec3(0.0f);
        in.mouse_dx = 0.0;
        in.mouse_dy = 0.0;
    }
}


}  // namespace vibe
