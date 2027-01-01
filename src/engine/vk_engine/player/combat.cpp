// Combat: projectile spawn / update / impact, hit-spark particle physics +
// trail draw, hitscan ray test, and the "player walking pushes boxes"
// horizontal-impulse loop. All depend on `physics_` (Jolt) being live.

#include "engine/vk_engine/internal.h"
#include "engine/cpu_prof.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/voxel.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/solstice.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/physics_world.h"
#include "engine/wall_impact.h"
#include "npc/npc.h"
#include "engine/net/net.h"
#include "engine/vk_engine/beam_pieces.h"
#include "engine/vk_engine/state/voxel.h"
#include "engine/vk_engine/state/fx.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/vk_engine/state/aim_spread.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/gun_sound.h"
#include "engine/highway.h"     // highway::deck (bolts against the ground beyond the physics)
#include "engine/road_walk.h"
#include "engine/gpu_particles.h"
#include "engine/vk_engine/ground_close.h"
#include "engine/gallery_damage.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/stop_parts.h"
#include "engine/world_places.h"
#include "engine/impact_sparks.h"   // a strike's sparks by what was struck (2026-12-04)
#include "engine/log.h"
#include "engine/voxel/voxel_world.h"   // VoxelWorld::raycast for bullet carving
#include "engine/fn_part.h"
#include "engine/vk_engine/player/gun_fx_api.h"   // gunfire's look (2026-12-13)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>

namespace vibe {

bool wanted_npc_firing();      // (wanted_world.cpp: an armed NPC's shot is being made)

void CombatSys::apply_player_pushes(glm::vec3 pre_velocity) {
    if (!eng.physics_) return;
    // We push horizontally only; vertical pushes from walking would lift boxes
    // when the player walks "up against" them, which feels wrong.
    glm::vec3 horiz_vel(pre_velocity.x, 0.0f, pre_velocity.z);
    if (glm::dot(horiz_vel, horiz_vel) < 0.04f) return;  // below 0.2 m/s — skip

    // Player-AABB in world space, slightly inflated so we still register a
    // push when slide_move has parked the player a few cm short of the box.
    constexpr float kSkin = 0.06f;
    glm::vec3 phe = game::Player::kHalfExtents + glm::vec3(kSkin);
    glm::vec3 p_min = eng.player_.position - phe;
    glm::vec3 p_max = eng.player_.position + phe;

    // Effective player "mass" for the impulse equation. Real mass would be
    // ~70 kg; we use a higher figure so pushes feel meaty (a 1 m³ crate at
    // 1000 kg gets a noticeable shove rather than a polite nudge).
    constexpr float kPlayerMass = 320.0f;

    // Use the cached per-body AABB built by rebuild_tick_aabbs this tick —
    // saves a Jolt body-mutex acquire + 8-corner mat-vec per dyn prop.
    // Falls back to a fresh query if the cache slot is for a different body
    // or isn't populated yet.
    const bool have_cache = eng.dyn_tick_aabb_cache_.size() == eng.dyn_props_.size();
    for (size_t i = 0; i < eng.dyn_props_.size(); ++i) {
        const auto& dp = eng.dyn_props_[i];
        glm::vec3 b_min, b_max;
        if (have_cache && eng.dyn_tick_aabb_cache_[i].body_id == dp.body_id) {
            b_min = eng.dyn_tick_aabb_cache_[i].aabb.min;
            b_max = eng.dyn_tick_aabb_cache_[i].aabb.max;
        } else {
            // Handle-based query skips the unordered_map.find that the
            // id-based path does. jolt_handle is already cached on the
            // DynamicProp at spawn — no reason to look it up again.
            glm::mat4 m;
            if (dp.jolt_handle == 0 ||
                !eng.physics_->get_body_world_matrix_h(dp.jolt_handle, m))
                continue;
            world_aabb_of_box(m, dp.full_size * 0.5f, b_min, b_max);
        }

        bool overlap = p_max.x > b_min.x && p_min.x < b_max.x &&
                       p_max.y > b_min.y && p_min.y < b_max.y &&
                       p_max.z > b_min.z && p_min.z < b_max.z;
        if (!overlap) continue;

        // Direction from player toward the box center, projected to the
        // horizontal plane (no boost-jumping by walking into stuff).
        glm::vec3 box_center = (b_min + b_max) * 0.5f;
        glm::vec3 dir(box_center.x - eng.player_.position.x,
                      0.0f,
                      box_center.z - eng.player_.position.z);
        float d_len = glm::length(dir);
        if (d_len < 1e-3f) continue;
        dir /= d_len;

        // Speed at which the player WAS heading into the box.
        float into_box = glm::dot(horiz_vel, dir);
        if (into_box <= 0.1f) continue;

        // Impulse = effective_player_mass * speed_into_box. Jolt then divides
        // by the body's mass internally, so heavier crates accelerate less
        // for the same impulse — bigger boxes are stiffer.
        glm::vec3 impulse = dir * (into_box * kPlayerMass);
        eng.physics_->apply_impulse_h(dp.jolt_handle, impulse);
    }
}

// Weapon spread (game/aim_spread.h): the cone's angle this frame from what the player is doing,
// the cooling of the burst, and the eased angle the crosshair draws (ui_hud.cpp).
// VIBE_LOG_SPREAD=1: writes the angle at every shot, and once, at the start, what the model
// gives for a few set bursts of the rifle.
void CombatSys::spread_tick(float dt) {
    static const bool kLog = std::getenv("VIBE_LOG_SPREAD") != nullptr;
    if (kLog && !eng.spread_->logged_demo) {
        eng.spread_->logged_demo = true;
        const game::SpreadDef& d = game::kRifleSpread;
        const float step = 1.0f / 240.0f, gap = 1.0f / kRifleRps;
        auto run = [&](const char* name, float aim, int shots, float pause, int shots2) {
            game::AimSpread m; game::SpreadInput in; in.aim = aim;
            char line[512]; int n = std::snprintf(line, sizeof(line), "[spread] rifle, %s:", name);
            auto burst = [&](int count) {
                for (int i = 0; i < count; ++i) {
                    n += std::snprintf(line + n, sizeof(line) - size_t(n), " %.2f", double(m.angle_deg(d, in)));
                    m.on_shot(d);
                    for (float t = 0.0f; t < gap; t += step) m.tick(d, step, 0.0f);
                }
            };
            burst(shots);
            for (float t = 0.0f; t < pause; t += step) m.tick(d, step, 0.0f);
            n += std::snprintf(line + n, sizeof(line) - size_t(n), " | %.2f s rest |", double(pause));
            burst(shots2);
            log::infof("%s  (degrees at each shot)", line);
        };
        run("from the hip, 14 held, rest, 3", 0.0f, 14, 0.30f, 3);
        run("aimed, 14 held, rest, 3", 1.0f, 14, 0.30f, 3);
        run("aimed, bursts of 3", 1.0f, 3, 0.25f, 3);
    }
    const game::SpreadDef& d = eng.weapon_ == 2 ? game::kRifleSpread : game::kLaserSpread;
    game::SpreadInput in;
    in.aim = glm::smoothstep(0.0f, 1.0f, eng.aim_zoom_);                 // (the same easing as the zoom of the view)
    in.move = glm::length(glm::vec2(eng.player_.velocity.x, eng.player_.velocity.z)) / game::kPlayerMove.max_walk_speed;
    in.airborne = !eng.player_.on_ground && !eng.fly_mode_ && !eng.player_swimming_ && eng.jeep_ride_ < 0;
    in.crouch = eng.player_.crouch_factor;
    eng.spread_->now_deg = eng.weapon_ == 4 ? glm::degrees(std::atan(rook::cone)) : eng.spread_->model.angle_deg(d, in);
    // No gun in the hand (the tablet, the lamp, the editor): the crosshair is closed.
    const bool gun = eng.state_ == State::Playing && eng.gun_in_hand() && !eng.terrain_edit_mode_ && eng.game_.weapons_enabled;
    eng.spread_->model.tick(d, std::clamp(dt, 0.0f, 0.1f), gun ? eng.spread_->now_deg : 0.0f);

    tick_rifle_sounds(std::clamp(dt, 0.0f, 0.1f));
    // VIEW RECOIL (game/aim_spread.h ViewRecoil): the kick of the shots fired so far, given to the
    // view; what the player turned since last frame is theirs (pulled against the climb, it is no
    // longer owed). VIBE_NO_RECOIL=1: none. VIBE_LOG_RECOIL=1: the view's climb every 4 frames
    // while it moves.
    {
        static const bool kOff = std::getenv("VIBE_NO_RECOIL") != nullptr;
        static const bool kLogR = std::getenv("VIBE_LOG_RECOIL") != nullptr;
        AimSpreadState& S = *eng.spread_;
        if (!S.have_last) { S.last_pitch = eng.player_.pitch; S.last_yaw = eng.player_.yaw; S.have_last = true; }
        const float user_p = glm::degrees(eng.player_.pitch - S.last_pitch), user_y = glm::degrees(eng.player_.yaw - S.last_yaw);
        if (!kOff && dt > 0.0f && eng.state_ == State::Playing) {
            const game::RecoilDef& rd = S.recoil_rifle ? game::kRifleRecoil : game::kLaserRecoil;
            float add_p = 0.0f, add_y = 0.0f;
            // (yaw: + turns right in the recoil's terms and in the view's)
            S.recoil.tick(rd, std::clamp(dt, 0.0f, 0.1f), user_p, user_y, add_p, add_y);
            constexpr float kPitchCap = kHalfPi - 0.01f;
            eng.player_.pitch = glm::clamp(eng.player_.pitch + glm::radians(add_p), -kPitchCap, kPitchCap);
            eng.player_.yaw += glm::radians(add_y);
            if (kLogR && (std::abs(add_p) > 1e-3f || std::abs(add_y) > 1e-3f) && (eng.frame_number_ % 4) == 0)
                log::infof("[recoil] owed %.2f deg up, %.2f deg right (shot %d of the burst); this frame %+.3f / %+.3f; the player turned %+.3f / %+.3f",
                           double(S.recoil.owe_pitch), double(S.recoil.owe_yaw), int(S.recoil.shots), double(add_p), double(add_y), double(user_p), double(user_y));
        }
        S.last_pitch = eng.player_.pitch; S.last_yaw = eng.player_.yaw;
    }
}

glm::vec3 CombatSys::spread_shot_dir(glm::vec3 forward, bool rifle) {
    const game::SpreadDef& d = rifle ? game::kRifleSpread : game::kLaserSpread;
    const float deg = eng.spread_->now_deg;
    const float u = frand(eng.spawn_rng_state_), v = frand(eng.spawn_rng_state_);
    // ON SOMEBODY NEAR BY THE SHOT GOES WHERE THE CROSSHAIR IS (2026-12-24): the cone, wider than a head at 10 m from the hip, grows
    // from nothing at 30 m to its whole width at 60 (game/aim_spread.h on_person).
    glm::vec3 aim = glm::normalize(forward), who;
    float cone = deg;
    if (const glm::vec3 eye = eng.player_.eye_position(); eng.sys<InjurySys>().person_aim(eye, aim, 60.0f, 0.03f, who)) {
        const float far_off = glm::distance(eye, who);
        if (far_off > 0.3f) { cone *= game::AimSpread::on_person(far_off); aim = (who - eye) / far_off; }
    }
    const glm::vec3 dir = game::AimSpread::perturb(aim, cone, u, v);
    eng.spread_->model.on_shot(d);
    // (and the view kicks: ViewRecoil, given out over the next frames by spread_tick)
    {
        const float aim = glm::smoothstep(0.0f, 1.0f, eng.aim_zoom_);
        eng.spread_->recoil_rifle = rifle;
        eng.spread_->recoil.on_shot(rifle ? game::kRifleRecoil : game::kLaserRecoil, frand(eng.spawn_rng_state_), aim, eng.player_.crouch_factor);
    }
    static const bool kLog = std::getenv("VIBE_LOG_SPREAD") != nullptr;
    if (kLog) log::infof("[spread] shot %s: cone %.2f deg, off by %.2f deg, heat %.1f", rifle ? "rifle" : "laser", double(deg),
                         double(glm::degrees(std::acos(std::clamp(glm::dot(dir, glm::normalize(forward)), -1.0f, 1.0f)))),
                         double(eng.spread_->model.heat));
    return dir;
}

// The laser's reach, and the steps its way is tested in (each step: people, cars' glass, aircraft, the voxel
// tower, water, trees, the road's rails, the ground beyond the physics - nearest first within a step).
static constexpr float kLaserRange = 600.0f, kHitscanStep = 20.0f;

void CombatSys::fire_projectile(glm::vec3 origin, glm::vec3 direction, bool rifle, bool shotgun) {
    eng.sys<SectorsSys>().event(sector_logic::On::Shot, origin);
    if (!eng.physics_) return;
    glm::vec3 dir = glm::normalize(direction);

    eng.sys<SharksSys>().wildlife_noise(origin, 170.0f);      // (people/wildlife.cpp: a shot sends the deer and the crows off)
    const glm::vec3 spawn = origin + dir*.5f;

    // A rifle bullet flies faster than a laser bolt (and is drawn shorter, below).
    float speed = std::max(10.0f, eng.game_.bullet_speed) * (rifle ? kRifleSpeedScale : 1.0f);
    // THE LASER IS A STRAIGHT RAY (2026-12-01, the owner: "the laser goes in a parabola"). It was a body of the
    // physics like the rifle's bullet: it fell under the world's 25 m/s2 (6 m over 100 m at the default
    // speed), carried the shooter's own velocity, and its trail was bent from the barrel onto the flight line
    // over the first 12 m. Now it has no body: its way is the aim line itself (eye -> crosshair), tested at
    // the next update in steps against everything a bolt is tested against, and its beam is one straight
    // segment from the muzzle to where it stopped. The rifle keeps its ballistics. VIBE_LASER_BOLT=1: the old bolt.
    static const bool old_bolt = std::getenv("VIBE_LASER_BOLT") != nullptr;
    const bool hitscan = !rifle && !old_bolt;
    // The rifle body doubles as a long tracer. The pellets are compact,
    // especially near a wall where a long body can start on the far side.
    const float radius = shotgun ? .009f : kProjectileRad;
    const float half_length = shotgun ? .014f : kProjectileHalf;
    const float mass = std::max(0.1f,eng.game_.bullet_mass) * (shotgun ? .18f : 1.f);
    // THE CROWD (npc/crowd.h): a shot is heard by the people round - the host's world decides (a replica ignores it)
    const bool range = eng.sys<SectorsSys>().on_range(origin);      // (a shot from a range's firing line is what people there came for)
    if (!range) { solstice::room().frighten(origin); eng.sys<PartySys>().party_frighten(origin); }
    cpuprof::Lap shot_lap;
    if (eng.npc_ && !range) eng.npc_->threat(npc::Threat{ origin, rifle ? npc::crowd::kShotDb : npc::crowd::kShotDb - 12.0f, npc::ThreatKind::Shot });
    if (!wanted_npc_firing() && !range) eng.sys<CustodySys>().security_report(2, origin, rifle ? 0.45f : 0.35f, 0.0f);      // (shots fired: the security centre - security_world.cpp; not an armed NPC's own: wanted_world.cpp)
    CPU_LAP(shot_lap, "+shot-report");
    if (!wanted_npc_firing()) eng.sys<NpcsSys>().shot_past(origin, dir);      // (close past an officer's head: he ducks)
    if (!eng.mp_->remote_shot) eng.sys<CustodySys>().wanted_shot(eng.net_ ? eng.net_->id() : 0u, origin, direction);      // (WANTED: this machine's player fired - a client's shots come to the host as Fire events: multiplayer.cpp)

    CPU_LAP(shot_lap, "+shot-wanted");
    eng.sys<MultiplayerSys>().mp_on_local_fire(origin, direction, rifle);   // multiplayer: tell the others (no-op for a replayed remote shot)
    if (!eng.mp_->remote_shot) {                // (a remote shot: their avatar kicks, the sound comes from there)
        ++eng.body_shot_seq_;                  // the body's recoil; replicated, so others see it too
        if (shotgun) {
            // One impulse for both barrels. Recover with the long-gun spring.
            auto kick = game::kRifleRecoil;
            kick.pitch_per_shot = 2.35f;
            kick.first_scale = 1.f;
            kick.yaw_per_shot = .36f;
            eng.spread_->recoil_rifle = true;
            eng.spread_->recoil.on_shot(kick,frand(eng.spawn_rng_state_),glm::smoothstep(0.f,1.f,eng.aim_zoom_),eng.player_.crouch_factor);
        }
        eng.body_reload_left_ = 0.0f;          // firing ends a reload at once: it never holds a shot back
        eng.muzzle_flash_timer_ = kMuzzleFlashDuration;
        eng.recoil_timer_       = kRecoilDuration;
    }
    if (eng.audio_ && !eng.mp_->remote_shot) {
        // Shot is "local" — happens at the camera, mostly bypasses 3D
        // attenuation. Light pitch jitter so rapid fire doesn't sound
        // mechanical.
        if (shotgun) eng.audio_->play_local(ClipID::RookBlast,.91f,.025f,.022f);
        else if (rifle) play_rifle_shot(origin, true, eng.weapon_ == 3);            // (the close layer, dry: player/gun_audio.cpp)
        else       eng.audio_->play_local(ClipID::Laser, 0.7f, 0.05f, 0.06f);
    }

    Projectile p{};
    p.radius = radius;
    // The faster the gun fires, the shorter each bolt: at a high rate long
    // bolts ran together into one continuous beam. Full length up to 6
    // shots a second, down to a quarter at 24 and above (the look only -
    // the physics body keeps its size).
    p.half_length = shotgun ? half_length : rifle ? kProjectileHalf * 0.22f
                          : kProjectileHalf * std::clamp(6.0f / std::max(eng.game_.fire_rate_rps, 0.1f), 0.25f, 1.0f);
    p.ttl = kProjectileTtl;
    p.initial_speed = speed;
    p.initial_dir = dir;
    p.spawn_origin = spawn;    // actual muzzle, not eye — for accurate carve falloff
    // Laser beam look — bluish-red glowing core (magenta-violet).
    // .rgb is the surface colour you'd see if bloom were off; emissive
    // is HDR-bright (well above the 1.0 bloom threshold), so the bullet
    // reads as a thick glowing line surrounded by a bloom halo. The
    // long thin cylinder geometry (kProjectileHalf = 0.90 m → 1.8 m
    // total) doubles as motion-blur trail — moving so fast there's no
    // per-pixel jitter to blur, the persistent length itself IS the
    // trail.
    p.color    = glm::vec4(1.0f, 0.20f, 0.55f, 1.0f);  // red-magenta core
    p.emissive = glm::vec3(2.20f, 0.30f, 1.80f);        // HDR bloom feed
    if (rifle) {                                        // a rifle bullet: a short warm tracer
        p.color    = glm::vec4(1.0f, 0.78f, 0.35f, 1.0f);
        p.emissive = glm::vec3(2.40f, 1.50f, 0.45f);
    }
    // Tracer tail starts at the BARREL tip, not the eye: camera-space
    // (0.18, -0.18, -0.72) — the same anchor the muzzle flash uses —
    // mapped to world via the camera basis. The first trail segment then
    // converges from the barrel onto the centerline flight path.
    {
        glm::vec3 w_up(0.0f, 1.0f, 0.0f);
        glm::vec3 right = (std::abs(dir.y) < 0.99f)
                              ? glm::normalize(glm::cross(dir, w_up))
                              : glm::vec3(1.0f, 0.0f, 0.0f);
        glm::vec3 up = glm::cross(right, dir);
        // ... of the weapon as it is held: at the ready it is lower than when aimed, and somebody
        // else's is in their shoulder. (Same frame the weapon is drawn in: view x offset.)
        const glm::vec3 tip = shotgun ? rook::muzzle : (eng.mp_->remote_shot ? eng.mp_->remote_pistol : eng.weapon_ == 3) ? eng.pistol_muzzle_ : eng.held_muzzle(rifle);
        glm::vec3 m = tip;                // (the top barrel's tip: props.cpp)
        const glm::mat4* wo = eng.shot_weapon_offset_ ? eng.shot_weapon_offset_
                            : (!eng.mp_->remote_shot && eng.body_animator_ && eng.game_.player_body ? &eng.body_fire_offset_ : nullptr);
        if (wo) m = glm::vec3(*wo * glm::vec4(m, 1.0f));
        glm::vec3 barrel = origin + right * m.x + up * m.y - dir * m.z;
        // THE DRAWN MUZZLE (2026-12-01, the owner: "the laser starts too close to the camera"): the player's own
        // shot starts where the gun is drawn - in first person the view x the weapon's offset as draw_viewmodel
        // places it (the camera as last drawn x body_weapon_offset_), in third person the gun in the
        // body's hands (tps.cpp: the avatar's view x its fire offset). The basis above was built from the shot's direction
        // round the EYE: in third person that is the head, not the hands, and the gun's sway was not in it.
        // (a film's or a story's camera elsewhere: his gun is where he stands, not before that lens - its flash hung in the picture)
        const bool away = glm::distance(glm::vec3(eng.current_frame_view_.inv_view[3]), eng.player_.eye_position()) > 3.0f;
        if (!eng.mp_->remote_shot && !eng.shot_weapon_offset_) {
            const glm::vec4 mv(tip, 1.0f);
            if (eng.tps_ && eng.tps_->on && eng.tps_->body_ok) barrel = glm::vec3(eng.tps_->av.view_inv * eng.tps_->av.fire_offset * mv);
            // (first person: the camera as last drawn - player_.view_matrix() is the eye of the physics step, not the camera
            //  with its smoothing and bob: the beam started half a metre below the gun on the screen)
            else if (!away) barrel = glm::vec3(eng.current_frame_view_.inv_view * ((eng.body_animator_ && eng.game_.player_body) ? eng.body_weapon_offset_ : glm::mat4(1.0f)) * mv);
            if (static const bool lg = std::getenv("VIBE_LOG_BOLT") != nullptr; lg) {
                // (where the beam starts and where the gun was last drawn, on the last frame's screen: x, y -1..1, and depth)
                const glm::mat4& V = eng.current_frame_view_.view;
                auto scr = [&](glm::vec3 w) { const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(w, 1.0f); const glm::vec3 v(V * glm::vec4(w, 1.0f)); return glm::vec4(c.x / c.w, -c.y / c.w, -v.z, glm::length(v)); };
                const glm::vec3 drawn = (eng.tps_ && eng.tps_->on && eng.tps_->body_ok) ? glm::vec3(eng.tps_->av.view_inv * eng.tps_->av.weapon_offset * mv)
                                                                         : glm::vec3(eng.current_frame_view_.inv_view * ((eng.body_animator_ && eng.game_.player_body) ? eng.body_weapon_offset_ : glm::mat4(1.0f)) * mv);
                const glm::vec4 a = scr(barrel), b = scr(drawn);
                log::infof("[laser] muzzle: the beam's start on screen (%.2f, %.2f) %.2f m ahead; the gun as last drawn (%.2f, %.2f) %.2f m ahead; %s; player_body %d",
                           double(a.x), double(a.y), double(a.z), double(b.x), double(b.y), double(b.z), (eng.tps_ && eng.tps_->on && eng.tps_->body_ok) ? "third person" : "first person", int(eng.body_animator_ && eng.game_.player_body));
            }
        }
        p.trail_prev   = barrel + dir * 1.0f;      // (the beam is seen from a metre in front of the gun)
        p.trail_offset = barrel - spawn;
        p.beam_from    = barrel;                   // (the laser's beam: from the muzzle, fixed in the world; drawn coming up over its first 0.3 m)
        // GUNFIRE'S LOOK (gun_fx.cpp): this round's tracer strength; the flash, its light, the casing and the smoke at the
        // drawn muzzle - an armed NPC's flash is made by wanted_world.cpp at his own gun's tip (a pistol is not the rifle)
        gunfx::Gun g; uint32_t key = 0;
        gunfx_take_next(rifle, g, key);
        if (shotgun) g = gunfx::Gun::Shotgun;
        else if ((eng.mp_->remote_shot ? eng.mp_->remote_pistol : eng.weapon_ == 3)) g = gunfx::Gun::Pistol;
        p.tracer_k = rifle ? gunfx_tracer(g, key) : 1.0f;
        if (!wanted_npc_firing()) {
            const bool fp = !away && !eng.mp_->remote_shot && !eng.shot_weapon_offset_ && !(eng.tps_ && eng.tps_->on && eng.tps_->body_ok);
            const float fy = std::max(eng.sample_terrain_height(barrel.x, barrel.z), barrel.y - 1.8f);
            for (float dx : {-.015f,.015f}) {
                gunfx_shot(shotgun ? barrel+dx*right : barrel, dir, g, fp, eng.current_frame_view_.view,
                           eng.mp_->remote_shot ? glm::vec3(0.0f) : eng.player_.velocity, fy);
                if (!shotgun) break;
            }
            if (!eng.mp_->remote_shot && gunfx_on()) eng.view_shake_add(shotgun ? .185f : rifle ? 0.07f : 0.04f, -dir, "a shot");      // (a small kick of the view, by the camera_shake setting)
        }
    }
    p.remote = eng.mp_->remote_shot;
    p.rifle = rifle;
    p.pellet = shotgun;
    p.heavy_bullet = rifle && !shotgun && !(eng.mp_->remote_shot ? eng.mp_->remote_pistol : eng.weapon_ == 3);
    // Do the muzzle check separately for each pellet. A blocked round uses
    // the existing segment path so a closer panel, target or pane still wins.
    auto launch = [&](Projectile shot, glm::vec3 aim) {
        const auto start = eng.physics_->raycast_shot(origin,aim,.5f+half_length+radius);
        if (start.hit && start.distance < .001f) return;
        const bool blocked = bullet_mark::blocks_launch(start.hit,start.dynamic,start.normal);
        shot.initial_dir = aim;
        // (somebody in its way within 80 m: settled now, along the line itself - a body of the physics can meet the wall behind him
        //  and be back before it is looked at, and he walks on meanwhile)
        glm::vec3 who;
        const bool met = !hitscan && !blocked && !shotgun && !shot.remote && eng.sys<InjurySys>().person_aim(origin,aim,80.f,0.f,who);
        if (hitscan || blocked || met) {
            shot.hitscan = true;
            shot.spawn_origin = blocked ? origin : spawn;
            shot.prev_pos = shot.spawn_origin;
            shot.trail_prev = shot.beam_from;
            const auto rh = blocked ? start : eng.physics_->raycast_shot(spawn,aim,kLaserRange);
            shot.hs_end = rh.hit ? rh.distance : kLaserRange;
            shot.hs_stop = rh.hit ? 1 : 0;
            glm::vec3 ch, cn;
            JeepState* car = nullptr;
            if (eng.sys<CarCrashSys>().car_shot_find(shot.spawn_origin,shot.spawn_origin + aim*shot.hs_end,ch,cn,car,&shot.hs_panel)) {
                shot.hs_normal = cn;
                shot.hs_end = glm::distance(ch,shot.spawn_origin);
                shot.hs_stop = 2;
                shot.hs_car = car;
            }
            shot.ttl = 1.f;
        } else {
            shot.body_id = eng.physics_->add_dynamic_cylinder_ccd(spawn,radius,half_length,
                align_local_y_to_quat(aim),aim*(speed + std::max(0.f,glm::dot(eng.player_.velocity,aim))),mass);      // (his own walking does not carry it off the crosshair)
            if (!shot.body_id) return;
            shot.jolt_handle = eng.physics_->handle_of(shot.body_id);
        }
        eng.projectiles_.push_back(shot);
    };
    if (shotgun) {
        // (its reach is rook::reach_m, by the metre in update_projectiles. It was a time worked out from `speed`, which the physics caps at
        // 1000 m/s: 15 ms - a frame or less, so most pellets were gone before the first look at whom they met)
        p.ttl = std::min(p.ttl, .5f);
        const float phase = dir.x*137.f + dir.y*87.f;
        for (int i=1; i<rook::pellets; ++i) launch(p,rook::direction(dir,i,phase));
    }
    launch(p,dir);
}

void CombatSys::update_projectiles(float dt) {
    if (!eng.physics_) return;
    // Age tracer afterimages (runs even when no projectile is alive —
    // trails outlive their bullet by kTracerFade seconds).
    if (!eng.tracer_segs_.empty()) {
        for (auto& t : eng.tracer_segs_) t.age += dt;
        eng.tracer_segs_.erase(
            std::remove_if(eng.tracer_segs_.begin(), eng.tracer_segs_.end(),
                           [](const TracerSeg& t) {
                               return t.age >= (t.beam ? kBeamFade : kTracerFade);
                           }),
            eng.tracer_segs_.end());
    }
    // Per-spacejet AABB half-extents in WORLD space (model is centred,
    // base scale ≈ 6 m / max_side, per-flight scale jitter ±0.4). We
    // use 3.6 m on X (wing axis), 1.0 m on Y (fuselage thickness),
    // 3.6 m on Z (length) at base scale=1. Slightly generous so fast
    // bullets that pass through in 1 frame still register.
    auto spacejet_aabb = [&](const SpacejetFlight& f,
                              glm::vec3& mn, glm::vec3& mx) {
        const float s = eng.spacejet_->base_scale * f.scale;
        // Half-extents bumped (was 3.6 / 1.0 / 3.6 m) so the hit box
        // generously surrounds the visible plane silhouette — the
        // user could see clean misses on what looked like solid hits.
        glm::vec3 he = glm::vec3(5.5f, 2.0f, 5.5f) * s;
        mn = f.pos - he;
        mx = f.pos + he;
    };
    for (auto it = eng.projectiles_.begin(); it != eng.projectiles_.end(); ) {
        it->ttl -= dt;
        bool drop = it->ttl <= 0.0f || (it->pellet && !it->hitscan && !std::isnan(it->prev_pos.x) && glm::distance(it->prev_pos, it->spawn_origin) > rook::reach_m);
        bool was_impact = false;
        bool was_voxel_hit = false;
        bool was_water_hit = false;
        bool ground_hit = false;             // stopped by the analytic ground (no physics there)
        glm::vec3 ground_n(0.0f, 1.0f, 0.0f);
        glm::vec3 hit_pos(0.0f), person_at(NAN);
        bool was_car_hit = false;
        bool target_hit = false;
        glm::vec3 target_normal{}, shelter_normal{};
        const float hole_scale = it->radius < .012f ? .54f : it->heavy_bullet ? 1.f : .8f;
        impact_sparks::Mat hit_mat = impact_sparks::Mat::Stone;      // what was struck, for its sparks (steel: set where a steel thing stopped it)
        glm::vec3 hs_at = it->prev_pos;      // a laser shot: how far its way was tested

        // (a laser shot: its whole way now, step by step - a bolt: this step)
        for (int hs_pass = 0; !drop && hs_pass < (it->hitscan ? 1000 : 1); ++hs_pass) {
            glm::mat4 m;
            bool hs_last = false;
            if (it->hitscan) {
                const float done = glm::distance(it->prev_pos, it->spawn_origin);
                hs_last = done + kHitscanStep >= it->hs_end;
                hs_at = it->spawn_origin + it->initial_dir * std::min(done + kHitscanStep, it->hs_end);
                m = glm::translate(glm::mat4(1.0f), hs_at);
            }
            if (!it->hitscan && !eng.physics_->get_body_world_matrix_h(it->jolt_handle, m)) {
                drop = true;
            } else if (m[3].y < -100.0f) {
                drop = true;     // fell out of the world
            } else {
                // Spacejet hit detection — swept segment-vs-AABB
                // against each active (non-destroying) flight. At
                // 220 m/s bullet + up to 130 m/s jet closure, the
                // bullet can travel ~5.8 m per frame at 60 fps —
                // larger than the wing-axis half-extent. A pure
                // point-in-AABB test misses ("tunnels through") on
                // those frames. The slab method below catches any
                // segment that crosses the AABB even partially.
                glm::vec3 bp = glm::vec3(m[3]);
                glm::vec3 b_prev = bp;       // default: no swept test on first frame
                if (!std::isnan(it->prev_pos.x)) b_prev = it->prev_pos;
                // The physics layer deliberately ignores traffic. Limit all the swept
                // tests to the first panel. A clear window still lets a round through.
                JeepState* panel_car = nullptr;
                glm::vec3 panel_hit{}, panel_normal{};
                size_t panel = SIZE_MAX;
                if (!it->hitscan) {
                    const auto from = std::isnan(it->prev_pos.x) ? it->spawn_origin - it->initial_dir*.5f : b_prev;
                    // CCD can stop the long tracer by its tip before its centre
                    // crosses the bodywork. Sweep up to that tip, including the
                    // first half metre from the eye. Pellets use compact bodies.
                    const float tip = it->radius < .012f ? .014f : kProjectileHalf;
                    const glm::vec3 travel = it->last_vel;
                    // Include the contact skin and the gap between the collision hull and paint.
                    const glm::vec3 front = bp + (tip + .12f)*(glm::dot(travel,travel) > 1.f ? glm::normalize(travel) : it->initial_dir);
                    if (eng.sys<CarCrashSys>().car_shot_find(from, front, panel_hit, panel_normal, panel_car, &panel)) {
                        const glm::vec3 leg = panel_hit-from;
                        const float length = glm::length(leg);
                        const bool blocked = length > .01f && eng.physics_->raycast_shot(from,leg/length,length-.01f).hit;
                        if (blocked) panel_car = nullptr;
                        else bp = panel_hit;
                    }
                }
                // Clip this step to the moving target before testing people and
                // scenery. Only commit the damage if nothing nearer takes the hit.
                gallery_targets::Hit target;
                auto& range=gallery_targets::session();
                if (range.active) {
                    if (const auto* place=places::home().find("gallery"); place && place->has_at) {
                        const auto from=std::isnan(it->prev_pos.x) ? it->spawn_origin-it->initial_dir*.5f : b_prev;
                        const float tip=it->hitscan || panel_car ? 0.f : it->radius<.012f ? .014f : kProjectileHalf;
                        const auto segment=bp-from+tip*it->initial_dir;
                        target=range.trace(from-place->at,segment,1.f);
                        if (target.id>=0) {
                            const float len=glm::length(segment);
                            if (target.t*len>.01f && eng.physics_->raycast_shot(from,segment/len,target.t*len-.01f).hit)
                                target.id=-1;
                            else bp=from+target.t*segment;
                        }
                    }
                }
                // (a target of a place's rules: engine/sector_logic.h - the shot ends there, and the place is told)
                bool rule_target = false;
                if (!it->remote && target.id < 0 && eng.sys<SectorsSys>().heard(sector_logic::On::Hit)) {
                    const auto from = std::isnan(it->prev_pos.x) ? it->spawn_origin - it->initial_dir * .5f : b_prev;
                    if (glm::vec3 q; eng.sys<SectorsSys>().shot_target(from, bp + .05f * it->initial_dir, q)) {
                        const float len = glm::length(q - from);
                        if (len < .01f || !eng.physics_->raycast_shot(from, (q - from) / len, len - .01f).hit) { bp = q; rule_target = true; }
                    }
                }
                // Include the first half metre from the eye. A fast round can
                // already be beyond the shelter on its first physics sample.
                const auto shot_from=std::isnan(it->prev_pos.x) ? it->spawn_origin-it->initial_dir*.5f : b_prev;
                roadside::stops::Hit shelter;
                eng.sys<RoadFurnitureSys>().shelter_trace(shot_from,bp-shot_from,shelter);
                if (shelter.id) bp=shot_from+(bp-shot_from)*shelter.t;
                // somebody else's bullet going past the listener: the crack or the whiz (gun_audio.cpp)
                if (it->rifle && it->remote && !it->hitscan) { bullet_passby(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp, it->spawn_origin); gunfx_near_miss(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp); }      // (and a faint streak past the head: gun_fx.cpp)
                // Multiplayer: did this bolt of ours pass through another player?
                if (eng.net_ && !it->remote) {
                    glm::vec3 mp_hit;
                    if (eng.sys<MultiplayerSys>().mp_bolt_hits(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp, mp_hit)) {
                        spawn_hit_particles(mp_hit, -it->initial_dir, it->initial_dir);
                        drop = true;
                    }
                }
                // The station's people (npc_world.cpp).
                if (!drop && !it->remote) {
                    glm::vec3 np_hit;
                    if (eng.sys<InjurySys>().npc_bolt_hits(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp, np_hit,
                                      it->heavy_bullet && glm::distance(bp,it->spawn_origin) < 70.f, it->pellet && glm::distance(bp,it->spawn_origin) < gore::kBlastReach)) { drop = true; person_at = np_hit; }
                }
                // A shark in the sea (sharks.cpp).
                if (!drop && !it->remote) {
                    glm::vec3 sh_hit;
                    if (eng.sys<SharksSys>().shark_bolt_hits(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp, sh_hit)) drop = true;
                }
                // Somebody who fell already (ragdoll.cpp): a knock, not the bolt's own weight.
                if (!drop) {
                    glm::vec3 c_hit;
                    if (eng.sys<InjurySys>().corpse_bolt_hits(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, bp, c_hit,
                                         it->heavy_bullet && glm::distance(bp,it->spawn_origin) < 70.f, it->pellet && glm::distance(bp,it->spawn_origin) < gore::kBlastReach)) drop = true;
                }
                // Glass (glass.cpp): the bolt leaves its mark on the pane it went through and
                // flies on. (A bolt that was stopped this step stands a bolt's half length and
                // a wall's thickness short of what stopped it - glass set in a wall, or glass
                // far off that still has its physics box: its way is taken that much further.)
                if (!drop) {
                    glm::vec3 to = bp;
                    if (it->hitscan) { if (!it->rifle && !shelter.id && hs_last && it->hs_stop == 1) to = bp + it->initial_dir * 1.3f; }
                    else if (!shelter.id) {
                    const glm::vec3 gv = eng.physics_->get_linear_velocity_h(it->jolt_handle);
                    const float gs = glm::length(gv);
                    if (!panel_car && (gs < 30.0f || glm::dot(gv / std::max(gs, 1e-3f), it->initial_dir) < 0.906f)) to = bp + it->initial_dir * 1.3f;
                    }
                    eng.glass_ray(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, to, it->initial_dir, 1.0f);
                    eng.sys<CarCrashSys>().car_glass_ray(std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos, to, it->initial_dir);      // (the cars' windows: car_damage.cpp)
                }
                // Pre-compute segment midpoint + half-length for the
                // cheap sphere-vs-sphere distance gate below.
                const glm::vec3 seg_mid = 0.5f * (bp + b_prev);
                const float     seg_half_len = 0.5f * glm::length(bp - b_prev);
                for (auto& f : eng.spacejet_->flights) {
                    if (f.dead || f.destroying || f.hp <= 0) continue;
                    glm::vec3 mn, mx;
                    spacejet_aabb(f, mn, mx);
                    // Distance pre-reject: skip the 6-plane slab math if
                    // the segment's bounding sphere can't reach the jet's
                    // bounding sphere. ~80 % of jets are well outside the
                    // bullet's segment each frame; the slab math was the
                    // hot inner loop for those.
                    const glm::vec3 aabb_center = 0.5f * (mn + mx);
                    const glm::vec3 aabb_extent = 0.5f * (mx - mn);
                    const float aabb_max_ext =
                        std::max({aabb_extent.x, aabb_extent.y, aabb_extent.z});
                    if (glm::distance(seg_mid, aabb_center) >
                        aabb_max_ext + seg_half_len) continue;
                    // Slab method: clip the segment b_prev->bp against
                    // each axis-aligned plane pair, tracking the
                    // tightest entry/exit t. Overlap exists iff
                    // t_enter <= t_exit AND the range intersects
                    // [0, 1]. Degenerate axes (seg parallel to plane)
                    // pass if the bullet's coordinate sits inside the
                    // slab, fail otherwise.
                    glm::vec3 seg = bp - b_prev;
                    float t_enter = 0.0f, t_exit = 1.0f;
                    bool  hit_aabb = true;
                    for (int ax = 0; ax < 3 && hit_aabb; ++ax) {
                        float s = seg[ax];
                        if (std::abs(s) < 1e-6f) {
                            if (b_prev[ax] < mn[ax] || b_prev[ax] > mx[ax])
                                hit_aabb = false;
                        } else {
                            float inv = 1.0f / s;
                            float t1 = (mn[ax] - b_prev[ax]) * inv;
                            float t2 = (mx[ax] - b_prev[ax]) * inv;
                            if (t1 > t2) std::swap(t1, t2);
                            if (t1 > t_enter) t_enter = t1;
                            if (t2 < t_exit)  t_exit  = t2;
                            if (t_enter > t_exit) hit_aabb = false;
                        }
                    }
                    if (hit_aabb) {
                        // Register hit on this plane, terminate bullet.
                        f.hp           -= 1;
                        f.hit_flash_t   = 0.20f;
                        eng.mp_->hitmark     = 0.25f;      // (the hit marker: multiplayer.cpp, mp_hud)
                        drop            = true;
                        was_impact      = true;
                        hit_pos         = bp;
                        // Top-center HUD damage indicator: snapshot
                        // this plane's hp + reset the fade timer. The
                        // 3 s window lets the player register the hit
                        // and watch the next bullet land before the
                        // bar fades.
                        eng.last_target_plane_hp_     = f.hp;
                        eng.last_target_plane_hp_max_ = 3;
                        eng.last_target_hud_ttl_      = 3.0f;
                        hit_mat = impact_sparks::Mat::Metal;
                        if (f.hp <= 0) {
                            // BIG explosion: 6-cone sphere coverage (was
                            // 4) for a denser spray, plus a fullscreen
                            // kill flash + louder/deeper audio.
                            f.destroying = true;
                            f.destroy_t  = 0.0f;
                            // Mid-air fireball; the wreck then crashes and
                            // explodes again on the ground (tick_spacejet).
                            eng.sys<SmokeSys>().spawn_explosion(f.pos, 0.55f, false);
                            glm::vec3 dirs[6] = {
                                glm::vec3( 1, 0, 0),
                                glm::vec3(-1, 0, 0),
                                glm::vec3( 0, 1, 0),
                                glm::vec3( 0,-1, 0),
                                glm::vec3( 0, 0, 1),
                                glm::vec3( 0, 0,-1),
                            };
                            for (auto& d : dirs) {
                                spawn_hit_particles(f.pos, d, -d);
                            }
                            // Secondary inner burst from a slight Y
                            // offset — gives the fireball a "rising
                            // mushroom" silhouette as the sparks fan out.
                            spawn_hit_particles(f.pos + glm::vec3(0, 1.5f, 0),
                                                 glm::vec3(0, 1, 0),
                                                 glm::vec3(0,-1, 0));
                            // Screen flash — fullscreen white overlay
                            // that fades out over kKillFlashDuration.
                            // Brightness scales with distance so far
                            // kills don't blind, close kills white-out.
                            float dist = glm::length(f.pos - eng.player_.eye_position());
                            float close = glm::clamp(1.0f - dist / 500.0f, 0.15f, 1.0f);
                            eng.kill_flash_t_ = kKillFlashDuration * close;
                            // Boom: spawn_explosion above plays the
                            // distance-modelled explosion sound.
                        }
                        break;     // bullet is dead, no other planes
                    }
                }
                // Voxel-building destruction. Raycast the bullet's travel
                // segment (b_prev → bp) against the LIVE voxel grid — exact
                // and lag-free, independent of the debounced Jolt collision
                // body (which doesn't even collide with bullets, so a stale
                // pre-hole surface can't stop them short). On a solid hit we
                // carve at the contact point and kill the bullet. This is
                // why destruction is now consistent regardless of how many
                // holes already exist or how far away the shooter is.
                if (!drop && eng.voxel_->world) {
                    glm::vec3 seg = bp - b_prev;
                    float seglen = glm::length(seg);
                    if (seglen > 1e-4f) {
                        glm::vec3 vd = seg / seglen;
                        float vt = 0.0f; glm::vec3 vn(0.0f);
                        // Loop across every voxel shape (main tower + each
                        // falling chunk) and keep the nearest hit.
                        //
                        // For chunks (shape > 0), the body has rotated under
                        // Jolt, but VoxelWorld::raycast only knows about the
                        // shape's translation-only origin_world. We transform
                        // the WORLD ray into the chunk's LOCAL frame before
                        // calling raycast, then rotate the returned face
                        // normal back to world. Distance (`vt`) is invariant
                        // under rigid transforms — no fix-up needed there.
                        int   hit_shape = -1;
                        float best_t    = seglen + 0.5f;
                        glm::vec3 best_n(0.0f);
                        const auto& shapes_v = eng.voxel_->world->shapes();
                        for (int si = 0; si < (int)shapes_v.size(); ++si) {
                            glm::vec3 ro_q = b_prev;
                            glm::vec3 rd_q = vd;
                            glm::mat3 rot_world(1.0f);  // chunk-local→world rot
                            if (si > 0) {
                                // Find this shape's chunk entry + body pose.
                                const VoxelChunk* ch = nullptr;
                                for (const auto& c : eng.voxel_->chunks) {
                                    if (c.shape_index == si) { ch = &c; break; }
                                }
                                if (!ch) continue;
                                glm::mat4 body_world;
                                if (!eng.physics_->get_body_world_matrix_h(
                                        ch->jolt_handle, body_world))
                                    continue;
                                const auto& sh = shapes_v[si];
                                glm::vec3 half = 0.5f * glm::vec3(
                                    sh.dim_bricks[0],
                                    sh.dim_bricks[1],
                                    sh.dim_bricks[2]) * voxel::kBrickSize;
                                glm::mat4 chunk_world = body_world *
                                    glm::translate(glm::mat4(1.0f), -half);
                                glm::mat4 inv = glm::inverse(chunk_world);
                                glm::vec3 ro_local = glm::vec3(
                                    inv * glm::vec4(b_prev, 1.0f));
                                glm::vec3 rd_local = glm::vec3(
                                    inv * glm::vec4(vd, 0.0f));
                                // Place the ray as if the chunk sat at its
                                // recorded origin_world (translation-only),
                                // since VoxelWorld::raycast subtracts that
                                // off internally.
                                ro_q = sh.origin_world + ro_local;
                                rd_q = rd_local;
                                rot_world = glm::mat3(chunk_world);
                            }
                            float st = 0.0f; glm::vec3 sn(0.0f);
                            if (eng.voxel_->world->raycast(si, ro_q, rd_q,
                                                      best_t, st, sn)) {
                                if (st < best_t) {
                                    best_t = st;
                                    best_n = (si > 0) ? rot_world * sn : sn;
                                    hit_shape = si;
                                }
                            }
                        }
                        if (hit_shape >= 0) {
                            vt = best_t; vn = best_n;
                            glm::vec3 vhit = b_prev + vd * vt;
                            // Crater scales with shot distance + impact angle.
                            //   distance: full bite up close, fading to ~25%
                            //     by 90 m; beyond that it's too weak to breach
                            //     (just scorches the surface — "not even a hole").
                            //   angle: head-on (ray ⟂ surface) punches a round,
                            //     deeper hole; a grazing hit barely gouges.
                            float dist = glm::length(vhit - it->spawn_origin);
                            float dfac = glm::mix(1.0f, 0.25f,
                                glm::clamp((dist - 25.0f) / 65.0f, 0.0f, 1.0f));
                            float ndl  = glm::clamp(glm::dot(-vd, vn), 0.0f, 1.0f);
                            float afac = glm::mix(0.35f, 1.0f, ndl);
                            float radius = 0.8f * dfac * afac;
                            drop = true;
                            was_impact = true;
                            hit_pos = vhit;
                            if (radius >= 0.16f) {
                                // Head-on shots drive the crater centre deeper
                                // into the wall; grazing ones stay at the face.
                                float pen = glm::mix(0.05f, 0.45f, ndl);
                                glm::vec3 base = vhit + vd * pen;
                                // Grazing hits SCRAPE a gouge along the surface
                                // tangent (the direction the bullet was skidding)
                                // instead of a single round crater. The streak
                                // grows as the angle shallows; head-on = one hole.
                                glm::vec3 tang = vd - vn * glm::dot(vd, vn);
                                float tl = glm::length(tang);
                                float streak = (1.0f - ndl) * 2.0f;   // 0 head-on → ~2 m grazing
                                if (tl > 1e-3f && streak > radius) {
                                    glm::vec3 td = tang / tl;
                                    int n = glm::clamp(
                                        int(streak / (radius * 0.7f)) + 1, 2, 6);
                                    for (int g = 0; g < n; ++g) {
                                        float f = float(g) / float(n - 1);
                                        eng.sys<VoxelSys>().apply_voxel_carve(hit_shape,
                                                          base + td * (f * streak),
                                                          radius * 0.8f);
                                    }
                                } else {
                                    eng.sys<VoxelSys>().apply_voxel_carve(hit_shape, base, radius);
                                }
                                was_voxel_hit = true;   // suppress decal — hole is the mark
                            }
                            // else: too weak to breach → fall through so the
                            // drop block leaves a scorch decal instead.
                        }
                    }
                }
                // Water surface: the bullet's path this tick crosses the
                // water plane over open water -> splash, and the bullet is
                // spent (a rifle round tumbles to a stop within a metre).
                // (The surface as it is drawn - the sea's swell, the stream above the sea:
                //  water_surface_y at both ends of the step; it was the flat sea level, so the
                //  stream and the swell took no shots.)
                if (!drop && eng.rt_.water_enabled) {
                    const glm::vec3 a0 = std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos;
                    const float f0 = a0.y - eng.sys<WaterSys>().water_surface_y(a0.x, a0.z), f1 = bp.y - eng.sys<WaterSys>().water_surface_y(bp.x, bp.z);
                    if (f0 > 0.0f && f1 <= 0.0f) {
                        const float k = f0 / std::max(f0 - f1, 1e-5f);
                        const glm::vec3 wp = a0 + (bp - a0) * k;
                        if (eng.sys<WaterSys>().water_at(wp.x, wp.z)) {
                            drop = true; was_impact = true; was_water_hit = true;
                            hit_pos = wp;
                        }
                    }
                }
                // The trees beyond the home tile (veg_stream.cpp wv_cols_: the trunks near the
                // player) and what stands along the road (the guard rail, the street lamps'
                // poles: highway_furniture.cpp). The physics has the trunks only in the set
                // near the player and the road's objects not at all, and a bolt covers
                // metres a step: its way since the last step against each box, as for the
                // aircraft above. (VIBE_LOG_BOLT=1 says what stopped a bolt.)
                if (!drop) {
                    const auto from=shot_from;
                    const glm::vec3 seg = bp - from;
                    float t_best = 2.0f;
                    const char* what = nullptr;
                    auto seg_box = [](glm::vec3 a, glm::vec3 d, glm::vec3 mn, glm::vec3 mx) {
                        float t0 = 0.0f, t1 = 1.0f;
                        for (int ax = 0; ax < 3; ++ax) {
                            if (std::abs(d[ax]) < 1e-6f) { if (a[ax] < mn[ax] || a[ax] > mx[ax]) return 2.0f; continue; }
                            float u0 = (mn[ax] - a[ax]) / d[ax], u1 = (mx[ax] - a[ax]) / d[ax];
                            if (u0 > u1) std::swap(u0, u1);
                            t0 = std::max(t0, u0); t1 = std::min(t1, u1);
                            if (t0 > t1) return 2.0f;
                        }
                        return t0;
                    };
                    const float reach = glm::length(seg) + 2.0f;
                    for (const auto& c : eng.wv_cols_) {
                        if (std::abs(0.5f * (c.min.x + c.max.x) - bp.x) > reach || std::abs(0.5f * (c.min.z + c.max.z) - bp.z) > reach) continue;
                        const float t = seg_box(from, seg, c.min, c.max);
                        if (t < t_best) { t_best = t; what = "a tree beyond the home tile"; hit_mat = impact_sparks::Mat::Wood; }
                    }
                    static std::vector<PhysicsWorld::OrientedBox> road;
                    road.clear();
                    eng.sys<RoadFurnitureSys>().hw_rail_boxes(bp,reach+6.f,road,false); // shelters were tested against their meshes above
                    eng.sys<RoadFurnitureSys>().hw_pole_boxes(bp, reach + 6.0f, road);
                    for (const auto& o : road) {
                        // (into the box's own frame: turned by -yaw about the vertical)
                        const float cs = std::cos(o.yaw), sn = std::sin(o.yaw);
                        auto loc = [&](glm::vec3 w) { return glm::vec3(w.x * cs - w.z * sn, w.y, w.x * sn + w.z * cs); };
                        const float t = seg_box(loc(from - o.center), loc(seg), -o.half_extents, o.half_extents);
                        if (t < t_best) { t_best = t; what = "the road's rail or a lamp post"; hit_mat = impact_sparks::Mat::Metal; }
                    }
                    // (a sign, a post, a lamp - standing or broken loose - takes the shot: holes, swings, falls; roadside_break.cpp.
                    //  Its hole is its mark: no decal in the world behind it)
                    uint8_t m=uint8_t(impact_sparks::Mat::Metal);
                    if (eng.sys<RoadFurnitureSys>().rbreak_bolt(from,seg,t_best,&m,hole_scale,shelter)) {
                        if (shelter.id && t_best==1.f) shelter_normal=shelter.world_normal;
                        what=glm::dot(shelter_normal,shelter_normal)>.5f ? "a bus shelter" : "a roadside sign, post or lamp";
                        was_voxel_hit=true;
                        hit_mat=impact_sparks::Mat(m);
                    }
                    if (t_best <= 1.0f) {
                        drop = true; was_impact = true;
                        hit_pos = from + seg * t_best;
                        if (static const bool lg = std::getenv("VIBE_LOG_BOLT") != nullptr; lg)
                            log::infof("[bolt] stopped by %s at (%.1f, %.1f, %.1f)", what, double(hit_pos.x), double(hit_pos.y), double(hit_pos.z));
                    }
                }
                // THE GROUND WHERE THE PHYSICS HAS NONE (2026-11-27, the owner: "I cannot shoot
                // the road outside the fuel station"). Jolt's heightfield covers the home tile
                // only; beyond it - the highway's shelf, the station's terrace, the mountains, a
                // region's tile - a bolt flew through the ground. Its way since the last step is
                // tested against the ground as it is drawn: sample_terrain_height (the world's
                // formula with the highway's shelf and the regions' tiles), the paved pads and a
                // bridge's deck under it; stepped at <= 1 m and refined by halving.
                if (!drop && !eng.terrain_data_.heights.empty()) {
                    const glm::vec3 a0 = std::isnan(it->prev_pos.x) ? it->spawn_origin : it->prev_pos;
                    const float hx0 = eng.terrain_data_.origin_x + 1.0f, hz0 = eng.terrain_data_.origin_z + 1.0f;
                    const float hx1 = eng.terrain_data_.origin_x + eng.terrain_data_.dim * eng.terrain_data_.cell - 1.0f;
                    const float hz1 = eng.terrain_data_.origin_z + eng.terrain_data_.dim * eng.terrain_data_.cell - 1.0f;
                    const auto in_home = [&](glm::vec3 p) { return p.x > hx0 && p.x < hx1 && p.z > hz0 && p.z < hz1; };
                    if (!in_home(a0) || !in_home(bp)) {
                        const auto ground = [&](glm::vec3 p) {
                            if (in_home(p)) return -1e9f;                 // (Jolt's heightfield there)
                            float g = eng.sample_terrain_height(p.x, p.z);
                            for (const DrivePad& pd : eng.drive_pads_) {
                                if (p.x < pd.x0 || p.x > pd.x1 || p.z < pd.z0 || p.z > pd.z1) continue;
                                const float t = glm::clamp((p.x - pd.x0) / std::max(pd.x1 - pd.x0, 0.01f), 0.0f, 1.0f);
                                g = std::max(g, glm::mix(pd.h0, pd.h1, t));
                            }
                            // (a deck counts only from above: a bolt may pass under a bridge)
                            if (float dh = 0.0f; highway::deck(p.x, p.z, dh) && p.y > dh - 0.6f) g = std::max(g, dh);
                            return g;
                        };
                        const glm::vec3 sd = bp - a0;
                        const int n = std::clamp(int(std::ceil(glm::length(sd))), 1, 64);
                        float tp = 0.0f;
                        bool below0 = a0.y < ground(a0);
                        for (int k = 1; k <= n && !below0; ++k) {
                            const float tk = float(k) / float(n);
                            const glm::vec3 pk = a0 + sd * tk;
                            if (pk.y <= ground(pk)) {
                                float lo = tp, hi = tk;
                                for (int r = 0; r < 8; ++r) {
                                    const float tm = 0.5f * (lo + hi);
                                    const glm::vec3 pm = a0 + sd * tm;
                                    (pm.y <= ground(pm) ? hi : lo) = tm;
                                }
                                glm::vec3 hp = a0 + sd * hi;
                                hp.y = ground(hp);
                                const float e = 0.25f;
                                const glm::vec3 gn = glm::normalize(glm::vec3(ground(hp - glm::vec3(e, 0, 0)) - ground(hp + glm::vec3(e, 0, 0)), 2.0f * e,
                                                                              ground(hp - glm::vec3(0, 0, e)) - ground(hp + glm::vec3(0, 0, e))));
                                drop = true; was_impact = true;
                                hit_pos = hp;
                                ground_hit = true; ground_n = gn;
                                // (the water over it takes the shot first)
                                const float ws = eng.sys<WaterSys>().water_surface_y(hp.x, hp.z);
                                if (eng.rt_.water_enabled && hp.y < ws && a0.y > ws && eng.sys<WaterSys>().water_at(hp.x, hp.z) && sd.y < -1e-4f) {
                                    const float tw = (ws - a0.y) / sd.y;
                                    hit_pos = a0 + sd * tw; was_water_hit = true; ground_hit = false;
                                }
                                if (static const bool lg = std::getenv("VIBE_LOG_BOLT") != nullptr; lg)
                                    log::infof("[bolt] stopped by the ground (no physics there) at (%.1f, %.1f, %.1f)", double(hit_pos.x), double(hit_pos.y), double(hit_pos.z));
                                break;
                            }
                            tp = tk;
                        }
                    }
                }
                // Impact detection (terrain / castle / crates). Skipped when
                // a spacejet or voxel hit already claimed the bullet. After
                // Jolt's step the bullet's velocity tells us what happened:
                // any noticeable direction change or a big slowdown = impact.
                // Only a near-grazing deflection (≤ ~25°) lets it ricochet.
                // (A laser shot: at the end of its way - what the physics' ray or a car stopped it on, or its range.)
                if (!drop && target.id>=0) {
                    drop=was_impact=target_hit=true;
                    hit_pos=bp;
                    target_normal=target.normal;
                    auto& struck=range.panels[target.id];
                    struck.strike(target,hole_scale);
                    if (!it->remote && eng.sys<SectorsSys>().heard(sector_logic::On::Hit)) eng.sys<SectorsSys>().shot_struck(hit_pos, glm::distance(hit_pos, it->spawn_origin));      // (what it is worth: gallery.logic)
                    hit_mat=gallery_targets::steel(target.id) ? impact_sparks::Mat::Metal : impact_sparks::Mat::Wood;
                    if (static const bool lg=std::getenv("VIBE_LOG_BOLT")!=nullptr; lg)
                        log::infof("[gallery] target %d at %.3f %.3f %.3f, %zu marks, fixings lost %u",
                                   target.id,double(hit_pos.x),double(hit_pos.y),double(hit_pos.z),struck.marks.size(),struck.broken);
                } else if (!drop && rule_target) {
                    drop = was_impact = true;
                    hit_pos = bp;
                    eng.sys<SectorsSys>().shot_hit(glm::distance(bp, it->spawn_origin));
                } else if (!drop && panel_car) {
                    drop = true;
                    was_impact = was_car_hit = true;
                    hit_pos = panel_hit;
                    eng.sys<CarCrashSys>().car_shot_apply(*panel_car, hit_pos, it->initial_dir, !it->remote, panel, panel_normal, hole_scale);
                } else if (!drop && it->hitscan) {
                    if (hs_last) {
                        drop = true;
                        if (it->hs_stop) { was_impact = true; hit_pos = bp; }
                        if (it->hs_stop == 2 && it->hs_car) {
                            was_car_hit = true;
                            eng.sys<CarCrashSys>().car_shot_apply(*static_cast<JeepState*>(it->hs_car), bp, it->initial_dir, !it->remote, it->hs_panel, it->hs_normal, hole_scale);
                        }
                    }
                } else if (!drop) {
                    glm::vec3 v = eng.physics_->get_linear_velocity_h(it->jolt_handle);
                    float speed = glm::length(v);
                    // (half its own launch speed at most: the bolt-speed slider goes down to 20 m/s, and a
                    //  bolt slower than 30 counted as an impact on its first tick, in mid-air)
                    float min_speed = std::min(30.0f, 0.5f * it->initial_speed);
                    bool dir_change = false;
                    if (speed > 0.5f) {
                        // NO BOUNCING ROUNDS (2026-12-13, the owner: "the bouncing of bullets not very realistic"): a turn of more
                        // than 4 degrees since the last update is a strike - the round stops there (a grazing strike on something
                        // hard throws a short ricochet streak instead: gun_fx.cpp gunfx_impact). Before: only a turn of 25 degrees
                        // from the muzzle's line, so a round met at a shallower angle bounced on off the physics like a ball.
                        // VIBE_GUNFX_OLD=1: as it was.
                        const bool old = !gunfx_on();
                        const float l2 = glm::dot(it->last_vel, it->last_vel);
                        const glm::vec3 ref = !old && l2 > 1.0f ? it->last_vel / std::sqrt(l2) : it->initial_dir;
                        float align = glm::dot(v / speed, ref);
                        if (align < (old ? 0.906f : 0.9976f)) dir_change = true;  // cos(25°) / cos(4°)
                    }
                    it->last_vel = v;
                    if (dir_change || speed < min_speed) {
                        drop = true;
                        was_impact = true;
                        // Snap the impact point to the aim ray. The bullet
                        // is a 4 cm-radius cylinder; at angled hits the
                        // cylinder's SIDE contacts the wall first, so the
                        // body's centre sits up to kProjectileRad off the
                        // crosshair line. Re-cast from the muzzle along
                        // the original firing direction and use that as
                        // hit_pos — matches what the player aimed at.
                        // Falls back to the body position if the raycast
                        // finds no surface (e.g. impact via dir_change in
                        // mid-air).
                        auto aim_hit = eng.physics_->raycast(it->spawn_origin,
                                                         it->initial_dir,
                                                         500.0f);
                        // ... but only when that is where the bolt is: it carries the shooter's
                        // velocity (from a moving car) and falls, so on a long shot the aim ray's
                        // hit is metres off - the scorch, sparks and splash landed on a wall behind.
                        // Otherwise along the bolt's own last step.
                        const glm::vec3 body(m[3]);
                        hit_pos = body;
                        if (aim_hit.hit && glm::distance(aim_hit.position, body) < 1.5f) hit_pos = aim_hit.position;
                        else if (!std::isnan(it->prev_pos.x)) {
                            const glm::vec3 step = body - it->prev_pos;
                            const float sl = glm::length(step);
                            if (sl > 1e-3f) {
                                auto step_hit = eng.physics_->raycast(it->prev_pos, step / sl, sl + 0.5f);
                                if (step_hit.hit) hit_pos = step_hit.position;
                            }
                        }
                        // Hit the bed of a shallow: the bullet went through
                        // the surface first (Jolt resolved the ground contact
                        // within the same tick) - splash where it entered.
                        // (the surface over the hit: the stream's, or the sea with its swell)
                        const float ws = eng.sys<WaterSys>().water_surface_y(hit_pos.x, hit_pos.z);
                        if (eng.rt_.water_enabled && hit_pos.y < ws &&
                            it->spawn_origin.y > ws && it->initial_dir.y < -1e-4f) {
                            const float tw = (ws - it->spawn_origin.y) / it->initial_dir.y;
                            const glm::vec3 wp = it->spawn_origin + it->initial_dir * tw;
                            if (eng.sys<WaterSys>().water_at(wp.x, wp.z) && std::abs(eng.sys<WaterSys>().water_surface_y(wp.x, wp.z) - ws) < 0.5f) { hit_pos = wp; was_water_hit = true; }
                        }
                        // A CAR'S COLLISION HULL stopped it where no panel stands - an open side, a seat, the gap under a mirror (2027-01-01):
                        // the car is struck. It was stone: dust, chips, and a hole drawn on nothing beside the car.
                        if (!was_water_hit)
                            if (JeepState* hull = eng.sys<CarCrashSys>().car_at(hit_pos, 0.14f)) {
                                was_car_hit = true;
                                // (the hull stands off the sheet metal: on to the panel behind it, where the hole belongs)
                                glm::vec3 on(0.0f), off(0.0f);
                                JeepState* behind = nullptr;
                                size_t which = SIZE_MAX;
                                if (eng.sys<CarCrashSys>().car_shot_find(hit_pos - it->initial_dir * 0.05f, hit_pos + it->initial_dir * 0.9f, on, off, behind, &which) && behind == hull) hit_pos = on;
                                else { which = SIZE_MAX; off = glm::vec3(0.0f); }
                                eng.sys<CarCrashSys>().car_shot_apply(*hull, hit_pos, it->initial_dir, !it->remote, which, off, hole_scale);
                            }
                        if (static const bool lg = std::getenv("VIBE_LOG_BOLT") != nullptr; lg)
                            log::infof("[bolt] stopped by the physics at (%.1f, %.1f, %.1f), %.0f m from the muzzle, aim ray %s", double(hit_pos.x), double(hit_pos.y), double(hit_pos.z),
                                       double(glm::distance(hit_pos, it->spawn_origin)), aim_hit.hit ? "hit" : "missed");
                    }
                }
                // Latch this frame's position so next tick's swept tests
                // have a valid prev. Only when the bullet survives this tick.
                if (!drop && it->hitscan) {
                    it->prev_pos = bp;               // (a laser shot: on to its next step; its beam is drawn once, below)
                } else if (!drop) {
                    // Tracer afterimage for the path covered this frame
                    // (muzzle -> first position on the spawn frame).
                    // Range-gated: a bullet lives 8 s (~1.7 km) but only
                    // the first ~300 m of flight emits trail — without
                    // the gate, long-lived distant bullets fill the
                    // segment pool and starve fresh shots ("tracer stops
                    // appearing after a while").
                    // Visual trail point: bullet pos + barrel offset that
                    // decays to zero over the first 12 m, so the polyline
                    // CURVES from the barrel onto the centerline instead
                    // of showing a hard corner at the first joint.
                    float dflown = glm::distance(bp, it->spawn_origin);
                    float conv = std::max(0.0f, 1.0f - dflown / 12.0f);
                    glm::vec3 vis = bp + it->trail_offset * conv;
                    glm::vec3 ta = it->trail_prev;
                    if (it->tracer_k > 0.f && glm::distance(ta, vis) > 0.05f && dflown < 300.0f) {
                        if (eng.tracer_segs_.size() >= kTracerMax) {
                            // Pool full: drop the oldest (front — pushed
                            // chronologically, aged uniformly), never the
                            // new segment near the player.
                            eng.tracer_segs_.erase(eng.tracer_segs_.begin());
                        }
                        eng.tracer_segs_.push_back({ta, vis, 0.0f, false, it->rifle});
                    }
                    it->trail_prev = vis;
                    it->prev_pos = bp;
                }
            }
        }

        if (drop && it->hitscan && !it->rifle) {
            // THE LASER'S BEAM: one straight segment from the muzzle as it was when it fired to where the shot
            // stopped (its range: the end of its way), fixed in the world - the gun moving on does not move it
            const glm::vec3 end = was_impact ? hit_pos : hs_at;
            if (eng.tracer_segs_.size() >= kTracerMax) eng.tracer_segs_.erase(eng.tracer_segs_.begin());
            TracerSeg s; s.a = it->beam_from; s.b = end; s.beam = true;
            eng.tracer_segs_.push_back(s);
            if (static const bool lg = std::getenv("VIBE_LOG_BOLT") != nullptr; lg)
                log::infof("[laser] beam (%.2f, %.2f, %.2f) -> (%.2f, %.2f, %.2f), %.1f m; aim line from (%.2f, %.2f, %.2f) dir (%.3f, %.3f, %.3f); the end is %.3f m off the aim line; %s",
                           double(s.a.x), double(s.a.y), double(s.a.z), double(end.x), double(end.y), double(end.z), double(glm::distance(s.a, end)),
                           double(it->spawn_origin.x), double(it->spawn_origin.y), double(it->spawn_origin.z),
                           double(it->initial_dir.x), double(it->initial_dir.y), double(it->initial_dir.z),
                           double(glm::length(glm::cross(end - it->spawn_origin, it->initial_dir))),
                           was_car_hit ? "a car" : was_water_hit ? "water" : was_impact ? "stopped" : "out of range");
        }
        if (drop && it->hitscan && it->rifle && !it->pellet && it->tracer_k > 0.f && glm::distance(it->beam_from, it->spawn_origin) < 5.f) {
            // (a bullet settled at once: its tracer, from the muzzle to where it went in)
            const glm::vec3 end = was_impact ? hit_pos : person_at;
            if (!std::isnan(end.x) && glm::distance(it->beam_from, end) > 1.f) {
                if (eng.tracer_segs_.size() >= kTracerMax) eng.tracer_segs_.erase(eng.tracer_segs_.begin());
                eng.tracer_segs_.push_back({ it->beam_from, end, 0.0f, false, true });
            }
        }
        vibe::fn_part([&] {
        if (drop) {
            if (was_impact) {
                // Final tracer segment up to the impact point so the
                // trail visually reaches the surface it hit.
                if (!it->hitscan && it->tracer_k > 0.f && glm::distance(it->trail_prev, hit_pos) < 30.0f &&
                    glm::distance(it->trail_prev, hit_pos) > 0.05f) {
                    if (eng.tracer_segs_.size() >= kTracerMax) {
                        eng.tracer_segs_.erase(eng.tracer_segs_.begin());
                    }
                    eng.tracer_segs_.push_back({it->trail_prev, hit_pos, 0.0f, false, it->rifle});      // (a bullet's last metres were the laser's pink until 2027-01-01)
                }
                // Use the bullet's post-impact velocity as the spark spray
                // axis — that's the actual reflection direction.
                glm::vec3 post_vel = eng.physics_->get_linear_velocity_h(it->jolt_handle);
                glm::vec3 reflect = glm::length(post_vel) > 0.5f
                                         ? glm::normalize(post_vel)
                                         : -it->initial_dir;
                if (ground_hit) reflect = glm::reflect(it->initial_dir, ground_n);   // (Jolt never saw that ground)
                glm::vec3 saved_dir = it->initial_dir;
                const bool shelter_hit=glm::dot(shelter_normal,shelter_normal)>.5f;
                if (target_hit || shelter_hit) reflect=glm::reflect(saved_dir,target_hit ? target_normal : shelter_normal);
                uint32_t  saved_body = it->body_id;
                // A voxel-tower hit already carved the crater above; skip the
                // wall decal for those (the hole is the mark). Terrain /
                // castle / crate impacts still get a decal.

                // Order matters: remove the bullet body BEFORE the decal
                // raycast so the ray doesn't hit the cylinder itself
                // (that's what made decals float in midair). Then place
                // the decal BEFORE spawning sparks so the ray doesn't
                // hit the freshly-spawned spark spheres either.
                if (saved_body) eng.physics_->remove_body(saved_body);
                if (was_water_hit) {
                    if (eng.world_sound_) eng.world_sound_->impact(impact_audio::Water, hit_pos);
                    eng.sys<WaterSys>().spawn_water_splash(hit_pos, 1.0f);
                } else if (was_car_hit) {
                    // (car_shot_apply: the sound of what was struck, the car's own scorch, sparks and knock - no decal in the world behind it)
                } else {
                // (GPU particles: a hit in the earth throws up chips and a puff of dust, no sparks;
                //  anything harder sparks - engine/gpu_particles.h)
                const float gy = world_ground_height(hit_pos.x, hit_pos.z, eng.rt_.water_level, 9);
                // WHAT WAS STRUCK (2026-12-14, gun_fx): the natural ground is soil / grass / sand - but not the road (the highway's
                // deck, its shoulders): asphalt is struck like stone (dust, chips, a flash). Anything above the ground keeps hit_mat.
                const bool on_road = highway::distance(hit_pos.x, hit_pos.z) < 5.7f || sector_road_paved(hit_pos.x, hit_pos.z, hit_pos.y);
                if (!ground_hit && !was_voxel_hit && hit_mat == impact_sparks::Mat::Stone) {
                    const auto* range = places::home().find("gallery");
                    if (range && range->has_at) hit_mat = gallery_targets::material(hit_pos - range->at, hit_mat);
                }
                if (target_hit && gpup::on()) {
                    // Pale paper curls in front, a faster burst of splinters out
                    // the back. A steel strike strips enamel around the crater.
                    const bool metal=hit_mat==impact_sparks::Mat::Metal;
                    gpup::Burst chip;
                    chip.kind=gpup::Debris;
                    chip.count=metal ? 4 : 5;
                    chip.pos=hit_pos+target_normal*.014f;
                    chip.vel=target_normal*1.7f+glm::vec3(0,.8f,0);
                    chip.vel_jit=1.6f;
                    chip.size=(metal ? .0035f : .0055f)*hole_scale;
                    chip.size_jit=.7f;
                    chip.life=1.3f;
                    chip.life_jit=.3f;
                    chip.floor_y=gy;
                    chip.color=metal ? glm::vec3(.42f,.39f,.35f) : glm::vec3(.84f,.77f,.60f);
                    gpup::emit(chip);
                    if (!metal) {
                        chip.pos=hit_pos-target_normal*.105f;
                        chip.vel=saved_dir*3.1f;
                        chip.vel_jit=2.f;
                        chip.color={.49f,.31f,.15f};
                        gpup::emit(chip);
                    }
                }
                if (!was_voxel_hit && !target_hit) {
                    auto surface = static_cast<bullet_mark::Surface>(hit_mat);
                    if (surface == bullet_mark::Stone && (ground_hit || std::abs(hit_pos.y - gy) < .35f)) {
                        const bool paved = on_road || ground_relief_keep(hit_pos.x, hit_pos.z) < .1f || hit_pos.y > gy+.35f;
                        surface = paved ? bullet_mark::Asphalt : gy < eng.rt_.water_level + 1.8f ? bullet_mark::Sand : bullet_mark::Soil;
                    }
                    spawn_impact_decal(hit_pos, saved_dir, ground_hit ? &ground_n : nullptr, surface, hole_scale);
                }
                if (!target_hit && !shelter_hit && gpup::on() && (ground_hit || std::abs(hit_pos.y - gy) < 0.35f) && !(on_road && gunfx_on())) {
                    const glm::vec3 n = ground_hit ? ground_n : glm::vec3(0.0f, 1.0f, 0.0f);
                    const glm::vec3 out = glm::normalize(n * 1.4f + glm::normalize(reflect + glm::vec3(1e-5f)) * 0.6f);
                    gpup::Burst d; d.kind = gpup::Debris; d.count = 10;
                    d.pos = hit_pos + n * 0.03f; d.pos_jit = glm::vec3(0.03f);
                    d.vel = out * 4.5f; d.cone = 0.45f; d.speed_jit = 0.6f;
                    d.size = 0.018f; d.size_jit = 0.5f; d.life = 2.5f; d.life_jit = 0.4f;
                    d.color = glm::vec3(0.30f, 0.25f, 0.19f); d.floor_y = gy - 0.02f;
                    gpup::emit(d);
                    gpup::Burst s; s.kind = gpup::Dust; s.count = 6;
                    s.pos = hit_pos + n * 0.12f; s.pos_jit = glm::vec3(0.06f);
                    s.vel = out * 1.6f; s.vel_jit = 0.7f;
                    s.size = 0.12f; s.size_jit = 0.3f; s.life = 1.8f; s.life_jit = 0.3f;
                    s.color = glm::vec3(0.48f, 0.41f, 0.32f); s.opacity = 0.45f; s.floor_y = gy - 0.02f;
                    gpup::emit(s);
                } else if (gpup::on()) {
                    // a strike's sparks, by what was struck and how hard (engine/impact_sparks.h): a few short
                    // streaks of millimetre flecks, not the old fan of 45 (2026-12-04)
                    const glm::vec3 fwd = glm::length(reflect) > 1e-3f ? glm::normalize(reflect) : glm::vec3(0.0f, 1.0f, 0.0f);
                    const float head_on = target_hit || shelter_hit ? std::abs(glm::dot(target_hit ? target_normal : shelter_normal,saved_dir))
                        : glm::clamp(glm::dot(fwd, -glm::normalize(saved_dir + glm::vec3(1e-5f))), 0.0f, 1.0f);
                    const impact_sparks::Spec sp = impact_sparks::of(hit_mat, it->initial_speed, head_on, eng.game_.spark_scale);
                    if (sp.count > 0) {
                        gpup::Burst b; b.kind = gpup::Spark; b.count = uint32_t(sp.count);
                        b.pos = hit_pos + fwd * 0.02f; b.pos_jit = glm::vec3(0.01f);
                        b.vel = fwd * sp.speed + glm::vec3(0.0f, 0.6f, 0.0f); b.cone = 0.3f; b.speed_jit = 0.7f; b.vel_jit = 0.4f * sp.speed;
                        b.size = sp.radius; b.size_jit = 0.4f; b.life = sp.life; b.life_jit = 0.5f;
                        b.color = glm::vec3(1.0f, 0.6f, 0.2f); b.opacity = 1.0f;
                        b.floor_y = eng.sample_terrain_height(hit_pos.x, hit_pos.z) - 0.02f;
                        gpup::emit(b);
                        if (sp.fast > 0) { b.count = uint32_t(sp.fast); b.vel = fwd * (sp.speed * 2.0f); b.cone = 0.5f; b.life = sp.life * 1.4f; gpup::emit(b); }
                    }
                    // (a strike's flash, chips and a lingering puff on stone, splinters on wood: gun_fx.cpp)
                    if (gunfx_impact(hit_pos, glm::normalize(fwd - glm::normalize(saved_dir + glm::vec3(1e-5f)) + glm::vec3(0.0f, 1e-4f, 0.0f)), saved_dir, int(hit_mat), eng.sample_terrain_height(hit_pos.x, hit_pos.z) - 0.02f) && eng.audio_)
                        eng.world_sound_->impact(impact_audio::Ricochet, hit_pos);
                    if (static const bool lg = std::getenv("VIBE_LOG_SPARKS") != nullptr; lg)      // VIBE_LOG_SPARKS=1: each strike's sparks (material, count, speed, streak length)
                        log::infof("[sparks] material %d, struck at %.0f m/s, head-on %.2f: %d + %d flecks at %.1f m/s, r %.1f mm, %.2f s, streak %.0f mm",
                                   int(hit_mat), double(it->initial_speed), double(head_on), sp.count, sp.fast, double(sp.speed), double(sp.radius * 1000.0f), double(sp.life),
                                   double(impact_sparks::streak_length(sp.speed, sp.radius) * 1000.0f));
                } else spawn_hit_particles(hit_pos, reflect, saved_dir);
                if (eng.world_sound_) {
                    using M = impact_sparks::Mat;
                    auto surface = impact_audio::Stone;
                    // Explicit prop materials win even at ground level.
                    if (hit_mat == M::Metal) surface = impact_audio::Metal;
                    else if (hit_mat == M::Plastic) surface = impact_audio::Plastic;
                    else if (hit_mat == M::Wood) surface = impact_audio::Wood;
                    else if (hit_mat == M::Glass) surface = impact_audio::Glass;
                    else if (hit_mat == M::Earth) surface = impact_audio::Dirt;
                    else if (was_voxel_hit) surface = impact_audio::Concrete;
                    else if (ground_hit || std::abs(hit_pos.y - gy) < 0.35f) {
                        if (on_road) surface = impact_audio::Asphalt;
                        else if (gy - eng.rt_.water_level < 1.8f) surface = impact_audio::Sand;
                        else surface = impact_audio::Dirt;
                    }
                    const float incidence = ground_hit ? std::abs(glm::dot(ground_n, saved_dir))
                        : std::sqrt(glm::clamp(.5f - .5f * glm::dot(saved_dir, reflect), 0.f, 1.f));
                    eng.world_sound_->impact(surface, hit_pos, incidence);
                }
                }
            } else if (it->body_id) {
                eng.physics_->remove_body(it->body_id);
            }
            it = eng.projectiles_.erase(it);
        } else {
            ++it;
        }
        });
    }
}

void CombatSys::spawn_hit_particles(glm::vec3 pos, glm::vec3 reflect_dir,
                                       glm::vec3 incoming_dir) {
    // GPU SPARKS (engine/gpu_particles.h; 2026-12-01): the sparks are GPU particles now - they bounce off
    // whatever the depth buffer and the ground show, come to rest and cool - instead of a Jolt body and a
    // row of draw calls each (384 at most). The cone and the speeds are the ones below.
    // VIBE_NO_GPU_PARTICLES=1: the physics sparks as they were.
    if (gpup::on()) {
        const glm::vec3 fwd = glm::length(reflect_dir) > 1e-3f ? glm::normalize(reflect_dir) : glm::vec3(0, 1, 0);
        const float scale = std::max(0.05f, eng.game_.spark_scale);
        const float head_on = glm::clamp(glm::dot(fwd, -glm::normalize(incoming_dir + glm::vec3(1e-5f))), 0.0f, 1.0f);
        const float sp = 9.0f * (1.0f - 0.5f * head_on) * scale;
        gpup::Burst b; b.kind = gpup::Spark;
        b.count = uint32_t(std::max(4.0f, 2.0f * float(kParticlesPerHit) * scale));
        b.pos = pos + fwd * 0.04f; b.pos_jit = glm::vec3(0.02f);
        b.vel = fwd * sp + glm::vec3(0.0f, 1.2f * scale, 0.0f); b.cone = 0.35f; b.speed_jit = 0.7f; b.vel_jit = 1.0f;
        b.size = 0.010f; b.size_jit = 0.4f;
        b.life = kParticleTtl * 1.6f; b.life_jit = 0.4f;
        b.color = glm::vec3(1.0f, 0.6f, 0.2f); b.opacity = 1.0f;
        b.floor_y = eng.sample_terrain_height(pos.x, pos.z) - 0.02f;
        gpup::emit(b);
        // a few long screamers
        b.count = 2; b.vel = fwd * (sp * 2.6f) + glm::vec3(0.0f, 3.0f * scale, 0.0f); b.cone = 0.6f; b.life *= 1.5f;
        gpup::emit(b);
        return;
    }
    if (!eng.physics_) return;
    if (static_cast<int>(eng.particles_.size()) >= kMaxParticles) return;

    // Spray axis = reflection direction. Build an orthonormal basis so we
    // can sample the cone around it.
    glm::vec3 fwd = glm::length(reflect_dir) > 1e-3f
                        ? glm::normalize(reflect_dir)
                        : glm::vec3(0, 1, 0);
    glm::vec3 ref = std::abs(fwd.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 right = glm::normalize(glm::cross(ref, fwd));
    glm::vec3 up    = glm::cross(fwd, right);

    glm::vec3 incoming = glm::length(incoming_dir) > 1e-3f
                             ? glm::normalize(incoming_dir)
                             : -fwd;
    glm::vec3 back_to_shooter = -incoming;
    float head_on = glm::clamp(glm::dot(fwd, back_to_shooter), 0.0f, 1.0f);

    const float scale = std::max(0.05f, eng.game_.spark_scale);
    int count = std::max(1, static_cast<int>(kParticlesPerHit * scale + 0.5f));
    for (int i = 0; i < count; ++i) {
        if (static_cast<int>(eng.particles_.size()) >= kMaxParticles) break;

        bool wide = frand(eng.spawn_rng_state_) < 0.15f;
        float cone_lo = wide ? -0.2f : 0.30f;
        float u = frand(eng.spawn_rng_state_);
        float v = frand(eng.spawn_rng_state_);
        float cone_cos = cone_lo + (1.0f - cone_lo) * (1.0f - u);
        float ang = 6.28318531f * v;
        float r = std::sqrt(std::max(0.0f, 1.0f - cone_cos * cone_cos));
        glm::vec3 dir = glm::normalize(fwd * cone_cos +
                                       right * (std::cos(ang) * r) +
                                       up    * (std::sin(ang) * r));

        float aligned = glm::clamp(cone_cos, 0.0f, 1.0f);
        float backward = glm::clamp(glm::dot(dir, back_to_shooter), 0.0f, 1.0f);
        float speed_envelope = (1.0f - 0.6f * head_on) *
                               (0.55f + 0.45f * aligned) *
                               (1.0f - 0.35f * backward);
        float jitter = frand_range(eng.spawn_rng_state_, 0.85f, 1.15f);
        // ~4% of sparks get a "screamer" boost — flies way harder, gives
        // each impact a couple of long streakers among the cluster of
        // short hops. Looks like sparks ricocheting off something extra
        // hard. Bonus also kicks the upward y-velocity.
        bool screamer = frand(eng.spawn_rng_state_) < 0.04f;
        float boost = screamer
                       ? frand_range(eng.spawn_rng_state_, 3.0f, 5.0f)
                       : 1.0f;
        float speed = frand_range(eng.spawn_rng_state_, 4.5f, 11.0f) *
                      speed_envelope * jitter * scale * boost;

        glm::vec3 vel = dir * speed;
        vel.y += frand_range(eng.spawn_rng_state_, 0.6f, 2.2f) *
                 speed_envelope * scale * boost;

        float spawn_dist = frand_range(eng.spawn_rng_state_, 0.05f, 0.18f);
        // Prevent spark spawn inside thin geometry: probe the spray
        // direction; if a surface is closer than the planned spawn
        // distance, pull the spawn back to half that distance.
        // Gated: only short-distance spawns risk burying the spark
        // inside thin geometry. The ~70 % of sparks past 0.08 m sit
        // far enough out that the probe just costs a Jolt mutex with
        // nothing in range to clip against. Skips ~half the raycasts.
        if (spawn_dist < 0.08f) {
            auto srh = eng.physics_->raycast(pos, dir, spawn_dist * 1.2f);
            if (srh.hit && srh.distance < spawn_dist) {
                spawn_dist = std::max(0.002f, srh.distance * 0.5f);
            }
        }
        glm::vec3 spawn = pos + dir * spawn_dist;

        // Low restitution: sparks land with a small hop and stop, instead
        // of bouncing all over the room. Friction also bumped a little so
        // they don't slide on the floor.
        uint32_t id = eng.physics_->add_dynamic_sphere(
            spawn, kParticleColRad, vel, /*mass*/ 0.02f,
            /*restitution*/ 0.20f, /*friction*/ 0.45f);
        if (id == 0) continue;

        Particle pa{};
        pa.body_id = id;
        pa.jolt_handle = eng.physics_->handle_of(id);
        float ttl_jitter = frand_range(eng.spawn_rng_state_, 0.75f, 1.25f);
        pa.ttl_max = kParticleTtl * ttl_jitter;
        pa.ttl = pa.ttl_max;
        pa.vis_radius = kParticleVisRad;
        pa.vis_base_half = kParticleVisBase;
        eng.particles_.push_back(pa);
    }
}

bool CombatSys::decal_world(const Decal& d, bullet_mark::Frame& out) const {
    if (d.shelter) {
        glm::mat4 world;
        if (!eng.sys<RoadFurnitureSys>().shelter_pose(d.shelter,world)) return false;
        out=d.mark.transformed(world);
    } else if (d.panel != SIZE_MAX) {
        if (d.panel >= eng.jeep_draw_.size()) return false;
        out = d.mark.transformed(eng.jeep_draw_[d.panel].xf);
    } else if (d.parent_body_id) {
        glm::mat4 world;
        if (!eng.physics_ || !eng.physics_->get_body_world_matrix_h(d.parent_handle, world)) return false;
        out = d.mark.transformed(world);
    } else out = d.mark;
    return glm::dot(out.y,out.y) > 1e-8f && glm::dot(out.x,out.x) > 1e-8f && glm::dot(out.z,out.z) > 1e-8f;
}

// Depth-projected fallback when the deferred decal store is disabled.
void CombatSys::draw_decals(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& inv_vp) {
    if (eng.gpu_decals_on() || eng.decals_.empty() || !eng.fx_->decal_pipeline) return;
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &eng.cube_mesh_.vertex_buffer, &off);
    vkCmdBindIndexBuffer(cmd, eng.cube_mesh_.index_buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.fx_->decal_pipeline);
    for (const auto& d : eng.decals_) {
        bullet_mark::Frame m;
        if (!decal_world(d,m)) continue;
        glm::mat4 model(glm::vec4(2.f*m.x,0), glm::vec4(2.f*m.y,0), glm::vec4(2.f*m.z,0), glm::vec4(m.pos,1));
        PushConstants pc{};
        pc.mvp = vp * model;
        pc.model = model;
        pc.prev_mvp = inv_vp;
        pc.color = glm::vec4(m.pos, glm::length(m.z));
        const auto axis = m.surface == bullet_mark::Stone ? bullet_mark::wall_normal(m) : glm::normalize(m.y);
        const auto along = glm::normalize(m.x);
        pc.emissive = glm::vec4(axis, std::clamp((d.ttl-d.age)/5.f,0.f,1.f));
        pc.tex_params = glm::vec4(along, m.seed);
        pc.grass_params = glm::vec4(float(m.look()),glm::dot(m.y,axis),glm::length(m.x),glm::dot(m.y,along));
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
        vkCmdDrawIndexed(cmd, eng.cube_mesh_.index_count, 1, 0, 0, 0);
    }
}

void CombatSys::draw_spark_trails(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!eng.physics_) return;

    auto draw_segment = [&](glm::vec3 a, glm::vec3 b, float radius,
                            const glm::vec3& emissive) {
        glm::vec3 mid = (a + b) * 0.5f;
        glm::vec3 d = b - a;
        float len = glm::length(d);
        if (len < 1e-4f) return;
        glm::vec3 dir = d / len;
        glm::mat4 model = align_local_y_to(mid, dir) *
                          glm::scale(glm::mat4(1.0f),
                                     glm::vec3(radius, len * 0.5f, radius));
        PushConstants pc{};
        pc.mvp = vp * model;
        pc.model = model;
        // Spark trails are sub-pixel emissive cylinders — zero-motion approx.
        pc.prev_mvp = pc.mvp;
        pc.color = glm::vec4(glm::min(emissive, glm::vec3(1.0f)), 1.0f);
        pc.emissive = glm::vec4(emissive, 1.0f);    // full_emissive
        vkCmdPushConstants(cmd, eng.pipeline_layout_,
                           kPushConstantStages,
                           0, sizeof(PushConstants), &pc);
        vkCmdDrawIndexed(cmd, eng.cylinder_mesh_.index_count, 1, 0, 0, 0);
    };

    for (auto& pa : eng.particles_) {
        // Reuse the world matrix update_particles already cached this frame.
        // Falling back to a Jolt query here would re-acquire the body mutex
        // for every particle every frame — the dominant CPU cost when sparks
        // are dense.
        if (!pa.valid_world) continue;
        glm::vec3 pos(pa.world[3]);

        // Push current position into the history ring (newest at end).
        if (pa.trail_count < kSparkTrailLen) {
            pa.trail[pa.trail_count++] = pos;
        } else {
            for (int i = 0; i < kSparkTrailLen - 1; ++i) {
                pa.trail[i] = pa.trail[i + 1];
            }
            pa.trail[kSparkTrailLen - 1] = pos;
        }

        if (pa.trail_count < 2) continue;
        const float life_t = pa.ttl_max > 0.0f ? (pa.ttl / pa.ttl_max) : 0.0f;
        const float thin_factor = 0.7f;
        const float spark_bloom = std::max(0.0f, eng.rt_.spark_bloom);
        // Scale visual radius by sqrt(spark_bloom). Bloom halo width is
        // limited by source spatial footprint — a 1-pixel emissive vanishes
        // by mip 2, so cranking emissive alone only brightens the center,
        // never widens the halo. Growing the cylinder gives the bloom
        // prefilter a 4–6 px source at high settings, which survives 3–4
        // mip levels and produces the wide soft glow the user expected.
        // sqrt keeps the slider feel linear (5x bloom ≈ 2.2x width).
        const float radius = pa.vis_radius * thin_factor *
                             std::max(1.0f, std::sqrt(spark_bloom));

        for (int i = 0; i < pa.trail_count - 1; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(kSparkTrailLen - 1);
            float temp = std::max(0.0f, life_t * (0.30f + 0.70f * u));
            glm::vec3 emi = spark_blackbody(temp) * spark_bloom;
            draw_segment(pa.trail[i], pa.trail[i + 1], radius, emi);
        }
    }
}

void CombatSys::draw_tracers(VkCommandBuffer cmd, const glm::mat4& vp) {
    // Caller binds the cylinder mesh. Newest segments (age ~0) sit right
    // behind the bullet: full radius, hot emissive. Older ones thin out
    // and dim with fade^2 — the ribbon reads as motion blur of a fast
    // glowing bolt rather than a persistent laser wall. Bloom picks the
    // HDR emissive up for the halo.
    // (THE WIDTH BY THE DISTANCE OF EACH PIECE - beam_pieces.h: one width from the segment's middle made a long
    //  beam metres wide where it passed the camera, an almost screen-wide streak; the part nearer than 0.12 m in
    //  front of the camera is cut away, and a laser's beam comes up over its first 0.3 m from the muzzle)
    const glm::vec3 cam(eng.current_frame_view_.inv_view[3]);
    const glm::vec3 cam_fwd = -glm::normalize(glm::vec3(eng.current_frame_view_.inv_view[2]));
    const float px_ang = 1.678f / std::max(1.0f, static_cast<float>(eng.render_extent_.height));
    for (const auto& t : eng.tracer_segs_) {
        float fade = 1.0f - t.age / (t.beam ? kBeamFade : kTracerFade);      // (a laser's beam fades a little slower)
        if (fade <= 0.0f) continue;
        beam_pieces(t.a, t.b, cam, cam_fwd, 0.12f, [&](glm::vec3 p0, glm::vec3 p1, float s0, float s1) {
            glm::vec3 d = p1 - p0;
            float len = glm::length(d);
            if (len < 1e-4f) return;
            glm::vec3 dir = d / len;
            glm::vec3 mid = (p0 + p1) * 0.5f;
            // Thin (2.5 mm) fading streak, floored to ~0.5 px so a distant trail does not alias into dashes
            // (80 deg FOV), and never wider than ~4 px where it passes close to the camera.
            const float dnear = std::min(glm::distance(p0, cam), glm::distance(p1, cam));
            float radius = std::max(0.0025f * (0.40f + 0.60f * fade), dnear * px_ang * 0.5f);
            radius = std::min(radius, std::max(dnear, 0.01f) * px_ang * 2.0f);
            const float start = t.beam ? glm::smoothstep(0.0f, 0.3f, 0.5f * (s0 + s1)) : 1.0f;
            if (start <= 0.01f) return;
            // +2 cm half-length overlap hides the joints between segments.
            glm::mat4 model = align_local_y_to(mid, dir) *
                              glm::scale(glm::mat4(1.0f),
                                         glm::vec3(radius, len * 0.5f + std::min(0.02f, 0.1f * len),
                                                   radius));
            // Matches the projectile's red-magenta core, boosted at the
            // head so the trail flashes and vanishes. Kept moderate — the
            // bloom halo widens with brightness and would fatten the thin
            // cylinder right back up.
            glm::vec3 emi = glm::vec3(2.6f, 0.45f, 2.0f) * (fade * fade * 1.8f * start);
            PushConstants pc{};
            pc.mvp = vp * model;
            pc.model = model;
            pc.prev_mvp = pc.mvp;
            pc.color = glm::vec4(glm::min(emi, glm::vec3(1.0f)), 1.0f);
            pc.emissive = glm::vec4(emi, 1.0f);    // .a > 0 → unlit emissive
            vkCmdPushConstants(cmd, eng.pipeline_layout_,
                               kPushConstantStages,
                               0, sizeof(PushConstants), &pc);
            vkCmdDrawIndexed(cmd, eng.cylinder_mesh_.index_count, 1, 0, 0, 0);
        });
    }
}

void CombatSys::draw_shadow_debug(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!eng.rt_.shadow_debug_overlay) return;

    // Re-use the cylinder mesh as a "line": thin radius, scaled along Y.
    auto draw_line = [&](glm::vec3 a, glm::vec3 b, glm::vec3 emissive,
                          float radius = 0.06f) {
        glm::vec3 mid = (a + b) * 0.5f;
        glm::vec3 d = b - a;
        float len = glm::length(d);
        if (len < 1e-3f) return;
        glm::vec3 dir = d / len;
        glm::mat4 model = align_local_y_to(mid, dir) *
                          glm::scale(glm::mat4(1.0f),
                                     glm::vec3(radius, len * 0.5f, radius));
        PushConstants pc{};
        pc.mvp = vp * model;
        pc.model = model;
        pc.prev_mvp = pc.mvp;
        pc.color = glm::vec4(glm::min(emissive, glm::vec3(1.0f)), 1.0f);
        pc.emissive = glm::vec4(emissive, 1.0f);  // .a > 0 → skip lighting in cube.frag
        vkCmdPushConstants(cmd, eng.pipeline_layout_,
                           kPushConstantStages,
                           0, sizeof(PushConstants), &pc);
        vkCmdDrawIndexed(cmd, eng.cylinder_mesh_.index_count, 1, 0, 0, 0);
    };

    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &eng.cylinder_mesh_.vertex_buffer, &off);
    vkCmdBindIndexBuffer(cmd, eng.cylinder_mesh_.index_buffer, 0, VK_INDEX_TYPE_UINT32);

    // -------- Shadow ortho frustum (8 corners → 12 edges) --------
    // Recover world-space corners by inverting light_vp and projecting
    // the 8 NDC cube corners. Vulkan NDC: x,y ∈ [-1, 1], z ∈ [0, 1].
    glm::mat4 inv_light = glm::inverse(eng.sun_->shadow_light_vp);
    glm::vec3 corners[8];
    int idx = 0;
    for (int z = 0; z <= 1; ++z) {
        for (int y = -1; y <= 1; y += 2) {
            for (int x = -1; x <= 1; x += 2) {
                glm::vec4 c = inv_light * glm::vec4(static_cast<float>(x),
                                                     static_cast<float>(y),
                                                     static_cast<float>(z),
                                                     1.0f);
                corners[idx++] = glm::vec3(c) / c.w;
            }
        }
    }
    // Edge index pairs for a [-1,1]³ cube ordered (x_low/high, y_low/high,
    // z_low/high): bottom 4, top 4, vertical 4.
    const int kEdges[12][2] = {
        {0,1}, {1,3}, {3,2}, {2,0},   // near plane (z=0)
        {4,5}, {5,7}, {7,6}, {6,4},   // far plane (z=1)
        {0,4}, {1,5}, {2,6}, {3,7},   // connecting verticals
    };
    const glm::vec3 kFrustumColor(2.0f, 2.0f, 0.0f);  // bright yellow
    for (const auto& e : kEdges) {
        draw_line(corners[e[0]], corners[e[1]], kFrustumColor, 0.08f);
    }

    // -------- Cross-fade boundary circle (bake / shadow-map seam) ----
    // Approximate the smoothstep boundary as a horizontal circle around
    // the player at height = camera Y, radius = shadow_map_world_half.
    // Visualises where grass switches from shadow map → bake.
    glm::vec3 cam = eng.player_.eye_position();
    const float kBoundaryR = std::max(eng.rt_.shadow_map_world_half, 30.0f);
    const int kSegs = 48;
    const glm::vec3 kBoundaryColor(0.4f, 0.4f, 3.0f);  // bright blue
    glm::vec3 prev = cam + glm::vec3(kBoundaryR, 0.0f, 0.0f);
    for (int i = 1; i <= kSegs; ++i) {
        float a = (static_cast<float>(i) / kSegs) * 6.2831853f;
        glm::vec3 cur = cam + glm::vec3(std::cos(a) * kBoundaryR,
                                          0.0f,
                                          std::sin(a) * kBoundaryR);
        draw_line(prev, cur, kBoundaryColor, 0.10f);
        prev = cur;
    }

    // -------- Sun direction line (shadow camera "look") --------------
    // Anchor at the player; length matches the light eye distance.
    float p_rad = glm::radians(eng.rt_.sun_pitch_deg);
    float y_rad = glm::radians(eng.rt_.sun_yaw_deg);
    glm::vec3 sun_dir = glm::normalize(glm::vec3(
        std::sin(y_rad) * std::cos(p_rad), std::sin(p_rad),
        std::cos(y_rad) * std::cos(p_rad)));
    draw_line(cam, cam + sun_dir * 20.0f,
              glm::vec3(3.0f, 1.5f, 0.0f),  // orange — sunwards
              0.12f);

    // -------- Heightmap bake world bounds (outermost reach) ----------
    // The bake covers [-side/2, +side/2] in X and Z. Drawn as a light
    // grey square at terrain Y so the user can see how far the bake
    // extends compared to the shadow map.
    if (eng.terrain_data_.dim > 0) {
        float side = static_cast<float>(eng.terrain_data_.dim) * eng.terrain_data_.cell;
        float h = 0.5f;
        glm::vec3 a(-side * 0.5f, h, -side * 0.5f);
        glm::vec3 b( side * 0.5f, h, -side * 0.5f);
        glm::vec3 c( side * 0.5f, h,  side * 0.5f);
        glm::vec3 d(-side * 0.5f, h,  side * 0.5f);
        const glm::vec3 kBakeColor(1.5f, 1.5f, 1.5f);
        draw_line(a, b, kBakeColor, 0.15f);
        draw_line(b, c, kBakeColor, 0.15f);
        draw_line(c, d, kBakeColor, 0.15f);
        draw_line(d, a, kBakeColor, 0.15f);
    }
}

void CombatSys::spawn_impact_decal(glm::vec3 hit_pos, glm::vec3 dir, const glm::vec3* surface_n,
                                      bullet_mark::Surface material, float scale) {
    if (!eng.physics_) return;
    // The swept test has the contact already. Re-probe locally for a moving
    // body's handle and normal. Never snap to another wall metres behind it.
    PhysicsWorld::RayHit rh{};
    if (!surface_n) {
        rh = eng.physics_->raycast(hit_pos - dir*.18f, dir, .42f);
        if (!rh.hit && material == bullet_mark::Stone)
            rh = eng.physics_->raycast(hit_pos - dir*1.05f, dir, 2.1f);
    }
    glm::vec3 normal = surface_n ? *surface_n : rh.hit ? rh.normal : -dir;
    glm::vec3 p = rh.hit ? rh.position : hit_pos;
    if (glm::dot(normal,dir)>0.f) normal = -normal;
    if (rh.dynamic || normal.y < .48f) {
        if (material == bullet_mark::Soil || material == bullet_mark::Sand || material == bullet_mark::Asphalt)
            material = bullet_mark::Stone;
    } else if (material == bullet_mark::Soil || material == bullet_mark::Sand) {
        const float h = world_ground_height(p.x,p.z,eng.rt_.water_level,9);
        if (std::abs(p.y-h) < .35f)
            p.y = h + ground_relief_keep(p.x,p.z)*std::max(0.f,raymarch_ground_relief(p.x,p.z,h,eng.rt_.water_level));
    }
    Decal d;
    d.mark = bullet_mark::make(p, normal, dir, material, scale, frand(eng.spawn_rng_state_));
    if (rh.hit && !rh.dynamic) bullet_mark::project_wall(d.mark,dir);
    if (rh.dynamic && rh.body_id) {
        glm::mat4 world;
        if (!eng.physics_->get_body_world_matrix(rh.body_id,world)) return;
        d.mark = d.mark.transformed(glm::inverse(world));
        d.parent_body_id = rh.body_id;
        d.parent_handle = eng.physics_->handle_of(rh.body_id);
    }
    add_impact_decal(d);
}

void CombatSys::add_impact_decal(const Decal& d) {
    if (d.moving() || !eng.gpu_decals_on()) {
        if (eng.decals_.size() == kMaxDecals) eng.decals_.erase(eng.decals_.begin());
        eng.decals_.push_back(d);
    } else {
        const auto& m = d.mark;
        GpuDecalSpec s;
        s.c = m.pos; s.ax = m.x; s.ay = m.y; s.az = m.z;
        s.look = m.look();
        s.flags = 1u | 2u | 4u | 32u;  // albedo, normal, roughness, metal
        s.seed = m.seed; s.life = d.ttl; s.fade_out = 5.f;
        eng.gpu_decal_add(s);
    }
    if (static const bool log_hits = std::getenv("VIBE_LOG_BOLT") != nullptr; log_hits)
        log::infof("[impact] material %u panel %d at (%.3f %.3f %.3f) radius %.3f",
                   unsigned(d.mark.surface), d.panel == SIZE_MAX ? -1 : int(d.panel), double(d.mark.pos.x),
                   double(d.mark.pos.y), double(d.mark.pos.z), double(glm::length(d.mark.z)));
}

void CombatSys::update_decals(float dt) {
    for (auto& d : eng.decals_) d.age += dt;
    // Drop expired decals + decals whose parent body has been removed
    // (FIFO eviction of the dyn prop they were stuck to).
    eng.decals_.erase(
        std::remove_if(eng.decals_.begin(), eng.decals_.end(),
                        [this](const Decal& d) {
                            if (d.age >= d.ttl) return true;
                            if (d.parent_body_id != 0 && eng.physics_) {
                                glm::mat4 m;
                                if (!eng.physics_->get_body_world_matrix_h(d.parent_handle, m)) {
                                    return true;
                                }
                            }
                            return false;
                        }),
        eng.decals_.end());
}

void CombatSys::update_particles(float dt) {
    if (!eng.physics_) return;
    for (auto it = eng.particles_.begin(); it != eng.particles_.end(); ) {
        it->ttl -= dt;
        bool drop = it->ttl <= 0.0f;
        // Cache the body's world matrix once per frame. rebuild_tlas (now
        // skips particles for TLAS) and draw_spark_trails both read from
        // it->world afterward instead of re-querying Jolt — saves two body-
        // mutex locks per particle per frame.
        it->valid_world = false;
        if (!drop) {
            if (!eng.physics_->get_body_world_matrix_h(it->jolt_handle, it->world)) {
                drop = true;
            } else if (it->world[3].y < -100.0f) {
                drop = true;
            } else {
                it->valid_world = true;
            }
        }
        if (drop) {
            eng.physics_->remove_body(it->body_id);
            it = eng.particles_.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace vibe
